// The type templates of AUTHORING.md (specs/krate-demo-phase22/spec.md FR-004 to FR-006, SC-001, SC-006, SC-022; plan.md
// section 3.10). Every type has one section under "## Demo types". The section of a new type names its steps in a numbered
// list and gives an outline as a list of segment IDs; the same outline is a whole demo file in
// tests/fixtures/authoring/types/<demoType>.json. The checkers return one message per defect, and the planted cases edit the
// committed text or IDs and expect exactly that message.

import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';

import { describe, expect, it } from 'vitest';

import { DEMO_TYPES, IN_DEPTH_TYPES } from '../../src/validator/demo-types.ts';
import type { DemoType } from '../../src/validator/demo-types.ts';
import { validateDemo } from '../../src/validator/index.ts';
import { presentationContext } from '../helpers/demo-files.ts';

const AUTHORING = fs.readFileSync(fileURLToPath(new URL('../../authoring/AUTHORING.md', import.meta.url)), 'utf8');
const TYPES_DIR = new URL('../fixtures/authoring/types/', import.meta.url);

const NEW_TYPES = DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough');

/** FR-005: the step names of each new type, in order, by hand. */
const STEPS: Readonly<Record<string, readonly string[]>> = {
  product_overview: ['opening', 'highlight', 'closing'],
  full_feature_walkthrough: ['opening', 'feature', 'closing'],
  feature_deep_dive: ['start', 'parameter', 'together', 'comparison'],
  preset_showcase: ['preset'],
  sound_design_tutorial: ['result', 'build', 'final'],
  promotional_clip: ['hook', 'moment', 'name'],
  feature_update: ['news', 'change', 'closing'],
};

/** Plan section 3.10: the one sentence with the demands that left the request, and its form in `feature_update`. */
const DEMANDS = 'a page or control shown, at least two different parameters changed, and at least two changes that a viewer can see.';
const DEMAND_SENTENCE = `This type needs ${DEMANDS}`;
const CONDITIONAL_SENTENCE = `When the new thing is a parameter, this type needs ${DEMANDS}`;
const DEMANDING = new Map<string, string>([
  ['short_feature_walkthrough', DEMAND_SENTENCE],
  ['full_feature_walkthrough', DEMAND_SENTENCE],
  ['feature_deep_dive', DEMAND_SENTENCE],
  ['sound_design_tutorial', DEMAND_SENTENCE],
  ['feature_update', CONDITIONAL_SENTENCE],
]);
/** The start of the explanation of a visible change. */
const VISIBLE_CHANGE = 'the page with the parameter\'s control is on screen from at least 0.1 seconds before the change starts';

/** FR-005: every new section tells the author how to name the segments. */
const ID_SENTENCE = 'Begin each segment\'s ID with the name of its step';

/** FR-004, point by point. */
const HOW_LONG = [
  'The length of a demonstration is the time its subject needs for its audience.',
  'Leave out every sentence and every sound that does not help the subject.',
  'There is no length to fill and none to stay under.',
  'A length in the request is a wish.',
  'When the request gives none, plan the segments first and write their sum into `targetDurationMs`.',
];

/** Any unit of time or clock time. The one place a section may name one is the hook of FR-005. */
const LENGTH = /\b(?:milliseconds?|seconds?|minutes?|hours?|ms|secs?|mins?)\b|\d\s*[smh]\b|\d:\d\d\b/i;
const HOOK = 'within the first second';

// ---- readers ---------------------------------------------------------------------------------------------------------

const prose = (lines: readonly string[]): string => lines.join(' ').replace(/\s+/g, ' ').trim();

interface Templates {
  /** The paragraphs of the chapter before its first section. */
  readonly general: string;
  /** The lines of each section by the type it declares, in the document's order. */
  readonly sections: ReadonlyMap<string, readonly string[]>;
}

/** The chapter "## Demo types". Throws when it is missing, or when a section does not declare exactly one type of its own. */
function templatesOf(markdown: string): Templates {
  const lines = markdown.split('\n');
  const start = lines.indexOf('## Demo types');
  if (start < 0) throw new Error('no chapter "Demo types"');
  const end = lines.findIndex((line, i) => i > start && line.startsWith('## '));
  const general: string[] = [];
  const parts: { readonly title: string; readonly body: string[] }[] = [];
  for (const line of lines.slice(start + 1, end < 0 ? undefined : end)) {
    if (line.startsWith('### ')) parts.push({ title: line.slice(4), body: [] });
    else (parts.at(-1)?.body ?? general).push(line);
  }
  const sections = new Map<string, readonly string[]>();
  for (const { title, body } of parts) {
    const types = [...prose(body).matchAll(/`demoType: "([^"`]*)"`/g)].map((m) => m[1] ?? '');
    const [type] = types;
    if (type === undefined || types.length > 1) throw new Error(`"${title}" declares ${String(types.length)} types`);
    if (sections.has(type)) throw new Error(`two sections declare ${type}`);
    sections.set(type, body);
  }
  return { general: prose(general), sections };
}

function sectionOf(markdown: string, type: DemoType): readonly string[] {
  const section = templatesOf(markdown).sections.get(type);
  if (section === undefined) throw new Error(`no section of ${type}`);
  return section;
}

/** The code span at the start of every item whose marker matches; throws when an item has none, or there is no item. */
function leads(section: readonly string[], marker: RegExp, what: string): string[] {
  const items = section.filter((line) => marker.test(line)).map((line) => line.replace(marker, ''));
  if (items.length === 0) throw new Error(`no ${what}`);
  return items.map((item) => {
    const lead = /^`([a-z][a-z0-9_]*)`/.exec(item)?.[1];
    if (lead === undefined) throw new Error(`${what} without a name in code form: ${item}`);
    return lead;
  });
}

const stepsOf = (section: readonly string[]): string[] => leads(section, /^\d+\. /, 'numbered step');
const outlineOf = (section: readonly string[]): string[] => leads(section, /^- /, 'outline segment');

// ---- checkers --------------------------------------------------------------------------------------------------------

/** What is wrong with the segments of an outline: their names, their order, and a step without a segment. */
function outlineProblems(steps: readonly string[], ids: readonly string[]): string[] {
  const problems: string[] = [];
  const places = ids.map((id) => steps.findIndex((step) => id === step || id.startsWith(`${step}_`)));
  ids.forEach((id, i) => {
    if (places[i] === -1) problems.push(`${id} starts with no step name`);
  });
  const known = places.filter((place) => place >= 0);
  if (known.some((place, i) => i > 0 && place < (known[i - 1] ?? 0))) {
    problems.push(`not in the order of the steps: ${ids.join(', ')}`);
  }
  steps.forEach((step, i) => {
    if (!places.includes(i)) problems.push(`no segment for the step ${step}`);
  });
  return problems;
}

/** The sections that name a length. */
function lengthProblems(markdown: string): string[] {
  return [...templatesOf(markdown).sections]
    .filter(([, lines]) => LENGTH.test(prose(lines).replaceAll(HOOK, '')))
    .map(([type]) => `the section of ${type} names a length`);
}

/** Where the sentence with the demands, or the explanation of a visible change, does not stand as plan 3.10 says. */
function demandProblems(markdown: string): string[] {
  const { general, sections } = templatesOf(markdown);
  const problems: string[] = [];
  for (const [type, lines] of sections) {
    const text = prose(lines);
    const wanted = DEMANDING.get(type);
    const count = text.split(DEMANDS).length - 1;
    if (wanted === undefined) {
      if (count > 0) problems.push(`${type} has the demands`);
    } else if (count !== 1) {
      problems.push(`${type} does not have the demands once`);
    } else if (!text.includes(wanted)) {
      problems.push(`${type} has the demands in another form`);
    }
  }
  if (general.includes(DEMANDS)) problems.push('the general part has the demands');
  if (!general.includes(VISIBLE_CHANGE)) problems.push('the general part does not explain a visible change');
  if (prose(markdown.split('\n')).split(VISIBLE_CHANGE).length > 2) problems.push('a visible change is explained twice');
  return problems;
}

// ---- plants ----------------------------------------------------------------------------------------------------------

/** The document with the text of the section of `type` changed. */
function withSection(type: DemoType, change: (body: string) => string): string {
  const body = sectionOf(AUTHORING, type).join('\n');
  const changed = change(body);
  if (changed === body) throw new Error(`the plant changed nothing in ${type}`);
  return AUTHORING.replace(body, () => changed);
}

/** `sentence` as a pattern that also matches it across a line break. */
const wrapped = (sentence: string): RegExp =>
  new RegExp(sentence.replace(/[.*+?^${}()|[\]\\]/g, '\\$&').replaceAll(' ', '\\s+'));

const fixtureBytes = (type: DemoType): Uint8Array => new Uint8Array(fs.readFileSync(new URL(`${type}.json`, TYPES_DIR)));

function fixtureOf(type: DemoType): { readonly demoType: unknown; readonly ids: string[] } {
  const demo = JSON.parse(new TextDecoder().decode(fixtureBytes(type))) as { demoType: unknown; segments: { id: string }[] };
  return { demoType: demo.demoType, ids: demo.segments.map((s) => s.id) };
}

// ---- cases -----------------------------------------------------------------------------------------------------------

describe('SC-001 one section per type', () => {
  const typesIn = (markdown: string): string[] => [...templatesOf(markdown).sections.keys()];

  it('the sections declare the types of DEMO_TYPES, in order', () => {
    expect(typesIn(AUTHORING)).toEqual(DEMO_TYPES);
  });

  it('planted: a section that declares another type', () => {
    const planted = withSection('promotional_clip', (body) => body.replace('"promotional_clip"', '"teaser"'));
    expect(typesIn(planted)).toEqual(DEMO_TYPES.map((type) => (type === 'promotional_clip' ? 'teaser' : type)));
  });
});

describe('FR-004 how long', () => {
  it.each(HOW_LONG)('the general part says: %s', (sentence) => {
    expect(templatesOf(AUTHORING).general).toContain(sentence);
  });

  it('no section names a length', () => {
    expect(lengthProblems(AUTHORING)).toEqual([]);
  });

  it.each(['It lasts at least 60 s.', 'At most two minutes.', 'From 30 to 90 seconds.', 'About 1:30 long.', 'Up to 90000 ms.'])(
    'planted: a section that says "%s"',
    (text) => {
      expect(lengthProblems(withSection('promotional_clip', (body) => `${body}${text}\n`)))
        .toEqual(['the section of promotional_clip names a length']);
    },
  );
});

describe('SC-006 the outlines', () => {
  it('the fixture folder holds one outline per new type', () => {
    expect(fs.readdirSync(TYPES_DIR).sort()).toEqual(NEW_TYPES.map((type) => `${type}.json`).sort());
  });

  it.each(NEW_TYPES)('%s: the numbered steps are those of FR-005, and the section says to name the segments after them', (type) => {
    const section = sectionOf(AUTHORING, type);
    expect(stepsOf(section)).toEqual(STEPS[type]);
    expect(prose(section)).toContain(ID_SENTENCE);
  });

  it.each(NEW_TYPES)('%s: the outline is a valid file with the segments of the section, one or more per step, in order', (type) => {
    const section = sectionOf(AUTHORING, type);
    const { demoType, ids } = fixtureOf(type);
    expect(demoType).toBe(type);
    expect(ids).toEqual(outlineOf(section));
    expect(outlineProblems(stepsOf(section), ids)).toEqual([]);

    // Nothing at all: no error, and no narration_wait_missing either.
    const { report } = validateDemo(fixtureBytes(type), presentationContext());
    expect([...report.findings, ...report.reviewItems].map((f) => `${f.ruleId} ${f.path}`)).toEqual([]);
    expect(report.valid).toBe(true);
  });

  it('planted: a step without a segment', () => {
    const ids = fixtureOf('feature_deep_dive').ids.filter((id) => id !== 'together');
    expect(outlineProblems(stepsOf(sectionOf(AUTHORING, 'feature_deep_dive')), ids)).toEqual(['no segment for the step together']);
  });

  it('planted: two swapped segments', () => {
    const [first = '', second = '', ...rest] = fixtureOf('product_overview').ids;
    const ids = [second, first, ...rest];
    expect(outlineProblems(stepsOf(sectionOf(AUTHORING, 'product_overview')), ids))
      .toEqual([`not in the order of the steps: ${ids.join(', ')}`]);
  });

  it('planted: a segment that is named after no step', () => {
    expect(outlineProblems(['hook', 'name'], ['hook', 'hooked', 'name'])).toEqual(['hooked starts with no step name']);
  });
});

describe('SC-022 the demands', () => {
  it('the sentence stands in the five sections of FR-005 and in no other, and a visible change is explained once', () => {
    expect(demandProblems(AUTHORING)).toEqual([]);
  });

  it('planted: the sentence removed from short_feature_walkthrough', () => {
    const planted = withSection('short_feature_walkthrough', (body) => body.replace(wrapped(DEMAND_SENTENCE), ''));
    expect(demandProblems(planted)).toEqual(['short_feature_walkthrough does not have the demands once']);
  });

  it('planted: the sentence added to preset_showcase', () => {
    const planted = withSection('preset_showcase', (body) => `${body}${DEMAND_SENTENCE}\n`);
    expect(demandProblems(planted)).toEqual(['preset_showcase has the demands']);
  });

  it('planted: feature_update without its condition', () => {
    const planted = withSection('feature_update', (body) => body.replace(wrapped(CONDITIONAL_SENTENCE), DEMAND_SENTENCE));
    expect(demandProblems(planted)).toEqual(['feature_update has the demands in another form']);
  });
});

describe('FR-006 talk, then listen', () => {
  it('the general part explains the order, with the pause after the voice, and leaves it open to the other types', () => {
    const { general } = templatesOf(AUTHORING);
    expect(general).toContain('**Talk, then listen.**');
    expect(general).toContain('`"untilNarrationEnds": true`');
    expect(general).toContain('300 ms after the recorded narration');
    expect(general).toContain('The other types may use it but need not.');
  });

  it.each([...IN_DEPTH_TYPES])('%s names untilNarrationEnds', (type) => {
    expect(prose(sectionOf(AUTHORING, type))).toContain('`"untilNarrationEnds": true`');
  });
});
