// A `RunTool` that stands in for FFmpeg and ffprobe (specs/krate-demo-phase15/plan.md section 7.1; tasks.md T016). It
// starts no process: it keeps every call, writes the files the call names and answers ffprobe from the assembly. It
// proves nothing about the stall timer or the kill; `assembly-ffmpeg.test.ts` does. The exit codes, the error texts and
// the form of the answers are those of FFmpeg 9.1 on Windows, tried with the same kinds of call.
// The thumbnail and the render without an edit list: specs/krate-demo-phase22/plan.md section 3.8, tasks.md T026.
// Nothing here may import `vitest`: a plain Node process uses this file too (tasks.md T063).

import * as fs from 'node:fs';
import * as path from 'node:path';

import type { RunTool, ToolEnd, ToolJob } from '../../src/assembly/ffmpeg.ts';
import type { Assembly } from '../../src/assembly/index.ts';
import { readWav } from '../../src/capture/wav.ts';
import { sha256Hex } from '../../src/project/hash.ts';

/**
 * `mix measurement` is every measurement of raw audio that is not the plugin stem, so the limited mix's too; `verify`
 * is the one of the encoded audio, with the true peak.
 */
export type FfmpegCallKind =
  | 'version' | 'resample' | 'plugin measurement' | 'voice measurement' | 'mix measurement' | 'limit' | 'encode' | 'verify'
  | 'render' | 'probe' | 'full decode' | 'thumbnail' | 'thumbnail probe' | 'thumbnail decode';
export type MeasurementKind = Extract<FfmpegCallKind, `${string} measurement` | 'verify'>;

export interface FfmpegCall extends ToolJob { readonly kind: FfmpegCallKind }

/** What `loudnorm` measures; null is its `-inf`. */
export interface MeasuredLevel { readonly lufs?: number | null; readonly peakDb?: number | null }

/** ffprobe's JSON, with the members a check can read. */
export interface ProbeAnswer {
  streams: Record<string, unknown>[]; chapters: Record<string, unknown>[]; format: Record<string, unknown>;
}

/**
 * Runs before the call has any effect, so it can change an input. What it returns replaces those members of the call's
 * end; with a failed exit, or an `ended` other than `exit`, the call writes nothing.
 */
export type CallHook = (call: FfmpegCall) => Partial<ToolEnd> | undefined | Promise<Partial<ToolEnd> | undefined>;

export interface FakeFfmpegOptions {
  readonly on?: Readonly<Partial<Record<FfmpegCallKind, CallHook>>>;
  /**
   * The answers per kind, in order; the last one stays. By kind, because the two stems are measured side by side. A
   * member left out is the assembly's loudness target, or a peak 0.5 dB under its limit; both are `-inf` for silence.
   */
  readonly levels?: Readonly<Partial<Record<MeasurementKind, readonly MeasuredLevel[]>>>;
  /** Edits the right answer. For a text that is no JSON, let `on.probe` return the `stdout`. */
  readonly editProbe?: (answer: ProbeAnswer, kind: 'probe' | 'thumbnail probe') => void;
}

export interface FakeFfmpeg {
  readonly run: RunTool;
  /** Every call, in order. */
  readonly calls: readonly FfmpegCall[];
  readonly callsOf: (kind: FfmpegCallKind) => readonly FfmpegCall[];
}

const RATE = 48_000;
// The negative errno as the unsigned 32-bit number Windows hands to Node.
const INVALID_ARGUMENT = 4294967274;
const NO_SUCH_FILE = 4294967294;

const isMeasurement = (kind: FfmpegCallKind): kind is MeasurementKind => kind.endsWith('measurement') || kind === 'verify';

function valuesOf(args: readonly string[], option: string): readonly string[] {
  return args.flatMap((arg, i) => (arg === option ? [args[i + 1] ?? ''] : []));
}

/** The single filters of all chains on the command line. */
function filtersOf(args: readonly string[]): readonly string[] {
  return ['-af', '-filter:a', '-filter_complex'].flatMap((option) => valuesOf(args, option)).flatMap((chain) => chain.split(','));
}

/** Throws for a call that plan sections 3.7 and 3.8, and section 3.8 of phase 22, do not have. */
function kindOf(job: ToolJob): FfmpegCallKind {
  const { args } = job;
  const isImage = args.some((arg) => arg.endsWith('.jpg'));
  if (/^ffprobe(\.exe)?$/i.test(path.basename(job.exe))) return isImage ? 'thumbnail probe' : 'probe';
  if (args.includes('-version')) return 'version';
  if (args.includes('-/filter_complex')) return isImage ? 'thumbnail' : 'render';
  const filters = filtersOf(args);
  if (filters.some((filter) => filter.includes('stats_file='))) {
    if (filters.includes('aresample=192000')) return 'verify';
    const input = path.basename(valuesOf(args, '-i')[0] ?? '');
    if (input === 'plugin.f32') return 'plugin measurement';
    return input.endsWith('.wav') ? 'voice measurement' : 'mix measurement';
  }
  if (filters.some((filter) => filter.startsWith('alimiter='))) return 'limit';
  if (valuesOf(args, '-c:a').includes('aac')) return 'encode';
  if (filters.includes('aresample=48000')) return 'resample';
  if (valuesOf(args, '-f').at(-1) === 'null') return isImage ? 'thumbnail decode' : 'full decode';
  throw new Error(`fakeFfmpeg: not a call of the renderer: ${args.join(' ')}`);
}

/** The assembly file, or null for one that is missing or that the renderer would refuse. */
function assemblyAt(file: string): Assembly | null {
  try {
    const value = JSON.parse(fs.readFileSync(file, 'utf8')) as { readonly schemaVersion?: unknown } | null;
    return value?.schemaVersion === 1 ? value as Assembly : null;
  } catch {
    return null;
  }
}

const seconds = (value: number): string => value.toFixed(6);

function probeAnswer({ format, totalFrames, audio, chapters }: Assembly): ProbeAnswer {
  const hevc = format.videoCodec === 'hevc';
  const frameRate = `${String(format.frameRate)}/1`;
  const videoSeconds = totalFrames / format.frameRate;
  const audioSeconds = audio.totalSamples / format.audioRate;
  return {
    streams: [
      {
        index: 0, codec_name: format.videoCodec, codec_type: 'video', codec_tag_string: hevc ? 'hvc1' : 'avc1',
        width: format.width, height: format.height, pix_fmt: 'yuv420p', color_range: 'tv', color_space: 'bt709',
        color_transfer: 'bt709', color_primaries: 'bt709', r_frame_rate: frameRate, avg_frame_rate: frameRate,
        start_time: '0.000000', duration: seconds(videoSeconds), nb_frames: String(totalFrames),
      },
      {
        index: 1, codec_name: 'aac', codec_type: 'audio', codec_tag_string: 'mp4a', sample_rate: String(format.audioRate),
        channels: 2, channel_layout: 'stereo', r_frame_rate: '0/0', avg_frame_rate: '0/0', start_time: '0.000000',
        duration: seconds(audioSeconds),
      },
      // The chapters are also a QuickTime text track.
      {
        index: 2, codec_name: 'bin_data', codec_type: 'data', codec_tag_string: 'text', r_frame_rate: '0/0',
        avg_frame_rate: '0/0', start_time: '0.000000', duration: seconds(audioSeconds),
      },
    ],
    chapters: chapters.map(({ title, startMs, endMs }, id) => ({
      id, time_base: '1/48000', start: startMs * 48, start_time: seconds(startMs / 1000), end: endMs * 48,
      end_time: seconds(endMs / 1000), tags: { title },
    })),
    format: {
      filename: 'video.mp4', nb_streams: 3, format_name: 'mov,mp4,m4a,3gp,3g2,mj2', start_time: '0.000000',
      duration: seconds(Math.max(videoSeconds, audioSeconds)),
    },
  };
}

/** The file holds its size, so that no assembly is needed. */
function thumbnailText(graph: string, hash: string): string {
  const [, width, height] = /\bpad=(\d+):(\d+):/.exec(graph) ?? [];
  if (width === undefined || height === undefined) throw new Error('fakeFfmpeg: the graph of the thumbnail has no pad filter');
  return `fake thumbnail ${width}x${height} ${hash}`;
}

function thumbnailAnswer(text: string): ProbeAnswer {
  const [, width, height] = /^fake thumbnail (\d+)x(\d+) /.exec(text) ?? [];
  if (width === undefined || height === undefined) throw new Error('fakeFfmpeg: not a thumbnail that this fake wrote');
  return {
    streams: [{
      index: 0, codec_name: 'mjpeg', codec_type: 'video', codec_tag_string: '[0][0][0][0]', width: Number(width),
      height: Number(height), pix_fmt: 'yuvj420p', color_range: 'pc', color_space: 'bt470bg', r_frame_rate: '25/1',
      avg_frame_rate: '25/1', start_time: '0.000000', duration: '0.040000',
    }],
    chapters: [],
    format: { filename: 'thumbnail.jpg', nb_streams: 1, format_name: 'image2', start_time: '0.000000', duration: '0.040000' },
  };
}

/** FFmpeg would take such a render, but its file would have an edit list, or sound that is early or too long. */
function requireNoEditListArguments(args: readonly string[]): void {
  const has: readonly (readonly [string, boolean])[] = [
    ['-bsf:a setts', valuesOf(args, '-bsf:a').some((filter) => filter.startsWith('setts='))],
    ['-use_editlist 0', valuesOf(args, '-use_editlist').at(-1) === '0'],
    ['-movflags negative_cts_offsets', valuesOf(args, '-movflags').some((flags) => flags.includes('+negative_cts_offsets'))],
  ];
  const missing = has.filter(([, given]) => !given).map(([name]) => name);
  if (missing.length > 0) throw new Error(`fakeFfmpeg: a render without an edit list needs ${missing.join(', ')}`);
}

/** An MP4 box: its size, its name, its content. */
function box(name: string, ...content: readonly (string | Uint8Array)[]): Uint8Array {
  const body = Buffer.concat(content.map((part) => Buffer.from(part)));
  const size = Buffer.alloc(4);
  size.writeUInt32BE(8 + body.length);
  return Buffer.concat([size, Buffer.from(name, 'latin1'), body]);
}

/** A picture and a sound track without `edts`, and the index before the media data. */
const mp4WithoutEditList = (media: string): Uint8Array => Buffer.concat([
  box('ftyp', 'isom'), box('moov', box('trak', box('mdia')), box('trak', box('mdia'))), box('mdat', media)]);

/** The `stats_file` as `loudnorm` writes it: numbers as text, lines that end with CR LF. */
function statsText(lufs: number | null, peakDb: number | null): string {
  const text = (value: number | null): string => (value === null ? '-inf' : value.toFixed(2));
  const members: readonly (readonly [string, string])[] = [
    ['input_i', text(lufs)], ['input_tp', text(peakDb)], ['input_lra', '0.00'],
    ['input_thresh', lufs === null ? '-70.00' : (lufs - 10).toFixed(2)],
    ['output_i', text(lufs)], ['output_tp', text(peakDb)], ['output_lra', '0.00'],
    ['output_thresh', lufs === null ? '-70.00' : (lufs - 10).toFixed(2)],
    ['normalization_type', 'linear'], ['target_offset', lufs === null ? 'inf' : (-24 - lufs).toFixed(2)],
  ];
  return `{\r\n${members.map(([name, value]) => `\t"${name}" : "${value}"`).join(',\r\n')}\r\n}\r\n`;
}

/** Raw 48 kHz samples: every output sample is the source sample at its place. */
async function resampled(file: string, askedChannels: string | undefined): Promise<Uint8Array> {
  const read = await readWav(file);
  if (!read.ok) throw new Error(`fakeFfmpeg: ${read.reason}`);
  const { samples, channels, frames, sampleRate } = read.wav;
  const outChannels = askedChannels === undefined ? channels : Number(askedChannels);
  const out = new Float32Array(Math.round((frames * RATE) / sampleRate) * outChannels);
  for (let i = 0; i < out.length; i += 1) {
    const frame = Math.min(frames - 1, Math.floor((Math.floor(i / outChannels) * sampleRate) / RATE));
    out[i] = samples[frame * channels + ((i % outChannels) % channels)] ?? 0;
  }
  return new Uint8Array(out.buffer);
}

export function fakeFfmpeg(options: FakeFfmpegOptions = {}): FakeFfmpeg {
  const calls: FfmpegCall[] = [];
  const callsOf = (kind: FfmpegCallKind): readonly FfmpegCall[] => calls.filter((call) => call.kind === kind);
  const measured = new Map<MeasurementKind, number>();
  /** The assembly whose voice was measured last, by project folder: one folder can hold the export's and the preview's. */
  const rendering = new Map<string, string>();

  const assemblyOf = (cwd: string): Assembly => {
    const render = path.resolve(cwd, '..');
    // The first one exists only while an export with a preset runs, which has the voice of the default export.
    const files = ['../publish/.work/assembly.json', rendering.get(render) ?? [], 'assembly.json', 'preview-assembly.json'].flat();
    for (const file of files) {
      const assembly = assemblyAt(path.join(render, file));
      if (assembly !== null) return assembly;
    }
    throw new Error(`fakeFfmpeg: no readable assembly in ${render}`);
  };

  const noteVoice = (cwd: string, voice: string): void => {
    const render = path.resolve(cwd, '..');
    for (const file of ['assembly.json', 'preview-assembly.json']) {
      const assembly = assemblyAt(path.join(render, file));
      if (assembly !== null && path.resolve(render, '..', assembly.audio.voice.file) === voice) rendering.set(render, file);
    }
  };

  const nextLevel = (kind: MeasurementKind, cwd: string): string => {
    const script = options.levels?.[kind] ?? [];
    const index = measured.get(kind) ?? 0;
    measured.set(kind, index + 1);
    const { settings } = assemblyOf(cwd);
    const { lufs = settings.targetLufs, peakDb } = script[Math.min(index, script.length - 1)] ?? {};
    return statsText(lufs, peakDb === undefined ? (lufs === null ? null : settings.truePeakDbtp - 0.5) : peakDb);
  };

  /** What the call does and how it ends when nothing is scripted. */
  const perform = async ({ kind, args, cwd, onFrame }: FfmpegCall): Promise<Partial<ToolEnd>> => {
    const at = (file: string): string => path.resolve(cwd, file);
    const last = args.at(-1) ?? '';
    if (kind === 'version') return { stdout: 'ffmpeg version 9.1-fake Copyright (c) 2000-2026 the FFmpeg developers\r\n' };
    if (kind === 'probe' || kind === 'thumbnail probe') {
      if (!fs.existsSync(at(last))) return { exitCode: 1, stdout: '{\r\n\r\n}\r\n', stderrTail: `${last}: No such file or directory\r\n` };
      const answer = kind === 'probe' ? probeAnswer(assemblyOf(cwd)) : thumbnailAnswer(fs.readFileSync(at(last), 'utf8'));
      options.editProbe?.(answer, kind);
      return { stdout: JSON.stringify(answer, null, 4) };
    }

    // The texts of a render: the graph, and the ASS file that only the graph names.
    const graphs = valuesOf(args, '-/filter_complex');
    const texts = graphs.flatMap((file) => [file,
      ...(fs.existsSync(at(file)) ? [...fs.readFileSync(at(file), 'utf8').matchAll(/\bass=filename=([^:,;[\]]+)/g)] : [])
        .map((match) => match[1] ?? '')]);
    const inputs = [...valuesOf(args, '-i'), ...texts];
    const missing = inputs.find((file) => !fs.existsSync(at(file)));
    if (missing !== undefined) {
      return { exitCode: NO_SUCH_FILE, stderrTail: `Error opening input file ${missing}.\r\n`
        + 'Error opening input files: No such file or directory\r\n' };
    }
    const input = at(inputs[0] ?? '');

    if (isMeasurement(kind)) {
      const filter = filtersOf(args).find((f) => f.includes('stats_file=')) ?? '';
      if (!filter.includes('print_format=json')) {
        return { exitCode: INVALID_ARGUMENT, stderrTail: 'stats_file requested but print_format not specified\r\n'
          + 'Error opening output files: Invalid argument\r\n' };
      }
      if (kind === 'voice measurement') noteVoice(cwd, input);
      fs.writeFileSync(at(/stats_file=([^:]+)/.exec(filter)?.[1] ?? ''), nextLevel(kind, cwd));
      return {};
    }
    /** Stands for the arguments, the texts and the inputs. */
    const contentHash = (): string =>
      sha256Hex(JSON.stringify([args, inputs.map((file) => sha256Hex(fs.readFileSync(at(file))))]));
    if (kind === 'thumbnail' || kind === 'thumbnail decode') {
      onFrame?.(1);
      if (kind === 'thumbnail') {
        fs.writeFileSync(at(last), thumbnailText(fs.readFileSync(at(graphs[0] ?? ''), 'utf8'), contentHash()));
      }
      return { lastFrame: 1 };
    }
    if (kind === 'render' || kind === 'full decode') {
      const { totalFrames, format } = assemblyOf(cwd);
      const noEditList = kind === 'render' && format.editList === false;
      if (noEditList) requireNoEditListArguments(args);
      onFrame?.(Math.floor(totalFrames / 2));
      onFrame?.(totalFrames);
      if (kind === 'render') {
        const video = `fake video ${contentHash()}`;
        fs.writeFileSync(at(last), noEditList ? mp4WithoutEditList(video) : video);
      }
      return { lastFrame: totalFrames };
    }
    if (kind === 'limit') fs.copyFileSync(input, at(last));
    else if (kind === 'encode') fs.writeFileSync(at(last), `fake audio ${sha256Hex(fs.readFileSync(input))}`);
    else fs.writeFileSync(at(last), await resampled(input, valuesOf(args.slice(args.indexOf('-i')), '-ac')[0]));
    return {};
  };

  return {
    calls,
    callsOf,
    run: async (job) => {
      const call: FfmpegCall = { ...job, kind: kindOf(job) };
      calls.push(call);
      const stopped = (): boolean => job.signal.aborted;
      const scripted = stopped() ? undefined : await options.on?.[call.kind]?.(call);
      const change: Partial<ToolEnd> = scripted ?? (stopped() ? { ended: 'stopped' } : {});
      const succeeds = (change.ended ?? 'exit') === 'exit' && (change.exitCode ?? 0) === 0;
      const end = succeeds ? { exitCode: 0, ...await perform(call) } : { exitCode: null };
      return { ended: 'exit', stdout: '', stderrTail: '', lastFrame: null, ...end, ...change };
    },
  };
}
