// The arithmetic of lane C9's independent audio-visual check (specs/krate-demo-phase9/tasks.md T050; spec.md SC-011
// "for each fixture take, an independent audio-visual check of the corrected offset"). `av-check.ts` lives with the
// opt-in desktop file (tests/capture-real/), which only lane C9 runs; this gate case proves its three measurements on
// synthetic data: the gain step's time in a WAV, the first changed frame in a frame sequence, and the bar on
// Δ = video − audio with the pre-roll offset applied (−1 frame period ≤ Δ ≤ 1 frame period + 100 ms).

import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { readWav } from '../../src/capture/wav.ts';
import type { WavData } from '../../src/capture/wav.ts';
import { AV_REDRAW_ALLOWANCE_MS, audioStepSample, avDelta, videoChangeFrame } from '../capture-real/av-check.ts';
import { writeFloatWav } from '../helpers/capture-wav.ts';
import type { ChannelGenerator } from '../helpers/capture-wav.ts';
import { frameStream } from '../helpers/capture-frames.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const tmp = useTempDir('krate-demo-p9-av-');

const SR = 48000;
/** 1 ms at 48 kHz: the check's RMS window. */
const W = 48;
/** The fixture take's gain step (SC-011): 0.25 before, 1.0 after. */
const GAIN_BEFORE = 0.25;
const GAIN_AFTER = 1;
/** The step's first sample at gain 1.0: off any 256-sample block boundary and off any 1 ms boundary. */
const STEP = 24_007;
const FRAMES = 48_000;
const FRAME_RATE = 60;
const FRAME_PERIOD_MS = 1000 / FRAME_RATE;

async function writeAndRead(name: string, gen: ChannelGenerator): Promise<WavData> {
  const file = path.join(tmp.path, name);
  writeFloatWav(file, { sampleRate: SR, frames: FRAMES, channels: [gen, gen] });
  const read = await readWav(file);
  if (!read.ok) throw new Error(`readWav refused ${file}: ${read.reason}`);
  return read.wav;
}

/** A Nyquist square: every sample has the magnitude `amplitude`, so every 1 ms RMS is exact whatever its phase. */
function steppedSquare(amplitude: number): ChannelGenerator {
  return (n) => (n % 2 === 0 ? 1 : -1) * amplitude * (n < STEP ? GAIN_BEFORE : GAIN_AFTER);
}

/** A 1 kHz sine (one whole cycle per 1 ms window at 48 kHz) with the same step. */
function steppedSine(amplitude: number): ChannelGenerator {
  return (n, sampleRate) => amplitude * Math.sin((2 * Math.PI * 1000 * n) / sampleRate) *
    (n < STEP ? GAIN_BEFORE : GAIN_AFTER);
}

const SPAN = {
  before: { startSample: STEP - 9600, endSample: STEP - 2400 },
  after: { startSample: STEP + 2400, endSample: STEP + 9600 },
};

describe('av-check: the gain step in the WAV', () => {
  it('is the first sample from which the 1 ms RMS stays above the midpoint of the two levels, exact to one sample', async () => {
    const amplitude = 0.5;
    const wav = await writeAndRead('square.wav', steppedSquare(amplitude));
    const step = audioStepSample(wav, SPAN);
    if (!step.ok) throw new Error(step.reason);

    expect(step.windowFrames).toBe(W);
    expect(step.levelBefore).toBeCloseTo(amplitude * GAIN_BEFORE, 9);
    expect(step.levelAfter).toBeCloseTo(amplitude * GAIN_AFTER, 9);
    expect(step.midpoint).toBeCloseTo((amplitude * GAIN_BEFORE + amplitude * GAIN_AFTER) / 2, 9);

    // The 1 ms RMS at sample n covers [n − W + 1, n]; with j samples of it at gain 1.0 its square is
    // a² (0.25² (W − j) + j) / W. The answer is the first n whose window holds enough of them: n = STEP + j − 1.
    const mid = (GAIN_BEFORE + GAIN_AFTER) / 2;
    let j = 1;
    while ((GAIN_BEFORE ** 2 * (W - j) + GAIN_AFTER ** 2 * j) / W <= mid ** 2) j += 1;
    expect(step.sample).toBe(STEP + j - 1);
    // Non-vacuity: the answer sits inside the step's first millisecond, not at a range edge.
    expect(step.sample).toBeGreaterThanOrEqual(STEP);
    expect(step.sample).toBeLessThan(STEP + W);
  });

  it('finds a sine step within its first millisecond', async () => {
    const wav = await writeAndRead('sine.wav', steppedSine(0.1));
    const step = audioStepSample(wav, SPAN);
    if (!step.ok) throw new Error(step.reason);
    expect(step.sample).toBeGreaterThanOrEqual(STEP);
    expect(step.sample).toBeLessThan(STEP + W);
  });

  it('reports no step when the level does not rise between the two ranges', async () => {
    const flat: ChannelGenerator = (n) => (n % 2 === 0 ? 0.2 : -0.2);
    const wav = await writeAndRead('flat.wav', flat);
    const step = audioStepSample(wav, SPAN);
    expect(step.ok).toBe(false);
  });

  it('refuses ranges outside the file or out of order', async () => {
    const wav = await writeAndRead('ranges.wav', steppedSquare(0.5));
    expect(audioStepSample(wav, { before: SPAN.after, after: SPAN.before }).ok).toBe(false);
    expect(audioStepSample(wav, { before: SPAN.before,
      after: { startSample: STEP + 2400, endSample: FRAMES + 1 } }).ok).toBe(false);
  });
});

// ---- The changed frame in the video -------------------------------------------------------------------------------

const FW = 64;
const FH = 40;
/** The FR-048 change tolerance (more than 2 code values) and a noise threshold as a take would measure it. */
const TOLERANCE = 2;
const THRESHOLD = 50;
const CHANGE_FRAME = 20;
const CHANGE_PIXELS = 200;

function ramp(): Uint8Array {
  const f = new Uint8Array(FW * FH);
  for (let y = 0; y < FH; y += 1) for (let x = 0; x < FW; x += 1) f[y * FW + x] = 40 + Math.floor((x * 160) / FW);
  return f;
}

/** `base` with its first `count` pixels moved by `delta` code values. */
function moved(base: Uint8Array, count: number, delta: number): Uint8Array {
  const f = base.slice();
  for (let i = 0; i < count; i += 1) f[i] = (base[i] ?? 0) + delta;
  return f;
}

/**
 * 30 frames of one picture, with: an earlier large change at frame 5 (then held); at frame 10, exactly THRESHOLD
 * pixels moved by 40 (not more than the threshold); at frame 12, 500 pixels moved by exactly 2 (not more than the
 * tolerance); then the change at CHANGE_FRAME, CHANGE_PIXELS pixels moved by 30, held to the end.
 */
function frames(): Uint8Array[] {
  const a = ramp();
  const b = moved(a, 1000, 20);
  const out: Uint8Array[] = [];
  for (let i = 0; i < 30; i += 1) {
    if (i < 5) out.push(a);
    else if (i === 10) out.push(moved(b, THRESHOLD, 40));
    else if (i === 12) out.push(moved(b, 500, 2));
    else if (i < CHANGE_FRAME) out.push(b);
    else out.push(moved(b, CHANGE_PIXELS, 30));
  }
  return out;
}

/** Matroska millisecond timestamps with one dropped frame slot after frame 14: video time is never index ÷ rate. */
function times(): number[] {
  return Array.from({ length: 30 }, (_, i) => Math.round(((i < 15 ? i : i + 1) * 1000) / FRAME_RATE));
}

describe('av-check: the first changed frame', () => {
  it('is the first frame from the search start that differs from its predecessor by more than the threshold', async () => {
    const t = times();
    const found = await videoChangeFrame(frameStream(frames()), t,
      { size: { width: FW, height: FH }, firstCandidate: 8, threshold: THRESHOLD, changeTolerance: TOLERANCE });
    if (!found.ok) throw new Error(found.reason);
    expect(found.frame).toBe(CHANGE_FRAME);
    expect(found.diff).toBe(CHANGE_PIXELS);
    expect(found.videoMs).toBe(t[CHANGE_FRAME]);
    expect(found.videoMs).not.toBe(Math.round((CHANGE_FRAME * 1000) / FRAME_RATE));
  });

  it('counts the earlier change when the search starts before it', async () => {
    const found = await videoChangeFrame(frames(), times(),
      { size: { width: FW, height: FH }, firstCandidate: 1, threshold: THRESHOLD, changeTolerance: TOLERANCE });
    expect(found).toMatchObject({ ok: true, frame: 5, diff: 1000 });
  });

  it('finds nothing after the change, or past the last candidate', async () => {
    const options = { size: { width: FW, height: FH }, threshold: THRESHOLD, changeTolerance: TOLERANCE };
    expect((await videoChangeFrame(frames(), times(), { ...options, firstCandidate: CHANGE_FRAME + 1 })).ok)
      .toBe(false);
    expect((await videoChangeFrame(frames(), times(), { ...options, firstCandidate: 8, lastCandidate: CHANGE_FRAME - 1 }))
      .ok).toBe(false);
  });

  it('refuses a frame of the wrong size', async () => {
    const found = await videoChangeFrame([ramp(), new Uint8Array(10)], [0, 17],
      { size: { width: FW, height: FH }, firstCandidate: 1, threshold: THRESHOLD, changeTolerance: TOLERANCE });
    expect(found.ok).toBe(false);
  });
});

// ---- Δ and its bar ---------------------------------------------------------------------------------------------------

describe('av-check: Δ = video − audio with the pre-roll offset applied', () => {
  const PRE_ROLL_MS = 42.5;
  const AUDIO_SAMPLE = 96_000; // 2000 ms
  const ONE_SAMPLE_MS = 1000 / SR;
  const delta = (audioSample: number, videoMs: number, preRollOffsetMs = PRE_ROLL_MS) =>
    avDelta({ audioSample, sampleRate: SR, videoMs, preRollOffsetMs, frameRate: FRAME_RATE });

  it('subtracts the pre-roll offset from the video time and the audio time from that', () => {
    const d = delta(AUDIO_SAMPLE, 2100);
    expect(d.audioMs).toBe(2000);
    expect(d.correctedVideoMs).toBeCloseTo(2100 - PRE_ROLL_MS, 9);
    expect(d.deltaMs).toBeCloseTo(100 - PRE_ROLL_MS, 9);
    expect(d.lowerMs).toBeCloseTo(-FRAME_PERIOD_MS, 9);
    expect(d.upperMs).toBeCloseTo(FRAME_PERIOD_MS + AV_REDRAW_ALLOWANCE_MS, 9);
    expect(AV_REDRAW_ALLOWANCE_MS).toBe(100);
    expect(d.pass).toBe(true);
    // The same frames without the offset read 42.5 ms later.
    expect(delta(AUDIO_SAMPLE, 2100, 0).deltaMs - d.deltaMs).toBeCloseTo(PRE_ROLL_MS, 9);
  });

  it('passes at the lower edge (−1 frame) and fails one sample or one frame beyond it', () => {
    const edge = 2000 + PRE_ROLL_MS - FRAME_PERIOD_MS;
    expect(delta(AUDIO_SAMPLE, edge).pass).toBe(true);
    expect(delta(AUDIO_SAMPLE + 1, edge).pass).toBe(false);
    expect(delta(AUDIO_SAMPLE + 1, edge).deltaMs).toBeCloseTo(-FRAME_PERIOD_MS - ONE_SAMPLE_MS, 9);
    expect(delta(AUDIO_SAMPLE, edge - FRAME_PERIOD_MS).pass).toBe(false);
  });

  it('passes at the upper edge (1 frame + 100 ms) and fails one sample or one frame beyond it', () => {
    const edge = 2000 + PRE_ROLL_MS + FRAME_PERIOD_MS + AV_REDRAW_ALLOWANCE_MS;
    expect(delta(AUDIO_SAMPLE, edge).pass).toBe(true);
    expect(delta(AUDIO_SAMPLE - 1, edge).pass).toBe(false);
    expect(delta(AUDIO_SAMPLE - 1, edge).deltaMs).toBeCloseTo(FRAME_PERIOD_MS + AV_REDRAW_ALLOWANCE_MS + ONE_SAMPLE_MS, 9);
    expect(delta(AUDIO_SAMPLE, edge + FRAME_PERIOD_MS).pass).toBe(false);
  });

  it('joins the WAV and video measurements: a change shown two frames after the corrected audio step passes', async () => {
    const wav = await writeAndRead('joined.wav', steppedSquare(0.5));
    const step = audioStepSample(wav, SPAN);
    if (!step.ok) throw new Error(step.reason);
    const audioMs = (step.sample * 1000) / SR;
    const videoMs = audioMs + PRE_ROLL_MS + 2 * FRAME_PERIOD_MS;
    const d = avDelta({ audioSample: step.sample, sampleRate: SR, videoMs, preRollOffsetMs: PRE_ROLL_MS,
      frameRate: FRAME_RATE });
    expect(d.deltaMs).toBeCloseTo(2 * FRAME_PERIOD_MS, 9);
    expect(d.pass).toBe(true);
  });
});
