// Arithmetic over samples, no file and no process (specs/krate-demo-phase15/plan.md section 3.8; FR-042 to FR-048): the
// plugin parts, the speech intervals, the gain curve and the two stems. Blocks are 48 kHz, 2 channels, interleaved.

import { AUDIO_RATE, JOIN_FADE_MS, RAMP_DOWN_MS, RAMP_UP_MS, SHORT_PAUSE_MS } from './constants.ts';
import type { AssemblyInput, CurvePoint, PluginPart } from './index.ts';

/** `toSample` is not included. */
export interface Interval { readonly fromSample: number; readonly toSample: number }
/** Null: the stem is silent and gets no gain. */
export interface StemGains { readonly voiceDb: number | null; readonly pluginDb: number | null }
/** The decoded file at 48 kHz, interleaved. */
export type SampleSource = (file: string) => { readonly samples: Float32Array; readonly channels: number };

const CHANNELS = 2;

/** The sample of the mix at an absolute time. Lengths are differences of two of these, so no rounding adds up. */
const sampleAt = (ms: number): number => Math.round((ms * AUDIO_RATE) / 1000);
const linear = (db: number): number => 10 ** (db / 20);

/** One part for each stretch of content between two holds. */
export function layPluginParts(input: AssemblyInput): readonly PluginPart[] {
  const parts: PluginPart[] = [];
  for (const item of input.fit.items) {
    if (item.kind === 'gap') continue;
    const recording = input.recordings.get(item.segmentId);
    if (recording === undefined) throw new Error(`no recording for segment ${item.segmentId}`);
    const { audio, sampleRate, channels, content } = recording;
    const sourceAt = (contentMs: number): number => content.startSample + Math.round((contentMs * sampleRate) / 1000);
    // Added up in the order of `layOut` (src/narration/fit.ts), so the last part ends exactly where the next segment
    // starts, or at the end of the timeline.
    const mixAt = (contentMs: number, holdsBefore: number): number => sampleAt(input.settings.openingTitleMs
      + item.holds.slice(0, holdsBefore).reduce((ms, h) => ms + h.holdMs, item.startMs + contentMs));

    let fromMs = 0;
    for (const [i, toMs] of [...item.holds.map((h) => h.atContentMs), item.contentMs].entries()) {
      const atSample = mixAt(fromMs, i);
      const samples = mixAt(toMs, i) - atSample;
      if (samples > 0) { // a hold at the start or at the end of the content leaves nothing on one side
        parts.push({ file: audio.path, sourceRate: sampleRate, channels, fromSample: sourceAt(fromMs),
          toSample: sourceAt(toMs), atSample, samples });
      }
      fromMs = toMs;
    }
  }
  return parts;
}

/** Where a voice speaks, in samples of the mix; an estimate gives no interval (FR-044). */
export function voiceIntervals(input: AssemblyInput): readonly Interval[] {
  const { openingTitleMs } = input.settings;
  return input.fit.items.flatMap((item) => (item.kind === 'segment' && item.narration.source === 'voice'
    ? [{ fromSample: sampleAt(openingTitleMs + item.narration.startMs),
      toSample: sampleAt(openingTitleMs + item.narration.endMs) }]
    : []));
}

/**
 * The lowering of the plugin stem: `-loweringDb` from the first to the last sample of a voice, and a ramp outside it on
 * both sides (FR-044). Voices with a short pause between them count as one (FR-045). A ramp that passes an end of the
 * video is cut there, with its value there.
 */
export function gainCurve(voices: readonly Interval[], loweringDb: number,
  totalSamples: number): readonly CurvePoint[] {
  const joined: Interval[] = [];
  for (const { fromSample, toSample } of voices) {
    const last = joined.at(-1);
    if (last !== undefined && fromSample - last.toSample < sampleAt(SHORT_PAUSE_MS)) {
      joined[joined.length - 1] = { fromSample: last.fromSample, toSample };
    } else {
      joined.push({ fromSample, toSample });
    }
  }

  const down = sampleAt(RAMP_DOWN_MS);
  const up = sampleAt(RAMP_UP_MS);
  /** From fully lowered at 0 to full level at 1. Never -0, which JSON does not keep. */
  const dbAt = (raised: number): number => loweringDb * raised - loweringDb;
  return joined.flatMap(({ fromSample, toSample }) => {
    const lastSample = toSample - 1;
    const startsAt = Math.max(0, fromSample - down);
    const endsAt = Math.min(totalSamples, lastSample + up);
    return [
      ...(startsAt < fromSample ? [{ atSample: startsAt, db: dbAt((fromSample - startsAt) / down) }] : []),
      { atSample: fromSample, db: dbAt(0) },
      { atSample: lastSample, db: dbAt(0) },
      { atSample: endsAt, db: dbAt((endsAt - lastSample) / up) },
    ];
  });
}

/** The value between two neighbouring points; before the first and after the last one it stays the same. */
function dbBetween(before: CurvePoint | undefined, after: CurvePoint | undefined, sample: number): number {
  if (before === undefined || after === undefined) return (before ?? after)?.db ?? 0;
  return before.db + ((after.db - before.db) * (sample - before.atSample)) / (after.atSample - before.atSample);
}

/** The index of the first point after `sample`; the number of points when there is none. */
function pointAfter(curve: readonly CurvePoint[], sample: number): number {
  const index = curve.findIndex((p) => p.atSample > sample);
  return index === -1 ? curve.length : index;
}

/** The linear factor. */
export function curveGainAt(curve: readonly CurvePoint[], sample: number): number {
  const next = pointAfter(curve, sample);
  return linear(dbBetween(curve[next - 1], curve[next], sample));
}

/** The plugin stem from sample `from` on, faded at the ends of every part and not lowered. */
export function pluginBlock(parts: readonly PluginPart[], source: SampleSource, from: number,
  frames: number): Float32Array {
  const block = new Float32Array(frames * CHANNELS);
  const fade = sampleAt(JOIN_FADE_MS);
  for (const part of parts) {
    const first = Math.max(from, part.atSample);
    const end = Math.min(from + frames, part.atSample + part.samples);
    if (first >= end) continue;

    const { samples, channels } = source(part.file);
    const converted = (sourceSample: number): number => Math.round((sourceSample * AUDIO_RATE) / part.sourceRate);
    const contentStart = converted(part.fromSample);
    const contentLength = converted(part.toSample) - contentStart;
    const right = channels === 1 ? 0 : 1;
    // Rounding may ask for one sample after the content; it stays 0.
    for (let at = first; at < Math.min(end, part.atSample + contentLength); at++) {
      const n = at - part.atSample;
      const gain = Math.min(1, n / fade, (part.samples - 1 - n) / fade);
      const read = (contentStart + n) * channels;
      const write = (at - from) * CHANNELS;
      block[write] = (samples[read] ?? 0) * gain;
      block[write + 1] = (samples[read + right] ?? 0) * gain;
    }
  }
  return block;
}

/** `voice * gain + plugin * gain * curve`; `voice` is null where the track has none. */
export function mixBlock(voice: Float32Array | null, plugin: Float32Array, gains: StemGains,
  curve: readonly CurvePoint[], from: number): Float32Array {
  const voiceGain = linear(gains.voiceDb ?? 0);
  const pluginGain = linear(gains.pluginDb ?? 0);
  const block = new Float32Array(plugin.length);
  let next = pointAfter(curve, from);
  for (let i = 0; i < block.length; i += CHANNELS) {
    const sample = from + i / CHANNELS;
    while ((curve[next]?.atSample ?? Infinity) <= sample) next++;
    const lowered = pluginGain * linear(dbBetween(curve[next - 1], curve[next], sample));
    for (let c = i; c < i + CHANNELS; c++) {
      block[c] = (voice?.[c] ?? 0) * voiceGain + (plugin[c] ?? 0) * lowered;
    }
  }
  return block;
}
