// The capture rig: the real capture controller over the in-memory fake host, the fake recorder and the fake capture
// tools, on vitest fake timers (specs/krate-demo-phase10/plan.md PD8, tasks.md T020). Moved unchanged from
// tests/unit/capture-takes.test.ts:41-375 (Phase 9 T040); `rig(root, o?)` takes the caller's temp root. A test file
// that uses it calls `useRigTimers()` in its beforeEach and `releaseRig()` in its afterEach, and asserts on what
// `releaseRig()` returns.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { expect, vi } from 'vitest';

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
import { buildSequence } from './capture-frames.ts';
import type { FrameKind } from './capture-frames.ts';
import { sine, writeFloatWav } from './capture-wav.ts';
import { fakeFrameSource, fakeMediaProbe, fakeToolRunner } from './fake-capture-tools.ts';
import type { ToolScript } from './fake-capture-tools.ts';
import { FakeHostCore } from './fake-host-core.ts';
import type { FakeHostOptions } from './fake-host-core.ts';
import { fakeLauncher } from './fake-host-process.ts';
import { fakeRecorderLauncher } from './fake-recorder.ts';
import type { FakeRecorderScript } from './fake-recorder.ts';
import { stubVst3Roots } from './vst3-stubs.ts';

// ---- The harness -------------------------------------------------------------------------------------------------------

export const TITLE = 'Krate Demo capture take';
export const TOKEN = 0x5eed1234;
export const RATE = 48000;
export const BLOCK = 256;
export const FPS = 60;
/** The fake recorder's first report (frame 1) after spawn, and its cadence: 3 frames per 50 ms is 60 fps. */
export const FIRST_REPORT_MS = 50;
/** Video lags the recorder's report clock by this much (an encoder pipeline), so a slate's frames end before the last
 *  reported frame. */
export const LAG_MS = 50;
/** Six seconds of content keep the counted frames inside FR-045's ±0.5 % at 3-frame report steps. */
export const CONTENT_SAMPLES = 6 * RATE;
export const CLIENT = { x: 8, y: 31, w: 128, h: 80 };

/** The fixture's gain parameter as `plugin.listParameters` reports it (fixture-plugin/src/fixture_ids.h:27). */
export const DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: 'dB', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false,
    isHidden: false, isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.0',
  },
];
export const MAP: ParameterIdMap = { entries: [{ semanticId: 'gain', vstId: 0 as VstParamId }] };

/** The faked `performance.now()` and timers, read at each call: the fake host's and the fake recorder's clock. */
export const fakeClock: Clock = {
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
export interface VideoSpec {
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

export interface RigOptions {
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

export interface Rig {
  readonly core: FakeHostCore;
  readonly adapter: HostAdapter;
  readonly controller: CaptureController;
  readonly recorders: ReturnType<typeof fakeRecorderLauncher>;
  readonly paths: TakeRequest['paths'];
  readonly slates: SlateDrawn[];
  request(configuration?: Partial<CaptureConfigurationInput>, process?: ProcessConfiguration): TakeRequest;
}

export interface Live {
  readonly fake: ReturnType<typeof fakeLauncher>;
  readonly recorders: ReturnType<typeof fakeRecorderLauncher>;
  hostExited: boolean;
}

let live: Live | undefined;

export async function flush(rounds = 3): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

export type Settled<T> = { ok: true; value: T } | { ok: false; error: unknown };

/** Runs `promise` to settlement, moving the fake clock 20 ms at a time; real time is only a 25 s safety limit. */
export async function drive<T>(promise: Promise<T>): Promise<Settled<T>> {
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

export async function value<T>(promise: Promise<T>): Promise<T> {
  const settled = await drive(promise);
  if (!settled.ok) throw settled.error;
  return settled.value;
}

export function defaultWav(file: string, frames: number): void {
  writeFloatWav(file, { sampleRate: RATE, frames, channels: [sine(-20), sine(-20)] });
}

export async function rig(root: string, o: RigOptions = {}): Promise<Rig> {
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

export async function startTake(r: Rig, request: TakeRequest = r.request()): Promise<TakeStarted> {
  return value(r.controller.start(request));
}

/** A start that fails: the record `CaptureTakeFailed` carries, checked against the file. */
export async function startFails(r: Rig, request: TakeRequest = r.request()): Promise<CaptureRecord> {
  const settled = await drive(r.controller.start(request));
  if (settled.ok) throw new Error('expected start to fail; it resolved');
  expect(settled.error).toBeInstanceOf(CaptureTakeFailed);
  const record = (settled.error as CaptureTakeFailed).record;
  expect(readCaptureRecord(r.paths.record)).toEqual(record);
  return record;
}

export function contentOf(started: TakeStarted, extra: Partial<TakeContent> = {}): TakeContent {
  return { contentEndSample: started.contentStartSample + CONTENT_SAMPLES, markers: [], audibleIntervals: [],
    visibleChanges: [], ...extra };
}

export async function finishTake(r: Rig, content: TakeContent): Promise<CaptureRecord> {
  const record = await value(r.controller.finish(content));
  expect(readCaptureRecord(r.paths.record)).toEqual(record);
  return record;
}

/** Start, then finish at once with six seconds of content (FR-021's on-time placement). */
export async function fullTake(r: Rig, request: TakeRequest = r.request(), extra: Partial<TakeContent> = {}):
  Promise<CaptureRecord> {
  const started = await startTake(r, request);
  return finishTake(r, contentOf(started, extra));
}

export function check(record: CaptureRecord, name: CheckName): RecordCheck {
  const found = record.checks.find((c) => c.name === name);
  if (found === undefined) throw new Error(`the record lists no check ${name}`);
  return found;
}

export function expectCompleted(record: CaptureRecord): void {
  expect(record.failures).toEqual([]);
  expect(record.outcome).toBe('completed');
  expect(record.category).toBeNull();
  expect(record.checks.every((c) => c.pass)).toBe(true);
}

/** The record names `category` and lists the failing check that carries it. */
export function expectFailed(record: CaptureRecord, category: FailureCategory, checkName: CheckName): void {
  expect(record.outcome).toBe('failed');
  expect(record.category).toBe(category);
  expect(record.failures.map((f) => [f.check, f.category])).toContainEqual([checkName, category]);
  const listed = check(record, checkName);
  expect(listed.pass).toBe(false);
  expect(listed.category).toBe(category);
}

/** The fake timers every take runs on (the capture-takes beforeEach). */
export function useRigTimers(): void {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
}

/** Kills the case's fake recorders and host, restores real timers, and returns what was left running before that, for
 *  the caller's afterEach to assert on. */
export async function releaseRig(): Promise<{ leftRecorders: number; state: Live | undefined }> {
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
  return { leftRecorders, state };
}
