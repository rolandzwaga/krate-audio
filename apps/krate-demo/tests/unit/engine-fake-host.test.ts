// The fake engine host's own cases (specs/krate-demo-phase10/tasks.md T018, plan.md section 7.1 row PD9): the harness
// every engine test runs on. Each case opens its sessions through `openHostSession` (src/host/adapter.ts:686) with the
// helper's launcher and clock, the Profundum snapshot copy's maps (`adapterMaps`, src/metadata/views.ts:24), VST3 roots
// stubbed under the test's temp directory (FR-068) and vitest fake timers. The fake runs at its default configuration
// (48 kHz, 256-sample blocks, realtime) unless a case configures another. No case has a wall-clock bar: real time is only
// a 5 s safety limit while the event loop settles.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { HostAdapterError } from '../../src/host/errors.ts';
import type { HostAdapter, HostSessionOptions } from '../../src/host/index.ts';
import type { HostEvent, StateBlob } from '../../src/host/types.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { adapterMaps } from '../../src/metadata/views.ts';
import { fakeEngineHost, PROFUNDUM_SNAPSHOT_FILE } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions } from '../helpers/fake-engine-host.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const temp = useTempDir('krate-demo-p10-fake-host-');

const SNAPSHOT = readSnapshot(PROFUNDUM_SNAPSHOT_FILE);
const MAPS = adapterMaps(SNAPSHOT);
const GAIN = 'global.output_gain';
const MODE = 'global.voice_mode';
const PRESET_A = 'preset.animated.body_wave';
const PRESET_B = 'preset.animated.breathing_depth';
const RATE = 48000;

// ---- Settling the event loop ---------------------------------------------------------------------------------------

async function flush(rounds = 20): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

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

type Settled<T> = { ok: true; value: T } | { ok: false; error: unknown };

/** Watches a call without awaiting it: `settled` is undefined while it is pending. */
function watch<T>(promise: Promise<T>): { settled: Settled<T> | undefined } {
  const box: { settled: Settled<T> | undefined } = { settled: undefined };
  promise.then(
    (value) => {
      box.settled = { ok: true, value };
    },
    (error: unknown) => {
      box.settled = { ok: false, error };
    },
  );
  return box;
}

async function settle<T>(promise: Promise<T>): Promise<Settled<T>> {
  const box = watch(promise);
  await until(() => box.settled !== undefined, 'the call to settle');
  if (box.settled === undefined) throw new Error('unreachable');
  return box.settled;
}

async function run<T>(promise: Promise<T>): Promise<T> {
  const result = await settle(promise);
  if (!result.ok) throw result.error;
  return result.value;
}

async function failure(promise: Promise<unknown>): Promise<HostAdapterError> {
  const result = await settle(promise);
  if (result.ok) throw new Error('expected a rejection, the call resolved');
  expect(result.error).toBeInstanceOf(HostAdapterError);
  return result.error as HostAdapterError;
}

/** The engine's state hash (plan section 3.5 `openSession` step 4): over the two parts' SHA-256. */
function stateSha256(blob: StateBlob): string {
  return createHash('sha256').update(`${blob.component.sha256}\n${blob.controller.sha256}`).digest('hex');
}

// ---- The harness ---------------------------------------------------------------------------------------------------

let live: FakeEngineHost | undefined;

function makeHost(options: FakeEngineHostOptions = {}): FakeEngineHost {
  const host = fakeEngineHost(options);
  live = host;
  return host;
}

/** Session `n`'s options: its own record and work directories under the temp root, the stubbed VST3 roots. */
function sessionOptions(n: number): HostSessionOptions {
  const root = temp.path;
  const recordDir = path.join(root, `record-${String(n)}`);
  const workDir = path.join(root, `work-${String(n)}`);
  const modulePath = path.join(root, 'Plugin.vst3');
  const hostExe = path.join(root, 'krate_demo_host.exe');
  for (const dir of [recordDir, workDir, modulePath]) fs.mkdirSync(dir, { recursive: true });
  if (!fs.existsSync(hostExe)) fs.writeFileSync(hostExe, 'not a real host: the fake launcher never starts it');
  return {
    hostExe,
    modulePath,
    parameterMap: MAPS.parameterMap,
    presetMap: MAPS.presetMap,
    recordDir,
    workDir,
    env: { ...process.env, ...stubVst3Roots(root).overrides },
  };
}

async function open(host: FakeEngineHost, n = host.sessions.length): Promise<{ adapter: HostAdapter; events: HostEvent[] }> {
  const adapter = await run(host.openHost(sessionOptions(n)));
  const events: HostEvent[] = [];
  adapter.onEvent((event) => {
    events.push(event);
  });
  return { adapter, events };
}

function wav(name: string): string {
  return path.join(temp.path, `${name}.wav`);
}

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(async () => {
  const host = live;
  live = undefined;
  if (host !== undefined) {
    for (const session of host.sessions) if (!session.exited) session.process.exitWith(1, null);
    await until(() => host.sessions.every((s) => s.exited), 'every fake host to exit at teardown');
    await flush();
  }
  vi.useRealTimers();
});

// ---- The sample clock ----------------------------------------------------------------------------------------------

describe('the sample clock', () => {
  it('process.stats samples advance with fake time at the configured rate once process.start ran, and stop at process.stop', async () => {
    const host = makeHost();
    const { adapter } = await open(host);
    await run(adapter.configure({ sampleRate: 44100, blockSize: 512 }));
    await advance(1000);
    expect(await run(adapter.stats())).toMatchObject({ processing: false, samples: 0 });

    await run(adapter.start(wav('clock')));
    await advance(1000);
    const blocks = Math.floor(44100 / 512);
    expect(await run(adapter.stats())).toMatchObject({ processing: true, blocks, samples: blocks * 512 });

    await run(adapter.stop());
    await advance(1000);
    expect(await run(adapter.stats())).toMatchObject({ processing: false, blocks, samples: blocks * 512 });
  });

  it('a host.log start event carries fields.startSample (PD15)', async () => {
    const host = makeHost();
    const { adapter, events } = await open(host);
    await run(adapter.start(wav('first')));
    await run(adapter.stop());
    await run(adapter.start(wav('second'), { startSample: 4800 }));
    await flush();
    const starts = events.flatMap((e) => (e.method === 'host.log' && e.params.event === 'start' ? [e.params.fields] : []));
    expect(starts).toEqual([
      { run: 1, startSample: 0, wavPath: wav('first') },
      { run: 2, startSample: 4800, wavPath: wav('second') },
    ]);
  });
});

// ---- Notes ---------------------------------------------------------------------------------------------------------

describe('notes', () => {
  it('uploaded note entries sound from their sample, soundingNotes() counts them, transport.panic releases all', async () => {
    const host = makeHost();
    const { adapter } = await open(host);
    await run(adapter.start(wav('notes')));
    await run(adapter.uploadSchedule([
      { kind: 'note', atMs: 0, note: 36, velocity: 100, durationMs: 500 },
      { kind: 'note', atMs: 0, note: 40, velocity: 100, durationMs: 2000 },
    ], { atSample: RATE }));
    const session = host.sessions[0];
    if (session === undefined) throw new Error('no session');

    expect(session.soundingNotes()).toHaveLength(0);
    await advance(990); // the block holding sample 48000 ends at 48128, 1002.7 ms into the run
    expect(session.soundingNotes()).toHaveLength(0);
    await advance(20);
    expect(session.soundingNotes().map((n) => n.note).sort()).toEqual([36, 40]);
    await advance(600); // note 36's noteOff at 72000 is applied by 1504 ms
    expect(session.soundingNotes().map((n) => n.note)).toEqual([40]);

    const released = await run(adapter.panic());
    expect(released).toEqual({ notes: [{ channel: 0, note: 40 }], controllers: [] });
    expect(session.soundingNotes()).toHaveLength(0);
    // The panic dropped note 40's noteOff and nothing sounds again.
    await advance(3000);
    expect(session.soundingNotes()).toHaveLength(0);
  });

  it('schedule.clear drops the entries not yet applied', async () => {
    const host = makeHost();
    const { adapter } = await open(host);
    await run(adapter.start(wav('clear')));
    await run(adapter.uploadSchedule([{ kind: 'note', atMs: 0, note: 50, velocity: 90, durationMs: 100 }], { atSample: RATE }));
    await run(adapter.clearSchedule());
    await advance(3000);
    expect(host.sessions[0]?.soundingNotes()).toEqual([]);
  });
});

// ---- Controllers and programs (specs/krate-demo-phase25/tasks.md T005) ------------------------------------------------

describe('controllers and programs', () => {
  const MIDI = {
    controllers: [{ kind: 'controlChange', controller: 64, channel: 0, id: 900001, default: 0 }],
    programs: [{ channel: 2, id: 900002, count: 8 }],
  } as const;
  const RETURNED = [{ id: 900001, value: 0 }];

  /** The `result` the host core gives to one request. */
  function resultOf(core: FakeHostCore, method: string): unknown {
    const lines: string[] = [];
    core.attach((line) => {
      lines.push(line);
    });
    core.handleLine(JSON.stringify({ jsonrpc: '2.0', protocol: 1, id: 7, method, params: {} }));
    const reply = lines.map((l) => JSON.parse(l) as { id?: number; result?: unknown }).find((m) => m.id === 7);
    return reply?.result;
  }

  it('the host core answers the six kinds, the scripted mapping and what it returned', () => {
    const core = (): FakeHostCore => new FakeHostCore({ heartbeatMs: null, midi: MIDI, returnedControllers: RETURNED });
    expect(resultOf(core(), 'host.capabilities')).toMatchObject({ midi: {
      supported: ['noteOn', 'noteOff', 'controlChange', 'pitchBend', 'channelPressure', 'programChange'], unsupported: [] } });
    expect(resultOf(core(), 'plugin.listParameters')).toEqual({ parameters: [], midi: MIDI });
    expect(resultOf(core(), 'transport.panic')).toEqual({ released: [], returnedControllers: RETURNED });
    expect(resultOf(core(), 'process.stop')).toMatchObject({ returnedControllers: RETURNED });
  });

  it('by default the plugin maps nothing and nothing is returned', () => {
    const core = (): FakeHostCore => new FakeHostCore({ heartbeatMs: null });
    expect(resultOf(core(), 'plugin.listParameters')).toEqual({ parameters: [], midi: { controllers: [], programs: [] } });
    expect(resultOf(core(), 'transport.panic')).toEqual({ released: [], returnedControllers: [] });
  });

  it('an older host has the two note kinds, no mapping and no list of returned controllers', () => {
    const core = (): FakeHostCore => new FakeHostCore({ heartbeatMs: null, olderHost: true });
    expect(resultOf(core(), 'host.capabilities')).toMatchObject({ midi: {
      supported: ['noteOn', 'noteOff'], unsupported: ['controlChange', 'pitchBend'] } });
    expect(resultOf(core(), 'plugin.listParameters')).toEqual({ parameters: [] });
    expect(resultOf(core(), 'transport.panic')).toEqual({ released: [] });
    expect(resultOf(core(), 'process.stop')).not.toHaveProperty('returnedControllers');
  });

  it('a session records every setProgram call, whatever the adapter answers', async () => {
    const host = makeHost({ midi: MIDI });
    const { adapter } = await open(host);
    await settle(adapter.setProgram(2, 5));
    await settle(adapter.setProgram(2, 0));
    expect(host.sessions[0]?.programs).toEqual([{ channel: 2, program: 5 }, { channel: 2, program: 0 }]);
  });
});

// ---- Transitions ---------------------------------------------------------------------------------------------------

describe('schedule.applied', () => {
  it('lists completedTransitions once a transition\'s last point is passed, and the value lands', async () => {
    const host = makeHost();
    const { adapter, events } = await open(host);
    await run(adapter.start(wav('ramp')));
    const summary = await run(adapter.uploadSchedule(
      [{ kind: 'ramp', parameter: GAIN, from: 0, to: 0.25, durationMs: 100, atMs: 0 }],
      { atSample: RATE },
    ));
    expect(summary.transitions).toEqual([0]);
    const applied = (): HostEvent[] => events.filter((e) => e.method === 'schedule.applied');

    await advance(1000); // the last point is at 52800, inside the block ending at 52992 (1104 ms)
    expect(applied()).toEqual([]);
    await advance(200);
    expect(applied()).toMatchObject([{
      method: 'schedule.applied',
      params: { uploadId: summary.uploadId, completedTransitions: [0], final: true, dropped: 0 },
    }]);
    expect(await run(adapter.getParameter(GAIN))).toBe(0.25);
  });

  it('a ramp through setParameter resolves on its completedTransitions', async () => {
    const host = makeHost();
    const { adapter } = await open(host);
    await run(adapter.start(wav('live-ramp')));
    const ramp = watch(adapter.setParameter(GAIN, 0.5, { rampDurationMs: 100 }));
    await until(() => host.sessions[0]?.uploads.length === 1, 'the ramp upload'); // sent at 0 ms: due at 1104 ms
    await advance(1000);
    expect(ramp.settled).toBeUndefined();
    await advance(500);
    expect(ramp.settled).toEqual({ ok: true, value: undefined });
  });

  it('an upload dropped before it completed reports final with its dropped count', async () => {
    const host = makeHost();
    const { adapter, events } = await open(host);
    await run(adapter.start(wav('dropped')));
    const summary = await run(adapter.uploadSchedule(
      [{ kind: 'ramp', parameter: GAIN, from: 0, to: 1, durationMs: 1000, atMs: 0 }],
      { atSample: RATE },
    ));
    await run(adapter.clearSchedule());
    await advance(5000);
    const applied = events.flatMap((e) => (e.method === 'schedule.applied' ? [e.params] : []));
    expect(applied).toHaveLength(1);
    expect(applied[0]).toMatchObject({ uploadId: summary.uploadId, completedTransitions: [], final: true, applied: 0 });
    expect(applied[0]?.dropped).toBeGreaterThan(0);
  });
});

// ---- State and parameters ------------------------------------------------------------------------------------------

describe('the state model', () => {
  it('state.capture reports a hash that param.set and preset.load change and state.apply(baseline) restores', async () => {
    const host = makeHost();
    const { adapter } = await open(host);
    const session = host.sessions[0];
    if (session === undefined) throw new Error('no session');
    const baseline = await run(adapter.captureState());
    expect(stateSha256(baseline)).toBe(session.stateHash());

    await run(adapter.setParameter(GAIN, 0.125));
    const afterSet = await run(adapter.captureState());
    expect(stateSha256(afterSet)).not.toBe(stateSha256(baseline));

    await run(adapter.applyState(baseline));
    expect(stateSha256(await run(adapter.captureState()))).toBe(stateSha256(baseline));
    expect(await run(adapter.getParameter(GAIN))).toBe(SNAPSHOT.authoring.parameters.find((p) => p.id === GAIN)?.defaultNormalizedValue);

    await run(adapter.loadPreset(PRESET_A));
    const afterPreset = await run(adapter.captureState());
    expect(stateSha256(afterPreset)).not.toBe(stateSha256(baseline));
    await run(adapter.resetToKnownState());
    expect(session.stateHash()).toBe(stateSha256(baseline));
  });

  it('preset.load resets the preset\'s presetValues; param.get answers the per-parameter values', async () => {
    const host = makeHost({ presetValues: { [PRESET_A]: { [GAIN]: 0.3 } } });
    const { adapter } = await open(host);
    await run(adapter.setParameter(GAIN, 0.9));
    await run(adapter.setParameter(MODE, 1));
    expect(await run(adapter.getParameter(GAIN))).toBe(0.9);

    await run(adapter.loadPreset(PRESET_A));
    expect(await run(adapter.getParameter(GAIN))).toBe(0.3);
    expect(await run(adapter.getParameter(MODE))).toBe(1); // not in the preset's values: kept
    expect(await run(adapter.getParameterDisplay(GAIN))).toEqual({ value: 0.3, valueString: '0.3' });
  });

  it('param.get answers from a supplied function of the per-parameter values', async () => {
    const host = makeHost({
      paramGet: (id, values) => (id === MODE ? (values.get(GAIN) ?? 0) / 2 : undefined),
    });
    const { adapter } = await open(host);
    await run(adapter.setParameter(GAIN, 0.8));
    expect(await run(adapter.getParameter(MODE))).toBe(0.4);
    expect(await run(adapter.getParameter(GAIN))).toBe(0.8);
  });

  it('presetLoadDelayMs delays the preset.load reply in fake time', async () => {
    const host = makeHost({ presetLoadDelayMs: 300 });
    const { adapter } = await open(host);
    const load = watch(adapter.loadPreset(PRESET_A));
    await advance(299);
    expect(load.settled).toBeUndefined();
    await advance(1);
    expect(load.settled).toEqual({ ok: true, value: undefined });
  });

  it('refusePresets gives preset_refused; another preset still loads', async () => {
    const host = makeHost({ refusePresets: [PRESET_A] });
    const { adapter } = await open(host);
    const error = await failure(adapter.loadPreset(PRESET_A));
    expect(error.name_).toBe('preset_refused');
    await run(adapter.loadPreset(PRESET_B));
  });

  it('baselineBySession[k] sets the k-th spawned session\'s post-load state hash', async () => {
    const host = makeHost({ baselineBySession: ['a', 'b', 'a'] });
    const hashes: string[] = [];
    for (let k = 0; k < 3; k += 1) {
      const { adapter } = await open(host);
      hashes.push(stateSha256(await run(adapter.captureState())));
    }
    expect(hashes[0]).not.toBe(hashes[1]);
    expect(hashes[2]).toBe(hashes[0]);
    expect(host.sessions.map((s) => s.stateHash())).toEqual(hashes);
  });
});

// ---- Failures ------------------------------------------------------------------------------------------------------

describe('failures', () => {
  it('crashAtSample ends the process mid-take: outcome crashed', async () => {
    const host = makeHost({ crashAtSample: RATE });
    const { adapter } = await open(host);
    await run(adapter.start(wav('crash')));
    await advance(900);
    expect(host.sessions[0]?.exited).toBe(false);
    await advance(200);
    await until(() => host.sessions[0]?.exited === true, 'the crash');
    const outcome = await run(adapter.shutdown());
    expect(outcome.outcome).toBe('crashed');
  });

  it('crashAtSample per session: only the listed session crashes', async () => {
    const host = makeHost({ crashAtSample: [RATE] });
    const first = await open(host);
    await run(first.adapter.start(wav('crash-1')));
    await advance(1100);
    expect((await run(first.adapter.shutdown())).outcome).toBe('crashed');

    const second = await open(host);
    await run(second.adapter.start(wav('crash-2')));
    await advance(3000);
    expect(host.sessions[1]?.exited).toBe(false);
    expect((await run(second.adapter.shutdown())).outcome).toBe('stopped');
  });

  it('hangAt stops answering mid-take: outcome hung', async () => {
    const host = makeHost({ hangAt: RATE });
    const { adapter } = await open(host);
    await run(adapter.start(wav('hang')));
    await advance(1100);
    expect(host.sessions[0]?.hung).toBe(true);
    const stats = watch(adapter.stats());
    await advance(2500);
    expect(stats.settled?.ok).toBe(false);
    const outcome = await run(adapter.shutdown());
    expect(outcome.outcome).toBe('hung');
  });

  it('editorOpenError and editorCloseError reject editor.open and editor.close with editor_unavailable', async () => {
    const host = makeHost({ editorOpenError: [true], editorCloseError: [false, true] });
    const first = await open(host);
    expect((await failure(first.adapter.presentation.openEditor('Krate Demo a'))).name_).toBe('editor_unavailable');

    const second = await open(host);
    await run(second.adapter.presentation.openEditor('Krate Demo b'));
    expect((await failure(second.adapter.presentation.closeEditor())).name_).toBe('editor_unavailable');
  });

  it('editorOpenError: true rejects every session\'s editor.open', async () => {
    const host = makeHost({ editorOpenError: true });
    for (let k = 0; k < 2; k += 1) {
      const { adapter } = await open(host);
      expect((await failure(adapter.presentation.openEditor('Krate Demo'))).name_).toBe('editor_unavailable');
    }
  });
});

// ---- plugin.load and the counters ----------------------------------------------------------------------------------

describe('plugin.load and the counters', () => {
  it('tailSamples and buses override the plugin.load reply; the dump covers the snapshot\'s map', async () => {
    const buses = { audioInputs: [], audioOutputs: [{ name: 'Main', channels: 2 }], eventInputs: 1 };
    const host = makeHost({ tailSamples: '128', buses });
    const { adapter } = await open(host, 0);
    expect(adapter.pluginInfo().buses).toEqual(buses);
    expect(adapter.pluginInfo().classInfo.classId).toBe(SNAPSHOT.plugin.classId);
    const log = fs.readFileSync(path.join(temp.path, 'work-0', 'protocol.jsonl'), 'utf8').trim().split('\n')
      .map((line) => JSON.parse(line) as { dir: string; line: string })
      .filter((r) => r.dir === 'out')
      .map((r) => JSON.parse(r.line) as { result?: { tailSamples?: unknown; classInfo?: unknown } });
    expect(log.find((m) => m.result?.classInfo !== undefined)?.result?.tailSamples).toBe('128');
    expect((await run(adapter.listParameters())).map((p) => p.id).sort((a, b) => a - b))
      .toEqual(MAPS.parameterMap.entries.map((e) => e.vstId).sort((a, b) => a - b));
  });

  it('spawns, received[] and uploads[] count per session', async () => {
    const host = makeHost();
    await open(host);
    const second = await open(host);
    await run(second.adapter.start(wav('count')));
    await run(second.adapter.uploadSchedule([{ kind: 'immediate', parameter: GAIN, value: 0.5, atMs: 0 }], { atSample: RATE }));

    expect(host.spawns).toHaveLength(2);
    expect(host.sessions).toHaveLength(2);
    expect(host.sessions.map((s) => s.index)).toEqual([0, 1]);
    expect(host.sessions[0]?.uploads).toHaveLength(0);
    expect(host.sessions[1]?.uploads).toHaveLength(1);
    expect(host.sessions[0]?.received.map((r) => r.method)).toContain('plugin.load');
    expect(host.sessions[0]?.received.map((r) => r.method)).not.toContain('process.start');
    expect(host.sessions[1]?.received.map((r) => r.method)).toContain('process.start');
  });
});
