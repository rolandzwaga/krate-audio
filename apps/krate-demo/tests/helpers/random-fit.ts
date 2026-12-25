// Inputs of the video compositor without a project (specs/krate-demo-phase15/tasks.md T012): seeded random ones with
// gaps, holds, a lead-in, voices, estimates and recordings of several sizes, rates and latencies, one fixed one, and one
// from parts a test chooses. The fit comes from the real `layOut`, so its times are added up as in the application.

import { DEFAULT_RENDER_SETTINGS } from '../../src/assembly/constants.ts';
import type { AssemblyInput, EffectiveSettings, SegmentRecording, Size } from '../../src/assembly/index.ts';
import { layOut } from '../../src/narration/fit.ts';
import type { JudgedSegment } from '../../src/narration/fit.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { DemoFileSegment, NarrationEntry } from '../../src/validator/types.ts';
import { seededRandom } from './capture-frames.ts';

export interface FitInputOptions {
  /** Default `export`. */
  readonly profile?: AssemblyInput['profile'];
  /** Over the input's own settings. */
  readonly settings?: Partial<EffectiveSettings>;
}

/** One segment with its recording. Places in the content are samples after its first one, at `sampleRate`. */
export interface InputPart {
  /** Default `Segment <n>`. */
  readonly title?: string;
  readonly contentSamples: number;
  /** In time order, `[place, holdMs]`. Default none. */
  readonly holds?: readonly (readonly [number, number])[];
  /** The gap after the segment; ignored for the last one. Default 0. */
  readonly gapMs?: number;
  /** The voice's length; null is a segment without a voice, whose narration is an estimate. Default null. */
  readonly voiceMs?: number | null;
  /** Default `Text <n>.` */
  readonly text?: string;
  /** Default 960 x 600. */
  readonly videoSize?: Size;
  /** Default 60. */
  readonly frameRate?: number;
  /** Default 48000. */
  readonly sampleRate?: number;
  /** Default 2. */
  readonly channels?: number;
  /** Default 96000. */
  readonly startSample?: number;
  /** Default 0. */
  readonly preRollOffsetMs?: number;
}

/** A stand-in for a file's hash: 64 hexadecimal digits, different for every `n`. */
const sha = (n: number): string => n.toString(16).padStart(64, '0');

/** Segments `segment-1`, `segment-2`, ... that follow each other from `leadInMs` on. */
export function inputFromParts(parts: readonly InputPart[], leadInMs = 0, options: FitInputOptions = {}): AssemblyInput {
  const segments: DemoFileSegment[] = [];
  const narration: NarrationEntry[] = [];
  const judged: JudgedSegment[] = [];
  const recordings = new Map<string, SegmentRecording>();
  let startTimeMs = leadInMs;

  for (const [i, part] of parts.entries()) {
    const id = `segment-${String(i + 1)}`;
    const narrationSegmentId = `narration-${String(i + 1)}`;
    const { contentSamples, holds = [], voiceMs = null, sampleRate = 48_000, startSample = 96_000 } = part;
    const gapMs = i === parts.length - 1 ? 0 : (part.gapMs ?? 0);
    const msOf = (samples: number): number => (samples * 1000) / sampleRate;

    const segment: DemoFileSegment = {
      id, title: part.title ?? `Segment ${String(i + 1)}`, purpose: 'Test.', documentationReferences: [], startTimeMs,
      actions: [], narrationSegmentId,
    };
    segments.push(segment);
    narration.push({
      id: narrationSegmentId, demoSegmentId: id, text: part.text ?? `Text ${String(i + 1)}.`, estimatedDurationMs: 2000,
    });
    judged.push({
      segment, gapMs, contentMs: msOf(contentSamples),
      voice: voiceMs === null
        ? { narrationSegmentId, demoSegmentId: id, state: 'missing' }
        : { narrationSegmentId, demoSegmentId: id, state: 'current', sha256: sha(1000 + i), durationMs: voiceMs },
      missingMs: holds.reduce((ms, [, holdMs]) => ms + holdMs, 0),
      result: voiceMs === null ? 'no_voice' : 'fits',
      holds: holds.map(([place, holdMs]) => ({
        marker: place === contentSamples ? null : `marker-${String(place)}`, atContentMs: msOf(place), holdMs,
      })),
    });
    recordings.set(id, {
      video: { path: expectedPath('screen-recording', id), sha256: sha(2000 + i) },
      audio: { path: expectedPath('plugin-audio', id), sha256: sha(3000 + i) },
      videoSize: part.videoSize ?? { width: 960, height: 600 }, frameRate: part.frameRate ?? 60,
      sampleRate, channels: part.channels ?? 2,
      content: { startSample, endSample: startSample + contentSamples },
      preRollOffsetMs: part.preRollOffsetMs ?? 0,
    });
    startTimeMs += Math.round(msOf(contentSamples)) + gapMs;
  }

  const demo: AssemblyInput['demo'] = { title: 'The demonstration', pluginId: 'test-plugin', segments, narration };
  return {
    profile: options.profile ?? 'export',
    demo,
    fit: layOut({ schemaVersion: 1, pluginVersion: '1.0.0', targetDurationMs: 60_000, ...demo }, judged),
    recordings,
    settings: { ...DEFAULT_RENDER_SETTINGS, closingLines: ['Test Plugin', 'Test Vendor'], ...options.settings },
    narrationTrack: {
      path: options.profile === 'preview' ? 'render/preview-narration.wav' : expectedPath('narration-track', undefined),
      sha256: sha(1),
    },
  };
}

const SIZES: readonly Size[] = [
  { width: 960, height: 600 }, { width: 1100, height: 760 }, { width: 1280, height: 800 }, { width: 940, height: 608 },
  { width: 800, height: 1035 }, { width: 1440, height: 900 }, { width: 3840, height: 2160 },
];
const OUTPUT_SIZES: readonly Size[] = [
  { width: 1280, height: 720 }, { width: 1920, height: 1080 }, { width: 2560, height: 1440 },
];
const WORDS = ['the', 'filter', 'opens', 'slowly', 'while', 'its', 'envelope', 'follows', 'every', 'note', 'you', 'play.'];

/** 1 to 64 segments and random cards; the same seed gives the same input, `options` change nothing else in it. */
export function randomAssemblyInput(seed: number, options: FitInputOptions = {}): AssemblyInput {
  const random = seededRandom(seed);
  /** A whole number from `min` to `max`, both included. */
  const int = (min: number, max: number): number => min + Math.floor(random() * (max - min + 1));
  const chance = (share: number): boolean => random() < share;
  const pick = <T>(values: readonly T[]): T => values[int(0, values.length - 1)] as T;

  const parts = Array.from({ length: int(1, 64) }, (): InputPart => {
    const sampleRate = pick([44_100, 48_000, 96_000]);
    const contentSamples = int(Math.round(sampleRate * 0.3), sampleRate * 6);
    const voiced = chance(0.75);
    const places = new Set<number>();
    if (voiced) {
      if (chance(0.1)) places.add(0);
      for (let n = int(0, 2); n > 0; n -= 1) places.add(int(1, contentSamples - 1));
      if (chance(0.3)) places.add(contentSamples);
    }
    // One hold in ten is shorter than a frame.
    const holds = [...places].sort((a, b) => a - b)
      .map((place) => [place, chance(0.1) ? int(1, 15) : 1 + random() * 2999] as const);
    const lengthMs = holds.reduce((ms, [, holdMs]) => ms + holdMs, (contentSamples * 1000) / sampleRate);
    return {
      contentSamples, holds, sampleRate,
      gapMs: chance(0.4) ? int(1, 2000) : 0,
      voiceMs: voiced ? Math.floor(lengthMs * (0.3 + 0.7 * random())) : null,
      text: Array.from({ length: int(3, 40) }, () => pick(WORDS)).join(' '),
      videoSize: pick(SIZES), frameRate: pick([60, 60, 30]), channels: pick([1, 2]),
      startSample: int(sampleRate, sampleRate * 3), preRollOffsetMs: -250 + random() * 300,
    };
  });
  return inputFromParts(parts, chance(0.25) ? 0 : int(1, 5000), {
    ...options,
    settings: {
      openingTitleMs: int(0, 10_000), closingCardMs: int(0, 10_000),
      output: { size: pick(OUTPUT_SIZES), frameRate: pick([30, 60]), codec: 'h264' },
      ...options.settings,
    },
  });
}

/** SC-009's fixed case: no opening title, and a first segment at 2000 ms. */
export function fixedAssemblyInput(): AssemblyInput {
  return inputFromParts([
    { contentSamples: 144_000, holds: [[48_000, 500]], gapMs: 250, voiceMs: 3400, preRollOffsetMs: -198.19 },
    { contentSamples: 96_768, videoSize: { width: 1100, height: 760 }, channels: 1 },
  ], 2000, { settings: { openingTitleMs: 0 } });
}
