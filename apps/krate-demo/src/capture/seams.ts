// The capture controller's seams (specs/krate-demo-phase9/plan.md section 3.4; FR-016; PD9, PD11, tasks.md correction
// 9): every process the controller reaches goes through one of these, so the gate cases inject fakes. This is the one
// capture file that imports `node:child_process` (PD11). Node v24 `child_process`:
// https://nodejs.org/docs/latest-v24.x/api/child_process.html (`spawn`, `execFile`, their `timeout` options).

import { execFile, spawn } from 'node:child_process';
import type { ChildProcessByStdio, ExecFileException } from 'node:child_process';
import { randomInt } from 'node:crypto';
import type { Readable, Writable } from 'node:stream';

import { systemClock } from '../host/clock.ts';
import type { Clock } from '../host/clock.ts';

export interface RecorderProcessLike {
  readonly pid: number | undefined; readonly stdin: Writable; readonly stdout: Readable; readonly stderr: Readable;
  kill(): boolean;
  once(event: 'exit', l: (code: number | null, signal: NodeJS.Signals | null) => void): this;
}
export type RecorderLauncher = (exe: string, args: readonly string[], env: NodeJS.ProcessEnv) => RecorderProcessLike;
export interface ToolResult { readonly status: number | null; readonly stdout: string; readonly stderr: string;
  readonly error?: string }
export type ToolRunner = (exe: string, args: readonly string[],
  options: { readonly env: NodeJS.ProcessEnv; readonly timeoutMs: number }) => Promise<ToolResult>;
/** PD9's stream facts: `codec_name`, `pix_fmt`, `width`, `height`, `avg_frame_rate`, `nb_read_frames`, `format.duration`,
 * and the video stream count. */
export interface StreamFacts {
  readonly codecName: string;
  readonly pixFmt: string;
  readonly width: number;
  readonly height: number;
  /** As ffprobe prints it, e.g. `60/1`. */
  readonly avgFrameRate: string;
  /** ffprobe prints it as a string (`"12"`); parsed to a number. */
  readonly nbReadFrames: number;
  readonly durationSeconds: number;
  /** How many video streams the file holds (FR-044 wants one); the facts above are the first one's. */
  readonly videoStreams: number;
}
export interface MediaProbe {
  /** PD9 stream facts. */
  streamFacts(video: string): Promise<StreamFacts>;
  /** PD9 timestamps (`best_effort_timestamp_time`), in milliseconds. */
  frameTimesMs(video: string): Promise<readonly number[]>;
}
export interface FrameSource {
  frames(video: string, size: { readonly width: number; readonly height: number }): AsyncIterable<Uint8Array>;
}
export interface CaptureSeams {
  readonly launchRecorder: RecorderLauncher; readonly runTool: ToolRunner;
  readonly mediaProbe: (ffprobeExe: string) => MediaProbe; readonly frameSource: (ffmpegExe: string) => FrameSource;
  /** `src/host/clock.ts:4-10`; `systemClock` by default. */
  readonly clock: Clock;
  /** `crypto.randomInt(0, 2 ** 32)`. */
  readonly token: () => number;
}

/** Plan section 6 item 4: ffprobe runs under a 60 s timeout, the decode pipe under 600 s. */
const FFPROBE_TIMEOUT_MS = 60_000;
const DECODE_TIMEOUT_MS = 600_000;
/** Plan 3.4: `execFile`'s `maxBuffer` (Node's default is 1 MiB; a long take's timestamp JSON exceeds it). */
const TOOL_MAX_BUFFER = 64 * 1024 * 1024;
/** The last bytes of a decode's stderr kept for its failure message. */
const STDERR_TAIL = 4096;

/** The recorder's spawn options: exactly `stdio`, `windowsHide` and `env`; never `detached`, never `shell` (FR-011, FR-015). */
export function recorderSpawnOptions(env: NodeJS.ProcessEnv): {
  readonly stdio: readonly ['pipe', 'pipe', 'pipe'];
  readonly windowsHide: true;
  readonly env: NodeJS.ProcessEnv;
} {
  return { stdio: ['pipe', 'pipe', 'pipe'], windowsHide: true, env };
}

/** PD9's stream-facts command; `v` (not `v:0`) lists every video stream, so FR-044 can count them. */
function streamFactsArgs(video: string): string[] {
  return ['-v', 'error', '-select_streams', 'v', '-count_frames',
    '-show_entries', 'stream=codec_name,pix_fmt,width,height,avg_frame_rate,nb_read_frames',
    '-show_entries', 'format=duration', '-of', 'json', video];
}

/** PD9's timestamps command. */
function frameTimesArgs(video: string): string[] {
  return ['-v', 'error', '-select_streams', 'v:0', '-show_entries', 'frame=best_effort_timestamp_time', '-of', 'json',
    video];
}

/** PD9's decode command: the Y plane of every frame, unchanged, as raw bytes on stdout. */
function decodeArgs(video: string): string[] {
  return ['-v', 'error', '-i', video, '-fps_mode', 'passthrough', '-vf', 'extractplanes=y', '-f', 'rawvideo',
    '-pix_fmt', 'gray', 'pipe:1'];
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** A decimal string or a finite number, as ffprobe's JSON writer prints numbers (strings for most fields). */
function decimal(value: unknown): number | undefined {
  if (typeof value === 'number') return Number.isFinite(value) ? value : undefined;
  if (typeof value !== 'string' || !/^-?\d+(?:\.\d+)?$/.test(value)) return undefined;
  return Number(value);
}

function nonNegativeInteger(value: unknown): number | undefined {
  const n = decimal(value);
  return n !== undefined && Number.isInteger(n) && n >= 0 ? n : undefined;
}

/** Runs one ffprobe command and returns its parsed JSON; a failed run or unparsable output names the file. */
async function probeJson(run: ToolRunner, ffprobeExe: string, env: NodeJS.ProcessEnv, args: string[],
  video: string, what: string): Promise<unknown> {
  const result = await run(ffprobeExe, args, { env, timeoutMs: FFPROBE_TIMEOUT_MS });
  if (result.status !== 0 || result.error !== undefined) {
    const reason = result.error ?? `exit status ${String(result.status)}`;
    const stderr = result.stderr.trim();
    throw new Error(`ffprobe ${what} of ${video} failed (${reason})${stderr === '' ? '' : `: ${stderr}`}`);
  }
  try {
    return JSON.parse(result.stdout) as unknown;
  } catch (error) {
    throw new Error(`ffprobe ${what} of ${video} printed unparsable JSON: ${(error as Error).message}`,
      { cause: error });
  }
}

/** PD9's two ffprobe commands through any `ToolRunner` (correction 9). */
export function createMediaProbe(run: ToolRunner, ffprobeExe: string, env: NodeJS.ProcessEnv): MediaProbe {
  return {
    async streamFacts(video) {
      const json = await probeJson(run, ffprobeExe, env, streamFactsArgs(video), video, 'stream facts');
      const streams = isRecord(json) && Array.isArray(json['streams']) ? (json['streams'] as unknown[]) : [];
      const stream = streams[0];
      const format = isRecord(json) ? json['format'] : undefined;
      if (!isRecord(stream) || !isRecord(format)) {
        throw new Error(`ffprobe stream facts of ${video} have no video stream or no format`);
      }
      const codecName = stream['codec_name'];
      const pixFmt = stream['pix_fmt'];
      const avgFrameRate = stream['avg_frame_rate'];
      const width = nonNegativeInteger(stream['width']);
      const height = nonNegativeInteger(stream['height']);
      const nbReadFrames = nonNegativeInteger(stream['nb_read_frames']);
      const durationSeconds = decimal(format['duration']);
      if (typeof codecName !== 'string' || typeof pixFmt !== 'string' || typeof avgFrameRate !== 'string'
        || width === undefined || height === undefined || nbReadFrames === undefined || durationSeconds === undefined) {
        throw new Error(`ffprobe stream facts of ${video} miss or malform a member: ${JSON.stringify(json)}`);
      }
      return { codecName, pixFmt, width, height, avgFrameRate, nbReadFrames, durationSeconds,
        videoStreams: streams.length };
    },

    async frameTimesMs(video) {
      const json = await probeJson(run, ffprobeExe, env, frameTimesArgs(video), video, 'timestamps');
      const frames = isRecord(json) ? json['frames'] : undefined;
      if (!Array.isArray(frames)) throw new Error(`ffprobe timestamps of ${video} have no frames list`);
      return frames.map((frame: unknown, index) => {
        const seconds = isRecord(frame) ? decimal(frame['best_effort_timestamp_time']) : undefined;
        if (seconds === undefined) {
          throw new Error(`ffprobe timestamps of ${video}: frame ${String(index)} has no best_effort_timestamp_time`);
        }
        // Rounded to the microsecond, so `0.017000` reads 17 and not 17.000000000000004.
        return Math.round(seconds * 1_000_000) / 1000;
      });
    },
  };
}

/** Exact W × H chunks of a decode pipe; a trailing partial chunk is an error (correction 9). */
export async function* framesFromStream(
  stream: Readable,
  size: { readonly width: number; readonly height: number },
): AsyncIterable<Uint8Array> {
  const frameBytes = size.width * size.height;
  if (!Number.isInteger(frameBytes) || frameBytes <= 0) {
    throw new RangeError(`frame size ${String(size.width)} x ${String(size.height)} is not a positive integer area`);
  }
  let frame = new Uint8Array(frameBytes);
  let filled = 0;
  for await (const chunk of stream as AsyncIterable<unknown>) {
    if (!(chunk instanceof Uint8Array)) throw new TypeError('the decode pipe yielded a chunk that is not bytes');
    let at = 0;
    while (at < chunk.length) {
      const take = Math.min(frameBytes - filled, chunk.length - at);
      frame.set(chunk.subarray(at, at + take), filled);
      filled += take;
      at += take;
      if (filled === frameBytes) {
        yield frame; // each frame its own buffer: the consumer may hold the previous one (PD8)
        frame = new Uint8Array(frameBytes);
        filled = 0;
      }
    }
  }
  if (filled !== 0) {
    throw new Error(`the decode pipe ended in a partial frame: ${String(filled)} of ${String(frameBytes)} bytes`);
  }
}

/**
 * `launchRecorder`: `spawn(exe, args, recorderSpawnOptions(env))` with the guard of `src/host/launcher.ts:28-45`. A
 * child that could not be spawned emits `'error'`, and "the `'exit'` event may or may not fire after an error has
 * occurred" (Node v24 `child_process`, `Event: 'error'`); the listener keeps the error from being uncaught and, when
 * the child never spawned and no `'exit'` came, delivers one (code and signal null).
 */
const spawnRecorder: RecorderLauncher = (exe, args, env) => {
  const options = recorderSpawnOptions(env);
  const child = spawn(exe, args, { ...options, stdio: [...options.stdio] });
  let spawned = false;
  let exited = false;
  child.once('spawn', () => {
    spawned = true;
  });
  child.once('exit', () => {
    exited = true;
  });
  child.on('error', () => {
    if (spawned) return; // a failed kill: `kill()` already answered false
    setImmediate(() => {
      if (!exited) child.emit('exit', null, null);
    });
  });
  return new SpawnedRecorder(child);
};

/** `RecorderProcessLike` over a spawned child (its `pid` is optional in `@types/node`, a required member here). */
class SpawnedRecorder implements RecorderProcessLike {
  readonly #child: ChildProcessByStdio<Writable, Readable, Readable>;

  constructor(child: ChildProcessByStdio<Writable, Readable, Readable>) {
    this.#child = child;
  }

  get pid(): number | undefined {
    return this.#child.pid;
  }

  get stdin(): Writable {
    return this.#child.stdin;
  }

  get stdout(): Readable {
    return this.#child.stdout;
  }

  get stderr(): Readable {
    return this.#child.stderr;
  }

  kill(): boolean {
    return this.#child.kill();
  }

  once(event: 'exit', l: (code: number | null, signal: NodeJS.Signals | null) => void): this {
    this.#child.once(event, l);
    return this;
  }
}

/**
 * `runTool`: `execFile(exe, args, { env, timeout, windowsHide: true, encoding: 'utf8', maxBuffer: 64 MiB })` (plan
 * 3.4). It never rejects: an exit code is `status`; a process that could not start, was killed past its timeout or
 * overflowed `maxBuffer` has `status: null` and an `error` naming why (`ExecFileException`'s `code` is a string for a
 * spawn failure or `ERR_CHILD_PROCESS_STDIO_MAXBUFFER`, a number for an exit code; `killed` / `signal` for a kill).
 */
const runToolProduction: ToolRunner = (exe, args, options) =>
  new Promise<ToolResult>((resolve) => {
    execFile(exe, args, { env: options.env, timeout: options.timeoutMs, windowsHide: true, encoding: 'utf8',
      maxBuffer: TOOL_MAX_BUFFER }, (error: ExecFileException | null, stdout: string, stderr: string) => {
      resolve(toolResult(error, stdout, stderr, options.timeoutMs));
    });
  });

function toolResult(error: ExecFileException | null, stdout: string, stderr: string, timeoutMs: number): ToolResult {
  if (error === null) return { status: 0, stdout, stderr };
  if (typeof error.code === 'number' && error.killed !== true) return { status: error.code, stdout, stderr };
  const why = error.killed === true && error.signal !== undefined
    ? `killed by ${error.signal} (timeout ${String(timeoutMs)} ms)`
    : typeof error.code === 'string' ? `${error.code}: ${error.message}` : error.message;
  return { status: null, stdout, stderr, error: why };
}

/** `frameSource`: PD9's decode spawned under the 600 s timeout, its stdout cut by `framesFromStream`. */
function decodeFrameSource(ffmpegExe: string): FrameSource {
  return {
    async *frames(video, size) {
      const child = spawn(ffmpegExe, decodeArgs(video),
        { stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true, timeout: DECODE_TIMEOUT_MS });
      let stderrTail = '';
      child.stderr.setEncoding('utf8');
      child.stderr.on('data', (text: string) => {
        stderrTail = (stderrTail + text).slice(-STDERR_TAIL);
      });
      const ended = new Promise<string | null>((resolve) => {
        // `on`, not `once`: a later failed kill also emits 'error', which must not be uncaught.
        child.on('error', (error) => {
          child.stdout.destroy(error);
          resolve(error.message);
        });
        child.once('close', (code: number | null, signal: NodeJS.Signals | null) => {
          resolve(code === 0 ? null : signal !== null ? `killed by ${signal}` : `exit status ${String(code)}`);
        });
      });
      const failed = (reason: string, cause?: unknown): Error => {
        const tail = stderrTail.trim();
        return new Error(`decode of ${video} failed (${reason})${tail === '' ? '' : `: ${tail}`}`, { cause });
      };
      let finished = false;
      try {
        try {
          yield* framesFromStream(child.stdout, size);
        } catch (error) {
          child.kill();
          const exit = await ended;
          throw failed(`${(error as Error).message}${exit === null ? '' : `; ${exit}`}`, error);
        }
        const reason = await ended;
        finished = true;
        if (reason !== null) throw failed(reason);
      } finally {
        if (!finished) child.kill(); // the consumer stopped early: no decode outlives its reader
      }
    },
  };
}

/** The production defaults (FR-016). */
export const productionSeams: CaptureSeams = {
  launchRecorder: spawnRecorder,
  runTool: runToolProduction,
  mediaProbe: (ffprobeExe) => createMediaProbe(runToolProduction, ffprobeExe, process.env),
  frameSource: decodeFrameSource,
  clock: systemClock,
  token: () => randomInt(0, 2 ** 32),
};
