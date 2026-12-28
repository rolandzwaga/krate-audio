// The host WAV's reader and analysis (specs/krate-demo-phase9/plan.md section 3.9; FR-042, FR-046): RIFF/WAVE, format
// tag 3, 32-bit float, interleaved, as `apps/krate-demo/host/src/wav_writer.h:1-3` writes it (layout:
// `host/src/wav_writer.cpp:1-10`; `fmt `, `fact`, `data`, the RIFF / fact / data sizes patched by finalize, left 0 by a
// killed host). The chunk walk follows the Phase 1 spike reader, `probes/analysis/wav.mjs:15-76`. The verification
// itself (categories `audio_invalid`, `audio_clipped`) is verify.ts's; this file measures.

import * as fs from 'node:fs';

import { FIXED_BARS } from './configuration.ts';
import type { ResolvedConfiguration } from './configuration.ts';
import type { SampleRange, TakeContent } from './types.ts';

const WAVE_FORMAT_IEEE_FLOAT = 3;

/**
 * The RMS level reported for digital silence (or no samples): a finite number, so the record stays JSON (a
 * `-Infinity` would serialise as `null`). Any RMS at or below it reads as this value.
 */
export const SILENCE_DBFS = -200;

export interface WavData {
  readonly sampleRate: number;
  readonly channels: number;
  readonly frames: number;
  /** Interleaved samples, `frames × channels` long. */
  readonly samples: Float32Array;
}

/** One 50 ms window (FR-042): `[startSample, endSample)`, its RMS over every channel's samples, and whether that RMS
 *  is above the configured floor (`audioFloorDbfs`, strictly above). */
export interface WavWindow {
  readonly startSample: number;
  readonly endSample: number;
  readonly rmsDbfs: number;
  readonly aboveFloor: boolean;
}

export interface WavAnalysis {
  readonly frames: number;
  readonly sampleRate: number;
  readonly channels: number;
  /** Every sample is finite (`Number.isFinite`). */
  readonly finite: boolean;
  readonly nonFiniteSamples: number;
  /** Absolute peak per channel, over the finite samples (FR-046 compares each with full scale). */
  readonly peak: readonly number[];
  /** Whole-file RMS over every finite sample of every channel, in dBFS (floored at `SILENCE_DBFS`). */
  readonly rmsDbfs: number;
  /** Frames per window: the fixed 50 ms bar at the file's rate, rounded. */
  readonly windowFrames: number;
  /** The floor the windows' `aboveFloor` was measured against (`audioFloorDbfs`). */
  readonly floorDbfs: number;
  /** Windows tiled from the content start, only those wholly inside the content and the file. */
  readonly contentWindows: readonly WavWindow[];
  /** Per audible interval, in the caller's order: windows tiled from its start, only those wholly inside it and the
   *  file. */
  readonly intervalWindows: readonly (readonly WavWindow[])[];
}

/** A float WAV read in parts, for one that may be too long to hold in memory. The caller closes it. */
export interface OpenWav extends Omit<WavData, 'samples'> {
  /** The interleaved samples of `frames` frames from `fromFrame` on, all inside the file. */
  read(fromFrame: number, frames: number): Promise<Float32Array>;
  close(): Promise<void>;
}

interface Refusal {
  readonly ok: false;
  readonly reason: string;
}

type Result<T> = { readonly ok: true; readonly wav: T } | Refusal;

function refuse(reason: string): Refusal {
  return { ok: false, reason };
}

function refuseUnread(path: string, error: unknown): Refusal {
  if (error instanceof Error && 'code' in error && error.code === 'ENOENT') return refuse(`missing: ${path}`);
  return refuse(`unreadable: ${path}: ${error instanceof Error ? error.message : String(error)}`);
}

/** Fills `target` from the byte `position` of the file on, as far as the file goes, and gives the number of bytes. */
async function fill(file: fs.promises.FileHandle, target: Uint8Array, position: number): Promise<number> {
  let filled = 0;
  while (filled < target.length) {
    const { bytesRead } = await file.read(target, filled, target.length - filled, position + filled);
    if (bytesRead === 0) break;
    filled += bytesRead;
  }
  return filled;
}

/** Anything but a readable float WAV is refused with its reason (`audio_invalid`). */
export async function readWav(path: string): Promise<Result<WavData>> {
  const opened = await openWav(path);
  if (!opened.ok) return opened;
  const { sampleRate, channels, frames } = opened.wav;
  try {
    return { ok: true, wav: { sampleRate, channels, frames, samples: await opened.wav.read(0, frames) } };
  } catch (error) {
    return refuseUnread(path, error);
  } finally {
    await opened.wav.close();
  }
}

/** Opens a float WAV and reads its header only; refuses what `readWav` refuses. */
export async function openWav(path: string): Promise<Result<OpenWav>> {
  let file: fs.promises.FileHandle | undefined;
  let result: Result<OpenWav>;
  try {
    file = await fs.promises.open(path);
    result = await readHeader(file, path);
  } catch (error) {
    result = refuseUnread(path, error);
  }
  if (!result.ok) await file?.close();
  return result;
}

async function readHeader(file: fs.promises.FileHandle, path: string): Promise<Result<OpenWav>> {
  const { size: fileSize } = await file.stat();
  /** Up to `length` bytes from `position` on; fewer at the end of the file. */
  const bytesAt = async (position: number, length: number): Promise<Buffer> => {
    const bytes = Buffer.alloc(length);
    return bytes.subarray(0, await fill(file, bytes, position));
  };

  const riff = await bytesAt(0, 12);
  if (riff.length < 12 || riff.toString('latin1', 0, 4) !== 'RIFF' || riff.toString('latin1', 8, 12) !== 'WAVE') {
    return refuse(`not a RIFF/WAVE file: ${path}`);
  }
  const riffSize = riff.readUInt32LE(4);

  let fmt: { formatTag: number; channels: number; sampleRate: number; blockAlign: number; bits: number } | undefined;
  let factFrames: number | undefined;
  let dataOffset = -1;
  let dataSize = 0;
  // Chunks are walked by the file's length, not the RIFF size, which a killed host leaves at 0.
  for (let off = 12; off + 8 <= fileSize; ) {
    const chunk = await bytesAt(off, 8 + 16); // its ID and size, and the 16 bytes of `fmt ` that are used
    const id = chunk.toString('latin1', 0, 4);
    const size = chunk.readUInt32LE(4);
    const body = chunk.subarray(8);
    if (id === 'fmt ') {
      if (size < 16 || body.length < 16) return refuse('fmt chunk too short');
      fmt = {
        formatTag: body.readUInt16LE(0),
        channels: body.readUInt16LE(2),
        sampleRate: body.readUInt32LE(4),
        blockAlign: body.readUInt16LE(12),
        bits: body.readUInt16LE(14),
      };
    } else if (id === 'fact') {
      if (size >= 4 && body.length >= 4) factFrames = body.readUInt32LE(0);
    } else if (id === 'data') {
      dataOffset = off + 8;
      dataSize = size;
      break; // the host writes `data` last
    }
    off += 8 + size + (size & 1);
  }

  if (fmt === undefined) return refuse('no fmt chunk');
  if (fmt.formatTag !== WAVE_FORMAT_IEEE_FLOAT) {
    return refuse(`format tag ${String(fmt.formatTag)} is not IEEE float (${String(WAVE_FORMAT_IEEE_FLOAT)})`);
  }
  if (fmt.bits !== 32) return refuse(`${String(fmt.bits)} bits per sample, expected 32-bit float`);
  if (fmt.channels < 1) return refuse('no channels');
  if (fmt.sampleRate < 1) return refuse('sample rate 0');
  if (fmt.blockAlign !== fmt.channels * 4) {
    return refuse(`block align ${String(fmt.blockAlign)} does not match ${String(fmt.channels)} channels of 32 bits`);
  }
  if (dataOffset < 0) return refuse('no data chunk');
  const available = fileSize - dataOffset;
  if (riffSize === 0 || (dataSize === 0 && available > 0)) {
    return refuse('header sizes never patched (the host did not finalize the file)');
  }
  if (dataSize > available) {
    const claimed = String(Math.floor(dataSize / fmt.blockAlign));
    const held = String(Math.floor(available / fmt.blockAlign));
    return refuse(`truncated: the header claims ${claimed} frames, the data holds ${held}`);
  }
  if (dataSize % fmt.blockAlign !== 0) return refuse('data size is not a whole number of frames');
  const frames = dataSize / fmt.blockAlign;
  if (factFrames !== undefined && factFrames !== frames) {
    return refuse(`fact frame count ${String(factFrames)} differs from the data's ${String(frames)}`);
  }

  const { sampleRate, channels, blockAlign } = fmt;
  // Read straight into the Float32Array: native order is little-endian on the Windows x64 / arm64 targets Krate Demo
  // runs on (user ruling 2026-12-15), the order the host writes (wav_writer.cpp:25).
  const read = async (fromFrame: number, count: number): Promise<Float32Array> => {
    const samples = new Float32Array(count * channels);
    const bytes = new Uint8Array(samples.buffer);
    if (await fill(file, bytes, dataOffset + fromFrame * blockAlign) < bytes.length) throw new Error('the file became shorter');
    return samples;
  };
  return { ok: true, wav: { sampleRate, channels, frames, read, close: () => file.close() } };
}

function toDbfs(meanSquare: number): number {
  const db = 10 * Math.log10(meanSquare);
  return Number.isFinite(db) && db > SILENCE_DBFS ? db : SILENCE_DBFS;
}

/** RMS in dBFS of frames `[start, end)` over every channel's finite samples. */
function rangeRmsDbfs(wav: WavData, start: number, end: number): number {
  let sum = 0;
  let count = 0;
  for (let i = start * wav.channels; i < end * wav.channels; ++i) {
    const x = wav.samples[i] ?? 0;
    if (Number.isFinite(x)) {
      sum += x * x;
      ++count;
    }
  }
  return count === 0 ? SILENCE_DBFS : toDbfs(sum / count);
}

function tile(wav: WavData, range: SampleRange, windowFrames: number, floorDbfs: number): WavWindow[] {
  const windows: WavWindow[] = [];
  const end = Math.min(range.endSample, wav.frames);
  for (let s = range.startSample; s + windowFrames <= end; s += windowFrames) {
    const rmsDbfs = rangeRmsDbfs(wav, s, s + windowFrames);
    windows.push({ startSample: s, endSample: s + windowFrames, rmsDbfs, aboveFloor: rmsDbfs > floorDbfs });
  }
  return windows;
}

export function analyseWav(
  wav: WavData,
  config: ResolvedConfiguration,
  contentRange: SampleRange,
  audibleIntervals: TakeContent['audibleIntervals'],
): WavAnalysis {
  const peak = new Array<number>(wav.channels).fill(0);
  let nonFiniteSamples = 0;
  let sum = 0;
  let count = 0;
  for (let i = 0; i < wav.frames * wav.channels; ++i) {
    const x = wav.samples[i] ?? 0;
    if (!Number.isFinite(x)) {
      ++nonFiniteSamples;
      continue;
    }
    const c = i % wav.channels;
    const a = Math.abs(x);
    if (a > (peak[c] ?? 0)) peak[c] = a;
    sum += x * x;
    ++count;
  }
  const windowFrames = Math.round((FIXED_BARS.rmsWindowMs * wav.sampleRate) / 1000);
  const floorDbfs = config.audioFloorDbfs;
  return {
    frames: wav.frames,
    sampleRate: wav.sampleRate,
    channels: wav.channels,
    finite: nonFiniteSamples === 0,
    nonFiniteSamples,
    peak,
    rmsDbfs: count === 0 ? SILENCE_DBFS : toDbfs(sum / count),
    windowFrames,
    floorDbfs,
    contentWindows: tile(wav, contentRange, windowFrames, floorDbfs),
    intervalWindows: audibleIntervals.map((interval) => tile(wav, interval, windowFrames, floorDbfs)),
  };
}
