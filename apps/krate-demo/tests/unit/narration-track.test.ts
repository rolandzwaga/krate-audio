// The narration track (specs/krate-demo-phase14/tasks.md T041; plan section 3.12 "Track"; spec FR-034, SC-013), built from
// a hand-written fit and read back through `readWav`.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { readWav } from '../../src/capture/wav.ts';
import type { WavData } from '../../src/capture/wav.ts';
import type { FitSegment, NarrationFit, NarrationProject } from '../../src/narration/index.ts';
import { buildNarrationTrack, writeTrackTo } from '../../src/narration/track.ts';
import { nodeNarrationFs } from '../../src/narration/wav-writer.ts';
import type { NarrationFs } from '../../src/narration/wav-writer.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const RATE = 48_000;
const TRACK = 'media/narration.wav';
const PREVIEW_TRACK = 'render/preview-narration.wav';

// The second start lies between two whole milliseconds, on sample 96001.
const SECOND_START_MS = 96_001 / 48;
const DURATION_MS = SECOND_START_MS + 2200;
const TRACK_FRAMES = 201_601;
/** Where each voice of `FIT` has to be, in samples: stereo of 1500 ms, mono of 700 ms. */
const PLACED = [
  { voice: 'voice/first_voice.wav', start: 0, frames: 72_000, channels: 2 },
  { voice: 'voice/second_voice.wav', start: 96_001, frames: 33_600, channels: 1 },
] as const;

function fitSegment(id: string, startMs: number, contentMs: number, voiceMs: number, voiced: boolean): FitSegment {
  return {
    kind: 'segment', segmentId: id, startMs, contentMs, holds: [],
    narration: { narrationSegmentId: `${id}_voice`, source: voiced ? 'voice' : 'estimate', startMs, endMs: startMs + voiceMs,
      voicePath: voiced ? `voice/${id}_voice.wav` : null },
    voiceState: voiced ? 'current' : 'missing', result: voiced ? 'fits' : 'no_voice', missingMs: 0,
  };
}

/** Two voices, a gap, and a last segment that has only its estimate. */
const FIT: NarrationFit = {
  items: [
    fitSegment('first', 0, SECOND_START_MS - 300, 1500, true),
    { kind: 'gap', afterSegmentId: 'first', startMs: SECOND_START_MS - 300, lengthMs: 300 },
    fitSegment('second', SECOND_START_MS, 1000, 700, true),
    fitSegment('third', SECOND_START_MS + 1000, 1200, 1000, false),
  ],
  durationMs: DURATION_MS,
};

const temp = useTempDir('krate-demo-p14-track-');

/** All three voices are current on disk, so only the fit decides that the third one is not heard. */
function voicedProject(): Promise<NarrationTestProject> {
  return buildNarrationProject(temp.path, [
    { id: 'first', voice: { durationMs: 1500, channels: 2 } },
    { id: 'second', voice: { durationMs: 700 } },
    { id: 'third', voice: { durationMs: 1000 } },
  ]);
}

async function wavOf(built: NarrationTestProject, relative: string): Promise<WavData> {
  const read = await readWav(path.join(built.dir, relative));
  if (!read.ok) throw new Error(read.reason);
  return read.wav;
}

async function trackState(project: NarrationProject): Promise<string | undefined> {
  return (await project.pm.status()).lines.find((l) => l.kind === 'narration-track')?.state;
}

/** The real file system with a rename that fails with `code` the first `failures` times. */
function failingRename(code: string, failures: number): { readonly seam: NarrationFs; readonly calls: () => number } {
  let calls = 0;
  const seam: NarrationFs = {
    ...nodeNarrationFs,
    rename: (from, to) => {
      calls += 1;
      return calls <= failures
        ? Promise.reject(Object.assign(new Error(`${code}: simulated`), { code }))
        : nodeNarrationFs.rename(from, to);
    },
  };
  return { seam, calls: () => calls };
}

const temporaryFiles = (built: NarrationTestProject): string[] =>
  fs.readdirSync(path.join(built.dir, 'media')).filter((name) => name.endsWith('.tmp'));

/** The SHA-256 of every file of the project, by its path in the project. */
function fileHashes(built: NarrationTestProject): Record<string, string> {
  const files = fs.readdirSync(built.dir, { recursive: true, withFileTypes: true }).filter((entry) => entry.isFile());
  return Object.fromEntries(files.map((entry) => {
    const file = path.join(entry.parentPath, entry.name);
    return [path.relative(built.dir, file).split(path.sep).join('/'), sha256Hex(fs.readFileSync(file))];
  }));
}

describe('buildNarrationTrack (FR-034, SC-013)', () => {
  it('length, positions and silence', async () => {
    const built = await voicedProject();
    await buildNarrationTrack(await built.open(), FIT, nodeNarrationFs);

    const track = await wavOf(built, TRACK);
    expect(track.sampleRate).toBe(RATE);
    expect(track.channels).toBe(2);
    expect(track.frames).toBe(TRACK_FRAMES);
    expect(Math.abs(track.frames - (DURATION_MS * RATE) / 1000)).toBeLessThanOrEqual(1);

    // The assets laid over silence, then every sample of the track compared; the third segment stays silent.
    const expected = new Float32Array(TRACK_FRAMES * 2);
    for (const { voice, start, frames, channels } of PLACED) {
      const asset = await wavOf(built, voice);
      expect(asset.frames).toBe(frames);
      expect(asset.channels).toBe(channels);
      for (let n = 0; n < frames; n += 1) {
        for (const c of [0, 1]) {
          expected[(start + n) * 2 + c] = asset.samples[channels === 2 ? n * 2 + c : n] ?? NaN;
        }
      }
    }
    // Counted, not a running maximum: `Math.max` over a NaN would not name what differs.
    const differing = expected.reduce((count, x, i) => (x === track.samples[i] ? count : count + 1), 0);
    expect(differing).toBe(0);
    expect(temporaryFiles(built)).toEqual([]);
  });

  it('mono goes to both channels', async () => {
    const built = await voicedProject();
    await buildNarrationTrack(await built.open(), FIT, nodeNarrationFs);

    const { samples } = await wavOf(built, TRACK);
    const { start, frames } = PLACED[1];
    let differing = 0;
    let peak = 0;
    for (let n = start; n < start + frames; n += 1) {
      const left = samples[n * 2] ?? NaN;
      if (left !== samples[n * 2 + 1]) differing += 1;
      peak = Math.max(peak, Math.abs(left));
    }
    expect(differing).toBe(0);
    expect(peak).toBeGreaterThan(0.2); // the helper's tone has an amplitude of 0.25
  });

  it('a segment with an estimate is silent', async () => {
    const built = await voicedProject();
    await buildNarrationTrack(await built.open(), FIT, nodeNarrationFs);

    const { samples } = await wavOf(built, TRACK);
    const third = samples.subarray((96_001 + RATE) * 2);
    expect(third.length).toBe(57_600 * 2);
    expect(third.every((x) => x === 0)).toBe(true);
  });

  it('recorded and current', async () => {
    const built = await voicedProject();
    const project = await built.open();
    expect(await trackState(project)).toBeUndefined(); // no entry, so no status line

    const entry = await buildNarrationTrack(project, FIT, nodeNarrationFs);

    expect(entry).toMatchObject({ kind: 'narration-track', path: TRACK,
      sha256: sha256Hex(fs.readFileSync(path.join(built.dir, TRACK))) });
    expect(await trackState(await built.open())).toBe('current');
  });

  it('one EPERM on the rename, then success', async () => {
    const built = await voicedProject();
    const project = await built.open();
    const { seam, calls } = failingRename('EPERM', 1);

    await buildNarrationTrack(project, FIT, seam);

    expect(calls()).toBe(2);
    expect((await wavOf(built, TRACK)).frames).toBe(TRACK_FRAMES);
    expect(await trackState(project)).toBe('current');
    expect(temporaryFiles(built)).toEqual([]);
  });

  it("a lasting EBUSY: track_write_failed, the old track's bytes unchanged, no temporary file left", async () => {
    const built = await voicedProject();
    const project = await built.open();
    await buildNarrationTrack(project, FIT, nodeNarrationFs);
    const old = fs.readFileSync(path.join(built.dir, TRACK));
    const { seam, calls } = failingRename('EBUSY', Infinity);

    await expect(buildNarrationTrack(project, { ...FIT, durationMs: DURATION_MS + 1000 }, seam)).rejects.toMatchObject({
      name_: 'track_write_failed',
      message: `${TRACK} could not be written: EBUSY: simulated`,
    });

    expect(calls()).toBeGreaterThan(1);
    expect(fs.readFileSync(path.join(built.dir, TRACK)).equals(old)).toBe(true);
    expect(await trackState(await built.open())).toBe('current');
    expect(temporaryFiles(built)).toEqual([]);
  });

  it('a voice that runs past the end of the timeline writes no track', async () => {
    const built = await voicedProject();
    const project = await built.open();

    await expect(buildNarrationTrack(project, { ...FIT, durationMs: SECOND_START_MS + 500 }, nodeNarrationFs))
      .rejects.toMatchObject({ name_: 'track_write_failed' });

    expect(fs.existsSync(path.join(built.dir, TRACK))).toBe(false);
    expect(temporaryFiles(built)).toEqual([]);
    expect(await trackState(project)).toBeUndefined(); // no entry, so no status line
  });
});

describe('writeTrackTo (specs/krate-demo-phase15 T015, FR-018)', () => {
  it('writeTrackTo writes the bytes buildNarrationTrack writes', async () => {
    const built = await voicedProject();
    const { sha256 } = await buildNarrationTrack(await built.open(), FIT, nodeNarrationFs);

    await writeTrackTo(built.dir, FIT, path.join(built.dir, PREVIEW_TRACK), nodeNarrationFs);

    expect(fileHashes(built)[PREVIEW_TRACK]).toBe(sha256);
  });

  it('writeTrackTo records nothing', async () => {
    const built = await voicedProject();
    const before = fileHashes(built);
    expect(before).toHaveProperty(['project.json']);

    await writeTrackTo(built.dir, FIT, path.join(built.dir, PREVIEW_TRACK), nodeNarrationFs);

    const { [PREVIEW_TRACK]: written, ...others } = fileHashes(built);
    expect(written).toBeDefined();
    expect(others).toEqual(before);
  });

  it('a failed write is track_write_failed, names the file and leaves the previous one', async () => {
    const built = await voicedProject();
    const target = path.join(built.dir, PREVIEW_TRACK);
    await writeTrackTo(built.dir, FIT, target, nodeNarrationFs);
    const before = fileHashes(built);
    const { seam, calls } = failingRename('EBUSY', Infinity);

    await expect(writeTrackTo(built.dir, { ...FIT, durationMs: DURATION_MS + 1000 }, target, seam)).rejects.toMatchObject({
      name_: 'track_write_failed',
      message: `${PREVIEW_TRACK} could not be written: EBUSY: simulated`,
    });

    expect(calls()).toBeGreaterThan(1);
    expect(fileHashes(built)).toEqual(before); // and so no temporary file either
  });
});
