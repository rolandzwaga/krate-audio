// SC-001's 19 controller cases (7 passing, 12 injected), FR-037's short decode and the two-failure ordering case, each
// through the capture controller with the fakes (specs/krate-demo-phase9/spec.md SC-001, FR-037, FR-053; plan.md
// section 3.12, section 7.2 row `capture-takes.test.ts`; tasks.md T040). Every take runs on vitest fake timers over the
// in-memory fake host (T030), the fake recorder (T031) and the fake capture tools (T035); the recording the fakes
// "decode" is a synthetic luma sequence (T033) built from what the take did: each slate is on screen from its
// `slate.drawn` sample to its removal, mapped to frames through the recorder's first frame, so latency and placement are
// the controller's own. The host WAV is a synthetic float file (T015) written when the fake host stops the loop.
//
// The harness below is repeated in each capture controller test file: the task's file list (tasks.md T040) holds the
// seven test files and no helper, and a test file cannot import another without running its cases.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { createCaptureController } from '../../src/capture/controller.ts';
import { CaptureTakeFailed } from '../../src/capture/errors.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import { readCaptureRecord } from '../../src/capture/record.ts';
import type { RecorderLauncher } from '../../src/capture/seams.ts';
import type { CaptureConfigurationInput, CaptureRecord, CheckName, FailureCategory, RecordCheck, TakeContent,
  TakeRequest, TakeStarted } from '../../src/capture/types.ts';
import { openHostSession } from '../../src/host/adapter.ts';
import type { Clock } from '../../src/host/clock.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { ParameterIdMap, ProcessConfiguration, SlateDrawn, VstParamId } from '../../src/host/types.ts';
import { buildSequence } from '../helpers/capture-frames.ts';
import type { FrameKind } from '../helpers/capture-frames.ts';
import { piecewise, sine, withSampleAt, writeFloatWav, writeTruncatedFloatWav } from '../helpers/capture-wav.ts';
import type { ChannelGenerator } from '../helpers/capture-wav.ts';
import { fakeFrameSource, fakeMediaProbe, fakeToolRunner } from '../helpers/fake-capture-tools.ts';
import type { ToolScript } from '../helpers/fake-capture-tools.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import type { FakeHostOptions } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { fakeRecorderLauncher } from '../helpers/fake-recorder.ts';
import type { FakeRecorderScript } from '../helpers/fake-recorder.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const temp = useTempDir('krate-demo-p9-takes-');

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

/** The faked `performance.now()` and timers, read at each call: the fake host's and the fake recorder's clock. */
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

/** How the synthetic recording departs from what the take did. */
interface VideoSpec {
  /** The token drawn in the pre-roll slate's frames (default the take's). */
  readonly preToken?: number;
  /** The post-roll slate appears in the video (default true). */
  readonly postSlate?: boolean;
  /** Every frame between the slates is one grey level. */
  readonly uniformBetween?: boolean;
  /** The post-roll slate's frames move this many frames later. */
  readonly postShiftFrames?: number;
  /** A timestamp gap after frame 0 puts the pre-roll slate's first frame at this video time. */
  readonly preFirstAtMs?: number;
}

interface RigOptions {
  readonly host?: FakeHostOptions;
  readonly tools?: ToolScript;
  readonly recorder?: FakeRecorderScript;
  /** The controller's clock (default `fakeClock`). */
  readonly clock?: Clock;
  readonly video?: VideoSpec;
  /** ffprobe's stream facts fail, or report another width. */
  readonly facts?: 'fail' | { readonly width: number };
  /** The decode pipe yields one frame fewer than the timestamps (FR-037). */
  readonly withholdLast?: boolean;
  /** Writes the host WAV of `frames` frames when the loop stops (default: stereo sine at -20 dBFS RMS). */
  readonly wav?: (file: string, frames: number) => void;
}

interface Rig {
  readonly core: FakeHostCore;
  readonly adapter: HostAdapter;
  readonly controller: CaptureController;
  readonly recorders: ReturnType<typeof fakeRecorderLauncher>;
  readonly paths: TakeRequest['paths'];
  readonly slates: SlateDrawn[];
  request(configuration?: Partial<CaptureConfigurationInput>, process?: ProcessConfiguration): TakeRequest;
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

function defaultWav(file: string, frames: number): void {
  writeFloatWav(file, { sampleRate: RATE, frames, channels: [sine(-20), sine(-20)] });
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
  await value(adapter.presentation.openEditor(TITLE));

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
    (o.wav ?? defaultWav)(wavPath, frames);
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
  /** The recording as the take made it: built once, when the controller first reads the video. */
  const video = (): { frames: readonly Uint8Array[]; timesMs: readonly number[] } => {
    if (sequence !== null) return sequence;
    const total = controller.status().frames;
    const frame0 = times.spawn + (o.recorder?.firstReportAtMs ?? FIRST_REPORT_MS) + LAG_MS;
    const frameAt = (sample: number | string): number =>
      Math.ceil(((times.start + (Number(sample) * 1000) / RATE - frame0) * FPS) / 1000 - 1e-9);
    const v = o.video ?? {};
    const pre = slates.find((s) => s.slateId === 1 && s.ok);
    const post = slates.find((s) => s.slateId === 2 && s.ok);
    if (pre === undefined || !pre.ok || post === undefined || !post.ok) throw new Error('video: a slate was not drawn');
    const shift = v.postShiftFrames ?? 0;
    const marks: { end: number; frame: FrameKind }[] = [
      { end: frameAt(pre.drawnSample), frame: { kind: 'content' } },
      { end: frameAt(pre.removedSample), frame: { kind: 'slate', slate: { token: v.preToken ?? TOKEN } } },
      { end: frameAt(post.drawnSample) + shift,
        frame: v.uniformBetween === true ? { kind: 'uniform', value: 128 } : { kind: 'content' } },
      { end: frameAt(post.removedSample) + shift,
        frame: v.postSlate === false ? { kind: 'content' } : { kind: 'slate', slate: { token: TOKEN } } },
      { end: total, frame: { kind: 'content' } },
    ];
    const segments: { count: number; frame: FrameKind }[] = [];
    let cursor = 0;
    for (const mark of marks) {
      const end = Math.min(Math.max(mark.end, cursor), total);
      if (end > cursor) segments.push({ count: end - cursor, frame: mark.frame });
      cursor = end;
    }
    const built = buildSequence({ width: size.width, height: size.height, frameRate: FPS, segments });
    const preFirst = frameAt(pre.drawnSample);
    const gap = v.preFirstAtMs === undefined ? 0 : v.preFirstAtMs - (preFirst * 1000) / FPS;
    sequence = { frames: built.frames, timesMs: built.timesMs.map((t, i) => (i === 0 ? t : t + gap)) };
    return sequence;
  };
  const media = fakeMediaProbe(() => {
    const v = video();
    const facts = o.facts;
    return {
      facts: facts === 'fail' ? 'fail' : {
        codecName: 'h264', pixFmt: 'yuv444p', width: facts?.width ?? size.width, height: size.height,
        avgFrameRate: `${String(FPS)}/1`, nbReadFrames: v.frames.length, durationSeconds: v.frames.length / FPS,
        videoStreams: 1,
      },
      timesMs: v.timesMs,
    };
  });
  const frames = fakeFrameSource({ frames: () => video().frames, ...(o.withholdLast === true ? { withholdLast: true } : {}) });
  const tools = fakeToolRunner({ windows: { [TITLE]: { found: true, client: CLIENT } }, ...o.tools });
  const controller = createCaptureController({
    launchRecorder, runTool: tools.run, mediaProbe: media.seam, frameSource: frames.seam,
    clock: o.clock ?? fakeClock, token: () => TOKEN,
  });

  const paths = {
    video: path.join(takeDir, 'screen-recording.mkv'), wav: path.join(takeDir, 'plugin-audio.wav'),
    record: path.join(takeDir, 'capture-record.json'), log: path.join(takeDir, 'take-log.jsonl'),
  };
  const env: NodeJS.ProcessEnv = { KRATE_DEMO_FFMPEG: toolsDir, PATH: '' };
  return {
    core, adapter, controller, recorders, paths, slates,
    request: (configuration = {}, processConfig = { pacing: 'realtime' }) => {
      const input = { videoSize: { width: CLIENT.w, height: CLIENT.h }, ...configuration };
      size = input.videoSize;
      return { takeId: 'seg01.take01', host: adapter, editorTitle: TITLE, process: processConfig, env, paths,
        configuration: input };
    },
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
async function fullTake(r: Rig, request: TakeRequest = r.request(), extra: Partial<TakeContent> = {}):
  Promise<CaptureRecord> {
  const started = await startTake(r, request);
  return finishTake(r, contentOf(started, extra));
}

function check(record: CaptureRecord, name: CheckName): RecordCheck {
  const found = record.checks.find((c) => c.name === name);
  if (found === undefined) throw new Error(`the record lists no check ${name}`);
  return found;
}

function expectCompleted(record: CaptureRecord): void {
  expect(record.failures).toEqual([]);
  expect(record.outcome).toBe('completed');
  expect(record.category).toBeNull();
  expect(record.checks.every((c) => c.pass)).toBe(true);
}

/** The record names `category` and lists the failing check that carries it. */
function expectFailed(record: CaptureRecord, category: FailureCategory, checkName: CheckName): void {
  expect(record.outcome).toBe('failed');
  expect(record.category).toBe(category);
  expect(record.failures.map((f) => [f.check, f.category])).toContainEqual([checkName, category]);
  const listed = check(record, checkName);
  expect(listed.pass).toBe(false);
  expect(listed.category).toBe(category);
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

// ---- SC-001 ------------------------------------------------------------------------------------------------------------

describe('verification 1: the recorder started (FR-040)', () => {
  it('passes with the first frame recorded', async () => {
    const r = await rig();
    const record = await fullTake(r);
    expectCompleted(record);
    expect(check(record, 'started').measured).toEqual({ startDelayMs: FIRST_REPORT_MS });
  });

  it('no first frame within startTimeoutMs fails recorder_start_timeout', async () => {
    const r = await rig({ recorder: { zeroFrameReports: 1_000_000 } });
    const record = await startFails(r, r.request({ startTimeoutMs: 2000 }));
    expectFailed(record, 'recorder_start_timeout', 'started');
    expect(record.recorder.frames).toBe(0);
  });
});

describe('verification 2: the source shows both slates (FR-041)', () => {
  it('passes', async () => {
    const r = await rig();
    const record = await fullTake(r);
    expectCompleted(record);
    expect(check(record, 'source').pass).toBe(true);
    expect(record.slates.preRoll?.consecutiveFrames).toBe(30);
    expect(record.slates.postRoll?.consecutiveFrames).toBeGreaterThanOrEqual(28);
  });

  it('passes with the pre-roll slate\'s first frame exactly at the bound', async () => {
    const r = await rig({ video: { preFirstAtMs: 2000 } });
    const record = await fullTake(r);
    expectCompleted(record);
    const measured = check(record, 'source').measured as { preFirstMs: number };
    expect(measured.preFirstMs).toBeCloseTo(2000, 9);
    expect(check(record, 'source').bar).toEqual({ minConsecutive: 28, firstWithinMs: 2000 });
  });

  it('a foreign token fails slate_not_found', async () => {
    const r = await rig({ video: { preToken: 0x0badf00d } });
    expectFailed(await fullTake(r), 'slate_not_found', 'source');
  });

  it('a missing post-roll slate fails slate_not_found', async () => {
    const r = await rig({ video: { postSlate: false } });
    const record = await fullTake(r);
    expectFailed(record, 'slate_not_found', 'source');
    expect(check(record, 'source').message).toContain('post-roll');
  });

  it('the pre-roll slate\'s first frame one frame period past the bound fails slate_late', async () => {
    const r = await rig({ video: { preFirstAtMs: 2000 + 1000 / FPS } });
    expectFailed(await fullTake(r), 'slate_late', 'source');
  });

  it('a uniform editor between the slates fails content_uniform', async () => {
    const r = await rig({ video: { uniformBetween: true } });
    expectFailed(await fullTake(r), 'content_uniform', 'source');
  });
});

describe('verification 3: the host WAV (FR-042)', () => {
  it('passes with audible intervals', async () => {
    const r = await rig();
    const started = await startTake(r);
    const s = started.contentStartSample;
    const record = await finishTake(r, contentOf(started, {
      audibleIntervals: [{ startSample: s + RATE, endSample: s + 3 * RATE }],
    }));
    expectCompleted(record);
    expect(check(record, 'audio').measured).toMatchObject({ finite: true, quietWindows: 0 });
    expect(record.audio?.channels).toBe(2);
  });

  it('a truncated WAV fails audio_invalid', async () => {
    const r = await rig({
      wav: (file, frames) => {
        writeTruncatedFloatWav(file, { sampleRate: RATE, frames, channels: [sine(-20), sine(-20)] }, frames - 4800);
      },
    });
    const record = await fullTake(r);
    expectFailed(record, 'audio_invalid', 'audio');
  });

  it('one 50 ms window at -61 dBFS inside an audible interval fails audio_invalid', async () => {
    let start = 0;
    const quiet = (): ChannelGenerator => {
      const from = start + RATE + 4 * 2400;
      return piecewise([{ until: from, gen: sine(-20) }, { until: from + 2400, gen: sine(-61) }, { until: Infinity,
        gen: sine(-20) }]);
    };
    const r = await rig({
      wav: (file, frames) => {
        writeFloatWav(file, { sampleRate: RATE, frames, channels: [quiet(), quiet()] });
      },
    });
    const started = await startTake(r);
    start = started.contentStartSample;
    const record = await finishTake(r, contentOf(started, {
      audibleIntervals: [{ startSample: start + RATE, endSample: start + 3 * RATE }],
    }));
    expectFailed(record, 'audio_invalid', 'audio');
    expect(check(record, 'audio').measured).toMatchObject({ quietWindows: 1 });
  });
});

describe('verification 4: the recorder completed (FR-043)', () => {
  it('passes', async () => {
    const r = await rig();
    const record = await fullTake(r);
    expectCompleted(record);
    expect(check(record, 'completed').measured).toEqual({ exitCode: 0, progressEnded: true, killed: false,
      hostOutcome: null });
  });

  it('FFmpeg exiting 1 before q fails recorder_exited', async () => {
    const r = await rig({ recorder: { exitAtMs: 3000, exitCode: 1 } });
    const record = await fullTake(r);
    expectFailed(record, 'recorder_exited', 'recording');
    expect(record.recorder.exitCode).toBe(1);
  });
});

describe('verification 5: the output is readable (FR-044)', () => {
  it('passes', async () => {
    const r = await rig();
    const record = await fullTake(r);
    expectCompleted(record);
    expect(check(record, 'readable').measured).toMatchObject({ codec: 'h264', pixFmt: 'yuv444p', width: 128,
      height: 80, frameRate: '60/1', dropRatio: 0 });
  });

  it('ffprobe failing fails output_unreadable', async () => {
    const r = await rig({ facts: 'fail' });
    expectFailed(await fullTake(r), 'output_unreadable', 'readable');
  });

  it('a size other than videoSize fails output_unreadable', async () => {
    const r = await rig({ facts: { width: 130 } });
    const record = await fullTake(r);
    expectFailed(record, 'output_unreadable', 'readable');
    expect(check(record, 'readable').message).toContain('size 130 x 80');
  });

  it('a dropped-frame ratio of 0.2 % fails frames_dropped', async () => {
    const r = await rig({ recorder: { dropFrames: () => 1 } });
    const record = await fullTake(r);
    expectFailed(record, 'frames_dropped', 'readable');
    const { dropRatio } = check(record, 'readable').measured as { dropRatio: number };
    expect(dropRatio).toBeGreaterThan(0.0015);
    expect(dropRatio).toBeLessThan(0.0025);
  });
});

describe('verification 6: the duration is plausible (FR-045)', () => {
  it('passes', async () => {
    const r = await rig();
    const record = await fullTake(r);
    expectCompleted(record);
    const { frames, lo, hi } = check(record, 'duration').measured as { frames: number; lo: number; hi: number };
    expect(frames).toBeGreaterThanOrEqual(lo);
    expect(frames).toBeLessThanOrEqual(hi);
  });

  it('a frame count 1 % below the lower bound fails duration_implausible', async () => {
    // The controller's clock runs 1/(0.995 x 0.99) as fast as the recorder's 60 fps: the recorded span reads 1.5 %
    // longer, so the frames the recorder counted fall 1 % below FR-045's lower bound (and agree with every other count).
    const k = 1 / (0.995 * 0.99);
    const r = await rig({ clock: { ...fakeClock, now: () => performance.now() * k } });
    const record = await fullTake(r);
    expectFailed(record, 'duration_implausible', 'duration');
    const { frames, lo } = check(record, 'duration').measured as { frames: number; lo: number };
    expect(frames / lo).toBeGreaterThan(0.98);
    expect(frames / lo).toBeLessThan(0.995);
    expect(check(record, 'readable').pass).toBe(true);
  });
});

// ---- FR-037 and FR-053 -------------------------------------------------------------------------------------------------

describe('frame counts and the category order', () => {
  it('a decode one frame short of the timestamps fails output_unreadable (FR-037)', async () => {
    const r = await rig({ withholdLast: true });
    const record = await fullTake(r);
    expectFailed(record, 'output_unreadable', 'readable');
    expect(check(record, 'readable').message).toContain('frame counts differ');
  });

  it('two failing checks are both listed and the category is the earlier one (FR-053)', async () => {
    const r = await rig({
      video: { postShiftFrames: 2 },
      wav: (file, frames) => {
        writeFloatWav(file, { sampleRate: RATE, frames, channels: [withSampleAt(sine(-20), 1000, Number.NaN),
          sine(-20)] });
      },
    });
    const record = await fullTake(r);
    expect(record.failures.map((f) => [f.check, f.category])).toEqual([['audio', 'audio_invalid'],
      ['latency', 'latency_drift']]);
    expect(record.category).toBe('audio_invalid');
    expect(record.outcome).toBe('failed');
  });
});
