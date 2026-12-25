// The picture as pieces and the chapters (specs/krate-demo-phase15/plan.md section 3.3; spec SC-009, FR-024 to FR-027,
// FR-040, FR-041, FR-064; tasks.md T012). The expected values are worked out here from the fit, or written out by hand.

import { describe, expect, it } from 'vitest';

import type { AssemblyInput, Format, Piece, SegmentRecording } from '../../src/assembly/index.ts';
import { frameAt, layChapters, layPieces } from '../../src/assembly/timeline.ts';
import type { FitSegment } from '../../src/narration/index.ts';
import { fixedAssemblyInput, inputFromParts, randomAssemblyInput } from '../helpers/random-fit.ts';
import type { FitInputOptions, InputPart } from '../helpers/random-fit.ts';

const SEEDS = Array.from({ length: 200 }, (_, i) => i + 1);
const FRAME_RATES = [60, 30] as const;
/** For the binary fractions in the times. */
const EPSILON = 1e-6;

/** The export's profile and format at 60 fps, the preview's at 30. */
function lay(input: AssemblyInput, frameRate: 60 | 30): ReturnType<typeof layPieces> {
  const isExport = frameRate === 60;
  const format: Format = {
    ...(isExport ? input.settings.output.size : { width: 960, height: 540 }), frameRate,
    videoCodec: 'h264', videoPreset: 'medium', crf: 18, audioCodec: 'aac', audioRate: 48_000, audioBitRate: 256_000,
  };
  return layPieces({ ...input, profile: isExport ? 'export' : 'preview' }, format);
}

const segmentsOf = (input: AssemblyInput): readonly FitSegment[] => input.fit.items.filter((i) => i.kind === 'segment');
function recordingOf(input: AssemblyInput, segmentId: string): SegmentRecording {
  const recording = input.recordings.get(segmentId);
  if (recording === undefined) throw new Error(`no recording of ${segmentId}`);
  return recording;
}
const plannedMs = ({ fit, settings }: AssemblyInput): number =>
  settings.openingTitleMs + fit.durationMs + settings.closingCardMs;

/** What the video shows from `fromMs` to `toMs`, in exact time. `fromContent` and `toContent` are ms in the content. */
interface Stretch {
  readonly kind: Piece['kind']; readonly fromMs: number; readonly toMs: number;
  readonly segment: FitSegment | null; readonly fromContent: number; readonly toContent: number;
}

function stretchesOf(input: AssemblyInput): readonly Stretch[] {
  const stretches: Stretch[] = [];
  let now = 0;
  const add = (kind: Piece['kind'], lengthMs: number, segment: FitSegment | null, fromContent = 0): void => {
    const toContent = kind === 'run' ? fromContent + lengthMs : fromContent;
    if (lengthMs > 0) stretches.push({ kind, fromMs: now, toMs: now + lengthMs, segment, fromContent, toContent });
    now += lengthMs;
  };

  add('card', input.settings.openingTitleMs, null);
  let previous: FitSegment | null = null;
  for (const item of input.fit.items) {
    if (item.kind === 'gap') {
      add('held', item.lengthMs, previous, previous?.contentMs);
      continue;
    }
    if (previous === null) add('held', item.startMs, item);
    let content = 0;
    for (const hold of item.holds) {
      add('run', hold.atContentMs - content, item, content);
      add('held', hold.holdMs, item, hold.atContentMs);
      content = hold.atContentMs;
    }
    add('run', item.contentMs - content, item, content);
    previous = item;
  }
  add('card', input.settings.closingCardMs, null);
  return stretches;
}

/** The source frame that output frame `n` of a run shows, as FFmpeg's `fps` filter picks it (plan section 3.3). */
function shownFrame(run: Extract<Piece, { kind: 'run' }>, n: number, frameRate: number): number {
  let k = 0;
  while (Math.floor(((k + 1) * frameRate) / run.sourceFrameRate + 0.5) <= n) k += 1;
  return run.sourceFrom + Math.min(k, run.sourceFrames - 1);
}

/** Every bullet of SC-009 that is about pieces. */
function checkPieces(input: AssemblyInput, frameRate: 60 | 30): void {
  const { pieces, totalFrames } = lay(input, frameRate);
  const halfFrameMs = 500 / frameRate + EPSILON;

  // No gap, no overlap, no empty piece, and the sum is the total.
  let frame = 0;
  for (const piece of pieces) {
    expect(piece.fromFrame).toBe(frame);
    expect(piece.frames).toBeGreaterThan(0);
    frame += piece.frames;
  }
  expect(totalFrames).toBe(frame);
  expect(Math.abs((totalFrames * 1000) / frameRate - plannedMs(input))).toBeLessThanOrEqual(halfFrameMs);

  // The pieces are the exact stretches, each boundary rounded; a stretch that rounds to 0 frames has no piece.
  const round = (ms: number): number => Math.round((ms * frameRate) / 1000);
  const shown = stretchesOf(input).filter((s) => round(s.toMs) > round(s.fromMs));
  expect(pieces.map((p) => p.kind)).toEqual(shown.map((s) => s.kind));

  for (const [i, piece] of pieces.entries()) {
    const stretch = shown[i];
    if (stretch === undefined) throw new Error('unreachable: the lengths are equal');
    expect(Math.abs((piece.fromFrame * 1000) / frameRate - stretch.fromMs)).toBeLessThanOrEqual(halfFrameMs);
    expect(Math.abs(((piece.fromFrame + piece.frames) * 1000) / frameRate - stretch.toMs)).toBeLessThanOrEqual(halfFrameMs);
    if (piece.kind === 'card' || stretch.segment === null) continue;

    const recording = recordingOf(input, stretch.segment.segmentId);
    expect(piece.file).toBe(recording.video.path);
    expect(piece.sourceFrameRate).toBe(recording.frameRate);
    const sourceMs = 1000 / recording.frameRate;
    const contentStart = (recording.content.startSample * 1000) / recording.sampleRate + recording.preRollOffsetMs;
    const firstFrame = Math.round(contentStart / sourceMs);
    const lastFrame = Math.round((contentStart + stretch.segment.contentMs) / sourceMs) - 1;
    const frameOf = (contentMs: number): number =>
      Math.min(Math.round((contentStart + contentMs) / sourceMs), lastFrame);

    if (piece.kind === 'held') {
      expect(piece.sourceFrame).toBe(frameOf(stretch.fromContent));
      expect(piece.sourceFrame).toBeGreaterThanOrEqual(firstFrame);
      continue;
    }
    expect(piece.sourceFrom).toBe(frameOf(stretch.fromContent));
    expect(piece.sourceFrom).toBeGreaterThanOrEqual(firstFrame);
    expect(piece.sourceFrames).toBeGreaterThan(0);
    expect(piece.sourceFrom + piece.sourceFrames - 1).toBeLessThanOrEqual(lastFrame);
    // The run reaches the end of its stretch and does not pass it. The bounds are the sums of the roundings: half a
    // source frame at its start, half an output frame at each end, and in the filter a source frame less at most. The
    // last frame shown begins up to one output frame before the run's end.
    const outputMs = 1000 / frameRate;
    const lastShownMs = shownFrame(piece, piece.frames - 1, frameRate) * sourceMs - contentStart;
    expect(lastShownMs - stretch.toContent).toBeLessThanOrEqual((sourceMs + outputMs) / 2 + EPSILON);
    expect(lastShownMs - stretch.toContent).toBeGreaterThanOrEqual(-1.5 * (sourceMs + outputMs) - EPSILON);
  }
}

/** Every bullet of SC-009 that is about chapters. */
function checkChapters(input: AssemblyInput): void {
  const chapters = layChapters(input);
  const { openingTitleMs, closingCardMs } = input.settings;

  const starts = [
    ...(openingTitleMs > 0 ? [0] : []),
    ...segmentsOf(input).map((s, i) => openingTitleMs + (i === 0 ? 0 : s.startMs)),
    ...(closingCardMs > 0 ? [openingTitleMs + input.fit.durationMs] : []),
  ];
  expect(chapters).toHaveLength(starts.length);
  for (const [i, chapter] of chapters.entries()) {
    const nextMs = starts[i + 1] ?? plannedMs(input);
    expect(Math.abs(chapter.startMs - (starts[i] ?? NaN))).toBeLessThanOrEqual(0.5 + EPSILON);
    expect(Math.abs(chapter.endMs - nextMs)).toBeLessThanOrEqual(0.5 + EPSILON);
    expect(chapter.endMs).toBeGreaterThan(chapter.startMs);
    expect(chapter.startMs).toBe(i === 0 ? 0 : chapters[i - 1]?.endMs);
    expect(Number.isInteger(chapter.startMs) && Number.isInteger(chapter.endMs)).toBe(true);
  }
}

describe('frameAt', () => {
  it('rounds to the nearest frame', () => {
    expect([0, 8, 9, 2016, 2025].map((ms) => frameAt(ms, 60))).toEqual([0, 0, 1, 121, 122]);
    expect([0, 16, 17, 2016, 2025].map((ms) => frameAt(ms, 30))).toEqual([0, 0, 1, 60, 61]);
  });
});

describe('SC-009: 200 random fits', () => {
  it('hold every case the checks are about', () => {
    const inputs = SEEDS.map((seed) => randomAssemblyInput(seed));
    const segments = inputs.map(segmentsOf);
    const holds = segments.flat().flatMap((s) => s.holds.map((h) => ({ ...h, contentMs: s.contentMs })));
    const leadIns = segments.map((s) => s[0]?.startMs ?? 0);
    expect(Math.max(...segments.map((s) => s.length))).toBe(64);
    expect(Math.min(...leadIns)).toBe(0);
    expect(Math.max(...leadIns)).toBeGreaterThan(4000);
    expect(inputs.some((i) => i.fit.items.some((item) => item.kind === 'gap'))).toBe(true);
    expect(holds.some((h) => h.atContentMs === 0)).toBe(true);
    expect(holds.some((h) => h.atContentMs === h.contentMs)).toBe(true);
    expect(holds.some((h) => h.holdMs < 8)).toBe(true);
    expect(new Set(segments.flat().map((s) => s.narration.source))).toEqual(new Set(['voice', 'estimate']));
  });

  const cards: readonly (readonly [string, FitInputOptions])[] = [
    ['random cards', {}],
    ['closingCardMs 0', { settings: { closingCardMs: 0 } }],
    ['both cards 0', { settings: { openingTitleMs: 0, closingCardMs: 0 } }],
  ];
  describe.each(cards)('%s', (_name, options) => {
    it.each(FRAME_RATES)('the pieces cover the video at %i fps', (frameRate) => {
      for (const seed of SEEDS) checkPieces(randomAssemblyInput(seed, options), frameRate);
    });

    it('the chapters cover the video', () => {
      for (const seed of SEEDS) checkChapters(randomAssemblyInput(seed, options));
    });
  });

  it.each(FRAME_RATES)('narrations and chapters start and end within half a frame at %i fps', (frameRate) => {
    for (const seed of SEEDS) {
      const input = randomAssemblyInput(seed);
      const t0 = input.settings.openingTitleMs;
      const times = [
        ...segmentsOf(input).flatMap(({ narration }) => [t0 + narration.startMs, t0 + narration.endMs]),
        ...layChapters(input).flatMap((c) => [c.startMs, c.endMs]),
      ];
      for (const ms of times) {
        expect(Math.abs((frameAt(ms, frameRate) * 1000) / frameRate - ms)).toBeLessThanOrEqual(500 / frameRate + EPSILON);
      }
    }
  });

  it.each(FRAME_RATES)('every shift is the length of the opening title at %i fps', (frameRate) => {
    for (const seed of SEEDS) {
      // 3000 ms is a whole number of frames at both rates, so the shift is exact.
      const without = randomAssemblyInput(seed, { settings: { openingTitleMs: 0 } });
      const withTitle = randomAssemblyInput(seed, { settings: { openingTitleMs: 3000 } });
      const frames = 3 * frameRate;
      const [title, ...rest] = lay(withTitle, frameRate).pieces;
      expect(title).toEqual({ kind: 'card', fromFrame: 0, frames });
      expect(rest).toEqual(lay(without, frameRate).pieces.map((p) => ({ ...p, fromFrame: p.fromFrame + frames })));
      expect(layChapters(withTitle).slice(1)).toEqual(
        layChapters(without).map((c) => ({ ...c, startMs: c.startMs + 3000, endMs: c.endMs + 3000 })));
    }
  });

  it.each(FRAME_RATES)('the lead-in is one held piece of the first content frame at %i fps', (frameRate) => {
    let leadIns = 0;
    for (const seed of SEEDS) {
      const input = randomAssemblyInput(seed, { settings: { openingTitleMs: 3000 } });
      const first = segmentsOf(input)[0];
      if (first === undefined || first.startMs < 100) continue;
      leadIns += 1;
      const recording = recordingOf(input, first.segmentId);
      const contentStart = (recording.content.startSample * 1000) / recording.sampleRate + recording.preRollOffsetMs;
      expect(lay(input, frameRate).pieces[1]).toMatchObject({
        kind: 'held', file: recording.video.path, fromFrame: 3 * frameRate,
        frames: Math.round((first.startMs * frameRate) / 1000),
        sourceFrame: Math.round((contentStart * recording.frameRate) / 1000),
      });
      const chapter = layChapters(input)[1];
      expect(chapter?.startMs).toBe(3000);
      expect(chapter?.endMs).toBeGreaterThan(3000 + first.startMs);
    }
    expect(leadIns).toBeGreaterThan(100);
  });
});

describe('SC-009: no opening title and a first segment at 2000 ms', () => {
  it.each(FRAME_RATES)('passes the same checks at %i fps', (frameRate) => {
    checkPieces(fixedAssemblyInput(), frameRate);
    checkChapters(fixedAssemblyInput());
  });

  it('gives these pieces at 60 fps', () => {
    // Content of segment 1: from 2000 - 198.19 = 1801.81 ms of the recording, frames 108 to 287 (4801.81 ms is 288).
    // Content of segment 2: from 2000 ms, frames 120 to 240 (4016 ms is 241).
    const one = {
      file: 'media/segments/segment-1/screen-recording.mkv', sourceFrameRate: 60,
      placement: { x: 240, y: 90, width: 1440, height: 900 },
    };
    const two = {
      file: 'media/segments/segment-2/screen-recording.mkv', sourceFrameRate: 60,
      placement: { x: 410, y: 160, width: 1100, height: 760 },
    };
    expect(lay(fixedAssemblyInput(), 60)).toEqual({
      pieces: [
        { kind: 'held', fromFrame: 0, frames: 120, ...one, sourceFrame: 108 },
        { kind: 'run', fromFrame: 120, frames: 60, ...one, sourceFrom: 108, sourceFrames: 60 },
        { kind: 'held', fromFrame: 180, frames: 30, ...one, sourceFrame: 168 },
        { kind: 'run', fromFrame: 210, frames: 120, ...one, sourceFrom: 168, sourceFrames: 120 },
        { kind: 'held', fromFrame: 330, frames: 15, ...one, sourceFrame: 287 },
        { kind: 'run', fromFrame: 345, frames: 121, ...two, sourceFrom: 120, sourceFrames: 121 },
        { kind: 'card', fromFrame: 466, frames: 240 },
      ],
      totalFrames: 706,
    });
  });

  it('gives these chapters: the lead-in and the gap belong to segment 1', () => {
    expect(layChapters(fixedAssemblyInput())).toEqual([
      { title: 'Segment 1', startMs: 0, endMs: 5750 },
      { title: 'Segment 2', startMs: 5750, endMs: 7766 },
      { title: 'Test Plugin', startMs: 7766, endMs: 11_766 },
    ]);
  });

  it('places the picture in the preview canvas for a preview', () => {
    const run = lay(fixedAssemblyInput(), 30).pieces.find((p) => p.kind === 'run');
    expect(run).toMatchObject({ placement: { x: 122, y: 46, width: 716, height: 448 } });
  });
});

describe('boundaries', () => {
  it('a boundary is rounded from its absolute time', () => {
    // 1008.375 ms is 60.5 frames and a little: lengths rounded one by one would put segment 64 at frame 4023.
    const input = inputFromParts(Array.from({ length: 64 }, (): InputPart => ({ contentSamples: 48_402 })));
    const lastSegment = (frameRate: 60 | 30): readonly (number | undefined)[] => {
      const { pieces } = lay(input, frameRate);
      expect(pieces.map((p) => p.kind)).toEqual(['card', ...Array.from({ length: 64 }, () => 'run'), 'card']);
      return [pieces[64]?.fromFrame, pieces[65]?.fromFrame];
    };
    expect(lastSegment(60)).toEqual([3992, 4052]); // 66527.625 ms and 67536 ms
    expect(lastSegment(30)).toEqual([1996, 2026]);
  });

  it('the first source frame uses the pre-roll offset', () => {
    // The content starts at sample 96000, which is 2000 ms, so without the offset it would be frame 120 at 60 fps.
    const firstFrame = (preRollOffsetMs: number, frameRate = 60): number | undefined => {
      const run = lay(inputFromParts([{ contentSamples: 96_000, preRollOffsetMs, frameRate }]), 60).pieces[1];
      return run?.kind === 'run' ? run.sourceFrom : undefined;
    };
    expect(firstFrame(-198.19)).toBe(108); // 1801.81 ms is frame 108.11
    expect(firstFrame(-112.85)).toBe(113); // 1887.15 ms is frame 113.23
    expect(firstFrame(-156.4)).toBe(111); // 1843.6 ms is frame 110.62
    expect(firstFrame(-156.4, 30)).toBe(55); // 1843.6 ms is frame 55.31
  });

  it('no source frame lies outside the content', () => {
    // 0.4 s of content at 60 fps are frames 120 to 143: a hold and a gap at its end show 143, never 144.
    const input = inputFromParts(
      [{ contentSamples: 19_200, holds: [[0, 200], [19_200, 700]], voiceMs: 900, gapMs: 300 }, { contentSamples: 48_000 }], 500);
    const shown = lay(input, 60).pieces.slice(1, 6).map((p) =>
      p.kind === 'card' ? [] : p.kind === 'held' ? [p.sourceFrame] : [p.sourceFrom, p.sourceFrom + p.sourceFrames - 1]);
    expect(shown).toEqual([[120], [120], [120, 143], [143], [143]]);
  });

  it('a hold that rounds to 0 frames has no piece, and the total still follows the absolute times', () => {
    const input = inputFromParts([{ contentSamples: 48_000, holds: [[24_000, 5]], voiceMs: 1000 }], 0,
      { settings: { openingTitleMs: 0, closingCardMs: 0 } });
    const { pieces, totalFrames } = lay(input, 60);
    expect(pieces.map((p) => [p.kind, p.fromFrame, p.frames])).toEqual([['run', 0, 30], ['run', 30, 30]]);
    expect(totalFrames).toBe(60);
  });
});

describe('chapters', () => {
  it('2016 ms stays 2016 ms in the chapters at 60 and at 30 fps', () => {
    const input = inputFromParts([{ contentSamples: 96_768 }], 0, { settings: { openingTitleMs: 0, closingCardMs: 0 } });
    expect(FRAME_RATES.map((frameRate) => lay(input, frameRate).totalFrames)).toEqual([121, 60]);
    for (const profile of ['export', 'preview'] as const) {
      expect(layChapters({ ...input, profile })).toEqual([{ title: 'Segment 1', startMs: 0, endMs: 2016 }]);
    }
  });

  const titles = (input: AssemblyInput): readonly string[] => layChapters(input).map((c) => c.title);
  const twoSegments = (options: FitInputOptions = {}): AssemblyInput =>
    inputFromParts([{ contentSamples: 48_000, title: 'Morph' }, { contentSamples: 48_000, title: '' }], 0, options);

  it('are named after the title, the segments and the first closing line', () => {
    expect(titles(twoSegments())).toEqual(['The demonstration', 'Morph', 'segment-2', 'Test Plugin']);
  });

  it('are named after the plugin when a card has no text', () => {
    const input = twoSegments({ settings: { closingLines: [] } });
    expect(titles({ ...input, demo: { ...input.demo, title: '' } }))
      .toEqual(['test-plugin', 'Morph', 'segment-2', 'test-plugin']);
  });

  it('leave out a card of length 0', () => {
    expect(titles(twoSegments({ settings: { openingTitleMs: 0 } }))).toEqual(['Morph', 'segment-2', 'Test Plugin']);
    expect(titles(twoSegments({ settings: { closingCardMs: 0 } }))).toEqual(['The demonstration', 'Morph', 'segment-2']);
  });
});
