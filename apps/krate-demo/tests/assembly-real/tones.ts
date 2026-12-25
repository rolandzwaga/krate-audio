// The projects of levels.test.ts, texts.test.ts and repeat.test.ts (specs/krate-demo-phase15/tasks.md T035): generated
// recordings with a tone as plugin audio, a narration track that is a tone wherever a voice speaks, and a fit made
// without importer or command. Also what those three files read with FFmpeg's own tools.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { afterAll } from 'vitest';

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { RenderFs } from '../../src/assembly/deps.ts';
import type { Assembly, AssemblyInput, NamedFile, RenderResult, SegmentRecording } from '../../src/assembly/index.ts';
import { assemblyText } from '../../src/assembly/schemas.ts';
import { encoderArgs } from '../../src/capture/ffmpeg-recorder.ts';
import { productionSeams } from '../../src/capture/seams.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { silence, sine, writeFloatWav } from '../helpers/capture-wav.ts';
import type { ChannelGenerator } from '../helpers/capture-wav.ts';
import { inputFromParts } from '../helpers/random-fit.ts';
import type { FitInputOptions, InputPart } from '../helpers/random-fit.ts';
import { LATENCIES_MS, writeRecording } from './media.ts';
import type { RealTools, RecordingSpec } from './media.ts';

export const PLUGIN_HZ = 1000;
const VOICE_HZ = 440;

/** A folder for all cases of one test file, made at its first use and removed after the last case. */
export function sharedDir(): () => string {
  let dir: string | undefined;
  afterAll(() => {
    if (dir !== undefined) fs.rmSync(dir, { recursive: true, force: true });
  });
  return () => (dir ??= fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p15-real-'))));
}

/** One segment without holds. */
export interface TonePart
  extends Pick<InputPart, 'title' | 'text' | 'gapMs' | 'voiceMs'>, Pick<RecordingSpec, 'contentMs' | 'clicks'> {}

export interface ToneProjectSpec extends Pick<RecordingSpec, 'videoSize' | 'frameRate'> {
  /** Default: the title `inputFromParts` gives. */
  readonly title?: string;
  /** Default 0. */
  readonly leadInMs?: number;
  readonly parts: readonly TonePart[];
  /** The RMS level of the plugin tone. Default -20. */
  readonly pluginDbfs?: number;
  /** Whether the recordings lose their moving curves, so that only the frame number moves. Default false. */
  readonly withoutCurves?: boolean;
}

export interface ToneProject {
  readonly dir: string;
  readonly input: (options?: FitInputOptions) => AssemblyInput;
}

/** Paints media.ts's own picture colour over the place of the moving curves, with the recorder's encoder. */
async function removeCurves(tools: RealTools, from: string, to: string): Promise<void> {
  await toolOutput(tools.ffmpeg, ['-nostdin', '-v', 'error', '-i', from, '-vf',
    'drawbox=x=iw*0.04:y=ih*0.66:w=iw*0.92:h=ih*0.3:color=0x343a44:t=fill', ...encoderArgs(to)]);
}

/**
 * Writes the recordings and the narration track into `dir`, which is made if it is missing. Two neighbours never have the
 * same latency.
 */
export async function writeToneProject(tools: RealTools, dir: string, spec: ToneProjectSpec): Promise<ToneProject> {
  const inProject = (relative: string): string => {
    const file = path.join(dir, relative);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    return file;
  };
  const named = (relative: string): NamedFile =>
    ({ path: relative, sha256: sha256Hex(fs.readFileSync(inProject(relative))) });

  fs.mkdirSync(dir, { recursive: true });
  const parts: InputPart[] = [];
  const recordings = new Map<string, SegmentRecording>();
  for (const [i, { contentMs, clicks = [], ...rest }] of spec.parts.entries()) {
    const made = await writeRecording(tools, dir, `take-${String(i + 1)}`, {
      contentMs, clicks, preRollOffsetMs: LATENCIES_MS[i % LATENCIES_MS.length] ?? LATENCIES_MS[0],
      tone: { frequencyHz: PLUGIN_HZ, rmsDbfs: spec.pluginDbfs ?? -20 },
      ...(spec.videoSize === undefined ? {} : { videoSize: spec.videoSize }),
      ...(spec.frameRate === undefined ? {} : { frameRate: spec.frameRate }),
    });
    const id = `segment-${String(i + 1)}`; // as `inputFromParts` names them
    const video = expectedPath('screen-recording', id);
    const audio = expectedPath('plugin-audio', id);
    if (spec.withoutCurves === true) {
      await removeCurves(tools, made.video, inProject(video));
      fs.rmSync(made.video);
    } else {
      fs.renameSync(made.video, inProject(video));
    }
    fs.renameSync(made.audio, inProject(audio));
    const { videoSize, frameRate, sampleRate, channels, content, preRollOffsetMs } = made;
    recordings.set(id, { video: named(video), audio: named(audio), videoSize, frameRate, sampleRate, channels, content,
      preRollOffsetMs });
    parts.push({ ...rest, contentSamples: content.endSample - content.startSample, sampleRate });
  }
  const withoutTrack = (options?: FitInputOptions): AssemblyInput => {
    const input = inputFromParts(parts, spec.leadInMs, options);
    return { ...input, recordings, demo: { ...input.demo, title: spec.title ?? input.demo.title } };
  };

  const { fit } = withoutTrack();
  const voices = fit.items.flatMap((item) => (item.kind === 'segment' && item.narration.source === 'voice'
    ? [{ from: item.narration.startMs * 48, to: item.narration.endMs * 48 }] : []));
  const tone = sine(-24, VOICE_HZ);
  const voice: ChannelGenerator = (n, rate) =>
    (voices.some(({ from, to }) => n >= from && n < to) ? tone : silence)(n, rate);
  const track = expectedPath('narration-track', undefined);
  writeFloatWav(inProject(track), { sampleRate: 48_000, frames: Math.round(fit.durationMs * 48), channels: [voice, voice] });
  const narrationTrack = named(track);

  return { dir, input: (options) => ({ ...withoutTrack(options), narrationTrack }) };
}

/** Project-relative. */
const assemblyPathOf = (name: string): string => `render/${name}.json`;

/** Renders `render/<name>.json` to `render/<output>.mp4` with the real tools. Never two at once: they share the work folder. */
export async function renderFile(tools: RealTools, { dir }: ToneProject, name: string, output: string,
  renderFs: RenderFs = nodeRenderFs): Promise<{ readonly result: RenderResult; /** Absolute. */ readonly file: string }> {
  const outputPath = `render/${output}.mp4`;
  const result = await createVideoCompositor({ fs: renderFs }).render({
    projectDir: dir, assemblyPath: assemblyPathOf(name), outputPath, tools, env: { ...process.env },
    signal: new AbortController().signal, onProgress: () => undefined,
  });
  return { result, file: path.join(dir, outputPath) };
}

export interface RenderedVideo {
  readonly assembly: Assembly;
  /** Absolute: what the renderer read. */
  readonly assemblyFile: string;
  readonly result: RenderResult;
  /** Absolute. */
  readonly file: string;
}

/** Builds the assembly, writes it to `render/<name>.json` and renders it to `render/<name>.mp4`. */
export async function renderVideo(tools: RealTools, project: ToneProject, name: string, options?: FitInputOptions,
  renderFs?: RenderFs): Promise<RenderedVideo> {
  const assembly = createVideoCompositor().build(project.input(options));
  const assemblyFile = path.join(project.dir, assemblyPathOf(name));
  fs.mkdirSync(path.dirname(assemblyFile), { recursive: true });
  fs.writeFileSync(assemblyFile, assemblyText(assembly));
  return { assembly, assemblyFile, ...await renderFile(tools, project, name, name, renderFs) };
}

// ---- FFmpeg's own readings ------------------------------------------------------------------------------------------

/** What the tool writes; an exit status other than 0 is an error. */
export async function toolOutput(exe: string, args: readonly string[]):
Promise<{ readonly stdout: string; readonly stderr: string }> {
  const { status, stdout, stderr, error } = await productionSeams.runTool(exe, args,
    { env: { ...process.env }, timeoutMs: 240_000 });
  if (status !== 0) throw new Error(`${path.basename(exe)} failed: ${error ?? stderr}`);
  return { stdout, stderr };
}

export interface Probed {
  readonly streams: readonly Readonly<Record<string, unknown>>[];
  readonly format: Readonly<Record<string, unknown>>;
  /** Times in seconds, as text. */
  readonly chapters: readonly { readonly start_time: string; readonly end_time: string;
    readonly tags?: { readonly title?: string } }[];
}

/** The container, its chapters and every stream, whose frames ffprobe counts by decoding them. */
export async function probeVideo(tools: RealTools, file: string): Promise<Probed> {
  const { stdout } = await toolOutput(tools.ffprobe, ['-v', 'error', '-count_frames', '-show_streams', '-show_format',
    '-show_chapters', '-of', 'json', file]);
  return JSON.parse(stdout) as Probed;
}

/**
 * Loudness and true peak of a file's audio by `loudnorm` in its default mode
 * (https://ffmpeg.org/ffmpeg-filters.html#loudnorm), so not in the linear form src/assembly/audio.ts measures with.
 */
export async function defaultLoudness(tools: RealTools, file: string):
Promise<{ readonly lufs: number; readonly truePeakDbtp: number }> {
  const { stderr } = await toolOutput(tools.ffmpeg, ['-hide_banner', '-nostdin', '-nostats', '-i', file, '-map', '0:a:0',
    '-af', 'loudnorm=print_format=json', '-f', 'null', '-']);
  const json = /\{[^{}]*"input_i"[^{}]*\}/.exec(stderr)?.[0];
  if (json === undefined) throw new Error(`loudnorm printed no measurement: ${stderr}`);
  const stats = JSON.parse(json) as Readonly<Record<string, string>>;
  // Audio under 3 s is measured in the linear mode all the same, and its peak is then no true peak.
  if (stats['normalization_type'] !== 'dynamic') throw new Error(`loudnorm did not use its default mode: ${json}`);
  return { lufs: Number(stats['input_i']), truePeakDbtp: Number(stats['input_tp']) };
}
