// Opt-in, never a gate case: SC-021 and the frames of SC-028, the drawn texts and the chapters of a finished video with
// the real FFmpeg (specs/krate-demo-phase15/tasks.md T035; plan section 7.2). Collected only by vitest.assembly.config.ts
// (`npm run test:assembly`). A pixel differs from the background when it is more than 8 of 255 code values away (R6).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { beforeEach, describe, expect, it } from 'vitest';

import { srtText } from '../../src/assembly/cues.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { Assembly, EffectiveSettings, Placement, TextRole } from '../../src/assembly/index.ts';
import type { FitInputOptions } from '../helpers/random-fit.ts';
import { realTools } from './media.ts';
import type { RealTools } from './media.ts';
import { changedPixels, lumaFrames, readFrameNumber } from './read-back.ts';
import type { LumaFrame } from './read-back.ts';
import { probeVideo, renderVideo, sharedDir, writeToneProject } from './tones.ts';
import type { RenderedVideo, ToneProject } from './tones.ts';

const dir = sharedDir();
let tools: RealTools = { ffmpeg: '', ffprobe: '' };

// In beforeEach and not beforeAll: Vitest reports the cases behind a failed beforeAll as skipped.
beforeEach(() => {
  tools = realTools();
});

// ---- The project ----------------------------------------------------------------------------------------------------

/** Every character that means something to ASS, to a filter or to `ffmetadata`. */
const SPECIAL = '= ; # \\ é {\\an8}';
const TITLES = {
  opening: `Two sweeps ${SPECIAL}`,
  segments: [`Cutoff ${SPECIAL}`, `Resonance ${SPECIAL}`, `Envelope ${SPECIAL}`],
  closing: `The end ${SPECIAL}`,
} as const;
const SETTINGS: Partial<EffectiveSettings> = {
  openingTitleMs: 1000, closingCardMs: 1000, sectionTitleMs: 4000, closingLines: [TITLES.closing, 'Test Vendor'],
};

/** One segment on the video's timeline, in ms. */
interface Times { readonly startMs: number; readonly endMs: number; readonly voiceEndMs: number }
/**
 * The video's timeline, in ms, written out so that it does not come from the code under test: opening title to 1000,
 * lead-in to 1500, the three segments with a gap from 8517 to 9217, closing card from 11233 to 12233.
 */
const SEGMENTS: readonly Times[] = [
  { startMs: 1500, endMs: 6517, voiceEndMs: 5750 }, // longer than the 4000 ms of its title
  { startMs: 6517, endMs: 8517, voiceEndMs: 7917 }, // 2000 ms, so its title ends with it
  { startMs: 9217, endMs: 11_233, voiceEndMs: 10_517 },
];
const OPENING_END_MS = 1000;
const CLOSING_START_MS = 11_233;
const END_MS = 12_233;
const SECTION_TITLE_MS = 4000;
const FADE_MS = 200;

const frameAt = (ms: number, frameRate = 60): number => Math.round((ms * frameRate) / 1000);

interface Canvas { readonly picture: Placement; readonly titleBand: Placement; readonly subtitleBand: Placement }
/** DS7, for a recording of 960 x 600. */
const EXPORT: Canvas = {
  picture: { x: 240, y: 90, width: 1440, height: 900 },
  titleBand: { x: 0, y: 0, width: 1920, height: 90 },
  subtitleBand: { x: 0, y: 990, width: 1920, height: 90 },
};
const PREVIEW: Canvas = {
  picture: { x: 122, y: 46, width: 716, height: 448 },
  titleBand: { x: 0, y: 0, width: 960, height: 45 },
  subtitleBand: { x: 0, y: 495, width: 960, height: 45 },
};

/**
 * R6's limit of 8 belongs to a plain picture (plan sections 1.1 and 12.1). With the moving curves of media.ts the encoder
 * alone put the subtitle band's first row 9 away from the background, in 2 of 614 frames without a subtitle.
 */
const PLAIN = { withoutCurves: true } as const;

let written: Promise<ToneProject> | undefined;
const project = (): Promise<ToneProject> => (written ??= writeToneProject(tools, path.join(dir(), 'texts'), {
  ...PLAIN, title: TITLES.opening, leadInMs: 500,
  parts: [
    { title: TITLES.segments[0], contentMs: 5017, voiceMs: 4250,
      text: 'First the cutoff opens slowly, and every overtone above it comes in one after the other. Then it closes '
        + 'again at the same speed, so you hear the same thing backwards. At the end only the lowest tone is left.' },
    { title: TITLES.segments[1], contentMs: 2000, gapMs: 700, voiceMs: 1400, text: 'More resonance.' },
    { title: TITLES.segments[2], contentMs: 2016, voiceMs: 1300, text: `The envelope ${SPECIAL} moves both.` },
  ],
}));

const videos = new Map<string, Promise<RenderedVideo>>();
/** Each video is rendered once for the whole file. */
function videoOf(name: string, profile: 'export' | 'preview', settings: Partial<EffectiveSettings>): Promise<RenderedVideo> {
  const known = videos.get(name);
  if (known !== undefined) return known;
  const options: FitInputOptions = { profile, settings: { ...SETTINGS, ...settings } };
  const made = project().then((p) => renderVideo(tools, p, name, options));
  videos.set(name, made);
  return made;
}
const withAllTexts = (): Promise<RenderedVideo> => videoOf('all-texts', 'export', {});
const withoutSubtitles = (): Promise<RenderedVideo> => videoOf('no-subtitles', 'export', { drawSubtitles: false });
/** The cards still have their texts. */
const withoutBandTexts = (): Promise<RenderedVideo> =>
  videoOf('no-band-texts', 'export', { drawSubtitles: false, sectionTitleMs: 0 });

// ---- Reading the frames ---------------------------------------------------------------------------------------------

/**
 * Two encodes of one picture were at most 22 code values apart (measured with these recordings). Drawn text is 40 away from
 * the brightest part of the picture and further from the rest.
 */
const OVER_PICTURE = 32;
/** In a band: half the way from the background to the white of a text, whose sharp edges two encodes draw differently. */
const IN_BAND = 100;

/** How many pixels of `rect` differ between two frames by more than `limit`. */
function drawnPixels(a: Uint8Array, b: Uint8Array, stride: number, rect: Placement, limit: number): number {
  let count = 0;
  for (let y = rect.y; y < rect.y + rect.height; y += 1) {
    for (let i = y * stride + rect.x; i < y * stride + rect.x + rect.width; i += 1) {
      if (Math.abs((a[i] ?? 0) - (b[i] ?? 0)) > limit) count += 1;
    }
  }
  return count;
}

interface FrameFacts {
  /** Pixels that differ from the background. */
  readonly all: number; readonly title: number; readonly subtitle: number;
  readonly number: number | null;
  /** The share of the picture's plain left edge that differs from the background: 1 with a picture, 0 without. */
  readonly edge: number;
  /** Whether the subtitle band is another one than in the frame before. */
  readonly subtitleChanged: boolean;
}

async function readFacts(file: string, { picture, titleBand, subtitleBand }: Canvas): Promise<readonly FrameFacts[]> {
  // The frame number and the colours start at 5 % of the width.
  const edge: Placement = { x: picture.x + 10, y: picture.y + 10, width: Math.round(picture.width * 0.05) - 20,
    height: picture.height - 20 };
  const facts: FrameFacts[] = [];
  let before: Uint8Array | undefined;
  for await (const frame of lumaFrames(tools, file)) {
    const band = frame.y.slice(subtitleBand.y * frame.width, (subtitleBand.y + subtitleBand.height) * frame.width);
    facts.push({
      all: changedPixels(frame, { x: 0, y: 0, width: frame.width, height: frame.height }).count,
      title: changedPixels(frame, titleBand).count,
      subtitle: changedPixels(frame, subtitleBand).count,
      number: readFrameNumber(frame, picture),
      edge: changedPixels(frame, edge).count / (edge.width * edge.height),
      subtitleChanged: before !== undefined
        && drawnPixels(band, before, frame.width, { ...subtitleBand, y: 0 }, IN_BAND) > 0,
    });
    before = band;
  }
  return facts;
}

let read: Promise<readonly FrameFacts[]> | undefined;
/** Of the video with all texts. */
const factsWithAllTexts = (): Promise<readonly FrameFacts[]> =>
  (read ??= withAllTexts().then(({ file }) => readFacts(file, EXPORT)));

/** The frames from `from` up to `to`, not included, for which `holds` is false; there must be some frames to check. */
function framesWithout<T>(frames: readonly T[], from: number, to: number, holds: (frame: T) => boolean): readonly number[] {
  expect(to).toBeGreaterThan(from);
  expect(frames.length).toBeGreaterThanOrEqual(to);
  return frames.slice(from, to).flatMap((frame, i) => (holds(frame) ? [] : [from + i]));
}

const showsPicture = ({ number, edge }: FrameFacts): boolean => number !== null && edge === 1;
const showsCard = ({ number, edge, all }: FrameFacts): boolean => number === null && edge === 0 && all > 0;

/** Both videos frame by frame; they must have equally many. */
async function* framePairs(first: string, second: string): AsyncGenerator<readonly [LumaFrame, LumaFrame]> {
  const others = lumaFrames(tools, second);
  try {
    for await (const frame of lumaFrames(tools, first)) {
      const other = await others.next();
      if (other.done === true) throw new Error(`${second} has fewer frames than ${first}`);
      yield [frame, other.value];
    }
    if ((await others.next()).done !== true) throw new Error(`${second} has more frames than ${first}`);
  } finally {
    await others.return(undefined);
  }
}

/** The cues of one narration. */
const cuesOf = ({ cues }: Assembly, segment: number): Assembly['cues'] =>
  cues.filter((cue) => cue.narrationSegmentId === `narration-${String(segment + 1)}`);

// ---- The cases ------------------------------------------------------------------------------------------------------

describe('SC-021 texts and chapters', () => {
  it('chapters are within 1 ms and have the titles of the input', async () => {
    const { chapters } = await probeVideo(tools, (await withAllTexts()).file);
    // The first segment's chapter holds the lead-in, and the gap belongs to the segment before it.
    const expected = [
      { title: TITLES.opening, startMs: 0, endMs: OPENING_END_MS },
      { title: TITLES.segments[0], startMs: OPENING_END_MS, endMs: 6517 },
      { title: TITLES.segments[1], startMs: 6517, endMs: 9217 },
      { title: TITLES.segments[2], startMs: 9217, endMs: CLOSING_START_MS },
      { title: TITLES.closing, startMs: CLOSING_START_MS, endMs: END_MS },
    ];
    expect(chapters.map(({ tags }) => tags?.title)).toEqual(expected.map(({ title }) => title));
    for (const [i, { startMs, endMs }] of expected.entries()) {
      expect(Math.abs(Number(chapters[i]?.start_time) * 1000 - startMs)).toBeLessThanOrEqual(1);
      expect(Math.abs(Number(chapters[i]?.end_time) * 1000 - endMs)).toBeLessThanOrEqual(1);
    }
  });

  it('the cards show text and no picture, from their first to their last frame', async () => {
    const facts = await factsWithAllTexts();
    expect(facts).toHaveLength(frameAt(END_MS));
    expect(framesWithout(facts, 0, frameAt(OPENING_END_MS), showsCard)).toEqual([]);
    expect(framesWithout(facts, frameAt(OPENING_END_MS), frameAt(CLOSING_START_MS), showsPicture)).toEqual([]);
    expect(framesWithout(facts, frameAt(CLOSING_START_MS), frameAt(END_MS), showsCard)).toEqual([]);
  });

  it('a section title is in its band for its time only, and ends with a shorter segment', async () => {
    const facts = await factsWithAllTexts();
    const empty = ({ title }: FrameFacts): boolean => title === 0;
    const fade = frameAt(FADE_MS);
    let emptyFrom = 0;
    for (const { startMs, endMs } of SEGMENTS) {
      const from = frameAt(startMs);
      const to = frameAt(Math.min(startMs + SECTION_TITLE_MS, endMs));
      // From the title before it, or the start of the video, up to the frame before this one.
      expect(framesWithout(facts, emptyFrom, from, empty)).toEqual([]);
      expect(framesWithout(facts, from + fade, to - fade, (frame) => !empty(frame))).toEqual([]);
      emptyFrom = to;
    }
    expect(framesWithout(facts, emptyFrom, facts.length, empty)).toEqual([]);

    // The titles take no time of their own.
    const video = (await probeVideo(tools, (await withoutBandTexts()).file)).streams
      .find((stream) => stream['codec_type'] === 'video');
    expect(video?.['nb_read_frames']).toBe(String(facts.length));
  });

  it('subtitles are in their band for the time of the narration, and change with every cue', async () => {
    const { assembly } = await withAllTexts();
    const facts = await factsWithAllTexts();
    const empty = ({ subtitle }: FrameFacts): boolean => subtitle === 0;
    let emptyFrom = 0;
    for (const [i, { startMs, voiceEndMs }] of SEGMENTS.entries()) {
      const cues = cuesOf(assembly, i);
      expect(cues[0]?.startMs).toBe(startMs);
      expect(cues.at(-1)?.endMs).toBe(voiceEndMs);

      const from = frameAt(startMs);
      const to = frameAt(voiceEndMs);
      expect(framesWithout(facts, emptyFrom, from, empty)).toEqual([]);
      expect(framesWithout(facts, from, to, (frame) => !empty(frame))).toEqual([]);
      emptyFrom = to;

      // One change at each boundary between two cues, within one frame of it, and none elsewhere.
      const boundaries = cues.slice(1).map((cue) => frameAt(cue.startMs));
      const changes = facts.flatMap((frame, at) => (at > from && at < to && frame.subtitleChanged ? [at] : []));
      expect(changes).toHaveLength(boundaries.length);
      for (const [k, boundary] of boundaries.entries()) {
        expect(Math.abs((changes[k] ?? Number.MAX_VALUE) - boundary)).toBeLessThanOrEqual(1);
      }
    }
    expect(framesWithout(facts, emptyFrom, facts.length, empty)).toEqual([]);
    expect(cuesOf(assembly, 0).length).toBeGreaterThanOrEqual(3); // so there were boundaries to look at
  });

  it('no section title and no subtitle is drawn over the picture', async () => {
    const all = await withAllTexts();
    const none = await withoutBandTexts();
    const { picture, titleBand, subtitleBand } = EXPORT;
    const drawn: number[] = [];
    let controls = 0;
    let i = 0;
    for await (const [frame, plain] of framePairs(all.file, none.file)) {
      if (i >= frameAt(OPENING_END_MS) && i < frameAt(CLOSING_START_MS)) {
        if (drawnPixels(frame.y, plain.y, frame.width, picture, OVER_PICTURE) > 0) drawn.push(i);
      }
      if (i === frameAt(3000)) {
        // The control: each band's text, moved over the picture, is seen there.
        for (const [band, y] of [[titleBand, picture.y], [subtitleBand, picture.y + picture.height - 90]] as const) {
          const moved = Uint8Array.from(frame.y);
          moved.copyWithin(y * frame.width, band.y * frame.width, (band.y + band.height) * frame.width);
          const text = { ...picture, y, height: band.height };
          // Against the empty band moved the same way, so that only the text can differ.
          const empty = Uint8Array.from(plain.y);
          empty.copyWithin(y * frame.width, band.y * frame.width, (band.y + band.height) * frame.width);
          if (drawnPixels(moved, empty, frame.width, text, OVER_PICTURE) > 0) controls += 1;
        }
      }
      i += 1;
    }
    expect(i).toBe(frameAt(END_MS));
    expect(drawn).toEqual([]);
    expect(controls).toBe(2);
  });

  it('a title of 128 letters W stays inside its card and its band, and none of it is lost', async () => {
    const title = 'W'.repeat(128);
    const wide = await writeToneProject(tools, path.join(dir(), 'wide'),
      { ...PLAIN, title, parts: [{ title, contentMs: 2000, voiceMs: 1000 }] });
    const settings: Partial<EffectiveSettings> = {
      openingTitleMs: 1000, closingCardMs: 500, sectionTitleMs: SECTION_TITLE_MS, drawSubtitles: false };
    let drawnText = '';
    const { file } = await renderVideo(tools, wide, 'wide', { settings }, {
      ...nodeRenderFs,
      writeFile: (target, data) => {
        if (path.basename(target) === 'text.ass') drawnText = typeof data === 'string' ? data : Buffer.from(data).toString();
        return nodeRenderFs.writeFile(target, data);
      },
    });
    const untitled = await renderVideo(tools, wide, 'untitled', { settings: { ...settings, sectionTitleMs: 0 } });

    /** The text of the only event with this style, without its override block and its line breaks. */
    const textOf = (role: TextRole): string => {
      const events = drawnText.split('\n').filter((line) => line.startsWith('Dialogue:') && line.split(',')[3] === role);
      expect(events).toHaveLength(1);
      return (events[0] ?? '').split(',').slice(9).join(',').replace(/^\{[^}]*\}/, '').replaceAll('\\N', '');
    };
    expect(textOf('opening_title')).toBe(title);
    expect(textOf('section_title')).toBe(title);

    /** Whether something is drawn, and nothing at the edge of `rect`, where it would be cut off. */
    const inside = (frame: LumaFrame, rect: Placement): boolean => {
      const { box } = changedPixels(frame, rect);
      return box !== null && box.x > rect.x && box.y > rect.y && box.x + box.width < rect.x + rect.width
        && box.y + box.height < rect.y + rect.height;
    };
    const { picture, titleBand, subtitleBand } = EXPORT;
    const besidePicture: readonly Placement[] = [
      { x: 0, y: picture.y, width: picture.x, height: picture.height },
      { x: picture.x + picture.width, y: picture.y, width: 1920 - picture.x - picture.width, height: picture.height },
      subtitleBand,
    ];
    const [cardEnd, titleEnd, fade] = [frameAt(1000), frameAt(3000), frameAt(FADE_MS)];
    const wrong: number[] = [];
    let i = 0;
    for await (const [frame, plain] of framePairs(file, untitled.file)) {
      if (i < cardEnd) {
        if (!inside(frame, { x: 0, y: 0, width: frame.width, height: frame.height })) wrong.push(i);
      } else if (i < titleEnd) {
        const outside = besidePicture.some((rect) => changedPixels(frame, rect).count > 0)
          || drawnPixels(frame.y, plain.y, frame.width, picture, OVER_PICTURE) > 0;
        const fullyShown = i >= cardEnd + fade && i < titleEnd - fade;
        if (outside || (fullyShown && !inside(frame, titleBand))) wrong.push(i);
      }
      i += 1;
    }
    expect(i).toBe(frameAt(3500));
    expect(wrong).toEqual([]);
  });
});

describe('SC-028 subtitles off', () => {
  it('the export has an empty subtitle band and is otherwise unchanged, and the SRT text is the same', async () => {
    const all = await withAllTexts();
    const off = await withoutSubtitles();
    expect(srtText(all.assembly.cues)).not.toBe('');
    expect(Buffer.from(srtText(off.assembly.cues))).toEqual(Buffer.from(srtText(all.assembly.cues)));
    expect((JSON.parse(fs.readFileSync(off.assemblyFile, 'utf8')) as Assembly).settings.drawSubtitles).toBe(false);

    const { picture, titleBand, subtitleBand } = EXPORT;
    const subtitled: number[] = [];
    const changed: number[] = [];
    let i = 0;
    for await (const [frame, before] of framePairs(off.file, all.file)) {
      if (i >= frameAt(OPENING_END_MS) && i < frameAt(CLOSING_START_MS)) {
        if (changedPixels(frame, subtitleBand).count > 0) subtitled.push(i);
        const differs = (rect: Placement, limit: number): boolean =>
          drawnPixels(frame.y, before.y, frame.width, rect, limit) > 0;
        if (differs(titleBand, IN_BAND) || differs(picture, OVER_PICTURE)) changed.push(i);
      }
      i += 1;
    }
    expect(i).toBe(frameAt(END_MS));
    expect(subtitled).toEqual([]);
    expect(changed).toEqual([]);
  });

  it('the preview has an empty subtitle band too', async () => {
    const off = await videoOf('preview-no-subtitles', 'preview', { drawSubtitles: false });
    expect((JSON.parse(fs.readFileSync(off.assemblyFile, 'utf8')) as Assembly).settings.drawSubtitles).toBe(false);
    expect(srtText(off.assembly.cues)).toBe(srtText((await withAllTexts()).assembly.cues));

    const facts = await readFacts(off.file, PREVIEW);
    const [from, to] = [frameAt(OPENING_END_MS, 30), frameAt(CLOSING_START_MS, 30)];
    expect(facts).toHaveLength(frameAt(END_MS, 30));
    expect(framesWithout(facts, from, to, showsPicture)).toEqual([]);
    expect(framesWithout(facts, from, to, ({ subtitle }) => subtitle === 0)).toEqual([]);
    // The section titles are still there.
    for (const { startMs, endMs } of SEGMENTS) {
      const titleEndMs = Math.min(startMs + SECTION_TITLE_MS, endMs);
      expect(framesWithout(facts, frameAt(startMs + FADE_MS, 30) + 1, frameAt(titleEndMs - FADE_MS, 30) - 1,
        ({ title }) => title > 0)).toEqual([]);
    }
  });
});
