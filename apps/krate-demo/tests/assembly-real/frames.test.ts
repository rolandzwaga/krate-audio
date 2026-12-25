// Opt-in, never a gate case: SC-016, the picture of a finished video frame by frame (specs/krate-demo-phase15/tasks.md
// T034; plan section 7.2). Every recorded frame carries its own number. Which number an output frame has to show is
// computed here, from MAIN's times by the formulas of plan section 3.3, and never read from the assembly.

import { describe, expect, it } from 'vitest';

import type { Assembly, AssemblyInput, Placement } from '../../src/assembly/index.ts';
import { MAIN, MAIN_VIDEO_MS, OPENING_MS, pictureAt, useProject } from './project.ts';
import type { Project, Rendered } from './project.ts';
import { lumaFrames, readFrameNumber, slateIn } from './read-back.ts';

const shared = useProject(MAIN);

const OUTPUT_RATE = 60;
const VIDEO_FRAMES = Math.round((MAIN_VIDEO_MS * OUTPUT_RATE) / 1000);

/** The picture up to `untilMs`, in ms from the end of the opening title. */
interface Span {
  readonly untilMs: number;
  /** A segment's content from one place to another; the same place twice is a held frame. Left out on a card. */
  readonly shows?: { readonly segment: string; readonly fromMs: number; readonly toMs: number };
}
const SPANS: readonly Span[] = [
  { untilMs: 0 }, // the opening title
  { untilMs: 500, shows: { segment: 'first', fromMs: 0, toMs: 0 } }, // the lead-in
  { untilMs: 1405, shows: { segment: 'first', fromMs: 0, toMs: 905 } },
  { untilMs: 2138, shows: { segment: 'first', fromMs: 905, toMs: 905 } }, // the hold inside the content
  { untilMs: 3249, shows: { segment: 'first', fromMs: 905, toMs: 2016 } },
  { untilMs: 3666, shows: { segment: 'first', fromMs: 2016, toMs: 2016 } }, // the gap
  { untilMs: 5199, shows: { segment: 'second', fromMs: 0, toMs: 1533 } },
  { untilMs: 5849, shows: { segment: 'second', fromMs: 1533, toMs: 1533 } }, // the hold at the content's end
  { untilMs: 7699, shows: { segment: 'third', fromMs: 0, toMs: 1850 } },
  { untilMs: MAIN_VIDEO_MS - OPENING_MS }, // the closing card
];

/** What one output frame has to show; null on a card. */
type Expected = { readonly segment: string; readonly number: number } | null;

/** Plan section 3.3, "Source frames" and "Shown frame of a run". */
function expectedFrames({ input }: Project): readonly Expected[] {
  const expected: Expected[] = [];
  for (const { untilMs, shows } of SPANS) {
    const from = expected.length;
    const frames = Math.round(((OPENING_MS + untilMs) * OUTPUT_RATE) / 1000) - from;
    if (shows === undefined) {
      expected.push(...Array.from({ length: frames }, () => null));
      continue;
    }
    const { segment, fromMs, toMs } = shows;
    const recording = input.recordings.get(segment);
    if (recording === undefined) throw new Error(`no recording of ${segment}`);
    const { frameRate, sampleRate, content, preRollOffsetMs } = recording;
    const frameOf = (ms: number): number =>
      Math.round((((content.startSample * 1000) / sampleRate + preRollOffsetMs + ms) * frameRate) / 1000);
    // The content's end is not included.
    const lastOfContent = frameOf(((content.endSample - content.startSample) * 1000) / sampleRate) - 1;
    const first = Math.min(frameOf(fromMs), lastOfContent);
    const last = Math.max(first, Math.min(frameOf(toMs) - 1, lastOfContent));
    let k = 0;
    for (let n = 0; n < frames; n += 1) {
      while (Math.floor(((k + 1) * OUTPUT_RATE) / frameRate + 0.5) <= n) k += 1;
      expected.push({ segment, number: Math.min(first + k, last) });
    }
  }
  return expected;
}

interface Comparison {
  /** Decoded frames of the video. */
  readonly frames: number;
  /** The share of frames that show exactly the expected number, or none on a card. */
  readonly rightShare: number;
  /** The largest distance from the expected number; Infinity when a card shows a number or a picture shows none. */
  readonly worst: number;
}

async function compare(project: Project, { assembly, video }: Rendered): Promise<Comparison> {
  const expected = expectedFrames(project);
  const placementOf = (segment: string): Placement => {
    const file = project.input.recordings.get(segment)?.video.path;
    const piece = assembly.pieces.find((p) => p.kind !== 'card' && p.file === file);
    if (piece === undefined || piece.kind === 'card') throw new Error(`the assembly does not show ${segment}`);
    return piece.placement;
  };
  let frames = 0;
  let right = 0;
  let worst = 0;
  for await (const frame of lumaFrames(project.tools, video)) {
    const wanted = expected[frames] ?? null;
    const read = readFrameNumber(frame, placementOf(wanted?.segment ?? 'first'));
    frames += 1;
    if (read === (wanted?.number ?? null)) {
      right += 1;
      continue;
    }
    worst = Math.max(worst, wanted === null || read === null ? Infinity : Math.abs(read - wanted.number));
  }
  return { frames, rightShare: right / expected.length, worst };
}

/** SC-016's bar. */
const passes = ({ rightShare, worst }: Comparison): boolean => rightShare >= 0.99 && worst <= 1;

const inWords = ({ rightShare, worst }: Comparison): string =>
  `${(100 * rightShare).toFixed(2)} % of the frames right, largest distance ${String(worst)}`;

/** How many output frames show a slate inside the picture's rectangle. */
async function countSlates({ tools }: Project, { assembly, video }: Rendered): Promise<number> {
  let frames = 0;
  let slates = 0;
  for await (const frame of lumaFrames(tools, video)) {
    const picture = pictureAt(assembly, frames);
    if (picture !== null && slateIn(frame, picture).found) slates += 1;
    frames += 1;
  }
  expect(frames).toBe(VIDEO_FRAMES);
  return slates;
}

function withoutLatency(input: AssemblyInput): AssemblyInput {
  return { ...input,
    recordings: new Map([...input.recordings].map(([id, recording]) => [id, { ...recording, preRollOffsetMs: 0 }])) };
}

/** Moves every source frame of the first segment back, so that they start at `slateFrame`. */
function fromTheSlate(assembly: Assembly, slateFrame: number): Assembly {
  const first = assembly.pieces.find((piece) => piece.kind === 'run');
  if (first === undefined) throw new Error('the assembly has no run');
  const back = first.sourceFrom - slateFrame;
  expect(back).toBeGreaterThan(0);
  return { ...assembly, pieces: assembly.pieces.map((piece) => {
    if (piece.kind === 'card' || piece.file !== first.file) return piece;
    return piece.kind === 'run' ? { ...piece, sourceFrom: piece.sourceFrom - back }
      : { ...piece, sourceFrame: piece.sourceFrame - back };
  }) };
}

describe('SC-016 frames', () => {
  it('at least 99 % of the frames show exactly the planned source frame, and none is off by more than 1', async () => {
    const compared = await compare(await shared.project(), await shared.render('export'));
    console.log(`export: ${inWords(compared)}`);
    expect(compared.frames).toBe(VIDEO_FRAMES);
    expect(passes(compared), inWords(compared)).toBe(true);
  });

  it('with the latency set to 0 the same check fails', async () => {
    const compared = await compare(await shared.project(),
      await shared.render('no-latency', { changeInput: withoutLatency }));
    console.log(`without the latency: ${inWords(compared)}`);
    expect(compared.frames).toBe(VIDEO_FRAMES);
    expect(passes(compared), inWords(compared)).toBe(false);
  });

  it('no frame shows a slate', async () => {
    expect(await countSlates(await shared.project(), await shared.render('export'))).toBe(0);
  });

  it('the slate check finds a slate when the first segment starts at its pre-roll slate', async () => {
    const project = await shared.project();
    const slate = project.preRollSlates.get('first');
    if (slate === undefined) throw new Error('the first recording has no slate');
    const rendered = await shared.render('from-the-slate',
      { changeAssembly: (assembly) => fromTheSlate(assembly, slate.fromFrame) });
    expect(await countSlates(project, rendered)).toBeGreaterThanOrEqual(1);
  });
});
