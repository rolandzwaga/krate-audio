// FR-038, SC-009 (table): the change report between an old and a new snapshot (specs/krate-demo-phase6/plan.md section
// 3.14, section 7.2 row `metadata-diff.test.ts`; tasks.md T024, correction 2). One case per FR-038 line kind, from
// `snapshotPair()`; `formatChanges` compared exactly; `readOldSnapshot`'s three reasons and that it never throws.
// Expected strings are written out here, never produced by the code under test.

import { describe, expect, it } from 'vitest';

import type { PresentationElement } from '../../src/host/presentation-types.ts';
import { diffSnapshots, formatChanges, readOldSnapshot } from '../../src/metadata/diff.ts';
import type { OldSnapshot } from '../../src/metadata/diff.ts';
import type {
  DemoFeature,
  DemoPage,
  DemoParameter,
  DemoPattern,
  DemoPreset,
  DemoScenarioHint,
  PronunciationEntry,
  Snapshot,
} from '../../src/metadata/types.ts';
import { minimalSnapshot, snapshotPair } from '../helpers/metadata-fixtures.ts';

const ok = (snapshot: Snapshot): OldSnapshot => ({ ok: true, snapshot });

/** The report of `change` applied to a copy of `minimalSnapshot()`, against `minimalSnapshot()`. */
function report(change: (s: Snapshot) => Snapshot): string {
  const { old, next } = snapshotPair(change);
  return formatChanges(diffSnapshots(ok(old), next));
}

const bytesOf = (text: string): Uint8Array => new TextEncoder().encode(text);

/** `output.gain`'s authoring entry with `patch` applied. */
function withGain(patch: Partial<DemoParameter>): (s: Snapshot) => Snapshot {
  return (s) => {
    const [gain] = s.authoring.parameters;
    if (gain === undefined) throw new Error('minimalSnapshot has no parameter');
    return { ...s, authoring: { ...s.authoring, parameters: [{ ...gain, ...patch }] } };
  };
}

const bypass: DemoParameter = {
  id: 'output.bypass',
  name: 'Bypass',
  description: 'Passes the input through unchanged.',
  type: 'boolean',
  normalizedRange: [0, 1],
  defaultNormalizedValue: 0,
  displayUnit: '',
  displayFormat: { kind: 'values' },
  isAutomatable: true,
  isReadOnly: false,
  stepCount: 1,
  values: [
    { index: 0, name: 'Off', normalizedValue: 0 },
    { index: 1, name: 'On', normalizedValue: 1 },
  ],
};

function addBypass(s: Snapshot): Snapshot {
  return {
    ...s,
    authoring: { ...s.authoring, parameters: [...s.authoring.parameters, bypass] },
    adapter: { ...s.adapter, parameters: [...s.adapter.parameters, { semanticId: 'output.bypass', vstId: 1, title: 'Bypass' }] },
  };
}

const initPreset: DemoPreset = {
  id: 'preset.init',
  name: 'Init',
  category: 'Basic',
  description: 'The starting point.',
  tags: ['clean'],
  useCases: ['A neutral start.'],
};

function withPreset(authoring: DemoPreset, sha256: string): (s: Snapshot) => Snapshot {
  return (s) => ({
    ...s,
    authoring: { ...s.authoring, presets: [authoring] },
    adapter: { ...s.adapter, presets: [{ presetId: authoring.id, path: 'C:\\presets\\Init.vstpreset', sha256 }] },
  });
}

const page: DemoPage = { id: 'page.main', name: 'Main', parameterIds: ['output.gain'] };
const feature: DemoFeature = {
  id: 'feature.output',
  name: 'Output',
  description: 'Sets the output level.',
  relatedParameterIds: ['output.gain'],
};
const hint: DemoScenarioHint = {
  id: 'hint.level',
  title: 'Level',
  description: 'Turn the level up.',
  relatedFeatureIds: ['feature.output'],
};
const pattern: DemoPattern = {
  id: 'pattern.single',
  name: 'Single note',
  description: 'One held note.',
  durationMs: 1000,
  events: [
    { timeMs: 0, type: 'noteOn', channel: 0, note: 36, velocity: 100 },
    { timeMs: 900, type: 'noteOff', channel: 0, note: 36 },
  ],
};

const withPages = (pages: readonly DemoPage[]) => (s: Snapshot): Snapshot => ({ ...s, authoring: { ...s.authoring, pages } });
const withFeatures = (features: readonly DemoFeature[]) => (s: Snapshot): Snapshot => ({
  ...s,
  authoring: { ...s.authoring, features },
});
const withHints = (scenarioHints: readonly DemoScenarioHint[]) => (s: Snapshot): Snapshot => ({
  ...s,
  authoring: { ...s.authoring, scenarioHints },
});
const withPatterns = (patterns: readonly DemoPattern[]) => (s: Snapshot): Snapshot => ({
  ...s,
  authoring: { ...s.authoring, patterns },
  patterns,
});

/** Both sides hold `base`; the new side also has `change` applied. */
function reportFrom(base: (s: Snapshot) => Snapshot, change: (s: Snapshot) => Snapshot): string {
  return formatChanges(diffSnapshots(ok(base(minimalSnapshot())), change(base(minimalSnapshot()))));
}

/** The old display table of `minimalSnapshot()` in canonical form (keys sorted), written out by hand. */
const gainTableJson =
  '{"default":"0.5","kind":"table","points":[' +
  Array.from({ length: 11 }, (_, i) => `{"display":"${(i / 10).toFixed(1)}","normalizedValue":${String(i / 10)}}`).join(',') +
  ']}';

describe('FR-038: no change, version and bundle', () => {
  it('no change: an identical pair gives an empty list, printed "no change"', () => {
    const { old, next } = snapshotPair((s) => s);
    expect(diffSnapshots(ok(old), next)).toEqual([]);
    expect(formatChanges([])).toBe('no change\n');
  });

  it('version and bundle lines: plugin version: <a> -> <b>, bundle: <a> -> <b>', () => {
    const change = (s: Snapshot): Snapshot => ({
      ...s,
      plugin: { ...s.plugin, version: '0.2.0' },
      build: { ...s.build, pluginVersion: '0.2.0', bundleSha256: 'c'.repeat(64) },
      authoring: { ...s.authoring, plugin: { ...s.authoring.plugin, version: '0.2.0' } },
    });
    expect(report(change)).toBe(
      'plugin version: 0.1.0 -> 0.2.0\n' + `bundle: ${'a'.repeat(64)} -> ${'c'.repeat(64)}\n`,
    );
    const { old, next } = snapshotPair(change);
    expect(diffSnapshots(ok(old), next)).toEqual([
      { entity: 'plugin', change: 'version', from: '0.1.0', to: '0.2.0' },
      { entity: 'plugin', change: 'bundle', from: 'a'.repeat(64), to: 'c'.repeat(64) },
    ]);
  });

  it('a bundle change alone prints the bundle line only', () => {
    expect(report((s) => ({ ...s, build: { ...s.build, bundleSha256: 'd'.repeat(64) } }))).toBe(
      `bundle: ${'a'.repeat(64)} -> ${'d'.repeat(64)}\n`,
    );
  });
});

describe('FR-038: parameters, matched by VST ID', () => {
  it('added', () => {
    expect(report(addBypass)).toBe('parameter added: output.bypass\n');
  });

  it('removed', () => {
    expect(reportFrom(addBypass, (s) => ({
      ...s,
      authoring: { ...s.authoring, parameters: s.authoring.parameters.filter((p) => p.id !== 'output.bypass') },
      adapter: { ...s.adapter, parameters: s.adapter.parameters.filter((p) => p.vstId !== 1) },
    }))).toBe('parameter removed: output.bypass\n');
  });

  it('same VST ID, a different plugin title, the sidecar\'s own name unchanged: exactly one renamed line naming title and both values', () => {
    const change = (s: Snapshot): Snapshot => ({
      ...s,
      adapter: { ...s.adapter, parameters: [{ semanticId: 'output.gain', vstId: 0, title: 'Level' }] },
    });
    const { old, next } = snapshotPair(change);
    expect(diffSnapshots(ok(old), next)).toEqual([
      { entity: 'parameter', change: 'renamed', id: 'output.gain', member: 'title', from: '"Gain"', to: '"Level"' },
    ]);
    expect(report(change)).toBe('parameter renamed: output.gain: title "Gain" -> "Level"\n');
  });

  it('same VST ID, a different semantic ID: one renamed line', () => {
    const change = (s: Snapshot): Snapshot => {
      const renamed = withGain({ id: 'output.level' })(s);
      return { ...renamed, adapter: { ...s.adapter, parameters: [{ semanticId: 'output.level', vstId: 0, title: 'Gain' }] } };
    };
    expect(report(change)).toBe('parameter renamed: output.level: semantic ID "output.gain" -> "output.level"\n');
  });

  it('same VST ID, a different name: one renamed line', () => {
    expect(report(withGain({ name: 'Level' }))).toBe('parameter renamed: output.gain: name "Gain" -> "Level"\n');
  });

  const changedCases: readonly (readonly [string, Partial<DemoParameter>, string])[] = [
    ['type', { type: 'discrete' }, 'type continuous -> discrete'],
    ['stepCount', { stepCount: 4 }, 'stepCount none -> 4'],
    ['default', { defaultNormalizedValue: 0.25 }, 'default 0.5 -> 0.25'],
    ['flags', { isReadOnly: true }, 'flags automatable -> automatable, read-only'],
    ['flags (none set)', { isAutomatable: false }, 'flags automatable -> none'],
    ['unit', { displayUnit: 'dB' }, 'unit "" -> "dB"'],
    [
      'value names',
      { values: [{ index: 0, name: 'Low', normalizedValue: 0 }, { index: 1, name: 'High', normalizedValue: 1 }] },
      'value names none -> ["Low","High"]',
    ],
    ['display table', { displayFormat: { kind: 'current', display: '0.5' } }, `display table ${gainTableJson} -> {"display":"0.5","kind":"current"}`],
    ['page', { page: 'page.main' }, 'page none -> "page.main"'],
    ['section', { section: 'Output' }, 'section none -> "Output"'],
    ['description', { description: 'The level.' }, 'description "The output level of the fixture." -> "The level."'],
    ['relations', { relatedParameterIds: ['output.bypass'] }, 'relations [] -> ["output.bypass"]'],
    ['anchors', { documentationSectionIds: ['output-gain'] }, 'anchors [] -> ["output-gain"]'],
  ];

  it.each(changedCases)('changed: %s', (_name, patch, line) => {
    expect(report(withGain(patch))).toBe(`parameter changed: output.gain: ${line}\n`);
  });

  it('changed: a value name differing on one side only', () => {
    const twoValues = withGain({
      type: 'discrete',
      stepCount: 1,
      values: [{ index: 0, name: 'Off', normalizedValue: 0 }, { index: 1, name: 'On', normalizedValue: 1 }],
    });
    expect(reportFrom(twoValues, withGain({
      values: [{ index: 0, name: 'Off', normalizedValue: 0 }, { index: 1, name: 'Enabled', normalizedValue: 1 }],
    }))).toBe('parameter changed: output.gain: value names ["Off","On"] -> ["Off","Enabled"]\n');
  });

  it('several members of one parameter: one line each, renamed first, then FR-038\'s member order', () => {
    expect(report(withGain({ name: 'Level', description: 'The level.', defaultNormalizedValue: 0.25, type: 'discrete' }))).toBe(
      'parameter renamed: output.gain: name "Gain" -> "Level"\n' +
        'parameter changed: output.gain: type continuous -> discrete\n' +
        'parameter changed: output.gain: default 0.5 -> 0.25\n' +
        'parameter changed: output.gain: description "The output level of the fixture." -> "The level."\n',
    );
  });
});

describe('FR-038: presets, matched by ID', () => {
  const base = withPreset(initPreset, 'e'.repeat(64));

  it('added', () => {
    expect(report(base)).toBe('preset added: preset.init\n');
  });

  it('removed', () => {
    expect(reportFrom(base, (s) => ({ ...s, authoring: { ...s.authoring, presets: [] }, adapter: { ...s.adapter, presets: [] } }))).toBe(
      'preset removed: preset.init\n',
    );
  });

  it('changed: file hash (from the adapter view)', () => {
    expect(reportFrom(base, withPreset(initPreset, 'f'.repeat(64)))).toBe(
      `preset changed: preset.init: file hash ${'e'.repeat(64)} -> ${'f'.repeat(64)}\n`,
    );
  });

  it('changed: tags', () => {
    expect(reportFrom(base, withPreset({ ...initPreset, tags: ['clean', 'warm'] }, 'e'.repeat(64)))).toBe(
      'preset changed: preset.init: tags ["clean"] -> ["clean","warm"]\n',
    );
  });

  it('changed: description', () => {
    expect(reportFrom(base, withPreset({ ...initPreset, description: 'Neutral.' }, 'e'.repeat(64)))).toBe(
      'preset changed: preset.init: description "The starting point." -> "Neutral."\n',
    );
  });

  it('changed: use cases', () => {
    expect(reportFrom(base, withPreset({ ...initPreset, useCases: [] }, 'e'.repeat(64)))).toBe(
      'preset changed: preset.init: use cases ["A neutral start."] -> []\n',
    );
  });
});

describe('FR-038: pages, features, hints and patterns, matched by ID, compared on canonical JSON', () => {
  const kinds = [
    ['page', withPages([page]), withPages([]), withPages([{ ...page, name: 'Home' }]), 'page.main'],
    ['feature', withFeatures([feature]), withFeatures([]), withFeatures([{ ...feature, description: 'Level.' }]), 'feature.output'],
    ['hint', withHints([hint]), withHints([]), withHints([{ ...hint, relatedFeatureIds: [] }]), 'hint.level'],
    ['pattern', withPatterns([pattern]), withPatterns([]), withPatterns([{ ...pattern, durationMs: 2000 }]), 'pattern.single'],
  ] as const;

  it.each(kinds)('%s added', (entity, present, _absent, _changed, id) => {
    expect(report(present)).toBe(`${entity} added: ${id}\n`);
  });

  it.each(kinds)('%s removed', (entity, present, absent, _changed, id) => {
    expect(reportFrom(present, absent)).toBe(`${entity} removed: ${id}\n`);
  });

  it.each(kinds)('%s changed', (entity, present, _absent, changed, id) => {
    expect(reportFrom(present, changed)).toBe(`${entity} changed: ${id}\n`);
  });

  it('the same entries reordered: no change', () => {
    const two = withPages([page, { id: 'page.more', name: 'More', parameterIds: [] }]);
    const swapped = withPages([{ id: 'page.more', name: 'More', parameterIds: [] }, page]);
    expect(reportFrom(two, swapped)).toBe('no change\n');
  });
});

// specs/krate-demo-phase12/spec.md FR-020, SC-009.
describe('Phase 12 FR-020: the elements of the presentation schema, matched by ID', () => {
  const withElements = (elements: readonly PresentationElement[]) => (s: Snapshot): Snapshot => ({
    ...s,
    presentation: {
      capabilities: {
        apiVersion: { major: 1, minor: 0 }, pluginId: 'fixture', capabilities: [], highlightStyles: [], maxHighlights: 1,
        editorIndependentOperations: [],
      },
      schema: {
        apiVersion: { major: 1, minor: 0 }, pluginId: 'fixture', schemaRevision: 1, schemaGeneration: 1, elements,
        actionTypes: [], capabilities: [], highlightStyles: [],
      },
    },
  });
  const tab: PresentationElement = { id: 'main.first_tab', type: 'tab', label: 'First', actions: ['select'], default: { selected: true } };
  const knob: PresentationElement = { id: 'first.level_control', type: 'control', label: 'Level', actions: ['highlight'] };
  const region: PresentationElement = { id: 'first.new_region', type: 'region', label: 'New', actions: [] };

  it('one added, one removed and one changed element: one line each, by ID', () => {
    const next = withElements([{ ...tab, label: 'Start' }, region]);
    expect(reportFrom(withElements([tab, knob]), next)).toBe(
      'element removed: first.level_control\n' + 'element added: first.new_region\n' + 'element changed: main.first_tab\n',
    );
    expect(diffSnapshots(ok(withElements([tab, knob])(minimalSnapshot())), next(minimalSnapshot()))).toEqual([
      { entity: 'element', change: 'removed', id: 'first.level_control' },
      { entity: 'element', change: 'added', id: 'first.new_region' },
      { entity: 'element', change: 'changed', id: 'main.first_tab' },
    ]);
  });

  it('a schema on one side only: every element added, or every element removed', () => {
    expect(report(withElements([tab, knob]))).toBe('element added: first.level_control\nelement added: main.first_tab\n');
    expect(formatChanges(diffSnapshots(ok(withElements([tab, knob])(minimalSnapshot())), minimalSnapshot()))).toBe(
      'element removed: first.level_control\nelement removed: main.first_tab\n',
    );
  });

  it('the same elements in another order: no change', () => {
    expect(reportFrom(withElements([tab, knob]), withElements([knob, tab]))).toBe('no change\n');
  });
});

// Phase 14 FR-039, SC-014 (specs/krate-demo-phase14/tasks.md T012).
describe('Phase 14 FR-039: the pronunciation list, matched by term', () => {
  const withPronunciation = (pronunciation: readonly PronunciationEntry[]) => (s: Snapshot): Snapshot => ({
    ...s,
    authoring: { ...s.authoring, pronunciation },
  });
  const mass: PronunciationEntry = { term: 'Mass', sayAs: 'mass' };
  const growl: PronunciationEntry = { term: 'Growl', sayAs: 'growl' };

  it('an added term: one line', () => {
    expect(reportFrom(withPronunciation([mass]), withPronunciation([growl, mass]))).toBe('pronunciation added: "Growl"\n');
  });

  it('a removed term: one line', () => {
    expect(reportFrom(withPronunciation([growl, mass]), withPronunciation([mass]))).toBe('pronunciation removed: "Growl"\n');
  });

  it('a changed term: one line with both spoken forms', () => {
    const next = withPronunciation([{ ...mass, sayAs: 'mahss' }]);
    expect(reportFrom(withPronunciation([mass]), next)).toBe('pronunciation changed: "Mass": sayAs "mass" -> "mahss"\n');
    expect(diffSnapshots(ok(withPronunciation([mass])(minimalSnapshot())), next(minimalSnapshot()))).toEqual([
      { entity: 'pronunciation', change: 'changed', id: 'Mass', member: 'sayAs', from: '"mass"', to: '"mahss"' },
    ]);
  });

  it('a list where the old snapshot has none: every term added, by term', () => {
    expect(report(withPronunciation([mass, growl]))).toBe('pronunciation added: "Growl"\npronunciation added: "Mass"\n');
  });

  it('the same entries reordered: no change', () => {
    expect(reportFrom(withPronunciation([growl, mass]), withPronunciation([mass, growl]))).toBe('no change\n');
  });

  it('a term is free text: one with a line break still takes one line', () => {
    expect(report(withPronunciation([{ term: 'Sub\nWeight', sayAs: 'sub weight' }]))).toBe(
      'pronunciation added: "Sub\\nWeight"\n',
    );
  });

  it('printed after every other change', () => {
    const change = (s: Snapshot): Snapshot => {
      const changed = withPatterns([pattern])(withHints([hint])(withFeatures([feature])(withPages([page])(addBypass(s)))));
      return withPronunciation([mass])({ ...changed, plugin: { ...s.plugin, version: '0.2.0' } });
    };
    expect(report(change)).toBe(
      'plugin version: 0.1.0 -> 0.2.0\n' +
        'parameter added: output.bypass\n' +
        'page added: page.main\n' +
        'feature added: feature.output\n' +
        'hint added: hint.level\n' +
        'pattern added: pattern.single\n' +
        'pronunciation added: "Mass"\n',
    );
  });
});

// Phase 18, plan section 3.3 (specs/krate-demo-phase18/tasks.md T020).
describe('Phase 18: the covered elements, matched by panel', () => {
  type Covered = NonNullable<Snapshot['authoring']['coveredElements']>;
  const withCovered = (coveredElements: Covered) => (s: Snapshot): Snapshot => ({
    ...s,
    authoring: { ...s.authoring, coveredElements },
  });
  const drawer = { panelId: 'env.drawer_panel', elementIds: ['osc.wave_popup', 'osc.level_control'] };
  const matrix = { panelId: 'mod.matrix_panel', elementIds: ['lfo.rate_control'] };
  const mixer = { panelId: 'mix.level_panel', elementIds: ['lfo.rate_control'] };

  it('one added, one removed and one changed relation: one line each, by panelId', () => {
    const next = withCovered([{ ...matrix, elementIds: ['lfo.depth_control'] }, drawer]);
    expect(formatChanges(diffSnapshots(ok(withCovered([matrix, mixer])(minimalSnapshot())), next(minimalSnapshot())))).toBe(
      'covered added: env.drawer_panel\n' + 'covered removed: mix.level_panel\n' + 'covered changed: mod.matrix_panel\n',
    );
    expect(diffSnapshots(ok(withCovered([matrix, mixer])(minimalSnapshot())), next(minimalSnapshot()))).toEqual([
      { entity: 'covered', change: 'added', id: 'env.drawer_panel' },
      { entity: 'covered', change: 'removed', id: 'mix.level_panel' },
      { entity: 'covered', change: 'changed', id: 'mod.matrix_panel' },
    ]);
  });

  it('a list on one side only: every relation added, or every relation removed', () => {
    expect(report(withCovered([matrix, drawer]))).toBe('covered added: env.drawer_panel\ncovered added: mod.matrix_panel\n');
    expect(formatChanges(diffSnapshots(ok(withCovered([drawer])(minimalSnapshot())), minimalSnapshot()))).toBe(
      'covered removed: env.drawer_panel\n',
    );
  });

  it('the same relations in another order: no change', () => {
    expect(reportFrom(withCovered([drawer, matrix]), withCovered([matrix, drawer]))).toBe('no change\n');
  });

  it('two snapshots without a list: no line', () => {
    expect(diffSnapshots(ok(minimalSnapshot()), minimalSnapshot())).toEqual([]);
  });

  it('printed after the pronunciation list', () => {
    const change = (s: Snapshot): Snapshot =>
      withCovered([drawer])({ ...s, authoring: { ...s.authoring, pronunciation: [{ term: 'Mass', sayAs: 'mass' }] } });
    expect(report(change)).toBe('pronunciation added: "Mass"\ncovered added: env.drawer_panel\n');
  });
});

// Phase 25, the ruling on the change report (specs/krate-demo-phase25/tasks.md correction 12, T040).
describe('Phase 25: what the plugin listens to, one line per list', () => {
  type Midi = NonNullable<Snapshot['midi']>;
  const withMidi = (midi: Midi) => (s: Snapshot): Snapshot => ({ ...s, midi });
  const bend: Midi['controllers'][number] = { type: 'pitchBend', name: 'Bend', channels: [0, 1], default: 8192, target: 1 };
  const programs: Midi['programs'] = [{ channels: [0], count: 8 }];
  const bendJson = '{"channels":[0,1],"default":8192,"name":"Bend","target":1,"type":"pitchBend"}';

  it('an old snapshot without the member: both lists added, an empty one too', () => {
    const change = withMidi({ controllers: [bend], programs: [] });
    expect(report(change)).toBe(`midi added: controllers none -> [${bendJson}]\nmidi added: programs none -> []\n`);
    const { old, next } = snapshotPair(change);
    expect(diffSnapshots(ok(old), next)).toEqual([
      { entity: 'midi', change: 'added', member: 'controllers', from: 'none', to: `[${bendJson}]` },
      { entity: 'midi', change: 'added', member: 'programs', from: 'none', to: '[]' },
    ]);
  });

  it('a new mapping, on a plugin that is otherwise the same: one changed line', () => {
    expect(reportFrom(withMidi({ controllers: [], programs }), withMidi({ controllers: [bend], programs }))).toBe(
      `midi changed: controllers [] -> [${bendJson}]\n`,
    );
  });

  it('another count of programs: one changed line', () => {
    const next = withMidi({ controllers: [bend], programs: [{ channels: [0], count: 16 }] });
    expect(reportFrom(withMidi({ controllers: [bend], programs }), next)).toBe(
      'midi changed: programs [{"channels":[0],"count":8}] -> [{"channels":[0],"count":16}]\n',
    );
  });

  it('the same lists with their keys in another order, and two snapshots without the member: no change', () => {
    const swapped = { target: 1, default: 8192, channels: [0, 1], name: 'Bend', type: 'pitchBend' } as const;
    expect(reportFrom(withMidi({ controllers: [bend], programs }), withMidi({ programs, controllers: [swapped] }))).toBe('no change\n');
    expect(report((s) => s)).toBe('no change\n');
  });

  it('printed after the covered elements', () => {
    const change = (s: Snapshot): Snapshot => withMidi({ controllers: [], programs: [] })({
      ...s, authoring: { ...s.authoring, coveredElements: [{ panelId: 'env.drawer_panel', elementIds: ['osc.wave_popup'] }] },
    });
    expect(report(change)).toBe(
      'covered added: env.drawer_panel\nmidi added: controllers none -> []\nmidi added: programs none -> []\n',
    );
  });
});

describe('FR-038: an old snapshot that fails its read is reported and not compared', () => {
  it('old snapshot of version 2 is reported, not compared: exactly one schema line', () => {
    const old = readOldSnapshot(bytesOf(JSON.stringify({ schemaVersion: 2, somethingElse: true })));
    const lines = diffSnapshots(old, minimalSnapshot());
    expect(lines).toHaveLength(1);
    expect(formatChanges(lines)).toBe('schema: old snapshot version 2, this build reads 1; not compared\n');
  });

  it('old snapshot not JSON: one schema line, not compared, no throw', () => {
    const old = readOldSnapshot(bytesOf('{"schemaVersion": 1,'));
    expect(formatChanges(diffSnapshots(old, minimalSnapshot()))).toBe('schema: old snapshot not JSON; not compared\n');
  });

  it('old snapshot schema-invalid (version 1, no adapter): one schema line, not compared, no throw', () => {
    const broken: Record<string, unknown> = { ...minimalSnapshot() };
    delete broken.adapter;
    const old = readOldSnapshot(bytesOf(JSON.stringify(broken)));
    expect(formatChanges(diffSnapshots(old, minimalSnapshot()))).toBe(
      'schema: old snapshot schema-invalid (1 issues; first: required at (root)); not compared\n',
    );
  });
});

describe('readOldSnapshot returns not JSON / version 2 / schema-invalid reasons and never throws', () => {
  it('a valid version 1 snapshot reads ok and equals the written value', () => {
    const snapshot = minimalSnapshot();
    expect(readOldSnapshot(bytesOf(JSON.stringify(snapshot)))).toEqual({ ok: true, snapshot });
  });

  it('not JSON: invalid UTF-8, a truncated document, empty bytes', () => {
    for (const bytes of [new Uint8Array([0x7b, 0xff, 0xfe, 0x7d]), bytesOf('{"schemaVersion":1'), new Uint8Array()]) {
      expect(readOldSnapshot(bytes)).toEqual({ ok: false, reason: 'not JSON' });
    }
  });

  it('version 2 is named with 1, before the schema runs (the file also breaks the schema)', () => {
    expect(readOldSnapshot(bytesOf('{"schemaVersion":2}'))).toEqual({ ok: false, reason: 'version 2, this build reads 1' });
  });

  it('a version that is a string or absent, or a top level that is not an object, is a version reason', () => {
    expect(readOldSnapshot(bytesOf('{"schemaVersion":"1"}'))).toEqual({ ok: false, reason: 'version "1", this build reads 1' });
    expect(readOldSnapshot(bytesOf('{}'))).toEqual({ ok: false, reason: 'version absent, this build reads 1' });
    expect(readOldSnapshot(bytesOf('[1]'))).toEqual({ ok: false, reason: 'version absent, this build reads 1' });
    expect(readOldSnapshot(bytesOf('null'))).toEqual({ ok: false, reason: 'version absent, this build reads 1' });
  });

  it('schema-invalid names the issue count and the first issue\'s keyword and instance path', () => {
    const snapshot = minimalSnapshot();
    const bad = { ...snapshot, plugin: { ...snapshot.plugin, category: 5 } };
    expect(readOldSnapshot(bytesOf(JSON.stringify(bad)))).toEqual({
      ok: false,
      reason: 'schema-invalid (1 issues; first: type at /plugin/category)',
    });
  });
});
