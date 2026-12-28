// The lowering of the plugin audio under speech, without any audio (specs/krate-demo-phase15/spec.md SC-012; FR-044,
// FR-045; plan section 3.8 "Gain curve"). Expected places are computed here from the times in ms.

import { describe, expect, it } from 'vitest';

import { DEFAULT_RENDER_SETTINGS } from '../../src/assembly/constants.ts';
import type { AssemblyInput, CurvePoint } from '../../src/assembly/index.ts';
import { curveGainAt, gainCurve, mixBlock, voiceIntervals } from '../../src/assembly/mix.ts';
import type { FitSegment } from '../../src/narration/index.ts';
import { seededRandom } from '../helpers/capture-frames.ts';

/** Samples per ms at 48 kHz. */
const MS = 48;
const LOWERED = 10 ** (-12 / 20);

/** One narration on the demonstration timeline; the segment itself does not matter here. */
interface Spoken { readonly startMs: number; readonly endMs: number; readonly source: 'voice' | 'estimate' }

function inputOf(openingTitleMs: number, spoken: readonly Spoken[], durationMs: number): AssemblyInput {
  const items = spoken.map(({ startMs, endMs, source }, i): FitSegment => ({
    kind: 'segment', segmentId: `s${String(i)}`, startMs, contentMs: endMs - startMs, holds: [],
    narration: { narrationSegmentId: `n${String(i)}`, source, startMs, endMs,
      voicePath: source === 'voice' ? `media/voice/n${String(i)}.wav` : null },
    voiceState: source === 'voice' ? 'current' : 'missing', result: source === 'voice' ? 'fits' : 'no_voice',
    missingMs: 0,
  }));
  return {
    profile: 'export', demo: { title: 'T', pluginId: 'p', segments: [], narration: [] }, fit: { items, durationMs },
    recordings: new Map(), settings: { ...DEFAULT_RENDER_SETTINGS, openingTitleMs, closingLines: [] },
    narrationTrack: { path: 'media/narration.wav', sha256: '0'.repeat(64) },
  };
}

const totalOf = ({ fit, settings }: AssemblyInput): number =>
  Math.round((settings.openingTitleMs + fit.durationMs + settings.closingCardMs) * MS);
const curveOf = (input: AssemblyInput, loweringDb = 12): readonly CurvePoint[] =>
  gainCurve(voiceIntervals(input), loweringDb, totalOf(input));
const voice = (startMs: number, endMs: number): Spoken => ({ startMs, endMs, source: 'voice' });

/** SC-012's bullets for the voices of one input, at the edges and in the middle of every stretch. */
function expectLowered(input: AssemblyInput): void {
  const curve = curveOf(input);
  const total = totalOf(input);
  const t0 = input.settings.openingTitleMs;
  const voices = input.fit.items.flatMap((i) => (i.kind === 'segment' && i.narration.source === 'voice'
    ? [{ from: Math.round((t0 + i.narration.startMs) * MS), to: Math.round((t0 + i.narration.endMs) * MS) }] : []));
  const expectOver = (first: number, last: number, gain: number): void => {
    for (const sample of [first, Math.floor((first + last) / 2), last]) {
      expect(curveGainAt(curve, sample), `sample ${String(sample)}`).toBeCloseTo(gain, 9);
    }
  };
  const expectFull = (first: number, last: number): void => {
    if (first <= last) expectOver(first, last, 1);
  };
  // Before the first voice and after the last one the level is full too, but for the ramps.
  expectFull(0, (voices[0]?.from ?? total) - 200 * MS);
  voices.forEach(({ from, to }, i) => {
    expectOver(from, to - 1, LOWERED);
    const next = voices[i + 1];
    if (next === undefined) expectFull(to + 500 * MS, total - 1);
    else if (next.from - to >= 1000 * MS) expectFull(to + 500 * MS, next.from - 200 * MS);
    else expectOver(to, next.from, LOWERED);
  });

  curve.forEach((point, i) => {
    expect(Number.isInteger(point.atSample)).toBe(true);
    expect(point.atSample).toBeGreaterThan(curve[i - 1]?.atSample ?? -1);
    expect(point.atSample).toBeLessThanOrEqual(total);
    expect(point.db).toBeLessThanOrEqual(0);
    expect(point.db).toBeGreaterThanOrEqual(-12);
  });
}

describe('SC-012 the gain curve', () => {
  // SC-009's fixed case: no opening title, the first segment at 2000 ms. An estimate stands between two voices.
  const reference = inputOf(0, [
    voice(2000, 5000), voice(5300, 7000), voice(8000, 9000), { startMs: 11_000, endMs: 13_000, source: 'estimate' },
    voice(20_000, 22_000),
  ], 24_000);

  it('the reference timeline has its points at the expected places', () => {
    expect(voiceIntervals(reference)).toEqual([
      { fromSample: 96_000, toSample: 240_000 }, { fromSample: 254_400, toSample: 336_000 },
      { fromSample: 384_000, toSample: 432_000 }, { fromSample: 960_000, toSample: 1_056_000 },
    ]);
    // 200 ms are 9600 samples, 500 ms are 24000. The pause of 300 ms stays lowered, the one of 1000 ms does not.
    expect(curveOf(reference)).toEqual([
      { atSample: 86_400, db: 0 }, { atSample: 96_000, db: -12 }, { atSample: 335_999, db: -12 },
      { atSample: 359_999, db: 0 },
      { atSample: 374_400, db: 0 }, { atSample: 384_000, db: -12 }, { atSample: 431_999, db: -12 },
      { atSample: 455_999, db: 0 },
      { atSample: 950_400, db: 0 }, { atSample: 960_000, db: -12 }, { atSample: 1_055_999, db: -12 },
      { atSample: 1_079_999, db: 0 },
    ]);
    expectLowered(reference);
  });

  it('200 random timelines', () => {
    for (let seed = 1; seed <= 200; seed++) {
      const random = seededRandom(seed);
      const spoken: Spoken[] = [];
      let atMs = random() * 5000;
      for (let n = 1 + Math.floor(random() * 64); n > 0; n--) {
        const endMs = atMs + 100 + random() * 8000;
        spoken.push({ startMs: atMs, endMs, source: random() < 0.8 ? 'voice' : 'estimate' });
        atMs = endMs + random() * 3000;
      }
      expectLowered(inputOf(Math.floor(random() * 5000), spoken, atMs));
    }
  });

  it.each([
    [300, LOWERED], [999, LOWERED], [1000, 1], [5000, 1],
  ])('a pause of %i ms', (pauseMs, gain) => {
    const input = inputOf(3000, [voice(1000, 3000), voice(3000 + pauseMs, 6000 + pauseMs)], 12_000);
    const curve = curveOf(input);
    expectLowered(input);
    // 500 ms after the first voice, 200 ms before the second one.
    expect(curveGainAt(curve, (6000 + Math.min(500, pauseMs)) * MS)).toBeCloseTo(gain, 9);
    expect(curveGainAt(curve, (6000 + Math.max(0, pauseMs - 200)) * MS)).toBeCloseTo(gain, 9);
  });

  it('the ramps are straight lines in dB', () => {
    const curve = curveOf(inputOf(0, [voice(2000, 4000)], 8000));
    expect(20 * Math.log10(curveGainAt(curve, 1900 * MS))).toBeCloseTo(-6, 9);
    expect(20 * Math.log10(curveGainAt(curve, 4000 * MS - 1 + 125 * MS))).toBeCloseTo(-9, 9);
  });

  it('a lowering of 0 dB changes nothing', () => {
    const curve = curveOf(reference, 0);
    expect(curve.length).toBeGreaterThan(0);
    // `toBe` tells -0 from 0; the assembly's JSON text does not, so a -0 would not survive a round trip.
    for (const point of curve) expect(point.db).toBe(0);
    for (let sample = 0; sample < totalOf(reference); sample += 4801) expect(curveGainAt(curve, sample)).toBe(1);
  });

  it('a ramp that would start before the video is cut at sample 0 with its value there', () => {
    const curve = curveOf(inputOf(0, [voice(100, 2000)], 6000));
    expect(curve.slice(0, 2)).toEqual([{ atSample: 0, db: -6 }, { atSample: 4800, db: -12 }]);
    expect(20 * Math.log10(curveGainAt(curve, 0))).toBeCloseTo(-6, 9);
    expect(curveOf(inputOf(0, [voice(0, 2000)], 6000)).slice(0, 2)).toEqual([
      { atSample: 0, db: -12 }, { atSample: 95_999, db: -12 },
    ]);
  });

  it('a ramp that would end after the video is cut at its end with its value there', () => {
    const voices = voiceIntervals(inputOf(0, [voice(1000, 2000)], 2000));
    const total = 95_999 + 12_000;
    expect(gainCurve(voices, 12, total).at(-1)).toEqual({ atSample: total, db: -6 });
    expect(gainCurve(voices, 12, 96_000).at(-1)?.atSample).toBe(96_000);
  });

  it('an estimate gives no interval, no lowering and no voice', () => {
    const input = inputOf(3000, [{ startMs: 1000, endMs: 4000, source: 'estimate' }], 6000);
    expect(voiceIntervals(input)).toEqual([]);
    const curve = curveOf(input);
    expect(curve).toEqual([]);
    expect(curveGainAt(curve, 0)).toBe(1);
    expect(curveGainAt(curve, 5000 * MS)).toBe(1);
    const plugin = Float32Array.of(0.5, -0.5, 0.25, -0.25);
    expect(mixBlock(new Float32Array(4), plugin, { voiceDb: null, pluginDb: 0 }, curve, 5000 * MS)).toEqual(plugin);
  });
});
