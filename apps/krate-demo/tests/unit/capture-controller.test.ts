// The capture controller's mechanics (specs/krate-demo-phase9/spec.md SC-018, SC-019's start refusal, FR-001 to
// FR-006, FR-011, FR-015 (2), FR-021, FR-052, FR-055; plan.md section 3.12, PD4, PD12, amendments A-10 and A-11, section
// 7.2 row `capture-controller.test.ts`; tasks.md T040). Every case runs on vitest fake timers over the in-memory fake
// host (T030), the fake recorder (T031), the fake capture tools (T035), a synthetic recording (T033) and a synthetic host
// WAV (T015), with `useTempDir` paths and an injected `env`.
//
// The harness below is repeated in each capture controller test file: the task's file list (tasks.md T040) holds the
// seven test files and no helper, and a test file cannot import another without running its cases.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { createCaptureController } from '../../src/capture/controller.ts';
import { CaptureRefusal, CaptureTakeFailed } from '../../src/capture/errors.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import { readCaptureRecord } from '../../src/capture/record.ts';
import { recorderSpawnOptions } from '../../src/capture/seams.ts';
import type { RecorderLauncher } from '../../src/capture/seams.ts';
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

const temp = useTempDir('krate-demo-p9-controller-');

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
  const controller = createCaptureController({
    launchRecorder, runTool: tools.run, mediaProbe: media.seam, frameSource: frames.seam, clock: fakeClock,
    token: () => TOKEN,
  });

  const paths = {
    video: path.join(takeDir, 'screen-recording.mkv'), wav: path.join(takeDir, 'plugin-audio.wav'),
    record: path.join(takeDir, 'capture-record.json'), log: path.join(takeDir, 'take-log.jsonl'),
  };
  const env: NodeJS.ProcessEnv = { KRATE_DEMO_FFMPEG: toolsDir, PATH: '' };
  return {
    core, adapter, controller, recorders, tools, paths, takeDir, times,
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

/** Every `process.stop` the host received came after a `transport.panic` (FR-055). */
function expectPanicBeforeStop(methods: readonly string[]): void {
  methods.forEach((m, i) => {
    if (m === 'process.stop') expect(methods.slice(0, i)).toContain('transport.panic');
  });
}

/** The schedule was cleared, then the notes were released, before the last stop (specs/krate-demo-phase10/spec.md SC-004). */
function expectClearedBeforeStop(methods: readonly string[]): void {
  const stop = methods.lastIndexOf('process.stop');
  const clear = methods.indexOf('schedule.clear');
  expect(clear).toBeGreaterThan(-1);
  expect(methods.indexOf('transport.panic', clear)).toBeGreaterThan(clear);
  expect(methods.indexOf('transport.panic', clear)).toBeLessThan(stop);
}

/** The editor's `window.info` answer at finish, from the fake's default with `changes`. */
function answerInfo(r: Rig, changes: Record<string, unknown>): void {
  r.core.on('window.info', (_params, id) => {
    r.core.reply(id, { open: true, visible: true, width: 960, height: 600, contentScale: 1,
      contentScaleSupported: false, canResize: false, offeredMonitorScale: null, ...changes });
    return 'none';
  });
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

// ---- SC-018 ------------------------------------------------------------------------------------------------------------

describe('SC-018: one take at a time, its status, and the recorder failures', () => {
  it('refuses start during a take by name; status() reports the state, frames, drops and dups (FR-002)', async () => {
    const r = await rig({ recorder: { dropFrames: () => 1, dupFrames: () => 2 } });
    await startTake(r);
    const second = await refusal(r.controller.start(r.request()));
    expect(second.name_).toBe('take_in_progress');
    const recorder = r.recorders.last();
    const status = r.controller.status();
    expect(status).toEqual({ state: 'recording', frames: 1 + 3 * (recorder.reportsWritten - 1), dropFrames: 1,
      dupFrames: 2, errors: [] });
    expect(status.frames).toBeGreaterThan(50);
    const record = await abortTake(r);
    expectFailed(record, 'aborted', 'recording');
    expect(r.controller.status().state).toBe('failed');
  });

  it('a recorder ignoring q is killed after quitGraceMs: recorder_killed (FR-013)', async () => {
    const r = await rig({ recorder: { ignoreQ: true } });
    const record = await fullTake(r, r.request({ quitGraceMs: 1000 }));
    expectFailed(record, 'recorder_killed', 'completed');
    expect(r.recorders.last().receivedQ).toBe(true);
    expect(r.recorders.last().killed).toBe(true);
    expect(record.recorder.killed).toBe(true);
  });

  it('a recorder that stops reporting for stallMs gives recorder_stalled (FR-014)', async () => {
    const r = await rig({ recorder: { stallAfterReports: 40 } });
    const record = await fullTake(r);
    expectFailed(record, 'recorder_stalled', 'recording');
    expect(r.recorders.last().killed).toBe(true);
  });

  it('drop_frames growing past 0.1 % while recording gives frames_dropped (FR-014)', async () => {
    const r = await rig({ recorder: { framesPerReport: 300, dropFrames: (n) => (n >= 30 ? 20 : 0) } });
    const record = await fullTake(r);
    expectFailed(record, 'frames_dropped', 'recording');
    expect(r.controller.status().errors.map((e) => e.category)).toEqual(['frames_dropped']);
  });

  it('focus() answering visible: false gives window_not_visible before launch (FR-024)', async () => {
    const r = await rig();
    r.core.on('window.focus', (_params, id) => {
      r.core.reply(id, { visible: false, foreground: false });
      return 'none';
    });
    const record = await startFails(r);
    expectFailed(record, 'window_not_visible', 'start');
    expect(r.recorders.recorders).toHaveLength(0);
    expect(r.methods()).not.toContain('process.start');
  });

  it('a window.info of another size at finish gives window_resized (FR-047)', async () => {
    const r = await rig();
    const started = await startTake(r);
    answerInfo(r, { width: 1000 });
    const record = await finishTake(r, contentOf(started));
    expectFailed(record, 'window_resized', 'window_kept');
    expect(check(record, 'window_kept').measured).toMatchObject({ sizeStart: { width: 960, height: 600 },
      sizeFinish: { width: 1000, height: 600 } });
  });

  it('a window rectangle measured at another position at finish gives window_moved (FR-023)', async () => {
    const r = await rig({ tools: { windows: { [TITLE]: [{ found: true, client: CLIENT },
      { found: true, client: { ...CLIENT, x: CLIENT.x + 12 } }] } } });
    const record = await fullTake(r);
    expectFailed(record, 'window_moved', 'window_kept');
    expect(check(record, 'window_kept').measured).toMatchObject({ movedBetween: true, slateMoved: false });
  });

  it('an odd editor size is rounded down to even (FR-022)', async () => {
    const r = await rig({ tools: { windows: { [TITLE]: { found: true, client: { ...CLIENT, w: 129, h: 81 } } } } });
    await startTake(r);
    expect(r.recorders.last().args.find((a) => a.startsWith('ddagrab='))).toContain(':video_size=128x80:');
    const record = await abortTake(r);
    expect(record.recorder.args).toContainEqual({ source: 'ddagrab', output_idx: 0, framerate: 240, draw_mouse: 0,
      video_size: { width: 128, height: 80 } });
  });

  it('a region whose size differs from videoSize gives size_mismatch before the recorder is launched', async () => {
    const r = await rig({ tools: { windows: { [TITLE]: { found: true, client: { ...CLIENT, w: 200, h: 100 } } } } });
    const record = await startFails(r);
    expectFailed(record, 'size_mismatch', 'start');
    expect(check(record, 'start').message).toContain('200 x 100');
    expect(r.recorders.recorders).toHaveLength(0);
    expect(r.methods()).not.toContain('process.start');
  });

  it('the record\'s args hold no offset while the launched list does (FR-051, DS9)', async () => {
    const r = await rig();
    await startTake(r);
    const launched = r.recorders.last().args;
    expect(launched.find((a) => a.startsWith('ddagrab='))).toContain(':offset_x=8:offset_y=31');
    const record = await abortTake(r);
    const text = JSON.stringify(record.recorder.args);
    expect(text).not.toMatch(/offset/);
    for (const arg of record.recorder.args) {
      if ('source' in arg) expect(Object.keys(arg).sort()).toEqual(['draw_mouse', 'framerate', 'output_idx', 'source',
        'video_size']);
    }
    expect(JSON.stringify(record)).not.toMatch(/offset_x|offset_y/);
  });

  it('on recorder_exited the host gets transport.panic before process.stop (FR-055)', async () => {
    const r = await rig({ recorder: { exitAtMs: 3000, exitCode: 1 } });
    const record = await fullTake(r);
    expectFailed(record, 'recorder_exited', 'recording');
    const methods = r.methods();
    expect(methods).toContain('process.stop');
    expectPanicBeforeStop(methods);
    expectClearedBeforeStop(methods);
  });

  it('a failure found after the finish: the schedule was cleared before the stop too', async () => {
    const r = await rig({ recorder: { ignoreQ: true } });
    expectFailed(await fullTake(r, r.request({ quitGraceMs: 1000 })), 'recorder_killed', 'completed');
    expectClearedBeforeStop(r.methods());
  });

  it('on host_failed no stop reaches the dead host, and every earlier stop came after a panic (FR-055, PD12)', async () => {
    const r = await rig();
    const started = await startTake(r);
    const before = r.methods().length;
    if (live === undefined) throw new Error('no live rig');
    live.fake.last().exitWith(1, null);
    const record = await finishTake(r, contentOf(started));
    expectFailed(record, 'host_failed', 'recording');
    expect(r.methods().slice(before)).not.toContain('process.stop');
    expectPanicBeforeStop(r.methods());
  });

  it('refuses a finish whose audible interval, visible change or marker lies outside the content (FR-004)', async () => {
    const r = await rig();
    const started = await startTake(r);
    const s = started.contentStartSample;
    const end = s + CONTENT_SAMPLES;
    const outside = [
      contentOf(started, { audibleIntervals: [{ startSample: s - 10, endSample: s + RATE }] }),
      contentOf(started, { visibleChanges: [{ sample: end + 1, label: 'cutoff' }] }),
      contentOf(started, { markers: [{ path: '/segments/0/steps/1', marker: 'm1', sample: s - 1 }] }),
    ];
    for (const content of outside) {
      const refused = await refusal(r.controller.finish(content));
      expect(refused.name_).toBe('outside_content');
      expect(r.controller.status().state).toBe('recording');
    }
    const record = await finishTake(r, contentOf(started, {
      markers: [{ path: '/segments/0/steps/1', marker: 'm1', sample: s + RATE }],
    }));
    expectCompleted(record);
    expect(record.markers).toHaveLength(1);
  });
});

// ---- FR-011, FR-015 (2), FR-021, A-11, ScheduleInPast ------------------------------------------------------------------

describe('the recorder\'s arguments and the process listener', () => {
  it('launches FFmpeg with exactly FR-011\'s arguments and spawn options', async () => {
    const r = await rig({ tools: { windows: { [TITLE]: { found: true, client: { x: 100, y: 50, w: 960, h: 600 } } } } });
    await startTake(r, r.request({ videoSize: { width: 960, height: 600 } }));
    expect(r.recorders.last().args).toEqual(['-hide_banner', '-f', 'lavfi', '-i',
      'ddagrab=output_idx=0:framerate=240:draw_mouse=0:video_size=960x600:offset_x=100:offset_y=50',
      '-vf', 'fps=60,hwdownload,format=bgra', '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '0', '-pix_fmt', 'yuv444p',
      '-an', '-progress', 'pipe:1', '-y', r.paths.video]);
    expect(path.isAbsolute(r.paths.video)).toBe(true);
    const env = { PATH: '' };
    expect(Object.keys(recorderSpawnOptions(env)).sort()).toEqual(['env', 'stdio', 'windowsHide']);
    expect(recorderSpawnOptions(env)).toEqual({ stdio: ['pipe', 'pipe', 'pipe'], windowsHide: true, env });
    await abortTake(r);
  });

  it('holds one process exit listener while recording and none after finish (FR-015 (2))', async () => {
    const n = process.listenerCount('exit');
    const r = await rig();
    const started = await startTake(r);
    expect(process.listenerCount('exit')).toBe(n + 1);
    expectCompleted(await finishTake(r, contentOf(started)));
    expect(process.listenerCount('exit')).toBe(n);
  });

  it('holds none after a failed take (FR-015 (2))', async () => {
    const n = process.listenerCount('exit');
    const r = await rig({ recorder: { exitAtMs: 3000 } });
    const started = await startTake(r);
    expect(process.listenerCount('exit')).toBe(n + 1);
    expectFailed(await finishTake(r, contentOf(started)), 'recorder_exited', 'recording');
    expect(process.listenerCount('exit')).toBe(n);
  });

  it('holds none after abort (FR-015 (2))', async () => {
    const n = process.listenerCount('exit');
    const r = await rig();
    await startTake(r);
    expect(process.listenerCount('exit')).toBe(n + 1);
    await abortTake(r);
    expect(process.listenerCount('exit')).toBe(n);
  });
});

describe('the post-roll slate\'s placement (FR-021, A-11) and ScheduleInPast (A-10)', () => {
  function slateUploads(r: Rig, slateId: number): { baseSample: number; refused: boolean }[] {
    return r.core.uploads.filter((u) => u.entries.some((e) => e.kind === 'slate' && e.slateId === slateId))
      .map((u) => ({ baseSample: Number(u.baseSample), refused: u.refused }));
  }

  it('an on-time finish uploads slate 2 at exactly contentEndSample + settle', async () => {
    const r = await rig();
    const started = await startTake(r);
    const content = contentOf(started);
    const record = await finishTake(r, content);
    expectCompleted(record);
    const expected = content.contentEndSample + (500 * RATE) / 1000;
    expect(slateUploads(r, 2)).toEqual([{ baseSample: expected, refused: false }]);
    expect(record.slates.postRoll?.scheduledSample).toBe(expected);
    // SC-019: the per-take UI check ran on the take.
    expect(check(record, 'ui_updates').pass).toBe(true);
  });

  it('a late finish uploads slate 2 at the loop sample + slateLeadMs and completes', async () => {
    const r = await rig();
    let lastStatsAt = 0;
    let statsBeforeSlate2 = -1;
    r.core.on('process.stats', () => {
      lastStatsAt = performance.now();
      return 'auto';
    });
    r.core.on('schedule.upload', (params) => {
      const entries = (params as { entries: { kind: string; slateId?: number }[] }).entries;
      if (entries.some((e) => e.kind === 'slate' && e.slateId === 2)) statsBeforeSlate2 = lastStatsAt;
      return 'auto';
    });
    const started = await startTake(r);
    const content = contentOf(started, { contentEndSample: started.contentStartSample + 3 * RATE });
    await advanceTo(r.times.start + (content.contentEndSample * 1000) / RATE + 3000);
    const record = await finishTake(r, content);
    expectCompleted(record);
    const blocks = Math.floor(Math.floor(((statsBeforeSlate2 - r.times.start) * RATE) / 1000) / BLOCK);
    const expected = blocks * BLOCK + (500 * RATE) / 1000;
    expect(slateUploads(r, 2)).toEqual([{ baseSample: expected, refused: false }]);
    expect(expected).toBeGreaterThan(content.contentEndSample + (500 * RATE) / 1000);
    expect(record.slates.postRoll?.scheduledSample).toBe(expected);
  });

  it('the content starts on the next whole second, the same sample whatever the recorder\'s start-up delay (A-12)', async () => {
    const starts: number[] = [];
    for (const firstReportAtMs of [FIRST_REPORT_MS, FIRST_REPORT_MS + 37]) {
      const r = await rig({ recorder: { firstReportAtMs } });
      const started = await startTake(r);
      const record = await finishTake(r, contentOf(started));
      expectCompleted(record);
      const settled = Number(record.slates.preRoll?.removedSample) + (500 * RATE) / 1000;
      expect(started.contentStartSample % RATE).toBe(0);
      expect(started.contentStartSample).toBeGreaterThanOrEqual(settled);
      expect(started.contentStartSample - settled).toBeLessThan(RATE);
      starts.push(started.contentStartSample);
    }
    expect(new Set(starts).size).toBe(1);
  });

  it('a recorder that keeps recording for one stats period after q completes the take (FR-045, A-13)', async () => {
    const r = await rig({ recorder: { quitLagMs: 500 } });
    const started = await startTake(r);
    expectCompleted(await finishTake(r, contentOf(started)));
  });

  it('one ScheduleInPast at start step 10 is retried and the take proceeds', async () => {
    const r = await rig({ host: { forceScheduleInPast: 1 } });
    const started = await startTake(r);
    expect(slateUploads(r, 1).map((u) => u.refused)).toEqual([true, false]);
    expect(started.contentStartSample).toBeGreaterThan(0);
    await abortTake(r);
  });

  it('two ScheduleInPast refusals fail slate_not_found naming ScheduleInPast', async () => {
    const r = await rig({ host: { forceScheduleInPast: 2 } });
    const record = await startFails(r);
    expectFailed(record, 'slate_not_found', 'start');
    expect(check(record, 'start').message).toMatch(/ScheduleInPast.*loopSample \d+/);
    expect(record.slates.preRoll).toBeNull();
    expect(slateUploads(r, 1).map((u) => u.refused)).toEqual([true, true]);
  });
});

// ---- A-10's producers --------------------------------------------------------------------------------------------------

describe('amendment A-10: each producer of a category FR-053\'s table does not list', () => {
  it('an editor not open at start gives window_closed (editor not open)', async () => {
    const r = await rig({ openEditor: false });
    const record = await startFails(r);
    expectFailed(record, 'window_closed', 'start');
    expect(check(record, 'start').message).toContain('editor not open');
    expect(r.recorders.recorders).toHaveLength(0);
  });

  it('no window with the title gives window_closed (no window)', async () => {
    const r = await rig({ tools: { windows: {} } });
    const record = await startFails(r);
    expectFailed(record, 'window_closed', 'start');
    expect(check(record, 'start').message).toContain('no window');
  });

  it('setContentScale answering unsupported gives size_mismatch before launch', async () => {
    const r = await rig();
    r.core.on('window.setContentScale', (_params, id) => {
      r.core.replyError(id, -32019, 'unsupported', { path: '/params/factor' });
      return 'none';
    });
    const record = await startFails(r, r.request({ contentScale: 2 }));
    expectFailed(record, 'size_mismatch', 'start');
    expect(check(record, 'start').message).toContain('unsupported');
    expect(r.recorders.recorders).toHaveLength(0);
  });

  it('slate 1 reported ok: false with editor_closed gives window_closed', async () => {
    const r = await rig({ host: { slateOutcome: (id) => (id === 1 ? 'editor_closed' : 'ok') } });
    const record = await startFails(r);
    expectFailed(record, 'window_closed', 'start');
    expect(record.slates.preRoll?.hostReason).toBe('editor_closed');
  });

  it.each(['compositor_failed', 'not_reached', 'signal_overflow', 'editor_unavailable'])(
    'slate 1 reported ok: false with %s gives slate_not_found carrying the reason', async (reason) => {
      const r = await rig({ host: { slateOutcome: (id) => (id === 1 ? 'editor_closed' : 'ok'),
        slateReason: () => reason } });
      const record = await startFails(r);
      expectFailed(record, 'slate_not_found', 'start');
      expect(check(record, 'start').message).toContain(reason);
      expect(record.slates.preRoll).toMatchObject({ slateId: 1, drawnSample: null, hostReason: reason });
    });

  it('no slate.drawn in time gives slate_not_found', async () => {
    const r = await rig({ host: { slateOutcome: (id) => (id === 1 ? 'none' : 'ok') } });
    const record = await startFails(r);
    expectFailed(record, 'slate_not_found', 'start');
    expect(check(record, 'start').message).toContain('no slate.drawn for slate 1 within 4000 ms');
  });

  it('window.info at finish answering visible: false gives window_closed', async () => {
    const r = await rig();
    const started = await startTake(r);
    answerInfo(r, { visible: false });
    const record = await finishTake(r, contentOf(started));
    expectFailed(record, 'window_closed', 'window_kept');
    expect(check(record, 'window_kept').measured).toMatchObject({ visibleFinish: false });
  });

  it('abort with no take is refused no_take and writes nothing', async () => {
    const r = await rig();
    const refused = await refusal(r.controller.abort('nothing to end'));
    expect(refused.name_).toBe('no_take');
    expect(fs.readdirSync(r.takeDir)).toEqual([]);
  });

  it('a configuration whose settleMs is too short fails settle_too_short before the loop or the recorder (SC-019)',
    async () => {
      const r = await rig();
      const record = await startFails(r, r.request({ settleMs: 250 }));
      expectFailed(record, 'settle_too_short', 'start');
      expect(r.methods()).not.toContain('process.start');
      expect(r.recorders.recorders).toHaveLength(0);
    });
});

// ---- FR-052 ------------------------------------------------------------------------------------------------------------

describe('FR-052: the take log', () => {
  it('holds every line type of a scripted take, no window position, and one final stderr_tail', async () => {
    const r = await rig();
    const record = await fullTake(r);
    expectCompleted(record);
    const lines = fs.readFileSync(r.paths.log, 'utf8').trim().split('\n')
      .map((line) => JSON.parse(line) as Record<string, unknown>);
    const types = new Set(lines.map((l) => l.type));
    for (const type of ['progress', 'state', 'host_event', 'tool', 'window', 'slate_position', 'stderr_tail']) {
      expect(types).toContain(type);
    }
    for (const line of lines) expect(typeof line.t).toBe('number');
    expect(lines.filter((l) => l.type === 'state').map((l) => [l.from, l.to])).toEqual([['idle', 'starting'],
      ['starting', 'recording'], ['recording', 'finishing'], ['finishing', 'completed']]);
    const events = lines.filter((l) => l.type === 'host_event');
    expect(events.map((l) => [l.method, (l.params as { slateId: number }).slateId])).toEqual([['slate.drawn', 1],
      ['slate.drawn', 2]]);
    const windows = lines.filter((l) => l.type === 'window');
    expect(windows.map((l) => l.when)).toEqual(['start', 'finish']);
    for (const w of windows) {
      for (const member of ['x', 'y', 'left', 'top', 'right', 'bottom']) expect(w).not.toHaveProperty(member);
    }
    expect(lines.filter((l) => l.type === 'stderr_tail')).toHaveLength(1);
    expect(lines.at(-1)?.type).toBe('stderr_tail');
    expect(lines.filter((l) => l.type === 'progress').length).toBe(record.recorder.reports);
  });
});
