// Reads a video or an audio file back with the real FFmpeg and measures it (specs/krate-demo-phase15/tasks.md T017; plan
// section 7.1): frame numbers, colours, slates, drawn pixels, clicks and tones. It uses nothing of src/assembly/ but
// types, so it is an independent judge of a render. Video is decoded as a stream, one frame at a time.
//
// `picture` is always the place of the whole recorded picture in the frame; left out, it is the whole frame.

import type { Placement, Size } from '../../src/assembly/index.ts';
import { framesFromStream, productionSeams } from '../../src/capture/seams.ts';
import { findSlate } from '../../src/capture/slate.ts';
import type { SlateHit } from '../../src/capture/slate.ts';
import { SILENCE_DBFS } from '../../src/capture/wav.ts';
import type { WavData } from '../../src/capture/wav.ts';
import { COLOUR_AREAS, DARK, LIGHT, NUMBER_BLOCKS } from './media.ts';
import type { Area, RealTools } from './media.ts';

// ---- Decoding -------------------------------------------------------------------------------------------------------

/** One decoded frame: its luma, one byte per pixel, limited range. */
export interface LumaFrame extends Size { readonly y: Uint8Array }
/** The same with both chroma planes at the full size. */
export interface YuvFrame extends LumaFrame { readonly u: Uint8Array; readonly v: Uint8Array }

/** The first stream of the kind, with the entries asked for. */
async function probeStream(tools: RealTools, file: string, kind: 'v' | 'a', entries: string):
Promise<Readonly<Record<string, unknown>>> {
  const result = await productionSeams.runTool(tools.ffprobe, ['-v', 'error', '-select_streams', `${kind}:0`,
    '-show_entries', `stream=${entries}`, '-of', 'json', file], { env: { ...process.env }, timeoutMs: 60_000 });
  if (result.status !== 0) throw new Error(`ffprobe of ${file} failed: ${result.error ?? result.stderr}`);
  const stream = (JSON.parse(result.stdout) as { streams?: Readonly<Record<string, unknown>>[] }).streams?.[0];
  if (stream === undefined) throw new Error(`${file} has no ${kind === 'v' ? 'video' : 'audio'} stream`);
  return stream;
}

/** FFmpeg's raw output, in whole frames of `frameBytes` or as it comes; the process never outlives its reader. */
async function* decode(tools: RealTools, file: string, output: readonly string[], frameBytes?: number):
AsyncGenerator<Uint8Array> {
  const child = productionSeams.launchRecorder(tools.ffmpeg,
    ['-nostdin', '-v', 'error', '-i', file, ...output, 'pipe:1'], { ...process.env });
  let stderr = '';
  child.stderr.setEncoding('utf8');
  child.stderr.on('data', (text: string) => {
    stderr = (stderr + text).slice(-4096);
  });
  const exited = new Promise<number | null>((resolve) => {
    child.once('exit', resolve);
  });
  try {
    yield* frameBytes === undefined ? (child.stdout as AsyncIterable<Uint8Array>)
      : framesFromStream(child.stdout, { width: frameBytes, height: 1 });
    const code = await exited;
    if (code !== 0) throw new Error(`decoding ${file} failed (exit status ${String(code)}): ${stderr.trim()}`);
  } finally {
    child.kill(); // nothing when it has ended
  }
}

async function videoSize(tools: RealTools, file: string): Promise<Size> {
  const stream = await probeStream(tools, file, 'v', 'width,height');
  return { width: Number(stream['width']), height: Number(stream['height']) };
}

/** Every frame's luma, in order, none dropped or repeated. */
export async function* lumaFrames(tools: RealTools, file: string): AsyncGenerator<LumaFrame> {
  const size = await videoSize(tools, file);
  for await (const y of decode(tools, file, ['-map', '0:v:0', '-fps_mode', 'passthrough', '-vf', 'extractplanes=y',
    '-f', 'rawvideo', '-pix_fmt', 'gray'], size.width * size.height)) {
    yield { ...size, y };
  }
}

/** Every frame with its chroma; the code values are the file's own, no matrix or range is converted. */
export async function* yuvFrames(tools: RealTools, file: string): AsyncGenerator<YuvFrame> {
  const size = await videoSize(tools, file);
  const area = size.width * size.height;
  for await (const planes of decode(tools, file, ['-map', '0:v:0', '-fps_mode', 'passthrough', '-f', 'rawvideo',
    '-pix_fmt', 'yuv444p'], 3 * area)) {
    yield { ...size, y: planes.subarray(0, area), u: planes.subarray(area, 2 * area), v: planes.subarray(2 * area) };
  }
}

/** The first audio stream at its own rate and channel count. */
export async function decodeAudio(tools: RealTools, file: string): Promise<WavData> {
  const stream = await probeStream(tools, file, 'a', 'sample_rate,channels');
  const sampleRate = Number(stream['sample_rate']);
  const channels = Number(stream['channels']);
  const chunks: Uint8Array[] = [];
  for await (const chunk of decode(tools, file, ['-map', '0:a:0', '-c:a', 'pcm_f32le', '-f', 'f32le'])) chunks.push(chunk);
  // Copied into a buffer of its own, so that the samples are aligned.
  const samples = new Float32Array(Uint8Array.from(Buffer.concat(chunks)).buffer);
  return { sampleRate, channels, frames: samples.length / channels, samples };
}

// ---- The recorded picture -------------------------------------------------------------------------------------------

function wholeFrame(frame: Size): Placement {
  return { x: 0, y: 0, width: frame.width, height: frame.height };
}

/** The mean of a plane over the middle half of an area in both directions, clear of its scaled edges. */
function areaMean(plane: Uint8Array, stride: number, picture: Placement, area: Area): number {
  const x0 = Math.ceil(picture.x + picture.width * (area.x + area.width / 4));
  const x1 = Math.floor(picture.x + picture.width * (area.x + (3 * area.width) / 4));
  const y0 = Math.ceil(picture.y + picture.height * (area.y + area.height / 4));
  const y1 = Math.floor(picture.y + picture.height * (area.y + (3 * area.height) / 4));
  let sum = 0;
  for (let y = y0; y < y1; y += 1) {
    for (let i = y * stride + x0; i < y * stride + x1; i += 1) sum += plane[i] ?? 0;
  }
  return sum / ((x1 - x0) * (y1 - y0));
}

const lumaOfGrey = (grey: number): number => 16 + (219 * grey) / 255;
/** Half the way from `LIGHT` to a slate's white and less than half the way to its other neighbours. */
const NUMBER_TOLERANCE = 20;

/** The frame number the picture carries, or null when a block is neither dark nor light (a slate, a card). */
export function readFrameNumber(frame: LumaFrame, picture: Placement = wholeFrame(frame)): number | null {
  let number = 0;
  for (const block of NUMBER_BLOCKS) {
    const mean = areaMean(frame.y, frame.width, picture, block);
    if (Math.abs(mean - lumaOfGrey(LIGHT)) <= NUMBER_TOLERANCE) number = 2 * number + 1;
    else if (Math.abs(mean - lumaOfGrey(DARK)) <= NUMBER_TOLERANCE) number = 2 * number;
    else return null;
  }
  return number;
}

export type Matrix = 'bt601' | 'bt709';
const LUMA_WEIGHTS: Readonly<Record<Matrix, { readonly r: number; readonly b: number }>> = {
  bt601: { r: 0.299, b: 0.114 }, // ITU-R BT.601: a recording
  bt709: { r: 0.2126, b: 0.0722 }, // ITU-R BT.709: a finished video
};

/** The mean colour of each of `COLOUR_AREAS`, 0 to 255, read with the matrix the file was written with. */
export function readColours(frame: YuvFrame, matrix: Matrix, picture: Placement = wholeFrame(frame)):
readonly { readonly name: string; readonly rgb: readonly [number, number, number] }[] {
  const k = LUMA_WEIGHTS[matrix];
  return COLOUR_AREAS.map((area) => {
    const y = ((areaMean(frame.y, frame.width, picture, area) - 16) * 255) / 219;
    const cb = ((areaMean(frame.u, frame.width, picture, area) - 128) * 255) / 224;
    const cr = ((areaMean(frame.v, frame.width, picture, area) - 128) * 255) / 224;
    const r = y + 2 * (1 - k.r) * cr;
    const b = y + 2 * (1 - k.b) * cb;
    return { name: area.name, rgb: [r, (y - k.r * r - k.b * b) / (1 - k.r - k.b), b] as const };
  });
}

/** The spec's slate check: `findSlate` in mode `locate` on the frame cropped to the picture. */
export function slateIn(frame: LumaFrame, picture: Placement = wholeFrame(frame)): SlateHit {
  const { x, y, width, height } = picture;
  const crop = new Uint8Array(width * height);
  for (let row = 0; row < height; row += 1) {
    const from = (y + row) * frame.width + x;
    crop.set(frame.y.subarray(from, from + width), row * width);
  }
  return findSlate(crop, width, height, 'locate');
}

// ---- Drawn pixels ---------------------------------------------------------------------------------------------------

/** The luma of the compositor's background `#141414` (plan section 1.1). */
const BACKGROUND_LUMA = 33;
/** R6: a pixel further than this from the background differs from it. */
const BACKGROUND_LIMIT = 8;

/** The pixels of `rect` that differ from the background, and the smallest rectangle of the frame around them. */
export function changedPixels(frame: LumaFrame, rect: Placement):
{ readonly count: number; readonly box: Placement | null } {
  let count = 0;
  let left = frame.width;
  let right = -1;
  let top = frame.height;
  let bottom = -1;
  for (let y = rect.y; y < rect.y + rect.height; y += 1) {
    for (let x = rect.x; x < rect.x + rect.width; x += 1) {
      if (Math.abs((frame.y[y * frame.width + x] ?? 0) - BACKGROUND_LUMA) <= BACKGROUND_LIMIT) continue;
      count += 1;
      left = Math.min(left, x);
      right = Math.max(right, x);
      top = Math.min(top, y);
      bottom = Math.max(bottom, y);
    }
  }
  return { count, box: count === 0 ? null : { x: left, y: top, width: right - left + 1, height: bottom - top + 1 } };
}

// ---- Sound ----------------------------------------------------------------------------------------------------------

/** A click stands out: this many times the RMS of the range it is in, and no quieter than -40 dBFS. */
const CLICK_CREST = 3;
const CLICK_MIN_LEVEL = 0.01;

function checkRange(audio: WavData, from: number, to: number): void {
  if (!Number.isInteger(from) || !Number.isInteger(to) || from < 0 || to <= from || to > audio.frames) {
    throw new RangeError(`[${String(from)}, ${String(to)}) is no range of ${String(audio.frames)} samples`);
  }
}

/** The sample of the loudest value in `[from, to)` over all channels, or null when nothing stands out there. */
export function clickSample(audio: WavData, from: number, to: number): number | null {
  checkRange(audio, from, to);
  let peak = 0;
  let at = from;
  let squares = 0;
  for (let i = from * audio.channels; i < to * audio.channels; i += 1) {
    const level = Math.abs(audio.samples[i] ?? 0);
    squares += level * level;
    if (level > peak) {
      peak = level;
      at = Math.floor(i / audio.channels);
    }
  }
  const rms = Math.sqrt(squares / ((to - from) * audio.channels));
  return peak >= CLICK_MIN_LEVEL && peak >= CLICK_CREST * rms ? at : null;
}

export interface Tone { readonly frequencyHz: number; readonly rmsDbfs: number }

/** How far from `nearHz` a tone is looked for. */
const TONE_SEARCH_HZ = 5;

/**
 * The strongest single frequency within 5 Hz of `nearHz` in `[from, to)` of one channel, and the RMS level of a sine of
 * that strength. A Hann window keeps other sounds out, so its level is the tone's own and not the mix's.
 */
export function readTone(audio: WavData, from: number, to: number, channel: number, nearHz: number): Tone {
  checkRange(audio, from, to);
  const length = to - from;
  const windowed = new Float64Array(length);
  for (let n = 0; n < length; n += 1) {
    windowed[n] = (audio.samples[(from + n) * audio.channels + channel] ?? 0)
      * (0.5 - 0.5 * Math.cos((2 * Math.PI * n) / length));
  }
  // The window's sum is length / 2, and a sine of amplitude A gives A * sum / 2.
  const amplitudeAt = (hz: number): number => {
    const step = (2 * Math.PI * hz) / audio.sampleRate;
    const [stepRe, stepIm] = [Math.cos(step), Math.sin(step)];
    let [turnRe, turnIm, re, im] = [1, 0, 0, 0];
    for (const x of windowed) {
      re += x * turnRe;
      im += x * turnIm;
      [turnRe, turnIm] = [turnRe * stepRe - turnIm * stepIm, turnRe * stepIm + turnIm * stepRe];
    }
    return (4 * Math.hypot(re, im)) / length;
  };

  // The window's main lobe is four of these wide, so the best grid point lies on the lobe of the strongest tone.
  const grid = audio.sampleRate / length / 2;
  let best = nearHz;
  let strongest = -1;
  for (let k = -Math.ceil(TONE_SEARCH_HZ / grid); k <= Math.ceil(TONE_SEARCH_HZ / grid); k += 1) {
    const amplitude = amplitudeAt(nearHz + k * grid);
    if (amplitude > strongest) [best, strongest] = [nearHz + k * grid, amplitude];
  }
  let [low, high] = [best - grid, best + grid];
  while (high - low > 0.001) {
    const third = (high - low) / 3;
    if (amplitudeAt(low + third) < amplitudeAt(high - third)) low += third;
    else high -= third;
  }
  const frequencyHz = (low + high) / 2;
  const rmsDbfs = 20 * Math.log10(amplitudeAt(frequencyHz) / Math.SQRT2);
  return { frequencyHz, rmsDbfs: Math.max(SILENCE_DBFS, rmsDbfs) };
}
