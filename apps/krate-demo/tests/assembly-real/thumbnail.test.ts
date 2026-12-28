// Opt-in, never a gate case: SC-025, the thumbnail of all five presets with the real FFmpeg
// (specs/krate-demo-phase22/tasks.md T082; plan section 3.8). Collected only by vitest.assembly.config.ts
// (`npm run test:assembly`). A pixel differs from the background when it is more than 8 of 255 code values away.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runTool } from '../../src/assembly/ffmpeg.ts';
import type { RunTool } from '../../src/assembly/ffmpeg.ts';
import type { Placement, Size } from '../../src/assembly/index.ts';
import { LATENCIES_MS } from './media.ts';
import { fitSegment } from './project.ts';
import type { Project, ProjectSpec } from './project.ts';
import { publishProject, usePublishingProject } from './published.ts';
import { changedPixels, lumaFrames, readFrameNumber } from './read-back.ts';
import type { LumaFrame } from './read-back.ts';

const PRESETS = ['youtube', 'youtube-shorts', 'instagram-reels', 'web', 'square-post'] as const;

const TONE = { frequencyHz: 1000, rmsDbfs: -20 } as const;
/**
 * The longest segment is not the first one, and the third is as long as the second. `skipMs` gives the middle of each
 * content another frame number.
 */
const SPEC: ProjectSpec = {
  segments: [
    { id: 'short', title: 'The short segment', text: 'A short one.', skipMs: 0,
      recording: { preRollOffsetMs: LATENCIES_MS[0], tone: TONE } },
    { id: 'longest', title: 'The longest segment', text: 'The longest one.', skipMs: 200,
      recording: { preRollOffsetMs: LATENCIES_MS[1], tone: TONE } },
    { id: 'as-long', title: 'The equally long segment', text: 'As long as the one before.', skipMs: 500,
      recording: { preRollOffsetMs: LATENCIES_MS[2], tone: TONE } },
  ],
  fit: {
    items: [
      fitSegment('short', 'voice', { startMs: 0, contentMs: 600, narrationEndMs: 500 }),
      fitSegment('longest', 'voice', { startMs: 600, contentMs: 1200, narrationEndMs: 1500 }),
      fitSegment('as-long', 'voice', { startMs: 1800, contentMs: 1200, narrationEndMs: 2700 }),
    ],
    durationMs: 3000,
  },
  settings: { openingTitleMs: 500, closingCardMs: 500, sectionTitleMs: 0, drawSubtitles: false },
};
const shared = usePublishingProject(SPEC);

const LONG_TITLE = 'Six ways to shape one long drone with the filter, the envelope and two slow modulators, from its '
  + 'first note to the very last one';

// ---- Reading the thumbnail ------------------------------------------------------------------------------------------

/**
 * The only picture of the file. A JPEG's luma has the full range, and `extractplanes` hands it on as it is
 * (https://github.com/FFmpeg/FFmpeg/blob/master/libavfilter/vf_extractplanes.c), while read-back.ts reads the limited
 * range of a video.
 */
async function readThumbnail(file: string): Promise<LumaFrame> {
  const { tools } = await shared.project();
  const frames: LumaFrame[] = [];
  for await (const frame of lumaFrames(tools, file)) frames.push(frame);
  const [frame] = frames;
  if (frame === undefined || frames.length > 1) throw new Error(`${file} has ${String(frames.length)} pictures`);
  return { ...frame, y: frame.y.map((luma) => Math.round(16 + (219 * luma) / 255)) };
}

/** FR-061, from the recording's facts and never from the plan: the frame in the middle of the segment's content. */
function middleFrame({ input }: Project, segmentId: string): number {
  const recording = input.recordings.get(segmentId);
  const item = SPEC.fit.items.find((i) => i.kind === 'segment' && i.segmentId === segmentId);
  if (recording === undefined || item?.kind !== 'segment') throw new Error(`no segment ${segmentId}`);
  const { content, sampleRate, preRollOffsetMs, frameRate } = recording;
  const middleMs = (content.startSample * 1000) / sampleRate + preRollOffsetMs + item.contentMs / 2;
  return Math.round((middleMs * frameRate) / 1000);
}

/** Below the top quarter, the picture ends within 2 px of its place on every side, and nothing is drawn beside it. */
function expectOnlyThePicture(frame: LumaFrame, picture: Placement): void {
  const top = frame.height / 4;
  const { box } = changedPixels(frame, { x: 0, y: top, width: frame.width, height: frame.height - top });
  if (box === null) throw new Error('there is no picture');
  const edges = ({ x, y, width, height }: Placement): readonly number[] => [x, y, x + width, y + height];
  const planned = edges(picture);
  const distances = edges(box).map((edge, i) => Math.abs(edge - (planned[i] ?? NaN)));
  console.log(`the edges are ${distances.join(', ')} px off (left, top, right, bottom)`);
  expect(Math.max(...distances), `left, top, right, bottom: ${distances.join(', ')} px`).toBeLessThanOrEqual(2);

  const right = picture.x + picture.width;
  const bottom = picture.y + picture.height;
  const beside: readonly Placement[] = [
    { x: 0, y: top, width: frame.width, height: picture.y - top },
    { x: 0, y: picture.y, width: picture.x, height: picture.height },
    { x: right, y: picture.y, width: frame.width - right, height: picture.height },
    { x: 0, y: bottom, width: frame.width, height: frame.height - bottom },
  ];
  expect(beside.map((rect) => changedPixels(frame, rect).count)).toEqual([0, 0, 0, 0]);
}

/** The lines of the only event of an ASS file, and the box of each: a line is as high as its font size (FR-062). */
function linesOf(ass: string, { width }: Size): readonly { readonly text: string; readonly box: Placement }[] {
  const rows = ass.split('\n');
  const styles = rows.filter((row) => row.startsWith('Style:'));
  const events = rows.filter((row) => row.startsWith('Dialogue:'));
  expect([styles.length, events.length]).toEqual([1, 1]);
  const size = Number(styles[0]?.split(',')[2]);
  const text = events[0]?.split(',').slice(9).join(',') ?? '';
  const middleY = Number(/\\pos\([\d.]+,([\d.]+)\)/.exec(text)?.[1]);
  const lines = text.replace(/^\{[^}]*\}/, '').split('\\N');
  return lines.map((line, i) => {
    const lineTop = middleY + (i - lines.length / 2) * size;
    const y = Math.ceil(lineTop);
    return { text: line, box: { x: 0, y, width, height: Math.floor(lineTop + size) - y } };
  });
}

// ---- The cases ------------------------------------------------------------------------------------------------------

describe.each(PRESETS)('SC-025 the thumbnail of %s', (presetId) => {
  it('is a JPEG of the size of the video', async () => {
    const { thumbnail, probe } = await publishProject(SPEC, presetId);
    expect(fs.readFileSync(thumbnail).subarray(0, 3).toString('hex')).toBe('ffd8ff');
    const { width, height } = await readThumbnail(thumbnail);
    const video = probe.streams.find((stream) => stream['codec_type'] === 'video');
    expect({ width, height }).toEqual({ width: video?.['width'], height: video?.['height'] });
  });

  it('shows the frame in the middle of the longest segment, the first of two equally long', async () => {
    const project = await shared.project();
    const { thumbnail, plan } = await publishProject(SPEC, presetId);
    const wanted = middleFrame(project, 'longest');
    // So that the number tells the segments apart.
    expect([middleFrame(project, 'short'), middleFrame(project, 'as-long')]).not.toContain(wanted);
    const shown = readFrameNumber(await readThumbnail(thumbnail), plan.placement);
    console.log(`${presetId}: shows frame ${String(shown)}, wanted ${String(wanted)}`);
    expect(shown).toBe(wanted);
  });

  it('has the picture at its place, and everything else that is drawn in the top quarter', async () => {
    const { thumbnail, plan } = await publishProject(SPEC, presetId);
    const frame = await readThumbnail(thumbnail);
    expectOnlyThePicture(frame, plan.placement);
    expect(changedPixels(frame, { x: 0, y: 0, width: frame.width, height: frame.height / 4 }).count).toBeGreaterThan(0);
  });

  it('has the whole of a title of 128 characters, with drawn pixels in every line', async () => {
    expect(LONG_TITLE).toHaveLength(128);
    let ass = '';
    const run: RunTool = (job, clock) => {
      // The render of the thumbnail; the video's own text.ass comes later into the same folder.
      if (job.args.includes('graph.txt') && job.args.at(-1) === 'thumbnail.jpg') {
        ass = fs.readFileSync(path.join(job.cwd, 'text.ass'), 'utf8');
      }
      return runTool(job, clock);
    };
    const { thumbnail, plan } = await publishProject(SPEC, presetId, {
      name: `${presetId}-long-title`, run,
      changeInput: (input) => ({ ...input, demo: { ...input.demo, title: LONG_TITLE } }),
    });

    const frame = await readThumbnail(thumbnail);
    const lines = linesOf(ass, frame);
    expect(lines.length).toBeGreaterThan(1);
    // A line that ends at a space leaves it out, and one that is filled to its limit may end inside a word.
    const withoutSpaces = (text: string): string => text.replaceAll(' ', '');
    expect(withoutSpaces(lines.map(({ text }) => text).join(''))).toBe(withoutSpaces(LONG_TITLE));
    expect(lines.filter(({ box }) => changedPixels(frame, box).count === 0)).toEqual([]);
    expectOnlyThePicture(frame, plan.placement);
  });
});
