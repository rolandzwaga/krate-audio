// The capture seams' production defaults that a gate case can reach without starting a process
// (specs/krate-demo-phase9/tasks.md T016; plan.md section 3.4, PD9, PD11, section 6 item 4): the recorder's spawn
// options (FR-011, FR-015 (1) "never detached"), PD9's two ffprobe commands through an injected `ToolRunner` (FR-016)
// and the exact W x H frame split of the decode pipe. The production process members themselves are exercised only by
// the opt-in `test:capture` cases (FR-016); every case here uses a fake runner or an in-memory stream.

import { Readable } from 'node:stream';

import { describe, expect, it } from 'vitest';

import { createMediaProbe, framesFromStream, recorderSpawnOptions } from '../../src/capture/seams.ts';
import type { ToolResult, ToolRunner } from '../../src/capture/seams.ts';

const VIDEO = 'C:/takes/take-1.mkv';
const FFPROBE = 'C:/tools/ffprobe.exe';

/** PD9's stream-facts command (plan.md PD9 "Stream facts"), the video last. */
const STREAM_ARGS = [
  '-v', 'error', '-select_streams', 'v', '-count_frames',
  '-show_entries', 'stream=codec_name,pix_fmt,width,height,avg_frame_rate,nb_read_frames',
  '-show_entries', 'format=duration', '-of', 'json', VIDEO,
];
/** PD9's timestamps command (plan.md PD9 "Timestamps"), the video last. */
const TIMES_ARGS = [
  '-v', 'error', '-select_streams', 'v:0', '-show_entries', 'frame=best_effort_timestamp_time', '-of', 'json', VIDEO,
];

/** PD9's measured stream facts (FFmpeg 9.1, 2026-12-18): `nb_read_frames` is a string. */
const STREAM_JSON = JSON.stringify({
  programs: [],
  stream_groups: [],
  streams: [
    { codec_name: 'h264', width: 16, height: 16, pix_fmt: 'yuv444p', avg_frame_rate: '60/1', nb_read_frames: '12' },
  ],
  format: { duration: '0.200000' },
});
/** PD9's measured timestamps: Matroska stores milliseconds, frame 1 of a 60/1 stream reads `0.017000`. */
const TIMES_JSON = JSON.stringify({
  frames: [
    { best_effort_timestamp_time: '0.000000' },
    { best_effort_timestamp_time: '0.017000' },
    { best_effort_timestamp_time: '0.033000' },
  ],
});

interface RunnerCall { readonly exe: string; readonly args: readonly string[];
  readonly options: { readonly env: NodeJS.ProcessEnv; readonly timeoutMs: number } }

function fakeRunner(result: ToolResult): { run: ToolRunner; calls: RunnerCall[] } {
  const calls: RunnerCall[] = [];
  const run: ToolRunner = (exe, args, options) => {
    calls.push({ exe, args: [...args], options });
    return Promise.resolve(result);
  };
  return { run, calls };
}

const ok = (stdout: string): ToolResult => ({ status: 0, stdout, stderr: '' });

describe('FR-011 / FR-015 the recorder spawn options', () => {
  it('are exactly stdio, windowsHide and env, never shell or detached', () => {
    const env: NodeJS.ProcessEnv = { KRATE_DEMO_TEST: '1' };
    const options = recorderSpawnOptions(env);
    expect(Object.keys(options).sort()).toEqual(['env', 'stdio', 'windowsHide']);
    expect(options.stdio).toEqual(['pipe', 'pipe', 'pipe']);
    expect(options.windowsHide).toBe(true);
    expect(options.env).toBe(env);
    expect('shell' in options).toBe(false);
    expect('detached' in options).toBe(false);
  });
});

describe('PD9 the media probe over an injected ToolRunner (FR-016)', () => {
  it('streamFacts runs the stream-facts command and parses the measured JSON', async () => {
    const env: NodeJS.ProcessEnv = { KRATE_DEMO_TEST: 'facts' };
    const { run, calls } = fakeRunner(ok(STREAM_JSON));
    const facts = await createMediaProbe(run, FFPROBE, env).streamFacts(VIDEO);
    expect(facts).toEqual({
      codecName: 'h264',
      pixFmt: 'yuv444p',
      width: 16,
      height: 16,
      avgFrameRate: '60/1',
      nbReadFrames: 12,
      durationSeconds: 0.2,
      videoStreams: 1,
    });
    expect(calls).toHaveLength(1);
    expect(calls[0]?.exe).toBe(FFPROBE);
    expect(calls[0]?.args).toEqual(STREAM_ARGS);
    expect(calls[0]?.options.env).toBe(env);
    expect(calls[0]?.options.timeoutMs).toBe(60_000);
  });

  it('FR-044 streamFacts counts every video stream and reads the facts of the first', async () => {
    // `-select_streams v` lists every video stream, so a file with a second one reports two (FR-044 "one video stream").
    const second = { codec_name: 'mjpeg', width: 8, height: 8, pix_fmt: 'yuvj444p', avg_frame_rate: '0/0',
      nb_read_frames: '1' };
    const parsed = JSON.parse(STREAM_JSON) as { streams: unknown[] };
    const twoStreams = JSON.stringify({ ...parsed, streams: [...parsed.streams, second] });
    const { run } = fakeRunner(ok(twoStreams));
    const facts = await createMediaProbe(run, FFPROBE, {}).streamFacts(VIDEO);
    expect(facts.videoStreams).toBe(2);
    expect(facts.codecName).toBe('h264');
    expect(facts.nbReadFrames).toBe(12);
  });

  it('frameTimesMs runs the timestamps command and maps seconds to milliseconds', async () => {
    const env: NodeJS.ProcessEnv = { KRATE_DEMO_TEST: 'times' };
    const { run, calls } = fakeRunner(ok(TIMES_JSON));
    const times = await createMediaProbe(run, FFPROBE, env).frameTimesMs(VIDEO);
    expect(times).toEqual([0, 17, 33]);
    expect(calls).toHaveLength(1);
    expect(calls[0]?.exe).toBe(FFPROBE);
    expect(calls[0]?.args).toEqual(TIMES_ARGS);
    expect(calls[0]?.options.env).toBe(env);
    expect(calls[0]?.options.timeoutMs).toBe(60_000);
  });

  const failures: readonly (readonly [string, ToolResult])[] = [
    ['a non-zero status', { status: 1, stdout: '', stderr: 'C:/takes/take-1.mkv: No such file or directory' }],
    ['a process that did not run or was killed', { status: null, stdout: '', stderr: '', error: 'timed out' }],
    ['unparsable JSON', ok('{"streams": [')],
    ['JSON without the expected members', ok('{"streams": [], "frames": [{}]}')],
  ];

  it.each(failures)('streamFacts rejects on %s, naming the file', async (_name, result) => {
    const { run } = fakeRunner(result);
    await expect(createMediaProbe(run, FFPROBE, {}).streamFacts(VIDEO)).rejects.toThrow(VIDEO);
  });

  it.each(failures)('frameTimesMs rejects on %s, naming the file', async (_name, result) => {
    const { run } = fakeRunner(result);
    await expect(createMediaProbe(run, FFPROBE, {}).frameTimesMs(VIDEO)).rejects.toThrow(VIDEO);
  });

  it('streamFacts rejects a non-numeric nb_read_frames, naming the file', async () => {
    const json = STREAM_JSON.replace('"nb_read_frames":"12"', '"nb_read_frames":"N/A"');
    expect(json).not.toBe(STREAM_JSON);
    const { run } = fakeRunner(ok(json));
    await expect(createMediaProbe(run, FFPROBE, {}).streamFacts(VIDEO)).rejects.toThrow(VIDEO);
  });
});

describe('PD9 frames from the decode pipe (exact W x H chunks)', () => {
  const size = { width: 4, height: 3 } as const; // 12 bytes a frame

  /** `count` bytes whose value is their index (mod 256). */
  function ramp(count: number): Uint8Array {
    return Uint8Array.from({ length: count }, (_, i) => i % 256);
  }

  /** `bytes` cut into chunks of the given sizes, which sum to its length. */
  function chunked(bytes: Uint8Array, sizes: readonly number[]): Buffer[] {
    const chunks: Buffer[] = [];
    let at = 0;
    for (const n of sizes) {
      chunks.push(Buffer.from(bytes.subarray(at, at + n)));
      at += n;
    }
    expect(at).toBe(bytes.length);
    return chunks;
  }

  async function collect(frames: AsyncIterable<Uint8Array>): Promise<Uint8Array[]> {
    const out: Uint8Array[] = [];
    for await (const frame of frames) out.push(frame);
    return out;
  }

  it('yields exact frames from chunks of odd sizes, each frame its own bytes', async () => {
    const bytes = ramp(36);
    const frames = await collect(framesFromStream(Readable.from(chunked(bytes, [1, 5, 7, 11, 2, 10])), size));
    expect(frames).toHaveLength(3);
    for (const [i, frame] of frames.entries()) {
      expect(frame.length).toBe(12);
      expect([...frame]).toEqual([...bytes.subarray(i * 12, (i + 1) * 12)]);
    }
  });

  it('yields frames from one chunk holding several frames and from frame-sized chunks', async () => {
    const bytes = ramp(36);
    expect(await collect(framesFromStream(Readable.from(chunked(bytes, [36])), size))).toHaveLength(3);
    expect(await collect(framesFromStream(Readable.from(chunked(bytes, [12, 12, 12])), size))).toHaveLength(3);
  });

  it('yields nothing from an empty stream', async () => {
    expect(await collect(framesFromStream(Readable.from([]), size))).toEqual([]);
  });

  it('rejects on a trailing partial chunk after the whole frames', async () => {
    const bytes = ramp(41); // 3 frames and 5 bytes
    const seen: Uint8Array[] = [];
    const run = async (): Promise<void> => {
      for await (const frame of framesFromStream(Readable.from(chunked(bytes, [3, 20, 18])), size)) seen.push(frame);
    };
    await expect(run()).rejects.toThrow(/partial frame/);
    expect(seen).toHaveLength(3);
  });
});
