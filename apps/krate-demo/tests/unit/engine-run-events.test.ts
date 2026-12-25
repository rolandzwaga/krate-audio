// The run's events, final states and lock at the run level (specs/krate-demo-phase10/spec.md DS9, DS10, FR-048,
// FR-053, FR-056, FR-057, SC-011, SC-018, SC-021; plan sections 3.3, 3.4 steps 6, 7 and 16, 7.2 rows SC-011, SC-018,
// SC-021, FR-048; tasks.md T050). Every case drives `createExecutionEngine(deps).run(request)` on the fake engine host
// and the scripted capture, vitest fake timers, a project from `buildEngineProject` under a temp directory.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, describe, expect, it } from 'vitest';

import { createExecutionEngine } from '../../src/engine/index.ts';
import type { EngineDeps, RunRequest, RunResult } from '../../src/engine/index.ts';
import { readRunRecord } from '../../src/engine/jobs.ts';
import type { RunEvent, RunRecord } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions } from '../helpers/fake-engine-host.ts';
import { listTree } from '../helpers/listing.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import type { CaptureScript, ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p10-run-events-');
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
/** A pid no process has on this machine (`process.kill(pid, 0)` gives ESRCH): a stale lock's. */
const DEAD_PID = 2147483644;

// ---- The rig -----------------------------------------------------------------------------------------------------------

interface Rig {
  readonly project: EngineProject;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  readonly engine: ReturnType<typeof createExecutionEngine>;
  readonly events: RunEvent[];
}

const hosts: FakeEngineHost[] = [];

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
});

/** A project under `<temp>/<root>` (one case may need two). */
function buildProject(root = 'a'): Promise<EngineProject> {
  const dir = path.join(temp.path, root);
  fs.mkdirSync(dir, { recursive: true });
  return buildEngineProject(dir, { demo: TWO, runConfiguration: RUN_CONFIGURATION });
}

function rigOn(project: EngineProject, o: { readonly host?: FakeEngineHostOptions; readonly capture?: CaptureScript }
  = {}): Rig {
  const host = fakeEngineHost({ clock: systemClock, ...o.host });
  hosts.push(host);
  const capture = scriptedCapture(o.capture ?? {}, { clock: systemClock });
  const deps: Partial<EngineDeps> = { openHost: host.openHost, createCapture: () => capture, clock: systemClock };
  const engine = createExecutionEngine(deps);
  const events: RunEvent[] = [];
  engine.onEvent((e) => {
    events.push(e);
  });
  return { project, host, capture, engine, events };
}

function runOn(r: Rig, each?: () => void | Promise<void>): Promise<RunResult> {
  const request: RunRequest = { projectDir: r.project.dir, hostExe: r.project.hostExe, mode: 'full', dryRun: false,
    env: r.project.env, commandLine: ['krate-demo', 'run', r.project.dir] };
  return driveEngine(r.engine.run(request), each);
}

function ran(result: RunResult): Extract<RunResult, { kind: 'ran' }> {
  if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}: ${JSON.stringify(result).slice(0, 2000)}`);
  return result;
}

function runsDir(project: EngineProject): string {
  return path.join(project.dir, 'execution', 'runs');
}

function lockFile(project: EngineProject): string {
  return path.join(project.dir, 'execution', 'run.lock');
}

function writeLock(project: EngineProject, runId: string, pid: number): void {
  fs.mkdirSync(path.dirname(lockFile(project)), { recursive: true });
  fs.writeFileSync(lockFile(project), `${JSON.stringify({ schemaVersion: 1, runId, pid,
    startedAt: '2026-12-19T12:00:00.000Z', commandLine: ['krate-demo', 'run', project.dir] }, null, 2)}\n`);
}

// ---- SC-018 -----------------------------------------------------------------------------------------------------------

/**
 * The event types of a completed two-segment run of the Profundum fixture's first two segments, in emit order: the run
 * opens its session before stage 2, so `host_started` precedes `gate_passed`; each take's actions start when the
 * schedule is armed and end after the take (the_mass has 7 actions, bass_morph 8).
 */
const segmentTypes = (actions: number): string[] => ['segment_started', 'entry_applied', 'take_started',
  ...Array<string>(actions).fill('action_started'), 'take_finished', ...Array<string>(actions).fill('action_ended'),
  'segment_ended'];
const PINNED_TYPES: readonly string[] = ['run_started', 'host_started', 'gate_passed', ...segmentTypes(7),
  ...segmentTypes(8), 'run_ended'];

describe('SC-018', () => {
  it('event sequence for two segments', async () => {
    const r = rigOn(await buildProject());
    const result = ran(await runOn(r));
    expect(result.exitCode).toBe(0);
    expect(r.events.map((e) => e.type)).toEqual(PINNED_TYPES);
    expect(r.events.map((e) => e.seq)).toEqual(r.events.map((_, i) => i));
    expect(new Set(r.events.map((e) => e.runId))).toEqual(new Set([path.basename(path.dirname(result.recordPath))]));
    // The file holds the same lines, in the same order (FR-057).
    const lines = fs.readFileSync(path.join(path.dirname(result.recordPath), 'run-events.jsonl'), 'utf8').trim()
      .split('\n').map((l) => JSON.parse(l) as RunEvent);
    expect(lines).toEqual(r.events);
  });
});

// ---- FR-031 -----------------------------------------------------------------------------------------------------------

describe('FR-031: action_started', () => {
  /** Every `action_started` with the content-relative loop sample at the moment it was emitted. */
  function watch(r: Rig): { readonly path: string; readonly sample: number; readonly loop: number }[] {
    const seen: { path: string; sample: number; loop: number }[] = [];
    let contentStart = 0;
    r.engine.onEvent((e) => {
      if (e.type === 'take_started') contentStart = e.contentStartSample;
      if (e.type !== 'action_started') return;
      const loop = r.host.sessions.at(-1)?.core.sampleClock().loopSample ?? Number.NaN;
      seen.push({ path: e.path, sample: e.sample, loop: loop - contentStart });
    });
    return seen;
  }

  it('is emitted when the loop reaches the sample of the action', async () => {
    const r = rigOn(await buildProject());
    const seen = watch(r);
    expect(ran(await runOn(r)).exitCode).toBe(0);
    expect(seen).toHaveLength(15); // the_mass has 7 actions, bass_morph 8
    for (const { path: p, sample, loop } of seen) {
      expect(loop, p).toBeGreaterThanOrEqual(sample);
      expect(loop - sample, p).toBeLessThanOrEqual(48 * 50); // within 50 ms at 48 kHz, in 10 ms steps of the fake clock
    }
  });

  it('is not emitted for an action that ends not_run', async () => {
    const project = await buildProject();
    const r = rigOn(project);
    const seen = watch(r);
    // The abort comes at the first action after the start of the content: the ones after it never start.
    r.engine.onEvent((e) => {
      if (e.type === 'action_started' && e.sample > 0) r.engine.abort('the test aborts');
    });
    const result = ran(await runOn(r));
    expect(result.exitCode).toBe(5);
    const ended = r.events.flatMap((e) => (e.type === 'action_ended' ? [e] : []));
    const notRun = ended.filter((e) => e.status === 'not_run').map((e) => e.path);
    expect(notRun.length).toBeGreaterThan(0);
    expect(notRun.length).toBeLessThan(ended.length);
    expect(seen.map((s) => s.path)).toEqual(ended.filter((e) => e.status !== 'not_run').map((e) => e.path));
  });
});

// ---- FR-048 -----------------------------------------------------------------------------------------------------------

describe('FR-048', () => {
  it.each([
    ['completed', {}, 'completed', null, 0],
    ['a failed segment', { capture: { attempts: [{ fail: { at: 'finish', category: 'audio_invalid' } }] } }, 'failed',
      'capture_failed', 4],
    ['a precondition', { capture: { preflight: { ok: false, category: 'recorder_unavailable', message: 'scripted' } } },
      'failed', 'precondition_failed', 6],
    ['stage 2 refused', { host: { buses: { audioInputs: [], audioOutputs: [], eventInputs: 1 } } }, 'failed',
      'validation_failed', 1],
  ] as const)('final state per outcome: %s', async (_name, o, state, category, exit) => {
    const project = await buildProject();
    const r = rigOn(project, o);
    const result = ran(await runOn(r));
    expect(result.exitCode).toBe(exit);
    expect(result.record).toMatchObject({ state, category, exitCode: exit });
    expect(readRunRecord(fs.readFileSync(result.recordPath, 'utf8'))).toEqual(result.record);
    expect(r.events.at(-1)).toMatchObject({ type: 'run_ended', state, category, exitCode: exit });
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });

  it('final state per outcome: aborted', async () => {
    const project = await buildProject();
    const r = rigOn(project);
    let aborted = false;
    const result = ran(await runOn(r, () => {
      if (!aborted && r.capture.status().state === 'recording') {
        r.engine.abort('the test aborts');
        aborted = true;
      }
    }));
    expect(result.exitCode).toBe(5);
    expect(result.record).toMatchObject({ state: 'aborted', category: 'aborted', exitCode: 5 });
    expect(r.events.at(-1)).toMatchObject({ type: 'run_ended', state: 'aborted', exitCode: 5 });
  });

  it('stage-1 / lock_held write no record', async () => {
    const invalid = await buildProject();
    fs.writeFileSync(invalid.paths.demo, '{"schemaVersion": 1}\n');
    const r1 = rigOn(invalid);
    expect((await runOn(r1)).kind).toBe('stage1_failed');
    expect(fs.existsSync(runsDir(invalid))).toBe(false);
    expect(r1.events).toEqual([]);

    const locked = await buildProject('b');
    writeLock(locked, '20261219T120000Z-ab12', process.pid);
    const r2 = rigOn(locked);
    expect((await runOn(r2)).kind).toBe('lock_held');
    expect(fs.existsSync(runsDir(locked))).toBe(false);
    expect(r2.events).toEqual([]);
  });
});

// ---- SC-011 -----------------------------------------------------------------------------------------------------------

describe('SC-011', () => {
  it('live lock refuses run', async () => {
    const project = await buildProject();
    writeLock(project, '20261219T120000Z-ab12', process.pid);
    const before = listTree(temp.path);
    const r = rigOn(project);
    const result = await runOn(r);
    expect(result).toEqual({ kind: 'lock_held', exitCode: 6, lockPath: lockFile(project), pid: process.pid,
      runId: '20261219T120000Z-ab12' });
    expect(r.host.spawns).toHaveLength(0);
    expect(r.capture.calls).toHaveLength(0);
    expect(listTree(temp.path)).toEqual(before);
  });

  it('stale lock is recovered', async () => {
    // A run stopped hard mid-take: its record as it was then (state running), and its lock naming a dead pid.
    const project = await buildProject();
    const first = rigOn(project);
    let snapshot: { recordPath: string; record: string; lock: string } | null = null;
    ran(await runOn(first, () => {
      if (snapshot !== null || first.capture.status().state !== 'recording') return;
      const started = first.events.find((e) => e.type === 'run_started');
      if (started === undefined) return;
      const recordPath = path.join(runsDir(project), started.runId, 'run-record.json');
      snapshot = { recordPath, record: fs.readFileSync(recordPath, 'utf8'), lock: fs.readFileSync(lockFile(project), 'utf8') };
      first.engine.abort('the test stops the first run');
    }));
    const stopped = snapshot as { recordPath: string; record: string; lock: string } | null;
    if (stopped === null) throw new Error('the first run was never mid-take');
    fs.writeFileSync(stopped.recordPath, stopped.record);
    const lock = JSON.parse(stopped.lock) as { runId: string };
    writeLock(project, lock.runId, DEAD_PID);
    expect(readRunRecord(stopped.record).state).toBe('running');

    const second = rigOn(project);
    const result = ran(await runOn(second));
    expect(result.exitCode).toBe(0);
    const old: RunRecord = readRunRecord(fs.readFileSync(stopped.recordPath, 'utf8'));
    expect(old.state).toBe('interrupted');
    expect(old.category).toBe('interrupted');
    expect(old.segments.map((s) => s.outcome)).not.toContain('running');
    const oldEvents = fs.readFileSync(path.join(path.dirname(stopped.recordPath), 'run-events.jsonl'), 'utf8').trim()
      .split('\n');
    expect(JSON.parse(oldEvents.at(-1) ?? '{}')).toMatchObject({ type: 'run_ended', state: 'interrupted' });
    expect(fs.existsSync(lockFile(project))).toBe(false);
    expect(result.record.warnings).toEqual([]);
  });
});

// ---- SC-021 (the record half), FR-057 ------------------------------------------------------------------------------

describe('warnings on the record', () => {
  it('notification warning reaches the run record', async () => {
    const r = rigOn(await buildProject(), { capture: { notificationsNotSuppressed: true } });
    const result = ran(await runOn(r));
    expect(result.exitCode).toBe(0);
    expect(result.record.warnings.filter((w) => w.segmentId === null).map((w) => w.name))
      .toEqual(['notifications_not_suppressed']);
    expect(readRunRecord(fs.readFileSync(result.recordPath, 'utf8')).warnings).toEqual(result.record.warnings);
  });

  it('listener that throws is a warning', async () => {
    const r = rigOn(await buildProject());
    let calls = 0;
    r.engine.onEvent((e) => {
      calls += 1;
      if (e.type === 'gate_passed') throw new Error('the test listener throws');
    });
    const result = ran(await runOn(r));
    expect(result.exitCode).toBe(0);
    expect(result.record.state).toBe('completed');
    expect(calls).toBe(r.events.length);
    const failed = result.record.warnings.filter((w) => w.name === 'listener_failed');
    expect(failed).toHaveLength(1);
    expect(failed[0]?.message).toContain('the test listener throws');
    expect(failed[0]?.segmentId).toBeNull();
  });

  it('a listener that throws on run_ended, the last event, is a warning in the result and in the file', async () => {
    const r = rigOn(await buildProject());
    r.engine.onEvent((e) => {
      if (e.type === 'run_ended') throw new Error('the test listener throws at the end');
    });
    const result = ran(await runOn(r));
    expect(result.exitCode).toBe(0);
    expect(result.record.state).toBe('completed');
    expect(result.record.warnings).toEqual([{ name: 'listener_failed', segmentId: null,
      message: expect.stringContaining('the test listener throws at the end') as unknown }]);
    expect(readRunRecord(fs.readFileSync(result.recordPath, 'utf8'))).toEqual(result.record);
  });
});
