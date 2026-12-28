// The finished audio stream (specs/krate-demo-phase15/plan.md section 3.8; DS11 to DS13, FR-046, FR-048 to FR-050):
// stems, measuring, limiting and encoding, before any picture is rendered. The raw files in the work folder are f32le,
// 48 kHz, 2 channels.

import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import { openWav, readWav } from '../capture/wav.ts';
import type { WavData } from '../capture/wav.ts';
import { AAC_PRIMING_SAMPLES, AUDIO_RATE, MAX_ENCODES, WORK_DIR } from './constants.ts';
import type { RenderContext } from './deps.ts';
import { AssemblyError } from './errors.ts';
import { requireSuccess } from './ffmpeg.ts';
import type { Assembly, AssemblyAudio, PluginPart, RenderResult } from './index.ts';
import { mixBlock, pluginBlock } from './mix.ts';
import type { SampleSource, StemGains } from './mix.ts';

export interface PreparedAudio extends Pick<RenderResult,
  'loudnessLufs' | 'truePeakDbtp' | 'gainsDb' | 'limiterDbtp' | 'encodes' | 'warnings'> {
  /** Relative to the work folder. */
  readonly file: string;
}

type Samples = ReturnType<SampleSource>;

const CHANNELS = 2;
/** The first limiter value is this far under the true-peak limit, because encoding raises peaks. */
const LIMITER_MARGIN_DB = 0.5;
/** A limited mix this close to the target is not corrected. */
const LOUDNESS_TOLERANCE_LU = 0.2;
const MAX_LOUDNESS_CORRECTIONS = 2;
/** FR-050: further from the target than this is a warning. */
const LOUDNESS_WARNING_LU = 1;

const START = ['-hide_banner', '-nostdin', '-y', '-v', 'error', '-progress', 'pipe:1'];
const RAW = ['-f', 'f32le', '-ar', String(AUDIO_RATE), '-ac', String(CHANNELS)];
/**
 * `loudnorm` only measures here. The constant `measured_*` values keep it in its linear mode, which is faster but reports
 * the sample peak as the true peak; at 192 kHz the two agree (PD7). It refuses `stats_file` without `print_format`.
 */
const LOUDNORM = 'loudnorm=I=-24:TP=-2:LRA=7:linear=true:measured_I=-24:measured_TP=-20:measured_LRA=1'
  + ':measured_thresh=-34:offset=0:print_format=json';
const FOR_TRUE_PEAK = 'aresample=192000,';

const inputOf = (format: readonly string[], file: string): readonly string[] =>
  ['-protocol_whitelist', 'file', ...format, '-i', file];
const rawInput = (file: string): readonly string[] => inputOf(RAW, file);
/** A WAV of the project, as a path from FFmpeg's working directory. */
const wavInput = (file: string, ctx: RenderContext): readonly string[] =>
  inputOf(['-f', 'wav'], path.relative(ctx.work, path.join(ctx.projectDir, file)).replaceAll('\\', '/'));

async function ffmpeg(what: string, args: readonly string[], ctx: RenderContext): Promise<void> {
  const { env, signal, tools, work } = ctx;
  requireSuccess(await ctx.run({ exe: tools.ffmpeg, args: [...START, ...args], cwd: work, env, signal }, ctx.clock), what);
}

/** `loudnorm`'s `stats_file`; null for its `-inf`. Anything else that is no number is `tool_failed`. */
export function readLoudness(statsText: string): { readonly lufs: number | null; readonly peakDb: number | null } {
  let stats: Readonly<Record<string, unknown>> | null;
  try {
    stats = JSON.parse(statsText) as typeof stats;
  } catch (error) {
    throw new AssemblyError('tool_failed', 'FFmpeg\'s loudness measurement is not JSON', { cause: error });
  }
  const read = (name: string): number | null => {
    const value = stats?.[name];
    if (value === '-inf') return null;
    if (typeof value !== 'string' || !/^-?\d+(\.\d+)?$/.test(value)) {
      const found = value === undefined ? 'missing' : JSON.stringify(value);
      throw new AssemblyError('tool_failed', `FFmpeg's loudness measurement has no number in ${name}: ${found}`);
    }
    return Number(value);
  };
  return { lufs: read('input_i'), peakDb: read('input_tp') };
}

/** `peakDb` is the true peak only when `before` is `FOR_TRUE_PEAK`. */
async function measure(name: string, what: string, input: readonly string[], ctx: RenderContext,
  before = ''): Promise<ReturnType<typeof readLoudness>> {
  const stats = `${name}.json`;
  await ffmpeg(`the loudness measurement of ${what}`,
    [...input, '-af', `${before}${LOUDNORM}:stats_file=${stats}`, '-f', 'null', '-'], ctx);
  let text: string;
  try {
    text = await fsp.readFile(path.join(ctx.work, stats), 'utf8');
  } catch (error) {
    throw new AssemblyError('tool_failed', `FFmpeg left no loudness measurement of ${what}`, { cause: error });
  }
  return readLoudness(text);
}

async function writeSamples(file: string, blocks: AsyncIterable<Float32Array>, ctx: RenderContext): Promise<void> {
  const target = path.join(ctx.work, file);
  const finish = async (write: Promise<void>): Promise<void> => {
    try {
      await write;
    } catch (error) {
      const reason = error instanceof Error ? error.message : String(error);
      throw new AssemblyError('write_failed', `${WORK_DIR}/${file} could not be written: ${reason}`, { cause: error });
    }
  };
  await finish(ctx.fs.writeFile(target, new Uint8Array(0)));
  for await (const block of blocks) await finish(ctx.fs.append(target, new Uint8Array(block.buffer)));
}

/** A WAV of the project must have the form the assembly states. */
function requireForm(file: string, wav: Pick<WavData, 'sampleRate' | 'channels'>, sampleRate: number, channels: number): void {
  if (wav.sampleRate === sampleRate && wav.channels === channels) return;
  throw new AssemblyError('input_changed', `${file} has ${String(wav.channels)} channels at ${String(wav.sampleRate)} Hz; `
    + `the assembly states ${String(channels)} at ${String(sampleRate)} Hz`);
}

async function readSamples(file: string, sampleRate: number, channels: number, ctx: RenderContext): Promise<Samples> {
  const read = await readWav(path.join(ctx.projectDir, file));
  if (!read.ok) throw new AssemblyError('input_changed', `${file} cannot be read: ${read.reason}`);
  requireForm(file, read.wav, sampleRate, channels);
  return read.wav;
}

/** A recording at 48 kHz, with its own channels. */
async function readRecording({ file, sourceRate, channels }: PluginPart, ctx: RenderContext): Promise<Samples> {
  if (sourceRate === AUDIO_RATE) return readSamples(file, sourceRate, channels, ctx);
  const converted = 'recording.f32'; // each converted recording replaces the one before it
  await ffmpeg(`the conversion of ${file} to ${String(AUDIO_RATE)} Hz`, [...wavInput(file, ctx),
    '-af', `aresample=${String(AUDIO_RATE)}`, '-f', 'f32le', '-ac', String(channels), converted], ctx);
  const bytes = await fsp.readFile(path.join(ctx.work, converted));
  return { samples: new Float32Array(new Uint8Array(bytes).buffer), channels }; // a copy, so the samples are aligned
}

/** The blocks of at most 1 s from sample `from` up to `end`. */
function* blocksOf(from: number, end: number): Generator<{ readonly from: number; readonly frames: number }> {
  for (let at = from; at < end; at += AUDIO_RATE) yield { from: at, frames: Math.min(AUDIO_RATE, end - at) };
}

/** A generator of its own, so that one recording is let go before the next one is read. */
async function* recordingBlocks(parts: readonly [PluginPart, ...PluginPart[]], from: number, end: number,
  ctx: RenderContext): AsyncGenerator<Float32Array> {
  const recording = await readRecording(parts[0], ctx);
  for (const block of blocksOf(from, end)) yield pluginBlock(parts, () => recording, block.from, block.frames);
}

/** The plugin stem, faded and not lowered. The parts are in time order, those of one recording side by side. */
async function* pluginStem({ plugin, totalSamples }: AssemblyAudio, ctx: RenderContext): AsyncGenerator<Float32Array> {
  let from = 0;
  for (const file of new Set(plugin.map((part) => part.file))) {
    const [first, ...rest] = plugin.filter((part) => part.file === file);
    if (first === undefined) continue;
    const last = rest.at(-1) ?? first;
    const end = last.atSample + last.samples;
    yield* recordingBlocks([first, ...rest], from, end, ctx);
    from = end;
  }
  for (const { frames } of blocksOf(from, totalSamples)) yield new Float32Array(frames * CHANNELS);
}

/** The voice in blocks: the track of the longest run is a file of almost 3 GB. */
async function* voiceBlocks({ voice, totalSamples }: AssemblyAudio, ctx: RenderContext): AsyncGenerator<Float32Array> {
  const { atSample, file } = voice;
  const unread = (reason: string): AssemblyError => new AssemblyError('input_changed', `${file} cannot be read: ${reason}`);
  const opened = await openWav(path.join(ctx.projectDir, file));
  if (!opened.ok) throw unread(opened.reason);
  const track = opened.wav;
  try {
    requireForm(file, track, AUDIO_RATE, CHANNELS);
    for (const { from, frames } of blocksOf(0, totalSamples)) {
      const samples = new Float32Array(frames * CHANNELS);
      const start = Math.max(0, from - atSample);
      const end = Math.min(track.frames, from + frames - atSample);
      if (end > start) {
        const spoken = await track.read(start, end - start).catch((error: unknown) => {
          throw unread(error instanceof Error ? error.message : String(error));
        });
        samples.set(spoken, Math.max(0, atSample - from) * CHANNELS);
      }
      yield samples;
    }
  } finally {
    await track.close();
  }
}

async function* mixedStems(audio: AssemblyAudio, gains: StemGains, ctx: RenderContext): AsyncGenerator<Float32Array> {
  const plugin = await fsp.open(path.join(ctx.work, 'plugin.f32'));
  try {
    let from = 0;
    for await (const voiceSamples of voiceBlocks(audio, ctx)) {
      const pluginSamples = new Float32Array(voiceSamples.length);
      await plugin.read(new Uint8Array(pluginSamples.buffer));
      yield mixBlock(voiceSamples, pluginSamples, gains, audio.gainCurve, from);
      from += voiceSamples.length / CHANNELS;
    }
  } finally {
    await plugin.close();
  }
}

export async function prepareAudio(assembly: Assembly, ctx: RenderContext): Promise<PreparedAudio> {
  const { audio, format, settings } = assembly;
  const { targetLufs, truePeakDbtp } = settings;
  const warnings: string[] = [];

  await writeSamples('plugin.f32', pluginStem(audio, ctx), ctx);
  const stems = [
    measure('plugin', 'the plugin audio', rawInput('plugin.f32'), ctx),
    measure('voice', 'the voice', wavInput(audio.voice.file, ctx), ctx),
  ] as const;
  await Promise.allSettled(stems); // after a failure too, no FFmpeg may be left that uses the work folder
  const [pluginLevel, voiceLevel] = await Promise.all(stems);

  const stemGain = (what: string, measured: number | null, levelDb: number): number | null => {
    if (measured === null) return null;
    const needed = targetLufs + levelDb - measured;
    if (needed < audio.maxStemGainDb) return needed;
    warnings.push(`${what} is very quiet: it needs a gain of ${needed.toFixed(1)} dB and gets `
      + `${String(audio.maxStemGainDb)} dB, the most that is allowed`);
    return audio.maxStemGainDb;
  };
  const gains: StemGains = {
    voiceDb: stemGain('the voice', voiceLevel.lufs, settings.voiceLevelDb),
    pluginDb: stemGain('the plugin audio', pluginLevel.lufs, settings.pluginLevelDb),
  };

  await writeSamples('mix.f32', mixedStems(audio, gains, ctx), ctx);
  const mixLevel = await measure('mix', 'the mix', rawInput('mix.f32'), ctx);
  let mixDb = mixLevel.lufs === null ? null : targetLufs - mixLevel.lufs;
  let limiterDbtp = truePeakDbtp - LIMITER_MARGIN_DB;
  /** At 192 kHz, so that the limiter sees the peaks between the samples. */
  const limit = (): Promise<void> => ffmpeg('the limiter', [...rawInput('mix.f32'), '-af',
    `volume=${(mixDb ?? 0).toFixed(4)}dB,aresample=192000,`
      + `alimiter=limit=${(10 ** (limiterDbtp / 20)).toFixed(6)}:level=0:latency=1,aresample=${String(AUDIO_RATE)}`,
    ...RAW, 'limited.f32'], ctx);

  await limit();
  for (let i = 0; mixDb !== null && i < MAX_LOUDNESS_CORRECTIONS; i += 1) {
    const { lufs } = await measure('limited', 'the limited mix', rawInput('limited.f32'), ctx);
    if (lufs === null || Math.abs(targetLufs - lufs) <= LOUDNESS_TOLERANCE_LU) break;
    mixDb += targetLufs - lufs;
    await limit();
  }

  const file = 'audio.m4a';
  // Without an edit list the encoder's priming is heard. It takes the place of as many samples, so the sound stays in time.
  const withoutPriming = format.editList === false
    ? ['-af', `atrim=start_sample=${String(AAC_PRIMING_SAMPLES)},asetpts=N/SR/TB`] : [];
  for (let encodes = 1; ; encodes += 1) {
    await ffmpeg('the audio encoder', [...rawInput('limited.f32'), ...withoutPriming, '-c:a', format.audioCodec,
      '-b:a', String(format.audioBitRate), file], ctx);
    const { lufs, peakDb } = await measure('encoded', 'the encoded audio', inputOf(['-f', 'mov'], file), ctx,
      FOR_TRUE_PEAK);
    if (peakDb === null || peakDb <= truePeakDbtp) {
      const silent = gains.voiceDb === null && gains.pluginDb === null;
      if (!silent && (lufs === null || Math.abs(lufs - targetLufs) > LOUDNESS_WARNING_LU)) {
        warnings.push(`the loudness is ${lufs === null ? 'too low to measure' : `${String(lufs)} LUFS`}; `
          + `the target is ${String(targetLufs)} LUFS`);
      }
      return {
        file, loudnessLufs: lufs, truePeakDbtp: peakDb, limiterDbtp, encodes, warnings,
        gainsDb: { voice: gains.voiceDb, plugin: gains.pluginDb, mix: mixDb },
      };
    }
    if (encodes === MAX_ENCODES) {
      throw new AssemblyError('peak_over_limit', `the true peak is still ${String(peakDb)} dBTP after `
        + `${String(encodes)} encodes; the limit is ${String(truePeakDbtp)} dBTP`);
    }
    limiterDbtp -= peakDb - truePeakDbtp;
    await limit();
  }
}
