// The failure model at the run level (specs/krate-demo-phase10/spec.md DS6, FR-016, FR-041, FR-047, FR-048, SC-004,
// SC-028; plan sections 3.4 steps 14 and 16, 3.9's run-level rows, 7.2 rows SC-004, SC-028, FR-047; tasks.md T050).
// Every case drives `createExecutionEngine(deps).run(request)` over the three-segment Profundum fixture on the fake
// engine host and the scripted capture, vitest fake timers: the run record's `state`, `category` and exit code, and the
// outcome of every segment, later ones included.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, describe, expect, it } from 'vitest';

import type { CaptureController } from '../../src/capture/index.ts';
import type { FailureCategory } from '../../src/capture/types.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import type { EngineDeps, RunRequest, RunResult } from '../../src/engine/index.ts';
import type { RunEvent, RunRecord } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { Clock } from '../../src/host/clock.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions } from '../helpers/fake-engine-host.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import type { CaptureScript, ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p10-run-failures-');
useEngineHarness();

const PROFUNDUM = JSON.parse(fs.readFileSync(path.join(DEMO_FILES_DIR, 'profundum', 'demo.json'), 'utf8')) as unknown;
const RUN_CONFIGURATION = { schemaVersion: 1, process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
  capture: { videoSize: { width: 1280, height: 720 } }, retries: 1, audibleWindowMs: 250 };
const IDS = ['the_mass', 'bass_morph', 'glide_line'];
/** A transport sample inside every segment's content (content starts 1.5 s after the loop, at 48 kHz). */
const MID_TAKE_SAMPLE = 48000 * 3;

// ---- The rig -----------------------------------------------------------------------------------------------------------

/**
 * One scripted capture per take: the scripted capture keeps an aborted take current while its host is gone, so a crash
 * case needs a fresh one per attempt (as tests/helpers/engine-run-context.ts does for `capturePerTake`).
 */
function perTakeCapture(script: CaptureScript, clock: Clock): ScriptedCapture {
  const takes: ScriptedCapture[] = [];
  const listeners = new Set<Parameters<CaptureController['onEvent']>[0]>();
  const first = scriptedCapture(script, { clock });
  const latest = (): ScriptedCapture => takes.at(-1) ?? first;
  return {
    component: 'capture',
    get calls() {
      return [...first.calls.filter((c) => c.method === 'preflight'), ...takes.flatMap((t) => t.calls)]
        .sort((a, b) => a.atMs - b.atMs);
    },
    get records() {
      return takes.flatMap((t) => t.records);
    },
    preflight: (env) => first.preflight(env),
    start(take) {
      const next = scriptedCapture({ ...script, attempts: [script.attempts?.[takes.length] ?? {}] }, { clock });
      for (const listener of listeners) next.onEvent(listener);
      takes.push(next);
      return next.start(take);
    },
    finish: (content) => latest().finish(content),
    abort: (reason) => latest().abort(reason),
    status: () => latest().status(),
    onEvent(listener) {
      listeners.add(listener);
      const offs = takes.map((t) => t.onEvent(listener));
      return () => {
        listeners.delete(listener);
        for (const off of offs) off();
      };
    },
  };
}

/** The adapter with some members replaced, the rest delegating (bound) to it. */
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

interface RigOptions {
  readonly host?: FakeEngineHostOptions;
  readonly capture?: CaptureScript;
  readonly capturePerTake?: boolean;
  readonly wrapHost?: (host: HostAdapter) => HostAdapter;
  /** run-configuration.json's `retries` (default RUN_CONFIGURATION's 1). */
  readonly retries?: number;
  /** Sees every run event as it is emitted. */
  readonly onEvent?: (event: RunEvent, project: EngineProject) => void;
}

interface Rig {
  readonly project: EngineProject;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  readonly events: RunEvent[];
  readonly run: () => Promise<Extract<RunResult, { kind: 'ran' }>>;
}

const hosts: FakeEngineHost[] = [];

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
});

async function rig(o: RigOptions = {}): Promise<Rig> {
  const project = await buildEngineProject(temp.path, { demo: PROFUNDUM,
    runConfiguration: o.retries === undefined ? RUN_CONFIGURATION : { ...RUN_CONFIGURATION, retries: o.retries } });
  const host = fakeEngineHost({ clock: systemClock, ...o.host });
  hosts.push(host);
  const capture = o.capturePerTake === true ? perTakeCapture(o.capture ?? {}, systemClock)
    : scriptedCapture(o.capture ?? {}, { clock: systemClock });
  const { wrapHost } = o;
  const deps: Partial<EngineDeps> = {
    openHost: wrapHost === undefined ? host.openHost : async (options) => wrapHost(await host.openHost(options)),
    createCapture: () => capture,
    clock: systemClock,
  };
  const engine = createExecutionEngine(deps);
  const events: RunEvent[] = [];
  engine.onEvent((e) => {
    events.push(e);
    o.onEvent?.(e, project);
  });
  const request: RunRequest = { projectDir: project.dir, hostExe: project.hostExe, mode: 'full', dryRun: false,
    env: project.env, commandLine: ['krate-demo', 'run', project.dir] };
  return {
    project, host, capture, events,
    run: async () => {
      const result = await driveEngine(engine.run(request));
      if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}: ${JSON.stringify(result).slice(0, 2000)}`);
      return result;
    },
  };
}

function outcomes(record: RunRecord): [string, string, string | null, string | null][] {
  return record.segments.map((s) => [s.id, s.outcome, s.category, s.reason]);
}

function lockGone(project: EngineProject): boolean {
  return !fs.existsSync(path.join(project.dir, 'execution', 'run.lock'));
}

// ---- SC-004: one case per category, at the run level --------------------------------------------------------------

interface RunFailureCase {
  readonly name: string;
  readonly options: RigOptions;
  readonly segments: [string, string, string | null, string | null][];
  readonly state: RunRecord['state'];
  readonly category: string | null;
  readonly reason: string | null;
  readonly exit: number;
}

let captureStates = 0;
const CASES: readonly RunFailureCase[] = [
  { name: 'capture failure retried once then capture_failed',
    options: { capture: { attempts: [{ fail: { at: 'finish', category: 'recorder_exited' } },
      { fail: { at: 'finish', category: 'recorder_exited' } }] } },
    segments: [['the_mass', 'failed', 'capture_failed', 'recorder_exited'], ['bass_morph', 'completed', null, null],
      ['glide_line', 'completed', null, null]],
    state: 'failed', category: 'capture_failed', reason: 'recorder_exited', exit: 4 },
  { name: 'action timeout', options: { host: { presetLoadDelayMs: 400 } },
    segments: [['the_mass', 'completed', null, null], ['bass_morph', 'completed', null, null],
      ['glide_line', 'failed', 'action_failed', null]],
    state: 'failed', category: 'action_failed', reason: null, exit: 4 },
  { name: 'host crash', options: { capturePerTake: true, host: { crashAtSample: [MID_TAKE_SAMPLE, null] } },
    segments: IDS.map((id) => [id, 'completed', null, null]),
    state: 'completed', category: null, reason: null, exit: 0 },
  { name: 'failed precondition', options: { onEvent: (e, project) => {
    if (e.type === 'segment_ended' && e.segmentId === 'the_mass') fs.appendFileSync(project.paths.demo, '\n');
  } },
  segments: [['the_mass', 'completed', null, null], ['bass_morph', 'not_run', 'precondition_failed', 'demo_file_changed'],
    ['glide_line', 'not_run', null, null]],
  state: 'failed', category: 'precondition_failed', reason: 'demo_file_changed', exit: 6 },
  { name: 'editor unavailable on open', options: { host: { editorOpenError: [true, false] } },
    segments: [['the_mass', 'failed', 'editor_unavailable', 'open'], ['bass_morph', 'completed', null, null],
      ['glide_line', 'completed', null, null]],
    state: 'failed', category: 'editor_unavailable', reason: 'open', exit: 4 },
  { name: 'editor unavailable on close', options: { host: { editorCloseError: true } },
    segments: IDS.map((id) => [id, 'completed', null, null]),
    state: 'completed', category: null, reason: null, exit: 0 },
  { name: 'entry_state_failed', options: { wrapHost: wrapWith((host) => ({
    captureState: async () => {
      captureStates += 1;
      const blob = await host.captureState();
      return captureStates === 2 ? { ...blob, component: { ...blob.component, sha256: 'e'.repeat(64) } } : blob;
    },
  })) },
  segments: [['the_mass', 'failed', 'entry_state_failed', null], ['bass_morph', 'completed', null, null],
    ['glide_line', 'completed', null, null]],
  state: 'failed', category: 'entry_state_failed', reason: null, exit: 4 },
];

describe('SC-004 at the run level (FR-016, FR-041, FR-048)', () => {
  it.each(CASES)('$name', async (c) => {
    captureStates = 0;
    const r = await rig(c.options);
    const result = await r.run();
    expect(outcomes(result.record)).toEqual(c.segments);
    expect(result.record.state).toBe(c.state);
    expect(result.record.category).toBe(c.category);
    expect(result.record.reason).toBe(c.reason);
    expect(result.exitCode).toBe(c.exit);
    expect(result.record.exitCode).toBe(c.exit);
    expect(lockGone(r.project)).toBe(true);
    expect(r.events.at(-1)).toMatchObject({ type: 'run_ended', state: c.state, exitCode: c.exit });
    // Every session the run opened has ended, its record embedded (step 15).
    expect(r.host.sessions.every((s) => s.exited)).toBe(true);
    expect(result.record.hostSessions.every((h) => h.record !== null)).toBe(true);
  });

  it('host crash with retries 0: host_failed(crashed), the crashed session left alone, the next segment on spawn 2',
    async () => {
      // The requests the crashed session had received when its process exited (the first take's session).
      let atExit = -1;
      const seen: { host?: FakeEngineHost } = {};
      const r = await rig({ capturePerTake: true, retries: 0, host: { crashAtSample: [MID_TAKE_SAMPLE, null] },
        onEvent: (e) => {
          const first = seen.host?.sessions[0];
          if (e.type !== 'take_started' || first === undefined || atExit !== -1) return;
          first.process.once('exit', () => {
            atExit = first.received.length;
          });
        } });
      seen.host = r.host;
      const result = await r.run();
      expect(outcomes(result.record)).toEqual([['the_mass', 'failed', 'host_failed', 'crashed'],
        ['bass_morph', 'completed', null, null], ['glide_line', 'completed', null, null]]);
      expect(result.record.state).toBe('failed');
      expect(result.exitCode).toBe(4);
      expect(result.record.exitCode).toBe(4);
      // One attempt (no retry), on session 1; the next segment opens session 2 (the launcher seam called twice).
      expect(result.record.segments[0]?.attempts.map((a) => a.hostSessionNumber)).toEqual([1]);
      expect(result.record.segments[1]?.attempts.map((a) => a.hostSessionNumber)).toEqual([2]);
      expect(r.host.spawns).toHaveLength(2);
      // The crashed session's record is embedded with the outcome crashed.
      expect(result.record.hostSessions[0]?.record?.outcome).toBe('crashed');
      // No further request reached the crashed session after its process exited.
      const crashed = r.host.sessions[0];
      expect(atExit).toBeGreaterThan(0);
      expect(crashed?.exited).toBe(true);
      expect(crashed?.received.length).toBe(atExit);
      // The crashed take was aborted (never finished) before the next take started, and no take is in progress at the
      // end: the scripted capture has no recorder process, its state is the plan's bar (plan.md section 7.2 row SC-004).
      expect(r.capture.calls.map((c) => c.method)).toEqual(['preflight', 'start', 'abort', 'start', 'finish', 'start',
        'finish']);
      expect(['starting', 'recording', 'finishing']).not.toContain(r.capture.status().state);
      expect(lockGone(r.project)).toBe(true);
    });

  it('editor unavailable on close is a warning on the record', async () => {
    const result = await (await rig({ host: { editorCloseError: true } })).run();
    expect(result.record.warnings.map((w) => [w.name, w.segmentId])).toEqual(
      IDS.map((id) => ['editor_unavailable_close', id]));
  });
});

// ---- FR-042 at the end of the run ----------------------------------------------------------------------------------------

const CLEANUP_STEPS = ['scheduleCleared', 'notesReleased', 'captureStopped', 'processStopped', 'editorClosed',
  'stateReset'] as const;

describe('FR-042 at the end of the run', () => {
  it('a completed run cleans its live session up, each step with its result in the run record', async () => {
    const r = await rig();
    const result = await r.run();
    expect(result.exitCode).toBe(0);
    const entry = result.record.hostSessions[0];
    for (const step of CLEANUP_STEPS) {
      expect(entry?.cleanup?.[step].result, step).toBe('ok');
      expect(entry?.cleanup?.[step].at, step).not.toBeNull();
    }
    expect(entry?.record?.outcome).toBe('stopped');
    // On the wire: the steps after the last take, before the session's shutdown.
    const sent = (r.host.sessions[0]?.received ?? []).map((m) => m.method);
    const tail = sent.slice(sent.lastIndexOf('editor.close') + 1);
    const order = ['schedule.clear', 'transport.panic', 'state.apply', 'state.capture'].map((m) => tail.indexOf(m));
    expect(order.every((i) => i >= 0)).toBe(true);
    expect(order).toEqual([...order].sort((a, b) => a - b));
  });

  it('a session that ended during the run gets no step and carries no cleanup', async () => {
    const r = await rig({ capturePerTake: true, host: { crashAtSample: [MID_TAKE_SAMPLE, null] } });
    const { record } = await r.run();
    expect(record.hostSessions.map((h) => h.cleanup === undefined)).toEqual([true, false]);
  });

  it('a step that fails at the end aborts the session: killed', async () => {
    let ended = 0;
    const r = await rig({
      onEvent: (e) => {
        if (e.type === 'segment_ended') ended += 1;
      },
      wrapHost: wrapWith((host) => ({
        resetToKnownState: () => (ended === IDS.length ? Promise.reject(new Error('refused by the test'))
          : host.resetToKnownState()),
      })),
    });
    const result = await r.run();
    expect(result.record.hostSessions[0]?.cleanup?.stateReset.result).toBe('failed');
    expect(result.record.hostSessions[0]?.record?.outcome).toBe('killed');
    expect(result.exitCode).toBe(0); // every segment's recording is whole
  });
});

// ---- SC-028 -----------------------------------------------------------------------------------------------------------

describe('SC-028 at the run level', () => {
  it('crash every attempt', async () => {
    const r = await rig({ capturePerTake: true, host: { crashAtSample: [MID_TAKE_SAMPLE, MID_TAKE_SAMPLE, null] } });
    const result = await r.run();
    expect(result.exitCode).toBe(4);
    expect(result.record.state).toBe('failed');
    expect(outcomes(result.record)).toEqual([['the_mass', 'failed', 'host_failed', 'crashed'],
      ['bass_morph', 'completed', null, null], ['glide_line', 'completed', null, null]]);
    expect(r.host.spawns).toHaveLength(3);
    expect(result.record.segments[0]?.attempts.map((a) => a.hostSessionNumber)).toEqual([1, 2]);
    expect(result.record.segments[1]?.attempts.map((a) => a.hostSessionNumber)).toEqual([3]);
    expect(result.record.hostSessions.map((h) => h.record?.outcome)).toEqual(['crashed', 'crashed', 'stopped']);
  });
});

// ---- FR-047 -----------------------------------------------------------------------------------------------------------

const TAKE_LEVEL: readonly FailureCategory[] = ['host_not_realtime', 'size_mismatch', 'window_off_output',
  'settle_too_short', 'slate_unsupported'];

describe('FR-047', () => {
  it.each(TAKE_LEVEL)('configuration category from capture.start ends the run exit 6: %s', async (category) => {
    // Segment 2's take: segment 1 ran, segment 2 and every later one are not_run.
    const r = await rig({ capture: { attempts: [{}, { fail: { at: 'start', category } }] } });
    const result = await r.run();
    expect(result.exitCode).toBe(6);
    expect(result.record.state).toBe('failed');
    expect(result.record.category).toBe('precondition_failed');
    expect(result.record.reason).toBe(category);
    expect(outcomes(result.record)).toEqual([['the_mass', 'completed', null, null],
      ['bass_morph', 'not_run', 'precondition_failed', category], ['glide_line', 'not_run', null, null]]);
    expect(r.capture.calls.filter((c) => c.method === 'start')).toHaveLength(2);
    expect(r.events.filter((e) => e.type === 'retry_scheduled')).toHaveLength(0);
    expect(lockGone(r.project)).toBe(true);
  });
});
