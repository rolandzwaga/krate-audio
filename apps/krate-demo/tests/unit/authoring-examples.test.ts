// The pack's examples (specs/krate-demo-phase8/tasks.md T022, correction 6; plan PD7 and section 3.6; spec FR-030 to
// FR-032): loadExamples reads `<examplesRoot>/<pluginId>/` byte for byte, and checkExamples refuses in three stages in
// order (names, then validity at the 0 / 0 / 0 bar, then content coverage), all over copies of the neutral tree.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import type { AuthoringCatalog } from '../../src/authoring/catalog.ts';
import { PackError } from '../../src/authoring/errors.ts';
import { checkExamples, fittingExamples, loadExamples, typesWithoutExample } from '../../src/authoring/examples.ts';
import type { ExampleFile } from '../../src/authoring/examples.ts';
import { DEMO_TYPES, IN_DEPTH_TYPES } from '../../src/validator/demo-types.ts';
import type { DemoType } from '../../src/validator/demo-types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { AUTHORING_EXAMPLES_DIR, writeExampleTree } from '../helpers/authoring-fixtures.ts';
import { exampleContext } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { typeDemo } from '../helpers/type-demos.ts';
import type { NarrationWaits } from '../helpers/type-demos.ts';

const VALID_CATALOG_FILE = fileURLToPath(
  new URL('../../contracts/catalog/fixtures/valid/example-catalog.json', import.meta.url),
);
const catalog = JSON.parse(fs.readFileSync(VALID_CATALOG_FILE, 'utf8')) as AuthoringCatalog;
const context = exampleContext();

const PLUGIN_ID = 'example_synth';
const SOURCE = path.join(AUTHORING_EXAMPLES_DIR, PLUGIN_ID);

/** The neutral tree's sixteen names in ordinal order. */
const NAMES = [
  'action-capture_marker.json',
  'action-load_preset.json',
  'action-midi-aftertouch.json',
  'action-midi-control_change.json',
  'action-midi-mod_wheel.json',
  'action-midi-pitch_bend.json',
  'action-midi-play_chord.json',
  'action-midi-play_events.json',
  'action-midi-play_note.json',
  'action-midi-play_pattern.json',
  'action-midi-program_change.json',
  'action-midi-sustain_pedal.json',
  'action-set_parameter.json',
  'action-sweep_parameter.json',
  'action-wait.json',
  'walkthrough.json',
];

/** The first line of `renderReportText`, the line every validity refusal carries. */
const REPORT_HEADING = 'krate-demo validation report:';

const tmp = useTempDir('krate-demo-p8-');

const sourceBytes = (name: string): Buffer => fs.readFileSync(path.join(SOURCE, name));
const sourceDoc = (name: string): Record<string, unknown> =>
  JSON.parse(sourceBytes(name).toString('utf8')) as Record<string, unknown>;
const text = (doc: unknown): string => `${JSON.stringify(doc, null, 2)}\n`;

/** `action-wait.json` with `edit` applied to its parsed copy. */
function editedWait(edit: (doc: Record<string, unknown>) => void): string {
  const doc = sourceDoc('action-wait.json');
  edit(doc);
  return text(doc);
}

/** The PackError `run` throws; fails the test when it throws nothing or something else. */
function packErrorOf(run: () => unknown): PackError {
  try {
    run();
  } catch (error) {
    if (error instanceof PackError) return error;
    throw error;
  }
  throw new Error('expected a PackError, nothing was thrown');
}

/** Writes a tree copy (writeExampleTree's options), loads it and checks it; returns the refusal. */
function refusalOf(options: Parameters<typeof writeExampleTree>[1], extra?: (dir: string) => void): PackError {
  const dir = writeExampleTree(tmp.path, options);
  extra?.(dir);
  const examples = loadExamples(tmp.path, PLUGIN_ID);
  return packErrorOf(() => {
    checkExamples(examples, catalog, context);
  });
}

/** The problem lines of a refusal's message: every line after the first that starts with two spaces. */
const problemLines = (error: PackError): string[] =>
  error.message.split('\n').slice(1).filter((line) => /^ {2}\S/.test(line));

describe('loadExamples', () => {
  it("loads the plugin's directory byte for byte, sorted", () => {
    const dir = writeExampleTree(tmp.path);
    const examples = loadExamples(tmp.path, PLUGIN_ID);
    expect(examples.map((e) => e.name)).toEqual(NAMES);
    for (const example of examples) {
      expect(Buffer.from(example.bytes).equals(fs.readFileSync(path.join(dir, example.name))), example.name).toBe(true);
    }
  });

  it.each([
    ['a missing directory', (): void => undefined],
    ['an empty directory', (dir: string): void => { fs.mkdirSync(dir); }],
    ['a directory holding only a subdirectory', (dir: string): void => { fs.mkdirSync(path.join(dir, 'sub'), { recursive: true }); }],
  ])('E_NO_EXAMPLES for %s', (_label, make) => {
    const dir = path.join(tmp.path, PLUGIN_ID);
    make(dir);
    const error = packErrorOf(() => loadExamples(tmp.path, PLUGIN_ID));
    expect(error.code).toBe('E_NO_EXAMPLES');
    expect(error.message).toContain(dir);
  });
});

describe('checkExamples stage 1 names', () => {
  it.each([
    ['a subdirectory', 'sub', {}, (dir: string): void => { fs.mkdirSync(path.join(dir, 'sub')); }],
    ['notes.txt', 'notes.txt', { add: { 'notes.txt': 'notes' } }, undefined],
    ['action-foo.json', 'action-foo.json', { add: { 'action-foo.json': sourceBytes('action-wait.json') } }, undefined],
    ['action-select_page.json holding valid content', 'action-select_page.json',
      { add: { 'action-select_page.json': sourceBytes('action-wait.json') } }, undefined],
    ['action-select_page.json holding no JSON', 'action-select_page.json',
      { add: { 'action-select_page.json': 'not json' } }, undefined],
    ['action-wait.json omitted', 'action-wait.json', { omit: ['action-wait.json'] }, undefined],
    ['no walkthrough*.json', 'walkthrough', { omit: ['walkthrough.json'] }, undefined],
  ] as const)('%s is E_EXAMPLE_COVERAGE naming it, and nothing was validated', (_label, file, options, extra) => {
    const error = refusalOf(options, extra);
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    const lines = problemLines(error);
    expect(lines).toHaveLength(1);
    expect(lines[0]?.startsWith(`  ${file}`)).toBe(true);
    expect(error.message).not.toContain(REPORT_HEADING);
  });

  it('every problem is listed in the one error, each naming its file', () => {
    const error = refusalOf({
      omit: ['action-wait.json', 'walkthrough.json'],
      add: { 'notes.txt': 'notes', 'action-foo.json': '{}', 'action-select_page.json': '{}' },
    });
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    const lines = problemLines(error);
    expect(lines).toHaveLength(5);
    for (const file of ['notes.txt', 'action-foo.json', 'action-select_page.json', 'action-wait.json', 'walkthrough']) {
      expect(lines.filter((line) => line.startsWith(`  ${file}`)), file).toHaveLength(1);
    }
  });
});

// specs/krate-demo-phase12/tasks.md T026; plan section 3.9.
describe('checkExamples stage 1 names of the presentation kinds', () => {
  /** The example catalog with `select_page` and every presentation kind supported. */
  const presentationCatalog: AuthoringCatalog = {
    ...catalog,
    actions: catalog.actions.map((kind) =>
      kind.type === 'select_page' || kind.type === 'presentation' ? { ...kind, supported: true } : kind),
  };
  const PRESENTATION_NAMES = [
    'action-presentation-clear_all_highlights.json',
    'action-presentation-clear_highlight.json',
    'action-presentation-close.json',
    'action-presentation-collapse.json',
    'action-presentation-expand.json',
    'action-presentation-hide_tooltip.json',
    'action-presentation-highlight.json',
    'action-presentation-open.json',
    'action-presentation-reset_presentation_state.json',
    'action-presentation-scroll_to.json',
    'action-presentation-select.json',
    'action-presentation-show_tooltip.json',
    'action-select_page.json',
  ];
  /** The refusal of the neutral tree plus the files `added`, none of which is JSON. */
  const nameRefusal = (used: AuthoringCatalog, added: readonly string[]): PackError => {
    writeExampleTree(tmp.path, { add: Object.fromEntries(added.map((name) => [name, 'not json'])) });
    const examples = loadExamples(tmp.path, PLUGIN_ID);
    return packErrorOf(() => { checkExamples(examples, used, context); });
  };

  it('a presentation kind needs action-presentation-<action>.json, and select_page action-select_page.json', () => {
    const error = nameRefusal(presentationCatalog, []);
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    const lines = problemLines(error);
    expect(lines.map((line) => line.trim().split(':')[0])).toEqual(PRESENTATION_NAMES);
    for (const line of lines) expect(line).toContain(': missing;');
  });

  it('the name check accepts both forms: with every file there, stage 2 is reached', () => {
    const error = nameRefusal(presentationCatalog, PRESENTATION_NAMES);
    expect(error.code).toBe('E_EXAMPLE_INVALID');
    for (const name of PRESENTATION_NAMES) expect(error.message).toContain(name);
  });

  it.each(['action-foo.json', 'action-presentation-foo.json', 'action-presentation.json'])('%s is still refused', (name) => {
    const error = nameRefusal(presentationCatalog, [...PRESENTATION_NAMES, name]);
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    expect(problemLines(error)).toEqual([`  ${name}: names no action kind of the catalog`]);
  });

  it('a presentation file whose kind the catalog marks unsupported is refused as unsupported', () => {
    const error = nameRefusal(catalog, ['action-presentation-select.json']);
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    expect(problemLines(error)).toEqual([
      '  action-presentation-select.json: names the action kind presentation select, which the catalog marks unsupported',
    ]);
  });
});

describe('fittingExamples', () => {
  const withElements: AuthoringCatalog = {
    ...catalog,
    elements: [{ id: 'page.filter', type: 'page', name: 'Filter', actions: [], relatedParameters: [] }],
  };
  const example = (name: string, content: string | Uint8Array): ExampleFile =>
    ({ name, bytes: typeof content === 'string' ? new TextEncoder().encode(content) : new Uint8Array(content) });
  /** The neutral walkthrough with `edit` applied to its last segment, so that reading the first one is not enough. */
  const edited = (edit: (segment: Record<string, unknown>) => void): string => {
    const doc = sourceDoc('walkthrough.json');
    const segment = (doc.segments as Record<string, unknown>[]).at(-1);
    if (segment === undefined) throw new Error('walkthrough.json has no segment');
    edit(segment);
    return text(doc);
  };
  const withAction = (action: Record<string, unknown>): string => edited((segment) => {
    segment.actions = [...(segment.actions as unknown[]), action];
  });
  const withEntry = (entry: Record<string, unknown>): string => edited((segment) => {
    segment.entry = { ...(segment.entry as Record<string, unknown> | undefined), ...entry };
  });

  const DROPPED: readonly ExampleFile[] = [
    example('action-select_page.json', withAction({ type: 'select_page', pageId: 'page.filter' })),
    example('action-presentation-select.json', withAction({ type: 'presentation', action: 'select', elementId: 'page.filter' })),
    example('action-presentation-clear_all_highlights.json', withAction({ type: 'presentation', action: 'clear_all_highlights' })),
    example('walkthrough-page.json', withEntry({ pageId: 'page.filter' })),
    example('walkthrough-panels.json', withEntry({ panels: [{ elementId: 'panel.filter', expanded: true }] })),
  ];
  const KEPT: readonly ExampleFile[] = [
    ...NAMES.map((name) => example(name, sourceBytes(name))),
    example('walkthrough-entry.json', withEntry({ parameters: [] })),
  ];
  /** The two lists interleaved, in no name order. */
  const mixed: readonly ExampleFile[] = KEPT.flatMap((file, i) => {
    const dropped = DROPPED[i];
    return dropped === undefined ? [file] : [dropped, file];
  });

  it.each([
    ['no elements member', catalog],
    ['an empty elements list', { ...catalog, elements: [] }],
  ] as const)('with %s it drops every presentation file and keeps the others in order, byte for byte', (_label, used) => {
    expect(mixed).toHaveLength(DROPPED.length + KEPT.length);
    const expected = KEPT.map((file) => ({ name: file.name, bytes: Buffer.from(file.bytes) }));
    const fitting = fittingExamples(mixed, used);
    expect(fitting.map((file) => ({ name: file.name, bytes: Buffer.from(file.bytes) }))).toEqual(expected);
  });

  it('drops nothing when the catalog has elements', () => {
    expect(fittingExamples(mixed, withElements)).toEqual(mixed);
  });

  it('without midiControllers it drops the six controller and program actions, with and without elements', () => {
    const sixActions: readonly ExampleFile[] = [
      { type: 'midi', action: 'pitch_bend', value: 8192 },
      { type: 'midi', action: 'mod_wheel', value: 64 },
      { type: 'midi', action: 'sustain_pedal', down: true },
      { type: 'midi', action: 'aftertouch', value: 64 },
      { type: 'midi', action: 'control_change', controller: 1, value: 64 },
      { type: 'midi', action: 'program_change', program: 1 },
    ].map((action) => example(`action-midi-${action.action}.json`, withAction(action)));
    // The tree's own files of the six kinds have the same names: this case has its own, the action in the last segment.
    const others = (list: readonly ExampleFile[]): ExampleFile[] =>
      list.filter((file) => !sixActions.some((six) => six.name === file.name));
    const otherMixed = others(mixed);
    const otherKept = others(KEPT);
    expect([mixed.length - otherMixed.length, KEPT.length - otherKept.length]).toEqual([6, 6]);
    const files = [...sixActions.slice(0, 3), ...otherMixed, ...sixActions.slice(3)];
    const { midiControllers, midiPrograms, ...older } = catalog;
    expect(midiControllers).toHaveLength(4);
    expect(midiPrograms).toHaveLength(1);

    expect(fittingExamples(files, { ...older, elements: withElements.elements ?? [] })).toEqual(otherMixed);
    expect(fittingExamples(files, older)).toEqual(otherKept);
    // A list, even an empty one, says what the plugin listens to: the coverage check judges the files then.
    expect(fittingExamples(files, { ...withElements, midiControllers: [], midiPrograms: [] })).toEqual(files);
    expect(fittingExamples(files, catalog)).toEqual([...sixActions.slice(0, 3), ...otherKept, ...sixActions.slice(3)]);
  });

  it('keeps a file it cannot read as a demo file, so that checkExamples refuses it', () => {
    const unreadable = [
      example('sub/', ''),
      example('notes.txt', 'notes'),
      example('action-wait.json', 'not json'),
      example('walkthrough-1.json', 'null'),
      example('walkthrough-2.json', '{}'),
      example('walkthrough-3.json', '{"segments":[null,{"actions":[null],"entry":null},{"actions":{}}]}'),
    ];
    expect(fittingExamples(unreadable, catalog)).toEqual(unreadable);
  });

  it('what it leaves of a tree with presentation files passes checkExamples for a catalog without elements', () => {
    writeExampleTree(tmp.path, { add: Object.fromEntries(DROPPED.map((file) => [file.name, file.bytes])) });
    const fitting = fittingExamples(loadExamples(tmp.path, PLUGIN_ID), catalog);
    expect(fitting.map((file) => file.name)).toEqual(NAMES);
    expect(() => { checkExamples(fitting, catalog, context); }).not.toThrow();
  });
});

describe('checkExamples stage 2 validity', () => {
  // Older than the build's 1.2.0.0 with the same first component: the warning alone (src/validator/rules.ts:211-214).
  // A newer version (1.2.0.1) is the error plugin_version_incompatible instead (rules.ts:68-71).
  const versionDiffers = editedWait((doc) => { doc.pluginVersion = '1.1.0.0'; });
  const needsReview = editedWait((doc) => {
    const narration = doc.narration as Record<string, unknown>[];
    narration[0] = { ...narration[0], needsReview: { reason: 'Check the sentence against the manual.' } };
  });

  it('the planted files fail the bar by exactly the one finding or review item they plant', () => {
    const versionReport = validateDemo(new TextEncoder().encode(versionDiffers), context).report;
    expect(versionReport.findings.map((f) => f.ruleId)).toEqual(['plugin_version_differs']);
    expect(versionReport.findings[0]?.severity).toBe('warning');
    expect(versionReport.reviewItems).toEqual([]);
    const reviewReport = validateDemo(new TextEncoder().encode(needsReview), context).report;
    expect(reviewReport.findings).toEqual([]);
    expect(reviewReport.reviewItems.map((r) => r.ruleId)).toEqual(['needs_review']);
  });

  it.each([
    ['a file that is not JSON', 'not json'],
    ['a file whose only finding is the warning plugin_version_differs', versionDiffers],
    ['a file whose only problem is a needs_review review item', needsReview],
  ])('%s is E_EXAMPLE_INVALID naming it, with the report text', (_label, content) => {
    const error = refusalOf({ add: { 'action-wait.json': content } });
    expect(error.code).toBe('E_EXAMPLE_INVALID');
    expect(error.message).toContain('action-wait.json');
    const report = validateDemo(new TextEncoder().encode(content), context).report;
    const firstLine = renderReportText(report).split('\n')[0] ?? '';
    expect(firstLine.startsWith(REPORT_HEADING)).toBe(true);
    expect(error.message).toContain(firstLine);
    for (const name of NAMES.filter((n) => n !== 'action-wait.json')) expect(error.message).not.toContain(name);
  });

  it('every invalid file is listed in the one error', () => {
    const error = refusalOf({ add: { 'action-wait.json': 'not json', 'action-load_preset.json': versionDiffers } });
    expect(error.code).toBe('E_EXAMPLE_INVALID');
    expect(error.message).toContain('action-wait.json');
    expect(error.message).toContain('action-load_preset.json');
  });

  it('stage 2 is not reached when stage 1 refuses', () => {
    const error = refusalOf({ omit: ['action-wait.json'], add: { 'action-set_parameter.json': 'not json' } });
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    expect(error.message).not.toContain(REPORT_HEADING);
    expect(error.message).not.toContain('action-set_parameter.json');
  });
});

describe('checkExamples stage 3 content', () => {
  // tasks.md T022 plants `action-wait.json` <- `action-set_parameter.json`, but every file of the neutral tree holds a
  // `wait` action, so that plant passes; these two keep its point (a file named for a kind holding none of it).
  it.each([
    ['action-load_preset.json', 'action-set_parameter.json'],
    ['action-midi-play_chord.json', 'action-midi-play_note.json'],
  ])('%s holding the bytes of %s is E_EXAMPLE_COVERAGE naming it', (file, from) => {
    const bytes = sourceBytes(from);
    const report = validateDemo(new Uint8Array(bytes), context).report;
    expect([report.findings.length, report.omittedFindings, report.reviewItems.length]).toEqual([0, 0, 0]);
    const error = refusalOf({ add: { [file]: bytes } });
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    const lines = problemLines(error);
    expect(lines).toHaveLength(1);
    expect(lines[0]?.startsWith(`  ${file}:`)).toBe(true);
  });

  it('a walkthrough of one segment is E_EXAMPLE_COVERAGE naming it', () => {
    // The walkthrough's `filter` segment alone, moved to 0 ms, with its narration entry alone and a target near its run.
    const doc = sourceDoc('walkthrough.json');
    const segments = doc.segments as Record<string, unknown>[];
    const narration = doc.narration as Record<string, unknown>[];
    const segment = segments.find((s) => s.id === 'filter');
    const voice = narration.find((n) => n.id === 'filter_voice');
    doc.segments = [{ ...segment, startTimeMs: 0 }];
    doc.narration = [voice];
    doc.targetDurationMs = 7000;
    const content = text(doc);
    const report = validateDemo(new TextEncoder().encode(content), context).report;
    expect([report.findings.length, report.omittedFindings, report.reviewItems.length], renderReportText(report))
      .toEqual([0, 0, 0]);

    const error = refusalOf({ add: { 'walkthrough.json': content } });
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    const lines = problemLines(error);
    expect(lines).toHaveLength(1);
    expect(lines[0]?.startsWith('  walkthrough.json:')).toBe(true);
  });
});

// specs/krate-demo-phase22/tasks.md T052; spec FR-008, SC-005.
describe('type names', () => {
  const NEW_TYPES = DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough');
  /** A demo file of `type`, 20 s long: valid, with a warning only for an in-depth type without a used narration wait. */
  const typed = (type: DemoType | undefined, waits: NarrationWaits): string => text(typeDemo(type, 20_000, waits));

  it('a good one of every new type is taken', () => {
    const added = Object.fromEntries(NEW_TYPES.map((type) => [`type-${type}.json`, typed(type, 'used')]));
    writeExampleTree(tmp.path, { add: added });
    const examples = loadExamples(tmp.path, PLUGIN_ID);
    expect(examples).toHaveLength(NAMES.length + NEW_TYPES.length);
    expect(() => { checkExamples(examples, catalog, context); }).not.toThrow();
    expect(typesWithoutExample(examples)).toEqual([]);
  });

  it.each(['type-unknown.json', 'type-short_feature_walkthrough.json'])('%s names no type that has an example of its own', (name) => {
    const error = refusalOf({ add: { [name]: typed('short_feature_walkthrough', 'used') } });
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    const lines = problemLines(error);
    expect(lines).toHaveLength(1);
    expect(lines[0]?.startsWith(`  ${name}: `)).toBe(true);
    for (const type of NEW_TYPES) expect(lines[0]).toContain(type);
    expect(error.message).not.toContain(REPORT_HEADING);
  });

  it.each(['type-.json', 'type-Product_Overview.json', 'type-product_overview.txt'])('%s is not an example name', (name) => {
    const error = refusalOf({ add: { [name]: typed('product_overview', 'used') } });
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    expect(problemLines(error).map((line) => line.startsWith(`  ${name}: not an example name`))).toEqual([true]);
  });

  it.each(['product_overview', undefined] as const)('a file whose demoType is %s is refused below another name', (type) => {
    const error = refusalOf({ add: { 'type-preset_showcase.json': typed(type, 'used') } });
    expect(error.code).toBe('E_EXAMPLE_COVERAGE');
    expect(problemLines(error)).toEqual([
      `  type-preset_showcase.json: its demoType is ${type ?? 'absent'}, not preset_showcase`,
    ]);
  });

  it.each([...IN_DEPTH_TYPES].flatMap((type) => (['none', 'unused'] as const).map((waits) => [type, waits] as const)))(
    'an in-depth %s with narration waits: %s is refused', (type, waits) => {
      const name = `type-${type}.json`;
      // Its own type: the validator's warning refuses it already.
      const own = refusalOf({ add: { [name]: typed(type, waits) } });
      expect(own.code).toBe('E_EXAMPLE_INVALID');
      expect(own.message).toContain(name);
      expect(own.message).toContain('narration_wait_missing');
      // Another type, for which the validator has no such rule: the name asks for the wait all the same.
      const other = refusalOf({ add: { [name]: typed('product_overview', waits) } });
      expect(other.code).toBe('E_EXAMPLE_COVERAGE');
      const lines = problemLines(other);
      expect(lines).toHaveLength(2);
      for (const line of lines) expect(line.startsWith(`  ${name}: `)).toBe(true);
      expect(lines[1]).toContain('untilNarrationEnds');
    });

  it('every problem of several files is listed, each with its file', () => {
    const error = refusalOf({ add: {
      'type-preset_showcase.json': typed('product_overview', 'none'),
      'type-promotional_clip.json': typed('feature_update', 'none'),
    } });
    expect(problemLines(error).map((line) => line.trim().split(':')[0]))
      .toEqual(['type-preset_showcase.json', 'type-promotional_clip.json']);
  });

  it('typesWithoutExample lists the new types without a file, in the order of the types', () => {
    const file = (name: string): ExampleFile => ({ name, bytes: new Uint8Array() });
    expect(typesWithoutExample([])).toEqual(NEW_TYPES);
    expect(typesWithoutExample([file('walkthrough.json'), file('type-promotional_clip.json'), file('type-product_overview.json')]))
      .toEqual(NEW_TYPES.filter((type) => type !== 'promotional_clip' && type !== 'product_overview'));
  });
});

describe('checkExamples on the neutral tree', () => {
  it('passes the neutral tree', () => {
    writeExampleTree(tmp.path);
    const examples = loadExamples(tmp.path, PLUGIN_ID);
    expect(() => { checkExamples(examples, catalog, context); }).not.toThrow();
  });

  it('reads no file: the loaded examples pass after their directory is gone', () => {
    const dir = writeExampleTree(tmp.path);
    const examples = loadExamples(tmp.path, PLUGIN_ID);
    fs.rmSync(dir, { recursive: true });
    expect(() => { checkExamples(examples, catalog, context); }).not.toThrow();
  });
});
