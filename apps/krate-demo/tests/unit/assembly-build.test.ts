// The whole assembly from its input (specs/krate-demo-phase15/plan.md sections 3.6 and 7.2; spec FR-014, FR-015, FR-020,
// FR-022, FR-066, FR-068, the pure half of SC-003, and the whole-build parts of SC-009 to SC-012 and SC-021; tasks.md
// T030). The parts have their own tests; the two-process half of SC-003 is in assembly-same-bytes.test.ts.

import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { buildAssembly } from '../../src/assembly/build.ts';
import { effectiveSettings } from '../../src/assembly/configuration.ts';
import { srtText } from '../../src/assembly/cues.ts';
import { AssemblyError } from '../../src/assembly/errors.ts';
import type { Assembly, AssemblyInput, EffectiveSettings, SegmentRecording } from '../../src/assembly/index.ts';
import { assemblyText, readAssembly } from '../../src/assembly/schemas.ts';
import { assText, chaptersText } from '../../src/assembly/text.ts';
import { previewPlacement } from '../../src/assembly/timeline.ts';
import { fixedAssemblyInput, inputFromParts, randomAssemblyInput } from '../helpers/random-fit.ts';

const SEEDS = Array.from({ length: 200 }, (_, i) => i + 1);
const PROFILES = ['export', 'preview'] as const;

const textOf = (input: AssemblyInput): string => assemblyText(buildAssembly(input));
const withSettings = (input: AssemblyInput, change: Partial<EffectiveSettings>): AssemblyInput =>
  ({ ...input, settings: { ...input.settings, ...change } });
const asPreview = (input: AssemblyInput): AssemblyInput => ({
  ...input, profile: 'preview', narrationTrack: { path: 'render/preview-narration.wav', sha256: 'e'.repeat(64) },
});

function withRecording(input: AssemblyInput, segmentId: string,
  change: (recording: SegmentRecording) => Partial<SegmentRecording>): AssemblyInput {
  const recording = input.recordings.get(segmentId);
  if (recording === undefined) throw new Error(`no recording of ${segmentId}`);
  return { ...input, recordings: new Map([...input.recordings, [segmentId, { ...recording, ...change(recording) }]]) };
}

const errorOf = (input: AssemblyInput): unknown => {
  try {
    buildAssembly(input);
  } catch (error) {
    return error;
  }
  throw new Error('buildAssembly accepted the input');
};

/** Every file a piece, the voice or a plugin part reads. */
const filesRead = ({ pieces, audio }: Assembly): ReadonlySet<string> => new Set([
  ...pieces.flatMap((p) => (p.kind === 'card' ? [] : [p.file])), audio.voice.file, ...audio.plugin.map((p) => p.file),
]);

describe('SC-003: the text follows from the input alone', () => {
  it.each(PROFILES)('the same input gives the same text: %s', (profile) => {
    for (const seed of [1, 2, 3]) {
      const input = randomAssemblyInput(seed, { profile });
      const text = textOf(input);
      expect(textOf(randomAssemblyInput(seed, { profile }))).toBe(text);
      // The order in which the caller found the recordings does not matter.
      expect(textOf({ ...input, recordings: new Map([...input.recordings].reverse()) })).toBe(text);
    }
  });

  it('a change of one thing gives another text, each a different one', () => {
    const input = withSettings(fixedAssemblyInput(), { openingTitleMs: 3000 });
    const { demo, narrationTrack } = input;
    const titled = (id: string): AssemblyInput =>
      ({ ...input, demo: { ...demo, segments: demo.segments.map((s) => (s.id === id ? { ...s, title: 'Another' } : s)) } });
    const other = 'f'.repeat(64);
    const texts = [
      input,
      { ...input, demo: { ...demo, title: 'Another' } },
      titled('segment-1'),
      titled('segment-2'),
      withSettings(input, { loweringDb: 11 }),
      withSettings(input, { closingLines: ['Another'] }),
      withRecording(input, 'segment-1', ({ video }) => ({ video: { ...video, sha256: other } })),
      withRecording(input, 'segment-1', ({ audio }) => ({ audio: { ...audio, sha256: other } })),
      withRecording(input, 'segment-1', () => ({ preRollOffsetMs: -112.85 })),
      { ...input, narrationTrack: { ...narrationTrack, sha256: other } },
    ].map(textOf);
    expect(new Set(texts).size).toBe(texts.length);
  });

  it.each(PROFILES)('no absolute path, drive letter or ISO date: %s', (profile) => {
    for (const seed of [1, 2, 3]) {
      const input = randomAssemblyInput(seed, { profile });
      const text = textOf(input);
      expect(text).not.toMatch(/[A-Za-z]:[\\/]/);
      expect(text).not.toMatch(/\d{4}-\d{2}-\d{2}/);
      for (const file of filesRead(buildAssembly(input))) {
        expect(path.win32.isAbsolute(file), file).toBe(false);
        expect(path.posix.isAbsolute(file), file).toBe(false);
      }
    }
  });
});

/** What holds for every assembly. */
function check(input: AssemblyInput): Assembly {
  const assembly = buildAssembly(input);
  // The schema accepts it, and nothing is lost on the way through the file.
  expect(readAssembly(assemblyText(assembly))).toEqual({ kind: 'readable', assembly });

  const { format, pieces, totalFrames, audio } = assembly;
  expect(pieces.reduce((sum, p) => sum + p.frames, 0)).toBe(totalFrames);

  const { openingTitleMs, closingCardMs } = input.settings;
  expect(Math.abs(audio.totalSamples - (openingTitleMs + input.fit.durationMs + closingCardMs) * 48)).toBeLessThanOrEqual(0.51);
  for (const { atSample, samples } of audio.plugin) expect(atSample + samples).toBeLessThanOrEqual(audio.totalSamples);
  expect(audio.voice.atSample).toBe(openingTitleMs * 48);
  expect(audio.voice.atSample + Math.round(input.fit.durationMs * 48)).toBeLessThanOrEqual(audio.totalSamples);
  expect(audio.gainCurve.at(-1)?.atSample ?? 0).toBeLessThanOrEqual(audio.totalSamples);

  // The bands: a twelfth of the canvas at its top and at its bottom.
  const band = format.height / 12;
  for (const piece of pieces) {
    if (piece.kind === 'card') continue;
    expect(piece.placement.y).toBeGreaterThanOrEqual(band);
    expect(piece.placement.y + piece.placement.height).toBeLessThanOrEqual(format.height - band);
  }

  const paths = assembly.files.map((f) => f.path);
  expect(paths).toEqual([...filesRead(assembly)].sort());
  return assembly;
}

describe.each(PROFILES)('200 random videos: %s', (profile) => {
  it('hold every rule', { timeout: 60_000 }, () => {
    for (const seed of SEEDS) check(randomAssemblyInput(seed, { profile }));
  });

  it('without section titles and drawn subtitles only those texts go', { timeout: 60_000 }, () => {
    for (const seed of SEEDS) {
      const input = randomAssemblyInput(seed, { profile });
      const plain = check(withSettings(input, { sectionTitleMs: 0, drawSubtitles: false }));
      const all = buildAssembly(input);
      expect(plain).toEqual({
        ...all,
        texts: all.texts.filter((t) => t.role !== 'section_title' && t.role !== 'subtitle'),
        settings: { ...all.settings, sectionTitleMs: 0, drawSubtitles: false },
      });
      expect(plain.cues.length).toBeGreaterThan(0);
    }
  });

  it('cards of 0 ms have no piece, no text and no chapter', { timeout: 60_000 }, () => {
    for (const seed of SEEDS) {
      const input = randomAssemblyInput(seed, { profile, settings: { openingTitleMs: 0, closingCardMs: 0 } });
      const { pieces, texts, chapters } = check(input);
      expect(pieces.filter((p) => p.kind === 'card')).toEqual([]);
      expect(texts.filter((t) => t.role === 'opening_title' || t.role === 'closing_line')).toEqual([]);
      expect(chapters.map((c) => c.title)).toEqual(input.demo.segments.map((s) => s.title));
    }
  });
});

describe('the members (FR-020)', () => {
  it('the export has the configured output, and the fixed values', () => {
    const output = { size: { width: 2560, height: 1440 }, frameRate: 30, codec: 'hevc' } as const;
    const input = withSettings(fixedAssemblyInput(), { output });
    const assembly = buildAssembly(input);
    expect(assembly.format).toEqual({
      width: 2560, height: 1440, frameRate: 30, videoCodec: 'hevc', videoPreset: 'medium', crf: 18, audioCodec: 'aac',
      audioRate: 48_000, audioBitRate: 256_000,
    });
    expect(assembly).toMatchObject({
      schemaVersion: 1, background: '#141414', font: 'Segoe UI', settings: input.settings,
      audio: { voice: { file: 'media/narration.wav', atSample: 0 }, joinFadeMs: 5, maxStemGainDb: 24 },
    });
  });

  it('publishing sets the audio bit rate and says that there is no edit list; without it neither changes', () => {
    const input = fixedAssemblyInput();
    const { format } = buildAssembly(input);
    expect(format.audioBitRate).toBe(256_000);
    expect(format).not.toHaveProperty('editList');
    expect(buildAssembly({ ...input, publishing: { audioBitRate: 384_000 } }).format)
      .toEqual({ ...format, audioBitRate: 384_000, editList: false });
  });

  it('files[] is sorted, names each file once with its hash, and no file that nothing reads', () => {
    const input = fixedAssemblyInput();
    const [one, two] = ['segment-1', 'segment-2'].map((id) => input.recordings.get(id));
    if (one === undefined || two === undefined) throw new Error('the fixed input has two recordings');
    const unused = {
      ...one, video: { path: 'media/a.mkv', sha256: 'a'.repeat(64) }, audio: { path: 'media/a.wav', sha256: 'b'.repeat(64) },
    };
    const { files } = buildAssembly({ ...input, recordings: new Map([['removed', unused], ...input.recordings]) });
    // segment-1 has two plugin parts and several pieces.
    expect(files).toEqual([input.narrationTrack, one.audio, one.video, two.audio, two.video]);
    expect(files.map((f) => f.path)).toEqual([
      'media/narration.wav',
      'media/segments/segment-1/plugin-audio.wav', 'media/segments/segment-1/screen-recording.mkv',
      'media/segments/segment-2/plugin-audio.wav', 'media/segments/segment-2/screen-recording.mkv',
    ]);
  });

  it('a narration in several cues keeps its ID and its interval', () => {
    const { cues } = buildAssembly(inputFromParts([
      { contentSamples: 480_000, voiceMs: 9000.4, text: 'word '.repeat(60) }, { contentSamples: 96_000, voiceMs: 1500 },
    ], 500));
    const first = cues.filter((c) => c.narrationSegmentId === 'narration-1');
    expect(first.length).toBeGreaterThan(1);
    expect([first[0]?.startMs, first.at(-1)?.endMs]).toEqual([3500, 12_500]);
    expect(cues.slice(first.length)).toEqual([
      { narrationSegmentId: 'narration-2', startMs: 13_500, endMs: 15_000, lines: ['Text 2.'] },
    ]);
  });
});

describe('FR-015: a narration without a voice', () => {
  it('has cues over its estimate, no voice interval and no lowering', () => {
    const { cues, audio } = buildAssembly(asPreview(inputFromParts([{ contentSamples: 240_000 }])));
    // The helper's estimate is 2000 ms, after the opening title's 3000.
    expect(cues).toEqual([{ narrationSegmentId: 'narration-1', startMs: 3000, endMs: 5000, lines: ['Text 1.'] }]);
    expect(audio.gainCurve).toEqual([]);
  });

  it('beside a voice, only the voice lowers the plugin', () => {
    const { cues, audio } = buildAssembly(asPreview(inputFromParts([
      { contentSamples: 240_000 }, { contentSamples: 240_000, voiceMs: 2000 },
    ])));
    expect(cues.map((c) => [c.startMs, c.endMs])).toEqual([[3000, 5000], [8000, 10_000]]);
    expect(audio.gainCurve).toEqual([
      { atSample: 374_400, db: 0 }, { atSample: 384_000, db: -12 }, { atSample: 479_999, db: -12 }, { atSample: 503_999, db: 0 },
    ]);
  });
});

describe('FR-014, SC-007: a preview and the export of the same input', () => {
  it('differ only in the format, the frames, the placement, the text sizes and the track', () => {
    for (const seed of SEEDS.slice(0, 50)) {
      const input = randomAssemblyInput(seed);
      const exported = buildAssembly(input);
      const preview = buildAssembly(asPreview(input));
      const { format, totalFrames, pieces, texts, files } = preview;
      const exportedFormat = exported.format;
      const track = 'render/preview-narration.wav';

      // Every other member is equal: the settings too, which keep the export's output.
      expect(preview).toEqual({
        ...exported, format, totalFrames, pieces, texts, files,
        audio: { ...exported.audio, voice: { ...exported.audio.voice, file: track } },
      });
      expect(format).toEqual({
        ...exportedFormat, width: 960, height: 540, frameRate: 30, videoCodec: 'h264', videoPreset: 'veryfast',
      });
      expect(files.filter((f) => f.path !== track))
        .toEqual(exported.files.filter((f) => f.path !== exported.audio.voice.file));

      // Every frame number is its own rounding of the same time.
      const sameTime = (frame: number, exportedFrame: number): void => {
        expect(Math.abs(frame / 30 - exportedFrame / exportedFormat.frameRate))
          .toBeLessThanOrEqual(0.5 / 30 + 0.5 / exportedFormat.frameRate + 1e-9);
      };
      sameTime(totalFrames, exported.totalFrames);

      const factor = 540 / exportedFormat.height;
      expect(texts).toHaveLength(exported.texts.length);
      for (const [i, text] of texts.entries()) {
        const other = exported.texts[i];
        if (other === undefined) throw new Error('unreachable: the lengths are equal');
        expect(text).toMatchObject({ role: other.role, lines: other.lines, fadeMs: other.fadeMs });
        for (const key of ['size', 'x', 'y'] as const) expect(text[key], key).toBeCloseTo(other[key] * factor, 6);
        sameTime(text.fromFrame, other.fromFrame);
        sameTime(text.toFrame, other.toFrame);
      }

      // By file, since a short piece may round to 0 frames in one of the two.
      const placements = new Map(exported.pieces.flatMap((p) => (p.kind === 'card' ? [] : [[p.file, p.placement] as const])));
      for (const piece of pieces) {
        if (piece.kind === 'card') continue;
        const placement = placements.get(piece.file);
        if (placement === undefined) throw new Error(`the export does not show ${piece.file}`);
        expect(piece.placement).toEqual(previewPlacement(placement, exportedFormat.height));
      }
    }
  });

  it('show the same source frames', () => {
    const shown = ({ pieces }: Assembly): readonly unknown[] => pieces.map((p) =>
      p.kind === 'card' ? 'card' : p.kind === 'held' ? [p.file, p.sourceFrame] : [p.file, p.sourceFrom, p.sourceFrames]);
    const input = fixedAssemblyInput();
    expect(shown(buildAssembly(asPreview(input)))).toEqual(shown(buildAssembly(input)));
  });
});

describe('SC-021: the texts are cleaned before anything reads them', () => {
  const EVENT = 'Dialogue: 0,0:00:00.00,0:09:00.00,subtitle,,0,0,0,,x';
  const attack = (word: string): string => `\t${word}\none\r\ntwo\u2028three\n${EVENT}\u0007 `;
  const cleaned = (word: string): string => `${word} one two three ${EVENT}`;

  const base = inputFromParts([
    { title: attack('Section'), contentSamples: 480_000, voiceMs: 9000, text: attack('Voice') },
    { title: '\u0000\u001b\n\u2028', contentSamples: 96_000 },
    { title: 'Chapter\n[CHAPTER]\nTIMEBASE=1/1', contentSamples: 96_000 },
  ]);
  const settings = effectiveSettings({ schemaVersion: 1, closingLines: [attack('Bye'), 'Second'] }, { name: 'N', vendor: 'V' });
  const assembly = buildAssembly({ ...base, settings, demo: { ...base.demo, title: attack('Title') } });
  const drawn = (role: string): readonly string[] =>
    assembly.texts.filter((t) => t.role === role).map((t) => t.lines.join(' '));

  it('each text is there once, on one line', () => {
    // The titles are too long for word-wise breaking to be the only form, so the drawn lines are compared without spaces.
    const packed = (texts: readonly string[]): readonly string[] => texts.map((t) => t.replaceAll(' ', ''));
    expect(packed(drawn('opening_title'))).toEqual(packed([cleaned('Title')]));
    expect(packed(drawn('section_title'))).toEqual(packed([cleaned('Section'), 'Chapter [CHAPTER] TIMEBASE=1/1']));
    expect(packed(drawn('closing_line'))).toEqual(packed([cleaned('Bye'), 'Second']));
    expect(assembly.chapters.map((c) => c.title)).toEqual([
      // Control characters only: no text, and the segment's ID as the chapter's title.
      cleaned('Title'), cleaned('Section'), 'segment-2', 'Chapter [CHAPTER] TIMEBASE=1/1', cleaned('Bye'),
    ]);
  });

  it('gives one Dialogue line per text, one [CHAPTER] per chapter and one SRT block per cue', () => {
    const ass = assText(assembly);
    const events = ass.slice(ass.indexOf('[Events]')).trimEnd().split('\n').slice(2);
    expect(events).toHaveLength(assembly.texts.length);
    expect(events.every((line) => line.startsWith('Dialogue: 0,'))).toBe(true);

    const chapters = chaptersText(assembly.chapters).split('\n');
    expect(chapters.filter((line) => line === '[CHAPTER]')).toHaveLength(5);
    expect(chapters).toHaveLength(1 + 5 * 5 + 1);

    const blocks = srtText(assembly.cues).split('\n\n');
    expect(blocks).toHaveLength(assembly.cues.length);
    for (const [i, block] of blocks.entries()) {
      expect(block.trimEnd().split('\n').slice(2)).toEqual(assembly.cues[i]?.lines);
    }
  });
});

describe('a result that cannot be right is a defect, not a user message', () => {
  it('the schema refuses it', () => {
    // The closing lines arrive cleaned (`effectiveSettings`).
    const error = errorOf(withSettings(fixedAssemblyInput(), { closingLines: ['two\nlines'] }));
    expect(error).toBeInstanceOf(Error);
    expect(error).not.toBeInstanceOf(AssemblyError);
    expect((error as Error).message).toMatch(/schema.*\/texts\/\d+\/lines\/0 must match pattern/);
  });

  it('a narration that the file does not have', () => {
    const input = fixedAssemblyInput();
    const error = errorOf({ ...input, demo: { ...input.demo, narration: [] } });
    expect(error).not.toBeInstanceOf(AssemblyError);
    expect((error as Error).message).toContain('narration-1');
  });
});
