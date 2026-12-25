// The only file of src/assembly/ that starts a process (specs/krate-demo-phase15/plan.md section 3.9; FR-054, FR-055):
// one FFmpeg or ffprobe call, with its progress, its stall timer and its stop.

import { spawn } from 'node:child_process';
import type { Readable } from 'node:stream';

import type { Clock } from '../host/clock.ts';
import { AssemblyError } from './errors.ts';

export interface ToolJob {
  readonly exe: string; readonly args: readonly string[]; readonly cwd: string;
  readonly env: NodeJS.ProcessEnv; readonly signal: AbortSignal; readonly onFrame?: (frame: number) => void;
}
export interface ToolEnd {
  readonly exitCode: number | null; readonly stdout: string; readonly stderrTail: string;
  readonly lastFrame: number | null; readonly ended: 'exit' | 'stalled' | 'stopped' | 'not_started';
}
/** Never rejects; after a stall or a stop it resolves only when the child has ended. */
export type RunTool = (job: ToolJob, clock: Clock) => Promise<ToolEnd>;

/** The longest time without progress. */
export const STALL_MS = 60_000;

/** How many characters at the end of stderr are kept, and how many lines of them an error message has. */
const STDERR_TAIL = 4096;
const MESSAGE_LINES = 10;

export interface ToolSpawnOptions {
  readonly cwd: string; readonly env: NodeJS.ProcessEnv; readonly shell: false;
  readonly windowsHide: true; readonly stdio: ['ignore', 'pipe', 'pipe'];
}
export interface ToolProcess {
  readonly stdout: Readable; readonly stderr: Readable;
  kill(): boolean;
  on(event: 'error', listener: (error: Error) => void): this;
  on(event: 'close', listener: (code: number | null) => void): this;
}
export type ToolLauncher = (exe: string, args: readonly string[], options: ToolSpawnOptions) => ToolProcess;

export function toolSpawnOptions(job: Pick<ToolJob, 'cwd' | 'env'>): ToolSpawnOptions {
  return { cwd: job.cwd, env: job.env, shell: false, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] };
}

function messageOf(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

/**
 * Reads the `key=value` lines of `-progress pipe:1` (https://ffmpeg.org/ffmpeg.html, `-progress`), in pieces of any
 * size. An audio-only job sends no `frame`, so each key is read by itself (PD16).
 */
function progressReader(onValue: (key: 'frame' | 'out_time_us', value: number) => void): (text: string) => void {
  let pending = '';
  return (text) => {
    const lines = (pending + text).split('\n');
    pending = lines.pop() ?? '';
    for (const line of lines) {
      const [, key, value] = /^(frame|out_time_us)=\s*(\d+)\s*$/.exec(line) ?? [];
      if (key !== undefined) onValue(key as 'frame' | 'out_time_us', Number(value));
    }
  };
}

/** `launch` is `child_process.spawn` by default (PD20). */
export function createRunTool(launch: ToolLauncher = spawn): RunTool {
  return (job, clock) => new Promise((resolve) => {
    let stdout = '';
    let stderrTail = '';
    let lastFrame: number | null = null;
    let lastTimeUs = 0;
    /** Why the child ends, if not by itself. The first reason stays. */
    let reason: Exclude<ToolEnd['ended'], 'exit'> | undefined;
    const settle = (code: number | null): void => {
      const exitCode = reason === 'not_started' ? null : code;
      resolve({ exitCode, stdout, stderrTail, lastFrame, ended: reason ?? 'exit' });
    };
    const keep = (text: string): void => {
      stderrTail = (stderrTail + text).slice(-STDERR_TAIL);
    };

    if (job.signal.aborted) {
      reason = 'stopped';
      settle(null);
      return;
    }
    let child: ToolProcess;
    try {
      child = launch(job.exe, job.args, toolSpawnOptions(job));
    } catch (error) {
      // Some failures to start are thrown, such as `spawn UNKNOWN` for a file that is no program.
      reason = 'not_started';
      keep(messageOf(error));
      settle(null);
      return;
    }

    const kill = (): void => {
      child.kill();
    };
    /** Kills the child; `close` settles the promise once it has ended. */
    const stop = (why: 'stalled' | 'stopped'): void => {
      if (reason !== undefined) return;
      reason = why;
      kill();
    };
    const stall = (): void => {
      stop('stalled');
    };
    const abort = (): void => {
      stop('stopped');
    };
    let timer = clock.setTimeout(stall, STALL_MS);
    job.signal.addEventListener('abort', abort);
    process.on('exit', kill);

    const readProgress = progressReader((key, value) => {
      if (reason !== undefined || value <= (key === 'frame' ? lastFrame ?? 0 : lastTimeUs)) return;
      clock.clearTimeout(timer);
      timer = clock.setTimeout(stall, STALL_MS);
      if (key === 'out_time_us') {
        lastTimeUs = value;
        return;
      }
      lastFrame = value;
      job.onFrame?.(value);
    });
    child.stdout.setEncoding('utf8');
    child.stdout.on('data', (text: string) => {
      stdout += text;
      readProgress(text);
    });
    child.stderr.setEncoding('utf8');
    child.stderr.on('data', keep);
    for (const stream of [child.stdout, child.stderr]) {
      stream.on('error', (error) => {
        keep(messageOf(error));
      });
    }

    // Node emits it for a child that could not start and for a kill that failed. In both cases `close` still follows
    // when the child has ended (https://nodejs.org/docs/latest-v24.x/api/child_process.html, `Event: 'close'`).
    child.on('error', (error) => {
      reason ??= 'not_started';
      keep(messageOf(error));
    });
    child.on('close', (code) => {
      clock.clearTimeout(timer);
      job.signal.removeEventListener('abort', abort);
      process.removeListener('exit', kill);
      settle(code);
    });
  });
}

export const runTool: RunTool = createRunTool();

/** `reason`, then the tool's last lines, if it wrote any. */
function withLastLines(reason: string, end: ToolEnd): string {
  const lines = end.stderrTail.split(/[\r\n]+/).filter((line) => line.trim() !== '');
  return lines.length === 0 ? reason : `${reason}:\n${lines.slice(-MESSAGE_LINES).join('\n')}`;
}

/** Throws AssemblyError `stalled`, `stopped`, or `tool_failed` for a tool that did not start. */
export function requireEnded(end: ToolEnd, what: string): void {
  switch (end.ended) {
    case 'exit':
      return;
    case 'stalled':
      throw new AssemblyError('stalled',
        withLastLines(`${what} made no progress for ${String(STALL_MS / 1000)} s and was stopped`, end));
    case 'stopped':
      throw new AssemblyError('stopped', `${what} was stopped`);
    case 'not_started':
      throw new AssemblyError('tool_failed', withLastLines(`${what} could not start`, end));
  }
}

/** The same, and `tool_failed` for an exit code other than 0. */
export function requireSuccess(end: ToolEnd, what: string): void {
  requireEnded(end, what);
  if (end.exitCode === 0) return;
  const status = end.exitCode === null ? 'without an exit status' : `with exit status ${String(end.exitCode)}`;
  throw new AssemblyError('tool_failed', withLastLines(`${what} ended ${status}`, end));
}
