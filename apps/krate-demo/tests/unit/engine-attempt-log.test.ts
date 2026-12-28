// The execution log of one attempt as `runAttempt` writes it (specs/krate-demo-phase10/spec.md DS12, FR-029, FR-031 to
// FR-037, SC-005, SC-021's log half; plan section 3.5 and 3.10, PD3, PD15; tasks.md T040). Every case runs
// `runSegmentWithRetries` on a `RunContext` from `makeRunContext` (the fake engine host, the scripted capture, vitest
// fake timers), the run prepared as `runEngine` leaves it before its first segment.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { failureOutcome } from '../../src/engine/failure.ts';
import { readRunRecord } from '../../src/engine/jobs.ts';
import type { RunRecord } from '../../src/engine/jobs.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { RunContext, SegmentRunResult } from '../../src/engine/segment.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { driveEngine, makeRunContext, prepareTestRun, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p10-log-');
const track = useEngineHarness();

const THE_MASS = 0;
const GLIDE_LINE = 2;
const MID_TAKE_SAMPLE = 48000 * 3;
const RUN_TIME_VALUES: Readonly<Record<string, number>> = {
  'macro.mass': 0.41, 'macro.morph_position': 0.27, 'note.portamento': 0.13,
};

function at<T>(list: readonly T[], i: number): T {
  const v = list[i];
  if (v === undefined) throw new Error(`no element ${String(i)}`);
  return v;
}

async function context(o: RunContextOverrides = {}): Promise<TestRunContext> {
  const rc = track(await makeRunContext(temp.path, o));
  await prepareTestRun(rc);
  return rc;
}

function runSegment(ctx: RunContext, i: number): Promise<SegmentRunResult> {
  return driveEngine(runSegmentWithRetries(ctx, i));
}

function logOf(result: SegmentRunResult, k = 0): ExecutionLog {
  const log = at(result.attempts, k).log;
  if (log === null) throw new Error(`attempt ${String(k)} has no log`);
  return log;
}

async function runRecord(ctx: RunContext): Promise<RunRecord> {
  await ctx.journal.flush();
  return readRunRecord(fs.readFileSync(ctx.journal.recordPath, 'utf8'));
}

function actionIndex(p: string): number {
  return Number(p.split('/').at(-1));
}

// ---- SC-005 ------------------------------------------------------------------------------------------------------

describe('log completeness (SC-005)', () => {
  it('log completeness on the profundum fixture', async () => {
    const rc = await context({ host: { paramGet: (id) => RUN_TIME_VALUES[id] } });
    const demo = JSON.parse(fs.readFileSync(rc.ctx.demoFilePath, 'utf8')) as DemoFile;
    const catalog = indexCatalog(rc.ctx.snapshot);
    for (const seg of rc.ctx.compiled.segments) {
      const result = await runSegment(rc.ctx, seg.index);
      expect(result.outcome).toBe('completed');
      const log = logOf(result);
      const resolved = resolveSegment(at(demo.segments, seg.index), seg.index, catalog,
        releaseModel(rc.ctx.cfg.process, undefined));
      const cs = log.take?.contentStartSample ?? Number.NaN;

      expect(log.actions.map((a) => a.path)).toEqual(resolved.actions.map((a) => a.path));
      expect(log.hostSessionNumber).toBe(1);
      expect(Object.keys(log)).not.toContain('hostSession');
      expect(log.take?.wavStartSample).toEqual(expect.any(Number));
      expect(log.runRecordPath).toBe(`execution/runs/${rc.ctx.runId}/run-record.json`);

      // Start and end pairs.
      for (const a of log.actions) {
        expect(a.status).toBe('ok');
        expect(a.started).not.toBeNull();
        expect(a.absoluteSample).toBe(cs + a.sample);
        expect(a.started?.absoluteSample).toBe(cs + (a.started?.sample ?? Number.NaN));
        expect(a.ended.sample).toBeGreaterThanOrEqual(a.started?.sample ?? Number.POSITIVE_INFINITY);
      }

      // Before and after values of every transition; the readback only on a parameter's last change with no clearing
      // action after it.
      const lastChange = new Map<string, string>();
      for (const t of resolved.transitions) lastChange.set(t.parameterId, t.path);
      const readbackExpected = new Set([...lastChange.values()].filter((p) =>
        !resolved.clears.some((c) => actionIndex(c.path) > actionIndex(p))));
      for (const t of resolved.transitions) {
        const a = log.actions.find((x) => x.path === t.path);
        expect(a?.before?.source === 'read_stopped' || a?.before?.source === 'derived').toBe(true);
        expect(a?.after?.value).toBe(t.restsAt);
        expect(a?.after?.valueString).toBeNull();
        expect(a?.after?.source).toBe('scheduled');
        expect(a?.after?.confirmed).toBe(true);
        expect(a?.after?.readback !== undefined).toBe(readbackExpected.has(t.path));
        if (a?.after?.readback !== undefined) expect(a.after.readback.source).toBe('read_after_take');
      }
      expect(log.actions.filter((a) => a.after?.readback !== undefined).map((a) => a.path).sort())
        .toEqual([...readbackExpected].sort());

      // Every MIDI event has both samples.
      const midi = log.actions.filter((a) => a.type === 'midi');
      expect(midi.length).toBeGreaterThan(0);
      for (const a of midi) {
        expect(a.midi?.length).toBeGreaterThan(0);
        for (const e of a.midi ?? []) expect(e.absoluteSample).toBe(cs + e.sample);
      }

      // The host events: host.ready first.
      expect(at(log.hostEvents, 0).method).toBe('host.ready');
    }
    const record = await runRecord(rc.ctx);
    expect(record.hostSessions).toEqual([{ number: 1, recordDir: `execution/runs/${rc.ctx.runId}/host-sessions/1/record`,
      endedAt: null, record: null }]);
    expect(record.segments.map((s) => s.outcome)).toEqual(['completed', 'completed', 'completed']);
  });

  it('confirmed exactly when schedule.applied listed the transition; the readback is the host answer after the take',
    async () => {
      // A param.get answer per parameter that no schedule produces, so the readback can only come from param.get.
      const answer = (id: string): number => 0.3 + (id.length % 7) / 20;
      const rc = await context({ host: { paramGet: (id) => answer(id), withholdTransitions: [0] } });
      const demo = JSON.parse(fs.readFileSync(rc.ctx.demoFilePath, 'utf8')) as DemoFile;
      const seg = at(rc.ctx.compiled.segments, THE_MASS);
      const resolved = resolveSegment(at(demo.segments, seg.index), seg.index, indexCatalog(rc.ctx.snapshot),
        releaseModel(rc.ctx.cfg.process, undefined));
      const result = await runSegment(rc.ctx, THE_MASS);
      expect(result.outcome).toBe('completed');
      const log = logOf(result);
      const transitions = resolved.transitions.map((t) => ({ t, a: log.actions.find((x) => x.path === t.path) }));
      expect(transitions.length).toBeGreaterThan(1);
      // The fake host withheld transition 0, the segment's first transition form (its one upload numbers them in path
      // order): that one alone is unconfirmed.
      expect(transitions.map(({ a }) => a?.after?.confirmed)).toEqual(transitions.map((_, i) => i !== 0));
      // Every readback is the fake host's param.get value and display string after the take.
      const readbacks = transitions.filter(({ a }) => a?.after?.readback !== undefined);
      expect(readbacks.length).toBeGreaterThan(0);
      for (const { t, a } of readbacks) {
        expect(a?.after?.readback).toEqual({ value: answer(t.parameterId), valueString: String(answer(t.parameterId)),
          source: 'read_after_take' });
      }
    });

  it("an action's end wall time is its own, not the attempt's (FR-031)", async () => {
    const rc = await context();
    for (const index of [THE_MASS, GLIDE_LINE]) {
      const log = logOf(await runSegment(rc.ctx, index));
      // A live action's end pairs its answer's wall time with the next poll's sample: only its order is checked below.
      const live = log.actions.filter((a) => a.live?.issueSample !== undefined);
      for (const a of live) {
        expect(Date.parse(a.ended.wallTime)).toBeLessThan(Date.parse(log.endedAt) - 1000);
      }
      const ends = log.actions.filter((a) => !live.includes(a)).map((a) => ({ path: a.path, wall: Date.parse(a.ended.wallTime), sample: a.ended.sample,
        started: Date.parse(a.started?.wallTime ?? '') }));
      const first = at(ends, 0);
      for (const e of ends) {
        expect(e.wall, e.path).toBeGreaterThanOrEqual(e.started);
        // The loop runs at 48 kHz on the same clock. An end is seen late by the poll's round trip, which `driveEngine`
        // moves in 10 ms steps; the fixture's shortest gap between two ends is 300 ms.
        const offsetMs = (e.wall - first.wall) - (e.sample - first.sample) / 48;
        expect(Math.abs(offsetMs), e.path).toBeLessThanOrEqual(50);
      }
      expect(new Set(ends.map((e) => e.wall)).size).toBeGreaterThan(1);
    }
  });

  it('host.ready copied into every attempt log', async () => {
    const rc = await context({ capturePerTake: true, host: { crashAtSample: [MID_TAKE_SAMPLE, null] } });
    const result = await runSegment(rc.ctx, THE_MASS);
    expect(result.outcome).toBe('completed');
    const readies = [logOf(result, 0), logOf(result, 1)].map((l) => at(l.hostEvents, 0));
    expect(readies.map((e) => e.method)).toEqual(['host.ready', 'host.ready']);
    expect(readies.map((e) => e.params)).toEqual(rc.ctx.sessions.map((s) => s.ready?.params));
    expect([logOf(result, 0).hostSessionNumber, logOf(result, 1).hostSessionNumber]).toEqual([1, 2]);
    const record = await runRecord(rc.ctx);
    expect(at(record.hostSessions, 0).record?.outcome).toBe('crashed');
  });
});

// ---- SC-021, FR-029 ----------------------------------------------------------------------------------------------

describe('warnings', () => {
  it('a notification warning lands in the log, the run warnings and the run record', async () => {
    const rc = await context({ capture: { notificationsNotSuppressed: true } });
    const result = await runSegment(rc.ctx, THE_MASS);
    expect(result.outcome).toBe('completed');
    const expected: unknown = expect.objectContaining({ name: 'notifications_not_suppressed', segmentId: 'the_mass' });
    expect(logOf(result).warnings).toEqual([expected]);
    expect(rc.ctx.warnings).toEqual([expected]);
    expect((await runRecord(rc.ctx)).warnings).toEqual([expected]);
  });
});

// ---- FR-036, FR-037 ----------------------------------------------------------------------------------------------

describe('log and findings', () => {
  it('log failing its schema is artifact_write_failed and not recorded', async () => {
    const rc = await context();
    const ctx: RunContext = { ...rc.ctx, pluginBuild: { ...rc.ctx.pluginBuild, pluginVersion: '' } };
    const result = await runSegment(ctx, THE_MASS);
    expect(result.outcome).toBe('failed');
    expect(result.failure?.category).toBe('artifact_write_failed');
    const attempt = at(result.attempts, 0);
    expect(attempt.log).toBeNull();
    expect(ctx.pm.entries().filter((e) => e.key === 'the_mass')).toEqual([]);
    expect(fs.existsSync(path.join(ctx.projectDir, 'media', 'segments', 'the_mass'))).toBe(false);
    expect(fs.existsSync(path.join(ctx.projectDir, 'execution', 'segments', 'the_mass', 'execution-log.json'))).toBe(false);
    const entry = (await runRecord(ctx)).segments.find((s) => s.id === 'the_mass');
    expect(entry?.attempts.map((a) => [a.outcome, a.category, a.logPath])).toEqual([['failed', 'artifact_write_failed',
      null]]);
  });

  it('finding form: action_failed', async () => {
    const rc = await context({ host: { presetLoadDelayMs: 400 } });
    const result = await runSegment(rc.ctx, GLIDE_LINE);
    const expected = failureOutcome(rc.ctx.compiled, ['/segments/2/actions/0']).findings;
    expect(logOf(result).findings).toEqual(expected);
    expect((await runRecord(rc.ctx)).findings).toEqual(expected);
  });

  it('finding form: entry_state_failed', async () => {
    const rc = await context({ host: { refusePresets: ['preset.sub.heavy_mass'] } });
    const result = await runSegment(rc.ctx, THE_MASS);
    const findings = logOf(result).findings;
    expect(findings).toEqual([{ ruleId: 'entry_state_failed', severity: 'error', path: '/segments/0/entry/presetId',
      value: 'preset.sub.heavy_mass', allowed: { description: expect.any(String) as unknown },
      fixHint: expect.any(String) as unknown, message: expect.any(String) as unknown }]);
    expect((await runRecord(rc.ctx)).findings).toEqual(findings);
  });
});
