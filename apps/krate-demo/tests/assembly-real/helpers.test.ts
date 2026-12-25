// Opt-in, never a gate case: the instruments of the real-FFmpeg cases, proven before anything uses them
// (specs/krate-demo-phase15/tasks.md T017; plan section 7.1). Collected only by vitest.assembly.config.ts
// (`npm run test:assembly`). media.ts makes the recordings, read-back.ts reads them; each reader is shown to find what
// is there and to find nothing, or something else, where it is not. Without FFmpeg every case fails; none is skipped.

import * as path from 'node:path';
import { beforeEach, describe, expect, it } from 'vitest';

import type { Placement } from '../../src/assembly/index.ts';
import { productionSeams } from '../../src/capture/seams.ts';
import { sine } from '../helpers/capture-wav.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { COLOUR_AREAS, encodeVideo, LATENCIES_MS, realTools, writeRecording } from './media.ts';
import type { GeneratedRecording, RealTools, RecordingSpec } from './media.ts';
import { changedPixels, clickSample, decodeAudio, lumaFrames, readColours, readFrameNumber, readTone, slateIn,
  yuvFrames } from './read-back.ts';
import type { Matrix, Tone, YuvFrame } from './read-back.ts';

const temp = useTempDir('krate-demo-p15-real-');
let tools: RealTools = { ffmpeg: '', ffprobe: '' };

// In beforeEach and not beforeAll: Vitest reports the cases behind a failed beforeAll as skipped.
beforeEach(() => {
  tools = realTools();
});

const TOKEN = 0x1234abcd;
const SPEC: RecordingSpec = { contentMs: 1000, preRollOffsetMs: LATENCIES_MS[0], token: TOKEN };

/** Whether frame `i` of the recording shows a slate. */
function showsSlate(r: GeneratedRecording, i: number): boolean {
  return r.slates.some((s) => i >= s.fromFrame && i < s.toFrame);
}

/** The largest distance of any colour area's mean from the colour it was painted with, over R, G and B. */
function colourError(frame: YuvFrame, matrix: Matrix, picture?: Placement): number {
  const read = readColours(frame, matrix, picture);
  expect(read.map((c) => c.name)).toEqual(['red', 'green', 'blue', 'cyan', 'grey']);
  return Math.max(...read.flatMap((c, i) =>
    c.rgb.map((v, k) => Math.abs(v - (COLOUR_AREAS[i]?.rgb[k] ?? Number.MAX_VALUE)))));
}

describe('T017 the instruments of the real cases', () => {
  it('every frame number is read back from the recording itself', async () => {
    for (const [n, preRollOffsetMs] of LATENCIES_MS.entries()) {
      const r = await writeRecording(tools, temp.path, `take-${String(n)}`, { ...SPEC, preRollOffsetMs });

      expect(await productionSeams.mediaProbe(tools.ffprobe).streamFacts(r.video)).toMatchObject({
        codecName: 'h264', pixFmt: 'yuv444p', width: 960, height: 600, avgFrameRate: '60/1', nbReadFrames: r.frames });
      // The offset is the wanted one to a sample and no whole number of frames, and the content follows it
      // (src/capture/verify.ts:242-255).
      expect(Math.abs(r.preRollOffsetMs - preRollOffsetMs)).toBeLessThan(1000 / r.sampleRate);
      const offsetFrames = (r.preRollOffsetMs * 60) / 1000;
      expect(Math.abs(offsetFrames - Math.round(offsetFrames))).toBeGreaterThan(0.05);
      const startMs = (r.content.startSample * 1000) / r.sampleRate + r.preRollOffsetMs;
      expect(r.contentFrames).toEqual({ fromFrame: Math.round((startMs * 60) / 1000),
        toFrame: Math.round(((startMs + 1000) * 60) / 1000) });

      const expected: (number | null)[] = [];
      const read: (number | null)[] = [];
      for await (const frame of lumaFrames(tools, r.video)) {
        expected.push(showsSlate(r, read.length) ? null : read.length);
        read.push(readFrameNumber(frame));
      }
      expect(read).toHaveLength(r.frames);
      expect(read).toEqual(expected);
      expect(read.slice(r.contentFrames.fromFrame, r.contentFrames.toFrame)).not.toContain(null);
    }
  });

  it('five colour areas read back within 2', async () => {
    const r = await writeRecording(tools, temp.path, 'take', SPEC);
    let worst = 0;
    let wrongMatrix = Number.MAX_VALUE;
    let frames = 0;
    for await (const frame of yuvFrames(tools, r.video)) {
      const i = frames;
      frames += 1;
      if (showsSlate(r, i)) continue;
      worst = Math.max(worst, colourError(frame, 'bt601'));
      wrongMatrix = Math.min(wrongMatrix, colourError(frame, 'bt709'));
    }
    console.log(`largest colour error ${worst.toFixed(2)}; read with the wrong matrix at least ${wrongMatrix.toFixed(2)}`);
    expect(frames).toBe(r.frames);
    expect(worst).toBeLessThanOrEqual(2);
    // The control: a picture whose matrix was not converted is outside SC-019's bar of 4.
    expect(wrongMatrix).toBeGreaterThan(4);
  });

  it('the slate check finds the slate before and after the content, and none inside it', async () => {
    const r = await writeRecording(tools, temp.path, 'take', SPEC);
    const tokens: (number | null)[] = [];
    for await (const frame of lumaFrames(tools, r.video)) {
      const hit = slateIn(frame);
      tokens.push(hit.found ? (hit.token ?? null) : null);
    }
    const [pre, post] = r.slates;
    expect(tokens).toHaveLength(r.frames);
    expect(tokens).toEqual(tokens.map((_, i) => (showsSlate(r, i) ? TOKEN : null)));
    expect(tokens.slice(pre.fromFrame, pre.toFrame)).toContain(TOKEN);
    expect(tokens.slice(post.fromFrame, post.toFrame)).toContain(TOKEN);
    expect(pre.toFrame).toBeLessThan(r.contentFrames.fromFrame);
    expect(post.fromFrame).toBeGreaterThanOrEqual(r.contentFrames.toFrame);
    // The end of the file has no slates.
    expect(post.toFrame).toBeLessThan(r.frames);
    expect(tokens.slice(post.toFrame).every((token) => token === null)).toBe(true);
  });

  it('a click is found at its exact sample', async () => {
    for (const [sampleRate, channels] of [[44_100, 2], [48_000, 1], [96_000, 2]] as const) {
      const clicks = [0, 12_345, 30_001];
      const r = await writeRecording(tools, temp.path, `take-${String(sampleRate)}`,
        { ...SPEC, sampleRate, channels, clicks, tone: { frequencyHz: 1000, rmsDbfs: -20 } });
      const audio = await decodeAudio(tools, r.audio);
      expect({ sampleRate: audio.sampleRate, channels: audio.channels }).toEqual({ sampleRate, channels });
      for (const click of clicks) {
        const at = r.content.startSample + click;
        expect(clickSample(audio, at - 4000, at + 4000)).toBe(at);
        // The controls: up to the click and from the sample after it there is only the tone.
        expect(clickSample(audio, at - 4000, at)).toBeNull();
        expect(clickSample(audio, at + 1, at + 4000)).toBeNull();
      }
    }
  });

  it('the band reader sees one changed pixel area and no other', async () => {
    const size = { width: 640, height: 360 };
    const area = { x: 201, y: 7, width: 20, height: 10 };
    const file = path.join(temp.path, 'bands.mkv');
    const shows = (i: number): boolean => i >= 31 && i < 90;
    const frames = function* (): Generator<Uint8Array> {
      for (let i = 0; i < 120; i += 1) {
        const frame = new Uint8Array(size.width * size.height * 4).fill(0x14);
        for (let y = area.y; shows(i) && y < area.y + area.height; y += 1) {
          frame.fill(0xff, (y * size.width + area.x) * 4, (y * size.width + area.x + area.width) * 4);
        }
        yield frame;
      }
    };
    await encodeVideo(tools, file, size, 60, frames());

    let i = 0;
    for await (const frame of lumaFrames(tools, file)) {
      expect(changedPixels(frame, { x: 0, y: 0, width: 640, height: 30 }), `the band, frame ${String(i)}`)
        .toEqual(shows(i) ? { count: 200, box: area } : { count: 0, box: null });
      expect(changedPixels(frame, { x: 0, y: 30, width: 640, height: 330 }), `below it, frame ${String(i)}`)
        .toEqual({ count: 0, box: null });
      i += 1;
    }
    expect(i).toBe(120);
  });

  it('the tone reader gives 1000 Hz ± 0.1 Hz and its level', async () => {
    const FRAMES = 40_000;
    for (const [sampleRate, channels] of [[44_100, 2], [48_000, 1], [96_000, 2]] as const) {
      const r = await writeRecording(tools, temp.path, `take-${String(sampleRate)}`,
        { ...SPEC, sampleRate, channels, tone: { frequencyHz: 1000, rmsDbfs: -20 } });
      const audio = await decodeAudio(tools, r.audio);
      for (let channel = 0; channel < channels; channel += 1) {
        const from = r.content.startSample;
        const read = readTone(audio, from, from + FRAMES, channel, 1000);
        expect(Math.abs(read.frequencyHz - 1000)).toBeLessThanOrEqual(0.1);
        expect(Math.abs(read.rmsDbfs + 20)).toBeLessThanOrEqual(0.05);
      }
    }

    // The controls: a tone 1.5 Hz and 12 dB beside it is told apart, and an empty channel has no level.
    const inChannel1 = (frequencyHz: number, rmsDbfs: number, channel: number): Tone => {
      const gen = sine(rmsDbfs, frequencyHz);
      const samples = Float32Array.from({ length: 2 * FRAMES }, (_, k) => (k % 2 === 1 ? gen((k - 1) / 2, 48_000) : 0));
      return readTone({ sampleRate: 48_000, channels: 2, frames: FRAMES, samples }, 0, FRAMES, channel, 1000);
    };
    const other = inChannel1(1001.5, -32, 1);
    expect(Math.abs(other.frequencyHz - 1001.5)).toBeLessThanOrEqual(0.1);
    expect(Math.abs(other.rmsDbfs + 32)).toBeLessThanOrEqual(0.05);
    expect(inChannel1(1000, -20, 0).rmsDbfs).toBeLessThanOrEqual(-200);
  });

  it('the readers also work on a finished video: placed, scaled, BT.709, 4:2:0 and AAC', async () => {
    const click = 20_000;
    const r = await writeRecording(tools, temp.path, 'take',
      { ...SPEC, clicks: [click], tone: { frequencyHz: 1000, rmsDbfs: -20 } });
    for (const { canvas, picture } of [
      { canvas: { width: 1920, height: 1080 }, picture: { x: 240, y: 90, width: 1440, height: 900 } },
      { canvas: { width: 960, height: 540 }, picture: { x: 122, y: 46, width: 716, height: 448 } },
    ]) {
      const file = path.join(temp.path, `placed-${String(canvas.height)}.mp4`);
      // Made by hand and not by src/assembly/, which these readers are to judge.
      const filter = `scale=${String(picture.width)}:${String(picture.height)}:flags=lanczos:in_color_matrix=bt601:`
        + 'in_range=tv:out_color_matrix=bt709:out_range=tv,format=yuv420p,'
        + `pad=${String(canvas.width)}:${String(canvas.height)}:${String(picture.x)}:${String(picture.y)}:color=0x141414,`
        + 'setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709';
      const made = await productionSeams.runTool(tools.ffmpeg, ['-nostdin', '-v', 'error', '-i', r.video, '-i', r.audio,
        '-vf', filter, '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '18', '-c:a', 'aac', '-b:a', '256000', file],
      { env: { ...process.env }, timeoutMs: 120_000 });
      expect(made.status, made.stderr).toBe(0);

      let i = 0;
      let worst = 0;
      for await (const frame of yuvFrames(tools, file)) {
        const slate = showsSlate(r, i);
        expect(readFrameNumber(frame, picture), `frame ${String(i)}`).toBe(slate ? null : i);
        expect(slateIn(frame, picture).found, `frame ${String(i)}`).toBe(slate);
        if (!slate) worst = Math.max(worst, colourError(frame, 'bt709', picture));
        i += 1;
      }
      expect(i).toBe(r.frames);
      const audio = await decodeAudio(tools, file);
      const at = r.content.startSample + click;
      const found = clickSample(audio, at - 4000, at + 4000);
      const tone = readTone(audio, r.content.startSample + 2000, at - 2000, 0, 1000);
      console.log(`${String(canvas.height)}p: largest colour error ${worst.toFixed(2)}, click at ${String(found)} for `
        + `${String(at)}, tone ${tone.frequencyHz.toFixed(3)} Hz at ${tone.rmsDbfs.toFixed(2)} dBFS`);
      expect(worst).toBeLessThanOrEqual(4);
      expect(found).toBe(at);
      expect(Math.abs(tone.frequencyHz - 1000)).toBeLessThanOrEqual(0.1);
      expect(Math.abs(tone.rmsDbfs + 20)).toBeLessThanOrEqual(0.1);
    }
  });
});
