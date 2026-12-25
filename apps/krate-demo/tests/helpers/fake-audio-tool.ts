// A `RunAudioTool` that replays recorded outcomes and keeps every call (specs/krate-demo-phase14/plan.md section 7.1;
// tasks.md T018). It starts no process. The exit statuses, stderr texts and ffprobe answers of
// tests/fixtures/narration/tool-results.json were recorded from FFmpeg; the audio is generated here, never committed.

import * as fs from 'node:fs';
import * as path from 'node:path';

import type { RunAudioTool, ToolOutcome, ToolRun } from '../../src/narration/decode.ts';

/** What ffprobe and FFmpeg answer for one source file. */
export interface FakeVoice { readonly probe: ToolOutcome; readonly decode: ToolOutcome }

interface RecordedText { readonly exitCode: number; readonly stderr: string; readonly stdout: string }
interface RecordedFile {
  readonly probe: RecordedText;
  readonly decode: { readonly exitCode: number; readonly stderr: string; readonly stdoutBytes: number };
}
interface ToolResults { readonly version: RecordedText; readonly files: Readonly<Record<string, RecordedFile>> }

const RESULTS = JSON.parse(
  fs.readFileSync(path.join(import.meta.dirname, '../fixtures/narration/tool-results.json'), 'utf8'),
) as ToolResults;

/** An outcome with the given members; the others are those of a clean run without output. */
export function toolOutcome(members: Partial<ToolOutcome> = {}): ToolOutcome {
  return { exitCode: 0, timedOut: false, overflow: false, stdout: new Uint8Array(0), stderr: '', ...members };
}

/** Interleaved 48 kHz samples of a 440 Hz tone, the same in every channel. */
export function tone(durationMs: number, channels = 1, amplitude = 0.1): Float32Array {
  const samples = new Float32Array(Math.round(durationMs * 48) * channels);
  for (let i = 0; i < samples.length; i += 1) {
    samples[i] = amplitude * Math.sin((2 * Math.PI * 440 * Math.floor(i / channels)) / 48000);
  }
  return samples;
}

/** The bytes FFmpeg writes for these samples (`-f f32le`). */
export function f32leBytes(samples: Float32Array): Uint8Array {
  return new Uint8Array(samples.buffer, samples.byteOffset, samples.byteLength);
}

export interface FakeVoiceOptions {
  readonly channels?: number;
  /** The length the file declares; the length of the samples by default, null for a file that declares none. */
  readonly declaredMs?: number | null;
  readonly container?: string;
  readonly codec?: string;
}

/** A file that decodes cleanly to `samples` (interleaved, 48 kHz). */
export function fakeVoice(samples: Float32Array, options: FakeVoiceOptions = {}): FakeVoice {
  const channels = options.channels ?? 1;
  const declaredMs = options.declaredMs === undefined ? samples.length / channels / 48 : options.declaredMs;
  const probe = {
    streams: [{ codec_name: options.codec ?? 'pcm_s16le', channels }],
    format: {
      format_name: options.container ?? 'wav',
      ...(declaredMs === null ? {} : { duration: (declaredMs / 1000).toFixed(6) }),
    },
  };
  return {
    probe: toolOutcome({ stdout: Buffer.from(JSON.stringify(probe)) }),
    decode: toolOutcome({ stdout: f32leBytes(samples) }),
  };
}

/** A recorded file of tool-results.json by its name there, with a tone of the recorded byte count as its audio. */
export function recordedVoice(name: string): FakeVoice {
  const recorded = RESULTS.files[name];
  if (recorded === undefined) throw new Error(`recordedVoice: tool-results.json has no file ${name}`);
  const { probe, decode } = recorded;
  return {
    probe: toolOutcome({ exitCode: probe.exitCode, stderr: probe.stderr, stdout: Buffer.from(probe.stdout) }),
    decode: toolOutcome({
      exitCode: decode.exitCode, stderr: decode.stderr, stdout: f32leBytes(tone(decode.stdoutBytes / 4 / 48)),
    }),
  };
}

export type FakeCallKind = 'version' | 'probe' | 'decode';

export interface FakeAudioTool {
  readonly run: RunAudioTool;
  /** Every call, in order. */
  readonly calls: readonly ToolRun[];
  /** The calls that read a source file with ffprobe. */
  readonly probeCalls: readonly ToolRun[];
  /** The calls that decode a source file with FFmpeg (`-version` is not one). */
  readonly decodeCalls: readonly ToolRun[];
}

function kindOf(run: ToolRun): FakeCallKind {
  if (run.args.includes('-version')) return 'version';
  return run.args.includes('-i') ? 'decode' : 'probe';
}

/**
 * Answers for the source files of `voices`, by file name without a path. Like the real function it stops at
 * `maxStdoutBytes`. `onCall` runs before each answer, for a test that changes something while a file is read.
 */
export function fakeAudioTool(voices: Readonly<Record<string, FakeVoice>>,
  onCall?: (run: ToolRun, kind: FakeCallKind) => void | Promise<void>): FakeAudioTool {
  const calls: ToolRun[] = [];
  const callsOf = (kind: FakeCallKind): readonly ToolRun[] => calls.filter((call) => kindOf(call) === kind);

  const answer = (run: ToolRun, kind: FakeCallKind): ToolOutcome => {
    if (kind === 'version') return toolOutcome({ ...RESULTS.version, stdout: Buffer.from(RESULTS.version.stdout) });
    const file = path.basename((kind === 'decode' ? run.args[run.args.indexOf('-i') + 1] : run.args.at(-1)) ?? '');
    const voice = voices[file];
    if (voice === undefined) throw new Error(`fakeAudioTool: no outcome for ${file}`);
    return voice[kind];
  };

  return {
    calls,
    get probeCalls() {
      return callsOf('probe');
    },
    get decodeCalls() {
      return callsOf('decode');
    },
    run: async (run) => {
      calls.push(run);
      const kind = kindOf(run);
      await onCall?.(run, kind);
      const outcome = answer(run, kind);
      if (outcome.stdout.length <= run.maxStdoutBytes) return outcome;
      return { ...outcome, exitCode: null, overflow: true, stdout: outcome.stdout.subarray(0, run.maxStdoutBytes) };
    },
  };
}
