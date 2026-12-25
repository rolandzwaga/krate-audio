// The plugin stem and the mix, sample for sample (specs/krate-demo-phase15/spec.md SC-013, its bullets but the last;
// FR-042, FR-043, FR-046 to FR-048; plan section 3.8 "Length" and "Plugin stem"). The stems are constants, impulses and
// seeded noise.

import { describe, expect, it } from 'vitest';

import { DEFAULT_RENDER_SETTINGS } from '../../src/assembly/constants.ts';
import type { AssemblyInput, PluginPart, SegmentRecording } from '../../src/assembly/index.ts';
import { layPluginParts, mixBlock, pluginBlock } from '../../src/assembly/mix.ts';
import type { SampleSource } from '../../src/assembly/mix.ts';
import type { FitGap, FitSegment } from '../../src/narration/index.ts';
import { seededRandom } from '../helpers/capture-frames.ts';

/** 5 ms at 48 kHz. */
const FADE = 240;

/** One segment: its content and the places of its holds in source samples, and the gap after it. */
interface Planned {
  readonly sampleRate: number; readonly channels: number; readonly startSample: number; readonly contentSamples: number;
  readonly holds: readonly { readonly atSample: number; readonly holdMs: number }[]; readonly gapMs: number;
}

/** Laid out as `layOut` (src/narration/fit.ts) does it: the content and the holds are added up in time order. */
function inputOf(openingTitleMs: number, closingCardMs: number, firstMs: number,
  planned: readonly Planned[]): AssemblyInput {
  const items: (FitSegment | FitGap)[] = [];
  const recordings = new Map<string, SegmentRecording>();
  let startMs = firstMs;
  planned.forEach((p, i) => {
    const segmentId = `s${String(i)}`;
    const msOf = (samples: number): number => (samples * 1000) / p.sampleRate;
    const contentMs = msOf(p.contentSamples);
    const holds = p.holds.map((h) => ({ marker: null, atContentMs: msOf(h.atSample), holdMs: h.holdMs }));
    items.push({
      kind: 'segment', segmentId, startMs, contentMs, holds,
      narration: { narrationSegmentId: `n${String(i)}`, source: 'estimate', startMs, endMs: startMs + contentMs,
        voicePath: null },
      voiceState: 'missing', result: 'no_voice', missingMs: 0,
    });
    recordings.set(segmentId, {
      video: { path: `takes/${segmentId}.mp4`, sha256: '1'.repeat(64) },
      audio: { path: `takes/${segmentId}.wav`, sha256: '2'.repeat(64) },
      videoSize: { width: 960, height: 600 }, frameRate: 60, sampleRate: p.sampleRate, channels: p.channels,
      content: { startSample: p.startSample, endSample: p.startSample + p.contentSamples }, preRollOffsetMs: -150,
    });
    const endMs = holds.reduce((ms, h) => ms + h.holdMs, startMs + contentMs);
    if (p.gapMs > 0) items.push({ kind: 'gap', afterSegmentId: segmentId, startMs: endMs, lengthMs: p.gapMs });
    startMs = endMs + p.gapMs;
  });
  return {
    profile: 'export', demo: { title: 'T', pluginId: 'p', segments: [], narration: [] },
    fit: { items, durationMs: startMs }, recordings,
    settings: { ...DEFAULT_RENDER_SETTINGS, openingTitleMs, closingCardMs, closingLines: [] },
    narrationTrack: { path: 'media/narration.wav', sha256: '0'.repeat(64) },
  };
}

const totalOf = ({ fit, settings }: AssemblyInput): number =>
  Math.round((settings.openingTitleMs + fit.durationMs + settings.closingCardMs) * 48);

function sourceOf(files: Readonly<Record<string, ReturnType<SampleSource>>>): SampleSource {
  return (file) => {
    const found = files[file];
    if (found === undefined) throw new Error(`no such file in the test: ${file}`);
    return found;
  };
}

/** Both have the same length and agree within 1e-6. */
function expectSamples(actual: Float32Array, expected: ArrayLike<number>): void {
  expect(actual.length).toBe(expected.length);
  const at = actual.findIndex((x, n) => !(Math.abs(x - (expected[n] ?? NaN)) <= 1e-6));
  expect(at === -1 ? null : { at, actual: actual[at], expected: expected[at] }).toBeNull();
}

/** The fade of a part of `length` samples, at its sample `n`. */
const fadeAt = (n: number, length: number): number => Math.min(1, n / FADE, (length - 1 - n) / FADE);

/** At 1100 ms 1000 ms of stereo with a hold of 500 ms at 400 ms, a gap of 250 ms, then 600 ms of mono. */
const TWO = inputOf(100, 200, 1000, [
  { sampleRate: 48_000, channels: 2, startSample: 4800, contentSamples: 48_000,
    holds: [{ atSample: 19_200, holdMs: 500 }], gapMs: 250 },
  { sampleRate: 48_000, channels: 1, startSample: 960, contentSamples: 28_800, holds: [], gapMs: 0 },
]);
const TWO_PARTS: readonly PluginPart[] = [
  { file: 'takes/s0.wav', sourceRate: 48_000, channels: 2, fromSample: 4800, toSample: 24_000,
    atSample: 52_800, samples: 19_200 },
  { file: 'takes/s0.wav', sourceRate: 48_000, channels: 2, fromSample: 24_000, toSample: 52_800,
    atSample: 96_000, samples: 28_800 },
  { file: 'takes/s1.wav', sourceRate: 48_000, channels: 1, fromSample: 960, toSample: 29_760,
    atSample: 136_800, samples: 28_800 },
];
/** In the content 0.5 left and -0.25 right, or 0.75 mono; 9 before and after it. */
const TWO_SOURCE = sourceOf({
  'takes/s0.wav': { channels: 2, samples: Float32Array.from({ length: 2 * 60_000 }, (_, i) => {
    if (i < 2 * 4800 || i >= 2 * 52_800) return 9;
    return i % 2 === 0 ? 0.5 : -0.25;
  }) },
  'takes/s1.wav': { channels: 1,
    samples: Float32Array.from({ length: 40_000 }, (_, n) => (n < 960 || n >= 29_760 ? 9 : 0.75)) },
});

describe('layPluginParts', () => {
  it('one part for each stretch of content between two holds', () => {
    expect(totalOf(TWO)).toBe(3650 * 48);
    expect(layPluginParts(TWO)).toEqual(TWO_PARTS);
  });

  it('a hold at the start or at the end of the content makes no empty part', () => {
    const input = inputOf(0, 0, 0, [{ sampleRate: 48_000, channels: 2, startSample: 10, contentSamples: 4800,
      holds: [{ atSample: 0, holdMs: 100 }, { atSample: 4800, holdMs: 300 }], gapMs: 0 }]);
    expect(layPluginParts(input)).toEqual([{ file: 'takes/s0.wav', sourceRate: 48_000, channels: 2, fromSample: 10,
      toSample: 4810, atSample: 4800, samples: 4800 }]);
  });

  it('source samples are counted at the rate of the recording', () => {
    const input = inputOf(0, 0, 0, [{ sampleRate: 44_100, channels: 2, startSample: 441, contentSamples: 44_100,
      holds: [{ atSample: 22_050, holdMs: 1000 }], gapMs: 0 }]);
    expect(layPluginParts(input).map((p) => [p.fromSample, p.toSample, p.atSample, p.samples])).toEqual([
      [441, 22_491, 0, 24_000], [22_491, 44_541, 72_000, 24_000],
    ]);
  });

  it('200 random timelines: every part between its two rounded absolute ends, no overlap, none after the end', () => {
    // Whole-number time, so the expected ends have no rounding of their own: a common multiple of the three rates.
    const UNITS_PER_S = 14_112_000;
    const UNITS_PER_MS = UNITS_PER_S / 1000;
    for (let seed = 1; seed <= 200; seed++) {
      const random = seededRandom(seed);
      const int = (from: number, to: number): number => from + Math.floor(random() * (to - from + 1));
      const planned = Array.from({ length: int(1, 64) }, (): Planned => {
        const sampleRate = [44_100, 48_000, 96_000][int(0, 2)] ?? 48_000;
        const contentSamples = int(sampleRate, 20 * sampleRate);
        const places = new Set(Array.from({ length: int(0, 4) }, () => int(1, contentSamples - 1)));
        return { sampleRate, channels: int(1, 2), startSample: int(0, 96_000), contentSamples,
          holds: [...places].sort((a, b) => a - b).map((atSample) => ({ atSample, holdMs: int(1, 5000) })),
          gapMs: random() < 0.5 ? 0 : int(1, 3000) };
      });
      const openingTitleMs = int(0, 1) * 3000;
      const firstMs = int(0, 5000);
      const input = inputOf(openingTitleMs, int(0, 1) * 4000, firstMs, planned);

      const expected: { from: number; to: number; fromSample: number; toSample: number }[] = [];
      let at = (openingTitleMs + firstMs) * UNITS_PER_MS;
      for (const p of planned) {
        let done = 0;
        for (const stop of [...p.holds, { atSample: p.contentSamples, holdMs: 0 }]) {
          const to = at + (stop.atSample - done) * (UNITS_PER_S / p.sampleRate);
          expected.push({ from: at, to, fromSample: p.startSample + done, toSample: p.startSample + stop.atSample });
          at = to + stop.holdMs * UNITS_PER_MS;
          done = stop.atSample;
        }
        at += p.gapMs * UNITS_PER_MS;
      }

      const parts = layPluginParts(input);
      expect(parts.map(({ fromSample, toSample }) => ({ fromSample, toSample })))
        .toEqual(expected.map(({ fromSample, toSample }) => ({ fromSample, toSample })));
      expected.forEach(({ from, to }, i) => {
        const { atSample = NaN, samples = NaN } = parts[i] ?? {};
        const next = parts[i + 1];
        // 1e-3 for an exact time in the middle between two samples.
        expect(Math.abs(atSample - (from * 48_000) / UNITS_PER_S)).toBeLessThanOrEqual(0.501);
        expect(Math.abs(atSample + samples - (to * 48_000) / UNITS_PER_S)).toBeLessThanOrEqual(0.501);
        expect(atSample + samples).toBeLessThanOrEqual(next?.atSample ?? totalOf(input));
        // Two segments without a gap between them touch.
        if (expected[i + 1]?.from === to) expect(next?.atSample).toBe(atSample + samples);
      });
    }
  });
});

describe('SC-013 the plugin stem', () => {
  it('the content range only, faded over 5 ms at every join, 0 everywhere else, mono in both channels', () => {
    const total = totalOf(TWO);
    const expected = new Float32Array(2 * total);
    for (const [at, length, left, right] of [
      [52_800, 19_200, 0.5, -0.25], [96_000, 28_800, 0.5, -0.25], [136_800, 28_800, 0.75, 0.75],
    ] as const) {
      for (let n = 0; n < length; n++) {
        expected.set([left * fadeAt(n, length), right * fadeAt(n, length)], 2 * (at + n));
      }
    }
    expectSamples(pluginBlock(TWO_PARTS, TWO_SOURCE, 0, total), expected);
  });

  it('an impulse in the content comes out at its own place', () => {
    const samples = new Float32Array(2 * 60_000);
    samples[2 * (4800 + 1000)] = 1; // left, 1000 samples into the content
    samples[2 * (24_000 + 2000) + 1] = -1; // right, 2000 samples after the place of the hold
    const source = sourceOf({ 'takes/s0.wav': { samples, channels: 2 } });
    const expected = new Float32Array(2 * totalOf(TWO));
    expected[2 * (52_800 + 1000)] = 1;
    expected[2 * (96_000 + 2000) + 1] = -1;
    expectSamples(pluginBlock(TWO_PARTS.slice(0, 2), source, 0, totalOf(TWO)), expected);
  });

  it('a recording of 44.1 kHz is read from its place in the converted file', () => {
    const part: PluginPart = { file: 'a', sourceRate: 44_100, channels: 1, fromSample: 441, toSample: 44_541,
      atSample: 100, samples: 48_000 };
    const samples = new Float32Array(60_000);
    samples[480 + 5000] = 1; // 441 source samples are 480 at 48 kHz
    const expected = new Float32Array(2 * 50_000);
    expected.set([1, 1], 2 * 5100);
    expectSamples(pluginBlock([part], sourceOf({ a: { samples, channels: 1 } }), 0, 50_000), expected);
  });

  // 200 samples of content, and 9 after them. A part's own last sample is faded to 0 anyway, so the part that asks for
  // 50 more shows that the samples after the content are 0 by themselves.
  it.each([201, 250])('a part of %i samples over 200 samples of content is 0 after the content', (asked) => {
    const samples = Float32Array.from({ length: 1000 }, (_, n) => (n < 300 ? 0.5 : 9));
    const part: PluginPart = { file: 'a', sourceRate: 48_000, channels: 1, fromSample: 100, toSample: 300, atSample: 0,
      samples: asked };
    const expected = new Float32Array(2 * asked);
    for (let n = 0; n < 200; n++) expected.fill(0.5 * fadeAt(n, asked), 2 * n, 2 * n + 2);
    expectSamples(pluginBlock([part], sourceOf({ a: { samples, channels: 1 } }), 0, asked), expected);
  });

  it.each([
    [1, 71_000, 73_000], // the end of the first part, at 72000
    [7, 50_000, 170_000],
    [48_000, 50_000, 170_000],
  ])('blocks of %i samples give the same stem', (size, from, to) => {
    const whole = pluginBlock(TWO_PARTS, TWO_SOURCE, from, to - from);
    const joined = new Float32Array(whole.length);
    for (let at = from; at < to; at += size) {
      joined.set(pluginBlock(TWO_PARTS, TWO_SOURCE, at, Math.min(size, to - at)), 2 * (at - from));
    }
    expect(whole.some((x) => x !== 0)).toBe(true);
    expectSamples(joined, whole);
  });
});

describe('SC-013 the mix', () => {
  const CURVE = [
    { atSample: 100, db: 0 }, { atSample: 200, db: -12 }, { atSample: 300, db: -12 }, { atSample: 400, db: 0 },
  ];
  const curveDbAt = (n: number): number => {
    if (n <= 100 || n >= 400) return 0;
    if (n < 200) return -0.12 * (n - 100);
    return n <= 300 ? -12 : -0.12 * (400 - n);
  };

  it('the voice stays at its place and gets its one gain, no fade and no lowering', () => {
    const voice = new Float32Array(2 * 500);
    for (let n = 150; n < 350; n++) voice.set([0.5, -0.25], 2 * n);
    const mixed = mixBlock(voice, new Float32Array(voice.length), { voiceDb: -6, pluginDb: 3 }, CURVE, 0);
    expectSamples(mixed, Array.from(voice, (x) => x * 10 ** (-6 / 20)));
  });

  it('two voice files whose levels differ by 6 dB still differ by 6 dB', () => {
    const voice = new Float32Array(2 * 400);
    voice.fill(0.5, 0, 200);
    voice.fill(0.5 * 10 ** (-6 / 20), 400, 600);
    const mixed = mixBlock(voice, new Float32Array(voice.length), { voiceDb: 4, pluginDb: null }, [], 0);
    expect(20 * Math.log10((mixed[0] ?? 0) / (mixed[400] ?? 0))).toBeCloseTo(6, 4);
  });

  it('the plugin gets its one gain and the curve, whose place counts from the block start', () => {
    const plugin = new Float32Array(2 * 500).fill(0.5);
    const expected = Array.from(plugin, (x, i) => x * 10 ** ((-3 + curveDbAt(Math.floor(i / 2))) / 20));
    const gains = { voiceDb: null, pluginDb: -3 };
    expectSamples(mixBlock(null, plugin, gains, CURVE, 0), expected);
    expectSamples(mixBlock(null, plugin.subarray(0, 2 * 250), gains, CURVE, 250), expected.slice(2 * 250));
  });

  it('voice and plugin are added, and a silent stem without a gain adds nothing', () => {
    const plugin = new Float32Array(20).fill(0.25);
    const voice = new Float32Array(20).fill(0.5);
    const silent = new Float32Array(20);
    expectSamples(mixBlock(voice, plugin, { voiceDb: 0, pluginDb: 0 }, [], 0), new Float32Array(20).fill(0.75));
    expectSamples(mixBlock(silent, plugin, { voiceDb: null, pluginDb: 0 }, [], 0), plugin);
    expectSamples(mixBlock(voice, silent, { voiceDb: 0, pluginDb: null }, [], 0), voice);
  });

  it.each([1, 7, 48_000])('blocks of %i samples give the same mix', (size) => {
    const random = seededRandom(7);
    const noise = (): Float32Array => Float32Array.from({ length: 2 * 600 }, () => random() - 0.5);
    const voice = noise();
    const plugin = noise();
    const gains = { voiceDb: 2, pluginDb: -5 };
    const joined = new Float32Array(voice.length);
    for (let at = 0; at < 600; at += size) {
      const cut = (stem: Float32Array): Float32Array => stem.subarray(2 * at, 2 * (at + size));
      joined.set(mixBlock(cut(voice), cut(plugin), gains, CURVE, at), 2 * at);
    }
    expectSamples(joined, mixBlock(voice, plugin, gains, CURVE, 0));
  });
});
