// The assembly from its input (specs/krate-demo-phase15/plan.md section 3.6; FR-019 to FR-023). Pure.

import {
  AUDIO_BIT_RATE, AUDIO_RATE, BACKGROUND, CRF, FONT, JOIN_FADE_MS, MAX_STEM_GAIN_DB, PREVIEW_FRAME_RATE, PREVIEW_SIZE,
} from './constants.ts';
import { cleanText, makeCues } from './cues.ts';
import type { Assembly, AssemblyAudio, AssemblyInput, Cue, Format, NamedFile, Piece } from './index.ts';
import { layoutOf } from './layout.ts';
import { gainCurve, layPluginParts, voiceIntervals } from './mix.ts';
import { assemblyText, readAssembly } from './schemas.ts';
import { layTexts } from './text.ts';
import { layChapters, layPieces } from './timeline.ts';

/** The closing lines are already clean (`effectiveSettings`). */
function withCleanTexts(input: AssemblyInput): AssemblyInput {
  const { demo } = input;
  return {
    ...input,
    demo: {
      ...demo,
      title: cleanText(demo.title),
      segments: demo.segments.map((s) => ({ ...s, title: cleanText(s.title) })),
      narration: demo.narration.map((n) => ({ ...n, text: cleanText(n.text) })),
    },
  };
}

function formatOf({ profile, publishing, settings: { output } }: AssemblyInput): Format {
  const fixed = {
    crf: CRF, audioCodec: 'aac', audioRate: AUDIO_RATE, audioBitRate: AUDIO_BIT_RATE,
    ...(publishing === undefined ? {} : { audioBitRate: publishing.audioBitRate, editList: false as const }),
  } as const;
  return profile === 'export'
    ? { ...output.size, frameRate: output.frameRate, videoCodec: output.codec, videoPreset: 'medium', ...fixed }
    : { ...PREVIEW_SIZE, frameRate: PREVIEW_FRAME_RATE, videoCodec: 'h264', videoPreset: 'veryfast', ...fixed };
}

/** For every narration, also one without a voice, and whether or not the subtitles are drawn (FR-015, FR-039). */
function layCues({ demo, fit, settings: { openingTitleMs } }: AssemblyInput, format: Format): readonly Cue[] {
  const limits = layoutOf(format).roles.subtitle;
  return fit.items.flatMap((item) => {
    if (item.kind === 'gap') return [];
    const { narrationSegmentId, startMs, endMs } = item.narration;
    const entry = demo.narration.find((n) => n.id === narrationSegmentId);
    if (entry === undefined) throw new Error(`no narration ${narrationSegmentId}`);
    return makeCues(entry.text, Math.round(openingTitleMs + startMs), Math.round(openingTitleMs + endMs), limits)
      .map((cue) => ({ narrationSegmentId, ...cue }));
  });
}

/** All from absolute times, so the preview and the export sound the same (PD19). */
function layAudio(input: AssemblyInput): AssemblyAudio {
  const { fit, narrationTrack, settings: { openingTitleMs, closingCardMs, loweringDb } } = input;
  const sampleAt = (ms: number): number => Math.round((ms * AUDIO_RATE) / 1000);
  const totalSamples = sampleAt(openingTitleMs + fit.durationMs + closingCardMs);
  return {
    totalSamples,
    voice: { file: narrationTrack.path, atSample: sampleAt(openingTitleMs) },
    plugin: layPluginParts(input),
    joinFadeMs: JOIN_FADE_MS,
    gainCurve: gainCurve(voiceIntervals(input), loweringDb, totalSamples),
    maxStemGainDb: MAX_STEM_GAIN_DB,
  };
}

/** The files the pieces and the audio read, sorted by code unit, so the order is the same on every machine. */
function namedFiles({ narrationTrack, recordings }: AssemblyInput, pieces: readonly Piece[],
  { voice, plugin }: AssemblyAudio): readonly NamedFile[] {
  const read = new Set([
    voice.file, ...plugin.map((part) => part.file), ...pieces.flatMap((p) => (p.kind === 'card' ? [] : [p.file])),
  ]);
  return [narrationTrack, ...[...recordings.values()].flatMap(({ video, audio }) => [video, audio])]
    .filter((file) => read.has(file.path))
    .sort((a, b) => (a.path < b.path ? -1 : 1));
}

/** Cleans every text first; a result that fails the schema is a defect and a plain `Error`. */
export function buildAssembly(input: AssemblyInput): Assembly {
  const clean = withCleanTexts(input);
  const format = formatOf(clean);
  const { pieces, totalFrames } = layPieces(clean, format);
  const cues = layCues(clean, format);
  const audio = layAudio(clean);
  const assembly: Assembly = {
    schemaVersion: 1, format, totalFrames, background: BACKGROUND, files: namedFiles(clean, pieces, audio), pieces,
    font: FONT, texts: layTexts(clean, format, cues), cues, chapters: layChapters(clean), audio, settings: clean.settings,
  };

  const read = readAssembly(assemblyText(assembly));
  if (read.kind !== 'readable') {
    throw new Error(`the built assembly fails its own schema: ${read.kind === 'unreadable' ? read.message : read.kind}`);
  }
  return assembly;
}
