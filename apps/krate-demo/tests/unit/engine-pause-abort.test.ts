// Pause, continue and abort at the run level (specs/krate-demo-phase10/spec.md DS8, FR-049 to FR-052, SC-020's engine
// half; plan sections 3.4 step 14, 3.8, 7.2 row SC-020; tasks.md T050). Every case drives
// `createExecutionEngine(deps).run(request)` on the fake engine host and the scripted capture, vitest fake timers, and
// calls `engine.pause()`, `engine.continue()` and `engine.abort()` from the driver's hook at the moment it names. Times
// are read on the fake clock.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, describe, expect, it } from 'vitest';

import type { CaptureEvent } from '../../src/capture/types.ts';
import { readExecutionLog } from '../../src/engine/execution-log.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import type { EngineDeps, RunRequest, RunResult } from '../../src/engine/index.ts';
import { readRunRecord } from '../../src/engine/jobs.ts';
import type { RunEvent, RunRecord } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import { openProject } from '../../src/project/index.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost } from '../helpers/fake-engine-host.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import type { CaptureScript, ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p10-pause-abort-');
useEngineHarness();

interface DemoDoc {
  readonly targetDurationMs: number;
  readonly segments: readonly { readonly id: string; readonly startTimeMs: number }[];
  readonly narration: readonly { readonly demoSegmentId: string }[];
  readonly shots: readonly { readonly segmentId: string }[];
}
const PROFUNDUM = JSON.parse(fs.readFileSync(path.join(DEMO_FILES_DIR, 'profundum', 'demo.json'), 'utf8')) as DemoDoc;
/** The fixture's first two segments (the third's narration and shot dropped, the target their sum), still valid. */
const TWO: DemoDoc = { ...PROFUNDUM, targetDurationMs: 10500,
  segments: PROFUNDUM.segments.filter((s) => s.id !== 'glide_line'),
  narration: PROFUNDUM.narration.filter((n) => n.demoSegmentId !== 'glide_line'),
  shots: PROFUNDUM.shots.filter((s) => s.segmentId !== 'glide_line') };

const RUN_CONFIGURATION = { schemaVersion: 1, process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
  capture: { videoSize: { width: 1280, height: 720 } }, retries: 1, audibleWindowMs: 250 };
/** The capture configuration's `quitGraceMs` default (src/capture/configuration.ts). */
const QUIT_GRACE_MS = 15_000;
/** How long a paused case holds the pause on the fake clock before it continues or aborts. */
const HOLD_MS = 3000;

// ---- The rig -----------------------------------------------------------------------------------------------------------

interface Timed { readonly method: string; readonly atMs: number }

interface Rig {
  readonly project: EngineProject;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  readonly engine: ReturnType<typeof createExecutionEngine>;
  readonly events: RunEvent[];
  /** The adapter calls of FR-042's cleanup, with their fake-clock time. */
  readonly hostCalls: Timed[];
  /** The capture's state changes, with their fake-clock time. */
  readonly captureStates: { readonly state: string; readonly atMs: number }[];
}

const hosts: FakeEngineHost[] = [];

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
});

function timed(host: HostAdapter, log: Timed[]): HostAdapter {
  const watched = new Set(['clearSchedule', 'panic', 'stop']);
  return new Proxy(host, {
    get(target, prop, receiver) {
      const value: unknown = Reflect.get(target, prop, receiver);
      if (typeof value !== 'function') return value;
      const bound = (value as (...a: unknown[]) => unknown).bind(target);
      if (typeof prop !== 'string' || !watched.has(prop)) return bound;
      return (...args: unknown[]) => {
        log.push({ method: prop, atMs: systemClock.now() });
        return bound(...args);
      };
    },
  });
}

async function rig(demo: unknown = TWO, runConfiguration: unknown = RUN_CONFIGURATION, script: CaptureScript = {}):
  Promise<Rig> {
  const project = await buildEngineProject(temp.path, { demo, runConfiguration });
  const host = fakeEngineHost({ clock: systemClock });
  hosts.push(host);
  const capture = scriptedCapture(script, { clock: systemClock });
  const captureStates: Rig['captureStates'] = [];
  capture.onEvent((e: CaptureEvent) => {
    if (e.type === 'state') captureStates.push({ state: e.state, atMs: e.atMs });
  });
  const hostCalls: Timed[] = [];
  const deps: Partial<EngineDeps> = {
    openHost: async (options) => timed(await host.openHost(options), hostCalls),
    createCapture: () => capture,
    clock: systemClock,
  };
  const engine = createExecutionEngine(deps);
  const events: RunEvent[] = [];
  engine.onEvent((e) => {
    events.push(e);
  });
  return { project, host, capture, engine, events, hostCalls, captureStates };
}

function run(r: Rig, each: () => void | Promise<void>): Promise<RunResult> {
  const request: RunRequest = { projectDir: r.project.dir, hostExe: r.project.hostExe, mode: 'full', dryRun: false,
    env: r.project.env, commandLine: ['krate-demo', 'run', r.project.dir] };
  return driveEngine(r.engine.run(request), each);
}

function ran(result: RunResult): Extract<RunResult, { kind: 'ran' }> {
  if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}: ${JSON.stringify(result).slice(0, 2000)}`);
  return result;
}

function starts(r: Rig): number {
  return r.capture.calls.filter((c) => c.method === 'start').length;
}

function lockGone(r: Rig): boolean {
  return !fs.existsSync(path.join(r.project.dir, 'execution', 'run.lock'));
}

/** The run record as on disk now (the run id from `run_started`). */
function recordOnDisk(r: Rig): RunRecord {
  const started = r.events.find((e) => e.type === 'run_started');
  if (started === undefined) throw new Error('no run_started');
  return readRunRecord(fs.readFileSync(path.join(r.project.dir, 'execution', 'runs', started.runId, 'run-record.json'),
    'utf8'));
}

function attemptLog(r: Rig, record: RunRecord, segment: number, attempt: number): ReturnType<typeof readExecutionLog> {
  const logPath = record.segments[segment]?.attempts[attempt]?.logPath;
  if (logPath === undefined || logPath === null) throw new Error(`no log for attempt ${String(attempt)}`);
  return readExecutionLog(fs.readFileSync(path.join(r.project.dir, ...logPath.split('/')), 'utf8'));
}

/** What the run had sent and emitted when the test asked it to stop. */
interface StopMark { readonly atMs: number; readonly wire: number; readonly events: number }

function markStop(r: Rig): StopMark {
  return { atMs: systemClock.now(), wire: r.host.sessions[0]?.received.length ?? 0, events: r.events.length };
}

/**
 * SC-020's "no later action, upload or live call": between the stop request and `until` (wire length, event count), the
 * session received no `schedule.upload`, `preset.load` or `param.set`, and the run emitted no `action_started`.
 */
function expectNothingLater(r: Rig, from: StopMark, until?: { readonly wire: number; readonly events: number }): void {
  const sent = (r.host.sessions[0]?.received ?? []).slice(from.wire, until?.wire).map((m) => m.method);
  expect(sent).toContain('schedule.clear');
  for (const m of ['schedule.upload', 'preset.load', 'param.set']) expect(sent, m).not.toContain(m);
  expect(r.events.slice(from.events, until?.events).filter((e) => e.type === 'action_started')).toEqual([]);
}

/** FR-042's six steps, each logged with its result `ok` and a time (SC-020 "every FR-042 step logged"). */
const CLEANUP_STEPS = ['scheduleCleared', 'notesReleased', 'captureStopped', 'processStopped', 'editorClosed',
  'stateReset'] as const;

// ---- SC-020 (engine half, run level) ------------------------------------------------------------------------------

describe('SC-020: abort', () => {
  it('abort mid-take', async () => {
    const r = await rig();
    let abortAt = -1;
    let mark: StopMark | undefined;
    const result = ran(await run(r, () => {
      if (abortAt < 0 && r.capture.status().state === 'recording') {
        mark = markStop(r);
        abortAt = mark.atMs;
        r.engine.abort('the test aborts mid-take');
      }
    }));
    expect(abortAt).toBeGreaterThan(-1);
    expect(result.exitCode).toBe(5);
    expect(result.record.state).toBe('aborted');
    expect(result.record.category).toBe('aborted');
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['aborted', 'not_run']);
    expect(lockGone(r)).toBe(true);
    expect(starts(r)).toBe(1);

    // FR-042's steps after the call: schedule cleared and notes released within 1 s, the recorder ended and the loop
    // stopped within quitGraceMs + 2 s; every step logged; no note sounding.
    const after = r.hostCalls.filter((c) => c.atMs >= abortAt);
    const first = (m: string): number => after.find((c) => c.method === m)?.atMs ?? Number.POSITIVE_INFINITY;
    expect(first('clearSchedule') - abortAt).toBeLessThanOrEqual(1000);
    expect(first('panic') - abortAt).toBeLessThanOrEqual(1000);
    expect(first('stop') - abortAt).toBeLessThanOrEqual(QUIT_GRACE_MS + 2000);
    const ended = r.captureStates.find((s) => s.atMs >= abortAt && (s.state === 'failed' || s.state === 'completed'));
    expect(ended).toBeDefined();
    expect((ended?.atMs ?? Number.POSITIVE_INFINITY) - abortAt).toBeLessThanOrEqual(QUIT_GRACE_MS + 2000);
    const log = attemptLog(r, result.record, 0, 0);
    expect(log.category).toBe('aborted');
    for (const step of CLEANUP_STEPS) {
      expect(log.cleanup[step].result, step).toBe('ok');
      expect(log.cleanup[step].at, step).not.toBeNull();
    }
    expect(r.host.sessions.every((s) => s.soundingNotes().length === 0)).toBe(true);
    if (mark === undefined) throw new Error('no stop mark');
    expectNothingLater(r, mark);

    // FR-052: nothing promoted for the active segment, no replay kind recorded for it.
    expect(fs.existsSync(path.join(r.project.dir, 'media', 'segments', 'the_mass'))).toBe(false);
    const pm = await openProject(r.project.dir, { env: r.project.env });
    expect(pm.entries().filter((e) => e.key === 'the_mass')).toEqual([]);
    expect(r.events.at(-1)).toMatchObject({ type: 'run_ended', state: 'aborted', exitCode: 5 });
  });

  it('abort while paused mid-segment', async () => {
    const r = await rig();
    let phase: 'run' | 'pausing' | 'paused' | 'aborted' = 'run';
    let pausedAt = -1;
    let startsAtAbort = -1;
    const result = ran(await run(r, () => {
      if (phase === 'run' && r.capture.status().state === 'recording') {
        r.engine.pause();
        phase = 'pausing';
      } else if (phase === 'pausing' && r.events.some((e) => e.type === 'paused')) {
        pausedAt = systemClock.now();
        phase = 'paused';
      } else if (phase === 'paused' && systemClock.now() - pausedAt >= HOLD_MS) {
        startsAtAbort = starts(r);
        r.engine.abort('the test aborts while paused');
        phase = 'aborted';
      }
    }));
    expect(phase).toBe('aborted');
    expect(starts(r)).toBe(startsAtAbort);
    expect(startsAtAbort).toBe(1);
    expect(result.exitCode).toBe(5);
    expect(result.record.state).toBe('aborted');
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['aborted', 'not_run']);
    expect(lockGone(r)).toBe(true);
  });
});

describe('SC-020: pause', () => {
  it.each([1, 0])('pause mid-take then continue (retries %i)', async (retries) => {
    const r = await rig(TWO, { ...RUN_CONFIGURATION, retries });
    let phase: 'run' | 'pausing' | 'paused' | 'continued' = 'run';
    let pausedAt = -1;
    let startsWhilePaused = -1;
    let stateWhilePaused = '';
    let mark: StopMark | undefined;
    let beforeContinue: { wire: number; events: number } | undefined;
    let promotedWhilePaused = true;
    const result = ran(await run(r, () => {
      if (phase === 'run' && r.capture.status().state === 'recording') {
        mark = markStop(r);
        r.engine.pause();
        phase = 'pausing';
      } else if (phase === 'pausing' && r.events.some((e) => e.type === 'paused')) {
        pausedAt = systemClock.now();
        startsWhilePaused = starts(r);
        stateWhilePaused = recordOnDisk(r).state;
        promotedWhilePaused = fs.existsSync(path.join(r.project.dir, 'media', 'segments', 'the_mass'));
        phase = 'paused';
      } else if (phase === 'paused' && systemClock.now() - pausedAt >= HOLD_MS) {
        expect(starts(r)).toBe(startsWhilePaused); // no take while paused
        beforeContinue = { wire: r.host.sessions[0]?.received.length ?? 0, events: r.events.length };
        r.engine.continue();
        phase = 'continued';
      }
    }));
    expect(phase).toBe('continued');
    expect(stateWhilePaused).toBe('paused');
    expect(r.events.find((e) => e.type === 'paused')).toMatchObject({ segmentId: 'the_mass' });
    expect(r.events.find((e) => e.type === 'continued')).toMatchObject({ segmentId: 'the_mass' });
    expect(result.exitCode).toBe(0);
    expect(result.record.state).toBe('completed');
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['completed', 'completed']);
    // The paused attempt and the one after it; the second uses no retry, so retries 0 still completes.
    const attempts = result.record.segments[0]?.attempts ?? [];
    expect(attempts.map((a) => a.outcome)).toEqual(['paused', 'completed']);
    expect(attempts.map((a) => a.countsAsRetry)).toEqual([false, false]);
    expect(r.events.filter((e) => e.type === 'retry_scheduled')).toHaveLength(0);
    expect(starts(r)).toBe(3);
    expect(lockGone(r)).toBe(true);

    // FR-042 after the pause: schedule cleared and notes released within 1 s of the call, the take aborted (nothing
    // promoted while paused), every step of the paused attempt logged ok, no later action, upload or live call until
    // continue, and no note sounding.
    if (mark === undefined || beforeContinue === undefined) throw new Error('no stop mark');
    const pauseAt = mark.atMs;
    const after = r.hostCalls.filter((c) => c.atMs >= pauseAt);
    const first = (m: string): number => after.find((c) => c.method === m)?.atMs ?? Number.POSITIVE_INFINITY;
    expect(first('clearSchedule') - pauseAt).toBeLessThanOrEqual(1000);
    expect(first('panic') - pauseAt).toBeLessThanOrEqual(1000);
    expect(r.capture.calls.map((c) => c.method).slice(0, 3)).toEqual(['preflight', 'start', 'abort']);
    expect(promotedWhilePaused).toBe(false);
    const paused = attemptLog(r, result.record, 0, 0);
    for (const step of CLEANUP_STEPS) {
      expect(paused.cleanup[step].result, step).toBe('ok');
      expect(paused.cleanup[step].at, step).not.toBeNull();
    }
    expectNothingLater(r, mark, beforeContinue);
    expect(r.host.sessions.every((s) => s.soundingNotes().length === 0)).toBe(true);
  });

  it.each([
    ['mid-take', 'recording', {}],
    ['while the take is starting', 'starting', { attempts: [{ startDelayMs: 1000 }] }],
  ] as const)('pause and continue back to back %s: the attempt is paused and the segment runs again (retries 0)',
    async (_name, state, script) => {
      const r = await rig(TWO, { ...RUN_CONFIGURATION, retries: 0 }, script);
      let sent = false;
      const result = ran(await run(r, () => {
        if (sent || r.capture.status().state !== state) return;
        sent = true;
        r.engine.pause();
        r.engine.continue();
      }));
      expect(sent).toBe(true);
      expect(result.exitCode).toBe(0);
      expect(result.record.state).toBe('completed');
      const attempts = result.record.segments[0]?.attempts ?? [];
      expect(attempts.map((a) => a.outcome)).toEqual(['paused', 'completed']);
      expect(attempts.map((a) => a.countsAsRetry)).toEqual([false, false]);
      expect(r.events.filter((e) => e.type === 'paused' || e.type === 'continued' || e.type === 'retry_scheduled')
        .map((e) => e.type)).toEqual(['paused', 'continued']);
      const paused = attemptLog(r, result.record, 0, 0);
      expect(paused.outcome).toBe('aborted');
      for (const step of CLEANUP_STEPS) expect(paused.cleanup[step].result, step).toBe('ok');
    });

  it('pause between segments', async () => {
    const r = await rig();
    let phase: 'run' | 'pausing' | 'paused' | 'continued' = 'run';
    let pausedAt = -1;
    let stateWhilePaused = '';
    r.engine.onEvent((e) => {
      if (phase === 'run' && e.type === 'segment_ended' && e.segmentId === 'the_mass') {
        r.engine.pause();
        phase = 'pausing';
      }
    });
    const result = ran(await run(r, () => {
      if (phase === 'pausing' && r.events.some((e) => e.type === 'paused')) {
        pausedAt = systemClock.now();
        stateWhilePaused = recordOnDisk(r).state;
        phase = 'paused';
      } else if (phase === 'paused' && systemClock.now() - pausedAt >= HOLD_MS) {
        expect(starts(r)).toBe(1); // the next segment waits for continue
        r.engine.continue();
        phase = 'continued';
      }
    }));
    expect(phase).toBe('continued');
    expect(stateWhilePaused).toBe('paused');
    // No take was ended by the pause: the capture saw no abort, and every attempt completed.
    expect(r.capture.calls.filter((c) => c.method === 'abort')).toHaveLength(0);
    expect(r.events.find((e) => e.type === 'paused')).toMatchObject({ segmentId: null, attemptId: null });
    expect(r.events.find((e) => e.type === 'continued')).toMatchObject({ segmentId: null, nextAttemptId: null });
    expect(result.exitCode).toBe(0);
    expect(result.record.segments.map((s) => [s.outcome, s.attempts.map((a) => a.outcome)])).toEqual([
      ['completed', ['completed']], ['completed', ['completed']]]);
  });
});
