// SC-011 (TS), SC-016 (TS), SC-023, SC-024 (TS), SC-041, SC-042, SC-044 (TS), SC-046 (fake-host half), SC-047 (fake-host
// half): the host adapter against the in-memory fake host on vitest fake timers (specs/krate-demo-phase5/spec.md FR-082,
// FR-090 to FR-092, FR-101, FR-102, FR-106, FR-111, FR-112, FR-145, FR-147, DS11; plan.md PD14, PD18, D-6, section 3.21
// `adapter.ts`, section 7.3 row "SC-011, 016, 023, ... TS"; tasks.md T037). Green from T078.
//
// Every case opens its session through `openHostSession` with `fakeLauncher()`, a temp `recordDir` / `workDir`, the
// fixture-shaped map `{gain: 0, bypass: 1}` (fixture-plugin/src/fixture_ids.h:27-28) and a fake dump holding IDs 0 and
// 1. No clock or timeouts are passed, so the adapter runs on `systemClock` with PD18's defaults (2000 ms, 30 000 ms for
// the long methods, 500 ms for the abort panic), and vitest's fake timers drive both it and the fake host. No case has
// a wall-clock bar: real time is only a 5 s safety limit while the event loop settles.
//
// Phase 25 (specs/krate-demo-phase25/tasks.md T017): the refusal of an older host, a program set while stopped or sent in
// an upload, and the controllers a panic and a stop return (its spec FR-013 to FR-015, SC-007).
//
// The spec's 5 s `state.reset` (SC-023) runs twice: as `state.apply` through `resetToKnownState()` (FR-145 makes it one
// `state.apply`; the adapter has no operation that sends `state.reset`, `HostAdapter`, src/host/index.ts), and as a
// `state.reset` request sent by the protocol client itself, with the timeout `requestTimeoutMs` gives it (PD18).

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { openHostSession } from '../../src/host/adapter.ts';
import { DEFAULT_HOST_TIMEOUTS, HostClient, requestTimeoutMs } from '../../src/host/client.ts';
import { systemClock } from '../../src/host/clock.ts';
import { HostAdapterError, type HostErrorName } from '../../src/host/errors.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { WireParamEntry, WireParams } from '../../src/host/protocol.ts';
import { validateSessionRecord } from '../../src/host/schemas.ts';
import type {
  HostOutcome,
  HostSessionOptions,
  HostSessionRecord,
  ParameterIdMap,
  ScheduleItem,
  StateBlob,
  VstParamId,
} from '../../src/host/types.ts';
import { FakeHostCore, type FakeHostMidi, type FakeHostOptions } from '../helpers/fake-host-core.ts';
import { createFakeHostProcess, fakeLauncher } from '../helpers/fake-host-process.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const temp = useTempDir('krate-demo-p5-adapter-');

// VST3 ParameterInfo flags (extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:75 and :102).
const K_CAN_AUTOMATE = 1 << 0;
const K_IS_BYPASS = 1 << 16;

/** The fixture's two parameters as `plugin.listParameters` reports them (fixture_ids.h:27-28). */
const DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: 'dB', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: K_CAN_AUTOMATE, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false,
    isHidden: false, isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.0',
  },
  {
    index: 1, id: 1, title: 'Bypass', shortTitle: 'Byp', units: '', stepCount: 1, defaultNormalizedValue: 0,
    unitId: 0, flags: K_CAN_AUTOMATE | K_IS_BYPASS, canAutomate: true, isReadOnly: false, isWrapAround: false,
    isList: false, isHidden: false, isProgramChange: false, isBypass: true, value: 0, valueString: 'Off',
    valueStrings: ['Off', 'On'],
  },
];

const FIXTURE_MAP: ParameterIdMap = {
  entries: [
    { semanticId: 'gain', vstId: 0 as VstParamId },
    { semanticId: 'bypass', vstId: 1 as VstParamId },
  ],
};

/** The exit code Node reports for a host that died on an access violation (0xC0000005). */
const ACCESS_VIOLATION_EXIT = 3235774465;

const BLOCK = 256;

function stateBytes(text: string): StateBlob['component'] {
  const bytes = Buffer.from(text);
  return { base64: bytes.toString('base64'), sha256: createHash('sha256').update(bytes).digest('hex'), bytes: bytes.length };
}

const BASELINE: StateBlob = { component: stateBytes('baseline component'), controller: stateBytes('baseline controller') };
const REGISTERED: StateBlob = { component: stateBytes('registered component'), controller: stateBytes('registered ctl') };

/** A schema-valid `plugin.load` result (plan section 3.5), for a load the test answers late. */
const PLUGIN_LOAD_RESULT = {
  classInfo: {
    name: 'Fake', vendor: 'Krate Audio', version: '0.0.0', sdkVersion: 'VST 3.8.0', category: 'Audio Module Class',
    classId: '0'.repeat(32), controllerClassId: '1'.repeat(32),
  },
  parameterCount: DUMP.length,
  tailSamples: '0',
  latencySamples: 0,
  buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
  setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
};

/** A schema-valid `process.stop` result (plan section 3.5) with the given frames and overflow counts. */
function stopResult(over: { frames?: number; wavRingOverflows?: number; mirrorOverflows?: number } = {}): unknown {
  const frames = over.frames ?? 0;
  return {
    steps: [
      { step: 'note_offs', thread: 'audio' }, { step: 'tail_blocks', thread: 'audio' },
      { step: 'wav_closed', thread: 'writer' }, { step: 'setProcessing(false)', thread: 'ui' },
      { step: 'setActive(false)', thread: 'ui' },
    ],
    tailBlocks: 0,
    blocks: frames / BLOCK,
    frames,
    wavFrames: frames,
    wavRingOverflows: over.wavRingOverflows ?? 0,
    mirrorOverflows: over.mirrorOverflows ?? 0,
    releasedNotes: [],
  };
}

/** A `schedule.applied` notification's params (plan section 3.5). */
function appliedParams(uploadId: number, completedTransitions: readonly number[], final: boolean): unknown {
  return {
    uploadId, applied: 1, dropped: 0, firstAppliedSample: 0, lastAppliedSample: 0, mismatches: 0, completedTransitions,
    final,
  };
}

// ---- Settling the event loop without moving the fake clock --------------------------------------------------------

/** Lets nextTick, microtasks and stream events run (setImmediate is not faked); the fake clock does not move. */
async function flush(rounds = 20): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

/** Waits for `condition` while firing only the fake timers already due; 5 s of real time is a safety limit, not a bar. */
async function until(condition: () => boolean, what: string): Promise<void> {
  const deadline = Date.now() + 5000;
  while (!condition()) {
    if (Date.now() > deadline) throw new Error(`gave up waiting for ${what} (the fake clock was not advanced)`);
    await vi.advanceTimersByTimeAsync(0);
    await flush(1);
  }
}

/** Advances the fake clock by `ms`, then lets everything that became due settle. */
async function advance(ms: number): Promise<void> {
  await vi.advanceTimersByTimeAsync(ms);
  await flush();
}

class Pending<T> {
  state: 'pending' | 'resolved' | 'rejected' = 'pending';
  value: T | undefined;
  error: unknown;

  constructor(promise: Promise<T>) {
    void promise.then(
      (value) => {
        this.state = 'resolved';
        this.value = value;
      },
      (error: unknown) => {
        this.state = 'rejected';
        this.error = error;
      },
    );
  }
}

/** Runs a call to completion without moving the fake clock. */
async function run<T>(promise: Promise<T>): Promise<T> {
  const pending = new Pending(promise);
  await until(() => pending.state !== 'pending', 'the call to settle');
  return promise;
}

/** Runs a call that must reject and returns its error. */
async function failure(promise: Promise<unknown>): Promise<unknown> {
  const pending = new Pending(promise);
  await until(() => pending.state !== 'pending', 'the call to settle');
  if (pending.state !== 'rejected') throw new Error('expected a rejection, the call resolved');
  return pending.error;
}

function expectHostError(error: unknown, name: HostErrorName): HostAdapterError {
  expect(error).toBeInstanceOf(HostAdapterError);
  const typed = error as HostAdapterError;
  expect(typed.name_).toBe(name);
  return typed;
}

// ---- The harness: one fake host, one session -----------------------------------------------------------------------

interface Harness {
  readonly core: FakeHostCore;
  readonly fake: ReturnType<typeof fakeLauncher>;
  readonly options: HostSessionOptions;
  readonly recordDir: string;
  readonly workDir: string;
  readonly modulePath: string;
  kills: number;
  exited: boolean;
}

let live: Harness | undefined;

function harness(
  setup: { parameterMap?: ParameterIdMap }
    & Pick<FakeHostOptions, 'protocol' | 'midi' | 'returnedControllers' | 'olderHost'> = {},
): Harness {
  const root = temp.path;
  const recordDir = path.join(root, 'record');
  const workDir = path.join(root, 'work');
  const modulePath = path.join(root, 'Fixture.vst3');
  const hostExe = path.join(root, 'krate_demo_host.exe');
  for (const dir of [recordDir, workDir, modulePath]) fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(hostExe, 'not a real host: the fake launcher never starts it');

  const { parameterMap, ...hostOptions } = setup;
  const core = new FakeHostCore({ dump: DUMP, ...hostOptions });
  const fake = fakeLauncher(() => core);
  const env = { ...process.env, ...stubVst3Roots(root).overrides };

  const h: Harness = {
    core,
    fake,
    recordDir,
    workDir,
    modulePath,
    kills: 0,
    exited: false,
    options: {
      hostExe,
      modulePath,
      parameterMap: parameterMap ?? FIXTURE_MAP,
      presetMap: { entries: [] },
      recordDir,
      workDir,
      env,
      launcher: (exe, args, childEnv) => {
        const child = fake.launcher(exe, args, childEnv);
        const kill = child.kill.bind(child);
        child.kill = () => {
          h.kills += 1;
          return kill();
        };
        child.once('exit', () => {
          h.exited = true;
        });
        return child;
      },
    },
  };

  // The host's shutdown as the real one runs it (plan section 3.20): reply, `host.exiting`, exit code 0.
  core.on('host.shutdown', (_params, id) => {
    core.reply(id, { exiting: true });
    core.notify('host.exiting', { reason: 'shutdown' });
    fake.last().exitWith(0, null);
  });
  core.on('state.capture', (_params, id) => {
    core.reply(id, { ...BASELINE, lastBlock: null });
  });

  live = h;
  return h;
}

async function open(h: Harness): Promise<HostAdapter> {
  return run(openHostSession(h.options));
}

function sentMethods(h: Harness, from = 0): string[] {
  return h.core.received.slice(from).map((r) => r.method);
}

function requestsOf(h: Harness, method: string): { params: unknown; id: unknown }[] {
  return h.core.received.filter((r) => r.method === method);
}

function recordFile(h: Harness): string {
  return path.join(h.recordDir, 'host-session.json');
}

/** Waits for `host-session.json`, checks it against the session schema and returns it. */
async function readRecord(h: Harness): Promise<HostSessionRecord> {
  await until(() => fs.existsSync(recordFile(h)), 'host-session.json');
  const record: unknown = JSON.parse(fs.readFileSync(recordFile(h), 'utf8'));
  expect(validateSessionRecord(record)).toEqual({ ok: true });
  return record as HostSessionRecord;
}

/** SC-023: the record names the adapter's protocol log and the host log path the host was started with. */
function expectLogsInRecord(h: Harness, record: HostSessionRecord): void {
  expect(record.protocolLog).toBe(path.join(h.workDir, 'protocol.jsonl'));
  expect(fs.existsSync(record.protocolLog)).toBe(true);
  const args = h.fake.spawns[0]?.args ?? [];
  const logAt = args.indexOf('--log');
  expect(logAt).toBeGreaterThanOrEqual(0);
  expect(record.hostLog).toBe(args[logAt + 1]);
}

async function expectOutcomeRecord(h: Harness, outcome: HostOutcome): Promise<HostSessionRecord> {
  const record = await readRecord(h);
  expect(outcome.recordPath).toBe(recordFile(h));
  expect(outcome.record).toEqual(record);
  expect(outcome.outcome).toBe(record.outcome);
  return record;
}

function wavPath(h: Harness, name: string): string {
  return path.join(h.workDir, name);
}

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(async () => {
  const h = live;
  live = undefined;
  // A case that left its host running ends it here, so the adapter removes its session directory.
  if (h !== undefined && h.fake.spawns.length > 0 && !h.exited) {
    h.fake.last().exitWith(1, null);
    await until(() => h.exited, 'the fake host to exit at teardown');
    await flush();
  }
  vi.clearAllTimers();
  vi.useRealTimers();
});

// ---- The open sequence -----------------------------------------------------------------------------------------------

describe('open: load, map check, baseline (FR-102, FR-145)', () => {
  it('loads the module by its path, lists the parameters, then captures exactly one baseline (SC-047)', async () => {
    const h = harness();
    await open(h);

    expect(h.fake.spawns).toHaveLength(1);
    const methods = sentMethods(h);
    const load = methods.indexOf('plugin.load');
    const list = methods.indexOf('plugin.listParameters');
    const capture = methods.indexOf('state.capture');
    expect(load).toBeGreaterThanOrEqual(0);
    expect(list).toBeGreaterThan(load);
    expect(capture).toBeGreaterThan(list);
    expect(methods.filter((m) => m === 'state.capture')).toHaveLength(1);
    expect((requestsOf(h, 'plugin.load')[0]?.params as WireParams['plugin.load']).path).toBe(h.modulePath);
  });

  it('a mapped ParamID absent from the dump fails the load with ParameterMapMismatch and unloads (SC-042)', async () => {
    const h = harness({
      parameterMap: { entries: [...FIXTURE_MAP.entries, { semanticId: 'cutoff', vstId: 7 as VstParamId }] },
    });
    const error = expectHostError(await failure(openHostSession(h.options)), 'ParameterMapMismatch');

    expect(error.message).toContain('cutoff');
    const listed = JSON.stringify(error.data);
    expect(listed).toContain('"semanticId":"cutoff"');
    expect(listed).toContain('"vstId":7');
    expect(listed).not.toContain('"semanticId":"gain"');
    const methods = sentMethods(h);
    expect(methods.indexOf('plugin.unload')).toBeGreaterThan(methods.indexOf('plugin.listParameters'));
    expect(methods).not.toContain('state.capture');
  });
});

// ---- PluginControl ------------------------------------------------------------------------------------------------

describe('setParameter resolution (FR-101, FR-147, SC-046)', () => {
  it('an ID absent from either map is refused by name with 0 messages sent', async () => {
    const h = harness();
    const adapter = await open(h);
    const before = h.core.received.length;

    expectHostError(await failure(adapter.setParameter('cutoff', 0.5)), 'UnknownParameter');
    expectHostError(await failure(adapter.getParameter('cutoff')), 'UnknownParameter');
    expectHostError(await failure(adapter.loadPreset('init')), 'UnknownPreset');
    expect(h.core.received).toHaveLength(before);
  });

  it('an immediate setParameter sends exactly one param.set and resolves on its reply', async () => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('param.set', (params, id) => {
      setTimeout(() => {
        const { id: vstId, value } = params as WireParams['param.set'];
        h.core.reply(id, { id: vstId, value, block: null, sample: null });
      }, 100);
    });
    const before = h.core.received.length;

    const set = new Pending(adapter.setParameter('gain', 0.3));
    await advance(99);
    expect(set.state).toBe('pending');
    await advance(1);
    expect(set.state).toBe('resolved');

    expect(sentMethods(h, before)).toEqual(['param.set']);
    expect(requestsOf(h, 'param.set')[0]?.params).toEqual({ id: 0, value: 0.3 });
  });

  it('a ramp while no run is processing rejects not_processing with 0 messages sent', async () => {
    const h = harness();
    const adapter = await open(h);
    const before = h.core.received.length;

    expectHostError(await failure(adapter.setParameter('gain', 0.8, { rampDurationMs: 100 })), 'not_processing');
    expect(h.core.received).toHaveLength(before);
  });

  it('a ramp sends one schedule.upload, no param.set, and resolves only when schedule.applied names its transition', async () => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('schedule.upload', (params, id) => {
      const { entries } = params as WireParams['schedule.upload'];
      const transitions = entries.filter((e): e is WireParamEntry => e.kind === 'param').map((e) => e.transition);
      h.core.reply(id, {
        uploadId: 7, accepted: entries.length, firstSample: entries[0]?.sample ?? 0, lastSample: entries.at(-1)?.sample ?? 0,
        transitions: [...new Set(transitions)],
      });
    });
    await run(adapter.start(wavPath(h, 'ramp.wav')));
    const before = h.core.received.length;

    const ramp = new Pending(adapter.setParameter('gain', 0.8, { rampDurationMs: 100 }));
    await until(() => requestsOf(h, 'schedule.upload').length === 1, 'the ramp upload');
    await flush();
    expect(ramp.state).toBe('pending'); // the upload's acknowledgement does not resolve it

    const upload = requestsOf(h, 'schedule.upload')[0]?.params as WireParams['schedule.upload'];
    const paramEntries = upload.entries.filter((e): e is WireParamEntry => e.kind === 'param');
    expect(paramEntries.length).toBeGreaterThan(0);
    expect(paramEntries.every((e) => e.id === 0)).toBe(true);
    const transition = paramEntries[0]?.transition ?? -1;

    h.core.notify('schedule.applied', appliedParams(7, [], false));
    await flush();
    expect(ramp.state).toBe('pending'); // a report that does not name the transition does not resolve it

    h.core.notify('schedule.applied', appliedParams(7, [transition], true));
    await until(() => ramp.state !== 'pending', 'the ramp to complete');
    expect(ramp.state).toBe('resolved');

    const methods = sentMethods(h, before);
    expect(methods.filter((m) => m === 'schedule.upload')).toHaveLength(1);
    expect(methods).not.toContain('param.set');
  });

  it('a stop before the transition completes rejects the pending ramp', async () => {
    const h = harness();
    const adapter = await open(h);
    await run(adapter.start(wavPath(h, 'ramp.wav')));

    const ramp = new Pending(adapter.setParameter('gain', 0.8, { rampDurationMs: 100 }));
    await until(() => requestsOf(h, 'schedule.upload').length === 1, 'the ramp upload');
    await flush();
    expect(ramp.state).toBe('pending');

    await run(adapter.stop());
    await until(() => ramp.state !== 'pending', 'the ramp to settle');
    expectHostError(ramp.error, 'not_processing');
  });
});

describe('baseline and resetToKnownState (FR-145, SC-047)', () => {
  it('sends one state.apply with the captured baseline, then with a registered one', async () => {
    const h = harness();
    const adapter = await open(h);

    let before = h.core.received.length;
    await run(adapter.resetToKnownState());
    expect(sentMethods(h, before)).toEqual(['state.apply']);
    expect(requestsOf(h, 'state.apply')[0]?.params).toEqual({
      component: BASELINE.component.base64, controller: BASELINE.controller.base64,
    });

    adapter.registerBaseline(REGISTERED);
    before = h.core.received.length;
    await run(adapter.resetToKnownState());
    expect(sentMethods(h, before)).toEqual(['state.apply']);
    expect(requestsOf(h, 'state.apply')[1]?.params).toEqual({
      component: REGISTERED.component.base64, controller: REGISTERED.controller.base64,
    });
  });

  it('drops the cached current values: the next ramp reads param.get again', async () => {
    const h = harness();
    const adapter = await open(h);
    const paramGets = (from: number): number => sentMethods(h, from).filter((m) => m === 'param.get').length;

    await run(adapter.start(wavPath(h, 'one.wav')));
    await run(adapter.setParameter('gain', 0.2));
    let before = h.core.received.length;
    const cachedRamp = new Pending(adapter.setParameter('gain', 0.8, { rampDurationMs: 100 }));
    await until(() => requestsOf(h, 'schedule.upload').length === 1, 'the first ramp upload');
    expect(paramGets(before)).toBe(0); // the live set's 0.2 is the start value
    await run(adapter.stop());
    await until(() => cachedRamp.state !== 'pending', 'the first ramp to settle');

    await run(adapter.resetToKnownState());
    await run(adapter.start(wavPath(h, 'two.wav')));
    before = h.core.received.length;
    const freshRamp = new Pending(adapter.setParameter('gain', 0.8, { rampDurationMs: 100 }));
    await until(() => requestsOf(h, 'schedule.upload').length === 2, 'the second ramp upload');
    expect(paramGets(before)).toBe(1);
    expect(requestsOf(h, 'param.get').at(-1)?.params).toEqual({ id: 0 });
    await run(adapter.stop());
    await until(() => freshRamp.state !== 'pending', 'the second ramp to settle');
  });

  it('is refused processing_active during a run', async () => {
    const h = harness();
    const adapter = await open(h);
    await run(adapter.start(wavPath(h, 'run.wav')));
    // The host refuses state.apply while processing (FR-066); the fake answers as it would.
    h.core.on('state.apply', (_params, id) => {
      h.core.replyError(id, -32016, 'processing_active');
    });

    expectHostError(await failure(adapter.resetToKnownState()), 'processing_active');
  });
});

// ---- Later MIDI actions (specs/krate-demo-phase25/plan.md section 3.8) ------------------------------------------------

/** A plugin with a bend, a modulation wheel and channel pressure on channel 0, and eight programs on it. */
const MIDI: FakeHostMidi = {
  controllers: [
    { kind: 'pitchBend', channel: 0, id: 2, default: 8192 },
    { kind: 'controlChange', controller: 1, channel: 0, id: 3, default: 0 },
    { kind: 'channelPressure', channel: 0, id: 4, default: 0 },
  ],
  programs: [{ channel: 0, id: 5, count: 8 }],
};

describe('an older host (phase 25 FR-013, SC-007)', () => {
  const tooOld = (what: string): string =>
    `the host 0.0.0 does not ${what}: it is older than the application; build or install the host again`;

  it.each<[string, ScheduleItem]>([
    ['controlChange', { kind: 'control', atMs: 0, type: 'controlChange', controller: 1, value: 64 }],
    ['pitchBend', { kind: 'control', atMs: 0, type: 'pitchBend', value: 12288, ramp: { from: 8192, durationMs: 100 } }],
    ['channelPressure', { kind: 'control', atMs: 0, type: 'channelPressure', value: 64 }],
    ['programChange', { kind: 'program', atMs: 0, program: 1 }],
    ['pitchBend', {
      kind: 'sequence', atMs: 0, steps: [{ kind: 'event', event: { timeMs: 0, type: 'pitchBend', value: 12288 } }],
    }],
  ])('refuses an upload that needs %s before it sends anything', async (kind, item) => {
    const h = harness({ olderHost: true });
    const adapter = await open(h);
    const before = h.core.received.length;

    // The ramp has no `from`, so an upload that got as far as its transitions would send a param.get.
    const upload = adapter.uploadSchedule([{ kind: 'ramp', parameter: 'gain', to: 1, durationMs: 100, atMs: 0 }, item], { atSample: 0 });
    const error = expectHostError(await failure(upload), 'unsupported_event_type');
    expect(error.message).toBe(tooOld(`send ${kind}`));
    await flush();
    expect(sentMethods(h, before)).toEqual([]);
  });

  it('still takes an upload of notes', async () => {
    const h = harness({ olderHost: true });
    const adapter = await open(h);
    await run(adapter.uploadSchedule([{ kind: 'note', atMs: 0, note: 60, velocity: 100, durationMs: 10 }], { atSample: 0 }));
    expect(requestsOf(h, 'schedule.upload')).toHaveLength(1);
  });

  it('pluginMidi() is undefined, setProgram names the older host and sends nothing, panic() returns an empty list', async () => {
    const h = harness({ olderHost: true });
    const adapter = await open(h);
    expect(await run(adapter.pluginMidi())).toBeUndefined();

    const before = h.core.received.length;
    const error = expectHostError(await failure(adapter.setProgram(0, 1)), 'unsupported_event_type');
    expect(error.message).toBe(tooOld('send programChange'));
    expect(sentMethods(h, before)).toEqual([]);

    expect(await run(adapter.panic())).toEqual({ notes: [], controllers: [] });
    expect((await run(adapter.stop())).returnedControllers).toEqual([]);
    expect(sentMethods(h, before)).toEqual(['transport.panic', 'transport.panic', 'process.stop']); // no lookup
  });
});

describe('programs (phase 25 FR-014, DS7)', () => {
  it('sets a program while stopped and drops the cached values', async () => {
    const h = harness({ midi: MIDI });
    const adapter = await open(h);
    await run(adapter.setParameter('gain', 0.2));

    const before = h.core.received.length;
    await run(adapter.setProgram(0, 3));
    expect(sentMethods(h, before)).toEqual(['state.capture', 'param.set', 'state.capture']);
    expect(requestsOf(h, 'param.set').at(-1)?.params).toEqual({ id: 5, value: 3 / 7 });

    const ramped = h.core.received.length;
    await run(adapter.uploadSchedule([{ kind: 'ramp', parameter: 'gain', to: 1, durationMs: 10, atMs: 0 }], { atSample: 0 }));
    expect(sentMethods(h, ramped).filter((m) => m === 'param.get')).toHaveLength(1); // not the 0.2 set before the program
  });

  it.each([[0, 0], [7, 1]])('program %i of 8 is exactly %i', async (program, value) => {
    const h = harness({ midi: MIDI });
    const adapter = await open(h);
    await run(adapter.setProgram(0, program));
    expect(requestsOf(h, 'param.set').map((r) => r.params)).toEqual([{ id: 5, value }]);
  });

  it('refuses a channel without programs, a program the plugin does not have, and a call during a run', async () => {
    const h = harness({ midi: MIDI });
    const adapter = await open(h);
    let before = h.core.received.length;
    const unmapped = expectHostError(await failure(adapter.setProgram(1, 0)), 'controller_not_mapped');
    expect(unmapped.data).toEqual({ kind: 'programChange', channel: 1 });
    for (const program of [-1, 8, 0.5]) expectHostError(await failure(adapter.setProgram(0, program)), 'value_out_of_range');
    expect(sentMethods(h, before)).toEqual([]);

    await run(adapter.start(wavPath(h, 'run.wav')));
    before = h.core.received.length;
    expect(await failure(adapter.setProgram(0, 1))).toBeInstanceOf(RangeError);
    expect(sentMethods(h, before)).toEqual([]);
  });

  it('a program in an upload drops the cached values', async () => {
    const h = harness({ midi: MIDI });
    const adapter = await open(h);
    const rampToOne = { kind: 'ramp', parameter: 'gain', to: 1, durationMs: 10, atMs: 0 } as const;
    const paramGets = (from: number): number => sentMethods(h, from).filter((m) => m === 'param.get').length;

    await run(adapter.uploadSchedule([{ ...rampToOne, from: 0 }, { kind: 'program', atMs: 5, program: 1 }], { atSample: 0 }));
    let before = h.core.received.length;
    await run(adapter.uploadSchedule([rampToOne], { atSample: 0 }));
    expect(paramGets(before)).toBe(1); // the target of the ramp beside the program is not remembered

    before = h.core.received.length;
    await run(adapter.uploadSchedule([rampToOne], { atSample: 0 }));
    expect(paramGets(before)).toBe(0); // the target of an upload without a program is
  });
});

describe('what the plugin listens to and what an end returns (phase 25 FR-011, FR-015)', () => {
  const returnedControllers = [{ id: 2, value: 0.5 }, { id: 3, value: 0 }, { id: 99, value: 0 }];
  const returned = [
    { type: 'pitchBend', value: 8192 }, { type: 'controlChange', controller: 1, value: 0 }, { type: 'unmapped' },
  ];

  it('pluginMidi() answers the mapping read at the open, without a request', async () => {
    const h = harness({ midi: MIDI });
    const adapter = await open(h);
    const before = h.core.received.length;
    expect(await run(adapter.pluginMidi())).toEqual(MIDI);
    expect(h.core.received).toHaveLength(before);
  });

  it('a plugin that listens to nothing answers two empty lists, not undefined', async () => {
    const adapter = await open(harness());
    expect(await run(adapter.pluginMidi())).toEqual({ controllers: [], programs: [] });
  });

  it('panic and stop return the controllers without a ParamID', async () => {
    const h = harness({ midi: MIDI, returnedControllers });
    const adapter = await open(h);
    await run(adapter.start(wavPath(h, 'run.wav')));

    expect(await run(adapter.panic())).toEqual({ notes: [], controllers: returned });
    expect((await run(adapter.stop())).returnedControllers).toEqual(returned);
    expect(requestsOf(h, 'plugin.listParameters')).toHaveLength(1);
  });

  it('a plugin.restart with 1 << 5 drops the stored mapping, another flag does not', async () => {
    const h = harness({ midi: MIDI, returnedControllers });
    const adapter = await open(h);
    const lists = (): number => requestsOf(h, 'plugin.listParameters').length;
    expect(lists()).toBe(1);

    h.core.notify('plugin.restart', { flags: 1 << 2, named: ['kParamValuesChanged'], unhandled: [] });
    await flush();
    await run(adapter.pluginMidi());
    expect(lists()).toBe(1);

    // The plugin has moved its bend to ParamID 99.
    h.core.on('plugin.listParameters', (_params, id) => {
      h.core.reply(id, { parameters: DUMP, midi: { controllers: [{ kind: 'pitchBend', channel: 0, id: 99, default: 8192 }], programs: [] } });
    });
    h.core.notify('plugin.restart', { flags: 1 << 5, named: ['kMidiCCAssignmentChanged'], unhandled: [] });
    await flush();
    expect((await run(adapter.panic())).controllers).toEqual([
      { type: 'unmapped' }, { type: 'unmapped' }, { type: 'pitchBend', value: 8192 },
    ]);
    expect(lists()).toBe(2);
    await run(adapter.pluginMidi());
    expect(lists()).toBe(2);
  });
});

// ---- Process control, panic first, the record ----------------------------------------------------------------------

describe('panic first and the session record (FR-090, FR-111, SC-011, SC-016, SC-023, SC-044)', () => {
  it('stop() and shutdown() each send transport.panic first; a clean session records stopped and ok', async () => {
    const h = harness();
    const adapter = await open(h);
    await run(adapter.start(wavPath(h, 'run.wav')));

    let before = h.core.received.length;
    await run(adapter.stop());
    const stopMethods = sentMethods(h, before);
    expect(stopMethods[0]).toBe('transport.panic');
    expect(stopMethods.indexOf('process.stop')).toBeGreaterThan(0);

    before = h.core.received.length;
    const outcome = await run(adapter.shutdown());
    const shutdownMethods = sentMethods(h, before);
    expect(shutdownMethods[0]).toBe('transport.panic');
    expect(shutdownMethods.at(-1)).toBe('host.shutdown');

    const record = await expectOutcomeRecord(h, outcome);
    expect(record.outcome).toBe('stopped');
    expect(record.exit).toEqual({ code: 0, signal: null });
    expect(record.ok).toBe(true);
    expect(record.failures).toEqual([]);
    expect(h.kills).toBe(0);
    expectLogsInRecord(h, record);
  });

  it.each([
    ['wavRingOverflows', 3, 'wav_ring_overflow'],
    ['mirrorOverflows', 136, 'mirror_overflow'],
  ] as const)('a stop reply with %s %i makes the record ok: false with %s', async (field, count, name) => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('process.stop', (_params, id) => {
      h.core.reply(id, stopResult({ frames: 48128, [field]: count }));
    });
    await run(adapter.start(wavPath(h, 'run.wav')));
    await run(adapter.stop());

    const record = await expectOutcomeRecord(h, await run(adapter.shutdown()));
    expect(record.outcome).toBe('stopped');
    expect(record.ok).toBe(false);
    expect(record.failures).toEqual([{ name, count }]);
  });

  it.each([
    ['wavRingOverflows', 3, 'wav_ring_overflow'],
    ['mirrorOverflows', 136, 'mirror_overflow'],
  ] as const)('a run ended by shutdown() with %s %i records ok: false with %s (FR-025, FR-039)', async (field, count, name) => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('process.stop', (_params, id) => {
      h.core.reply(id, stopResult({ frames: 48128, [field]: count }));
    });
    await run(adapter.start(wavPath(h, 'run.wav')));

    const before = h.core.received.length;
    const record = await expectOutcomeRecord(h, await run(adapter.shutdown()));
    const methods = sentMethods(h, before);
    expect(methods[0]).toBe('transport.panic');
    expect(methods).toContain('process.stop');
    expect(methods.indexOf('process.stop')).toBeLessThan(methods.indexOf('host.shutdown'));
    expect(record.outcome).toBe('stopped');
    expect(record.ok).toBe(false);
    expect(record.failures).toEqual([{ name, count }]);
    expect(record.runs[0]?.frames).toBe(48128);
  });

  it('start, stop, start: the record lists both WAVs, the stopped one with its frame count', async () => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('process.stop', (_params, id) => {
      h.core.reply(id, stopResult({ frames: 48128 }));
    });
    const first = wavPath(h, 'run-1.wav');
    const second = wavPath(h, 'run-2.wav');

    await run(adapter.start(first));
    await run(adapter.stop());
    await run(adapter.start(second));
    const record = await expectOutcomeRecord(h, await run(adapter.shutdown()));

    expect(record.runs.map((r) => r.wavPath)).toEqual([first, second]);
    expect(record.runs[0]?.frames).toBe(48128);
    expect(h.fake.spawns).toHaveLength(1);
  });
});

// ---- How a session ends (FR-091, FR-092, FR-106, DS11) -----------------------------------------------------------------

describe('crash, hang, kill and version mismatch (FR-091, DS11, SC-023, SC-024, SC-041)', () => {
  it('an exit with code 3235774465 mid-call rejects host_crashed, records crashed, and the test process lives on', async () => {
    const h = harness();
    const adapter = await open(h);
    await run(adapter.start(wavPath(h, 'run.wav')));
    h.core.on('process.stats', () => 'none');

    const stats = new Pending(adapter.stats());
    await flush();
    expect(stats.state).toBe('pending');
    h.fake.last().exitWith(ACCESS_VIOLATION_EXIT, null);

    await until(() => stats.state !== 'pending', 'the pending call to settle');
    expectHostError(stats.error, 'host_crashed');
    const record = await readRecord(h);
    expect(record.outcome).toBe('crashed');
    expect(record.exit).toEqual({ code: ACCESS_VIOLATION_EXIT, signal: null });
    expect(record.ok).toBe(false);
    expect(record.wavMayBeTruncated).toBe(true);
    expectLogsInRecord(h, record);
    expect(h.kills).toBe(0);

    // Reaching here is the "test process alive" half; every later call rejects and nothing respawns (FR-109).
    expectHostError(await failure(adapter.getParameter('gain')), 'host_crashed');
    expect(h.fake.spawns).toHaveLength(1);
  });

  it('no heartbeat: not killed before 2000 ms, killed by 2250 ms and recorded hung (rule 1)', async () => {
    const h = harness();
    const adapter = await open(h);
    await advance(250); // a heartbeat arrives now
    h.core.stopHeartbeats();

    await advance(1999);
    expect(h.kills).toBe(0);
    expect(fs.existsSync(recordFile(h))).toBe(false);

    await advance(251);
    expect(h.kills).toBe(1);
    const record = await readRecord(h);
    expect(record.outcome).toBe('hung');
    expect(record.endReason).toBeTruthy();
    expectLogsInRecord(h, record);
    expectHostError(await failure(adapter.getParameter('gain')), 'host_hung');
  });

  it('a frozen UI pump with uiBusyWith null: not killed before 2000 ms, killed by 2250 ms and recorded hung (rule 2)', async () => {
    const h = harness();
    await open(h);
    await advance(250); // the last heartbeat with an advancing pump time
    h.core.freezeUiPump();

    await advance(1999);
    expect(h.kills).toBe(0);

    await advance(251);
    expect(h.kills).toBe(1);
    const record = await readRecord(h);
    expect(record.outcome).toBe('hung');
    expect(record.endReason).toBeTruthy();
  });

  it('param.get unanswered at its 2000 ms timeout rejects host_hung and records hung naming the method and id (rule 3)', async () => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('param.get', () => 'none');

    const get = new Pending(adapter.getParameter('gain'));
    await advance(1999);
    expect(get.state).toBe('pending');
    expect(h.kills).toBe(0);

    await advance(251);
    expectHostError(get.error, 'host_hung');
    expect(h.kills).toBe(1);
    const record = await readRecord(h);
    expect(record.outcome).toBe('hung');
    const request = requestsOf(h, 'param.get')[0];
    expect(record.endReason).toContain('param.get');
    expect(record.endReason).toContain(String(request?.id));
  });

  it('plugin.load answered after 5 s with heartbeats naming it succeeds and the session is not hung (SC-041)', async () => {
    const h = harness();
    h.core.on('plugin.load', (_params, id) => {
      h.core.setUiBusy({ method: 'plugin.load', id, startedNs: '0' });
      setTimeout(() => {
        h.core.setUiBusy(null);
        h.core.reply(id, PLUGIN_LOAD_RESULT);
      }, 5000);
    });

    const opening = new Pending(openHostSession(h.options));
    await advance(4999);
    expect(opening.state).toBe('pending');
    await advance(1);
    await until(() => opening.state !== 'pending', 'the session to open');
    expect(opening.state).toBe('resolved');
    expect(h.kills).toBe(0);

    const adapter = opening.value;
    if (adapter === undefined) throw new Error('openHostSession resolved without an adapter');
    const record = await expectOutcomeRecord(h, await run(adapter.shutdown()));
    expect(record.outcome).toBe('stopped');
  });

  it('plugin.load unanswered at its 30 s timeout is recorded hung (SC-041)', async () => {
    const h = harness();
    h.core.on('plugin.load', (_params, id) => {
      h.core.setUiBusy({ method: 'plugin.load', id, startedNs: '0' });
      return 'none';
    });

    const opening = new Pending(openHostSession(h.options));
    await advance(29_999);
    expect(opening.state).toBe('pending');
    expect(h.kills).toBe(0);

    await advance(251);
    expect(h.kills).toBe(1);
    expectHostError(opening.error, 'host_hung');
    const record = await readRecord(h);
    expect(record.outcome).toBe('hung');
    expect(record.endReason).toContain('plugin.load');
  });

  it('a 5 s state.apply with uiBusyWith naming it and the pump frozen completes inside its 30 s allowance (SC-023)', async () => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('state.apply', (params, id) => {
      h.core.setUiBusy({ method: 'state.apply', id, startedNs: '0' });
      h.core.freezeUiPump();
      setTimeout(() => {
        h.core.setUiBusy(null);
        const applied = params as WireParams['state.apply'];
        h.core.reply(id, {
          component: { ...BASELINE.component, base64: applied.component },
          controller: { ...BASELINE.controller, base64: applied.controller },
          editorReopened: false,
        });
      }, 5000);
    });

    const reset = new Pending(adapter.resetToKnownState());
    await advance(4999);
    expect(reset.state).toBe('pending');
    expect(h.kills).toBe(0);
    await advance(1);
    await until(() => reset.state !== 'pending', 'the state.apply to complete');
    expect(reset.state).toBe('resolved');
    expect(h.kills).toBe(0);

    const record = await expectOutcomeRecord(h, await run(adapter.shutdown()));
    expect(record.outcome).toBe('stopped');
  });

  it('a 5 s state.reset with uiBusyWith naming it and the pump frozen completes inside its 30 s allowance (SC-023, client)', async () => {
    // The adapter has no operation that sends state.reset (FR-145), so the protocol client sends it, with the timeout
    // the adapter gives every request (requestTimeoutMs, PD18), on the same clock and DS11 rules.
    const core = new FakeHostCore({ dump: DUMP });
    const child = createFakeHostProcess(core);
    let kills = 0;
    const kill = child.kill.bind(child);
    child.kill = () => {
      kills += 1;
      return kill();
    };
    const client = new HostClient({
      process: child, clock: systemClock, timeouts: DEFAULT_HOST_TIMEOUTS, workDir: path.join(temp.path, 'client'),
    });
    await run(client.ready());
    core.on('state.reset', (_params, id) => {
      core.setUiBusy({ method: 'state.reset', id, startedNs: '0' });
      core.freezeUiPump();
      setTimeout(() => {
        core.setUiBusy(null);
        core.reply(id, { ...BASELINE, editorReopened: false });
      }, 5000);
    });

    const timeoutMs = requestTimeoutMs('state.reset', DEFAULT_HOST_TIMEOUTS);
    expect(timeoutMs).toBe(30_000);
    const reset = new Pending(client.request('state.reset', {}, timeoutMs));
    await advance(4999);
    expect(reset.state).toBe('pending');
    expect(kills).toBe(0);
    expect(client.isAlive()).toBe(true);
    await advance(1);
    await until(() => reset.state !== 'pending', 'the state.reset to complete');
    expect(reset.state).toBe('resolved');
    expect(reset.value).toEqual({ ...BASELINE, editorReopened: false });
    expect(kills).toBe(0);
    expect(client.isAlive()).toBe(true);
    expect(core.received.filter((r) => r.method === 'state.reset')).toHaveLength(1);

    client.closeStdin(); // the fake exits 0 on stdin close, as the real host does (FR-087)
    const end = new Pending(client.ended());
    await until(() => end.state !== 'pending', 'the client to end');
    expect(end.value?.cause).toBe('exited');
    expect(end.value?.code).toBe(0);
    expect(kills).toBe(0);
  });

  it('a stop pending 10 s with heartbeats every 250 ms completes and the session ends stopped (PD8)', async () => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('process.stop', (_params, id) => {
      h.core.setUiBusy({ method: 'process.stop', id, startedNs: '0' });
      setTimeout(() => {
        h.core.setUiBusy(null);
        h.core.reply(id, stopResult({ frames: 48128 }));
      }, 10_000);
    });
    await run(adapter.start(wavPath(h, 'run.wav')));

    const stop = new Pending(adapter.stop());
    await advance(9999);
    expect(stop.state).toBe('pending');
    await advance(1);
    await until(() => stop.state !== 'pending', 'the stop to complete');
    expect(stop.state).toBe('resolved');
    expect(h.kills).toBe(0);

    const record = await expectOutcomeRecord(h, await run(adapter.shutdown()));
    expect(record.outcome).toBe('stopped');
  });

  it('a host that stops beating during a pending stop is killed by 2250 ms and recorded hung', async () => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('process.stop', (_params, id) => {
      h.core.setUiBusy({ method: 'process.stop', id, startedNs: '0' });
      return 'none';
    });
    await run(adapter.start(wavPath(h, 'run.wav')));
    await advance(250); // a heartbeat arrives now

    const stop = new Pending(adapter.stop());
    await until(() => requestsOf(h, 'process.stop').length === 1, 'the stop request');
    h.core.stopHeartbeats();
    await advance(1999);
    expect(stop.state).toBe('pending');
    expect(h.kills).toBe(0);

    await advance(251);
    expect(h.kills).toBe(1);
    expectHostError(stop.error, 'host_hung');
    const record = await readRecord(h);
    expect(record.outcome).toBe('hung');
    expect(record.endReason).toBeTruthy();
  });

  it('abort("user") panics first, kills, and records killed with endReason "abort: user" (FR-106)', async () => {
    const h = harness();
    const adapter = await open(h);
    await run(adapter.start(wavPath(h, 'run.wav')));
    const before = h.core.received.length;

    const outcome = await run(adapter.abort('user'));
    expect(sentMethods(h, before)).toEqual(['transport.panic']);
    expect(h.kills).toBe(1);

    const record = await expectOutcomeRecord(h, outcome);
    expect(record.outcome).toBe('killed');
    expect(record.endReason).toBe('abort: user');
    expect(record.ok).toBe(false);
    expect(record.wavMayBeTruncated).toBe(true);
    expectLogsInRecord(h, record);
    expectHostError(await failure(adapter.getParameter('gain')), 'host_aborted');
    expect(h.fake.spawns).toHaveLength(1);
  });

  it('abort waits at most 500 ms for the panic answer, then kills (FR-106)', async () => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('transport.panic', () => 'none');

    const aborting = new Pending(adapter.abort('user'));
    await advance(499);
    expect(h.kills).toBe(0);
    await advance(1);
    await until(() => aborting.state !== 'pending', 'the abort to complete');
    expect(h.kills).toBe(1);
    expect(aborting.value?.outcome).toBe('killed');
    expect((await readRecord(h)).endReason).toBe('abort: user');
  });

  it('a host announcing protocol 2 is refused, killed and recorded version_mismatch (SC-024)', async () => {
    const h = harness({ protocol: 2 });

    expect(await failure(openHostSession(h.options))).toBeInstanceOf(HostAdapterError);
    expect(h.kills).toBe(1);
    expect(h.core.received).toHaveLength(0);
    const record = await readRecord(h);
    expect(record.outcome).toBe('version_mismatch');
    expect(record.endReason).toBe('protocol_major: expected 1, got 2');
  });

  it('a plugin.edit with phase "drag" is a protocol violation: killed, pending calls rejected, version_mismatch (PD14, D-6)', async () => {
    const h = harness();
    const adapter = await open(h);
    h.core.on('param.get', () => 'none');
    const get = new Pending(adapter.getParameter('gain'));
    await flush();
    expect(get.state).toBe('pending');

    // contracts/host-protocol/fixtures/invalid/plugin-edit/drag-phase.json's params, on the fixture's gain.
    h.core.notify('plugin.edit', { phase: 'drag', id: 0, value: 0.25, thread: 'ui', origin: 'plugin' });
    await until(() => get.state !== 'pending', 'the pending call to settle');

    expectHostError(get.error, 'host_protocol_violation');
    expect(h.kills).toBe(1);
    const record = await readRecord(h);
    expect(record.outcome).toBe('version_mismatch');
    expect(record.endReason?.startsWith('protocol_violation: /params/phase')).toBe(true);
    expectLogsInRecord(h, record);
  });
});
