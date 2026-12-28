// SC-023, the region, the output and the window measurement (specs/krate-demo-phase9/spec.md SC-023, FR-020, FR-022,
// FR-023, FR-026; plan.md section 3.12 start step 5 and finish step 2, section 7.2 row `capture-region.test.ts`;
// tasks.md T040): through the `ToolRunner` fake (T035) and the in-memory fake host (T030), with the fake recorder
// (T031), a synthetic recording (T033) and a synthetic host WAV (T015), on vitest fake timers, with `useTempDir` paths
// and an injected `env`.
//
// The harness below is repeated in each capture controller test file: the task's file list (tasks.md T040) holds the
// seven test files and no helper, and a test file cannot import another without running its cases.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { createCaptureController } from '../../src/capture/controller.ts';
import { CaptureRefusal, CaptureTakeFailed } from '../../src/capture/errors.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import { readCaptureRecord } from '../../src/capture/record.ts';
import type { RecorderLauncher, ToolRunner } from '../../src/capture/seams.ts';
import type { CaptureConfigurationInput, CaptureRecord, CheckName, FailureCategory, RecordCheck, TakeContent,
  TakeRequest, TakeStarted } from '../../src/capture/types.ts';
import { openHostSession } from '../../src/host/adapter.ts';
import type { Clock } from '../../src/host/clock.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { ParameterIdMap, ProcessConfiguration, SlateDrawn, VstParamId } from '../../src/host/types.ts';
import { buildSequence } from '../helpers/capture-frames.ts';
import type { FrameKind } from '../helpers/capture-frames.ts';
import { sine, writeFloatWav } from '../helpers/capture-wav.ts';
import { fakeFrameSource, fakeMediaProbe, fakeToolRunner } from '../helpers/fake-capture-tools.ts';
import type { FakeToolRunner, ToolScript } from '../helpers/fake-capture-tools.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import type { FakeHostOptions } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { fakeRecorderLauncher } from '../helpers/fake-recorder.ts';
import type { FakeRecorderScript } from '../helpers/fake-recorder.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const temp = useTempDir('krate-demo-p9-region-');

// ---- The harness -------------------------------------------------------------------------------------------------------

const TITLE = 'Krate Demo capture take';
const TOKEN = 0x5eed1234;
const RATE = 48000;
const BLOCK = 256;
const FPS = 60;
/** The fake recorder's first report (frame 1) after spawn, and its cadence: 3 frames per 50 ms is 60 fps. */
const FIRST_REPORT_MS = 50;
/** Video lags the recorder's report clock by this much (an encoder pipeline), so a slate's frames end before the last
 *  reported frame. */
const LAG_MS = 50;
/** Six seconds of content keep the counted frames inside FR-045's ±0.5 % at 3-frame report steps. */
const CONTENT_SAMPLES = 6 * RATE;
const CLIENT = { x: 8, y: 31, w: 128, h: 80 };

/** The fixture's gain parameter as `plugin.listParameters` reports it (fixture-plugin/src/fixture_ids.h:27). */
const DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: 'dB', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false,
    isHidden: false, isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.0',
  },
];
const MAP: ParameterIdMap = { entries: [{ semanticId: 'gain', vstId: 0 as VstParamId }] };

/** The faked `performance.now()` and timers, read at each call: the fake host's, the recorder's and the controller's. */
const fakeClock: Clock = {
  now: () => performance.now(),
  setTimeout: (fn, ms) => setTimeout(fn, ms),
  clearTimeout: (h) => {
    clearTimeout(h as NodeJS.Timeout);
  },
  setInterval: (fn, ms) => setInterval(fn, ms),
  clearInterval: (h) => {
    clearInterval(h as NodeJS.Timeout);
  },
};

interface RigOptions {
  readonly host?: FakeHostOptions;
  readonly tools?: ToolScript;
  readonly recorder?: FakeRecorderScript;
  /** Open the editor before the take (default true). */
  readonly openEditor?: boolean;
}

interface Rig {
  readonly core: FakeHostCore;
  readonly adapter: HostAdapter;
  readonly controller: CaptureController;
  readonly recorders: ReturnType<typeof fakeRecorderLauncher>;
  readonly tools: FakeToolRunner;
  readonly paths: TakeRequest['paths'];
  readonly takeDir: string;
  /** The loop's start and the recorder's spawn, on the fake clock. */
  readonly times: { start: number; spawn: number };
  /** The recorder's state at each tool call, index for index with `tools.calls`. */
  readonly toolStates: readonly { recorders: number; recorderExited: boolean }[];
  request(configuration?: Partial<CaptureConfigurationInput>, process?: ProcessConfiguration): TakeRequest;
  /** The methods the fake host received, in order. */
  methods(): string[];
}

interface Live {
  readonly fake: ReturnType<typeof fakeLauncher>;
  readonly recorders: ReturnType<typeof fakeRecorderLauncher>;
  hostExited: boolean;
}

let live: Live | undefined;

async function flush(rounds = 3): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

type Settled<T> = { ok: true; value: T } | { ok: false; error: unknown };

/** Runs `promise` to settlement, moving the fake clock 20 ms at a time; real time is only a 25 s safety limit. */
async function drive<T>(promise: Promise<T>): Promise<Settled<T>> {
  let result: Settled<T> | undefined;
  promise.then((value) => {
    result = { ok: true, value };
  }, (error: unknown) => {
    result = { ok: false, error };
  });
  const deadline = Date.now() + 25_000;
  while (result === undefined) {
    if (Date.now() > deadline) throw new Error('gave up driving the call (it never settled)');
    await vi.advanceTimersByTimeAsync(20);
    await flush(2);
  }
  return result;
}

async function value<T>(promise: Promise<T>): Promise<T> {
  const settled = await drive(promise);
  if (!settled.ok) throw settled.error;
  return settled.value;
}

/** Moves the fake clock to `ms` (and lets everything due settle). */
async function advanceTo(ms: number): Promise<void> {
  while (performance.now() < ms) {
    await vi.advanceTimersByTimeAsync(20);
    await flush(2);
  }
}

async function rig(o: RigOptions = {}): Promise<Rig> {
  const root = temp.path;
  const recordDir = path.join(root, 'record');
  const workDir = path.join(root, 'work');
  const modulePath = path.join(root, 'Fixture.vst3');
  const toolsDir = path.join(root, 'tools');
  const takeDir = path.join(root, 'take');
  for (const dir of [recordDir, workDir, modulePath, toolsDir, takeDir]) fs.mkdirSync(dir, { recursive: true });
  const hostExe = path.join(root, 'krate_demo_host.exe');
  fs.writeFileSync(hostExe, 'not a real host: the fake launcher never starts it');
  for (const tool of ['ffmpeg.exe', 'ffprobe.exe']) fs.writeFileSync(path.join(toolsDir, tool), 'not a real tool');

  const core = new FakeHostCore({ dump: DUMP, ...o.host });
  const fake = fakeLauncher(() => core);
  const recorders = fakeRecorderLauncher(fakeClock, { firstReportAtMs: FIRST_REPORT_MS, reportEveryMs: 50,
    framesPerReport: 3, ...o.recorder });
  const state: Live = { fake, recorders, hostExited: false };
  live = state;
  const adapter = await value(openHostSession({
    hostExe, modulePath, parameterMap: MAP, presetMap: { entries: [] }, recordDir, workDir,
    env: { ...process.env, ...stubVst3Roots(root).overrides },
    launcher: (exe, args, childEnv) => {
      const child = fake.launcher(exe, args, childEnv);
      child.once('exit', () => {
        state.hostExited = true;
      });
      return child;
    },
  }));
  const slates: SlateDrawn[] = [];
  adapter.onEvent((event) => {
    if (event.method === 'slate.drawn') slates.push(event.params);
  });
  if (o.openEditor !== false) await value(adapter.presentation.openEditor(TITLE));

  // The loop's start time, the recorder's spawn time, and the host WAV written when the loop stops.
  const times = { start: 0, spawn: 0 };
  let wavPath = '';
  core.on('process.start', (params) => {
    times.start = performance.now();
    wavPath = (params as { wavPath: string }).wavPath;
    return 'auto';
  });
  core.on('process.stop', (_params, id) => {
    const blocks = Math.floor(Math.floor(((performance.now() - times.start) * RATE) / 1000) / BLOCK);
    const frames = blocks * BLOCK;
    writeFloatWav(wavPath, { sampleRate: RATE, frames, channels: [sine(-20), sine(-20)] });
    core.reply(id, {
      steps: [
        { step: 'note_offs', thread: 'audio' }, { step: 'tail_blocks', thread: 'audio' },
        { step: 'wav_closed', thread: 'writer' }, { step: 'setProcessing(false)', thread: 'ui' },
        { step: 'setActive(false)', thread: 'ui' },
      ],
      tailBlocks: 0, blocks, frames, wavFrames: frames, wavRingOverflows: 0, mirrorOverflows: 0, releasedNotes: [],
    });
    return 'none';
  });
  const launchRecorder: RecorderLauncher = (exe, args, env) => {
    times.spawn = performance.now();
    return recorders.launcher(exe, args, env);
  };

  let size = { width: CLIENT.w, height: CLIENT.h };
  let sequence: { frames: readonly Uint8Array[]; timesMs: readonly number[] } | null = null;
  /** The recording as the take made it: each slate on screen from its drawn to its removed sample, built once. */
  const video = (): { frames: readonly Uint8Array[]; timesMs: readonly number[] } => {
    if (sequence !== null) return sequence;
    const total = controller.status().frames;
    const frame0 = times.spawn + (o.recorder?.firstReportAtMs ?? FIRST_REPORT_MS) + LAG_MS;
    const frameAt = (sample: number | string): number =>
      Math.ceil(((times.start + (Number(sample) * 1000) / RATE - frame0) * FPS) / 1000 - 1e-9);
    const pre = slates.find((s) => s.slateId === 1 && s.ok);
    const post = slates.find((s) => s.slateId === 2 && s.ok);
    if (pre === undefined || !pre.ok || post === undefined || !post.ok) throw new Error('video: a slate was not drawn');
    const slate: FrameKind = { kind: 'slate', slate: { token: TOKEN } };
    const marks: { end: number; frame: FrameKind }[] = [
      { end: frameAt(pre.drawnSample), frame: { kind: 'content' } },
      { end: frameAt(pre.removedSample), frame: slate },
      { end: frameAt(post.drawnSample), frame: { kind: 'content' } },
      { end: frameAt(post.removedSample), frame: slate },
      { end: total, frame: { kind: 'content' } },
    ];
    const segments: { count: number; frame: FrameKind }[] = [];
    let cursor = 0;
    for (const mark of marks) {
      const end = Math.min(Math.max(mark.end, cursor), total);
      if (end > cursor) segments.push({ count: end - cursor, frame: mark.frame });
      cursor = end;
    }
    sequence = buildSequence({ width: size.width, height: size.height, frameRate: FPS, segments });
    return sequence;
  };
  const media = fakeMediaProbe(() => {
    const v = video();
    return {
      facts: { codecName: 'h264', pixFmt: 'yuv444p', width: size.width, height: size.height,
        avgFrameRate: `${String(FPS)}/1`, nbReadFrames: v.frames.length, durationSeconds: v.frames.length / FPS,
        videoStreams: 1 },
      timesMs: v.timesMs,
    };
  });
  const frames = fakeFrameSource({ frames: () => video().frames });
  const tools = fakeToolRunner({ windows: { [TITLE]: { found: true, client: CLIENT } }, ...o.tools });
  // The recorder's state at each tool call, index for index with `tools.calls`.
  const toolStates: { recorders: number; recorderExited: boolean }[] = [];
  const runTool: ToolRunner = (exe, args, options) => {
    toolStates.push({ recorders: recorders.recorders.length, recorderExited: recorders.recorders.every((x) => x.exited) });
    return tools.run(exe, args, options);
  };
  const controller = createCaptureController({
    launchRecorder, runTool, mediaProbe: media.seam, frameSource: frames.seam, clock: fakeClock, token: () => TOKEN,
  });

  const paths = {
    video: path.join(takeDir, 'screen-recording.mkv'), wav: path.join(takeDir, 'plugin-audio.wav'),
    record: path.join(takeDir, 'capture-record.json'), log: path.join(takeDir, 'take-log.jsonl'),
  };
  const env: NodeJS.ProcessEnv = { KRATE_DEMO_FFMPEG: toolsDir, PATH: '' };
  return {
    core, adapter, controller, recorders, tools, toolStates, paths, takeDir, times,
    request: (configuration = {}, processConfig = { pacing: 'realtime' }) => {
      const input = { videoSize: { width: CLIENT.w, height: CLIENT.h }, ...configuration };
      size = input.videoSize;
      return { takeId: 'seg01.take01', host: adapter, editorTitle: TITLE, process: processConfig, env, paths,
        configuration: input };
    },
    methods: () => core.received.map((m) => m.method),
  };
}

async function startTake(r: Rig, request: TakeRequest = r.request()): Promise<TakeStarted> {
  return value(r.controller.start(request));
}

/** A start that fails: the record `CaptureTakeFailed` carries, checked against the file. */
async function startFails(r: Rig, request: TakeRequest = r.request()): Promise<CaptureRecord> {
  const settled = await drive(r.controller.start(request));
  if (settled.ok) throw new Error('expected start to fail; it resolved');
  expect(settled.error).toBeInstanceOf(CaptureTakeFailed);
  const record = (settled.error as CaptureTakeFailed).record;
  expect(readCaptureRecord(r.paths.record)).toEqual(record);
  return record;
}

function contentOf(started: TakeStarted, extra: Partial<TakeContent> = {}): TakeContent {
  return { contentEndSample: started.contentStartSample + CONTENT_SAMPLES, markers: [], audibleIntervals: [],
    visibleChanges: [], ...extra };
}

async function finishTake(r: Rig, content: TakeContent): Promise<CaptureRecord> {
  const record = await value(r.controller.finish(content));
  expect(readCaptureRecord(r.paths.record)).toEqual(record);
  return record;
}

/** Start, then finish at once with six seconds of content (FR-021's on-time placement). */
async function fullTake(r: Rig, request: TakeRequest = r.request()): Promise<CaptureRecord> {
  return finishTake(r, contentOf(await startTake(r, request)));
}

async function abortTake(r: Rig): Promise<CaptureRecord> {
  const record = await value(r.controller.abort('the case is over'));
  expect(readCaptureRecord(r.paths.record)).toEqual(record);
  return record;
}

async function refusal(promise: Promise<unknown>): Promise<CaptureRefusal> {
  const settled = await drive(promise);
  if (settled.ok) throw new Error('expected a refusal; the call resolved');
  expect(settled.error).toBeInstanceOf(CaptureRefusal);
  return settled.error as CaptureRefusal;
}

function check(record: CaptureRecord, name: CheckName): RecordCheck {
  const found = record.checks.find((c) => c.name === name);
  if (found === undefined) throw new Error(`the record lists no check ${name}`);
  return found;
}

function expectCompleted(record: CaptureRecord): void {
  expect(record.failures).toEqual([]);
  expect(record.outcome).toBe('completed');
  expect(record.checks.every((c) => c.pass)).toBe(true);
}

/** The record names `category` and lists the failing check that carries it. */
function expectFailed(record: CaptureRecord, category: FailureCategory, checkName: CheckName): void {
  expect(record.outcome).toBe('failed');
  expect(record.category).toBe(category);
  expect(record.failures.map((f) => [f.check, f.category])).toContainEqual([checkName, category]);
  expect(check(record, checkName)).toMatchObject({ pass: false, category });
}

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(async () => {
  const state = live;
  live = undefined;
  let leftRecorders = 0;
  if (state !== undefined) {
    leftRecorders = state.recorders.recorders.filter((x) => !x.exited).length;
    for (const recorder of state.recorders.recorders) recorder.kill();
    if (state.fake.spawns.length > 0 && !state.hostExited) {
      state.fake.last().exitWith(1, null);
      const deadline = Date.now() + 5000;
      const exited = (): boolean => state.hostExited;
      while (!exited() && Date.now() < deadline) {
        await vi.advanceTimersByTimeAsync(0);
        await flush(1);
      }
    }
  }
  vi.useRealTimers();
  // No fake process is left unexited after a case (tasks.md T040).
  expect(leftRecorders).toBe(0);
  expect(state === undefined || state.fake.spawns.length === 0 || state.hostExited).toBe(true);
});

/** The tool calls that measured the editor window, each with the recorder's state when it ran. */
function measurements(r: Rig): { recorders: number; recorderExited: boolean }[] {
  return r.tools.calls.flatMap((c, i) => {
    const at = r.toolStates[i];
    if (at === undefined) throw new Error('a tool call without its recorder state');
    return c.kind === 'measureWindow' ? [at] : [];
  });
}

// ---- SC-023 ------------------------------------------------------------------------------------------------------------

describe('SC-023: the removed region members are refused by name before anything starts', () => {
  it.each([
    ['regionMode', { regionMode: 'client' }],
    ['margin', { margin: 8 }],
    ['outputIdx', { outputIdx: 0 }],
  ] as const)('%s', async (member, extra) => {
    const r = await rig();
    const before = r.methods().length;
    const request = r.request();
    const refused = await refusal(r.controller.start({ ...request,
      configuration: { ...request.configuration, ...extra } }));
    expect(refused.name_).toBe('invalid_configuration');
    expect(refused.data).toEqual({ member });
    expect(refused.message).toContain(member);
    expect(r.tools.calls).toHaveLength(0);
    expect(r.methods().length).toBe(before);
    expect(r.recorders.recorders).toHaveLength(0);
    expect(fs.readdirSync(r.takeDir)).toEqual([]);
    expect(r.controller.status().state).toBe('idle');
  });
});

describe('SC-023: the window is measured by its title exactly twice', () => {
  it('once at start before the recorder is launched, once at finish after it exited, never in between', async () => {
    const r = await rig();
    const started = await startTake(r);
    expect(r.tools.measurementsOf(TITLE)).toBe(1);
    expect(measurements(r)).toEqual([{ recorders: 0, recorderExited: true }]);
    await advanceTo(performance.now() + 3000);
    expect(r.tools.measurementsOf(TITLE)).toBe(1);
    const record = await finishTake(r, contentOf(started));
    expectCompleted(record);
    expect(r.tools.measurementsOf(TITLE)).toBe(2);
    expect(measurements(r)).toEqual([{ recorders: 0, recorderExited: true }, { recorders: 1, recorderExited: true }]);
    expect(r.tools.calls.filter((c) => c.kind === 'measureWindow').map((c) => c.title)).toEqual([TITLE, TITLE]);
  });

  it('a rectangle at another position at finish gives window_moved', async () => {
    const r = await rig({ tools: { windows: { [TITLE]: [{ found: true, client: CLIENT },
      { found: true, client: { ...CLIENT, y: CLIENT.y + 40 } }] } } });
    const record = await fullTake(r);
    expectFailed(record, 'window_moved', 'window_kept');
    expect(r.tools.measurementsOf(TITLE)).toBe(2);
  });

  it('a rectangle of another size at finish gives window_resized', async () => {
    const r = await rig({ tools: { windows: { [TITLE]: [{ found: true, client: CLIENT },
      { found: true, client: { ...CLIENT, w: CLIENT.w + 32 } }] } } });
    const record = await fullTake(r);
    expectFailed(record, 'window_resized', 'window_kept');
    expect(r.tools.measurementsOf(TITLE)).toBe(2);
  });
});

describe('SC-023: the primary monitor only', () => {
  it('a client rectangle not wholly on the primary monitor gives window_off_output before the loop and the recorder',
    async () => {
      const r = await rig({ tools: { windows: { [TITLE]: { found: true, client: CLIENT,
        windowOnPrimaryMonitor: false } } } });
      const record = await startFails(r);
      expectFailed(record, 'window_off_output', 'start');
      expect(r.methods()).not.toContain('process.start');
      expect(r.recorders.recorders).toHaveLength(0);
      const lines = fs.readFileSync(r.paths.log, 'utf8').trim().split('\n')
        .map((line) => JSON.parse(line) as Record<string, unknown>);
      const outputs = lines.filter((l) => l.type === 'outputs');
      expect(outputs).toHaveLength(1);
      expect(outputs[0]?.outputs).toEqual([{ index: 0, deviceName: '\\\\.\\DISPLAY1', width: 1920, height: 1080,
        primary: true }]);
    });

  it('a primary monitor on DXGI output 1 launches output_idx=1 and records outputIdx 1 with no offset', async () => {
    const r = await rig({ tools: { primaryOutput: 1 } });
    await startTake(r);
    const graph = r.recorders.last().args.find((a) => a.startsWith('ddagrab='));
    expect(graph).toContain('ddagrab=output_idx=1:');
    const record = await abortTake(r);
    expect(record.outputIdx).toBe(1);
    expect(JSON.stringify(record.recorder.args)).not.toMatch(/offset/);
    expect(record.recorder.args).toContainEqual({ source: 'ddagrab', output_idx: 1, framerate: 240, draw_mouse: 0,
      video_size: { width: CLIENT.w, height: CLIENT.h } });
    expect(JSON.stringify(record)).not.toMatch(/offset_x|offset_y/);
  });
});

describe('SC-023: the host does not change for window moves (FR-023)', () => {
  it('the host-protocol lock lists exactly the SC-007 methods and notifications, none for a move', () => {
    const lockPath = fileURLToPath(new URL('../../contracts/host-protocol/host-protocol.lock.json', import.meta.url));
    const lock = JSON.parse(fs.readFileSync(lockPath, 'utf8')) as { methods: string[]; notifications: string[] };
    expect(lock.methods).toEqual([
      'host.capabilities', 'host.ping', 'plugin.load', 'plugin.unload', 'plugin.listParameters', 'process.configure',
      'process.start', 'process.stop', 'process.stats', 'param.set', 'param.get', 'schedule.upload', 'schedule.clear',
      'transport.panic', 'preset.load', 'state.capture', 'state.apply', 'state.reset', 'editor.open', 'editor.close',
      'window.focus', 'window.setContentScale', 'window.setSize', 'window.info', 'window.setTheme', 'host.shutdown',
      'presentation.getSchema', 'presentation.getState', 'presentation.getCapabilities', 'presentation.performAction',
      'presentation.setState', 'presentation.clearAllHighlights', 'presentation.resetState',
      'presentation.waitForOperation',
    ]);
    expect(lock.notifications).toEqual([
      'host.ready', 'host.heartbeat', 'host.log', 'schedule.applied', 'plugin.edit', 'plugin.restart', 'editor.closed',
      'host.error', 'host.exiting', 'slate.drawn', 'presentation.events',
    ]);
    for (const name of [...lock.methods, ...lock.notifications]) expect(name).not.toMatch(/move|position|rect/i);
  });
});
