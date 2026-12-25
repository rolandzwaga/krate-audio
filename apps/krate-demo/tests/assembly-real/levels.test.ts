// Opt-in, never a gate case: SC-020, the levels of a finished video with the real FFmpeg
// (specs/krate-demo-phase15/tasks.md T035; plan sections 3.8 and 7.2). Collected only by vitest.assembly.config.ts
// (`npm run test:assembly`). The picture is small here, since only the sound is judged.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { beforeEach, describe, expect, it } from 'vitest';

import { prepareAudio } from '../../src/assembly/audio.ts';
import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import { runTool } from '../../src/assembly/ffmpeg.ts';
import type { EffectiveSettings } from '../../src/assembly/index.ts';
import type { WavData } from '../../src/capture/wav.ts';
import { systemClock } from '../../src/host/clock.ts';
import { realTools } from './media.ts';
import type { RealTools } from './media.ts';
import { clickSample, decodeAudio, readTone } from './read-back.ts';
import { defaultLoudness, PLUGIN_HZ, renderVideo, sharedDir, writeToneProject } from './tones.ts';
import type { RenderedVideo, ToneProject, ToneProjectSpec } from './tones.ts';

const dir = sharedDir();
let tools: RealTools = { ffmpeg: '', ffprobe: '' };

// In beforeEach and not beforeAll: Vitest reports the cases behind a failed beforeAll as skipped.
beforeEach(() => {
  tools = realTools();
});

const SETTINGS: Partial<EffectiveSettings> = {
  openingTitleMs: 1000, closingCardMs: 500, output: { size: { width: 1280, height: 720 }, frameRate: 30, codec: 'h264' },
};

/**
 * On the video's timeline, in ms: the plugin tone sounds from 1000 to 14000. The voices speak from 1000 to 4000 and from
 * 9000 to 12000, so the pause between them is at full level from 4500 to 8800.
 */
const SPEC: ToneProjectSpec = {
  videoSize: { width: 480, height: 300 }, frameRate: 30,
  parts: [{ contentMs: 8000, voiceMs: 3000 }, { contentMs: 5000, voiceMs: 3000 }],
};
const SPEECH: readonly (readonly [number, number])[] = [[1200, 3800], [9200, 11_800]];
const PAUSE = [4700, 8600] as const;

function projectIn(name: string, change: Partial<ToneProjectSpec> = {}): Promise<ToneProject> {
  return writeToneProject(tools, path.join(dir(), name), { ...SPEC, ...change });
}

let tones: Promise<ToneProject> | undefined;
const tonesProject = (): Promise<ToneProject> => (tones ??= projectIn('tones'));

async function expectLevels({ file, result }: RenderedVideo, targetLufs: number): Promise<void> {
  const { lufs, truePeakDbtp } = await defaultLoudness(tools, file);
  console.log(`target ${String(targetLufs)}: ${String(lufs)} LUFS, ${String(truePeakDbtp)} dBTP; the application measured `
    + `${String(result.loudnessLufs)} LUFS, ${String(result.truePeakDbtp)} dBTP`);
  expect(Math.abs(lufs - targetLufs)).toBeLessThanOrEqual(1);
  expect(truePeakDbtp).toBeLessThanOrEqual(-1);
}

describe('SC-020 levels', () => {
  it('meets the target and the true peak, with the plugin tone 12 dB lower under speech', async () => {
    const video = await renderVideo(tools, await tonesProject(), 'tones', { settings: SETTINGS });
    await expectLevels(video, -14);
    expect(video.result.warnings).toEqual([]);

    const audio = await decodeAudio(tools, video.file);
    expect({ sampleRate: audio.sampleRate, channels: audio.channels }).toEqual({ sampleRate: 48_000, channels: 2 });
    for (const channel of [0, 1]) {
      const levelIn = ([fromMs, toMs]: readonly [number, number]): number =>
        readTone(audio, fromMs * 48, toMs * 48, channel, PLUGIN_HZ).rmsDbfs;
      const inPause = levelIn(PAUSE);
      for (const speech of SPEECH) {
        const lowering = inPause - levelIn(speech);
        console.log(`channel ${String(channel)}, speech at ${String(speech[0])} ms: ${lowering.toFixed(3)} dB lower`);
        expect(Math.abs(lowering - 12)).toBeLessThanOrEqual(0.5);
      }
    }
  });

  it('meets a target of -20 LUFS', async () => {
    const video = await renderVideo(tools, await tonesProject(), 'quieter', { settings: { ...SETTINGS, targetLufs: -20 } });
    await expectLevels(video, -20);
  });

  it('warns about material that needs more than 24 dB', async () => {
    const project = await projectIn('quiet', { pluginDbfs: -50 });
    const { result: { gainsDb, warnings } } = await renderVideo(tools, project, 'quiet', { settings: SETTINGS });
    console.log(warnings.join('\n'));
    expect(gainsDb.plugin).toBe(24);
    const about = warnings.filter((warning) => warning.startsWith('the plugin audio is very quiet'));
    expect(about).toHaveLength(1);
    const [, needed, given] = /needs a gain of ([\d.]+) dB and gets ([\d.]+) dB/.exec(about[0] ?? '') ?? [];
    expect(Number(needed)).toBeGreaterThan(24);
    expect(Number(given)).toBe(24);
  });

  it('an impulse that the limiter lowers stays on its sample', async () => {
    const clicks = [220_001, 330_007]; // of the content; both lie in the pause
    const [first, ...rest] = SPEC.parts;
    if (first === undefined) throw new Error('no first part');
    const project = await projectIn('impulse', { pluginDbfs: -26, parts: [{ ...first, clicks }, ...rest] });
    const work = path.join(project.dir, 'render', '.work');
    fs.mkdirSync(work, { recursive: true });
    const prepared = await prepareAudio(createVideoCompositor().build(project.input({ settings: SETTINGS })), {
      run: runTool, clock: systemClock, fs: nodeRenderFs, projectDir: project.dir, tools, env: { ...process.env },
      signal: new AbortController().signal, onProgress: () => undefined, work,
    });
    const raw = (name: string): WavData => {
      const samples = new Float32Array(new Uint8Array(fs.readFileSync(path.join(work, name))).buffer);
      return { sampleRate: 48_000, channels: 2, frames: samples.length / 2, samples };
    };
    const mix = raw('mix.f32'); // before the gain of the mix and the limiter
    const limited = raw('limited.f32'); // before encoding
    const limit = 10 ** (prepared.limiterDbtp / 20);
    const mixGain = 10 ** ((prepared.gainsDb.mix ?? 0) / 20);

    expect(limited.frames).toBe(mix.frames);
    for (const click of clicks) {
      const at = 1000 * 48 + click;
      const level = (audio: WavData): number => Math.abs(audio.samples[2 * at] ?? 0);
      console.log(`impulse at ${String(at)}: ${(level(mix) * mixGain).toFixed(3)} limited to ${level(limited).toFixed(3)}, `
        + `limit ${limit.toFixed(3)}`);
      expect(clickSample(mix, at - 4000, at + 4000)).toBe(at);
      expect(level(mix) * mixGain).toBeGreaterThan(limit); // so the limiter has to lower it
      expect(clickSample(limited, at - 4000, at + 4000)).toBe(at);
    }
    const peak = limited.samples.reduce((highest, sample) => Math.max(highest, Math.abs(sample)), 0);
    expect(peak).toBeLessThanOrEqual(limit + 1e-6); // the filter gets the limit with 6 decimals

    const { truePeakDbtp } = await defaultLoudness(tools, path.join(work, prepared.file));
    expect(truePeakDbtp).toBeLessThanOrEqual(-1);
  });
});
