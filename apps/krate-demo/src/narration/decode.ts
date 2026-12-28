// Reading a voice file with ffprobe and FFmpeg (specs/krate-demo-phase14/plan.md section 3.8; spec FR-011): the one
// module of this directory that may start a process.
//
// The options are documented at https://ffmpeg.org/ffmpeg.html, https://ffmpeg.org/ffprobe.html and
// https://ffmpeg.org/ffmpeg-protocols.html (`protocol_whitelist`); what FFmpeg 9.1 does with them on good and broken
// files is recorded in tests/fixtures/narration/tool-results.json.

import { spawn } from 'node:child_process';

import { LIMITS } from '../validator/limits.ts';
import { DECLARED_LENGTH_SLACK_MS, TOOL_TIMEOUT_MS } from './constants.ts';
import type { VoiceRefusalReason } from './index.ts';

export interface ToolRun { readonly exe: string; readonly args: readonly string[]; readonly timeoutMs: number;
  readonly maxStdoutBytes: number }
export interface ToolOutcome { readonly exitCode: number | null; readonly timedOut: boolean; readonly overflow: boolean;
  readonly stdout: Uint8Array; readonly stderr: string; readonly error?: string }
export type RunAudioTool = (run: ToolRun) => Promise<ToolOutcome>;

export const SPAWN_OPTIONS = { shell: false, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] } as const;

/** DS3's working format: 48 kHz, 32-bit float. */
const FRAMES_PER_SECOND = 48_000;
const BYTES_PER_SAMPLE = 4;
/** ffprobe's answer is a few hundred bytes of JSON. */
const PROBE_MAX_BYTES = 1 << 20;
/** The start of stderr that is kept; a broken file can give a message per packet. */
const STDERR_MAX_BYTES = 64 * 1024;
/** The longest piece of a tool's message in a refusal. */
const MESSAGE_MAX_CHARS = 200;

function messageOf(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

/**
 * Never rejects: a process that cannot be started is `error`. It settles on `'close'`, which Node emits after the
 * process has ended and its streams are closed, or after `'error'` when it could not be started
 * (https://nodejs.org/docs/latest-v24.x/api/child_process.html, `Event: 'close'`). So no process is left behind.
 */
export const runAudioTool: RunAudioTool = (run) => new Promise((resolve) => {
  const stdout: Uint8Array[] = [];
  const stderr: Uint8Array[] = [];
  let stdoutBytes = 0;
  let stderrBytes = 0;
  let timedOut = false;
  let overflow = false;
  let failure: string | undefined;
  const settle = (code: number | null): void => {
    resolve({
      exitCode: failure === undefined ? code : null, timedOut, overflow, stdout: Buffer.concat(stdout),
      stderr: Buffer.concat(stderr).toString('utf8'), ...(failure === undefined ? {} : { error: failure }),
    });
  };
  const fail = (error: unknown): void => {
    failure ??= messageOf(error);
  };

  let child;
  try {
    child = spawn(run.exe, run.args, { ...SPAWN_OPTIONS, stdio: [...SPAWN_OPTIONS.stdio] });
  } catch (error) {
    // Some failures to start are thrown, such as `spawn UNKNOWN` for a file that is no program.
    fail(error);
    settle(null);
    return;
  }
  const { stdout: out, stderr: err } = child;
  const kill = (): void => {
    child.kill();
  };
  const timer = setTimeout(() => {
    timedOut = true;
    kill();
  }, run.timeoutMs);

  out.on('data', (chunk: Uint8Array) => {
    if (overflow) return;
    if (stdoutBytes + chunk.length > run.maxStdoutBytes) {
      overflow = true;
      clearTimeout(timer);
      kill();
      return;
    }
    stdoutBytes += chunk.length;
    stdout.push(chunk);
  });
  err.on('data', (chunk: Uint8Array) => {
    if (stderrBytes >= STDERR_MAX_BYTES) return;
    stderrBytes += chunk.length;
    stderr.push(chunk);
  });
  out.on('error', fail);
  err.on('error', fail);
  child.on('error', fail);
  child.on('close', (code) => {
    clearTimeout(timer);
    settle(code);
  });
});

export function probeArgs(format: string, file: string): readonly string[] {
  return ['-v', 'error', '-protocol_whitelist', 'file,pipe', '-f', format, '-select_streams', 'a:0',
    '-show_entries', 'stream=codec_name,channels:format=format_name,duration', '-of', 'json', file];
}

export function decodeArgs(format: string, file: string): readonly string[] {
  return ['-nostdin', '-v', 'error', '-xerror', '-protocol_whitelist', 'file,pipe', '-f', format, '-i', file,
    '-map', '0:a:0', '-ar', String(FRAMES_PER_SECOND), '-c:a', 'pcm_f32le', '-f', 'f32le', 'pipe:1'];
}

/** The first line of a tool's message that has text. */
function firstLine(stderr: string): string {
  const line = stderr.split(/[\r\n]+/).find((l) => l.trim() !== '');
  return line === undefined ? 'an empty message' : line.trim().slice(0, MESSAGE_MAX_CHARS).trimEnd();
}

/** Why FR-009 calls the file unreadable after this run, or undefined after a clean one. */
function problemOf(tool: 'ffprobe' | 'FFmpeg', outcome: ToolOutcome): string | undefined {
  if (outcome.error !== undefined) return `${tool} did not run: ${outcome.error}`;
  if (outcome.timedOut) return `${tool} did not finish within ${String(TOOL_TIMEOUT_MS / 1000)} s`;
  if (outcome.exitCode !== 0) {
    const status = outcome.exitCode === null ? 'without an exit status' : `with exit status ${String(outcome.exitCode)}`;
    return `${tool} ended ${status}${outcome.stderr === '' ? '' : `: ${firstLine(outcome.stderr)}`}`;
  }
  return outcome.stderr === '' ? undefined : `${tool} reported: ${firstLine(outcome.stderr)}`;
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

interface ProbeFacts {
  readonly channels: number;
  readonly container: string;
  readonly codec: string;
  /** Absent when the file declares no length (PD5). */
  readonly declaredUs?: number;
}

/** The facts in ffprobe's JSON, or why they are not there. */
function parseProbe(stdout: Uint8Array): ProbeFacts | string {
  let json: unknown;
  try {
    json = JSON.parse(Buffer.from(stdout).toString('utf8'));
  } catch (error) {
    return `ffprobe printed no JSON: ${messageOf(error)}`;
  }
  const streams = isRecord(json) ? json['streams'] : undefined;
  const format = isRecord(json) ? json['format'] : undefined;
  if (Array.isArray(streams) && streams.length === 0) return 'the file has no audio stream';
  const stream: unknown = Array.isArray(streams) ? streams[0] : undefined;
  if (!isRecord(stream) || !isRecord(format)) return 'ffprobe named no stream or no format';
  const { codec_name: codec, channels } = stream;
  const { format_name: container, duration } = format;
  if (typeof codec !== 'string' || typeof container !== 'string' || typeof channels !== 'number'
    || !Number.isInteger(channels) || channels < 1) {
    return 'ffprobe named no codec, no container or no channel count';
  }
  // A string with six decimals; ffprobe leaves the member out when the file declares no length.
  const declaredUs = typeof duration === 'string' ? Math.round(Number(duration) * 1_000_000) : NaN;
  return { channels, container, codec, ...(Number.isFinite(declaredUs) ? { declaredUs } : {}) };
}

const seconds = (us: number): string => `${(us / 1_000_000).toFixed(2)} s`;

/**
 * Reads one voice file (`file` is an absolute path, `format` a value of `INPUT_FORMATS`) into interleaved samples at
 * 48 kHz: ffprobe first, then FFmpeg. A refusal's `detail` is one line.
 */
export async function decodeVoice(run: RunAudioTool, tools: { ffmpeg: string; ffprobe: string }, file: string,
  format: string): Promise<{ ok: true; samples: Float32Array; channels: 1 | 2; container: string; codec: string }
    | { ok: false; reason: VoiceRefusalReason; detail: string }> {
  const refuse = (reason: VoiceRefusalReason, detail: string): { ok: false; reason: VoiceRefusalReason; detail: string } =>
    ({ ok: false, reason, detail });

  const probed = await run({
    exe: tools.ffprobe, args: probeArgs(format, file), timeoutMs: TOOL_TIMEOUT_MS, maxStdoutBytes: PROBE_MAX_BYTES,
  });
  const probeProblem = problemOf('ffprobe', probed);
  if (probeProblem !== undefined) return refuse('unreadable_audio', probeProblem);
  const facts = parseProbe(probed.stdout);
  if (typeof facts === 'string') return refuse('unreadable_audio', facts);
  const { container, codec, declaredUs } = facts;
  if (facts.channels > 2) {
    return refuse('unsupported_channels', `${String(facts.channels)} channels; a voice file has one or two`);
  }
  const channels = facts.channels === 1 ? 1 : 2;

  const frameBytes = channels * BYTES_PER_SAMPLE;
  const decoded = await run({
    exe: tools.ffmpeg, args: decodeArgs(format, file), timeoutMs: TOOL_TIMEOUT_MS,
    maxStdoutBytes: (LIMITS.segmentDurationMsMax / 1000) * FRAMES_PER_SECOND * frameBytes,
  });
  if (decoded.overflow) {
    return refuse('voice_too_long',
      `longer than ${String(LIMITS.segmentDurationMsMax / 1000)} s, the longest a segment can be`);
  }
  const decodeProblem = problemOf('FFmpeg', decoded);
  if (decodeProblem !== undefined) return refuse('unreadable_audio', decodeProblem);

  const bytes = decoded.stdout;
  if (bytes.length % frameBytes !== 0) return refuse('unreadable_audio', 'the decoded audio ends inside a sample');
  // Whole microseconds, the precision of ffprobe's answer, so exactly 100 ms short still passes.
  const decodedUs = Math.round((bytes.length / frameBytes) * (1_000_000 / FRAMES_PER_SECOND));
  if (declaredUs !== undefined && declaredUs - decodedUs > DECLARED_LENGTH_SLACK_MS * 1000) {
    return refuse('unreadable_audio', `only ${seconds(decodedUs)} decoded of ${seconds(declaredUs)} declared: the file `
      + 'is cut off, or its declared length is an estimate; supply it as WAV or FLAC');
  }

  // Copied: the bytes need not start at a multiple of four, as a Float32Array has to.
  const samples = new Float32Array(bytes.length / BYTES_PER_SAMPLE);
  new Uint8Array(samples.buffer).set(bytes);
  return { ok: true, samples, channels, container, codec };
}
