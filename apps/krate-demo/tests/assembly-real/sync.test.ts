// Opt-in, never a gate case: SC-017, picture, voice, plugin audio and subtitles of a finished video at their planned
// times (specs/krate-demo-phase15/tasks.md T034; plan section 7.2). The planned times come from the hand-made fits.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { srtText } from '../../src/assembly/cues.ts';
import { productionSeams } from '../../src/capture/seams.ts';
import type { WavData } from '../../src/capture/wav.ts';
import { LATENCIES_MS } from './media.ts';
import { fitSegment, MAIN, OPENING_MS, useProject } from './project.ts';
import type { ProjectSpec } from './project.ts';
import { changedPixels, clickSample, decodeAudio, lumaFrames, readTone } from './read-back.ts';

const main = useProject(MAIN);

/** One frame at 60 fps, the bar for every click. */
const CLICK_LIMIT_MS = 16.7;
/** How far around its planned time a click is looked for, well beyond the bar. */
const CLICK_SEARCH_MS = 100;

/** How far the click near `plannedMs` is from there. */
function clickErrorMs(audio: WavData, plannedMs: number): number {
  const sampleAt = (ms: number): number => Math.round((ms * audio.sampleRate) / 1000);
  const found = clickSample(audio, sampleAt(plannedMs - CLICK_SEARCH_MS), sampleAt(plannedMs + CLICK_SEARCH_MS));
  if (found === null) throw new Error(`no click within ${String(CLICK_SEARCH_MS)} ms of ${String(plannedMs)} ms`);
  return Math.abs((found * 1000) / audio.sampleRate - plannedMs);
}

/** MAIN's narrations on the timeline of the video. */
const NARRATIONS = MAIN.fit.items.flatMap((item) => (item.kind === 'segment'
  ? [{ id: item.narration.narrationSegmentId, startMs: OPENING_MS + item.narration.startMs,
    endMs: OPENING_MS + item.narration.endMs }] : []));

describe('SC-017 synchronisation', () => {
  it('the click at the first sample of each voice is within 16.7 ms of its planned time', async () => {
    const { tools } = await main.project();
    const audio = await decodeAudio(tools, (await main.render('export')).video);
    const errors = NARRATIONS.map(({ startMs }) => clickErrorMs(audio, startMs));
    console.log(`voice clicks off by ${errors.map((ms) => ms.toFixed(3)).join(', ')} ms`);
    expect(errors).toHaveLength(3);
    expect(Math.max(...errors)).toBeLessThanOrEqual(CLICK_LIMIT_MS);
  });

  it('the subtitles of each narration are drawn from its start to its end, within one frame', async () => {
    const { tools } = await main.project();
    const { video } = await main.render('export');
    /** Unbroken stretches of frames with something in the subtitle band; `to` is not included. */
    const drawn: { from: number; to: number }[] = [];
    let n = 0;
    for await (const frame of lumaFrames(tools, video)) {
      const bandHeight = frame.height / 12; // DS7
      const band = { x: 0, y: frame.height - bandHeight, width: frame.width, height: bandHeight };
      if (changedPixels(frame, band).count > 0) {
        const last = drawn.at(-1);
        if (last?.to === n) last.to = n + 1;
        else drawn.push({ from: n, to: n + 1 });
      }
      n += 1;
    }
    console.log(`subtitles in frames ${drawn.map((d) => `${String(d.from)} to ${String(d.to - 1)}`).join(', ')}`);
    expect(drawn).toHaveLength(NARRATIONS.length);
    for (const [i, { startMs, endMs }] of NARRATIONS.entries()) {
      expect(Math.abs((drawn[i]?.from ?? Infinity) - (startMs * 60) / 1000)).toBeLessThanOrEqual(1);
      expect(Math.abs((drawn[i]?.to ?? Infinity) - (endMs * 60) / 1000)).toBeLessThanOrEqual(1);
    }
  });

  it('ffprobe reads the times of the cues from the SRT file, to 1 ms', async () => {
    const { dir, tools } = await main.project();
    const { cues } = (await main.render('export')).assembly;
    // The cues themselves cover each narration's interval, and the first one has more than one cue.
    for (const { id, startMs, endMs } of NARRATIONS) {
      const own = cues.filter((cue) => cue.narrationSegmentId === id);
      expect(Math.abs((own[0]?.startMs ?? Infinity) - startMs)).toBeLessThanOrEqual(1);
      expect(Math.abs((own.at(-1)?.endMs ?? Infinity) - endMs)).toBeLessThanOrEqual(1);
    }
    expect(cues.length).toBeGreaterThan(NARRATIONS.length);

    const file = path.join(dir, 'media', 'subtitles.srt');
    fs.writeFileSync(file, srtText(cues));
    const probed = await productionSeams.runTool(tools.ffprobe, ['-v', 'error', '-show_entries',
      'packet=pts_time,duration_time', '-of', 'json', file], { env: { ...process.env }, timeoutMs: 60_000 });
    expect(probed.status, probed.stderr).toBe(0);
    const { packets } = JSON.parse(probed.stdout) as
      { readonly packets: readonly { readonly pts_time: string; readonly duration_time: string }[] };
    expect(packets).toHaveLength(cues.length);
    for (const [i, cue] of cues.entries()) {
      const startMs = Number(packets[i]?.pts_time) * 1000;
      const endMs = startMs + Number(packets[i]?.duration_time) * 1000;
      // Rounded to whole microseconds, ffprobe's precision.
      expect(Math.round(Math.abs(startMs - cue.startMs) * 1000)).toBeLessThanOrEqual(1000);
      expect(Math.round(Math.abs(endMs - cue.endMs) * 1000)).toBeLessThanOrEqual(1000);
    }
  });
});

// ---- Three rates and channel counts in one video --------------------------------------------------------------------

const RATES_OPENING_MS = 500;
const RATES_TONE = { frequencyHz: 1000, rmsDbfs: -20 } as const;
const RATES_SIZE = { width: 640, height: 400 };

/**
 * One recording each. `click` is a sample of the content in the recording's own rate; `heldBeforeMs` is the length of
 * the holds before it. `toneMs` is a stretch of the content without the click, a hold or a join.
 */
const RATES = [
  { id: 'cd', sampleRate: 44_100, channels: 2, startMs: 0, click: 40_001, heldBeforeMs: 0, toneMs: [100, 800] },
  { id: 'mono', sampleRate: 48_000, channels: 1, startMs: 1500, click: 43_210, heldBeforeMs: 400, toneMs: [50, 450] },
  { id: 'high', sampleRate: 96_000, channels: 2, startMs: 3300, click: 100_003, heldBeforeMs: 0, toneMs: [100, 950] },
] as const;

/** No voice, so the plugin audio is the only sound and is never lowered. */
const RATES_PROJECT: ProjectSpec = {
  segments: RATES.map(({ id, sampleRate, channels, click }, i) => ({
    id, title: `Recorded at ${String(sampleRate)} Hz`, text: 'Listen to the tone.', skipMs: 0,
    recording: { preRollOffsetMs: LATENCIES_MS[i] ?? LATENCIES_MS[0], videoSize: RATES_SIZE, sampleRate, channels,
      clicks: [click], tone: RATES_TONE },
  })),
  fit: {
    items: [
      fitSegment('cd', 'estimate', { startMs: 0, contentMs: 1500, narrationEndMs: 1000 }),
      fitSegment('mono', 'estimate', { startMs: 1500, contentMs: 1400, holds: [[500, 400]], narrationEndMs: 2500 }),
      fitSegment('high', 'estimate', { startMs: 3300, contentMs: 1600, narrationEndMs: 4300 }),
    ],
    durationMs: 4900,
  },
  settings: { openingTitleMs: RATES_OPENING_MS, closingCardMs: 500, sectionTitleMs: 1000,
    output: { size: { width: 1280, height: 720 }, frameRate: 30 } },
};
const rates = useProject(RATES_PROJECT);

describe('SC-017 recordings of 44.1 kHz stereo, 48 kHz mono and 96 kHz stereo in one video', () => {
  it('each click is within 16.7 ms of its planned time', async () => {
    const { tools } = await rates.project();
    const audio = await decodeAudio(tools, (await rates.render('export')).video);
    const errors = RATES.map(({ sampleRate, startMs, click, heldBeforeMs }) =>
      clickErrorMs(audio, RATES_OPENING_MS + startMs + heldBeforeMs + (click * 1000) / sampleRate));
    console.log(`plugin clicks off by ${errors.map((ms) => ms.toFixed(3)).join(', ')} ms`);
    expect(Math.max(...errors)).toBeLessThanOrEqual(CLICK_LIMIT_MS);
  });

  it('each tone is 1000 Hz ± 1 Hz, in both channels', async () => {
    const { tools, input } = await rates.project();
    // The recordings are what the criterion names.
    expect([...input.recordings.values()].map(({ sampleRate, channels }) => [sampleRate, channels]))
      .toEqual([[44_100, 2], [48_000, 1], [96_000, 2]]);

    const audio = await decodeAudio(tools, (await rates.render('export')).video);
    expect(audio.channels).toBe(2);
    for (const { id, startMs, toneMs: [fromMs, toMs] } of RATES) {
      const sampleAt = (contentMs: number): number =>
        Math.round(((RATES_OPENING_MS + startMs + contentMs) * audio.sampleRate) / 1000);
      for (const channel of [0, 1]) {
        const { frequencyHz, rmsDbfs } = readTone(audio, sampleAt(fromMs), sampleAt(toMs), channel, 1000);
        console.log(`${id}, channel ${String(channel)}: ${frequencyHz.toFixed(3)} Hz at ${rmsDbfs.toFixed(2)} dBFS`);
        expect(Math.abs(frequencyHz - 1000)).toBeLessThanOrEqual(1);
        // Recorded at -20 dBFS and raised to about the target: an empty channel is far below this.
        expect(rmsDbfs).toBeGreaterThan(-30);
      }
    }
  });
});
