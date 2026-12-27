// FR-038, SC-009 (table): the change report between an old and a new snapshot (specs/krate-demo-phase6/plan.md section
// 3.14, section 7.2 row `metadata-diff.test.ts`; tasks.md T024, correction 2). One case per FR-038 line kind, from
// `snapshotPair()`; `formatChanges` compared exactly; `readOldSnapshot`'s three reasons and that it never throws.
// Expected strings are written out here, never produced by the code under test.

import { describe, expect, it } from 'vitest';

import type { PresentationElement } from '../../src/host/presentation-types.ts';
import { diffSnapshots, formatChanges, readOldSnapshot } from '../../src/metadata/diff.ts';
import type { OldSnapshot } from '../../src/metadata/diff.ts';
import type {
  CoveredElements,
  DemoFeature,
  DemoPage,
  DemoParameter,
  DemoPattern,
  DemoPreset,
  DemoScenarioHint,
  ParameterValue,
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

  it('several members of one parameter: one line each, renamed first, then FR-038\'s member order', () => {
    expect(report(withGain({ name: 'Level', description: 'The level.', defaultNormalizedValue: 0.25, type: 'discrete' }))).toBe(
      'parameter renamed: output.gain: name "Gain" -> "Level"\n' +
        'parameter changed: output.gain: type continuous -> discrete\n' +
        'parameter changed: output.gain: default 0.5 -> 0.25\n' +
        'parameter changed: output.gain: description "The output level of the fixture." -> "The level."\n',
    );
  });
});

// specs/krate-demo-phase22/spec.md FR-022, SC-011; plan section 3.4.
describe('Phase 22 FR-022: the values of a list parameter, one line each', () => {
  /** `output.gain` with these values, each `[name, normalizedValue]`. */
  const withValues = (...values: readonly (readonly [string, number])[]): ((s: Snapshot) => Snapshot) =>
    withGain({ values: values.map(([name, normalizedValue], index) => ({ index, name, normalizedValue })) });

  it('the same name with another number: changed, with both numbers', () => {
    const base = withValues(['Sine', 0], ['Saw', 0.5]);
    const next = withValues(['Sine', 0], ['Saw', 0.75]);
    expect(reportFrom(base, next)).toBe('value changed: output.gain: "Saw" 0.5 -> 0.75\n');
    expect(diffSnapshots(ok(base(minimalSnapshot())), next(minimalSnapshot()))).toEqual([
      { entity: 'value', change: 'changed', id: 'output.gain', name: 'Saw', from: '0.5', to: '0.75' },
    ]);
  });

  it('another name at the same position of an equally long list: renamed, with both names', () => {
    const base = withValues(['Off', 0], ['On', 1]);
    const next = withValues(['Off', 0], ['Enabled', 1]);
    expect(reportFrom(base, next)).toBe('value renamed: output.gain: "On" -> "Enabled"\n');
    expect(diffSnapshots(ok(base(minimalSnapshot())), next(minimalSnapshot()))).toEqual([
      { entity: 'value', change: 'renamed', id: 'output.gain', name: 'On', from: 'On', to: 'Enabled' },
    ]);
  });

  it('two values with exchanged numbers: two changed lines, in the old order', () => {
    expect(reportFrom(withValues(['Sine', 0], ['Saw', 0.5], ['Square', 1]), withValues(['Sine', 0], ['Square', 0.5], ['Saw', 1]))).toBe(
      'value changed: output.gain: "Saw" 0.5 -> 1\nvalue changed: output.gain: "Square" 1 -> 0.5\n',
    );
  });

  it('a new value in a longer list: added, after the lines of the values it moved', () => {
    const base = withValues(['Sine', 0], ['Saw', 1]);
    const next = withValues(['Sine', 0], ['Noise', 0.5], ['Saw', 1]);
    expect(reportFrom(base, next)).toBe('value added: output.gain: "Noise" 0.5\n');
    expect(diffSnapshots(ok(base(minimalSnapshot())), next(minimalSnapshot()))).toEqual([
      { entity: 'value', change: 'added', id: 'output.gain', name: 'Noise', to: '0.5' },
    ]);
    expect(reportFrom(base, withValues(['Noise', 0], ['Sine', 0.5], ['Saw', 1]))).toBe(
      'value changed: output.gain: "Sine" 0 -> 0.5\nvalue added: output.gain: "Noise" 0\n',
    );
  });

  it('a value that is gone from a shorter list: removed, with its old number', () => {
    const base = withValues(['Sine', 0], ['Saw', 0.5], ['Noise', 1]);
    const next = withValues(['Sine', 0], ['Noise', 1]);
    expect(reportFrom(base, next)).toBe('value removed: output.gain: "Saw" 0.5\n');
    expect(diffSnapshots(ok(base(minimalSnapshot())), next(minimalSnapshot()))).toEqual([
      { entity: 'value', change: 'removed', id: 'output.gain', name: 'Saw', from: '0.5' },
    ]);
  });

  it('equally long lists, another name at another position: removed and added, no guess', () => {
    expect(reportFrom(withValues(['A', 0], ['B', 0.5], ['C', 1]), withValues(['A', 0], ['C', 0.5], ['D', 1]))).toBe(
      'value removed: output.gain: "B" 0.5\nvalue changed: output.gain: "C" 1 -> 0.5\nvalue added: output.gain: "D" 1\n',
    );
  });

  it('a name that stands twice is matched by its position, and an unchanged one gives no line', () => {
    const base = withValues(['Free', 0], ['Free', 0.5], ['Sync', 1]);
    expect(reportFrom(base, base)).toBe('no change\n');
    expect(reportFrom(base, withValues(['Free', 0], ['Slow', 0.5], ['Sync', 1]))).toBe('value renamed: output.gain: "Free" -> "Slow"\n');
    expect(reportFrom(base, withValues(['Free', 0], ['Free', 0.6], ['Sync', 1]))).toBe('value changed: output.gain: "Free" 0.5 -> 0.6\n');
    expect(reportFrom(base, withValues(['Free', 0], ['Free', 0.5], ['Dub', 0.8], ['Sync', 1]))).toBe('value added: output.gain: "Dub" 0.8\n');
  });

  it('a list on one side only: every value added, or every value removed', () => {
    const list = withValues(['Low', 0], ['High', 1]);
    expect(report(list)).toBe('value added: output.gain: "Low" 0\nvalue added: output.gain: "High" 1\n');
    expect(formatChanges(diffSnapshots(ok(list(minimalSnapshot())), minimalSnapshot()))).toBe(
      'value removed: output.gain: "Low" 0\nvalue removed: output.gain: "High" 1\n',
    );
  });

  it('the value lines follow the member lines of their parameter, under its new ID', () => {
    const next = (s: Snapshot): Snapshot => ({
      ...withGain({
        id: 'output.level',
        defaultNormalizedValue: 0.25,
        values: [{ index: 0, name: 'Off', normalizedValue: 0 }, { index: 1, name: 'Active', normalizedValue: 1 }],
      })(s),
      adapter: { ...s.adapter, parameters: [{ semanticId: 'output.level', vstId: 0, title: 'Gain' }] },
    });
    expect(reportFrom(withValues(['Off', 0], ['On', 1]), next)).toBe(
      'parameter renamed: output.level: semantic ID "output.gain" -> "output.level"\n' +
        'parameter changed: output.level: default 0.5 -> 0.25\n' +
        'value renamed: output.level: "On" -> "Active"\n',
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

// specs/krate-demo-phase22/spec.md FR-022, SC-011; plan section 3.4.
describe('Phase 22 FR-022: a plugin preset with another ID and the same file', () => {
  /** Plugin presets, each `[ID, the digit its file hash is made of]`. */
  const withPresets = (...presets: readonly (readonly [string, string])[]) => (s: Snapshot): Snapshot => ({
    ...s,
    authoring: { ...s.authoring, presets: presets.map(([id]) => ({ ...initPreset, id })) },
    adapter: {
      ...s.adapter,
      presets: presets.map(([presetId, digit]) => ({ presetId, path: 'C:\\presets\\Any.vstpreset', sha256: digit.repeat(64) })),
    },
  });

  it('one removed and one added ID with the same file hash: one renamed line, under the new ID', () => {
    const next = withPresets(['bass.deep', 'e']);
    expect(reportFrom(withPresets(['bass.low', 'e']), next)).toBe('preset renamed: bass.deep: ID bass.low -> bass.deep\n');
    expect(diffSnapshots(ok(withPresets(['bass.low', 'e'])(minimalSnapshot())), next(minimalSnapshot()))).toEqual([
      { entity: 'preset', change: 'renamed', id: 'bass.deep', member: 'ID', from: 'bass.low', to: 'bass.deep' },
    ]);
  });

  it('the line stands at the place of the new ID', () => {
    expect(reportFrom(withPresets(['a.old', '1'], ['m.gone', '2']), withPresets(['z.new', '1'], ['n.added', '3']))).toBe(
      'preset removed: m.gone\npreset added: n.added\npreset renamed: z.new: ID a.old -> z.new\n',
    );
  });

  it('two removed presets with that hash, or two added ones: no renamed line', () => {
    expect(reportFrom(withPresets(['a.one', 'e'], ['a.two', 'e']), withPresets(['b.new', 'e']))).toBe(
      'preset removed: a.one\npreset removed: a.two\npreset added: b.new\n',
    );
    expect(reportFrom(withPresets(['a.one', 'e']), withPresets(['b.new', 'e'], ['b.other', 'e']))).toBe(
      'preset removed: a.one\npreset added: b.new\npreset added: b.other\n',
    );
  });

  it('a preset that stays and has the same hash does not count; another hash is no rename', () => {
    expect(reportFrom(withPresets(['a.one', 'e'], ['c.stays', 'e']), withPresets(['b.new', 'e'], ['c.stays', 'e']))).toBe(
      'preset renamed: b.new: ID a.one -> b.new\n',
    );
    expect(reportFrom(withPresets(['a.one', 'e']), withPresets(['b.new', 'f']))).toBe('preset removed: a.one\npreset added: b.new\n');
  });
});

describe('FR-038: pages, features, hints and patterns, matched by ID', () => {
  const kinds = [
    ['page', withPages([page]), withPages([]), withPages([{ ...page, name: 'Home' }]), 'page.main', ''],
    ['feature', withFeatures([feature]), withFeatures([]), withFeatures([{ ...feature, description: 'Level.' }]), 'feature.output', ''],
    ['hint', withHints([hint]), withHints([]), withHints([{ ...hint, relatedFeatureIds: [] }]), 'hint.level', ''],
    ['pattern', withPatterns([pattern]), withPatterns([]), withPatterns([{ ...pattern, durationMs: 2000 }]), 'pattern.single', ': events'],
  ] as const;

  it.each(kinds)('%s added', (entity, present, _absent, _changed, id) => {
    expect(report(present)).toBe(`${entity} added: ${id}\n`);
  });

  it.each(kinds)('%s removed', (entity, present, absent, _changed, id) => {
    expect(reportFrom(present, absent)).toBe(`${entity} removed: ${id}\n`);
  });

  it.each(kinds)('%s changed', (entity, present, _absent, changed, id, part) => {
    expect(reportFrom(present, changed)).toBe(`${entity} changed: ${id}${part}\n`);
  });

  // specs/krate-demo-phase22/spec.md FR-022.
  it('a pattern says which part changed: events, texts, or one line for each', () => {
    const events = withPatterns([{ ...pattern, events: pattern.events.slice(0, 1) }]);
    expect(reportFrom(withPatterns([pattern]), events)).toBe('pattern changed: pattern.single: events\n');
    expect(diffSnapshots(ok(withPatterns([pattern])(minimalSnapshot())), events(minimalSnapshot()))).toEqual([
      { entity: 'pattern', change: 'changed', id: 'pattern.single', member: 'events' },
    ]);
    expect(reportFrom(withPatterns([pattern]), withPatterns([{ ...pattern, name: 'One note' }]))).toBe(
      'pattern changed: pattern.single: texts\n',
    );
    expect(reportFrom(withPatterns([pattern]), withPatterns([{ ...pattern, description: 'A note.', durationMs: 2000 }]))).toBe(
      'pattern changed: pattern.single: events\npattern changed: pattern.single: texts\n',
    );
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

  it('one added, one removed and one relabelled element: one line each, by ID', () => {
    const next = withElements([{ ...tab, label: 'Start' }, region]);
    expect(reportFrom(withElements([tab, knob]), next)).toBe(
      'element removed: first.level_control\n' +
        'element added: first.new_region\n' +
        'element renamed: main.first_tab: label "First" -> "Start"\n',
    );
    expect(diffSnapshots(ok(withElements([tab, knob])(minimalSnapshot())), next(minimalSnapshot()))).toEqual([
      { entity: 'element', change: 'removed', id: 'first.level_control' },
      { entity: 'element', change: 'added', id: 'first.new_region' },
      { entity: 'element', change: 'renamed', id: 'main.first_tab', member: 'label', from: '"First"', to: '"Start"' },
    ]);
  });

  // specs/krate-demo-phase22/spec.md FR-022.
  const changedMembers: readonly (readonly [string, Partial<PresentationElement>, string])[] = [
    ['type', { type: 'panel' }, 'type "control" -> "panel"'],
    ['description', { description: 'The level.' }, 'description none -> "The level."'],
    ['parent', { parent: 'main.first_tab' }, 'parent none -> "main.first_tab"'],
    ['actions', { actions: ['highlight', 'select'] }, 'actions ["highlight"] -> ["highlight","select"]'],
    ['relatedParameters', { relatedParameters: ['output.gain'] }, 'relatedParameters none -> ["output.gain"]'],
    ['tags', { tags: ['level'] }, 'tags none -> ["level"]'],
    ['default', { default: { expanded: true } }, 'default none -> {"expanded":true}'],
  ];

  it.each(changedMembers)('changed: %s, one line with the member', (_name, patch, line) => {
    expect(reportFrom(withElements([knob]), withElements([{ ...knob, ...patch }]))).toBe(
      `element changed: first.level_control: ${line}\n`,
    );
  });

  it('several members of one element: one line each, the label first', () => {
    const next = withElements([{ ...knob, tags: ['level'], description: 'The level.', label: 'Gain' }]);
    expect(reportFrom(withElements([knob]), next)).toBe(
      'element renamed: first.level_control: label "Level" -> "Gain"\n' +
        'element changed: first.level_control: description none -> "The level."\n' +
        'element changed: first.level_control: tags none -> ["level"]\n',
    );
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

// specs/krate-demo-phase22/spec.md SC-011: every kind of FR-021 and FR-022 planted in one pair of snapshots.
describe('Phase 22 SC-011: the change list', () => {
  const element = (id: string, rest: Partial<PresentationElement> = {}): PresentationElement =>
    ({ id, type: 'control', label: 'Knob', actions: ['highlight'], ...rest });
  const parameter = (id: string, rest: Partial<DemoParameter> = {}): DemoParameter =>
    ({ ...bypass, id, name: 'Name', type: 'enumerated', stepCount: 2, values: [], ...rest });
  const value = (index: number, name: string, normalizedValue: number): ParameterValue => ({ index, name, normalizedValue });

  interface Parts {
    readonly version: string;
    readonly bundleDigit: string;
    readonly parameters: readonly (readonly [number, DemoParameter])[];
    readonly presets: readonly (readonly [string, string])[];
    readonly pages: readonly DemoPage[];
    readonly features: readonly DemoFeature[];
    readonly hints: readonly DemoScenarioHint[];
    readonly patterns: readonly DemoPattern[];
    readonly elements: readonly PresentationElement[];
    readonly pronunciation: readonly PronunciationEntry[];
    readonly covered: readonly CoveredElements[];
    readonly programs: number;
  }
  function snapshotOf(p: Parts): Snapshot {
    const s = minimalSnapshot();
    const apiVersion = { major: 1, minor: 0 } as const;
    return {
      ...s,
      plugin: { ...s.plugin, version: p.version },
      build: { ...s.build, pluginVersion: p.version, bundleSha256: p.bundleDigit.repeat(64) },
      authoring: {
        plugin: { ...s.authoring.plugin, version: p.version },
        parameters: p.parameters.map(([, entry]) => entry),
        pages: p.pages,
        features: p.features,
        presets: p.presets.map(([id]) => ({ ...initPreset, id })),
        scenarioHints: p.hints,
        patterns: p.patterns,
        pronunciation: p.pronunciation,
        coveredElements: p.covered,
      },
      adapter: {
        parameters: p.parameters.map(([vstId, entry]) => ({ semanticId: entry.id, vstId, title: 'Title' })),
        presets: p.presets.map(([presetId, digit]) => ({ presetId, path: 'C:\\presets\\Any.vstpreset', sha256: digit.repeat(64) })),
      },
      patterns: p.patterns,
      presentation: {
        capabilities: {
          apiVersion, pluginId: 'fixture', capabilities: [], highlightStyles: [], maxHighlights: 1, editorIndependentOperations: [],
        },
        schema: {
          apiVersion, pluginId: 'fixture', schemaRevision: 1, schemaGeneration: 1, elements: p.elements, actionTypes: [],
          capabilities: [], highlightStyles: [],
        },
      },
      midi: { controllers: [], programs: [{ channels: [0], count: p.programs }] },
    };
  }

  const before = snapshotOf({
    version: '1.0.0',
    bundleDigit: 'a',
    parameters: [
      [1, parameter('amp.gone')],
      [3, parameter('amp.old_name')],
      [4, parameter('osc.moved', { values: [value(0, 'Sine', 0), value(1, 'Saw', 0.5)] })],
      [5, parameter('osc.renamed', { values: [value(0, 'Off', 0), value(1, 'On', 1)] })],
      [6, parameter('osc.shorter', { values: [value(0, 'A', 0), value(1, 'B', 0.5), value(2, 'C', 1)] })],
      [7, parameter('osc.longer', { values: [value(0, 'A', 0), value(1, 'C', 1)] })],
      [8, parameter('osc.wave')],
    ],
    presets: [['bass.gone', '1'], ['bass.low', '2'], ['bass.same', '3']],
    pages: [page, { ...page, id: 'page.gone' }],
    features: [feature, { ...feature, id: 'feature.gone' }],
    hints: [hint, { ...hint, id: 'hint.gone' }],
    patterns: [pattern, { ...pattern, id: 'pattern.gone' }, { ...pattern, id: 'pattern.texts' }],
    elements: [element('a.gone'), element('b.label'), element('c.member')],
    pronunciation: [{ term: 'Gone', sayAs: 'gone' }, { term: 'Mass', sayAs: 'mass' }],
    covered: [{ panelId: 'p.gone', elementIds: ['b.label'] }, { panelId: 'p.kept', elementIds: ['b.label'] }],
    programs: 8,
  });
  const after = snapshotOf({
    version: '1.1.0',
    bundleDigit: 'b',
    parameters: [
      [2, parameter('amp.added')],
      [3, parameter('amp.new_name', { name: 'New' })],
      [4, parameter('osc.moved', { values: [value(0, 'Sine', 0), value(1, 'Saw', 0.75)] })],
      [5, parameter('osc.renamed', { values: [value(0, 'Off', 0), value(1, 'Active', 1)] })],
      [6, parameter('osc.shorter', { values: [value(0, 'A', 0), value(1, 'C', 1)] })],
      [7, parameter('osc.longer', { values: [value(0, 'A', 0), value(1, 'B', 0.5), value(2, 'C', 1)] })],
      [8, parameter('osc.wave', { defaultNormalizedValue: 0.5 })],
    ],
    presets: [['bass.added', '4'], ['bass.deep', '2'], ['bass.same', '5']],
    pages: [{ ...page, name: 'Home' }, { ...page, id: 'page.added' }],
    features: [{ ...feature, name: 'Out' }, { ...feature, id: 'feature.added' }],
    hints: [{ ...hint, title: 'Loud' }, { ...hint, id: 'hint.added' }],
    patterns: [{ ...pattern, durationMs: 2000 }, { ...pattern, id: 'pattern.added' }, { ...pattern, id: 'pattern.texts', name: 'Other' }],
    elements: [element('a.added'), element('b.label', { label: 'Dial' }), element('c.member', { description: 'A knob.' })],
    pronunciation: [{ term: 'Added', sayAs: 'added' }, { term: 'Mass', sayAs: 'mahss' }],
    covered: [{ panelId: 'p.added', elementIds: ['b.label'] }, { panelId: 'p.kept', elementIds: ['c.member'] }],
    programs: 16,
  });

  it('each kind of change: exactly these lines, in this order, with this text', () => {
    const lines = diffSnapshots(ok(before), after);
    expect(lines).toEqual([
      { entity: 'plugin', change: 'version', from: '1.0.0', to: '1.1.0' },
      { entity: 'plugin', change: 'bundle', from: 'a'.repeat(64), to: 'b'.repeat(64) },
      { entity: 'parameter', change: 'removed', id: 'amp.gone' },
      { entity: 'parameter', change: 'added', id: 'amp.added' },
      { entity: 'parameter', change: 'renamed', id: 'amp.new_name', member: 'semantic ID', from: '"amp.old_name"', to: '"amp.new_name"' },
      { entity: 'parameter', change: 'renamed', id: 'amp.new_name', member: 'name', from: '"Name"', to: '"New"' },
      { entity: 'value', change: 'changed', id: 'osc.moved', name: 'Saw', from: '0.5', to: '0.75' },
      { entity: 'value', change: 'renamed', id: 'osc.renamed', name: 'On', from: 'On', to: 'Active' },
      { entity: 'value', change: 'removed', id: 'osc.shorter', name: 'B', from: '0.5' },
      { entity: 'value', change: 'added', id: 'osc.longer', name: 'B', to: '0.5' },
      { entity: 'parameter', change: 'changed', id: 'osc.wave', member: 'default', from: '0', to: '0.5' },
      { entity: 'preset', change: 'added', id: 'bass.added' },
      { entity: 'preset', change: 'renamed', id: 'bass.deep', member: 'ID', from: 'bass.low', to: 'bass.deep' },
      { entity: 'preset', change: 'removed', id: 'bass.gone' },
      { entity: 'preset', change: 'changed', id: 'bass.same', member: 'file hash', from: '3'.repeat(64), to: '5'.repeat(64) },
      { entity: 'page', change: 'added', id: 'page.added' },
      { entity: 'page', change: 'removed', id: 'page.gone' },
      { entity: 'page', change: 'changed', id: 'page.main' },
      { entity: 'feature', change: 'added', id: 'feature.added' },
      { entity: 'feature', change: 'removed', id: 'feature.gone' },
      { entity: 'feature', change: 'changed', id: 'feature.output' },
      { entity: 'hint', change: 'added', id: 'hint.added' },
      { entity: 'hint', change: 'removed', id: 'hint.gone' },
      { entity: 'hint', change: 'changed', id: 'hint.level' },
      { entity: 'pattern', change: 'added', id: 'pattern.added' },
      { entity: 'pattern', change: 'removed', id: 'pattern.gone' },
      { entity: 'pattern', change: 'changed', id: 'pattern.single', member: 'events' },
      { entity: 'pattern', change: 'changed', id: 'pattern.texts', member: 'texts' },
      { entity: 'element', change: 'added', id: 'a.added' },
      { entity: 'element', change: 'removed', id: 'a.gone' },
      { entity: 'element', change: 'renamed', id: 'b.label', member: 'label', from: '"Knob"', to: '"Dial"' },
      { entity: 'element', change: 'changed', id: 'c.member', member: 'description', from: 'none', to: '"A knob."' },
      { entity: 'pronunciation', change: 'added', id: 'Added' },
      { entity: 'pronunciation', change: 'removed', id: 'Gone' },
      { entity: 'pronunciation', change: 'changed', id: 'Mass', member: 'sayAs', from: '"mass"', to: '"mahss"' },
      { entity: 'covered', change: 'added', id: 'p.added' },
      { entity: 'covered', change: 'removed', id: 'p.gone' },
      { entity: 'covered', change: 'changed', id: 'p.kept' },
      { entity: 'midi', change: 'changed', member: 'programs', from: '[{"channels":[0],"count":8}]', to: '[{"channels":[0],"count":16}]' },
    ]);
    expect(formatChanges(lines).split('\n')).toEqual([
      'plugin version: 1.0.0 -> 1.1.0',
      `bundle: ${'a'.repeat(64)} -> ${'b'.repeat(64)}`,
      'parameter removed: amp.gone',
      'parameter added: amp.added',
      'parameter renamed: amp.new_name: semantic ID "amp.old_name" -> "amp.new_name"',
      'parameter renamed: amp.new_name: name "Name" -> "New"',
      'value changed: osc.moved: "Saw" 0.5 -> 0.75',
      'value renamed: osc.renamed: "On" -> "Active"',
      'value removed: osc.shorter: "B" 0.5',
      'value added: osc.longer: "B" 0.5',
      'parameter changed: osc.wave: default 0 -> 0.5',
      'preset added: bass.added',
      'preset renamed: bass.deep: ID bass.low -> bass.deep',
      'preset removed: bass.gone',
      `preset changed: bass.same: file hash ${'3'.repeat(64)} -> ${'5'.repeat(64)}`,
      'page added: page.added',
      'page removed: page.gone',
      'page changed: page.main',
      'feature added: feature.added',
      'feature removed: feature.gone',
      'feature changed: feature.output',
      'hint added: hint.added',
      'hint removed: hint.gone',
      'hint changed: hint.level',
      'pattern added: pattern.added',
      'pattern removed: pattern.gone',
      'pattern changed: pattern.single: events',
      'pattern changed: pattern.texts: texts',
      'element added: a.added',
      'element removed: a.gone',
      'element renamed: b.label: label "Knob" -> "Dial"',
      'element changed: c.member: description none -> "A knob."',
      'pronunciation added: "Added"',
      'pronunciation removed: "Gone"',
      'pronunciation changed: "Mass": sayAs "mass" -> "mahss"',
      'covered added: p.added',
      'covered removed: p.gone',
      'covered changed: p.kept',
      'midi changed: programs [{"channels":[0],"count":8}] -> [{"channels":[0],"count":16}]',
      '',
    ]);
  });

  it('two equal snapshots: no change', () => {
    const lines = diffSnapshots(ok(before), structuredClone(before));
    expect(lines).toEqual([]);
    expect(formatChanges(lines)).toBe('no change\n');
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
