// Opt-in, never a gate case: SC-024, the picture and the texts of the two upright canvases with the real FFmpeg
// (specs/krate-demo-phase22/tasks.md T081; FR-055, FR-058). Collected only by vitest.assembly.config.ts
// (`npm run test:assembly`). A pixel is drawn when it is more than 8 of 255 code values from the background
// (`changedPixels`). Judged are the frames that show a recording: a card has no picture and no bands.

import { describe, expect, it } from 'vitest';

import type { Assembly, Placement, Size } from '../../src/assembly/index.ts';
import { MAIN, pictureAt } from './project.ts';
import type { ProjectSpec } from './project.ts';
import { publishProject, usePublishingProject } from './published.ts';
import { changedPixels, lumaFrames } from './read-back.ts';

// ---- The project ----------------------------------------------------------------------------------------------------

/** On these canvases the first is enlarged, the second is taller than wide and the third is reduced. */
const SIZES: Readonly<Record<string, Size>> = {
  first: { width: 500, height: 300 }, second: { width: 800, height: 1035 }, third: { width: 1280, height: 800 },
};
/** Fills all five lines of a section title. */
const LONGEST_TITLE = 'W'.repeat(128);

/** The times of `MAIN`: every segment has frames with a section title, with a subtitle and without a text. */
const SPEC: ProjectSpec = {
  ...MAIN,
  segments: MAIN.segments.map((segment) => {
    const videoSize = SIZES[segment.id];
    if (videoSize === undefined) throw new Error(`no size for ${segment.id}`);
    return { ...segment, title: segment.id === 'first' ? LONGEST_TITLE : segment.title,
      recording: { ...segment.recording, videoSize } };
  }),
};
const shared = usePublishingProject(SPEC);

// ---- Reading the frames ---------------------------------------------------------------------------------------------

/** The heights of FR-055 for a canvas 1080 px wide; both bands are as wide as the canvas and touch the picture. */
interface Bands { readonly title: number; readonly subtitle: number }
const BANDS: Bands = { title: 240, subtitle: 160 };
const EDGE_LIMIT = 2;

interface Reading {
  readonly frames: number;
  /** Frames with a drawn pixel outside the picture and both bands. */
  readonly stray: readonly number[];
  /** By recording: its frames without a text, and how far an edge of what they show is from the placement at most. */
  readonly edges: ReadonlyMap<string, { readonly frames: number; readonly worst: number }>;
  /** Frames whose section title or subtitle is planned but not seen in its band. */
  readonly textMissing: readonly number[];
  /** How many texts were looked for in their bands, over all frames. */
  readonly textsSeen: number;
}

/** The largest distance between two edges of the same side. */
function edgeDistance(box: Placement | null, picture: Placement): number {
  if (box === null) return Infinity;
  return Math.max(Math.abs(box.x - picture.x), Math.abs(box.y - picture.y),
    Math.abs(box.x + box.width - picture.x - picture.width), Math.abs(box.y + box.height - picture.y - picture.height));
}

/** `placed` changes where the picture is expected. */
async function read(presetId: string, bands = BANDS, placed = (p: Placement): Placement => p): Promise<Reading> {
  const { assembly, video } = await publishProject(SPEC, presetId);
  const { tools } = await shared.project();
  const { texts, format: { frameRate } } = assembly;

  const stray: number[] = [];
  const textMissing: number[] = [];
  const edges = new Map<string, { readonly frames: number; readonly worst: number }>();
  let textsSeen = 0;
  let n = -1;
  for await (const frame of lumaFrames(tools, video)) {
    n += 1;
    const planned = pictureAt(assembly, n);
    if (planned === null) continue;
    const { width, height } = frame;
    const picture = placed(planned);
    const right = picture.x + picture.width;
    const bottom = picture.y + picture.height;
    const drawnIn = (x: number, y: number, toX: number, toY: number): number =>
      changedPixels(frame, { x, y, width: toX - x, height: toY - y }).count;

    const outside = drawnIn(0, 0, width, picture.y - bands.title) // above the title band
      + drawnIn(0, picture.y, picture.x, bottom) + drawnIn(right, picture.y, width, bottom) // beside the picture
      + drawnIn(0, bottom + bands.subtitle, width, height); // below the subtitle band
    if (outside > 0) stray.push(n);

    // One frame of room at both ends, since the times of a text are rounded to 10 ms.
    if (!texts.some(({ fromFrame, toFrame }) => n >= fromFrame - 1 && n <= toFrame)) {
      const file = fileAt(assembly, n);
      const { box } = changedPixels(frame, { x: 0, y: 0, width, height });
      const before = edges.get(file) ?? { frames: 0, worst: 0 };
      edges.set(file, { frames: before.frames + 1, worst: Math.max(before.worst, edgeDistance(box, picture)) });
    }
    for (const { role, fromFrame, toFrame, fadeMs } of texts) {
      const fade = Math.ceil((fadeMs * frameRate) / 1000) + 1;
      if (n < fromFrame + fade || n >= toFrame - fade) continue;
      textsSeen += 1;
      const drawn = role === 'section_title' ? drawnIn(0, picture.y - bands.title, width, picture.y)
        : drawnIn(0, bottom, width, bottom + bands.subtitle);
      if (drawn === 0) textMissing.push(n);
    }
  }
  return { frames: n + 1, stray, edges, textMissing, textsSeen };
}

/** The recording that output frame `n` shows. */
function fileAt({ pieces }: Assembly, n: number): string {
  const piece = pieces.find((p) => n >= p.fromFrame && n < p.fromFrame + p.frames);
  if (piece === undefined || piece.kind === 'card') throw new Error(`frame ${String(n)} shows no recording`);
  return piece.file;
}

const worstOf = ({ edges }: Reading): number => Math.max(...[...edges.values()].map(({ worst }) => worst));

const readings = new Map<string, Promise<Reading>>();
/** Each video is decoded once for its cases. */
function readingOf(presetId: string): Promise<Reading> {
  const made = readings.get(presetId) ?? read(presetId);
  readings.set(presetId, made);
  return made;
}

// ---- The cases ------------------------------------------------------------------------------------------------------

describe.each(['youtube-shorts', 'square-post'])('SC-024 upright picture, %s', (presetId) => {
  it('each edge of the picture is within 2 px of the assembly\'s placement', async () => {
    const { assembly } = await publishProject(SPEC, presetId);
    const reading = await readingOf(presetId);
    console.log(`${presetId}: the edges are at most ${String(worstOf(reading))} px off`);
    expect(reading.frames).toBe(assembly.totalFrames);
    // Every recording had frames without a text, where nothing but the picture is drawn.
    expect(reading.edges.size).toBe(SPEC.segments.length);
    expect(worstOf(reading)).toBeLessThanOrEqual(EDGE_LIMIT);
  });

  it('every drawn pixel lies in the picture, the title band or the subtitle band', async () => {
    const { assembly: { texts } } = await publishProject(SPEC, presetId);
    const reading = await readingOf(presetId);
    expect(reading.stray).toEqual([]);

    // Both bands were in use, each with as many lines as its role allows.
    const mostLines = (role: string): number =>
      Math.max(...texts.filter((text) => text.role === role).map(({ lines }) => lines.length));
    expect(mostLines('section_title')).toBe(5);
    expect(mostLines('subtitle')).toBe(3);
    expect(reading.textsSeen).toBeGreaterThan(0);
    expect(reading.textMissing).toEqual([]);
  });
});

describe('SC-024 the checks can fail', () => {
  it('a picture expected 3 px further right is found out by its edges and by the pixels beside it', async () => {
    const reading = await read('square-post', BANDS, (p) => ({ ...p, x: p.x + 3 }));
    expect(worstOf(reading)).toBeGreaterThan(EDGE_LIMIT);
    expect(reading.stray).not.toEqual([]);
  });

  it('a section title and a subtitle are found outside bands of half the height', async () => {
    const { assembly: { texts } } = await publishProject(SPEC, 'square-post');
    const during = (role: string, n: number): boolean =>
      texts.some((text) => text.role === role && n >= text.fromFrame && n < text.toFrame);
    const lowTitle = await read('square-post', { ...BANDS, title: BANDS.title / 2 });
    expect(lowTitle.stray.some((n) => during('section_title', n))).toBe(true);
    const lowSubtitle = await read('square-post', { ...BANDS, subtitle: BANDS.subtitle / 2 });
    expect(lowSubtitle.stray.some((n) => during('subtitle', n))).toBe(true);
  });
});
