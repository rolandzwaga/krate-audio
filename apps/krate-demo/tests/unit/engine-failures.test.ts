// The failure model at the attempt and segment level (specs/krate-demo-phase10/spec.md DS6, DS7, FR-039 to FR-046,
// FR-071, SC-004, SC-010, SC-012, SC-028; plan section 3.5, section 3.9's error table, Q1 as ruled 2026-12-19; tasks.md
// T040). Every case runs `runSegmentWithRetries` on a `RunContext` from `makeRunContext` (the fake engine host, the
// scripted capture, vitest fake timers), the run prepared as `runEngine` leaves it before its first segment.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { CaptureRefusal } from '../../src/capture/errors.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import type { FailureCategory } from '../../src/capture/types.ts';
import { runExitCode } from '../../src/engine/categories.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { readRunRecord } from '../../src/engine/jobs.ts';
import type { RunRecord } from '../../src/engine/jobs.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import { driveEngine, makeRunContext, prepareTestRun, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import type { FakeEngineSession } from '../helpers/fake-engine-host.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p10-failures-');
const track = useEngineHarness();

const THE_MASS = 0;
const BASS_MORPH = 1;
const GLIDE_LINE = 2;
const IN_PROGRESS = ['starting', 'recording', 'finishing'];
/** A transport sample inside every segment's content (content starts 1.5 s after the loop, at 48 kHz). */
const MID_TAKE_SAMPLE = 48000 * 3;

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

function runSegment(rc: TestRunContext, i: number, each?: () => void | Promise<void>): Promise<SegmentRunResult> {
  return driveEngine(runSegmentWithRetries(rc.ctx, i), each);
}

function logOf(result: SegmentRunResult, k = 0): ExecutionLog {
  const log = at(result.attempts, k).log;
  if (log === null) throw new Error(`attempt ${String(k)} has no log`);
  return log;
}

function methods(fake: FakeEngineSession, from = 0): string[] {
  return fake.received.slice(from).map((m) => m.method);
}

async function runRecord(rc: TestRunContext): Promise<RunRecord> {
  await rc.ctx.journal.flush();
  return readRunRecord(fs.readFileSync(rc.ctx.journal.recordPath, 'utf8'));
}

function attemptDirs(rc: TestRunContext, segmentId: string): string[] {
  const dir = path.join(rc.ctx.projectDir, 'execution', 'segments', segmentId, 'attempts');
  return fs.existsSync(dir) ? fs.readdirSync(dir) : [];
}

function wrapWith(override: (host: HostAdapter) => Partial<HostAdapter>): (host: HostAdapter) => HostAdapter {
  return (host) => {
    const replaced = override(host);
    return new Proxy(host, {
      get(target, prop, receiver) {
        if (Object.hasOwn(replaced, prop)) return (replaced as Record<string | symbol, unknown>)[prop];
        const value: unknown = Reflect.get(target, prop, receiver);
        return typeof value === 'function' ? (value as (...a: unknown[]) => unknown).bind(target) : value;
      },
    });
  };
}

/** The exit code of a run of `results` (DS6 precedence), as `runEngine` computes it. */
function exitOf(results: readonly SegmentRunResult[]): number {
  return runExitCode({
    aborted: results.some((r) => r.outcome === 'aborted'),
    precondition: results.some((r) => r.failure?.category === 'precondition_failed'),
    validationFailed: false,
    anyFailed: results.some((r) => r.outcome === 'failed'),
  });
}

/**
 * FR-043 / SC-010 on the session the failed attempt ran on: alive with the loop stopped, no note sounding and the
 * baseline state, or ended with the outcome `crashed` or `killed` (read from the run record's embedded session record).
 */
async function expectInvariant(rc: TestRunContext, sessionNumber: number): Promise<void> {
  const session = at(rc.ctx.sessions, sessionNumber - 1);
  const fake = at(rc.host.sessions, sessionNumber - 1);
  if (session.ended) {
    const entry = at((await runRecord(rc)).hostSessions, sessionNumber - 1);
    expect(['crashed', 'killed', 'hung']).toContain(entry.record?.outcome);
    expect(fake.exited).toBe(true);
    return;
  }
  expect(fake.exited).toBe(false);
  expect(fake.stateHash()).toBe(session.baselineSha256);
  expect(fake.soundingNotes()).toHaveLength(0);
  expect(fake.core.sampleClock().processing).toBe(false);
}

/** FR-042's order on the wire after `from`: schedule.clear before transport.panic before process.stop. */
function expectCleanupOrder(fake: FakeEngineSession, from: number): void {
  const sent = methods(fake, from);
  const order = ['schedule.clear', 'transport.panic', 'process.stop'].map((m) => sent.indexOf(m));
  expect(order.every((i) => i >= 0)).toBe(true);
  expect(order).toEqual([...order].sort((a, b) => a - b));
}

// ---- Q1: engine defects --------------------------------------------------------------------------------------------

describe('engine_defect (Q1)', () => {
  it('CaptureRefusal from start is engine_defect', async () => {
    let starts = 0;
    const rc = await context({
      cfg: { retries: 3 },
      wrapCapture: (capture): CaptureController => ({
        ...capture,
        start: (take) => {
          starts += 1;
          return starts === 1
            ? Promise.reject(new CaptureRefusal('take_in_progress', 'refused by the test'))
            : capture.start(take);
        },
        finish: (c) => capture.finish(c),
        abort: (r) => capture.abort(r),
        status: () => capture.status(),
        preflight: (e) => capture.preflight(e),
        onEvent: (l) => capture.onEvent(l),
      }),
    });
    const first = await runSegment(rc, THE_MASS);
    expect(first.outcome).toBe('failed');
    expect(first.failure?.category).toBe('engine_defect');
    expect(first.attempts).toHaveLength(1);
    expect(first.runEnding).toBe(false);
    const fake = at(rc.host.sessions, 0);
    expect(methods(fake)).toContain('schedule.clear');
    expect(methods(fake)).toContain('transport.panic');
    expect(fake.exited).toBe(true); // host.abort after the cleanup
    expect(at(rc.ctx.sessions, 0).ended).toBe(true);
    const later = [await runSegment(rc, BASS_MORPH), await runSegment(rc, GLIDE_LINE)];
    expect(later.map((r) => r.outcome)).toEqual(['completed', 'completed']);
    expect(rc.host.sessions).toHaveLength(2);
    expect(exitOf([first, ...later])).toBe(4);
    expect(logOf(first).category).toBe('engine_defect');
  });

  it('a transition-count mismatch is engine_defect', async () => {
    let uploads = 0;
    const rc = await context({
      cfg: { retries: 3 },
      wrapHost: wrapWith((host) => ({
        uploadSchedule: async (items, o) => {
          uploads += 1;
          const summary = await host.uploadSchedule(items, o);
          return uploads === 1 ? { ...summary, transitions: summary.transitions.slice(1) } : summary;
        },
      })),
    });
    const first = await runSegment(rc, THE_MASS);
    expect(first.failure?.category).toBe('engine_defect');
    expect(first.attempts).toHaveLength(1);
    expect(at(rc.host.sessions, 0).exited).toBe(true);
    const later = await runSegment(rc, BASS_MORPH);
    expect(later.outcome).toBe('completed');
    expect(exitOf([first, later])).toBe(4);
  });
});

// ---- SC-004 and SC-010 -------------------------------------------------------------------------------------------

interface FailureCase {
  readonly name: string;
  readonly segment: number;
  readonly overrides: RunContextOverrides;
  readonly outcome: SegmentRunResult['outcome'];
  readonly category: string | null;
  readonly reason?: string;
  /** The attempt whose session the invariant is read on (0-based). */
  readonly failedAttempt: number;
  readonly attempts: number;
  readonly cleanupOnWire: boolean;
  readonly exit: number;
}

let captures = 0;
const FAILURE_CASES: readonly FailureCase[] = [
  { name: 'capture failure retried once then capture_failed', segment: THE_MASS,
    overrides: { capture: { attempts: [{ fail: { at: 'finish', category: 'recorder_exited' } },
      { fail: { at: 'finish', category: 'recorder_exited' } }] } },
    outcome: 'failed', category: 'capture_failed', reason: 'recorder_exited', failedAttempt: 1, attempts: 2,
    cleanupOnWire: true, exit: 4 },
  { name: 'action timeout', segment: GLIDE_LINE, overrides: { host: { presetLoadDelayMs: 400 } },
    outcome: 'failed', category: 'action_failed', failedAttempt: 0, attempts: 1, cleanupOnWire: true, exit: 4 },
  { name: 'host crash', segment: THE_MASS, overrides: { capturePerTake: true,
    host: { crashAtSample: [MID_TAKE_SAMPLE, null] } },
    outcome: 'completed', category: null, failedAttempt: 0, attempts: 2, cleanupOnWire: false, exit: 0 },
  { name: 'failed precondition', segment: THE_MASS, overrides: {}, outcome: 'not_run', category: 'precondition_failed',
    reason: 'demo_file_changed', failedAttempt: -1, attempts: 0, cleanupOnWire: false, exit: 6 },
  { name: 'editor unavailable on open', segment: THE_MASS, overrides: { host: { editorOpenError: true } },
    outcome: 'failed', category: 'editor_unavailable', reason: 'open', failedAttempt: 0, attempts: 1,
    cleanupOnWire: false, exit: 4 },
  { name: 'editor unavailable on close', segment: THE_MASS, overrides: { host: { editorCloseError: true } },
    outcome: 'completed', category: null, failedAttempt: 0, attempts: 1, cleanupOnWire: false, exit: 0 },
  { name: 'entry_state_failed', segment: THE_MASS, overrides: {
    wrapHost: wrapWith((host) => ({
      captureState: async () => {
        captures += 1;
        const blob = await host.captureState();
        return captures === 2 ? { ...blob, component: { ...blob.component, sha256: 'e'.repeat(64) } } : blob;
      },
    })) },
  outcome: 'failed', category: 'entry_state_failed', failedAttempt: 0, attempts: 1, cleanupOnWire: true, exit: 4 },
];

describe('failure cases (SC-004, SC-010)', () => {
  describe.each(FAILURE_CASES)('$name', (c) => {
    it('invariant after every failure case', async () => {
      captures = 0;
      const rc = await context(c.overrides);
      if (c.category === 'precondition_failed') fs.appendFileSync(rc.ctx.demoFilePath, '\n');
      const result = await runSegment(rc, c.segment);
      expect(result.outcome).toBe(c.outcome);
      expect(result.attempts).toHaveLength(c.attempts);
      if (c.category === null) expect(result.failure).toBeUndefined();
      else expect(result.failure).toMatchObject({ category: c.category, ...(c.reason === undefined ? {} : { reason: c.reason }) });
      expect(exitOf([result])).toBe(c.exit);
      expect(IN_PROGRESS).not.toContain(rc.capture.status().state);

      if (c.failedAttempt >= 0) {
        const attempt = at(result.attempts, c.failedAttempt);
        const log = attempt.log;
        if (log === null) throw new Error('no log');
        const fake = at(rc.host.sessions, log.hostSessionNumber - 1);
        if (c.cleanupOnWire) {
          // Steps 1 and 2 go out in one turn: the last schedule.clear is followed at once by transport.panic; when the
          // loop still ran (the live action's failure), process.stop comes after them.
          const sent = methods(fake);
          const clear = sent.lastIndexOf('schedule.clear');
          expect(clear).toBeGreaterThan(-1);
          expect(sent[clear + 1]).toBe('transport.panic');
          if (c.category === 'action_failed') expectCleanupOrder(fake, clear);
        }
        await expectInvariant(rc, log.hostSessionNumber);
      } else {
        expect(rc.host.sessions.every((s) => !s.exited)).toBe(true);
        await expectInvariant(rc, 1);
      }

      const record = await runRecord(rc);
      const entry = record.segments.find((s) => s.id === at(rc.ctx.compiled.segments, c.segment).id);
      expect(entry?.outcome).toBe(c.outcome);
      expect(entry?.category ?? null).toBe(c.category);
    });
  });

  it('editor unavailable on close: the warning, and the session aborted after promotion', async () => {
    const rc = await context({ host: { editorCloseError: true } });
    const result = await runSegment(rc, THE_MASS);
    expect(result.outcome).toBe('completed');
    expect(logOf(result).warnings.map((w) => w.name)).toEqual(['editor_unavailable_close']);
    expect(rc.ctx.warnings.map((w) => w.name)).toEqual(['editor_unavailable_close']);
    expect(rc.ctx.pm.entries().filter((e) => e.key === 'the_mass').map((e) => e.kind).sort())
      .toEqual(['execution-log', 'plugin-audio', 'screen-recording']);
    expect(at(rc.ctx.sessions, 0).ended).toBe(true);
    const next = await runSegment(rc, BASS_MORPH);
    expect(next.outcome).toBe('completed'); // the new session's close is refused too: the same warning again
    expect(rc.host.sessions).toHaveLength(2);
    expect(rc.ctx.warnings.map((w) => w.segmentId)).toEqual(['the_mass', 'bass_morph']);
  });
});

// ---- SC-012: retry classes ---------------------------------------------------------------------------------------

describe('retry classes (SC-012)', () => {
  const capture = (category: FailureCategory, times: number): RunContextOverrides => ({
    capture: { attempts: Array.from({ length: times }, () => ({ fail: { at: 'finish' as const, category } })) },
  });

  it.each([
    ['frames_dropped retried', capture('frames_dropped', 1), 2, 'completed'],
    ['recorder_killed retried', capture('recorder_killed', 1), 2, 'completed'],
    ['audio_invalid not retried', capture('audio_invalid', 1), 1, 'failed'],
    ['output_unreadable not retried', capture('output_unreadable', 1), 1, 'failed'],
  ] as const)('%s', async (_name, overrides, dirs, outcome) => {
    const rc = await context(overrides);
    const result = await runSegment(rc, THE_MASS);
    expect(result.outcome).toBe(outcome);
    expect(attemptDirs(rc, 'the_mass')).toHaveLength(dirs);
    expect(result.attempts.map((a) => a.countsAsRetry)).toEqual(dirs === 2 ? [false, true] : [false]);
    if (dirs === 2) expect(rc.events.filter((e) => e.type === 'retry_scheduled')).toHaveLength(1);
  });

  it('action_failed not retried', async () => {
    const rc = await context({ host: { presetLoadDelayMs: 400 }, cfg: { retries: 3 } });
    const result = await runSegment(rc, GLIDE_LINE);
    expect(result.failure?.category).toBe('action_failed');
    expect(attemptDirs(rc, 'glide_line')).toHaveLength(1);
    expect(rc.events.filter((e) => e.type === 'retry_scheduled')).toHaveLength(0);
  });
});

// ---- SC-028: host sessions -----------------------------------------------------------------------------------------

describe('host sessions (SC-028)', () => {
  it('crash once then completes', async () => {
    const rc = await context({ capturePerTake: true,
      host: { crashAtSample: [MID_TAKE_SAMPLE, null], baselineBySession: ['one', 'two'] } });
    const result = await runSegment(rc, THE_MASS);
    expect(result.outcome).toBe('completed');
    expect(rc.host.spawns).toHaveLength(2);
    expect(attemptDirs(rc, 'the_mass')).toHaveLength(2);
    expect(at(result.attempts, 0).failure).toMatchObject({ category: 'host_failed', reason: 'crashed' });
    const [s1, s2] = [at(rc.ctx.sessions, 0), at(rc.ctx.sessions, 1)];
    expect(s1.baselineSha256).not.toBe(s2.baselineSha256);
    expect(logOf(result, 0).entry.baselineSha256).toBe(s1.baselineSha256);
    expect(logOf(result, 1).entry.baselineSha256).toBe(s2.baselineSha256);
    expect(logOf(result, 0).hostSessionNumber).toBe(1);
    expect(logOf(result, 1).hostSessionNumber).toBe(2);
    const record = await runRecord(rc);
    expect(at(record.hostSessions, 0).record?.outcome).toBe('crashed');
    expect(at(record.hostSessions, 0).endedAt).toEqual(expect.any(String));
    expect(at(record.hostSessions, 1).record).toBeNull();
  });

  it('crash every attempt', async () => {
    const rc = await context({ capturePerTake: true, host: { crashAtSample: [MID_TAKE_SAMPLE, MID_TAKE_SAMPLE, null] } });
    const first = await runSegment(rc, THE_MASS);
    expect(first.outcome).toBe('failed');
    expect(first.failure).toMatchObject({ category: 'host_failed', reason: 'crashed' });
    expect(first.attempts).toHaveLength(2);
    expect(attemptDirs(rc, 'the_mass')).toHaveLength(2);
    const record = await runRecord(rc);
    expect(record.hostSessions.slice(0, 2).map((s) => s.record?.outcome)).toEqual(['crashed', 'crashed']);
    const next = await runSegment(rc, BASS_MORPH);
    expect(next.outcome).toBe('completed');
    expect(logOf(next).hostSessionNumber).toBe(3);
    expect(rc.host.spawns).toHaveLength(3);
    expect(exitOf([first, next])).toBe(4);
  });

  it('hung and killed retried', async () => {
    const rc = await context({ capturePerTake: true, host: { hangAt: [MID_TAKE_SAMPLE, null] } });
    const result = await runSegment(rc, THE_MASS);
    expect(result.outcome).toBe('completed');
    expect(at(result.attempts, 0).failure).toMatchObject({ category: 'host_failed', reason: 'hung' });
    expect(rc.host.spawns).toHaveLength(2);
    expect(at((await runRecord(rc)).hostSessions, 0).record?.outcome).toBe('hung');
  });

  it('retries 0', async () => {
    const rc = await context({ capturePerTake: true, cfg: { retries: 0 }, host: { crashAtSample: [MID_TAKE_SAMPLE, null] } });
    const result = await runSegment(rc, THE_MASS);
    expect(result.outcome).toBe('failed');
    expect(result.attempts).toHaveLength(1);
    expect(rc.host.spawns).toHaveLength(1);
    expect(exitOf([result])).toBe(4);
  });

  it('bundle changed before the retry session', async () => {
    let rcRef: TestRunContext | undefined = undefined;
    const rc = await context({ capturePerTake: true, host: { crashAtSample: [MID_TAKE_SAMPLE, null] },
      capture: { attempts: [{ onStart: () => {
        const ctx = rcRef?.ctx;
        if (ctx === undefined) return;
        const file = fs.readdirSync(ctx.bundlePath, { recursive: true, withFileTypes: true }).find((e) => e.isFile());
        if (file !== undefined) fs.appendFileSync(path.join(file.parentPath, file.name), 'changed\n');
      } }] } });
    rcRef = rc;
    const result = await runSegment(rc, THE_MASS);
    expect(result.outcome).toBe('not_run');
    expect(result.runEnding).toBe(true);
    expect(result.failure).toMatchObject({ category: 'precondition_failed', reason: 'plugin_build_changed' });
    expect(result.attempts).toHaveLength(1);
    expect(at(result.attempts, 0).failure?.category).toBe('host_failed');
    expect(rc.host.spawns).toHaveLength(1);
    expect(exitOf([result])).toBe(6);
    const entry = (await runRecord(rc)).segments.find((s) => s.id === 'the_mass');
    expect(entry?.outcome).toBe('not_run');
    expect(entry?.attempts.map((a) => a.outcome)).toEqual(['failed']);
  });
});

// ---- FR-071, FR-040, FR-041 --------------------------------------------------------------------------------------

describe('cleanup and entry failures', () => {
  it('editor close failure in cleanup aborts the session', async () => {
    const rc = await context({ host: { editorCloseError: true },
      capture: { attempts: [{ fail: { at: 'finish', category: 'audio_invalid' } }] } });
    const result = await runSegment(rc, THE_MASS);
    expect(result.failure).toMatchObject({ category: 'capture_failed', reason: 'audio_invalid' });
    const log = logOf(result);
    expect(log.cleanup.editorClosed.result).toBe('failed');
    expect(log.cleanup.stateReset.result).toBe('skipped');
    expect(at(rc.ctx.sessions, 0).ended).toBe(true);
    expect(at(rc.host.sessions, 0).exited).toBe(true);
    expect(at((await runRecord(rc)).hostSessions, 0).record?.outcome).toBe('killed');
  });

  it('editor unavailable on open: a finding at /segments/<i> naming the host error (FR-071)', async () => {
    const rc = await context({ host: { editorOpenError: true }, cfg: { retries: 3 } });
    const result = await runSegment(rc, BASS_MORPH);
    expect(result.failure).toMatchObject({ category: 'editor_unavailable', reason: 'open', path: '/segments/1' });
    expect(result.attempts).toHaveLength(1);
    // The fake host's refusal: name `editor_unavailable`, message `editor_unavailable` (fake-host-core.ts replyError).
    const expected = [{ ruleId: 'editor_unavailable', severity: 'error', path: '/segments/1',
      value: { name: 'editor_unavailable', message: 'editor_unavailable' },
      allowed: { description: expect.any(String) as unknown },
      fixHint: expect.stringMatching(/retry/i) as unknown,
      message: expect.stringContaining('editor_unavailable: editor_unavailable') as unknown }];
    expect(logOf(result).findings).toEqual(expected);
    expect((await runRecord(rc)).findings).toEqual(expected);
  });

  it('entry_state_failed runs no action, later segments run', async () => {
    let n = 0;
    const rc = await context({ wrapHost: wrapWith((host) => ({
      captureState: async () => {
        n += 1;
        const blob = await host.captureState();
        return n === 2 ? { ...blob, component: { ...blob.component, sha256: 'd'.repeat(64) } } : blob;
      },
    })) });
    const result = await runSegment(rc, THE_MASS);
    expect(result.failure).toMatchObject({ category: 'entry_state_failed', path: '/segments/0' });
    const log = logOf(result);
    expect(log.actions.every((a) => a.status === 'not_run' && a.started === null)).toBe(true);
    expect(log.uploads.every((u) => u.result === 'not_sent')).toBe(true);
    expect(log.take).toBeNull();
    expect(log.findings).toEqual([expect.objectContaining({ ruleId: 'entry_state_failed', path: '/segments/0' })]);
    expect(methods(at(rc.host.sessions, 0))).not.toContain('schedule.upload');
    expect((await runSegment(rc, BASS_MORPH)).outcome).toBe('completed');
  });
});
