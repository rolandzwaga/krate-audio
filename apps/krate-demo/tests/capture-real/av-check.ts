// Lane C9's independent audio-visual check (specs/krate-demo-phase9/spec.md SC-011; tasks.md T050). For each fixture
// take the gain step 0.25 -> 1.0 is both heard (the voice level is 0.1 · velocity · gain,
// apps/krate-demo/fixture-plugin/src/fixture_processor.cpp:26) and seen (the `Gain` slider,
// apps/krate-demo/fixture-plugin/resources/editor.uidesc:29). This file measures it a second way, beside the
// controller's own latency check (FR-036), and shares no code with src/capture/verify.ts:
//
// - audio time: the first sample from which the 1 ms RMS stays above the midpoint of the levels before and after.
//   The 1 ms RMS at sample n is the RMS of the window [n − W + 1, n] over every channel (W = 1 ms of samples, rounded):
//   a causal meter, so the time it reports is never before the step. For a 0.25 -> 1.0 step it lies 0.35 W after the
//   step's first sample (0.35 ms), a fixed lag far below one frame period that only moves Δ toward the lower bar.
// - video time: the presentation time (FR-037) of the first frame whose editor sub-rectangle, the whole frame (FR-035),
//   differs from the frame before by more than the take's FR-048 noise threshold, counting the pixels whose luminance
//   moved by more than the change tolerance.
// - Δ = (video time − the pre-roll offset) − audio time; the bar is −1 frame period ≤ Δ ≤ 1 frame period + 100 ms
//   (the plugin's own redraw after a parameter change is part of the event, so the upper bar carries the allowance).
//
// Pure and synchronous except for reading frames: no file, process or environment access. The unit gate case
// tests/unit/capture-av-check.test.ts proves the arithmetic; tests/capture-real/capture-desktop.test.ts applies it.

import type { SampleRange } from '../../src/capture/types.ts';
import type { WavData } from '../../src/capture/wav.ts';

/** The RMS window of the audio time. */
export const AV_RMS_WINDOW_MS = 1;
/** SC-011's allowance for the plugin's editor redraw after a parameter change. */
export const AV_REDRAW_ALLOWANCE_MS = 100;
/** Comparisons of computed millisecond values at the bar's edges allow 1 ns (one sample at 192 kHz is 5208 ns). */
const TIME_EPSILON_MS = 1e-6;

export type AudioStep =
  | {
      readonly ok: true;
      /** The audio time, as a sample index into the WAV. */
      readonly sample: number;
      readonly levelBefore: number;
      readonly levelAfter: number;
      readonly midpoint: number;
      readonly windowFrames: number;
    }
  | { readonly ok: false; readonly reason: string };

export type VideoChange =
  | { readonly ok: true; readonly frame: number; readonly videoMs: number; readonly diff: number }
  | { readonly ok: false; readonly reason: string };

export interface AvDelta {
  readonly audioMs: number;
  readonly videoMs: number;
  readonly correctedVideoMs: number;
  readonly deltaMs: number;
  readonly lowerMs: number;
  readonly upperMs: number;
  readonly pass: boolean;
}

function rangeText(r: SampleRange): string {
  return `[${String(r.startSample)}, ${String(r.endSample)})`;
}

/**
 * The gain step's audio time. `before` and `after` are stretches wholly before and wholly after the step: their RMS
 * levels give the midpoint, and the search runs from the end of `before` to the end of `after`.
 */
export function audioStepSample(wav: WavData, span: { readonly before: SampleRange; readonly after: SampleRange }):
AudioStep {
  const { before, after } = span;
  for (const [name, r] of [['before', before], ['after', after]] as const) {
    if (!Number.isInteger(r.startSample) || !Number.isInteger(r.endSample) || r.startSample < 0 ||
      r.endSample <= r.startSample || r.endSample > wav.frames) {
      return { ok: false, reason: `the ${name} range ${rangeText(r)} is not a non-empty range inside the WAV's ` +
        `${String(wav.frames)} frames` };
    }
  }
  if (before.endSample > after.startSample) {
    return { ok: false, reason: `the before range ${rangeText(before)} does not end before the after range ` +
      rangeText(after) };
  }
  const windowFrames = Math.max(1, Math.round((wav.sampleRate * AV_RMS_WINDOW_MS) / 1000));
  if (before.endSample < windowFrames - 1) {
    return { ok: false, reason: `the before range ends before the first full ${String(windowFrames)}-frame window` };
  }

  // Prefix sums of the squared samples, every channel per frame.
  const channels = wav.channels;
  const squares = new Float64Array(wav.frames + 1);
  for (let n = 0; n < wav.frames; n += 1) {
    let sum = 0;
    for (let c = 0; c < channels; c += 1) {
      const s = wav.samples[n * channels + c] ?? 0;
      sum += s * s;
    }
    squares[n + 1] = (squares[n] ?? 0) + sum;
  }
  const rms = (start: number, end: number): number =>
    Math.sqrt(Math.max(0, (squares[end] ?? 0) - (squares[start] ?? 0)) / ((end - start) * channels));
  const meter = (n: number): number => rms(n - windowFrames + 1, n + 1);

  const levelBefore = rms(before.startSample, before.endSample);
  const levelAfter = rms(after.startSample, after.endSample);
  if (!(levelAfter > levelBefore)) {
    return { ok: false, reason: `the level does not rise: ${String(levelBefore)} before, ${String(levelAfter)} after` };
  }
  const midpoint = (levelBefore + levelAfter) / 2;

  const last = after.endSample - 1;
  if (!(meter(last) > midpoint)) {
    return { ok: false, reason: `the 1 ms RMS is not above the midpoint ${String(midpoint)} at the end of the after ` +
      `range (sample ${String(last)})` };
  }
  let n = last;
  while (n - 1 >= before.endSample && meter(n - 1) > midpoint) n -= 1;
  if (n === before.endSample) {
    return { ok: false, reason: `the 1 ms RMS is already above the midpoint ${String(midpoint)} at the end of the ` +
      `before range (sample ${String(before.endSample)}): the step is not between the ranges` };
  }
  return { ok: true, sample: n, levelBefore, levelAfter, midpoint, windowFrames };
}

/** Pixels whose luminance moved by more than `tolerance` code values. */
function changedPixels(a: Uint8Array, b: Uint8Array, tolerance: number): number {
  let count = 0;
  for (let i = 0; i < a.length; i += 1) {
    const d = (a[i] ?? 0) - (b[i] ?? 0);
    if (d > tolerance || d < -tolerance) count += 1;
  }
  return count;
}

/**
 * The gain step's video time: the first frame i in [firstCandidate, lastCandidate] (frame indices, firstCandidate ≥ 1)
 * whose difference from frame i − 1 exceeds `threshold`, with its presentation time `timesMs[i]` (FR-037). Frames are
 * the decoded Y planes in order (the `FrameSource`'s, PD9); reading stops at the answer.
 */
export async function videoChangeFrame(
  frames: AsyncIterable<Uint8Array> | Iterable<Uint8Array>,
  timesMs: readonly number[],
  options: {
    readonly size: { readonly width: number; readonly height: number };
    readonly firstCandidate: number;
    readonly lastCandidate?: number;
    readonly threshold: number;
    readonly changeTolerance: number;
  },
): Promise<VideoChange> {
  const { size, firstCandidate, threshold, changeTolerance } = options;
  const lastCandidate = options.lastCandidate ?? Number.MAX_SAFE_INTEGER;
  if (!Number.isInteger(firstCandidate) || firstCandidate < 1 || lastCandidate < firstCandidate) {
    return { ok: false, reason: `no candidate frame in [${String(firstCandidate)}, ${String(lastCandidate)}]` };
  }
  const area = size.width * size.height;
  let previous: Uint8Array | null = null;
  let index = 0;
  for await (const luma of frames) {
    if (luma.length !== area) {
      return { ok: false, reason: `frame ${String(index)} holds ${String(luma.length)} bytes, not ` +
        `${String(size.width)} x ${String(size.height)}` };
    }
    if (previous !== null && index >= firstCandidate) {
      const diff = changedPixels(previous, luma, changeTolerance);
      if (diff > threshold) {
        const videoMs = timesMs[index];
        if (videoMs === undefined) return { ok: false, reason: `frame ${String(index)} has no timestamp` };
        return { ok: true, frame: index, videoMs, diff };
      }
    }
    if (index >= lastCandidate) break;
    previous = luma;
    index += 1;
  }
  return { ok: false, reason: `no frame in [${String(firstCandidate)}, ${String(Math.min(lastCandidate, index))}] ` +
    `differs from its predecessor by more than ${String(threshold)} pixels` };
}

/** Δ = (video time − pre-roll offset) − audio time, and SC-011's bar on it. */
export function avDelta(input: {
  readonly audioSample: number;
  readonly sampleRate: number;
  readonly videoMs: number;
  readonly preRollOffsetMs: number;
  readonly frameRate: number;
}): AvDelta {
  const audioMs = (input.audioSample * 1000) / input.sampleRate;
  const correctedVideoMs = input.videoMs - input.preRollOffsetMs;
  const deltaMs = correctedVideoMs - audioMs;
  const framePeriodMs = 1000 / input.frameRate;
  const lowerMs = -framePeriodMs;
  const upperMs = framePeriodMs + AV_REDRAW_ALLOWANCE_MS;
  const pass = deltaMs >= lowerMs - TIME_EPSILON_MS && deltaMs <= upperMs + TIME_EPSILON_MS;
  return { audioMs, videoMs: input.videoMs, correctedVideoMs, deltaMs, lowerMs, upperMs, pass };
}
