// What FORMAT.md says about time added for the narration (specs/krate-demo-phase14/spec.md FR-045, SC-016; plan.md
// section 4.6): the three numbers of the chapter "Capture markers and narration" equal the constants of
// src/narration/constants.ts, the chapter says what added time moves, and the three other places that describe times
// refer to it.
import fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { FREEZE_HOLD_MAX_MS, LIVE_HOLD_MAX_MS, NARRATION_GAP_MS } from '../../src/narration/constants.ts';

const FORMAT_FILE = fileURLToPath(new URL('../../authoring/FORMAT.md', import.meta.url));
const REFERENCE = '(see Capture markers and narration)';

/** Lines of prose as one string, every run of whitespace (a line wrap included) one space. */
function prose(lines: readonly string[]): string {
  return lines.join(' ').replace(/\s+/g, ' ').trim();
}

/** The prose under the `### <heading>` line, up to the next `## ` or `### ` heading. */
function subsection(heading: string): string {
  const lines = fs.readFileSync(FORMAT_FILE, 'utf8').split(/\r?\n/);
  const start = lines.indexOf(`### ${heading}`);
  if (start < 0) throw new Error(`no "### ${heading}" section`);
  const end = lines.findIndex((line, i) => i > start && /^#{2,3} /.test(line));
  return prose(lines.slice(start + 1, end < 0 ? undefined : end));
}

/** The list item of one timing class, up to the next item or blank line. */
function classItem(name: string): string {
  const lines = fs.readFileSync(FORMAT_FILE, 'utf8').split(/\r?\n/);
  const start = lines.findIndex((line) => line.startsWith(`- **${name}**:`));
  if (start < 0) throw new Error(`no "- **${name}**:" item`);
  const end = lines.findIndex((line, i) => i > start && (line.startsWith('- ') || line.trim() === ''));
  return prose(lines.slice(start, end < 0 ? undefined : end));
}

/** The one number `pattern` captures in `text`; no match or a second match is an error. */
function onlyNumber(text: string, pattern: RegExp): number {
  const matches = [...text.matchAll(pattern)];
  if (matches.length !== 1) throw new Error(`${String(matches.length)} matches of ${String(pattern)}`);
  return Number(matches[0]?.[1]);
}

describe('FORMAT.md: time added for the narration (FR-045, SC-016)', () => {
  it('the three numbers', () => {
    const chapter = subsection('Capture markers and narration');
    const gap = onlyNumber(chapter, /a pause of (\d+) ms after each narration/g);
    const live = onlyNumber(chapter, /While recording it adds at most (\d+) ms at each of these points/g);
    const freeze = onlyNumber(chapter, /it can only freeze the picture, [^.]* for at most (\d+) ms each/g);
    expect({ gap, live, freeze }).toEqual({ gap: 300, live: 10000, freeze: 3000 });
    expect({ gap, live, freeze }).toEqual({ gap: NARRATION_GAP_MS, live: LIVE_HOLD_MAX_MS, freeze: FREEZE_HOLD_MAX_MS });
  });

  it('FORMAT.md states them', () => {
    // Once each, and the chapter states no other time in milliseconds.
    const chapter = subsection('Capture markers and narration');
    const stated = [...chapter.matchAll(/(\d+) ms\b/g)].map((m) => Number(m[1])).sort((a, b) => a - b);
    expect(stated).toEqual([NARRATION_GAP_MS, FREEZE_HOLD_MAX_MS, LIVE_HOLD_MAX_MS]);
  });

  it('the fixed class, the timestamps paragraph and the presentation section refer to Capture markers and narration', () => {
    const fixed = classItem('fixed');
    expect(fixed).toContain('it moves only with time added for the narration');
    expect(fixed).toContain(REFERENCE);
    expect(fixed).not.toContain('never delayed');

    const timestamps = subsection('Timestamps relative to segment start');
    expect(timestamps).toContain('the later segments start later');
    expect(timestamps).toContain("the checks and limits here use the file's own times");
    expect(timestamps).toContain(REFERENCE);

    const presentation = subsection('presentation');
    expect(presentation).toContain('A highlight that is showing where the program adds time');
    expect(presentation).toContain(REFERENCE);
  });

  it('the chapter says what moves', () => {
    const chapter = subsection('Capture markers and narration');
    expect(chapter).toContain('the later events of a `play_events` or `play_pattern` that began before it');
    expect(chapter).toContain('A timed highlight that is showing at that point lasts longer by the same time.');
    expect(chapter).toContain('Later segments start later.');
    expect(chapter).toContain('The order of the actions, and the distances between actions on the same side of a point, do not change.');
  });

  it('the chapter says where time is added, and no longer that only a marker is held', () => {
    const chapter = subsection('Capture markers and narration');
    expect(chapter).toContain('at the end of a `wait` where no earlier note sounds');
    expect(chapter).toContain("at a holdable marker, and at the segment's end");
    expect(chapter).toContain('Holdability is computed, never declared.');
    expect(chapter).not.toContain('only a holdable marker may later be held longer');
  });
});
