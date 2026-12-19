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

type ReadResult = { readonly ok: true; readonly wav: WavData } | { readonly ok: false; readonly reason: string };

function refuse(reason: string): ReadResult {
  return { ok: false, reason };
}

/** Anything but a readable float WAV is refused with its reason (`audio_invalid`). */
export async function readWav(path: string): Promise<ReadResult> {
  let buf: Buffer;
  try {
    buf = await fs.promises.readFile(path);
  } catch (error) {
    if (error instanceof Error && 'code' in error && error.code === 'ENOENT') return refuse(`missing: ${path}`);
    return refuse(`unreadable: ${path}: ${error instanceof Error ? error.message : String(error)}`);
  }
  if (buf.length < 12 || buf.toString('latin1', 0, 4) !== 'RIFF' || buf.toString('latin1', 8, 12) !== 'WAVE') {
    return refuse(`not a RIFF/WAVE file: ${path}`);
  }
  const riffSize = buf.readUInt32LE(4);

  let fmt: { formatTag: number; channels: number; sampleRate: number; blockAlign: number; bits: number } | undefined;
  let factFrames: number | undefined;
  let dataOffset = -1;
  let dataSize = 0;
  // Chunks are walked by the buffer length, not the RIFF size, which a killed host leaves at 0.
  for (let off = 12; off + 8 <= buf.length; ) {
    const id = buf.toString('latin1', off, off + 4);
    const size = buf.readUInt32LE(off + 4);
    const body = off + 8;
    if (id === 'fmt ') {
      if (size < 16 || body + 16 > buf.length) return refuse('fmt chunk too short');
      fmt = {
        formatTag: buf.readUInt16LE(body),
        channels: buf.readUInt16LE(body + 2),
        sampleRate: buf.readUInt32LE(body + 4),
        blockAlign: buf.readUInt16LE(body + 12),
        bits: buf.readUInt16LE(body + 14),
      };
    } else if (id === 'fact') {
      if (size >= 4 && body + 4 <= buf.length) factFrames = buf.readUInt32LE(body);
    } else if (id === 'data') {
      dataOffset = body;
      dataSize = size;
      break; // the host writes `data` last
    }
    off = body + size + (size & 1);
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
  const available = buf.length - dataOffset;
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

  // A copy, so the Float32Array is 4-byte aligned. Native order is little-endian on the Windows x64 / arm64 targets
  // Krate Demo runs on (user ruling 2026-12-15), the order the host writes (wav_writer.cpp:25).
  const bytes = buf.buffer.slice(buf.byteOffset + dataOffset, buf.byteOffset + dataOffset + dataSize);
  return { ok: true, wav: { sampleRate: fmt.sampleRate, channels: fmt.channels, frames, samples: new Float32Array(bytes) } };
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
