// The `run` command against a real engine run (specs/krate-demo-phase10/spec.md FR-062, FR-063, FR-073, SC-015's exit
// codes, SC-018's progress, SC-020's CLI half, SC-021's printed report; plan sections 3.13 flow steps 4 to 8, 7.5;
// tasks.md T060). Every case calls `runRunCommand(args, io, { engine: { openHost, createCapture, clock } })` in-process
// with the fake engine host, the scripted capture and vitest fake timers; `io.stdinLines` is a test line source the
// case pushes lines into and `io.signals` a test seam (the production binding has its own case). The fake clock is
// moved by `driveEngine`; every hook runs at a moment the case watches for, never at a call count. The narration cases
// (specs/krate-demo-phase14/spec.md FR-022, FR-024, SC-008) use a project with voices and the real importer.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, describe, expect, it } from 'vitest';

import { renderRunReport, runRunCommand } from '../../src/cli/run-command.ts';
import type { LineSource, SignalSeam } from '../../src/cli/run-command.ts';
import type { CliIo } from '../../src/cli/run.ts';
import { readRunRecord } from '../../src/engine/jobs.ts';
import type { RunRecord } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost } from '../helpers/fake-engine-host.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationSegmentOptions, NarrationTestProject } from '../helpers/narration-project.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import type { CaptureScript, ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p10-run-cli-run-');
useEngineHarness();

interface DemoDoc {
  readonly targetDurationMs: number;
  readonly segments: readonly { readonly id: string }[];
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
/** The capture configuration's `quitGraceMs` default (src/capture/configuration.ts:36). */
const QUIT_GRACE_MS = 15_000;
/** How long a paused case holds the pause on the fake clock before it continues. */
const HOLD_MS = 3000;

/** FR-063's progress lines of a completed two-segment run, the test's own copy. */
const PINNED_PROGRESS: readonly string[] = [
  'krate-demo run: segment the_mass started, attempt 1\n',
  'krate-demo run: segment the_mass entry applied\n',
  'krate-demo run: segment the_mass completed\n',
  'krate-demo run: segment bass_morph started, attempt 1\n',
  'krate-demo run: segment bass_morph entry applied\n',
  'krate-demo run: segment bass_morph completed\n',
];

// ---- The rig -----------------------------------------------------------------------------------------------------------

/** A line source the case pushes lines into; `close()` ends the iteration (and is counted). */
interface TestLines extends LineSource {
  push(line: string): void;
  readonly closed: () => boolean;
}

function testLines(): TestLines {
  const queue: string[] = [];
  let closed = false;
  let wake: (() => void) | null = null;
  const notify = (): void => {
    const w = wake;
    wake = null;
    w?.();
  };
  return {
    async *[Symbol.asyncIterator]() {
      for (;;) {
        const line = queue.shift();
        if (line !== undefined) {
          yield line;
          continue;
        }
        if (closed) return;
        await new Promise<void>((resolve) => {
          wake = resolve;
        });
      }
    },
    push(line) {
      queue.push(line);
      notify();
    },
    close() {
      closed = true;
      notify();
    },
    closed: () => closed,
  };
}

type SignalName = 'SIGINT' | 'SIGBREAK';

/** A signal seam holding the handlers `run` binds; `raise` calls them as the process would. */
interface TestSignals extends SignalSeam {
  raise(name: SignalName): void;
  count(name: SignalName): number;
}

function testSignals(): TestSignals {
  const handlers = new Map<SignalName, Set<() => void>>([['SIGINT', new Set()], ['SIGBREAK', new Set()]]);
  return {
    on: (name, handler) => {
      handlers.get(name)?.add(handler);
    },
    off: (name, handler) => {
      handlers.get(name)?.delete(handler);
    },
    raise: (name) => {
      for (const handler of [...(handlers.get(name) ?? [])]) handler();
    },
    count: (name) => handlers.get(name)?.size ?? 0,
  };
}

interface Timed { readonly method: string; readonly atMs: number }

/** Records the fake-clock time of FR-042's adapter calls (`clearSchedule`, `panic`, `stop`). */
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

/** What both kinds of test project have. */
type RigProject = Omit<EngineProject, 'pm'>;

interface RigOptions {
  readonly demo?: unknown;
  /** Instead of a project built from `demo`. */
  readonly project?: NarrationTestProject;
  /** Options after `--host <exe>`. */
  readonly flags?: readonly string[];
  readonly capture?: CaptureScript;
  /** false: no `signals` in the io (the production binding). Default: a test seam. */
  readonly signals?: boolean;
  /** Sees every stderr write as it happens (synchronously, inside the engine's event emission). */
  readonly onStderr?: (text: string, project: RigProject) => void;
}

interface Rig {
  readonly project: RigProject;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  readonly lines: TestLines;
  readonly signals: TestSignals;
  readonly hostCalls: Timed[];
  readonly stdout: () => string;
  /** Every stderr write, in order. */
  readonly stderr: string[];
  /** Runs `krate-demo run <dir> --host <exe> [flags]` to its exit code, `each` after every 10 ms of the fake clock. */
  readonly run: (each?: () => void | Promise<void>) => Promise<number>;
}

const hosts: FakeEngineHost[] = [];

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
});

async function rig(o: RigOptions = {}): Promise<Rig> {
  const project: RigProject = o.project
    ?? await buildEngineProject(temp.path, { demo: o.demo ?? TWO, runConfiguration: RUN_CONFIGURATION });
  const host = fakeEngineHost({ clock: systemClock });
  hosts.push(host);
  const capture = scriptedCapture(o.capture ?? {}, { clock: systemClock });
  const lines = testLines();
  const signals = testSignals();
  const hostCalls: Timed[] = [];
  const out: string[] = [];
  const err: string[] = [];
  const io: CliIo = {
    cwd: temp.path,
    env: project.env,
    stdout: (t) => out.push(t),
    stderr: (t) => {
      err.push(t);
      o.onStderr?.(t, project);
    },
    stdinLines: () => lines,
    ...(o.signals === false ? {} : { signals }),
  };
  const run = (each?: () => void | Promise<void>): Promise<number> => driveEngine(
    runRunCommand([project.dir, '--host', project.hostExe, ...(o.flags ?? [])], io, {
      engine: {
        openHost: async (options) => timed(await host.openHost(options), hostCalls),
        createCapture: () => capture,
        clock: systemClock,
      },
    }), each);
  return { project, host, capture, lines, signals, hostCalls, stdout: () => out.join(''), stderr: err, run };
}

function starts(r: Rig): number {
  return r.capture.calls.filter((c) => c.method === 'start').length;
}

function lockGone(r: Rig): boolean {
  return !fs.existsSync(path.join(r.project.dir, 'execution', 'run.lock'));
}

function runsDir(r: Rig): string {
  return path.join(r.project.dir, 'execution', 'runs');
}

/** The run record of the project's one run, as on disk now. */
function theRecord(r: Rig): RunRecord {
  const ids = fs.readdirSync(runsDir(r));
  if (ids.length !== 1) throw new Error(`expected one run, found ${String(ids.length)}`);
  return readRunRecord(fs.readFileSync(path.join(runsDir(r), ids[0] ?? '', 'run-record.json'), 'utf8'));
}

function outcomes(record: RunRecord): [string, string, string | null, string | null][] {
  return record.segments.map((s) => [s.id, s.outcome, s.category, s.reason]);
}

/**
 * FR-063 / plan section 3.13 flow step 7 (`ran`): stdout is the stage-2 validation report's rendering, then
 * `renderRunReport(record)` of the record on disk, which ends it.
 */
function expectPrintedReport(r: Rig, record: RunRecord): void {
  const report = renderRunReport(record);
  const out = r.stdout();
  expect(out.startsWith('krate-demo validation report: ')).toBe(true);
  expect(out.slice(-report.length)).toBe(report);
}

/** FR-042's bars from `atMs`: `clearSchedule` then `panic` within 1000 ms. */
function expectStoppedWithin1s(r: Rig, atMs: number): void {
  const after = r.hostCalls.filter((c) => c.atMs >= atMs);
  const clear = after.findIndex((c) => c.method === 'clearSchedule');
  const panic = after.findIndex((c) => c.method === 'panic');
  expect(clear).toBeGreaterThan(-1);
  expect(panic).toBeGreaterThan(clear);
  expect((after[clear]?.atMs ?? Number.POSITIVE_INFINITY) - atMs).toBeLessThanOrEqual(1000);
  expect((after[panic]?.atMs ?? Number.POSITIVE_INFINITY) - atMs).toBeLessThanOrEqual(1000);
}

/** SC-020's abort bars through the CLI: the stop within 1 s, the loop stopped within quitGraceMs + 2 s, no note on. */
function expectAbortBars(r: Rig, abortAt: number, code: number): void {
  expect(code).toBe(5);
  expectStoppedWithin1s(r, abortAt);
  const stop = r.hostCalls.find((c) => c.atMs >= abortAt && c.method === 'stop');
  expect((stop?.atMs ?? Number.POSITIVE_INFINITY) - abortAt).toBeLessThanOrEqual(QUIT_GRACE_MS + 2000);
  expect(r.host.sessions.every((s) => s.soundingNotes().length === 0)).toBe(true);
  const record = theRecord(r);
  expect(record.state).toBe('aborted');
  expect(record.exitCode).toBe(5);
  expect(lockGone(r)).toBe(true);
  expectPrintedReport(r, record);
}

// ---- SC-015: each exit code through the CLI (FR-062) ------------------------------------------------------------------

describe('each exit code (FR-062, SC-015)', () => {
  it('0: completed', async () => {
    const r = await rig();
    const code = await r.run();
    expect(code).toBe(0);
    const record = theRecord(r);
    expect(record.state).toBe('completed');
    expect(outcomes(record)).toEqual([['the_mass', 'completed', null, null], ['bass_morph', 'completed', null, null]]);
    expectPrintedReport(r, record);
    expect(lockGone(r)).toBe(true);
    expect(r.lines.closed()).toBe(true);
    expect(r.signals.count('SIGINT')).toBe(0);
    expect(r.signals.count('SIGBREAK')).toBe(0);
  });

  it('1: stage-1 invalid, 0 spawns (the runtime companion of plan section 7.5)', async () => {
    const r = await rig();
    fs.writeFileSync(r.project.paths.demo, '{"schemaVersion": 1}\n');
    const code = await r.run();
    expect(code).toBe(1);
    expect(r.host.spawns).toHaveLength(0);
    expect(r.capture.calls).toHaveLength(0);
    expect(fs.existsSync(runsDir(r))).toBe(false);
    expect(lockGone(r)).toBe(true);
    expect(r.stdout()).not.toBe('');
    expect(r.stderr).toEqual([]);
  });

  it('4: a segment failed', async () => {
    const r = await rig({ capture: { attempts: [{ fail: { at: 'finish', category: 'audio_invalid' } }] } });
    const code = await r.run();
    expect(code).toBe(4);
    const record = theRecord(r);
    expect(record).toMatchObject({ state: 'failed', category: 'capture_failed', exitCode: 4 });
    expectPrintedReport(r, record);
    expect(lockGone(r)).toBe(true);
  });

  it('5: aborted (stdin abort)', async () => {
    const r = await rig();
    let abortAt = -1;
    const code = await r.run(() => {
      if (abortAt < 0 && r.capture.status().state === 'recording') {
        abortAt = systemClock.now();
        r.lines.push('abort');
      }
    });
    expect(abortAt).toBeGreaterThan(-1);
    expectAbortBars(r, abortAt, code);
    expect(outcomes(theRecord(r)).map((o) => o[1])).toEqual(['aborted', 'not_run']);
  });

  it('6: precondition after segment 1 (demo changed)', async () => {
    const r = await rig({ demo: PROFUNDUM, onStderr: (text, project) => {
      if (text === 'krate-demo run: segment the_mass completed\n') fs.appendFileSync(project.paths.demo, '\n');
    } });
    const code = await r.run();
    expect(code).toBe(6);
    const record = theRecord(r);
    expect(record).toMatchObject({ state: 'failed', category: 'precondition_failed', reason: 'demo_file_changed',
      exitCode: 6 });
    expect(outcomes(record)).toEqual([['the_mass', 'completed', null, null],
      ['bass_morph', 'not_run', 'precondition_failed', 'demo_file_changed'], ['glide_line', 'not_run', null, null]]);
    expect(fs.existsSync(path.join(r.project.dir, 'media', 'segments', 'the_mass'))).toBe(true);
    expectPrintedReport(r, record);
    expect(lockGone(r)).toBe(true);
  });

  it('6: precondition after segment 1 (window_off_output)', async () => {
    const r = await rig({ demo: PROFUNDUM,
      capture: { attempts: [{}, { fail: { at: 'start', category: 'window_off_output' } }] } });
    const code = await r.run();
    expect(code).toBe(6);
    const record = theRecord(r);
    expect(record).toMatchObject({ state: 'failed', category: 'precondition_failed', reason: 'window_off_output',
      exitCode: 6 });
    expect(outcomes(record)).toEqual([['the_mass', 'completed', null, null],
      ['bass_morph', 'not_run', 'precondition_failed', 'window_off_output'], ['glide_line', 'not_run', null, null]]);
    expect(fs.existsSync(path.join(r.project.dir, 'media', 'segments', 'the_mass'))).toBe(true);
    expect(starts(r)).toBe(2);
    expectPrintedReport(r, record);
    expect(lockGone(r)).toBe(true);
  });
});

// ---- SC-020's CLI half (FR-073) ---------------------------------------------------------------------------------------

describe('stdin controls (FR-073, SC-020)', () => {
  it('stdin pause/continue/abort', async () => {
    const r = await rig();
    let phase: 'run' | 'pausing' | 'paused' | 'continued' | 'aborted' = 'run';
    let pauseAt = -1;
    let pausedAt = -1;
    let abortAt = -1;
    let startsWhilePaused = -1;
    let stateWhilePaused = '';
    const code = await r.run(() => {
      if (phase === 'run' && r.capture.status().state === 'recording') {
        pauseAt = systemClock.now();
        r.lines.push('pause');
        phase = 'pausing';
      } else if (phase === 'pausing' && r.stderr.includes('krate-demo run: paused in segment the_mass\n')) {
        pausedAt = systemClock.now();
        startsWhilePaused = starts(r);
        stateWhilePaused = theRecord(r).state;
        phase = 'paused';
      } else if (phase === 'paused' && systemClock.now() - pausedAt >= HOLD_MS) {
        expect(starts(r)).toBe(startsWhilePaused); // no take while paused
        r.lines.push('continue');
        phase = 'continued';
      } else if (phase === 'continued' && starts(r) === 2 && r.capture.status().state === 'recording') {
        abortAt = systemClock.now();
        r.lines.push('abort');
        phase = 'aborted';
      }
    });
    expect(phase).toBe('aborted');
    // The pause: the stop within 1 s of the line, the take aborted, the record paused, no take while paused.
    expectStoppedWithin1s(r, pauseAt);
    expect(stateWhilePaused).toBe('paused');
    expect(startsWhilePaused).toBe(1);
    expect(r.stderr).toContain('krate-demo run: continued, segment the_mass runs again\n');
    // The abort, in the attempt after the pause.
    expectAbortBars(r, abortAt, code);
    const record = theRecord(r);
    expect(record.segments[0]?.attempts.map((a) => a.outcome)).toEqual(['paused', 'aborted']);
    expect(record.segments[0]?.attempts.map((a) => a.countsAsRetry)).toEqual([false, false]);
    expect(outcomes(record).map((o) => o[1])).toEqual(['aborted', 'not_run']);
    expect(fs.existsSync(path.join(r.project.dir, 'media', 'segments', 'the_mass'))).toBe(false);
  });

  it('unknown stdin line', async () => {
    const r = await rig();
    let sent = false;
    const code = await r.run(() => {
      if (!sent && r.capture.status().state === 'recording') {
        r.lines.push('foo');
        sent = true;
      }
    });
    expect(sent).toBe(true);
    expect(code).toBe(0);
    expect(r.stderr.filter((t) => t.includes('ignored stdin line'))).toEqual([
      "krate-demo run: ignored stdin line 'foo' (pause, continue, abort)\n"]);
    expect(theRecord(r).state).toBe('completed');
  });
});

describe('signals (FR-073, SC-020)', () => {
  it.each(['SIGINT', 'SIGBREAK'] as const)('%s seam', async (name) => {
    const r = await rig();
    let abortAt = -1;
    let boundDuringRun = -1;
    const code = await r.run(() => {
      if (abortAt < 0 && r.capture.status().state === 'recording') {
        boundDuringRun = r.signals.count(name);
        abortAt = systemClock.now();
        r.signals.raise(name);
      }
    });
    expect(boundDuringRun).toBe(1);
    expectAbortBars(r, abortAt, code);
    expect(r.signals.count('SIGINT')).toBe(0);
    expect(r.signals.count('SIGBREAK')).toBe(0);
  });

  it('production signal binding', async () => {
    const r = await rig({ signals: false });
    const before = { SIGINT: process.listenerCount('SIGINT'), SIGBREAK: process.listenerCount('SIGBREAK') };
    const during = { SIGINT: -1, SIGBREAK: -1 };
    let abortAt = -1;
    const code = await r.run(() => {
      if (abortAt < 0 && r.capture.status().state === 'recording') {
        during.SIGINT = process.listenerCount('SIGINT');
        during.SIGBREAK = process.listenerCount('SIGBREAK');
        abortAt = systemClock.now();
        process.emit('SIGINT');
      }
    });
    expect(during).toEqual({ SIGINT: before.SIGINT + 1, SIGBREAK: before.SIGBREAK + 1 });
    expect({ SIGINT: process.listenerCount('SIGINT'), SIGBREAK: process.listenerCount('SIGBREAK') }).toEqual(before);
    expectAbortBars(r, abortAt, code);
  });
});

// ---- SC-018's progress and SC-021's printed report (FR-063) ----------------------------------------------------------

describe('progress and report (FR-063, SC-018, SC-021)', () => {
  it('progress of a two-segment run', async () => {
    const r = await rig();
    expect(await r.run()).toBe(0);
    expect(r.stderr).toEqual(PINNED_PROGRESS);
  });

  it('report of a run with a notification warning', async () => {
    const r = await rig({ capture: { notificationsNotSuppressed: true } });
    expect(await r.run()).toBe(0);
    const record = theRecord(r);
    expect(record.warnings.map((w) => w.name)).toContain('notifications_not_suppressed');
    expectPrintedReport(r, record);
    expect(r.stdout()).toContain('notifications_not_suppressed');
  });
});

// ---- krate-demo-phase14 SC-008: the narration warning and the dry run's text (FR-022, FR-024) --------------------------

describe('narration (krate-demo-phase14 FR-022, FR-024, SC-008)', () => {
  /** 5000 ms of content and one hold point, its end: 10000 ms of live holds at most. */
  const segment = (id: string, voiceMs: number | null): NarrationSegmentOptions =>
    ({ id, voice: voiceMs === null ? { state: 'missing' } : { durationMs: voiceMs }, recording: false });
  /** 300 ms follow each narration but the last. */
  const misfit = (neededMs: number): string =>
    `narration_does_not_fit (segment second): the narration needs ${String(neededMs)} ms, the segment has 5000 ms and ` +
    "live holds can add 10000 ms: recorded with the file's timing\n";
  const PLUGIN_CAN_MOVE = "The loaded plugin's facts can still move a hold.\n";

  it('the narration warning reaches stderr before the first take', async () => {
    const project = await buildNarrationProject(temp.path, [segment('first', 7700), segment('second', 15_700)]);
    const r = await rig({ project });
    expect(await r.run()).toBe(0);
    expect(r.stderr).toEqual([
      `krate-demo run: warning ${misfit(15_700)}`,
      'krate-demo run: segment first started, attempt 1\n',
      'krate-demo run: segment first entry applied\n',
      'krate-demo run: segment first completed\n',
      'krate-demo run: segment second started, attempt 1\n',
      'krate-demo run: segment second entry applied\n',
      'krate-demo run: segment second completed\n',
    ]);
    expectPrintedReport(r, theRecord(r));
    expect(r.stdout()).not.toContain(PLUGIN_CAN_MOVE);
  });

  it('--dry-run prints the narration timing and the warning', async () => {
    const project = await buildNarrationProject(temp.path, [
      segment('first', 7700), segment('second', 15_700), segment('third', null)]);
    const r = await rig({ project, flags: ['--dry-run'] });
    expect(await r.run()).toBe(0);
    expect(r.stdout().split('\n').slice(1).join('\n')).toBe([
      'segment first (index 0): 8000 ms, 384000 samples, 1 actions',
      '  narration first_voice: voice current, timing from the voice',
      '  hold 3000 ms at the end of the segment',
      'segment second (index 1): 5000 ms, 240000 samples, 1 actions',
      '  narration second_voice: voice current, timing from the file (live_bound)',
      'segment third (index 2): 5000 ms, 240000 samples, 1 actions',
      '  narration third_voice: voice missing, timing from the file (no_current_voice)',
      `warning ${misfit(16_000)}${PLUGIN_CAN_MOVE}`,
    ].join('\n'));
    expect(r.stderr).toEqual([]);
    expect(r.host.spawns).toHaveLength(0);
    expect(fs.existsSync(runsDir(r))).toBe(false);
  });
});
