// FR-034, SC-007's adapter half: the slate entry and `slate.drawn` through the host adapter, against the in-memory fake
// host on vitest fake timers (specs/krate-demo-phase9/spec.md FR-030 to FR-034; plan.md PD3, section 3.13, section 7.2
// row `host-slate.test.ts`; tasks.md T030). The second block holds one case per fake-host behaviour plan 3.13 lists, the
// fake the capture controller's cases (T040) drive.
//
// Every case opens its session through `openHostSession` with `fakeLauncher()`, a temp `recordDir` / `workDir` and the
// fixture-shaped map `{gain: 0}`. The fake runs at its default configuration (48 kHz, 256-sample blocks, realtime). No
// case has a wall-clock bar: real time is only a 5 s safety limit while the event loop settles.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { openHostSession } from '../../src/host/adapter.ts';
import { HostAdapterError } from '../../src/host/errors.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { WireParams } from '../../src/host/protocol.ts';
import type { HostEvent, HostOutcome, ParameterIdMap, SlateDrawn, SlateForm, VstParamId } from '../../src/host/types.ts';
import { FakeHostCore, type FakeHostOptions } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const temp = useTempDir('krate-demo-p9-slate-');

/** The fixture's gain parameter as `plugin.listParameters` reports it (fixture-plugin/src/fixture_ids.h:27). */
const DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: 'dB', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false,
    isHidden: false, isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.0',
  },
];

const MAP: ParameterIdMap = { entries: [{ semanticId: 'gain', vstId: 0 as VstParamId }] };

const RATE = 48000;
const BLOCK = 256;
const SLATE: SlateForm = { kind: 'slate', slateId: 1, token: 0xbeef, holdMs: 500 };
/** `holdMs` in samples at the fake's 48 kHz. */
const HOLD_SAMPLES = (SLATE.holdMs * RATE) / 1000;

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

/** Runs a call to completion without moving the fake clock; a rejection is returned as the thrown value. */
async function settle<T>(promise: Promise<T>): Promise<{ ok: true; value: T } | { ok: false; error: unknown }> {
  let result: { ok: true; value: T } | { ok: false; error: unknown } | undefined;
  promise.then(
    (value) => {
      result = { ok: true, value };
    },
    (error: unknown) => {
      result = { ok: false, error };
    },
  );
  await until(() => result !== undefined, 'the call to settle');
  if (result === undefined) throw new Error('unreachable');
  return result;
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

// ---- The harness: one fake host, one session -----------------------------------------------------------------------

interface Harness {
  readonly core: FakeHostCore;
  readonly fake: ReturnType<typeof fakeLauncher>;
  readonly workDir: string;
  exited: boolean;
}

let live: Harness | undefined;

async function open(options: FakeHostOptions = {}): Promise<{ h: Harness; adapter: HostAdapter; events: HostEvent[] }> {
  const root = temp.path;
  const recordDir = path.join(root, 'record');
  const workDir = path.join(root, 'work');
  const modulePath = path.join(root, 'Fixture.vst3');
  const hostExe = path.join(root, 'krate_demo_host.exe');
  for (const dir of [recordDir, workDir, modulePath]) fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(hostExe, 'not a real host: the fake launcher never starts it');

  const core = new FakeHostCore({ dump: DUMP, ...options });
  const fake = fakeLauncher(() => core);
  const h: Harness = { core, fake, workDir, exited: false };
  live = h;
  const adapter = await run(openHostSession({
    hostExe,
    modulePath,
    parameterMap: MAP,
    presetMap: { entries: [] },
    recordDir,
    workDir,
    env: { ...process.env, ...stubVst3Roots(root).overrides },
    launcher: (exe, args, childEnv) => {
      const child = fake.launcher(exe, args, childEnv);
      child.once('exit', () => {
        h.exited = true;
      });
      return child;
    },
  }));
  const events: HostEvent[] = [];
  adapter.onEvent((event) => {
    events.push(event);
  });
  return { h, adapter, events };
}

function slateEvents(events: readonly HostEvent[]): SlateDrawn[] {
  return events.flatMap((e) => (e.method === 'slate.drawn' ? [e.params] : []));
}

function uploadsSent(h: Harness): WireParams['schedule.upload'][] {
  return h.core.received.filter((r) => r.method === 'schedule.upload').map((r) => r.params as WireParams['schedule.upload']);
}

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(async () => {
  const h = live;
  live = undefined;
  if (h !== undefined && h.fake.spawns.length > 0 && !h.exited) {
    h.fake.last().exitWith(1, null);
    await until(() => h.exited, 'the fake host to exit at teardown');
    await flush();
  }
  vi.useRealTimers();
});

// ---- The adapter (FR-034) --------------------------------------------------------------------------------------------

describe('the adapter carries the slate entry and slate.drawn (FR-034)', () => {
  it('maps a SlateForm to a slate entry at offset 0 of the upload\'s atSample', async () => {
    const { h, adapter } = await open();
    await run(adapter.start(path.join(h.workDir, 'slate.wav')));

    await run(adapter.uploadSchedule([SLATE], { atSample: 48000 }));
    expect(h.core.uploads).toHaveLength(1);
    expect(h.core.uploads[0]).toEqual({
      baseSample: 48000,
      entries: [{ sample: 0, kind: 'slate', slateId: 1, token: 0xbeef, holdMs: 500 }],
      refused: false,
    });
  });

  it('a slate beside a transition takes no transition number and reads no parameter', async () => {
    const { h, adapter } = await open();
    await run(adapter.start(path.join(h.workDir, 'mixed.wav')));
    const before = h.core.received.length;

    await run(adapter.uploadSchedule(
      [{ kind: 'slate', slateId: 2, token: 7, holdMs: 100 }, { kind: 'immediate', parameter: 'gain', value: 0.25, atMs: 0 }],
      { atSample: 96000 },
    ));
    const [upload] = uploadsSent(h);
    expect(upload?.baseSample).toBe(96000);
    expect(upload?.entries).toEqual([
      { sample: 0, kind: 'param', id: 0, value: 0.25, transition: 0 },
      { sample: 0, kind: 'slate', slateId: 2, token: 7, holdMs: 100 },
    ]);
    expect(h.core.received.slice(before).map((r) => r.method)).toEqual(['schedule.upload']);
  });

  it('slate.drawn reaches onEvent after its schema check', async () => {
    const { h, adapter, events } = await open();
    const params: SlateDrawn = {
      slateId: 1, run: 1, scheduledSample: 48000, drawnSample: 48913, removedSample: '72931', paced: true, ok: true,
      reason: null,
    };
    h.core.notify('slate.drawn', params);
    await until(() => slateEvents(events).length === 1, 'slate.drawn');
    expect(slateEvents(events)).toEqual([params]);
    // The session is alive: the next call is answered.
    expect(await run(adapter.capabilities())).toHaveProperty('slate', { version: 1 });
  });

  it('a slate.drawn carrying a position member ends the session as a protocol violation', async () => {
    const { h, adapter, events } = await open();
    h.core.notify('slate.drawn', {
      slateId: 1, run: 1, scheduledSample: 48000, drawnSample: 48913, removedSample: 72931, paced: true, ok: true,
      reason: null, position: { left: 0, top: 0 },
    });
    const outcome: HostOutcome = await run(adapter.shutdown());
    expect(outcome.outcome).toBe('version_mismatch');
    expect(outcome.record.endReason).toMatch(/^protocol_violation: \/params/u);
    expect(slateEvents(events)).toEqual([]);
  });

  it('a capability-less host.ready (slate: false) passes the adapter, and capabilities() has no slate', async () => {
    const { adapter, events } = await open({ slate: false });
    const capabilities = await run(adapter.capabilities());
    expect(capabilities).not.toHaveProperty('slate');
    expect(capabilities.presentation).toEqual({ rung: 2 });
    expect(capabilities.methods).toHaveLength(34);
    expect(events).toEqual(expect.not.arrayContaining([expect.objectContaining({ method: 'host.error' })]));
  });
});

// ---- The fake host's presentation answers (specs/krate-demo-phase12/tasks.md T002) -----------------------------------

/** Valid parameters of `presentation.waitForOperation`. */
const WAIT_PARAMS = { operationId: 3, timeoutMs: 5000 };

/** The reply to `method`, sent straight to the fake: `result` or `error` as it stood on the line. */
async function ask(core: FakeHostCore, lines: string[], method: string, params: unknown): Promise<Record<string, unknown>> {
  const from = lines.length;
  core.handleLine(JSON.stringify({ jsonrpc: '2.0', protocol: 1, id: 7, method, params }));
  await flush(1);
  const reply = lines.slice(from).map((line) => JSON.parse(line) as Record<string, unknown>).find((m) => m.id === 7);
  if (reply === undefined) throw new Error(`${method} was not answered`);
  return reply;
}

function attached(options: FakeHostOptions = {}): { core: FakeHostCore; lines: string[] } {
  const core = new FakeHostCore({ heartbeatMs: null, ...options });
  const lines: string[] = [];
  core.attach((line) => {
    lines.push(line);
  });
  return { core, lines };
}

describe('the fake host answers the presentation methods', () => {
  it('rung: 1 is a host built before Phase 12: 26 methods, a valid host.ready, and no presentation method', async () => {
    const { adapter } = await open({ rung: 1 });
    const capabilities = await run(adapter.capabilities());
    expect(capabilities.presentation).toEqual({ rung: 1 });
    expect(capabilities.methods).toHaveLength(26);
    expect(capabilities.methods.filter((m) => m.startsWith('presentation.'))).toEqual([]);

    const { core, lines } = attached({ rung: 1 });
    expect(await ask(core, lines, 'presentation.getSchema', { request: {} })).toMatchObject({ error: { code: -32601 } });
  });

  it('without a hook the plugin has no Presentation API', async () => {
    const { core, lines } = attached();
    expect(await ask(core, lines, 'presentation.getCapabilities', { request: {} }))
      .toMatchObject({ result: { supported: false, reason: 'no_interface' } });
    expect(await ask(core, lines, 'presentation.waitForOperation', WAIT_PARAMS))
      .toMatchObject({ error: { code: -32021, data: { name: 'presentation_not_supported', path: '/method' } } });
  });

  it('onPresentation replaces the default: a result, a host error, a later answer, or none', async () => {
    const seen: [string, unknown][] = [];
    const { core, lines } = attached({
      onPresentation: (method, params) => {
        seen.push([method, params]);
        switch (method) {
          case 'presentation.getCapabilities':
            return { result: { supported: false, reason: 'unsupported_api_version' } };
          case 'presentation.waitForOperation':
            return Promise.resolve({ result: { outcome: 'ended' } });
          case 'presentation.getState':
            return 'none';
          default:
            return { error: 'presentation_transport_failed' };
        }
      },
    });
    expect(await ask(core, lines, 'presentation.getCapabilities', { request: {} }))
      .toMatchObject({ result: { supported: false, reason: 'unsupported_api_version' } });
    expect(await ask(core, lines, 'presentation.waitForOperation', WAIT_PARAMS)).toMatchObject({ result: { outcome: 'ended' } });
    expect(await ask(core, lines, 'presentation.getSchema', { request: {} }))
      .toMatchObject({ error: { code: -32022, data: { name: 'presentation_transport_failed' } } });
    await expect(ask(core, lines, 'presentation.getState', { request: {} })).rejects.toThrow('was not answered');
    expect(seen).toEqual([
      ['presentation.getCapabilities', { request: {} }],
      ['presentation.waitForOperation', WAIT_PARAMS],
      ['presentation.getSchema', { request: {} }],
      ['presentation.getState', { request: {} }],
    ]);
  });

  it('presentation.events reaches onEvent after its schema check', async () => {
    const { h, adapter, events } = await open();
    const params: Extract<HostEvent, { method: 'presentation.events' }>['params'] = {
      events: [{ type: 'action_completed', sequence: 4, operationId: 1, status: 'completed' }], dropped: 2,
    };
    h.core.notify('presentation.events', params);
    await until(() => events.some((e) => e.method === 'presentation.events'), 'presentation.events');
    expect(events.filter((e) => e.method === 'presentation.events')).toEqual([{ method: 'presentation.events', params }]);
    expect(await run(adapter.capabilities())).toHaveProperty('presentation', { rung: 2 }); // the session is alive
  });
});

// ---- The fake host's slates (plan 3.13) ------------------------------------------------------------------------------

describe('the fake host (plan 3.13)', () => {
  it('process.stats advances with the injected clock while processing, and stops with the run', async () => {
    const { h, adapter } = await open();
    await run(adapter.start(path.join(h.workDir, 'clock.wav')));

    const first = await run(adapter.stats());
    expect(first).toMatchObject({ processing: true, blocks: 0, samples: 0, lastBlock: null });

    await advance(1000);
    const blocks = Math.floor(RATE / BLOCK); // 187 whole blocks in one second
    expect(await run(adapter.stats())).toMatchObject({
      processing: true, blocks, samples: blocks * BLOCK, lastBlock: { index: blocks - 1, projectTimeSamples: (blocks - 1) * BLOCK },
    });

    await run(adapter.stop());
    await advance(1000);
    expect(await run(adapter.stats())).toMatchObject({ processing: false, blocks, samples: blocks * BLOCK });
  });

  it('slate.drawn arrives at the removal with drawnSample = sample + slateDrawDelaySamples', async () => {
    const { h, adapter, events } = await open();
    await run(adapter.start(path.join(h.workDir, 'drawn.wav')));
    await run(adapter.uploadSchedule([SLATE], { atSample: 48000 }));

    const drawn = 48000 + 480;
    const removed = drawn + HOLD_SAMPLES;
    const removalMs = (removed * 1000) / RATE; // 1510 ms after the run's start
    await advance(removalMs - 1);
    expect(slateEvents(events)).toEqual([]);
    await advance(1);
    expect(slateEvents(events)).toEqual([{
      slateId: 1, run: 1, scheduledSample: 48000, drawnSample: drawn, removedSample: removed, paced: true, ok: true,
      reason: null,
    }]);
  });

  it('slateDrawDelaySamples moves the draw', async () => {
    const { h, adapter, events } = await open({ slateDrawDelaySamples: 960 });
    await run(adapter.start(path.join(h.workDir, 'delay.wav')));
    await run(adapter.uploadSchedule([SLATE], { atSample: 48000 }));
    await advance(2000);
    expect(slateEvents(events)).toMatchObject([{ drawnSample: 48960, removedSample: 48960 + HOLD_SAMPLES }]);
  });

  it('slateOutcome and slateReason produce ok: false, and "none" sends nothing', async () => {
    const { h, adapter, events } = await open({
      slateOutcome: (id) => (id === 3 ? 'none' : 'editor_closed'),
      slateReason: (id) => (id === 2 ? 'compositor_failed' : 'editor_closed'),
    });
    await run(adapter.start(path.join(h.workDir, 'outcome.wav')));
    await run(adapter.uploadSchedule([{ ...SLATE, slateId: 1 }], { atSample: 48000 }));
    await run(adapter.uploadSchedule([{ ...SLATE, slateId: 2 }], { atSample: 96000 }));
    await run(adapter.uploadSchedule([{ ...SLATE, slateId: 3 }], { atSample: 144000 }));
    await advance(5000);

    expect(slateEvents(events)).toEqual([
      {
        slateId: 1, run: 1, scheduledSample: 48000, drawnSample: null, removedSample: null, paced: true, ok: false,
        reason: 'editor_closed',
      },
      {
        slateId: 2, run: 1, scheduledSample: 96000, drawnSample: null, removedSample: null, paced: true, ok: false,
        reason: 'compositor_failed',
      },
    ]);
  });

  it('a slate the run never reached is reported not_reached when the run stops', async () => {
    const { h, adapter, events } = await open();
    await run(adapter.start(path.join(h.workDir, 'stop.wav')));
    await run(adapter.uploadSchedule([SLATE], { atSample: 480000 }));
    await advance(1000);
    await run(adapter.stop());
    await until(() => slateEvents(events).length === 1, 'slate.drawn at the stop');
    await advance(20_000);
    expect(slateEvents(events)).toEqual([{
      slateId: 1, run: 1, scheduledSample: 480000, drawnSample: null, removedSample: null, paced: true, ok: false,
      reason: 'not_reached',
    }]);
  });

  it('an upload behind the fake loop is refused ScheduleInPast (-32013) with data.loopSample', async () => {
    const { h, adapter, events } = await open();
    await run(adapter.start(path.join(h.workDir, 'past.wav')));
    await advance(1000);
    const loopSample = Math.floor(RATE / BLOCK) * BLOCK;

    const error = await failure(adapter.uploadSchedule([SLATE], { atSample: loopSample }));
    expect(error.name_).toBe('schedule_in_past');
    expect(error.data).toMatchObject({ code: -32013, index: 0, sample: loopSample, loopSample });
    expect(h.core.uploads).toMatchObject([{ baseSample: loopSample, refused: true }]);

    await advance(5000);
    expect(slateEvents(events)).toEqual([]); // a refused slate is never drawn
  });

  it('forceScheduleInPast: n refuses the next n slate uploads, then accepts', async () => {
    const { h, adapter, events } = await open({ forceScheduleInPast: 2 });
    await run(adapter.start(path.join(h.workDir, 'forced.wav')));

    // An upload without a slate is not counted.
    await run(adapter.uploadSchedule([{ kind: 'immediate', parameter: 'gain', value: 0.5, atMs: 0 }], { atSample: 48000 }));
    for (let i = 0; i < 2; i += 1) {
      const error = await failure(adapter.uploadSchedule([SLATE], { atSample: 96000 }));
      expect(error.name_).toBe('schedule_in_past');
      expect(error.data).toMatchObject({ code: -32013, loopSample: 0 });
    }
    await run(adapter.uploadSchedule([SLATE], { atSample: 96000 }));
    expect(h.core.uploads.map((u) => u.refused)).toEqual([false, true, true, false]);

    await advance(3000);
    expect(slateEvents(events)).toMatchObject([{ slateId: 1, ok: true, scheduledSample: 96000 }]);
  });
});
