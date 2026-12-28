// Line breaking, the drawn texts, the ASS file and the chapter file (specs/krate-demo-phase15/plan.md sections 3.5 and
// 7.2; spec DS14, SC-011's title half, SC-021, FR-031 to FR-035, FR-039, FR-065; tasks.md T021).

import { describe, expect, it } from 'vitest';

import { DEFAULT_RENDER_SETTINGS } from '../../src/assembly/constants.ts';
import { cleanText, makeCues, srtText } from '../../src/assembly/cues.ts';
import type { Assembly, AssemblyInput, Cue, DrawnText, Format, TextRole } from '../../src/assembly/index.ts';
import { TEXT_ROLES } from '../../src/assembly/layout.ts';
import { assText, breakLines, chaptersText, escapeAss, layTexts } from '../../src/assembly/text.ts';
import { frameAt, layChapters } from '../../src/assembly/timeline.ts';
import type { FitSegment } from '../../src/narration/index.ts';
import { seededRandom } from '../helpers/capture-frames.ts';
import { inputFromParts, randomAssemblyInput } from '../helpers/random-fit.ts';

const formatOf = (width: number, height: number, frameRate: number): Format => ({
  width, height, frameRate, videoCodec: 'h264', videoPreset: 'medium', crf: 18, audioCodec: 'aac', audioRate: 48_000,
  audioBitRate: 256_000,
});
const FULL_HD = formatOf(1920, 1080, 60);

const segmentsOf = (input: AssemblyInput): readonly FitSegment[] => input.fit.items.filter((i) => i.kind === 'segment');

/** The cues as `build()` makes them: on the video's timeline, for every narration. */
function cuesOf(input: AssemblyInput): readonly Cue[] {
  const { demo, settings: { openingTitleMs } } = input;
  return segmentsOf(input).flatMap(({ narration: { narrationSegmentId, startMs, endMs } }) => {
    const text = demo.narration.find((n) => n.id === narrationSegmentId)?.text ?? '';
    return makeCues(text, Math.round(openingTitleMs + startMs), Math.round(openingTitleMs + endMs), TEXT_ROLES.subtitle)
      .map((cue) => ({ narrationSegmentId, ...cue }));
  });
}
const lay = (input: AssemblyInput, format = FULL_HD): readonly DrawnText[] => layTexts(input, format, cuesOf(input));
const ofRole = (texts: readonly DrawnText[], role: TextRole): readonly DrawnText[] => texts.filter((t) => t.role === role);

/** Only `format`, `font` and `texts` matter to the ASS file. */
const assemblyWith = (texts: readonly DrawnText[], format = FULL_HD): Assembly => ({
  schemaVersion: 1, format, totalFrames: 0, background: '#141414', files: [], pieces: [], font: 'Segoe UI', texts, cues: [],
  chapters: [],
  audio: {
    totalSamples: 0, voice: { file: 'voice.wav', atSample: 0 }, plugin: [], joinFadeMs: 5, gainCurve: [], maxStemGainDb: 24,
  },
  settings: { ...DEFAULT_RENDER_SETTINGS, closingLines: [] },
});
const dialoguesOf = (ass: string): readonly string[] => ass.split('\n').filter((line) => line.startsWith('Dialogue:'));
const count = (text: string, part: string): number => text.split(part).length - 1;

/** How many lines the text needs when it is only broken at words, and a word longer than a line is split. */
function wordWiseLines(text: string, maxCharacters: number): number {
  let lines = 1;
  let used = 0;
  for (const word of text.split(' ')) {
    const length = Array.from(word).length;
    if (used > 0 && used + 1 + length <= maxCharacters) {
      used += 1 + length;
      continue;
    }
    if (used > 0) lines += 1;
    lines += Math.ceil(length / maxCharacters) - 1;
    used = length % maxCharacters || maxCharacters;
  }
  return lines;
}

/** SC-011: follows the cleaned text along its lines. */
function walk(text: string, maxCharacters: number, maxLines: number): void {
  const chars = Array.from(text);
  const lines = breakLines(text, maxCharacters, maxLines);
  expect(lines.length).toBeLessThanOrEqual(maxLines);
  const filled = wordWiseLines(text, maxCharacters) > maxLines;
  let at = 0;
  for (const line of lines) {
    if (at > 0) {
      if (chars[at] === ' ') {
        at += 1;
      } else if (!filled) {
        const end = chars.indexOf(' ', at);
        const word = (end === -1 ? chars.length : end) - (chars.lastIndexOf(' ', at) + 1);
        expect(word).toBeGreaterThan(maxCharacters);
      }
    }
    const length = Array.from(line).length;
    expect(length).toBeGreaterThan(0);
    expect(length).toBeLessThanOrEqual(maxCharacters);
    expect(line).toBe(chars.slice(at, at + length).join(''));
    expect(line).not.toMatch(/^ | $/);
    at += length;
  }
  expect(at).toBe(chars.length);
}

/** Cleaned text of 1 to `maxLength` characters, half of the time of exactly `maxLength`. */
function randomTitle(random: () => number, maxLength: number): string {
  const characters = Array.from('abcdefghijklmnopqrstuvwxyzABW0123456789.,!?{}\\-é\u{1F3B9}\u{20BB7}');
  const target = random() < 0.5 ? maxLength : 1 + Math.floor(random() * maxLength);
  const longest = random() < 0.3 ? 60 : 14;
  const chars: string[] = [];
  let left = 0;
  while (chars.length < target) {
    if (left === 0) {
      if (chars.length > 0 && chars.length < target - 1) chars.push(' ');
      left = 1 + Math.floor(random() * longest);
    }
    chars.push(characters[Math.floor(random() * characters.length)] ?? 'x');
    left -= 1;
  }
  return chars.join('');
}

describe('breakLines (FR-034, SC-011)', () => {
  it.each([
    ['titles, 24 x 6', 128, 24, 6],
    ['titles, 64 x 2', 128, 64, 2],
    ['closing lines, 40 x 2', 80, 40, 2],
  ])('200 random %s', (_name, maxLength, maxCharacters, maxLines) => {
    const random = seededRandom(21);
    let filled = 0;
    for (let i = 0; i < 200; i += 1) {
      const text = randomTitle(random, maxLength);
      if (wordWiseLines(text, maxCharacters) > maxLines) filled += 1;
      walk(text, maxCharacters, maxLines);
    }
    // Both ways to break are among them.
    expect(filled).toBeGreaterThan(0);
    expect(filled).toBeLessThan(200);
  });

  it('128 times W', () => {
    expect(breakLines('W'.repeat(128), 24, 6)).toEqual([...Array.from({ length: 5 }, () => 'W'.repeat(24)), 'W'.repeat(8)]);
    expect(breakLines('W'.repeat(128), 64, 2)).toEqual(['W'.repeat(64), 'W'.repeat(64)]);
  });

  it('a text that fits only when each line is filled', () => {
    const [a, b, c] = ['a'.repeat(30), 'b'.repeat(30), 'c'.repeat(18)];
    expect(breakLines(`${a} ${b} ${c}`, 40, 2)).toEqual([`${a} ${'b'.repeat(9)}`, `${'b'.repeat(21)} ${c}`]);
    // A space at the limit, or just before it, is on neither line.
    expect(breakLines('aaaaa bbb ccc dd', 5, 3)).toEqual(['aaaaa', 'bbb c', 'cc dd']);
    expect(breakLines('aaaa bbb ccc dd', 5, 3)).toEqual(['aaaa', 'bbb c', 'cc dd']);
  });

  it('breaks at words, and splits only a word longer than a line', () => {
    expect(breakLines('The low voice moves first', 10, 6)).toEqual(['The low', 'voice', 'moves', 'first']);
    expect(breakLines(`up ${'w'.repeat(13)} on`, 10, 6)).toEqual(['up', 'w'.repeat(10), 'www on']);
  });

  it('an empty text has no line', () => {
    expect(breakLines('', 24, 6)).toEqual([]);
  });
});

describe('layTexts (FR-031 to FR-034, FR-065, SC-021)', () => {
  const twoSegments = inputFromParts([
    { title: 'The filter opens', contentSamples: 240_000, gapMs: 500, voiceMs: 4000, text: 'First the low voice.' },
    { title: 'The envelope', contentSamples: 144_000, holds: [[48_000, 1000]], voiceMs: 3500, text: 'Then the high one.' },
  ], 1000, { settings: { closingLines: ['See you', 'next time'] } });

  it('one entry per role, with literal frames', () => {
    const texts = lay(twoSegments);
    const common = { x: 960, fadeMs: 0 };
    expect(ofRole(texts, 'opening_title')).toEqual([
      { ...common, role: 'opening_title', size: 96, y: 540, lines: ['The demonstration'], fromFrame: 0, toFrame: 180 },
    ]);
    // Opening title 3000 ms, lead-in 1000, segment 5000, gap 500, segment 4000, closing card 4000.
    const section = { ...common, role: 'section_title', size: 38, y: 45, fadeMs: 200 };
    expect(ofRole(texts, 'section_title')).toEqual([
      { ...section, lines: ['The filter opens'], fromFrame: 240, toFrame: 480 },
      { ...section, lines: ['The envelope'], fromFrame: 570, toFrame: 810 },
    ]);
    const closing = { ...common, role: 'closing_line', size: 56, fromFrame: 810, toFrame: 1050 };
    expect(ofRole(texts, 'closing_line')).toEqual([
      { ...closing, y: 498, lines: ['See you'] },
      { ...closing, y: 582, lines: ['next time'] },
    ]);
    const subtitles = ofRole(texts, 'subtitle');
    expect(subtitles.map((t) => t.lines)).toEqual([['First the low voice.'], ['Then the high one.']]);
    for (const subtitle of subtitles) expect(subtitle).toMatchObject({ ...common, size: 40, y: 1035 });
    expect(texts).toHaveLength(7);
  });

  it('the right text at the right time in 50 random videos', () => {
    for (let seed = 1; seed <= 50; seed += 1) {
      const input = randomAssemblyInput(seed);
      const { demo, settings } = input;
      const { size, frameRate } = settings.output;
      const cues = cuesOf(input);
      const texts = layTexts(input, formatOf(size.width, size.height, frameRate), cues);
      const textsOf = (role: TextRole): readonly string[] => ofRole(texts, role).map((t) => t.lines.join(' '));

      expect(textsOf('opening_title')).toEqual(settings.openingTitleMs > 0 ? [demo.title] : []);
      expect(textsOf('section_title')).toEqual(demo.segments.map((s) => s.title));
      expect(ofRole(texts, 'section_title').map((t) => t.fromFrame))
        .toEqual(segmentsOf(input).map((s) => frameAt(settings.openingTitleMs + s.startMs, frameRate)));
      expect(textsOf('closing_line')).toEqual(settings.closingCardMs > 0 ? settings.closingLines : []);
      expect(ofRole(texts, 'subtitle').map(({ lines, fromFrame, toFrame }) => ({ lines, fromFrame, toFrame })))
        .toEqual(cues.map(({ lines, startMs, endMs }) => ({
          lines, fromFrame: frameAt(startMs, frameRate), toFrame: frameAt(endMs, frameRate),
        })));
    }
  });

  it.each([
    { width: 1920, height: 1080, x: 960, opening: [96, 540], section: [38, 45], subtitle: [40, 1035],
      closing: [[56, 330], [56, 470], [56, 610], [56, 750]] },
    { width: 2560, height: 1440, x: 1280, opening: [128, 720], section: [50.6667, 60], subtitle: [53.3333, 1380],
      closing: [[74.6667, 440], [74.6667, 626.6667], [74.6667, 813.3333], [74.6667, 1000]] },
    { width: 960, height: 540, x: 480, opening: [48, 270], section: [19, 22.5], subtitle: [20, 517.5],
      closing: [[28, 165], [28, 235], [28, 305], [28, 375]] },
  ])('sizes and positions at $width x $height', ({ width, height, x, opening, section, subtitle, closing }) => {
    // Four closing blocks of two rows each: the highest closing card there is.
    const closingLines = ['a', 'b', 'c', 'd'].map((letter) => letter.repeat(80));
    const texts = lay({ ...twoSegments, settings: { ...twoSegments.settings, closingLines } }, formatOf(width, height, 30));

    const expected: Readonly<Record<TextRole, readonly (readonly number[])[]>> = {
      opening_title: [opening], section_title: [section, section], closing_line: closing, subtitle: [subtitle, subtitle],
    };
    for (const [role, places] of Object.entries(expected)) {
      const found = ofRole(texts, role as TextRole);
      expect(found).toHaveLength(places.length);
      for (const [i, text] of found.entries()) {
        expect(text.x).toBe(x);
        expect(text.size, role).toBeCloseTo(places[i]?.[0] ?? NaN, 3);
        expect(text.y, role).toBeCloseTo(places[i]?.[1] ?? NaN, 3);
      }
    }

    // One below the other, inside the canvas. With two rows, half a block is one row high.
    let bottom = 0;
    for (const { lines, size, y } of ofRole(texts, 'closing_line')) {
      expect(lines).toHaveLength(2);
      expect(y - size).toBeGreaterThan(bottom);
      bottom = y + size;
    }
    expect(bottom).toBeLessThan(height);
  });

  it('a 4000 ms title on a 2000 ms segment ends with the segment', () => {
    const input = inputFromParts([{ contentSamples: 96_000, gapMs: 1500 }, { contentSamples: 288_000 }]);
    // 3000 to 5000 ms, though the gap holds the picture until 6500; then 6500 to 10500, inside its segment.
    expect(ofRole(lay(input), 'section_title').map((t) => [t.fromFrame, t.toFrame])).toEqual([[180, 300], [390, 630]]);
  });

  it.each([
    ['openingTitleMs 0', { openingTitleMs: 0 }, 'opening_title'],
    ['sectionTitleMs 0', { sectionTitleMs: 0 }, 'section_title'],
    ['closingCardMs 0', { closingCardMs: 0 }, 'closing_line'],
    ['drawSubtitles false', { drawSubtitles: false }, 'subtitle'],
  ] as const)('%s leaves out exactly its own texts', (_name, change, role) => {
    const shown = (texts: readonly DrawnText[]): readonly (readonly string[])[] => texts.map((t) => [t.role, ...t.lines]);
    const all = shown(lay(twoSegments));
    const left = shown(lay({ ...twoSegments, settings: { ...twoSegments.settings, ...change } }));
    expect(left).toEqual(all.filter(([its]) => its !== role));
    expect(left.length).toBeLessThan(all.length);
  });

  it('an empty title gives no text', () => {
    const input = inputFromParts([{ title: '', contentSamples: 96_000 }, { title: 'Here', contentSamples: 96_000 }]);
    const texts = lay({ ...input, demo: { ...input.demo, title: '' } });
    expect(ofRole(texts, 'opening_title')).toEqual([]);
    expect(ofRole(texts, 'section_title').map((t) => t.lines)).toEqual([['Here']]);
  });
});

describe('escapeAss (FR-035)', () => {
  const WJ = '\u2060';
  it.each([
    ['{', '\\{'],
    ['}', '\\}'],
    ['\\', `\\${WJ}`],
    ['{\\an8}', `\\{\\${WJ}an8\\}`],
    ['\\N', `\\${WJ}N`],
    ['\\{', `\\${WJ}\\{`],
    ['a, b: <i>c</i> é', 'a, b: <i>c</i> é'],
  ])('%s', (line, escaped) => {
    expect(escapeAss(line)).toBe(escaped);
  });
});

describe('assText (FR-033, FR-035, FR-065, SC-021)', () => {
  it('the canvas, no wrapping, and one style per role with the font', () => {
    const input = inputFromParts([{ contentSamples: 96_000 }]);
    for (const format of [FULL_HD, formatOf(960, 540, 30)]) {
      const lines = assText(assemblyWith(lay(input, format), format)).split('\n');
      expect(lines).toContain(`PlayResX: ${String(format.width)}`);
      expect(lines).toContain(`PlayResY: ${String(format.height)}`);
      expect(lines).toContain('WrapStyle: 2');
      const styles = lines.filter((l) => l.startsWith('Style: ')).map((l) => l.split(',').slice(0, 3).join());
      const sizes = format.height === 1080 ? [56, 96, 38, 40] : [28, 48, 19, 20];
      expect(styles.sort()).toEqual(['closing_line', 'opening_title', 'section_title', 'subtitle']
        .map((role, i) => `Style: ${role},Segoe UI,${String(sizes[i])}`));
    }
  });

  it('each text once, as one Dialogue line, with a fade on section titles only', () => {
    const texts = lay(inputFromParts([
      { title: 'Section one', contentSamples: 480_000, voiceMs: 9000, text: `Subtitle one goes on ${'and on '.repeat(20)}.` },
      { title: `Section two ${'is long '.repeat(10)}.`, contentSamples: 96_000, text: 'Subtitle two.' },
    ]));
    expect(texts.filter((t) => t.lines.length === 2).map((t) => t.role)).toContain('section_title');
    const ass = assText(assemblyWith(texts));
    const dialogues = dialoguesOf(ass);
    expect(dialogues).toHaveLength(texts.length);
    for (const [i, { role, x, y, lines }] of texts.entries()) {
      const fade = role === 'section_title' ? '\\fad(200,200)' : '';
      const event = `,${role},,0,0,0,,{\\an5\\pos(${String(x)},${String(y)})${fade}}${lines.join('\\N')}`;
      expect(dialogues[i]?.endsWith(event), event).toBe(true);
      expect(count(ass, lines.join('\\N')), event).toBe(1);
    }
    expect(count(ass, '\\fad(')).toBe(2);
  });

  const visible = (fromFrame: number, toFrame: number): DrawnText =>
    ({ role: 'subtitle', size: 40, x: 960, y: 1035, lines: ['x'], fromFrame, toFrame, fadeMs: 0 });

  it('writes a time as H:MM:SS.cc', () => {
    // The middle of the frame before: 179.5 / 60 = 2.9917 s and 219599.5 / 60 = 3659.9917 s.
    expect(dialoguesOf(assText(assemblyWith([visible(0, 180), visible(180, 219_600)])))).toEqual([
      'Dialogue: 0,0:00:00.00,0:00:02.99,subtitle,,0,0,0,,{\\an5\\pos(960,1035)}x',
      'Dialogue: 0,0:00:02.99,1:00:59.99,subtitle,,0,0,0,,{\\an5\\pos(960,1035)}x',
    ]);
  });

  it.each([60, 30])('the time falls in the half frame before the boundary: frames 0 to 36000 at %i fps', (frameRate) => {
    const texts = Array.from({ length: 36_001 }, (_, frame) => visible(frame, frame + 1));
    const dialogues = dialoguesOf(assText(assemblyWith(texts, formatOf(1920, 1080, frameRate))));
    expect(dialogues).toHaveLength(36_001);
    const wrong = dialogues.flatMap((dialogue, frame) => {
      const [hours, minutes, seconds] = (dialogue.split(',')[1] ?? '').split(':').map(Number);
      const hundredths = Math.round(((hours ?? NaN) * 3600 + (minutes ?? NaN) * 60 + (seconds ?? NaN)) * 100);
      // In whole numbers: later than the frame before, earlier than this one.
      const scaled = hundredths * frameRate;
      const right = frame === 0 ? scaled === 0 : scaled > (frame - 1) * 100 && scaled < frame * 100;
      return right ? [] : [frame];
    });
    expect(wrong).toEqual([]);
  });
});

describe('chaptersText (FR-035, FR-040)', () => {
  it('equals the literal file, with =, ;, # and \\ escaped', () => {
    expect(chaptersText([
      { title: 'Two sounds', startMs: 0, endMs: 2016 },
      { title: 'a=b; #1 \\ [CHAPTER] é', startMs: 2016, endMs: 61_250 },
    ])).toBe(
      ';FFMETADATA1\n'
      + '[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=2016\ntitle=Two sounds\n'
      + '[CHAPTER]\nTIMEBASE=1/1000\nSTART=2016\nEND=61250\ntitle=a\\=b\\; \\#1 \\\\ [CHAPTER] é\n',
    );
  });
});

describe('SC-021: a text cannot act', () => {
  it('one Dialogue line per text, one [CHAPTER] per chapter and one SRT block per cue', () => {
    // Cleaned here, as `build()` cleans every text before anything else sees it.
    const attack = (word: string): string =>
      cleanText(`${word}\none\r\ntwo\u2028three\nDialogue: 0,0:00:00.00,9:00:00.00,subtitle,,0,0,0,,{\\an8}x`);
    const input = inputFromParts([
      { title: attack('Section'), contentSamples: 480_000, voiceMs: 9000, text: attack('Voice') },
      { title: cleanText('\u0000\u001b\n\u2028'), contentSamples: 96_000 },
    ], 0, { settings: { closingLines: [attack('Bye')] } });
    const hostile = { ...input, demo: { ...input.demo, title: attack('Title') } };

    const cues = cuesOf(hostile);
    const texts = layTexts(hostile, FULL_HD, cues);
    const ass = assText(assemblyWith(texts));
    const events = ass.slice(ass.indexOf('[Events]')).trimEnd().split('\n').slice(2);
    expect(events).toHaveLength(texts.length);
    for (const event of events) {
      expect(event.startsWith('Dialogue: 0,')).toBe(true);
      expect(event.match(/(?<!\\)\{/g)).toHaveLength(1); // the application's own block, and no other
    }

    const chapters = layChapters(hostile);
    const chapterLines = chaptersText(chapters).split('\n');
    expect(chapterLines.filter((line) => line === '[CHAPTER]')).toHaveLength(chapters.length);
    expect(chapterLines).toHaveLength(1 + 5 * chapters.length + 1);
    expect(srtText(cues).split('\n\n')).toHaveLength(cues.length);

    // A segment title of control characters only: no text, and the segment's ID as the chapter's title.
    expect(ofRole(texts, 'section_title')).toHaveLength(1);
    expect(chapters.map((c) => c.title)).toContain('segment-2');
  });
});
