// Generated recordings for the real-FFmpeg cases and lane T15 (specs/krate-demo-phase15/tasks.md T017; plan section
// 7.1; spec "Real FFmpeg"): a video as the recorder writes it and the host's float WAV beside it. Every frame outside
// the slates carries its own number and five known colours, so read-back.ts can tell which source frame a finished
// video shows and whether its colours are right.
//
// Never import `vitest` here, nor a helper that does: lane T15 uses this file in plain Node.

import { existsSync } from 'node:fs';
import * as path from 'node:path';

import type { SegmentRecording, Size } from '../../src/assembly/index.ts';
import { encoderArgs, locateTools } from '../../src/capture/ffmpeg-recorder.ts';
import { productionSeams } from '../../src/capture/seams.ts';
import { renderSlateBgra } from '../../src/capture/slate.ts';
import { silence, sine, withSampleAt, writeFloatWav } from '../helpers/capture-wav.ts';
import type { ChannelGenerator } from '../helpers/capture-wav.ts';

export interface RealTools { readonly ffmpeg: string; readonly ffprobe: string }

/** The installed FFmpeg; throws `locateTools`' install hint when there is none. */
export function realTools(): RealTools {
  const located = locateTools({ ...process.env }, existsSync);
  if ('missing' in located) throw new Error(located.missing);
  return located;
}

/** Pre-roll offsets like those of real takes (-112.9 to -211.8 ms); none is a whole number of frames at 30 or 60 fps. */
export const LATENCIES_MS = [-198.19, -112.85, -156.4] as const;

// ---- The picture ----------------------------------------------------------------------------------------------------

/** A part of the picture, as shares of its width and height, so it is found again at any size. */
export interface Area { readonly x: number; readonly y: number; readonly width: number; readonly height: number }
export type Rgb = readonly [number, number, number];

/**
 * The grey of a 0 and of a 1 in the frame number. Both are far from a slate's black and white and from the
 * compositor's background, so read-back.ts can say that a picture carries no number.
 */
export const DARK = 96;
export const LIGHT = 208;

/** The frame number's bits, the highest first. */
export const NUMBER_BLOCKS: readonly Area[] =
  Array.from({ length: 10 }, (_, i) => ({ x: 0.05 + 0.09 * i, y: 0.08, width: 0.09, height: 0.22 }));

export const COLOUR_AREAS: readonly (Area & { readonly name: string; readonly rgb: Rgb })[] = ([
  ['red', [220, 40, 40]], ['green', [40, 200, 60]], ['blue', [50, 80, 220]], ['cyan', [40, 200, 210]],
  ['grey', [128, 128, 128]],
] as const).map(([name, rgb], i) => ({ name, rgb, x: 0.05 + 0.18 * i, y: 0.36, width: 0.18, height: 0.26 }));

const PICTURE_COLOUR: Rgb = [52, 58, 68];
const CURVE_COLOUR: Rgb = [230, 170, 60];
/** Moving curves, so that a recording is not cheaper to encode than a real one (lane T15). */
const CURVES: Area = { x: 0.05, y: 0.68, width: 0.9, height: 0.26 };
const CURVE_COUNT = 3;

/** One BGRA pixel as a little-endian 32-bit word. */
function pixel([r, g, b]: Rgb): number {
  return ((0xff << 24) | (r << 16) | (g << 8) | b) >>> 0;
}

function paint(words: Uint32Array, size: Size, area: Area, colour: Rgb): void {
  const x0 = Math.round(area.x * size.width);
  const x1 = Math.round((area.x + area.width) * size.width);
  const y1 = Math.round((area.y + area.height) * size.height);
  for (let y = Math.round(area.y * size.height); y < y1; y += 1) {
    words.fill(pixel(colour), y * size.width + x0, y * size.width + x1);
  }
}

/** The picture without number and curves. */
function basePicture(size: Size): Uint32Array {
  const words = new Uint32Array(size.width * size.height).fill(pixel(PICTURE_COLOUR));
  for (const area of COLOUR_AREAS) paint(words, size, area, area.rgb);
  return words;
}

function numberedFrame(base: Uint32Array, size: Size, frame: number): Uint8Array {
  const words = Uint32Array.from(base);
  NUMBER_BLOCKS.forEach((block, i) => {
    const grey = ((frame >> (NUMBER_BLOCKS.length - 1 - i)) & 1) === 1 ? LIGHT : DARK;
    paint(words, size, block, [grey, grey, grey]);
  });
  const middle = (CURVES.y + CURVES.height / 2) * size.height;
  const reach = (CURVES.height / 2) * size.height - 3;
  for (let x = Math.round(CURVES.x * size.width); x < Math.round((CURVES.x + CURVES.width) * size.width); x += 1) {
    for (let c = 1; c <= CURVE_COUNT; c += 1) {
      const y = Math.round(middle + reach * Math.sin(2 * Math.PI * ((c * 2 * x) / size.width + (c * frame) / 97)));
      for (let k = -1; k <= 1; k += 1) words[(y + k) * size.width + x] = pixel(CURVE_COLOUR);
    }
  }
  return new Uint8Array(words.buffer);
}

/** Encodes BGRA frames with the recorder's own arguments (`encoderArgs`): lossless H.264, 4:4:4, BT.601. */
export async function encodeVideo(tools: RealTools, file: string, size: Size, frameRate: number,
  frames: Iterable<Uint8Array>): Promise<void> {
  const child = productionSeams.launchRecorder(tools.ffmpeg, ['-hide_banner', '-v', 'error', '-f', 'rawvideo',
    '-pix_fmt', 'bgra', '-s', `${String(size.width)}x${String(size.height)}`, '-r', String(frameRate), '-i', 'pipe:0',
    ...encoderArgs(file)], { ...process.env });
  let stderr = '';
  child.stderr.setEncoding('utf8');
  child.stderr.on('data', (text: string) => {
    stderr = (stderr + text).slice(-4096);
  });
  child.stdout.resume();
  const exited = new Promise<number | null>((resolve) => {
    child.once('exit', resolve);
  });
  // An FFmpeg that ends early closes its stdin: the exit code is the failure, not the EPIPE.
  child.stdin.on('error', () => undefined);
  try {
    for (const frame of frames) {
      if (child.stdin.destroyed) break;
      if (!child.stdin.write(frame)) {
        await Promise.race([new Promise<void>((resolve) => child.stdin.once('drain', resolve)), exited]);
      }
    }
    child.stdin.end();
    const code = await exited;
    if (code !== 0) throw new Error(`encoding ${file} failed (exit status ${String(code)}): ${stderr.trim()}`);
  } finally {
    child.kill(); // nothing when it has ended
  }
}

// ---- The recording --------------------------------------------------------------------------------------------------

/** `toFrame` is not included. */
export interface FrameRange { readonly fromFrame: number; readonly toFrame: number }

export interface RecordingSpec {
  readonly contentMs: number;
  /** The wanted pre-roll offset, met to within one sample. */
  readonly preRollOffsetMs: number;
  /** The slates' token (default 0x5eed1234). */
  readonly token?: number;
  /** Default 960 x 600. */
  readonly videoSize?: Size;
  /** Default 60. */
  readonly frameRate?: number;
  /** Default 48000. */
  readonly sampleRate?: number;
  /** Default 2; every channel carries the same signal. */
  readonly channels?: number;
  /** One-sample clicks of level 0.9 at these samples of the content, in the recording's own rate. */
  readonly clicks?: readonly number[];
  /** A sine through the whole file (default: silence). */
  readonly tone?: { readonly frequencyHz: number; readonly rmsDbfs: number };
}

/** The facts of a `SegmentRecording`, with absolute paths in place of the project's files. */
export interface GeneratedRecording extends Omit<SegmentRecording, 'video' | 'audio'> {
  readonly video: string;
  readonly audio: string;
  /** How many frames the video has. */
  readonly frames: number;
  readonly contentFrames: FrameRange;
  /** The pre-roll and the post-roll slate. */
  readonly slates: readonly [FrameRange, FrameRange];
}

const CLICK_LEVEL = 0.9;
/** Ordinary picture before the first slate and after the last one. */
const EDGE_FRAMES = 10;
const SLATE_FRAMES = 20;
/**
 * Between a slate and the content. Shorter than every latency of `LATENCIES_MS`, so that a render without the latency
 * correction shows a slate, and no whole number of frames, so that the content does not start on one.
 */
const SETTLE_MS = 105;

/**
 * Writes `<name>.mkv` and `<name>.wav` into `dir`: picture, slate, content, slate, picture. Sample and video times
 * follow src/capture/verify.ts:242-255: a sample's video time is its own time plus `preRollOffsetMs`, which is the first
 * slate frame's time minus the time of the sample at which that slate was drawn.
 */
export async function writeRecording(tools: RealTools, dir: string, name: string, spec: RecordingSpec):
Promise<GeneratedRecording> {
  const videoSize = spec.videoSize ?? { width: 960, height: 600 };
  const frameRate = spec.frameRate ?? 60;
  const sampleRate = spec.sampleRate ?? 48_000;
  const channels = spec.channels ?? 2;
  const token = spec.token ?? 0x5eed1234;
  const samplesOf = (ms: number): number => Math.round((ms * sampleRate) / 1000);
  const msOfFrame = (frame: number): number => (frame * 1000) / frameRate;

  const pre: FrameRange = { fromFrame: EDGE_FRAMES, toFrame: EDGE_FRAMES + SLATE_FRAMES };
  const drawnSample = samplesOf(msOfFrame(pre.fromFrame) - spec.preRollOffsetMs);
  const preRollOffsetMs = msOfFrame(pre.fromFrame) - (drawnSample * 1000) / sampleRate;

  const startSample = drawnSample + samplesOf(msOfFrame(SLATE_FRAMES) + SETTLE_MS);
  const content = { startSample, endSample: startSample + samplesOf(spec.contentMs) };
  const frameOf = (sample: number): number => (((sample * 1000) / sampleRate + preRollOffsetMs) * frameRate) / 1000;
  const contentFrames: FrameRange = { fromFrame: Math.round(frameOf(content.startSample)),
    toFrame: Math.round(frameOf(content.endSample)) };

  const postFrom = Math.ceil(frameOf(content.endSample + samplesOf(SETTLE_MS)));
  const post: FrameRange = { fromFrame: postFrom, toFrame: postFrom + SLATE_FRAMES };
  const frames = post.toFrame + EDGE_FRAMES;
  if (frames > 2 ** NUMBER_BLOCKS.length) {
    throw new RangeError(`${name}: ${String(frames)} frames do not fit the frame number's `
      + `${String(NUMBER_BLOCKS.length)} bits`);
  }

  const video = path.join(dir, `${name}.mkv`);
  await encodeVideo(tools, video, videoSize, frameRate, (function* () {
    const base = basePicture(videoSize);
    const slate = renderSlateBgra(token, videoSize.width, videoSize.height);
    for (let i = 0; i < frames; i += 1) {
      const covered = [pre, post].some((s) => i >= s.fromFrame && i < s.toFrame);
      yield covered ? slate : numberedFrame(base, videoSize, i);
    }
  })());

  const audio = path.join(dir, `${name}.wav`);
  const base: ChannelGenerator = spec.tone === undefined ? silence : sine(spec.tone.rmsDbfs, spec.tone.frequencyHz);
  const signal = (spec.clicks ?? []).reduce<ChannelGenerator>(
    (gen, click) => withSampleAt(gen, startSample + click, CLICK_LEVEL), base);
  writeFloatWav(audio, { sampleRate, frames: samplesOf(msOfFrame(frames) - preRollOffsetMs),
    channels: Array.from({ length: channels }, () => signal) });

  return { video, audio, videoSize, frameRate, sampleRate, channels, content, preRollOffsetMs, frames, contentFrames,
    slates: [pre, post] };
}
