// Voice first in a run (specs/krate-demo-phase14/spec.md SC-008, FR-019, FR-020, FR-022 to FR-025, FR-047; plan section
// 3.6, PD3, PD11, PD14; tasks.md T050). Every case drives `createExecutionEngine(deps).run(request)` with the real
// narration importer on the fake engine host and the scripted capture, on a project from `buildNarrationProject`.
// Expected times are written out here: 300 ms after each narration but the last, 10000 ms per live hold point, 3000 ms
// per freeze hold point, at 48 kHz.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, describe, expect, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import type { Warning } from '../../src/engine/categories.ts';
import { readExecutionLog } from '../../src/engine/execution-log.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { nodeEngineFs } from '../../src/engine/fs.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import type { DryRunOutline, EngineDeps, RunRequest, RunResult } from '../../src/engine/index.ts';
import type { RunEvent } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { SegmentFitResult } from '../../src/narration/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { DemoFileAction } from '../../src/validator/types.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions } from '../helpers/fake-engine-host.ts';
import { listTree } from '../helpers/listing.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationSegmentOptions, NarrationTestProject } from '../helpers/narration-project.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import type { CaptureScript, ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-run-');
useEngineHarness();

// ---- The rig -----------------------------------------------------------------------------------------------------------

interface RigOptions {
  readonly host?: FakeEngineHostOptions;
  readonly capture?: CaptureScript;
  readonly deps?: Partial<EngineDeps>;
  /** False: the importer with the voice-first constant off (FR-047). */
  readonly voiceFirst?: boolean;
}

interface Rig {
  readonly project: NarrationTestProject;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  readonly engine: ReturnType<typeof createExecutionEngine>;
  /** The run events and the `onWarning` calls, in the order they came. */
  readonly timeline: (RunEvent | { readonly type: 'onWarning'; readonly warning: Warning })[];
  /** How often the engine asked for the voice timings. */
  readonly voiceTimingsCalls: () => number;
}

const hosts: FakeEngineHost[] = [];

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
});

function rigOn(project: NarrationTestProject, o: RigOptions = {}): Rig {
  const host = fakeEngineHost({ clock: systemClock, ...o.host });
  hosts.push(host);
  const capture = scriptedCapture(o.capture ?? {}, { clock: systemClock });
  const importer = createNarrationImporter(o.voiceFirst === undefined ? {} : { voiceFirst: o.voiceFirst });
  let calls = 0;
  const timeline: Rig['timeline'] = [];
  const engine = createExecutionEngine({
    openHost: host.openHost, createCapture: () => capture, clock: systemClock,
    createNarration: () => ({ ...importer, voiceTimings: (p) => {
      calls += 1;
      return importer.voiceTimings(p);
    } }),
    onWarning: (warning) => {
      timeline.push({ type: 'onWarning', warning });
    },
    ...o.deps,
  });
  engine.onEvent((e) => {
    timeline.push(e);
  });
  return { project, host, capture, engine, timeline, voiceTimingsCalls: () => calls };
}

function runOn(rig: Rig, o: Partial<RunRequest> = {}): Promise<RunResult> {
  const { dir, hostExe, env } = rig.project;
  return driveEngine(rig.engine.run({ projectDir: dir, hostExe, mode: 'full', dryRun: false, env,
    commandLine: ['krate-demo', 'run', dir], ...o }));
}

function ran(result: RunResult): Extract<RunResult, { kind: 'ran' }> {
  if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}: ${JSON.stringify(result).slice(0, 2000)}`);
  return result;
}

async function outlineOn(project: NarrationTestProject, o: Partial<RunRequest> = {}): Promise<DryRunOutline> {
  const result = await runOn(rigOn(project), { dryRun: true, ...o });
  if (result.kind !== 'dry_run') throw new Error(`expected a dry run, got ${result.kind}`);
  return result.outline;
}

const segmentOf = (id: string): Partial<RunRequest> => ({ mode: 'segments', segmentIds: [id] });

function logOf(project: NarrationTestProject, id: string): ExecutionLog {
  return readExecutionLog(fs.readFileSync(path.join(project.dir, ...expectedPath('execution-log', id).split('/')), 'utf8'));
}

function outcomes(result: RunResult): Record<string, string> {
  return Object.fromEntries(ran(result).record.segments.map((s) => [s.id, s.outcome]));
}

const narrationWarnings = (warnings: readonly Warning[]): readonly Warning[] =>
  warnings.filter((w) => w.name === 'narration_does_not_fit');

async function fitResult(project: NarrationTestProject, id: string): Promise<SegmentFitResult> {
  return createNarrationImporter().segmentResult(await project.open(), id);
}

const lockFile = (project: NarrationTestProject): string => path.join(project.dir, 'execution', 'run.lock');

const wait = (durationMs: number): DemoFileAction => ({ type: 'wait', durationMs });
const marker = (name: string): DemoFileAction => ({ type: 'capture_marker', marker: name });
const note = (durationMs: number): DemoFileAction =>
  ({ type: 'midi', action: 'play_note', note: 36, velocity: 100, durationMs });

/** The end of a segment, the one hold point of a segment that is a single wait. */
const END = { actionIndex: null, marker: null };

const unrecorded = (id: string, voiceMs: number | null, more: Partial<NarrationSegmentOptions> = {}): NarrationSegmentOptions =>
  ({ id, voice: voiceMs === null ? { state: 'missing' } : { durationMs: voiceMs }, recording: false, ...more });

// ---- SC-008 -----------------------------------------------------------------------------------------------------------

describe('SC-008: voice first', () => {
  it('voice for two of three segments', async () => {
    // first: 8200 + 300 ms in 5500 ms, 3000 ms over the marker, the second wait and the end. second: 5700 + 300 ms in
    // 5000 ms, 1000 ms at the end.
    const project = await buildNarrationProject(temp.path, [
      unrecorded('first', 8200, { actions: [wait(2500), marker('mid'), wait(500), note(300), wait(2500)] }),
      unrecorded('second', 5700),
      unrecorded('third', null),
    ]);
    const rig = rigOn(project);
    const result = ran(await runOn(rig));
    expect(result.exitCode).toBe(0);
    expect(outcomes(result)).toEqual({ first: 'completed', second: 'completed', third: 'completed' });
    expect(result.record.warnings).toEqual([]);

    const first = logOf(project, 'first');
    expect(first.narrationTiming).toMatchObject({ narrationSegmentId: 'first_voice', voiceState: 'current',
      voiceDurationMs: 8200, source: 'voice',
      holdPoints: [{ actionIndex: 1, marker: 'mid' }, { actionIndex: 2, marker: null }, END],
      holds: [{ actionIndex: 1, holdMs: 1000 }, { actionIndex: 2, holdMs: 1000 }, { actionIndex: null, holdMs: 1000 }] });
    expect(logOf(project, 'second').narrationTiming).toMatchObject({ voiceState: 'current', voiceDurationMs: 5700,
      source: 'voice', holds: [{ actionIndex: null, holdMs: 1000 }] });
    expect(logOf(project, 'third').narrationTiming).toEqual({ narrationSegmentId: 'third_voice', voiceState: 'missing',
      source: 'file', reason: 'no_current_voice', holdPoints: [END], holds: [] });

    // The host got the shifted schedule, and the log's times are the shifted ones.
    const start = first.take?.contentStartSample ?? Number.NaN;
    const notes = (rig.host.sessions[0]?.uploads ?? []).flatMap((u) => u.entries
      .filter((e) => e.kind === 'noteOn' || e.kind === 'noteOff')
      .map((e) => [e.kind, Number(u.baseSample) + Number(e.sample) - start]));
    expect(notes).toEqual([['noteOn', 5000 * 48], ['noteOff', 5300 * 48]]);
    expect(first.actions.map((a) => [a.cursorMs, a.sample])).toEqual([[0, 0], [2500, 2500 * 48], [3500, 3500 * 48],
      [5000, 5000 * 48], [5000, 5000 * 48]]);
    const content = first.capture?.content;
    expect((content?.endSample ?? 0) - (content?.startSample ?? 0)).toBe(8500 * 48);

    // The recording needs no freeze.
    const fit = await createNarrationImporter().fit(await project.open());
    const segments = fit.items.flatMap((i) => (i.kind === 'segment' ? [i] : []));
    expect(segments.map((s) => [s.segmentId, s.result, s.holds]))
      .toEqual([['first', 'fits', []], ['second', 'fits', []], ['third', 'no_voice', []]]);
  });

  it("live_bound records with the file's timing", async () => {
    // second: 15700 + 300 ms in 5000 ms is 11000 ms at one hold point.
    const project = await buildNarrationProject(temp.path, [
      unrecorded('first', 4000), unrecorded('second', 15_700), unrecorded('third', 4000)]);
    const result = ran(await runOn(rigOn(project)));
    expect(result.exitCode).toBe(0);
    expect(result.record.state).toBe('completed');
    expect(outcomes(result)).toEqual({ first: 'completed', second: 'completed', third: 'completed' });
    expect(result.record.warnings).toEqual([{ name: 'narration_does_not_fit', segmentId: 'second',
      message: "the narration needs 16000 ms, the segment has 5000 ms and live holds can add 10000 ms: recorded with the file's timing" }]);
    const log = logOf(project, 'second');
    expect(log.narrationTiming).toMatchObject({ voiceState: 'current', source: 'file', reason: 'live_bound', holds: [] });
    expect(log.warnings).toEqual(result.record.warnings);
    const content = log.capture?.content;
    expect((content?.endSample ?? 0) - (content?.startSample ?? 0)).toBe(5000 * 48);
  });

  it("the loaded plugin's tail removes a marker", async () => {
    // 15000 ms more than the content. The note ends at 500 ms: a tail of 3000 ms still sounds at the marker, stage 1's
    // assumed 2000 ms does not.
    const project = await buildNarrationProject(temp.path, [
      unrecorded('only', 21_000, { actions: [note(500), wait(3000), marker('mid'), wait(3000)] })]);
    expect((await outlineOn(project)).segments[0]?.narration).toMatchObject({ source: 'voice',
      holdPoints: [{ actionIndex: 2, marker: 'mid' }, END] });

    const rig = rigOn(project, { host: { tailSamples: '144000' } });
    const result = ran(await runOn(rig));
    expect(result.exitCode).toBe(0);
    expect(outcomes(result)).toEqual({ only: 'completed' });
    expect(narrationWarnings(result.record.warnings).map((w) => w.segmentId)).toEqual(['only']);
    expect(logOf(project, 'only').narrationTiming).toMatchObject({ source: 'file', reason: 'live_bound',
      holdPoints: [END], holds: [] });
    expect(rig.host.sessions.map((s) => s.exited)).toEqual([true]);
    expect(rig.host.sessions[0]?.received.map((m) => m.method)).toContain('host.shutdown');
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });

  it('segment_limit', async () => {
    // 3000 ms more than 118000 ms of content is within the live bound and past 120000 ms.
    const project = await buildNarrationProject(temp.path, [unrecorded('only', 121_000, { contentMs: 118_000 })]);
    const result = ran(await runOn(rigOn(project)));
    expect(result.exitCode).toBe(0);
    expect(outcomes(result)).toEqual({ only: 'completed' });
    expect(narrationWarnings(result.record.warnings).map((w) => w.segmentId)).toEqual(['only']);
    expect(logOf(project, 'only').narrationTiming).toMatchObject({ source: 'file', reason: 'segment_limit', holds: [] });
  });

  it('timeline_limit is the same with --segment', async () => {
    // The file ends at 7670000 ms. second and third need 6000 ms each, and only one of them fits below 7680000 ms.
    const project = await buildNarrationProject(temp.path, [
      unrecorded('first', null),
      unrecorded('second', 10_700, { startTimeMs: 7_660_000 }),
      unrecorded('third', 11_000),
    ]);
    const full = ran(await runOn(rigOn(project)));
    expect(full.exitCode).toBe(0);
    const timings = ['second', 'third'].map((id) => logOf(project, id).narrationTiming);
    expect(timings[0]).toMatchObject({ source: 'voice', holds: [{ actionIndex: null, holdMs: 6000 }] });
    expect(timings[1]).toMatchObject({ source: 'file', reason: 'timeline_limit', holds: [] });

    // third alone: second's holds still count, though second is not selected.
    const alone = ran(await runOn(rigOn(project), segmentOf('third')));
    expect(alone.exitCode).toBe(0);
    expect(outcomes(alone)).toEqual({ third: 'completed' });
    expect(logOf(project, 'third').narrationTiming).toEqual(timings[1]);
    expect(alone.record.warnings).toEqual(full.record.warnings);
    expect(alone.record.warnings.map((w) => w.segmentId)).toEqual(['third']);
  });

  it('dry run writes nothing', async () => {
    const project = await buildNarrationProject(temp.path, [
      unrecorded('first', 7700), unrecorded('second', 15_700), unrecorded('third', null)]);
    const before = listTree(temp.path);
    const rig = rigOn(project);
    const result = await runOn(rig, { dryRun: true });
    if (result.kind !== 'dry_run') throw new Error(`expected a dry run, got ${result.kind}`);
    expect(result.exitCode).toBe(0);
    expect(result.outline.segments.map((s) => [s.id, s.durationMs, s.narration.source, s.narration.reason,
      s.narration.voiceState, s.narration.holds])).toEqual([
      ['first', 8000, 'voice', undefined, 'current', [{ actionIndex: null, holdMs: 3000 }]],
      ['second', 5000, 'file', 'live_bound', 'current', []],
      ['third', 5000, 'file', 'no_current_voice', 'missing', []],
    ]);
    expect(result.outline.warnings.map((w) => [w.name, w.segmentId])).toEqual([['narration_does_not_fit', 'second']]);
    expect(rig.voiceTimingsCalls()).toBe(1);
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls).toHaveLength(0);
    expect(rig.timeline).toEqual([]);
    expect(fs.existsSync(lockFile(project))).toBe(false);
    expect(listTree(temp.path)).toEqual(before);

    // Only the named segments are outlined and warned about, and the run gives the same warning.
    const first = await outlineOn(project, segmentOf('first'));
    expect(first.segments.map((s) => s.id)).toEqual(['first']);
    expect(first.warnings).toEqual([]);
    expect(ran(await runOn(rigOn(project), segmentOf('second'))).record.warnings).toEqual(result.outline.warnings);
  });

  it.each([
    ['a shorter voice keeps the take', 3000, 'fits', 'kept'],
    ['1200 ms more keeps the take', 5900, 'fits', 'kept'],
    ['5000 ms more, which live holds fit, records again', 9700, 'needs_rerecording', 'completed'],
    ['11000 ms more, which nothing fits, keeps the take', 15_700, 'does_not_fit', 'kept'],
  ] as const)('--resume keeps or records again: %s', async (_name, voiceMs, before, outcome) => {
    const project = await buildNarrationProject(temp.path, ['first', 'second', 'third'].map((id) =>
      ({ id, recording: { holds: [] } })));
    await project.replaceVoice('second', voiceMs);
    expect(await fitResult(project, 'second')).toBe(before);
    const rig = rigOn(project);
    const result = ran(await runOn(rig, { mode: 'resume' }));
    expect(result.exitCode).toBe(0);
    expect(outcomes(result)).toEqual({ first: 'kept', second: outcome, third: 'kept' });
    expect(rig.capture.calls.filter((c) => c.method === 'start')).toHaveLength(outcome === 'kept' ? 0 : 1);
    // A kept take that does not fit is not recorded, so the run says nothing about it.
    expect(result.record.warnings).toEqual([]);
    expect(rig.voiceTimingsCalls()).toBe(1);
    if (outcome === 'completed') expect(await fitResult(project, 'second')).toBe('fits');
  });

  it('after live_bound, a shorter voice that live holds fit is recorded again by --resume', async () => {
    const project = await buildNarrationProject(temp.path, [unrecorded('first', 15_700), unrecorded('second', 4000)]);
    expect(ran(await runOn(rigOn(project))).exitCode).toBe(0);
    expect(logOf(project, 'first').narrationTiming?.reason).toBe('live_bound');
    expect(await fitResult(project, 'first')).toBe('does_not_fit');

    await project.replaceVoice('first', 9700);
    expect(await fitResult(project, 'first')).toBe('needs_rerecording');
    const result = ran(await runOn(rigOn(project), { mode: 'resume' }));
    expect(result.exitCode).toBe(0);
    expect(outcomes(result)).toEqual({ first: 'completed', second: 'kept' });
    expect(logOf(project, 'first').narrationTiming).toMatchObject({ source: 'voice',
      holds: [{ actionIndex: null, holdMs: 5000 }] });
    expect(await fitResult(project, 'first')).toBe('fits');
  });

  it('--resume records a segment again whose log cannot be read, and keeps the others', async () => {
    const project = await buildNarrationProject(temp.path, ['first', 'second', 'third'].map((id) =>
      ({ id, recording: { holds: [] } })));
    // Recorded and current, but not a log this build reads: what a raised schemaVersion leaves behind.
    const relative = expectedPath('execution-log', 'second');
    fs.writeFileSync(path.join(project.dir, relative), '{ "schemaVersion": 99 }\n');
    await (await project.open()).pm.record({ kind: 'execution-log', key: 'second', path: relative });

    const result = ran(await runOn(rigOn(project), { mode: 'resume' }));
    expect(result.exitCode).toBe(0);
    expect(outcomes(result)).toEqual({ first: 'kept', second: 'completed', third: 'kept' });
  });

  it('voice_first_off', async () => {
    // first needs 2300 ms more, which one freeze hold covers; second 4000 ms, which it does not.
    const project = await buildNarrationProject(temp.path, [unrecorded('first', 7000), unrecorded('second', 9000)]);
    const result = ran(await runOn(rigOn(project, { voiceFirst: false })));
    expect(result.exitCode).toBe(0);
    expect(result.record.warnings).toEqual([]);
    expect(logOf(project, 'first').narrationTiming).toMatchObject({ voiceState: 'current', source: 'file',
      reason: 'voice_first_off', holds: [] });
    expect(logOf(project, 'second').narrationTiming).toMatchObject({ source: 'voice',
      holds: [{ actionIndex: null, holdMs: 4000 }] });
  });

  it('a switch option is a usage error', async () => {
    for (const option of ['--voice-first', '--no-voice-first', '--no-holds']) {
      let stderr = '';
      const code = await runCli(['run', 'p', '--host', 'h.exe', option], { cwd: temp.path, env: process.env,
        stdout: () => undefined, stderr: (text) => {
          stderr += text;
        } });
      expect(code, option).toBe(2);
      expect(stderr).toContain(`unknown option '${option}'`);
    }
  });

  it('a Phase 10 log still reads', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'first', recording: { narrationTiming: false } },
      { id: 'second', recording: { narrationTiming: false } },
      unrecorded('third', 4000),
    ]);
    expect(logOf(project, 'first').narrationTiming).toBeUndefined();
    const result = ran(await runOn(rigOn(project), { mode: 'resume' }));
    expect(result.exitCode).toBe(0);
    expect(outcomes(result)).toEqual({ first: 'kept', second: 'kept', third: 'completed' });
    expect(logOf(project, 'third').narrationTiming?.source).toBe('voice');
  });
});

// ---- FR-022, PD3 --------------------------------------------------------------------------------------------------------

describe('onWarning (FR-022, PD3)', () => {
  const twoThatDoNotFit = (): Promise<NarrationTestProject> => buildNarrationProject(temp.path, [
    unrecorded('first', 15_700), unrecorded('second', 4000), unrecorded('third', 16_000)]);

  it('onWarning is called once per selected segment that does not fit, before the first take_started', async () => {
    const rig = rigOn(await twoThatDoNotFit(), {
      capture: { attempts: [{ fail: { at: 'finish', category: 'frames_dropped' } }] } });
    const result = ran(await runOn(rig));
    expect(result.exitCode).toBe(0);
    expect(result.record.segments[0]?.attempts).toHaveLength(2);
    const order = rig.timeline.flatMap((e) => {
      if (e.type === 'onWarning') return [`warning ${String(e.warning.segmentId)}`];
      return e.type === 'take_started' ? ['take_started'] : [];
    });
    expect(order).toEqual(['warning first', 'warning third', ...Array<string>(4).fill('take_started')]);
    expect(narrationWarnings(result.record.warnings).map((w) => w.segmentId)).toEqual(['first', 'third']);
  });

  it('an unselected one gives no warning', async () => {
    const rig = rigOn(await twoThatDoNotFit());
    const result = ran(await runOn(rig, segmentOf('second')));
    expect(result.exitCode).toBe(0);
    expect(rig.timeline.filter((e) => e.type === 'onWarning')).toEqual([]);
    expect(result.record.warnings).toEqual([]);
  });
});

// ---- FR-019, PD11, PD14 -------------------------------------------------------------------------------------------------

describe('the voices of a run (FR-019, PD11, PD14)', () => {
  it("a voice recorded between the inputs' read and the lock keeps its entry", async () => {
    const project = await buildNarrationProject(temp.path, [unrecorded('first', null), unrecorded('second', null)]);
    // The run looks at the lock after it has read its inputs and before it takes the lock.
    let recorded = false;
    const rig = rigOn(project, { deps: { fs: { ...nodeEngineFs, readFile: async (file) => {
      if (!recorded && path.basename(file) === 'run.lock') {
        recorded = true;
        await project.replaceVoice('first', 7700);
      }
      return nodeEngineFs.readFile(file);
    } } } });
    const result = ran(await runOn(rig));
    expect(recorded).toBe(true);
    expect(result.exitCode).toBe(0);
    const { pm } = await project.open();
    expect((await pm.status()).lines.find((l) => l.kind === 'voice-audio' && l.key === 'first_voice')?.state).toBe('current');
    // And the run was timed by it.
    expect(logOf(project, 'first').narrationTiming).toMatchObject({ source: 'voice',
      holds: [{ actionIndex: null, holdMs: 3000 }] });
  });

  it('voiceTimings is called exactly once', async () => {
    const project = await buildNarrationProject(temp.path, [unrecorded('first', 7700), unrecorded('second', 4000)]);
    // Two segments and a retry.
    const rig = rigOn(project, { capture: { attempts: [{ fail: { at: 'finish', category: 'frames_dropped' } }] } });
    expect(ran(await runOn(rig)).exitCode).toBe(0);
    expect(rig.voiceTimingsCalls()).toBe(1);
    const dry = rigOn(project);
    expect((await runOn(dry, { dryRun: true })).kind).toBe('dry_run');
    expect(dry.voiceTimingsCalls()).toBe(1);
  });

  it('a run refused by a precondition asks for no voice', async () => {
    const project = await buildNarrationProject(temp.path, [unrecorded('first', 7700)]);
    const noRecorder = rigOn(project, { capture: { preflight: { ok: false, category: 'recorder_unavailable',
      message: 'scripted: no ffmpeg' } } });
    expect(ran(await runOn(noRecorder)).record.reason).toBe('recorder_unavailable');
    expect(noRecorder.voiceTimingsCalls()).toBe(0);

    fs.appendFileSync(project.paths.snapshot, '\n');
    const notCurrent = rigOn(project);
    expect(ran(await runOn(notCurrent)).record.reason).toBe('input_not_current');
    expect(notCurrent.voiceTimingsCalls()).toBe(0);
    expect([...noRecorder.host.spawns, ...notCurrent.host.spawns]).toEqual([]);
  });
});
