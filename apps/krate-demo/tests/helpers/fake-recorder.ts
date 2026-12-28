// An in-memory `RecorderProcessLike` (specs/krate-demo-phase9/plan.md section 7.2 "Helpers"; tasks.md T031): FFmpeg's
// `-progress pipe:1` reports scripted on an injected `Clock`, `q` on stdin handled (or ignored), an early exit with a
// code, a stall, a growing `drop_frames`. It writes a placeholder video file at the path in its last argument when it
// is spawned (FFmpeg opens its `-y` output before the first frame) and records its pid, exe, args and env, whether it
// received `q`, whether it was killed and whether it exited. `kill()` ends it with signal SIGTERM, as Node reports a
// killed child on Windows (the form of `fake-host-process.ts`).

import { EventEmitter } from 'node:events';
import * as fs from 'node:fs';
import { PassThrough } from 'node:stream';

import type { Clock } from '../../src/host/clock.ts';
import type { RecorderLauncher, RecorderProcessLike } from '../../src/capture/seams.ts';

export interface FakeRecorderScript {
  /** Spawn to the first report, in ms (default 500). */
  readonly firstReportAtMs?: number;
  /** Between reports, in ms (default 500, FFmpeg's `-stats_period`). */
  readonly reportEveryMs?: number;
  /** How many of the first reports carry `frame=0` (default 0). */
  readonly zeroFrameReports?: number;
  /** Frames added per report once frames flow (default 30: 60 fps at 500 ms). */
  readonly framesPerReport?: number;
  /** `drop_frames` of the n-th report with frames (n from 0; default 0 for every report). */
  readonly dropFrames?: (n: number) => number;
  /** `dup_frames` of the n-th report with frames (default 0). */
  readonly dupFrames?: (n: number) => number;
  /** Stop reporting after this many reports and stay alive (a stall; default: never). */
  readonly stallAfterReports?: number;
  /** Exit by itself at this time after spawn, with `exitCode` (default: never). */
  readonly exitAtMs?: number;
  /** The code of the scripted early exit (default 1). */
  readonly exitCode?: number;
  /** Never answer `q` (default false). */
  readonly ignoreQ?: boolean;
  /** Keep recording this long after `q`, as FFmpeg does until its next `-stats_period` poll of stdin (default 0). */
  readonly quitLagMs?: number;
  /** The exit code after `q` (default 0). */
  readonly quitExitCode?: number;
  /** Write the placeholder video file at spawn (default true). */
  readonly writeVideo?: boolean;
}

export const FAKE_VIDEO_PLACEHOLDER = 'krate-demo fake recorder placeholder video\n';

let nextPid = 41_000;

export class FakeRecorder extends EventEmitter implements RecorderProcessLike {
  readonly pid: number;
  readonly stdin = new PassThrough();
  readonly stdout = new PassThrough();
  readonly stderr = new PassThrough();
  readonly exe: string;
  readonly args: readonly string[];
  readonly env: NodeJS.ProcessEnv;
  /** Everything written to stdin. */
  stdinText = '';
  receivedQ = false;
  killed = false;
  exited = false;
  exitCode: number | null = null;
  exitSignal: NodeJS.Signals | null = null;
  /** Reports written so far. */
  reportsWritten = 0;

  readonly #clock: Clock;
  readonly #script: FakeRecorderScript;
  #timer: unknown = null;
  #exitTimer: unknown = null;
  #frame = 0;

  constructor(exe: string, args: readonly string[], env: NodeJS.ProcessEnv, clock: Clock, script: FakeRecorderScript) {
    super();
    this.pid = nextPid++;
    this.exe = exe;
    this.args = [...args];
    this.env = { ...env };
    this.#clock = clock;
    this.#script = script;

    const video = args[args.length - 1];
    if ((script.writeVideo ?? true) && video !== undefined) fs.writeFileSync(video, FAKE_VIDEO_PLACEHOLDER);

    this.stdin.setEncoding('utf8');
    this.stdin.on('data', (chunk: string) => {
      this.stdinText += chunk;
      if (!chunk.includes('q') || this.receivedQ) return;
      this.receivedQ = true;
      if (script.ignoreQ === true || this.exited) return;
      const end = (): void => {
        if (this.exited) return;
        this.#writeReport('end');
        this.exitWith(script.quitExitCode ?? 0);
      };
      if (script.quitLagMs === undefined) end();
      else clock.setTimeout(end, script.quitLagMs);
    });

    this.#schedule(script.firstReportAtMs ?? 500);
    if (script.exitAtMs !== undefined) {
      this.#exitTimer = clock.setTimeout(() => {
        this.#exitTimer = null;
        this.stderr.write('[fake] scripted early exit\n');
        this.exitWith(script.exitCode ?? 1);
      }, script.exitAtMs);
    }
  }

  kill(): boolean {
    if (this.exited) return false;
    this.killed = true;
    this.exitWith(null, 'SIGTERM');
    return true;
  }

  /** Ends the process: stops its timers, then on the next tick emits `'exit'` and closes stdout and stderr. */
  exitWith(code: number | null, signal: NodeJS.Signals | null = null): void {
    if (this.exited) return;
    this.exited = true;
    this.exitCode = code;
    this.exitSignal = signal;
    if (this.#timer !== null) this.#clock.clearTimeout(this.#timer);
    if (this.#exitTimer !== null) this.#clock.clearTimeout(this.#exitTimer);
    this.#timer = null;
    this.#exitTimer = null;
    process.nextTick(() => {
      this.emit('exit', code, signal);
      this.stdout.end();
      this.stderr.end();
    });
  }

  #schedule(ms: number): void {
    this.#timer = this.#clock.setTimeout(() => {
      this.#timer = null;
      if (this.exited) return;
      const stall = this.#script.stallAfterReports;
      if (stall !== undefined && this.reportsWritten >= stall) return;
      this.#writeReport('continue');
      this.#schedule(this.#script.reportEveryMs ?? 500);
    }, ms);
  }

  /** One report in FFmpeg's `-progress` form (n9.1 fftools/ffmpeg.c print_report, `ffmpeg-progress.mjs:3-9`). */
  #writeReport(progress: 'continue' | 'end'): void {
    const zero = this.#script.zeroFrameReports ?? 0;
    const withFrames = this.reportsWritten - zero; // index among the reports that carry frames
    if (progress === 'continue' && withFrames >= 0) {
      this.#frame = withFrames === 0 ? 1 : this.#frame + (this.#script.framesPerReport ?? 30);
    }
    const n = Math.max(0, withFrames);
    const drop = this.#frame === 0 ? 0 : (this.#script.dropFrames?.(n) ?? 0);
    const dup = this.#frame === 0 ? 0 : (this.#script.dupFrames?.(n) ?? 0);
    const outTimeUs = Math.round((this.#frame * 1_000_000) / 60);
    this.stdout.write([
      `frame=${String(this.#frame)}`,
      'fps=60.00',
      'stream_0_0_q=-1.0',
      'bitrate=N/A',
      'total_size=48',
      `out_time_us=${String(outTimeUs)}`,
      `out_time_ms=${String(outTimeUs)}`,
      'out_time=00:00:00.000000',
      `dup_frames=${String(dup)}`,
      `drop_frames=${String(drop)}`,
      'speed=   1x',
      `progress=${progress}`,
      '',
    ].join('\n'));
    this.reportsWritten += 1;
  }
}

/**
 * A `RecorderLauncher` creating a `FakeRecorder` per spawn on `clock`, with `script` (or `script(n)` for the n-th
 * spawn, from 0), recording every spawn.
 */
export function fakeRecorderLauncher(
  clock: Clock,
  script: FakeRecorderScript | ((n: number) => FakeRecorderScript) = {},
): { launcher: RecorderLauncher; recorders: FakeRecorder[]; last(): FakeRecorder } {
  const recorders: FakeRecorder[] = [];
  const launcher: RecorderLauncher = (exe, args, env) => {
    const s = typeof script === 'function' ? script(recorders.length) : script;
    const recorder = new FakeRecorder(exe, args, env, clock, s);
    recorders.push(recorder);
    return recorder;
  };
  return {
    launcher,
    recorders,
    last: () => {
      const recorder = recorders.at(-1);
      if (recorder === undefined) throw new Error('fakeRecorderLauncher: nothing was spawned');
      return recorder;
    },
  };
}
