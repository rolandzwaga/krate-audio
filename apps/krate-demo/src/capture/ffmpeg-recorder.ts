// The FFmpeg `ddagrab` recorder (specs/krate-demo-phase9/plan.md section 3.5; FR-010 to FR-015, DS7). It reaches its
// process only through the seams (PD11): `locateTools` takes an `exists` probe, `checkRecorder` a `ToolRunner`, and
// `FfmpegRecording` a `RecorderLauncher` and a `Clock`, so the gate cases run it on fakes.
//
// FFmpeg facts used here (FFmpeg 9.1, https://ffmpeg.org/ffmpeg.html and https://ffmpeg.org/ffmpeg-filters.html#ddagrab;
// `ffmpeg -hide_banner -h filter=ddagrab` on the dev box, 2026-12-19): the help prints `Filter ddagrab` and one line per
// option, `   <name>   <type> ...`, on stdout; `-version` prints `ffmpeg version <v> ...` as its first stdout line;
// `-progress pipe:1` writes the reports `progress.ts` parses, every `-stats_period` (0.5 s by default); `q` on stdin
// ends the run cleanly while stdin interaction is on (`ffmpeg-probe.mjs:8-11`).

import * as path from 'node:path';

import type { Clock } from '../host/clock.ts';
import { createProgressParser } from './progress.ts';
import type { ProgressReport } from './progress.ts';
import type { RecorderLauncher, RecorderProcessLike, ToolResult, ToolRunner } from './seams.ts';
import type { RecordRecorderArg } from './types.ts';

/** The `ddagrab` options the recorder needs; `dup_frames` is not required (FR-011). */
export const DDAGRAB_OPTIONS = ['output_idx', 'draw_mouse', 'framerate', 'video_size', 'offset_x', 'offset_y'] as const;

/** The record's form of one recorder argument: never an offset (DS9, FR-051). */
export type RecordedArg = RecordRecorderArg;

/** The `-h filter=ddagrab` and `-version` queries: each returns at once, so 30 s only bounds a hung tool. */
const TOOL_TIMEOUT_MS = 30_000;
/** The stderr bytes kept (FR-013; `ffmpeg-probe.mjs:44`). */
const STDERR_TAIL_BYTES = 64 * 1024;
/** Fewer frame slots than this are not yet judged for drops while recording (plan 3.5; FR-044's final check has no floor). */
const MIN_DROP_SLOTS = 1000;

const INSTALL_HINT = 'Install FFmpeg 9.1 or newer on PATH, or set KRATE_DEMO_FFMPEG to the folder that holds '
  + 'ffmpeg.exe and ffprobe.exe.';

/** An environment variable under any letter case: an injected env copy is case-sensitive, Windows' is not. */
function envValue(env: NodeJS.ProcessEnv, name: string): string | undefined {
  const direct = env[name];
  if (direct !== undefined) return direct;
  const key = Object.keys(env).find((k) => k.toUpperCase() === name);
  return key === undefined ? undefined : env[key];
}

/** The first `<dir>\<name><ext>` that exists, over the PATH folders in order and the PATHEXT extensions. */
function findOnPath(name: string, env: NodeJS.ProcessEnv, exists: (p: string) => boolean): string | null {
  const exts = (envValue(env, 'PATHEXT') || '.EXE').split(';').filter(Boolean).map((e) => e.toLowerCase());
  for (const entry of (envValue(env, 'PATH') ?? '').split(path.delimiter)) {
    const dir = entry.replace(/^"(.*)"$/, '$1');
    if (dir === '') continue;
    for (const ext of exts) {
      const candidate = path.join(dir, name + ext);
      if (exists(candidate)) return candidate;
    }
  }
  return null;
}

/**
 * `KRATE_DEMO_FFMPEG`, then `PATH` with `PATHEXT`; reads only `env` (FR-010). A set `KRATE_DEMO_FFMPEG` is the one
 * place looked in, as `ffmpeg-probe.mjs:63-83` does: a folder without the tools is reported rather than silently
 * replaced by another FFmpeg on `PATH`.
 */
export function locateTools(
  env: NodeJS.ProcessEnv,
  exists: (p: string) => boolean,
): { ffmpeg: string; ffprobe: string } | { missing: string } {
  const dir = envValue(env, 'KRATE_DEMO_FFMPEG');
  const found: Record<'ffmpeg' | 'ffprobe', string> = { ffmpeg: '', ffprobe: '' };
  for (const name of ['ffmpeg', 'ffprobe'] as const) {
    if (dir !== undefined && dir !== '') {
      const exe = path.join(dir, `${name}.exe`);
      if (!exists(exe)) {
        return { missing: `${name} not found: KRATE_DEMO_FFMPEG = ${dir} holds no ${name}.exe (PATH is not searched `
          + `while KRATE_DEMO_FFMPEG is set). ${INSTALL_HINT}` };
      }
      found[name] = exe;
    } else {
      const exe = findOnPath(name, env, exists);
      if (exe === null) {
        return { missing: `${name} not found: KRATE_DEMO_FFMPEG is not set and ${name} is not on PATH. ${INSTALL_HINT}` };
      }
      found[name] = exe;
    }
  }
  return found;
}

/** Why a tool run did not succeed, or null when it exited 0. */
function runFailure(result: ToolResult): string | null {
  if (result.error !== undefined) return result.error;
  if (result.status !== 0) return `exit status ${String(result.status)}`;
  return null;
}

/** The first line of a `-version` run, or the reason there is none. */
function versionLine(result: ToolResult): { line: string } | { why: string } {
  const failure = runFailure(result);
  if (failure !== null) return { why: failure };
  const line = result.stdout.split(/\r?\n/, 1)[0]?.trim() ?? '';
  return line === '' ? { why: 'printed nothing' } : { line };
}

/**
 * `ffmpeg -hide_banner -h filter=ddagrab` exits 0, prints `Filter ddagrab` and an option line for each of
 * `DDAGRAB_OPTIONS`; `-version` of both tools succeeds and its first line is kept (FR-010, FR-011).
 */
export async function checkRecorder(
  run: ToolRunner,
  ffmpeg: string,
  ffprobe: string,
  env: NodeJS.ProcessEnv,
): Promise<{ ok: true; ffmpegVersion: string; ffprobeVersion: string } | { ok: false; message: string }> {
  const options = { env, timeoutMs: TOOL_TIMEOUT_MS };
  const help = await run(ffmpeg, ['-hide_banner', '-h', 'filter=ddagrab'], options);
  const helpFailure = runFailure(help);
  if (helpFailure !== null) {
    return { ok: false, message: `${ffmpeg} -hide_banner -h filter=ddagrab failed (${helpFailure}). ${INSTALL_HINT}` };
  }
  if (!/^Filter ddagrab\b/m.test(help.stdout)) {
    return { ok: false, message: `${ffmpeg} -hide_banner -h filter=ddagrab did not print Filter ddagrab: this FFmpeg `
      + `has no ddagrab filter. ${INSTALL_HINT}` };
  }
  const missing = DDAGRAB_OPTIONS.filter((name) => !new RegExp(`^[ \\t]+${name}[ \\t]+<`, 'm').test(help.stdout));
  if (missing.length > 0) {
    return { ok: false, message: `${ffmpeg} -hide_banner -h filter=ddagrab lists no ddagrab option ${missing.join(', ')}`
      + `. ${INSTALL_HINT}` };
  }
  const ffmpegVersion = versionLine(await run(ffmpeg, ['-version'], options));
  if ('why' in ffmpegVersion) {
    return { ok: false, message: `${ffmpeg} -version failed (${ffmpegVersion.why}). ${INSTALL_HINT}` };
  }
  const ffprobeVersion = versionLine(await run(ffprobe, ['-version'], options));
  if ('why' in ffprobeVersion) {
    return { ok: false, message: `${ffprobe} -version failed (${ffprobeVersion.why}). ${INSTALL_HINT}` };
  }
  return { ok: true, ffmpegVersion: ffmpegVersion.line, ffprobeVersion: ffprobeVersion.line };
}

export interface RecorderRegion { readonly outputIdx: number; readonly offsetX: number; readonly offsetY: number;
  readonly width: number; readonly height: number }

/** FR-011's encoder half, shared with SC-010: lossless H.264 in 4:4:4, no audio, reports on stdout, `videoPath` last. */
export function encoderArgs(videoPath: string): string[] {
  if (!path.isAbsolute(videoPath)) throw new RangeError(`the video path must be absolute: ${videoPath}`);
  return ['-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '0', '-pix_fmt', 'yuv444p', '-an', '-progress', 'pipe:1',
    '-y', videoPath];
}

const SOURCE_HEAD = ['-hide_banner', '-f', 'lavfi', '-i'] as const;

/** FR-011 ruling 2026-12-19: ddagrab's `framerate` is a maximum, so the source runs at 240 and `fps` picks the file's
 *  rate; at `framerate=60` on a 240 Hz panel ddagrab left empty slots and dropped frames (lane C9 run 1). */
export const CAPTURE_RATE = 240;

/** `fps` before `hwdownload`: only `frameRate` frames a second leave the GPU. */
function sourceTail(frameRate: number): string[] {
  return ['-vf', `fps=${String(frameRate)},hwdownload,format=bgra`];
}

/** FR-011's full command: the `ddagrab` source over `region` (DS7; `ffmpeg-probe.mjs:91-109`), then `encoderArgs`. */
export function recorderArgs(region: RecorderRegion, frameRate: number, videoPath: string): string[] {
  const source = `ddagrab=output_idx=${String(region.outputIdx)}:framerate=${String(CAPTURE_RATE)}:draw_mouse=0`
    + `:video_size=${String(region.width)}x${String(region.height)}`
    + `:offset_x=${String(region.offsetX)}:offset_y=${String(region.offsetY)}`;
  return [...SOURCE_HEAD, source, ...sourceTail(frameRate), ...encoderArgs(videoPath)];
}

/** The record's form of `recorderArgs`: the source by its non-positional options, no offsets (DS9, FR-051). */
export function recordedArgs(region: RecorderRegion, frameRate: number, videoPath: string): RecordedArg[] {
  const literal = (arg: string): RecordedArg => ({ arg });
  return [
    ...SOURCE_HEAD.map(literal),
    { source: 'ddagrab', output_idx: region.outputIdx, framerate: CAPTURE_RATE, draw_mouse: 0,
      video_size: { width: region.width, height: region.height } },
    ...sourceTail(frameRate).map(literal),
    ...encoderArgs(videoPath).map(literal),
  ];
}

type DetectedFailure = 'recorder_start_timeout' | 'recorder_exited' | 'recorder_stalled' | 'frames_dropped';
interface Exit { readonly code: number | null; readonly signal: NodeJS.Signals | null; readonly atMs: number }
/** `quitAtMs`: `q` written; `exitAtMs`: the process ended (both on the injected clock). */
interface QuitResult { readonly exitCode: number | null; readonly killed: boolean; readonly progressEnded: boolean;
  readonly quitAtMs: number; readonly exitAtMs: number }

/**
 * One spawned recorder, owned by the controller. While recording it detects (FR-012, FR-014) no first frame within
 * `startTimeoutMs`, an exit before `quit()`, no report for `stallMs` after the first report, and a drop ratio above
 * `maxDropRatio` over at least 1 000 frame slots; each kills the child and calls `onFailure` once. `quit()` stops it
 * with `q` (FR-013); `kill()` ends it (FR-015 (1)); a `process` `'exit'` listener lives exactly as long as the child
 * (FR-015 (2)).
 */
export class FfmpegRecording {
  /** FR-012: the first report with `frame > 0`; rejects when the recorder fails, is killed or quits before it. */
  readonly firstFrame: Promise<{ startDelayMs: number; atMs: number }>;

  readonly #clock: Clock;
  readonly #child: RecorderProcessLike;
  readonly #limits: { startTimeoutMs: number; quitGraceMs: number; stallMs: number; maxDropRatio: number };
  readonly #onFailure: (category: DetectedFailure, message: string) => void;
  readonly #spawnAtMs: number;
  readonly #reports: ProgressReport[] = [];
  readonly #exited: Promise<Exit>;
  readonly #stdoutDone: Promise<void>;
  readonly #resolveFirst: (value: { startDelayMs: number; atMs: number }) => void;
  readonly #rejectFirst: (reason: Error) => void;
  readonly #onNodeExit: () => void;
  #stderr: Buffer = Buffer.alloc(0);
  #exit: Exit | null = null;
  #firstSeen = false;
  #firstSettled = false;
  #failed = false;
  #quitting = false;
  #killedByUs = false;
  #startTimer: unknown = null;
  #stallTimer: unknown = null;
  #quit: Promise<QuitResult> | null = null;

  constructor(
    launch: RecorderLauncher,
    clock: Clock,
    exe: string,
    args: readonly string[],
    env: NodeJS.ProcessEnv,
    limits: { startTimeoutMs: number; quitGraceMs: number; stallMs: number; maxDropRatio: number },
    onFailure: (
      category: 'recorder_start_timeout' | 'recorder_exited' | 'recorder_stalled' | 'frames_dropped',
      message: string,
    ) => void,
  ) {
    this.#clock = clock;
    this.#limits = limits;
    this.#onFailure = onFailure;
    const first = Promise.withResolvers<{ startDelayMs: number; atMs: number }>();
    this.firstFrame = first.promise;
    this.#resolveFirst = first.resolve;
    this.#rejectFirst = first.reject;
    // A caller that never awaits firstFrame (a take aborted early) must not leave an unhandled rejection.
    first.promise.catch(() => undefined);

    this.#spawnAtMs = clock.now();
    const child = launch(exe, args, env);
    this.#child = child;

    this.#onNodeExit = () => {
      if (this.#exit === null) child.kill();
    };
    process.on('exit', this.#onNodeExit);

    this.#exited = new Promise<Exit>((resolve) => {
      child.once('exit', (code, signal) => {
        const exit = { code, signal, atMs: clock.now() };
        this.#exit = exit;
        process.removeListener('exit', this.#onNodeExit);
        this.#clearTimers();
        if (!this.#quitting && !this.#killedByUs) {
          this.#fail('recorder_exited', `ffmpeg exited before the take finished (exit code ${String(code)}`
            + `${signal === null ? '' : `, signal ${signal}`})`);
        } else {
          this.#settleFirst(new Error('the recorder ended before its first frame'));
        }
        resolve(exit);
      });
    });

    const parser = createProgressParser((report) => {
      this.#onReport(report);
    });
    this.#stdoutDone = new Promise<void>((resolve) => {
      child.stdout.once('end', () => {
        parser.end();
        resolve();
      });
      child.stdout.once('close', () => {
        resolve();
      });
      child.stdout.once('error', () => {
        resolve();
      });
    });
    child.stdout.setEncoding('utf8');
    child.stdout.on('data', (chunk: string) => {
      parser.push(chunk);
    });
    child.stderr.on('data', (chunk: Buffer | string) => {
      const bytes = typeof chunk === 'string' ? Buffer.from(chunk, 'utf8') : chunk;
      const all = Buffer.concat([this.#stderr, bytes]);
      this.#stderr = all.length > STDERR_TAIL_BYTES ? all.subarray(all.length - STDERR_TAIL_BYTES) : all;
    });
    // Writing `q` to a child that already exited raises EPIPE on stdin; the exit itself is what is reported.
    child.stdin.on('error', () => undefined);

    this.#startTimer = clock.setTimeout(() => {
      this.#startTimer = null;
      this.#fail('recorder_start_timeout',
        `no progress report with frame > 0 within ${String(limits.startTimeoutMs)} ms of spawn`);
    }, limits.startTimeoutMs);
  }

  /** Every progress report, in order (FR-013: kept in the take's log). */
  get reports(): readonly ProgressReport[] {
    return this.#reports;
  }

  /** The last 64 KiB of stderr (`ffmpeg-probe.mjs:44`). */
  get stderrTail(): string {
    return this.#stderr.toString('utf8');
  }

  /** FR-013: `q` on stdin, then `progress=end` and the exit within `quitGraceMs`; past it the child is killed. */
  quit(): Promise<QuitResult> {
    this.#quit ??= this.#stop();
    return this.#quit;
  }

  /** FR-015 (1): ends a live child at once. Not a detected failure: the caller decides the take's category. */
  kill(): void {
    this.#clearTimers();
    if (this.#exit !== null) return;
    this.#killedByUs = true;
    this.#settleFirst(new Error('the recorder was killed before its first frame'));
    this.#child.kill();
  }

  status(): { frames: number; dropFrames: number; dupFrames: number; reports: number } {
    const last = this.#reports.at(-1);
    return { frames: last?.frame ?? 0, dropFrames: last?.dropFrames ?? 0, dupFrames: last?.dupFrames ?? 0,
      reports: this.#reports.length };
  }

  async #stop(): Promise<QuitResult> {
    const quitAtMs = this.#clock.now();
    this.#quitting = true;
    this.#clearTimers();
    this.#settleFirst(new Error('the recorder was stopped before its first frame'));
    if (this.#exit === null) {
      const stdin = this.#child.stdin;
      if (stdin.writable) stdin.end('q');
      const ended = await this.#within(Promise.all([this.#exited, this.#stdoutDone]), this.#limits.quitGraceMs);
      if (!ended) this.kill(); // a no-op when the child exited but its stdout had not yet ended
    }
    const exit = await this.#exited;
    return { exitCode: exit.code, killed: this.#killedByUs, progressEnded: this.#reports.at(-1)?.progress === 'end',
      quitAtMs, exitAtMs: exit.atMs };
  }

  /** True when `promise` settles within `ms` on the injected clock. */
  async #within(promise: Promise<unknown>, ms: number): Promise<boolean> {
    let timer: unknown = null;
    const timeout = new Promise<false>((resolve) => {
      timer = this.#clock.setTimeout(() => {
        resolve(false);
      }, ms);
    });
    try {
      return await Promise.race([promise.then(() => true), timeout]);
    } finally {
      this.#clock.clearTimeout(timer);
    }
  }

  #onReport(report: ProgressReport): void {
    this.#reports.push(report);
    if (this.#failed || this.#quitting || this.#exit !== null) return;
    const now = this.#clock.now();
    if (this.#stallTimer !== null) this.#clock.clearTimeout(this.#stallTimer);
    this.#stallTimer = this.#clock.setTimeout(() => {
      this.#stallTimer = null;
      this.#fail('recorder_stalled', `no progress report for ${String(this.#limits.stallMs)} ms (last at frame `
        + `${String(this.#reports.at(-1)?.frame ?? 0)})`);
    }, this.#limits.stallMs);
    if (!this.#firstSeen && report.frame > 0) {
      this.#firstSeen = true;
      if (this.#startTimer !== null) this.#clock.clearTimeout(this.#startTimer);
      this.#startTimer = null;
      this.#firstSettled = true;
      this.#resolveFirst({ startDelayMs: now - this.#spawnAtMs, atMs: now });
    }
    const slots = report.frame + report.dropFrames;
    if (slots >= MIN_DROP_SLOTS && report.dropFrames / slots > this.#limits.maxDropRatio) {
      this.#fail('frames_dropped', `ffmpeg dropped ${String(report.dropFrames)} of ${String(slots)} frame slots `
        + `(ratio ${(report.dropFrames / slots).toFixed(5)} > bar ${String(this.#limits.maxDropRatio)})`);
    }
  }

  /** A detected failure: once; kills a live child (FR-015 (1)) and rejects a pending firstFrame. */
  #fail(category: DetectedFailure, message: string): void {
    if (this.#failed || this.#quitting) return;
    this.#failed = true;
    this.#clearTimers();
    this.#settleFirst(new Error(`${category}: ${message}`));
    if (this.#exit === null) {
      this.#killedByUs = true;
      this.#child.kill();
    }
    this.#onFailure(category, message);
  }

  #settleFirst(reason: Error): void {
    if (this.#firstSettled) return;
    this.#firstSettled = true;
    this.#rejectFirst(reason);
  }

  #clearTimers(): void {
    if (this.#startTimer !== null) this.#clock.clearTimeout(this.#startTimer);
    if (this.#stallTimer !== null) this.#clock.clearTimeout(this.#stallTimer);
    this.#startTimer = null;
    this.#stallTimer = null;
  }
}
