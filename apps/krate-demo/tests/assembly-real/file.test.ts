// Opt-in, never a gate case: SC-018, the finished file, and SC-019, its colours (specs/krate-demo-phase15/tasks.md
// T034; plan section 7.2).

import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import { productionSeams } from '../../src/capture/seams.ts';
import type { ToolResult } from '../../src/capture/seams.ts';
import { COLOUR_AREAS } from './media.ts';
import { MAIN, MAIN_VIDEO_MS, pictureAt, useProject } from './project.ts';
import type { Rendered } from './project.ts';
import { readColours, yuvFrames } from './read-back.ts';

const shared = useProject(MAIN);

const run = (exe: string, args: readonly string[]): Promise<ToolResult> =>
  productionSeams.runTool(exe, args, { env: { ...process.env }, timeoutMs: 120_000 });

type Stream = Readonly<Record<string, unknown>>;

/** ffprobe's report on the video and the audio stream, with every frame counted. */
async function probe(video: string): Promise<{ readonly video: Stream; readonly audio: Stream }> {
  const { tools } = await shared.project();
  const probed = await run(tools.ffprobe, ['-v', 'error', '-count_frames', '-show_streams', '-of', 'json', video]);
  expect(probed.status, probed.stderr).toBe(0);
  const { streams } = JSON.parse(probed.stdout) as { readonly streams: readonly Stream[] };
  const only = (kind: string): Stream => {
    const [stream, ...more] = streams.filter((s) => s['codec_type'] === kind);
    if (stream === undefined || more.length > 0) throw new Error(`${video} does not have exactly one ${kind} stream`);
    return stream;
  };
  return { video: only('video'), audio: only('audio') };
}

interface ExpectedVideo {
  readonly codec: string; readonly width: number; readonly height: number; readonly frameRate: number;
}

/** Every fact of SC-018 that ffprobe reports. */
async function expectFacts({ assembly, video }: Rendered, { codec, width, height, frameRate }: ExpectedVideo):
Promise<void> {
  const rate = `${String(frameRate)}/1`;
  const streams = await probe(video);
  expect(streams.video).toMatchObject({ codec_name: codec, pix_fmt: 'yuv420p', width, height, r_frame_rate: rate,
    avg_frame_rate: rate, color_space: 'bt709', color_primaries: 'bt709', color_transfer: 'bt709', color_range: 'tv' });
  expect(streams.audio).toMatchObject({ codec_name: 'aac', sample_rate: '48000', channels: 2 });

  expect(Number(streams.video['nb_read_frames'])).toBe(assembly.totalFrames);
  expect(assembly.totalFrames).toBe(Math.round((MAIN_VIDEO_MS * frameRate) / 1000));
  const frameMs = 1000 / frameRate; // 16.7 ms at 60 fps
  for (const stream of [streams.video, streams.audio]) {
    expect(Math.abs(Number(stream['duration']) * 1000 - assembly.totalFrames * frameMs)).toBeLessThanOrEqual(frameMs);
  }
}

/** The types of the boxes of an MP4 file that are in no other box, in their order (ISO/IEC 14496-12, 4.2). */
function topLevelBoxes(file: string): readonly string[] {
  const bytes = fs.readFileSync(file);
  const types: string[] = [];
  let at = 0;
  while (at < bytes.length) {
    types.push(bytes.toString('latin1', at + 4, at + 8));
    const size = bytes.readUInt32BE(at);
    if (size === 0) break; // up to the end of the file
    at += size === 1 ? Number(bytes.readBigUInt64BE(at + 8)) : size;
  }
  return types;
}

describe('SC-018 the finished file', () => {
  it('an export is H.264, 1920 x 1080, 60 fps, BT.709, with AAC stereo at 48 kHz', async () => {
    await expectFacts(await shared.render('export'), { codec: 'h264', width: 1920, height: 1080, frameRate: 60 });
  });

  it('a full decode prints no error', async () => {
    const { tools } = await shared.project();
    const { video } = await shared.render('export');
    const decoded = await run(tools.ffmpeg, ['-nostdin', '-v', 'error', '-i', video, '-f', 'null', '-']);
    expect({ status: decoded.status, stderr: decoded.stderr }).toEqual({ status: 0, stderr: '' });
  });

  it('the moov box comes before the mdat box', async () => {
    const boxes = topLevelBoxes((await shared.render('export')).video);
    expect(boxes).toContain('moov');
    expect(boxes).toContain('mdat');
    expect(boxes.indexOf('moov')).toBeLessThan(boxes.indexOf('mdat'));
  });

  it('the output settings 1280 x 720, 30 fps and hevc give those values instead', async () => {
    const rendered = await shared.render('hevc',
      { settings: { output: { size: { width: 1280, height: 720 }, frameRate: 30, codec: 'hevc' } } });
    await expectFacts(rendered, { codec: 'hevc', width: 1280, height: 720, frameRate: 30 });
  });

  it('a preview is H.264, 960 x 540, 30 fps', async () => {
    await expectFacts(await shared.render('preview', { profile: 'preview' }),
      { codec: 'h264', width: 960, height: 540, frameRate: 30 });
  });
});

describe('SC-019 colour', () => {
  it('red, green, blue, cyan and grey come back within 4 of 255 in every frame with a picture', async () => {
    const { tools } = await shared.project();
    const { assembly, video } = await shared.render('export');
    const worst = new Map(COLOUR_AREAS.map(({ name }) => [name, 0]));
    let n = 0;
    let pictures = 0;
    for await (const frame of yuvFrames(tools, video)) {
      const picture = pictureAt(assembly, n);
      n += 1;
      if (picture === null) continue;
      pictures += 1;
      for (const [i, { name, rgb }] of readColours(frame, 'bt709', picture).entries()) {
        const error = Math.max(...rgb.map((value, c) => Math.abs(value - (COLOUR_AREAS[i]?.rgb[c] ?? Infinity))));
        worst.set(name, Math.max(worst.get(name) ?? 0, error));
      }
    }
    console.log(`largest colour errors: ${[...worst].map(([name, e]) => `${name} ${e.toFixed(2)}`).join(', ')}`);
    expect([...worst.keys()]).toEqual(['red', 'green', 'blue', 'cyan', 'grey']);
    // The fit's 7699 ms at 60 fps: everything but the two cards.
    expect(pictures).toBe(462);
    expect(Math.max(...worst.values())).toBeLessThanOrEqual(4);
  });
});
