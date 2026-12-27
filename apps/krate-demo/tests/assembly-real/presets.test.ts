// Opt-in, never a gate case: SC-023, four publishing presets from one set of recordings, with the real FFmpeg
// (specs/krate-demo-phase22/tasks.md T080; plan section 7.2). Collected only by vitest.assembly.config.ts
// (`npm run test:assembly`).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runTool } from '../../src/assembly/ffmpeg.ts';
import type { RunTool } from '../../src/assembly/ffmpeg.ts';
import type { AssemblyInput, SegmentRecording } from '../../src/assembly/index.ts';
import { readMp4Facts } from '../../src/assembly/mp4-boxes.ts';
import { assemblyText } from '../../src/assembly/schemas.ts';
import { readWav } from '../../src/capture/wav.ts';
import { hashFile } from '../../src/project/hash.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { seededRandom } from '../helpers/capture-frames.ts';
import { writeFloatWav } from '../helpers/capture-wav.ts';
import type { ChannelGenerator } from '../helpers/capture-wav.ts';
import { LATENCIES_MS } from './media.ts';
import { fitSegment } from './project.ts';
import type { ProjectSpec, Rendered } from './project.ts';
import { publishProject, usePublishingProject } from './published.ts';
import type { Published } from './published.ts';
import { clickSample, decodeAudio } from './read-back.ts';
import { defaultLoudness, toolOutput } from './tones.ts';

/** FR-041's table and not the preset files, which publishing-presets.test.ts compares with it. */
const PRESETS = [
  { id: 'youtube', width: 1920, height: 1080, shape: '16:9', frameRate: 60, audioBitRate: 384_000, lufs: -14, peak: -1 },
  { id: 'youtube-shorts', width: 1080, height: 1920, shape: '9:16', frameRate: 60, audioBitRate: 384_000, lufs: -14,
    peak: -1 },
  { id: 'instagram-reels', width: 1080, height: 1920, shape: '9:16', frameRate: 30, audioBitRate: 128_000, lufs: -14,
    peak: -1 },
  { id: 'web', width: 1280, height: 720, shape: '16:9', frameRate: 30, audioBitRate: 256_000, lufs: -16, peak: -1 },
] as const;

/**
 * There is sound from the first to the last moment, because silence takes next to no bits and would lower the bit rate
 * of the sound: no cards, no holds, and a first segment without a voice in their place. Each voice starts with a click
 * (`writeNarration` in project.ts), away from the start of the video. No boundary lies halfway between two frames, at 60
 * or at 30 fps. The default export has the frame rate at which `-use_editlist 0` alone is wrong.
 */
const PROJECT: ProjectSpec = {
  segments: [
    { id: 'intro', title: 'The plugin alone', skipMs: 0, text: 'Listen to the sound.',
      recording: { preRollOffsetMs: LATENCIES_MS[2] } },
    { id: 'first', title: 'The first segment', skipMs: 0, text: 'The filter opens slowly while its envelope follows.',
      recording: { preRollOffsetMs: LATENCIES_MS[0] } },
    { id: 'second', title: 'The second segment', skipMs: 0, text: 'A second voice joins the first one.',
      recording: { preRollOffsetMs: LATENCIES_MS[1] } },
    { id: 'third', title: 'The third segment', skipMs: 0, text: 'Both of them end here.',
      recording: { preRollOffsetMs: LATENCIES_MS[2] } },
  ],
  fit: {
    items: [
      fitSegment('intro', 'estimate', { startMs: 0, contentMs: 1533, narrationEndMs: 1400 }),
      fitSegment('first', 'voice', { startMs: 1533, contentMs: 3700, narrationEndMs: 5100 }),
      fitSegment('second', 'voice', { startMs: 5233, contentMs: 3800, narrationEndMs: 8900 }),
      fitSegment('third', 'voice', { startMs: 9033, contentMs: 3400, narrationEndMs: 12_300 }),
    ],
    durationMs: 12_433,
  },
  settings: { openingTitleMs: 0, closingCardMs: 0, sectionTitleMs: 1000,
    output: { size: { width: 1280, height: 720 }, frameRate: 30 } },
};
/** The planned times of the clicks. */
const VOICE_STARTS_MS = [1533, 5233, 9033] as const;

const shared = usePublishingProject(PROJECT);

/** White noise with an RMS level of -20 dBFS. */
function noise(seed: number): ChannelGenerator {
  const random = seededRandom(seed);
  return () => 0.1 * Math.sqrt(3) * (2 * random() - 1);
}

let sounding: Promise<ReadonlyMap<string, SegmentRecording>> | undefined;
/**
 * The recordings with noise as the plugin's sound, another one in each channel. A plugin's sound fills the spectrum and a
 * tone does not: on steady tones the rate control of FFmpeg's AAC encoder needs over a second to reach its target, which
 * is more than 5 % of a video this short.
 */
function soundingRecordings(): Promise<ReadonlyMap<string, SegmentRecording>> {
  return sounding ??= (async () => {
    const { dir, input } = await shared.project();
    const recordings = new Map<string, SegmentRecording>();
    for (const [id, recording] of input.recordings) {
      const file = path.join(dir, recording.audio.path);
      const read = await readWav(file);
      if (!read.ok) throw new Error(read.reason);
      const { sampleRate, frames } = read.wav;
      writeFloatWav(file, { sampleRate, frames, channels: [noise(1), noise(2)] });
      recordings.set(id, { ...recording, audio: { path: recording.audio.path, sha256: (await hashFile(file)).sha256 } });
    }
    return recordings;
  })();
}
async function withSound(): Promise<(input: AssemblyInput) => AssemblyInput> {
  const recordings = await soundingRecordings();
  return (input) => ({ ...input, recordings });
}

const publishPreset = async (id: string): Promise<Published> =>
  publishProject(PROJECT, id, { changeInput: await withSound() });
const defaultExport = async (): Promise<Rendered> => shared.render('export', { changeInput: await withSound() });

type Stream = Readonly<Record<string, unknown>>;

function onlyStream({ probe, video }: Published, kind: 'video' | 'audio'): Stream {
  const [stream, ...more] = probe.streams.filter((s) => s['codec_type'] === kind);
  if (stream === undefined || more.length > 0) throw new Error(`${video} does not have exactly one ${kind} stream`);
  return stream;
}

describe('SC-023 what ffprobe reads', () => {
  it.each(PRESETS)('$id has its size, shape, frame rate and codec', async ({ id, width, height, shape, frameRate }) => {
    const rate = `${String(frameRate)}/1`;
    expect(onlyStream(await publishPreset(id), 'video')).toMatchObject({ codec_name: 'h264', width, height,
      display_aspect_ratio: shape, r_frame_rate: rate, avg_frame_rate: rate });
  });

  it.each(PRESETS)('the bit rate of the sound of $id is within 5 % of the preset', async ({ id, audioBitRate }) => {
    const audio = onlyStream(await publishPreset(id), 'audio');
    const measured = Number(audio['bit_rate']);
    console.log(`${id}: ${String(measured)} bit/s, wanted ${String(audioBitRate)}`);
    expect(audio['codec_name']).toBe('aac');
    expect(Math.abs(measured - audioBitRate)).toBeLessThanOrEqual(0.05 * audioBitRate); // false for NaN too
  });

  it('all four read the files that the default export reads', async () => {
    const { assembly: { files } } = await defaultExport();
    expect(files).toHaveLength(2 * PROJECT.segments.length + 1); // with the narration track
    for (const { id } of PRESETS) expect((await publishPreset(id)).assembly.files).toEqual(files);
  });
});

describe('SC-023 levels', () => {
  it.each(PRESETS)('$id is within 1 LU of its target, with its true peak at or under the limit',
    async ({ id, lufs, peak }) => {
      const { tools } = await shared.project();
      const measured = await defaultLoudness(tools, (await publishPreset(id)).video);
      console.log(`${id}: ${String(measured.lufs)} LUFS, ${String(measured.truePeakDbtp)} dBTP`);
      expect(Math.abs(measured.lufs - lufs)).toBeLessThanOrEqual(1);
      expect(measured.truePeakDbtp).toBeLessThanOrEqual(peak);
    });
});

describe('SC-023 lengths', () => {
  it.each(PRESETS)('picture and sound of $id are within one frame of the assembly', async ({ id, frameRate }) => {
    const published = await publishPreset(id);
    const { totalFrames, audio: { totalSamples } } = published.assembly;
    const frameMs = 1000 / frameRate; // 16.7 ms at 60 fps, 33.3 at 30
    const pictureMs = Number(onlyStream(published, 'video')['duration']) * 1000;
    const soundMs = Number(onlyStream(published, 'audio')['duration']) * 1000;
    console.log(`${id}: picture ${pictureMs.toFixed(3)} ms of ${(totalFrames * frameMs).toFixed(3)}, `
      + `sound ${soundMs.toFixed(3)} ms of ${(totalSamples / 48).toFixed(3)}`);
    expect(Math.abs(pictureMs - totalFrames * frameMs)).toBeLessThanOrEqual(frameMs);
    expect(Math.abs(soundMs - totalSamples / 48)).toBeLessThanOrEqual(frameMs);
  });
});

describe('SC-023 boxes', () => {
  it.each(PRESETS)('$id has no elst box, and moov comes before mdat', async ({ id }) => {
    expect(await readMp4Facts((await publishPreset(id)).video)).toEqual({ editLists: 0, indexBeforeMedia: true });
  });

  it('the default export of the same project still has its edit lists', async () => {
    expect((await readMp4Facts((await defaultExport()).video)).editLists).toBeGreaterThan(0);
  });
});

// ---- Clicks ---------------------------------------------------------------------------------------------------------

/** One frame at 60 fps, the bar for every click at both frame rates. */
const CLICK_LIMIT_MS = 16.7;
/** How far around its planned time a click is looked for, well beyond the bar. */
const CLICK_SEARCH_MS = 100;

/** When the first picture frame and the first decoded sample are shown and heard, by the file's own times. */
async function firstTimesMs(video: string): Promise<{ readonly picture: number; readonly sound: number }> {
  const { tools } = await shared.project();
  // The first second only (https://ffmpeg.org/ffprobe.html, `-read_intervals`).
  const { stdout } = await toolOutput(tools.ffprobe, ['-v', 'error', '-read_intervals', '%+1',
    '-show_entries', 'frame=media_type,pts_time', '-of', 'json', video]);
  const { frames } = JSON.parse(stdout) as
    { readonly frames: readonly { readonly media_type?: string; readonly pts_time?: string }[] };
  const first = (kind: 'video' | 'audio'): number => {
    const seconds = Number(frames.find((frame) => frame.media_type === kind)?.pts_time);
    if (!Number.isFinite(seconds)) throw new Error(`${video} has no time for its first ${kind} frame`);
    return seconds * 1000;
  };
  return { picture: first('video'), sound: first('audio') };
}

/**
 * How late the click of each voice is, counted from the first picture frame; negative = early. Without an edit list
 * neither stream has to start at 0, so the place of a sample in the decoded sound is not yet its time.
 */
async function clickErrorsMs(video: string): Promise<readonly number[]> {
  const { tools } = await shared.project();
  const audio = await decodeAudio(tools, video);
  const { picture, sound } = await firstTimesMs(video);
  const errors = VOICE_STARTS_MS.map((plannedMs) => {
    const sampleAt = (ms: number): number => Math.round(((picture + ms - sound) * audio.sampleRate) / 1000);
    const found = clickSample(audio, sampleAt(plannedMs - CLICK_SEARCH_MS), sampleAt(plannedMs + CLICK_SEARCH_MS));
    if (found === null) throw new Error(`no click within ${String(CLICK_SEARCH_MS)} ms of ${String(plannedMs)} ms`);
    return sound + (found * 1000) / audio.sampleRate - picture - plannedMs;
  });
  console.log(`clicks off by ${errors.map((ms) => ms.toFixed(3)).join(', ')} ms`);
  return errors;
}

const distances = (errors: readonly number[]): readonly number[] => errors.map(Math.abs);

describe('SC-023 clicks', () => {
  it.each(PRESETS)('the click of each voice is within 16.7 ms of its planned time in $id, at $frameRate fps',
    async ({ id }) => {
      const errors = await clickErrorsMs((await publishPreset(id)).video);
      expect(Math.max(...distances(errors))).toBeLessThanOrEqual(CLICK_LIMIT_MS);
    });

  it('the same measure fails at 30 fps for a default export with `-use_editlist 0` as the only change', async () => {
    const { dir, input } = await shared.project();
    const asDefault = await withSound();
    const name = 'use-editlist-only';
    const control = path.join(dir, `${name}.mp4`);
    let changed = 0;
    /** The render is the only call with `-movflags`; its last argument is the output, in the work folder. */
    const run: RunTool = async (job, clock) => {
      const output = job.args.at(-1);
      if (!job.args.includes('-movflags') || output === undefined) return runTool(job, clock);
      changed += 1;
      const end = await runTool({ ...job, args: [...job.args.slice(0, -1), '-use_editlist', '0', output] }, clock);
      fs.copyFileSync(path.join(job.cwd, output), control);
      return end;
    };
    // The input of the default export takes the place of the preset's. The application refuses this file itself: the
    // sound starts late in it and so ends too late. The copy is measured, so that the measure is judged and not the check.
    await expect(publishProject(PROJECT, 'web', { name, changeInput: () => asDefault(input), run }))
      .rejects.toMatchObject({ code: 'check_failed', message: expect.stringContaining('the duration of the audio stream') as string });
    expect(changed).toBe(1);

    const unchanged = await defaultExport();
    expect(fs.readFileSync(path.join(dir, expectedPath('published-assembly', name)), 'utf8'))
      .toBe(assemblyText(unchanged.assembly));
    expect(unchanged.assembly.format.frameRate).toBe(30);
    expect((await readMp4Facts(control)).editLists).toBe(0);

    expect(Math.max(...distances(await clickErrorsMs(unchanged.video)))).toBeLessThanOrEqual(CLICK_LIMIT_MS);
    expect(Math.min(...distances(await clickErrorsMs(control)))).toBeGreaterThan(CLICK_LIMIT_MS);
  });
});
