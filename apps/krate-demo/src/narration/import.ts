// Importing the supplied voice files (specs/krate-demo-phase14/plan.md section 3.9; spec FR-007 to FR-017). Signatures
// frozen by tasks.md T002. The user's files are only ever read. The project's lock, the printed lines and the narration
// track belong to src/cli/import-voice.ts.

import * as fs from 'node:fs';
import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import { locateTools } from '../capture/ffmpeg-recorder.ts';
import { hashFile, sha256Hex } from '../project/hash.ts';
import { expectedPath } from '../project/kinds.ts';
import { thisTool, writeFileAtomic } from '../project/manifest.ts';
import type { NarrationEntry } from '../validator/types.ts';
import { INPUT_FORMATS, SILENCE_THRESHOLD, SILENCE_WARNING_MS, TOOL_TIMEOUT_MS } from './constants.ts';
import { decodeVoice } from './decode.ts';
import type { RunAudioTool } from './decode.ts';
import { NarrationError } from './errors.ts';
import type {
  ImportVoiceOptions, ImportVoiceResult, NarrationProject, VoiceRefusal, VoiceRefusalReason, VoiceTiming, VoiceWarning,
} from './index.ts';
import { readVoiceAsset, VOICE_ASSET_SCHEMA_VERSION, voiceStates } from './voice-asset.ts';
import type { VoiceAssetRecord } from './voice-asset.ts';
import { floatWavHeader, writeBinaryAtomic } from './wav-writer.ts';
import type { NarrationFs } from './wav-writer.ts';

/** FR-012's measurements over the converted samples of every channel. */
export type VoiceMeasurement =
  | { readonly ok: true; readonly frames: number; readonly durationMs: number; readonly peakDbfs: number;
      readonly leadingSilenceMs: number; readonly trailingSilenceMs: number }
  /** No samples, a non-finite sample, or no sample above the silence threshold. */
  | { readonly ok: false; readonly reason: 'voice_empty'; readonly detail: string };

const SAMPLE_RATE = 48_000;
const FRAMES_PER_MS = SAMPLE_RATE / 1000;
const VERSION_MAX_BYTES = 1 << 20;

/** The two files `narration-script` writes; the user may keep the recordings beside them (DS1). */
const SCRIPT_FILES: readonly string[] = ['narration-script.txt', 'narration-script.json'];
const FORMATS: Readonly<Record<string, string>> = INPUT_FORMATS;
const EXTENSIONS = Object.keys(INPUT_FORMATS).join(', ');

/** `samples` are interleaved, at 48 kHz. */
export function measureVoice(samples: Float32Array, channels: 1 | 2): VoiceMeasurement {
  const refuse = (detail: string): VoiceMeasurement => ({ ok: false, reason: 'voice_empty', detail });
  if (samples.length === 0) return refuse('the file holds no audio');
  let peak = 0;
  let first = -1;
  let last = -1;
  for (const [i, sample] of samples.entries()) {
    if (!Number.isFinite(sample)) return refuse('the audio holds a sample that is not a finite number');
    const level = Math.abs(sample);
    if (level > peak) peak = level;
    if (level > SILENCE_THRESHOLD) {
      if (first < 0) first = i;
      last = i;
    }
  }
  if (first < 0) return refuse('the file is silent: nothing in it is louder than -60 dBFS');
  const frames = samples.length / channels;
  return {
    ok: true, frames, durationMs: frames / FRAMES_PER_MS, peakDbfs: 20 * Math.log10(peak),
    leadingSilenceMs: Math.floor(first / channels) / FRAMES_PER_MS,
    trailingSilenceMs: (frames - 1 - Math.floor(last / channels)) / FRAMES_PER_MS,
  };
}

function reasonOf(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

/** A source file whose name is a narration ID with an accepted extension. */
interface Source {
  readonly entry: NarrationEntry;
  readonly fileName: string;
  readonly file: string;
  readonly format: string;
}

interface FolderFiles {
  /** In the demo file's narration order. */
  readonly sources: readonly Source[];
  readonly ignored: readonly string[];
  readonly refusals: readonly VoiceRefusal[];
}

/**
 * FR-008's match over the names the directory listing gives. No path is probed for existence, because NTFS would answer
 * for the wrong letter case.
 */
function matchFiles(fromDir: string, names: readonly string[], narration: readonly NarrationEntry[]): FolderFiles {
  const ignored: string[] = [];
  const refusals: VoiceRefusal[] = [];
  const namesOf = new Map<string, string[]>(narration.map((n) => [n.id, []]));
  for (const fileName of names) {
    const { name: stem, ext } = path.parse(fileName);
    const matches = namesOf.get(stem);
    if (SCRIPT_FILES.includes(fileName)) {
      ignored.push(fileName);
    } else if (FORMATS[ext.toLowerCase()] !== undefined) {
      if (matches !== undefined) {
        matches.push(fileName);
        continue;
      }
      const meant = narration.find((n) => n.id === stem.toLowerCase());
      refusals.push({ fileName, reason: 'unknown_narration_segment', detail: meant === undefined
        ? `the demo file has no narration segment ${stem}`
        : `the demo file has no narration segment ${stem}; the letter case has to match ${meant.id}` });
    } else if (matches !== undefined) {
      refusals.push({ fileName, reason: 'unsupported_format', detail: `a voice file is one of ${EXTENSIONS}` });
    } else {
      ignored.push(fileName);
    }
  }

  const sources: Source[] = [];
  for (const entry of narration) {
    const matches = namesOf.get(entry.id) ?? [];
    for (const fileName of matches) {
      if (matches.length > 1) {
        const others = matches.filter((m) => m !== fileName).join(', ');
        refusals.push({ fileName, reason: 'ambiguous_voice_file', detail: `${others} is for ${entry.id} as well` });
      } else {
        const format = FORMATS[path.extname(fileName).toLowerCase()] ?? '';
        sources.push({ entry, fileName, file: path.resolve(fromDir, fileName), format });
      }
    }
  }
  return { sources, ignored, refusals };
}

/** The record on disk, whatever became of its WAV or its manifest entry; undefined when there is no good one. */
async function recordOnDisk(projectDir: string, narrationSegmentId: string): Promise<VoiceAssetRecord | undefined> {
  try {
    const record = readVoiceAsset(await fsp.readFile(path.join(projectDir, 'voice', `${narrationSegmentId}.json`), 'utf8'));
    return record.narrationSegmentId === narrationSegmentId ? record : undefined;
  } catch {
    return undefined; // DS13 has nothing to compare with: the file is imported
  }
}

/** The voice states by narration ID. */
async function statesOf(project: NarrationProject): Promise<ReadonlyMap<string, VoiceTiming>> {
  return new Map([...(await voiceStates(project)).values()].map((s) => [s.narrationSegmentId, s]));
}

/** The first line of `ffmpeg -version`, for the records. An FFmpeg that does not run is found here, before any file. */
async function ffmpegVersion(run: RunAudioTool, ffmpeg: string): Promise<string> {
  const outcome = await run({ exe: ffmpeg, args: ['-version'], timeoutMs: TOOL_TIMEOUT_MS, maxStdoutBytes: VERSION_MAX_BYTES });
  const line = Buffer.from(outcome.stdout).toString('utf8').split(/\r?\n/, 1)[0]?.trim() ?? '';
  if (outcome.exitCode === 0 && line !== '') return line;
  const why = outcome.error ?? (outcome.exitCode === 0 ? 'it printed nothing' : `exit status ${String(outcome.exitCode)}`);
  throw new NarrationError('tools_missing', `${ffmpeg} -version failed: ${why}`);
}

interface ConvertedVoice extends Source {
  readonly sourceSha256: string;
  readonly samples: Float32Array;
  readonly channels: 1 | 2;
  readonly container: string;
  readonly codec: string;
  readonly measured: Extract<VoiceMeasurement, { readonly ok: true }>;
}

function warningsOf({ entry, measured }: ConvertedVoice): readonly VoiceWarning[] {
  const warnings: VoiceWarning[] = [];
  const add = (name: VoiceWarning['name'], detail: string): void => {
    warnings.push({ narrationSegmentId: entry.id, name, detail });
  };
  const ms = (value: number): string => `${String(Math.round(value))} ms`;
  if (measured.peakDbfs >= 0) add('voice_at_full_scale', `the peak is ${measured.peakDbfs.toFixed(1)} dBFS`);
  if (measured.leadingSilenceMs > SILENCE_WARNING_MS) {
    add('voice_starts_late', `the file starts with ${ms(measured.leadingSilenceMs)} of silence, which counts as speech time`);
  }
  if (measured.trailingSilenceMs > SILENCE_WARNING_MS) {
    add('voice_ends_with_silence', `the file ends with ${ms(measured.trailingSilenceMs)} of silence, which counts as speech time`);
  }
  return warnings;
}

/** Puts one voice in place: the WAV, then its record, then the manifest entry (FR-014, FR-015). */
async function writeVoice(project: NarrationProject, voice: ConvertedVoice, ffmpeg: string, seam: NarrationFs): Promise<void> {
  const { entry, samples, channels, measured } = voice;
  const relative = expectedPath('voice-audio', entry.id);
  const target = path.join(project.pm.projectDir, ...relative.split('/'));
  const wav = Buffer.concat([
    floatWavHeader(channels, SAMPLE_RATE, measured.frames),
    new Uint8Array(samples.buffer, samples.byteOffset, samples.byteLength),
  ]);
  const record: VoiceAssetRecord = {
    schemaVersion: VOICE_ASSET_SCHEMA_VERSION,
    narrationSegmentId: entry.id,
    wav: { sha256: sha256Hex(wav), frames: measured.frames, channels, sampleRate: SAMPLE_RATE, durationMs: measured.durationMs },
    measured: { leadingSilenceMs: measured.leadingSilenceMs, trailingSilenceMs: measured.trailingSilenceMs,
      peakDbfs: measured.peakDbfs },
    source: { fileName: voice.fileName, sha256: voice.sourceSha256, container: voice.container, codec: voice.codec },
    textSha256: sha256Hex(entry.text),
    tools: { ffmpeg, krateDemo: thisTool().version },
  };
  try {
    await seam.mkdir(path.dirname(target));
    await writeBinaryAtomic(seam, target, [wav]);
  } catch (error) {
    throw new Error(`${path.basename(target)} could not be written: ${reasonOf(error)}`, { cause: error });
  }
  await writeFileAtomic(path.join(path.dirname(target), `${entry.id}.json`), `${JSON.stringify(record, null, 2)}\n`, seam);
  await project.pm.record({ kind: 'voice-audio', key: entry.id, path: relative });
}

const byName = (a: string, b: string): number => (a < b ? -1 : a > b ? 1 : 0);

/** Plan section 3.9's nine steps. Nothing is written before `options.beginWrite`. */
export async function importVoice(project: NarrationProject, options: ImportVoiceOptions,
  deps: { readonly runTool: RunAudioTool; readonly fs: NarrationFs }): Promise<ImportVoiceResult> {
  // 1. The tools.
  const tools = locateTools(options.env, (p) => fs.existsSync(p));
  if ('missing' in tools) throw new NarrationError('tools_missing', tools.missing);

  // 2. The folder.
  const noMatch = (detail: string, ignored: readonly string[]): ImportVoiceResult => ({ kind: 'refused',
    refusals: [{ fileName: path.basename(path.resolve(options.fromDir)), reason: 'no_matching_file', detail }], ignored });
  let names: readonly string[];
  try {
    names = (await fsp.readdir(options.fromDir, { withFileTypes: true }))
      .filter((e) => !e.isDirectory()).map((e) => e.name).sort(byName);
  } catch (error) {
    return noMatch(`the folder cannot be read: ${reasonOf(error)}`, []);
  }
  const { narration } = project.demo;
  const folder = matchFiles(options.fromDir, names, narration);
  const refusals = [...folder.refusals];
  if (folder.sources.length === 0 && refusals.length === 0) {
    return noMatch(`no file is named after a narration segment, as ${narration[0]?.id ?? '<id>'}.wav is`, folder.ignored);
  }
  const refuse = (fileName: string, reason: VoiceRefusalReason, detail: string): void => {
    refusals.push({ fileName, reason, detail });
  };

  // 3. What is new.
  const states = await statesOf(project);
  const unchanged: { readonly narrationSegmentId: string; readonly fileName: string }[] = [];
  const skipped: { readonly narrationSegmentId: string; readonly fileName: string;
    readonly reason: 'voice_recorded_for_old_text' }[] = [];
  const toConvert: (Source & { readonly sourceSha256: string })[] = [];
  for (const source of folder.sources) {
    const { entry: { id: narrationSegmentId, text }, fileName } = source;
    let sourceSha256: string;
    try {
      sourceSha256 = (await hashFile(source.file)).sha256;
    } catch (error) {
      refuse(fileName, 'unreadable_audio', `the file cannot be read: ${reasonOf(error)}`);
      continue;
    }
    const record = await recordOnDisk(project.pm.projectDir, narrationSegmentId);
    const sameSource = record?.source.sha256 === sourceSha256;
    const sameText = record?.textSha256 === sha256Hex(text);
    if (sameSource && sameText && states.get(narrationSegmentId)?.state === 'current') {
      unchanged.push({ narrationSegmentId, fileName });
    } else if (sameSource && !sameText && !options.confirmText.includes(narrationSegmentId)) {
      skipped.push({ narrationSegmentId, fileName, reason: 'voice_recorded_for_old_text' });
    } else {
      toConvert.push({ ...source, sourceSha256 });
    }
  }

  // 4. Convert and measure, one after another; the samples stay in memory until every file has passed (PD7).
  const converted: ConvertedVoice[] = [];
  const ffmpeg = toConvert.length === 0 ? '' : await ffmpegVersion(deps.runTool, tools.ffmpeg);
  for (const source of toConvert) {
    const decoded = await decodeVoice(deps.runTool, tools, source.file, source.format);
    if (!decoded.ok) {
      refuse(source.fileName, decoded.reason, decoded.detail);
      continue;
    }
    const { samples, channels, container, codec } = decoded;
    const measured = measureVoice(samples, channels);
    if (measured.ok) converted.push({ ...source, samples, channels, container, codec, measured });
    else refuse(source.fileName, measured.reason, measured.detail);
  }

  // 5. All refusals together.
  if (refusals.length > 0) {
    return { kind: 'refused', refusals: refusals.sort((a, b) => byName(a.fileName, b.fileName)), ignored: folder.ignored };
  }

  // 6. From here on only the project `beginWrite` gives.
  const target = await options.beginWrite();
  if (target === null) return { kind: 'not_started' };

  // 7 to 9. Replace, then forget; the first failure stops.
  const replaced: string[] = [];
  const forgotten: string[] = [];
  try {
    for (const voice of converted) {
      await writeVoice(target, voice, ffmpeg, deps.fs);
      replaced.push(voice.entry.id);
    }
    const ids = new Set(target.demo.narration.map((n) => n.id));
    for (const { kind, key } of target.pm.entries()) {
      if (kind !== 'voice-audio' || key === undefined || ids.has(key)) continue;
      await target.pm.forget({ kind, key });
      forgotten.push(key);
    }
  } catch (error) {
    return {
      kind: 'stopped', replaced, notReplaced: converted.map((v) => v.entry.id).filter((id) => !replaced.includes(id)),
      message: `voice_write_failed: ${reasonOf(error)}`,
    };
  }

  const now = await statesOf({ pm: target.pm, demo: target.demo }); // without the status read before the writes
  return {
    kind: 'imported',
    imported: converted.map(({ entry, fileName, measured }) => ({ narrationSegmentId: entry.id, fileName,
      durationMs: measured.durationMs, estimatedDurationMs: entry.estimatedDurationMs })),
    unchanged, skipped, ignored: folder.ignored, warnings: converted.flatMap(warningsOf),
    stillMissing: target.demo.narration.map((n) => n.id).filter((id) => now.get(id)?.state !== 'current'),
    forgotten,
  };
}
