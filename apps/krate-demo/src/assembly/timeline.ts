// The picture as pieces, its place in the canvas, and the chapters (specs/krate-demo-phase15/plan.md section 3.3;
// FR-024 to FR-029, FR-040, FR-041, FR-064, FR-066).

import type { FitSegment } from '../narration/index.ts';
import { PREVIEW_SIZE } from './constants.ts';
import type { AssemblyInput, Chapter, Format, Piece, Placement, Size } from './index.ts';

/** The rows of the preview's canvas between its bands: 4:2:0 video needs an even first row and an even height (R1). */
const PREVIEW_TOP = 46;
const PREVIEW_ROWS = 448;

/** `Math.round(ms * frameRate / 1000)`. */
export function frameAt(ms: number, frameRate: number): number {
  return Math.round((ms * frameRate) / 1000);
}

const evenAtOrBelow = (value: number): number => 2 * Math.floor(value / 2);
/** A value exactly between two even numbers goes to the lower one. */
const nearestEven = (value: number): number => 2 * Math.ceil(value / 2 - 0.5);

/**
 * The picture's place in the export's canvas (DS7). The sizes go to the nearest even number: rounded down, a reduced
 * recording's width could be more than the one pixel of SC-010 away from the height's factor. They still fit, since the
 * picture area's own sizes are even.
 */
export function placePicture(video: Size, canvas: Size): Placement {
  // The smaller of the two fitting factors as a fraction, multiplied before it is divided, so an exact size stays exact.
  const widthLimits = canvas.width * 12 * video.height <= canvas.height * 10 * video.width;
  let num = widthLimits ? canvas.width : canvas.height * 10;
  let den = widthLimits ? video.width : video.height * 12;
  if (num >= den) {
    num = Math.floor((2 * num) / den);
    den = 2;
  }
  const width = nearestEven((video.width * num) / den);
  const height = nearestEven((video.height * num) / den);
  // The two bands are equally high, so the middle of the picture area is the middle of the canvas.
  return { x: evenAtOrBelow((canvas.width - width) / 2), y: evenAtOrBelow((canvas.height - height) / 2), width, height };
}

/** The export's placement in the preview's canvas, clear of both bands (PD17). */
export function previewPlacement(p: Placement, exportHeight: number): Placement {
  if (p.height * PREVIEW_SIZE.height > PREVIEW_ROWS * exportHeight) {
    const width = nearestEven((p.width * PREVIEW_ROWS) / p.height);
    return { x: nearestEven((PREVIEW_SIZE.width - width) / 2), y: PREVIEW_TOP, width, height: PREVIEW_ROWS };
  }
  const scaled = (value: number): number => nearestEven((value * PREVIEW_SIZE.height) / exportHeight);
  const height = scaled(p.height);
  const y = Math.min(Math.max(scaled(p.y), PREVIEW_TOP), PREVIEW_TOP + PREVIEW_ROWS - height);
  return { x: scaled(p.x), y, width: scaled(p.width), height };
}

/** Makes the piece for the output frames it is given. */
type PieceOf = (span: { readonly fromFrame: number; readonly frames: number }) => Piece;

const card: PieceOf = (span) => ({ kind: 'card', ...span });

/** The pieces of one segment's recording, by places in its content in ms. */
function pictureOf({ profile, recordings, settings }: AssemblyInput, { segmentId, contentMs }: FitSegment): {
  readonly held: (atMs: number) => PieceOf; readonly run: (fromMs: number, toMs: number) => PieceOf;
} {
  const recording = recordings.get(segmentId);
  if (recording === undefined) throw new Error(`no recording of segment ${segmentId}`);
  const { video, videoSize, frameRate, sampleRate, content, preRollOffsetMs } = recording;
  const exported = placePicture(videoSize, settings.output.size);
  const source = {
    file: video.path, sourceFrameRate: frameRate,
    placement: profile === 'export' ? exported : previewPlacement(exported, settings.output.size.height),
  };

  const startMs = (content.startSample * 1000) / sampleRate + preRollOffsetMs;
  const frameOf = (ms: number): number => frameAt(startMs + ms, frameRate);
  /** The content's last frame; its end is not included (FR-026). */
  const last = Math.max(frameOf(contentMs) - 1, frameOf(0));
  const shown = (ms: number): number => Math.min(frameOf(ms), last);
  return {
    held: (atMs) => (span) => ({ kind: 'held', ...span, ...source, sourceFrame: shown(atMs) }),
    run: (fromMs, toMs) => (span) => {
      const sourceFrom = shown(fromMs);
      return { kind: 'run', ...span, ...source, sourceFrom, sourceFrames: Math.max(frameOf(toMs) - sourceFrom, 1) };
    },
  };
}

export function layPieces(input: AssemblyInput, format: Format): {
  readonly pieces: readonly Piece[]; readonly totalFrames: number;
} {
  const { fit: { items, durationMs }, settings: { openingTitleMs, closingCardMs } } = input;
  const pieces: Piece[] = [];
  let fromFrame = 0;
  /** The next piece ends at `ms` of the video, rounded from that absolute time (FR-025); one of 0 frames is left out. */
  const until = (ms: number, piece: PieceOf): void => {
    const toFrame = frameAt(ms, format.frameRate);
    if (toFrame <= fromFrame) return;
    pieces.push(piece({ fromFrame, frames: toFrame - fromFrame }));
    fromFrame = toFrame;
  };

  until(openingTitleMs, card);
  for (const [i, item] of items.entries()) {
    if (item.kind === 'gap') continue; // laid with the segment before it
    const picture = pictureOf(input, item);
    const next = items[i + 1];
    const endMs = openingTitleMs + (next?.startMs ?? durationMs);

    let contentMs = 0;
    let heldMs = 0;
    until(openingTitleMs + item.startMs, picture.held(0)); // the lead-in; a later segment starts where the last ended
    for (const { atContentMs, holdMs } of item.holds) {
      const holdStartMs = openingTitleMs + item.startMs + heldMs + atContentMs;
      until(holdStartMs, picture.run(contentMs, atContentMs));
      // A hold at the content's end takes the segment's own end, so a rounding error leaves no frame after it.
      until(atContentMs < item.contentMs ? holdStartMs + holdMs : endMs, picture.held(atContentMs));
      contentMs = atContentMs;
      heldMs += holdMs;
    }
    until(endMs, picture.run(contentMs, item.contentMs));
    if (next?.kind === 'gap') until(openingTitleMs + next.startMs + next.lengthMs, picture.held(item.contentMs));
  }
  until(openingTitleMs + durationMs + closingCardMs, card);
  return { pieces, totalFrames: fromFrame };
}

/** From absolute times and never from frames, so the preview and the export have the same chapters (PD19). */
export function layChapters({ demo, fit, settings }: AssemblyInput): readonly Chapter[] {
  const { openingTitleMs, closingCardMs, closingLines } = settings;
  const endOfFitMs = openingTitleMs + fit.durationMs;
  const chapters: Chapter[] = [];
  const add = (title: string, startMs: number, endMs: number): void => {
    chapters.push({ title, startMs: Math.round(startMs), endMs: Math.round(endMs) });
  };

  // An empty title was empty after cleaning: a chapter needs a name all the same (R4).
  if (openingTitleMs > 0) add(demo.title || demo.pluginId, 0, openingTitleMs);
  const segments = fit.items.filter((item) => item.kind === 'segment');
  for (const [i, { segmentId, startMs }] of segments.entries()) {
    const next = segments[i + 1];
    add(demo.segments.find((s) => s.id === segmentId)?.title || segmentId,
      openingTitleMs + (i === 0 ? 0 : startMs), // the first one holds the lead-in
      next === undefined ? endOfFitMs : openingTitleMs + next.startMs);
  }
  if (closingCardMs > 0) add(closingLines[0] || demo.pluginId, endOfFitMs, endOfFitMs + closingCardMs);
  return chapters;
}
