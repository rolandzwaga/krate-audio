// Opt-in, never a gate case: SC-026, the plugin's sound begins after the voice in a finished video
// (specs/krate-demo-phase22/tasks.md T083; plan section 7.2, row 026). Collected only by vitest.assembly.config.ts
// (`npm run test:assembly`). The segment was recorded with the file's own timing; its voice came later and is 2000 ms too
// long for the narration wait, so the application freezes the picture at the wait's end and the sound waits with it.

import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import type { Assembly } from '../../src/assembly/index.ts';
import { curveGainAt } from '../../src/assembly/mix.ts';
import { readWav } from '../../src/capture/wav.ts';
import type { WavData } from '../../src/capture/wav.ts';
import { judgeSegments, layOut } from '../../src/narration/fit.ts';
import type { SegmentLog } from '../../src/narration/fit.ts';
import { hashFile } from '../../src/project/hash.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { writeFloatWav } from '../helpers/capture-wav.ts';
import { LATENCIES_MS } from './media.ts';
import type { ProjectSpec } from './project.ts';
import { publishProject, usePublishingProject } from './published.ts';
import { decodeAudio, readTone } from './read-back.ts';

const PLUGIN_HZ = 3000;
const VOICE_HZ = 440; // the tone of project.ts's narration track

// ---- The times, in ms -----------------------------------------------------------------------------------------------

const OPENING_MS = 1000;
const LEAD_IN_MS = 500;
/** In the content: the narration wait, then a note and the time to hear it. */
const WAIT_MS = 3000;
const LISTEN_MS = 4000;
/** With the 300 ms after it the voice needs 5000 ms, 2000 ms more than the wait has. */
const VOICE_MS = 4700;
const HOLD_MS = 2000;

/** On the video's timeline. */
const SEGMENT_AT = OPENING_MS + LEAD_IN_MS;
const WAIT_END = SEGMENT_AT + WAIT_MS;
const VOICE_END = SEGMENT_AT + VOICE_MS;
const SOUND_START = VOICE_END + 300;
const SOUND_END = SOUND_START + LISTEN_MS;
/** The lowering ends 500 ms after the voice. */
const FULL_LEVEL = VOICE_END + 500;

const WINDOW_MS = 10;

// ---- The project ----------------------------------------------------------------------------------------------------

const ID = 'talk';
const TEXT = 'The filter opens with every note. Now listen to it.';

const DEMO: DemoFile = {
  schemaVersion: 1, pluginId: 'test-plugin', pluginVersion: '1.0.0', title: 'The demonstration', targetDurationMs: 60_000,
  segments: [{
    id: ID, title: 'Talk, then listen', purpose: 'Test.', documentationReferences: [], startTimeMs: LEAD_IN_MS,
    actions: [
      { type: 'wait', durationMs: WAIT_MS, untilNarrationEnds: true },
      { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: LISTEN_MS },
      { type: 'wait', durationMs: LISTEN_MS },
    ],
    narrationSegmentId: `${ID}-text`,
  }],
  narration: [{ id: `${ID}-text`, demoSegmentId: ID, text: TEXT, estimatedDurationMs: 2500 }],
};

/** The recording's log: no hold was added while it was made, so every action has its moment of the file. */
const LOG: SegmentLog = {
  capture: {
    content: { startSample: 96_000, endSample: 96_000 + (WAIT_MS + LISTEN_MS) * 48 }, markers: [],
    audio: { peak: [0.2, 0.2], rmsDbfs: -20, frames: 480_000, sampleRate: 48_000, channels: 2 },
  },
  actions: [0, WAIT_MS, WAIT_MS].map((ms, i) => ({ path: `/segments/0/actions/${String(i)}`, sample: ms * 48 })),
};

/** From the application's own arithmetic, so that the video shows what a user's project would. */
const FIT = layOut(DEMO, judgeSegments(DEMO, new Map([[ID, {
  narrationSegmentId: `${ID}-text`, demoSegmentId: ID, state: 'current', sha256: 'a'.repeat(64), durationMs: VOICE_MS,
}]]), new Map([[ID, LOG]]), true));

/** The picture is small and at 30 fps, since only the sound is judged. */
const SPEC: ProjectSpec = {
  segments: [{ id: ID, title: 'Talk, then listen', text: TEXT, skipMs: 0,
    recording: { preRollOffsetMs: LATENCIES_MS[0], videoSize: { width: 480, height: 300 }, frameRate: 30,
      tone: { frequencyHz: PLUGIN_HZ, rmsDbfs: -20 } } }],
  fit: FIT,
  settings: { openingTitleMs: OPENING_MS, closingCardMs: 500, sectionTitleMs: 1000 },
};
const shared = usePublishingProject(SPEC);

interface Finished { readonly audio: WavData; readonly assembly: Assembly }

/** Publishes the project after its recording was made silent up to the end of the wait. */
async function publish(): Promise<Finished> {
  const { dir, tools, input } = await shared.project();
  const recording = input.recordings.get(ID);
  if (recording === undefined) throw new Error(`no recording of ${ID}`);
  const file = path.join(dir, recording.audio.path);
  const read = await readWav(file);
  if (!read.ok) throw new Error(read.reason);
  const { sampleRate, frames, channels, samples } = read.wav;
  const noteOn = recording.content.startSample + (WAIT_MS * sampleRate) / 1000;
  writeFloatWav(file, { sampleRate, frames, channels: Array.from({ length: channels }, (_, c) =>
    (n: number): number => (n < noteOn ? 0 : samples[n * channels + c] ?? 0)) });
  const audio = { path: recording.audio.path, sha256: (await hashFile(file)).sha256 };

  const { assembly, video } = await publishProject(SPEC, 'web', {
    changeInput: (wanted) => ({ ...wanted, recordings: new Map([[ID, { ...recording, audio }]]) }),
  });
  return { assembly, audio: await decodeAudio(tools, video) };
}

let made: Promise<Finished> | undefined;
/** Made once, by the first case that asks for it. */
const finished = (): Promise<Finished> => (made ??= publish());

// ---- Levels ---------------------------------------------------------------------------------------------------------

function levelIn({ sampleRate, ...rest }: WavData, fromMs: number, toMs: number, channel: number, hz: number): number {
  const sampleAt = (ms: number): number => Math.round((ms * sampleRate) / 1000);
  return readTone({ sampleRate, ...rest }, sampleAt(fromMs), sampleAt(toMs), channel, hz).rmsDbfs;
}

/** The plugin's level where nothing lowers it. */
const levelAfter = (audio: WavData, channel: number): number =>
  levelIn(audio, FULL_LEVEL + 100, SOUND_END - 100, channel, PLUGIN_HZ);

/** The starts of the 10 ms windows that fill `[fromMs, toMs)`. */
const windows = (fromMs: number, toMs: number): readonly number[] =>
  Array.from({ length: (toMs - fromMs) / WINDOW_MS }, (_, i) => fromMs + i * WINDOW_MS);

describe('SC-026 voice, then sound', () => {
  it('the voice needs 2000 ms more than the wait has, and they are added at its end', () => {
    expect(FIT.items).toHaveLength(1);
    expect(FIT.items[0]).toMatchObject({
      kind: 'segment', result: 'fits', missingMs: HOLD_MS, startMs: LEAD_IN_MS, contentMs: WAIT_MS + LISTEN_MS,
      holds: [{ marker: null, place: 'narration_wait', atContentMs: WAIT_MS, holdMs: HOLD_MS }],
      narration: { source: 'voice', startMs: LEAD_IN_MS, endMs: LEAD_IN_MS + VOICE_MS },
    });
    expect(OPENING_MS + FIT.durationMs).toBe(SOUND_END);
  });

  it("from 10 ms after the wait's planned end to 300 ms after the voice the plugin is 60 dB under its later level", async () => {
    const { audio } = await finished();
    expect({ sampleRate: audio.sampleRate, channels: audio.channels }).toEqual({ sampleRate: 48_000, channels: 2 });
    for (const channel of [0, 1]) {
      const later = levelAfter(audio, channel);
      const levels = windows(WAIT_END + 10, SOUND_START).map((at) =>
        ({ at, under: later - levelIn(audio, at, at + WINDOW_MS, channel, PLUGIN_HZ) }));
      const loudest = levels.reduce((a, b) => (b.under < a.under ? b : a));
      console.log(`channel ${String(channel)}: ${later.toFixed(2)} dBFS after the wait; before it at least `
        + `${loudest.under.toFixed(2)} dB lower, at ${String(loudest.at)} ms`);

      expect(levels).toHaveLength(199);
      expect(later).toBeGreaterThan(-40); // recorded at -20 dBFS: without the sound there is nothing to compare with
      // The voice speaks up to its planned end, so the sound is judged under it and not in an empty video.
      expect(levelIn(audio, VOICE_END - 100, VOICE_END, channel, VOICE_HZ)).toBeGreaterThan(-40);
      expect(loudest.under).toBeGreaterThanOrEqual(60);
    }
  });

  it('from 10 ms after its planned start the plugin is within 1 dB of the gain curve', async () => {
    const { audio, assembly: { audio: { gainCurve } } } = await finished();
    const curveDb = (ms: number): number => 20 * Math.log10(curveGainAt(gainCurve, Math.round(ms * 48)));
    // The curve still rises when the sound starts: 12 dB in the 500 ms after the voice.
    expect(curveDb(SOUND_START)).toBeCloseTo(-12 * (1 - 300 / 500), 1);
    expect(curveDb(FULL_LEVEL)).toBeCloseTo(0, 6);

    // The last window ends before the fade at the end of the content.
    const starts = windows(SOUND_START + 10, SOUND_END - 10);
    expect(starts).toHaveLength(398);
    for (const channel of [0, 1]) {
      const later = levelAfter(audio, channel);
      const errors = starts.map((at) => {
        const wanted = later + curveDb(at + WINDOW_MS / 2);
        return { at, off: Math.abs(levelIn(audio, at, at + WINDOW_MS, channel, PLUGIN_HZ) - wanted) };
      });
      const worst = errors.reduce((a, b) => (b.off > a.off ? b : a));
      console.log(`channel ${String(channel)}: off by at most ${worst.off.toFixed(3)} dB, at ${String(worst.at)} ms`);
      expect(later).toBeGreaterThan(-40);
      expect(worst.off).toBeLessThanOrEqual(1);
    }
  });
});
