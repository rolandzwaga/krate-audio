// Opt-in, never a gate case: SC-022, two renders of one assembly with the real FFmpeg
// (specs/krate-demo-phase15/tasks.md T035; plan section 7.2). Collected only by vitest.assembly.config.ts
// (`npm run test:assembly`). No file hash is compared.

import { beforeEach, describe, expect, it } from 'vitest';

import { realTools } from './media.ts';
import type { RealTools } from './media.ts';
import { defaultLoudness, probeVideo, renderFile, renderVideo, sharedDir, toolOutput, writeToneProject } from './tones.ts';
import type { Probed } from './tones.ts';

const dir = sharedDir();
let tools: RealTools = { ffmpeg: '', ffprobe: '' };

// In beforeEach and not beforeAll: Vitest reports the cases behind a failed beforeAll as skipped.
beforeEach(() => {
  tools = realTools();
});

/** Without the file's name, and without its size and the rates that follow from it: they are the encoder's, not facts. */
function factsOf({ streams, format, chapters }: Probed): unknown {
  const kept = (entry: Readonly<Record<string, unknown>>): unknown =>
    Object.fromEntries(Object.entries(entry).filter(([name]) => !['filename', 'size', 'bit_rate'].includes(name)));
  return { streams: streams.map(kept), format: kept(format), chapters };
}

/** The PSNR of every pair of frames (https://ffmpeg.org/ffmpeg-filters.html#psnr); `second` starts at frame `from`. */
async function psnrOf(first: string, second: string, from = 0): Promise<readonly number[]> {
  const { stdout } = await toolOutput(tools.ffmpeg, ['-nostdin', '-v', 'error', '-i', first, '-i', second, '-lavfi',
    `[1:v]trim=start_frame=${String(from)},setpts=PTS-STARTPTS[b];[0:v][b]psnr=stats_file=-`, '-an', '-f', 'null', '-']);
  return [...stdout.matchAll(/\bpsnr_avg:(\S+)/g)]
    .map(([, value]) => (value === 'inf' ? Number.MAX_VALUE : Number(value)));
}

const smallest = (values: readonly number[]): number => values.reduce((a, b) => Math.min(a, b), Number.MAX_VALUE);

describe('SC-022 two renders', () => {
  it('two renders of one assembly have the same facts, the same loudness and the same picture', async () => {
    const project = await writeToneProject(tools, dir(), {
      leadInMs: 500,
      parts: [{ contentMs: 2016, gapMs: 433, voiceMs: 1700 }, { contentMs: 1733, voiceMs: 1267 }],
    });
    const first = await renderVideo(tools, project, 'first', { settings: { openingTitleMs: 1000, closingCardMs: 1000 } });
    const second = await renderFile(tools, project, 'first', 'second');

    const probed = [await probeVideo(tools, first.file), await probeVideo(tools, second.file)] as const;
    expect(factsOf(probed[1])).toEqual(factsOf(probed[0]));
    for (const { streams, chapters } of probed) {
      const video = streams.find((stream) => stream['codec_type'] === 'video');
      expect(video?.['nb_read_frames']).toBe(String(first.assembly.totalFrames));
      expect(chapters).toHaveLength(4);
    }

    const loudness = [await defaultLoudness(tools, first.file), await defaultLoudness(tools, second.file)] as const;
    expect(Math.abs(loudness[0].lufs - loudness[1].lufs)).toBeLessThanOrEqual(0.1);

    const psnr = await psnrOf(first.file, second.file);
    console.log(`smallest PSNR ${smallest(psnr) === Number.MAX_VALUE ? 'inf' : String(smallest(psnr))} dB, loudness `
      + `${String(loudness[0].lufs)} and ${String(loudness[1].lufs)} LUFS`);
    expect(psnr).toHaveLength(first.assembly.totalFrames);
    expect(smallest(psnr)).toBeGreaterThanOrEqual(45); // false for NaN too
    // The control: one frame out of step is far under the bar.
    expect(smallest(await psnrOf(first.file, second.file, 1))).toBeLessThan(45);
  });
});
