// Text cleaning, cues and the SRT form (specs/krate-demo-phase15/plan.md section 3.4; tasks.md T013): SC-011's cue half,
// FR-036 to FR-039.

import { describe, expect, it } from 'vitest';

import { cleanText, makeCues, srtText } from '../../src/assembly/cues.ts';
import type { CueText } from '../../src/assembly/index.ts';
import { seededRandom } from '../helpers/capture-frames.ts';

const LINE = 42;
/** A subtitle on a wide canvas. */
const LIMITS = { size: 40, maxCharacters: LINE, maxLines: 2 };
const START_MS = 3217;

/** The cleaned input, computed here and not with `cleanText`: SC-011 compares the cues with it. */
function expectedText(raw: string): string {
  const words: string[] = [];
  let word = '';
  for (const char of raw) {
    const code = char.codePointAt(0) ?? 0;
    if (char === ' ' || (code >= 0x09 && code <= 0x0d) || code === 0x85 || code === 0x2028 || code === 0x2029) {
      if (word !== '') words.push(word);
      word = '';
    } else if (code > 0x1f && !(code >= 0x7f && code <= 0x9f)) {
      word += char;
    }
  }
  if (word !== '') words.push(word);
  return words.join(' ');
}

/** The length of the word around `at`, a place between two characters of one word. */
function wordLength(chars: readonly string[], at: number): number {
  const after = chars.indexOf(' ', at);
  return (after === -1 ? chars.length : after) - (chars.lastIndexOf(' ', at) + 1);
}

/** SC-011: follows the cleaned input along the lines of the cues. */
function walk(raw: string, cues: readonly CueText[], startMs: number, endMs: number): void {
  const chars = Array.from(expectedText(raw));
  expect(chars.length).toBeGreaterThan(0);
  expect(cues[0]?.startMs).toBe(startMs);
  expect(cues.at(-1)?.endMs).toBe(endMs);

  let at = 0;
  let previousEnd = startMs;
  for (const cue of cues) {
    expect(cue.startMs).toBe(previousEnd);
    expect(cue.endMs).toBeGreaterThan(cue.startMs);
    expect(Number.isInteger(cue.endMs)).toBe(true);
    previousEnd = cue.endMs;
    expect(cue.lines.length).toBeGreaterThanOrEqual(1);
    expect(cue.lines.length).toBeLessThanOrEqual(2);
    for (const line of cue.lines) {
      if (at > 0) {
        if (chars[at] === ' ') at += 1;
        else expect(wordLength(chars, at)).toBeGreaterThan(LINE);
      }
      const length = Array.from(line).length;
      expect(length).toBeGreaterThan(0);
      expect(length).toBeLessThanOrEqual(LINE);
      expect(line).toBe(chars.slice(at, at + length).join(''));
      expect(line).not.toMatch(/^ | $/);
      at += length;
    }
  }
  expect(at).toBe(chars.length);
}

const SEPARATORS = [' ', ' ', ' ', '  ', '\t', '\n', '\r\n', ' \u0085', '\u2028', '\u2029', '\v\f'];
const CHARACTERS = Array.from(
  'abcdefghijklmnopqrstuvwxyz0123456789.,!?…{}\\-é\u{1F3B9}\u{1D11E}\u{20BB7}\u0000\u0007\u001b\u007f\u009f',
);

function randomText(random: () => number): string {
  const pick = (from: readonly string[]): string => from[Math.floor(random() * from.length)] ?? '';
  let text = random() < 0.3 ? pick(SEPARATORS) : '';
  const words = 1 + Math.floor(random() * 60);
  for (let word = 0; word < words; word += 1) {
    const length = random() < 0.03 ? 43 + Math.floor(random() * 80) : 1 + Math.floor(random() * 12);
    text += 'x'; // no word is empty after cleaning
    for (let i = 1; i < length; i += 1) text += pick(CHARACTERS);
    text += random() < 0.15 ? `.${pick(SEPARATORS)}` : pick(SEPARATORS);
  }
  return text;
}

const linesOf = (text: string): readonly (readonly string[])[] =>
  makeCues(text, 0, 1000, LIMITS).map((cue) => cue.lines);

describe('cleanText (FR-036)', () => {
  it.each([
    ['tab, line feed, vertical tab, form feed and carriage return become spaces', 'a\tb\nc\vd\fe\rf', 'a b c d e f'],
    ['U+0085, U+2028 and U+2029 become spaces', 'a\u0085b\u2028c\u2029d', 'a b c d'],
    ['other white space becomes a space', 'a\u00a0b\u3000c', 'a b c'],
    ['U+0000 and U+007F vanish', 'a\u0000b\u007fc', 'abc'],
    ['the other control characters vanish', 'a\u0001b\u0008c\u000ed\u001fe\u0080f\u009fg', 'abcdefg'],
    ['a run becomes one space', 'a  b \t\r\n c', 'a b c'],
    ['a control character between two spaces leaves no double space', 'a \u0000 b', 'a b'],
    ['the ends are trimmed', '\u0000 \n a b\u2029 \u0007', 'a b'],
    ['only control characters and white space', ' \u0000\u001b\n\u2028', ''],
    ['no other character changes', '\ufeffé\u{1F3B9} {\\b1} a-b --> c\u200bd', '\ufeffé\u{1F3B9} {\\b1} a-b --> c\u200bd'],
  ])('%s', (_name, raw, cleaned) => {
    expect(cleanText(raw)).toBe(cleaned);
  });
});

describe('makeCues (FR-036 to FR-038, SC-011)', () => {
  it('200 seeded random texts', () => {
    const random = seededRandom(15);
    for (let i = 0; i < 200; i += 1) {
      const raw = randomText(random);
      const endMs = START_MS + 60 * Array.from(raw).length + Math.floor(random() * 1000);
      walk(raw, makeCues(raw, START_MS, endMs, LIMITS), START_MS, endMs);
    }
  });

  it.each([
    ['a text of 2000 characters', 'The low voice moves first. '.repeat(75).slice(0, 2000)],
    ['a word of 300 characters', `Before it ${'w'.repeat(300)} and after it.`],
    ['a text without spaces', 'n'.repeat(500)],
  ])('%s', (_name, raw) => {
    walk(raw, makeCues(raw, START_MS, START_MS + 100_003, LIMITS), START_MS, START_MS + 100_003);
  });

  it('a cue takes the longest run of words that fits two lines', () => {
    const first = `${'a'.repeat(20)} ${'b'.repeat(21)}`; // 42 characters
    const second = 'c'.repeat(42);
    expect(linesOf(`${first} ${second} d`)).toEqual([[first, second], ['d']]);
  });

  it('a sentence end in the second half of a run wins', () => {
    const a = 'a'.repeat(40);
    const b = 'b'.repeat(20);
    const c = 'c'.repeat(30);
    for (const end of ['.', '!', '?', '…']) {
      expect(linesOf(`${a} ${b}${end} ddd ${c}`)).toEqual([[a, `${b}${end}`], [`ddd ${c}`]]);
    }
    // In the first line, and the last of two.
    const first = `One. ${'a'.repeat(33)}.`;
    expect(linesOf(`${first} ${'b'.repeat(30)} ${c}`)).toEqual([[first], ['b'.repeat(30), c]]);
  });

  it('a sentence end in the first half, or a full stop inside a word, does not cut', () => {
    const first = `One. ${'a'.repeat(35)}`;
    const second = `${'b'.repeat(18)}.5 ${'c'.repeat(15)}`;
    expect(linesOf(`${first} ${second} ddddddd`)).toEqual([[first, second], ['ddddddd']]);
  });

  it('time is shared by the characters', () => {
    const cues = makeCues('n'.repeat(210), 1000, 2000, LIMITS);
    expect(cues.map((cue) => [cue.startMs, cue.endMs])).toEqual([[1000, 1400], [1400, 1800], [1800, 2000]]);
  });

  it('other limits give other lines over the same interval', () => {
    expect(makeCues('n'.repeat(100), 1000, 2000, { size: 48, maxCharacters: 27, maxLines: 3 })).toEqual([
      { startMs: 1000, endMs: 1810, lines: ['n'.repeat(27), 'n'.repeat(27), 'n'.repeat(27)] },
      { startMs: 1810, endMs: 2000, lines: ['n'.repeat(19)] },
    ]);
  });

  it('an empty text gives no cue', () => {
    expect(makeCues('', 0, 1000, LIMITS)).toEqual([]);
    expect(makeCues(' \u0000\n\u2028 ', 0, 1000, LIMITS)).toEqual([]);
  });

  it('no surrogate pair is cut', () => {
    const key = '\u{1F3B9}';
    expect(linesOf(`x${key.repeat(100)}`)).toEqual([[`x${key.repeat(41)}`, key.repeat(42)], [key.repeat(17)]]);
  });
});

describe('srtText (FR-039)', () => {
  it('numbers from 1, HH:MM:SS,mmm, LF and no byte order mark', () => {
    const text = srtText([
      { startMs: 3007, endMs: 65_432, lines: ['The filter opens', 'slowly.'] },
      { startMs: 65_432, endMs: 3_723_004, lines: ['Then --> it closes.'] },
    ]);
    expect(text).toBe(
      '1\n00:00:03,007 --> 00:01:05,432\nThe filter opens\nslowly.\n'
      + '\n2\n00:01:05,432 --> 01:02:03,004\nThen --> it closes.\n',
    );
  });

  it('no cue gives an empty file', () => {
    expect(srtText([])).toBe('');
  });
});
