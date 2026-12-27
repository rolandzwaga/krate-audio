// The check of a plugin's presentation answers before a snapshot stores them (specs/krate-demo-phase12/spec.md FR-019,
// SC-009; plan.md section 3.7; tasks.md T020): a good pair gives no problem, each defect gives one that names its element.
// The good pair is the contract fixture; every defect is an edit of it.

import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import type { ContractErrorDocument, PresentationElement } from '../../src/host/presentation-types.ts';
import { presentationProblems } from '../../src/metadata/presentation-check.ts';
import type { Snapshot, SnapshotPresentation } from '../../src/metadata/types.ts';

function goodPair(): { snapshot: Snapshot; presentation: SnapshotPresentation } {
  const file = new URL('../../contracts/plugin-metadata/fixtures/valid/snapshot-with-presentation.json', import.meta.url);
  const { presentation, ...snapshot } = JSON.parse(fs.readFileSync(file, 'utf8')) as Snapshot;
  if (presentation === undefined) throw new Error('the fixture has no presentation');
  return { snapshot, presentation };
}

type Problems = ReturnType<typeof presentationProblems>;

/** The problems after `edit` replaced members of either answer. */
function problemsWith(edit: (good: SnapshotPresentation) => Partial<SnapshotPresentation>): Problems {
  const { snapshot, presentation } = goodPair();
  return presentationProblems({ ...presentation, ...edit(presentation) }, snapshot);
}

/** The problems after `change` replaced members of the elements named by its keys, and `added` were appended. */
function problemsOf(
  change: Readonly<Record<string, Partial<PresentationElement>>>,
  added: readonly PresentationElement[] = [],
): Problems {
  return problemsWith(({ schema }) => {
    for (const id of Object.keys(change)) {
      if (!schema.elements.some((e) => e.id === id)) throw new Error(`the fixture has no element ${id}`);
    }
    return { schema: { ...schema, elements: [...schema.elements.map((e) => ({ ...e, ...change[e.id] })), ...added] } };
  });
}

/** One problem, about `elementId`, whose text names it and every one of `words`. */
function expectOne(problems: Problems, elementId: string, ...words: readonly string[]): void {
  expect(problems.map((p) => p.elementId)).toEqual([elementId]);
  for (const word of [elementId, ...words]) expect(problems[0]?.text).toContain(word);
}

/** One problem that is about no element, whose text matches `text`. */
function expectOneWithoutElement(problems: Problems, text: RegExp): void {
  expect(problems).toHaveLength(1);
  expect(problems[0]).not.toHaveProperty('elementId');
  expect(problems[0]?.text).toMatch(text);
}

/** A plugin's refusal: the snapshot's shape accepts it in place of either answer (plan section 4.3). */
const ERROR: ContractErrorDocument = {
  apiVersion: { major: 1, minor: 0 },
  error: { code: 'action_execution_failed', message: 'the provider is shutting down' },
};

describe('presentationProblems (FR-019)', () => {
  it('a good pair gives []', () => {
    const { snapshot, presentation } = goodPair();
    expect(presentationProblems(presentation, snapshot)).toEqual([]);
  });

  it('a schema without any tab, and one without any element, give []', () => {
    const control: PresentationElement = { id: 'output.knob', type: 'control', label: 'Knob', actions: ['highlight'] };
    for (const elements of [[control], []]) {
      expect(problemsWith(({ schema }) => ({ schema: { ...schema, elements } }))).toEqual([]);
    }
  });

  it("another plugin's answers: names both plugins", () => {
    const problems = problemsWith(({ capabilities, schema }) => ({
      capabilities: { ...capabilities, pluginId: 'other_synth' },
      schema: { ...schema, pluginId: 'other_synth' },
    }));
    expectOneWithoutElement(problems, /other_synth.*fixture/);
  });

  it('the two documents disagree on the plugin: names both', () => {
    const problems = problemsWith(({ capabilities }) => ({ capabilities: { ...capabilities, pluginId: 'other_synth' } }));
    expectOneWithoutElement(problems, /capabilities.*other_synth.*schema.*fixture/);
  });

  it('an error document in place of either answer: names the answer and the code', () => {
    const capabilities = ERROR as unknown as SnapshotPresentation['capabilities'];
    const schema = ERROR as unknown as SnapshotPresentation['schema'];
    expectOneWithoutElement(problemsWith(() => ({ capabilities })), /capabilities.*action_execution_failed/);
    expectOneWithoutElement(problemsWith(() => ({ schema })), /schema.*action_execution_failed/);
    expect(problemsWith(() => ({ capabilities, schema }))).toHaveLength(2);
  });

  it('a malformed element: the intake refuses the schema, and the element is named', () => {
    expectOne(problemsOf({ 'output.mode_control': { label: '' } }), 'output.mode_control', '/elements/7/label');
  });

  it('a malformed schema outside its elements is about no element', () => {
    const problems = problemsWith(({ schema }) => ({ schema: { ...schema, schemaRevision: 0 } }));
    expectOneWithoutElement(problems, /\/schemaRevision/);
  });

  it('an ID used twice', () => {
    const twin: PresentationElement = { id: 'output.gain_control', type: 'control', label: 'Gain', actions: [] };
    expectOne(problemsOf({}, [twin]), 'output.gain_control');
  });

  it('a missing parent', () => {
    expectOne(problemsOf({ 'output.gain_control': { parent: 'main.gone_panel' } }), 'output.gain_control', 'main.gone_panel');
  });

  it('a cycle is reported once, whatever hangs below it', () => {
    const problems = problemsOf({ 'main.output_panel': { parent: 'output.gain_control' } });
    expectOne(problems, 'main.output_panel', 'output.gain_control', 'cycle');
  });

  it('an element that is its own parent is a cycle, and two cycles are two problems', () => {
    expectOne(problemsOf({ 'output.mode_control': { parent: 'output.mode_control' } }), 'output.mode_control', 'cycle');
    const two = problemsOf({
      'main.output_panel': { parent: 'output.gain_control' },
      'output.mode_control': { parent: 'output.mode_control' },
    });
    expect(two.map((p) => p.elementId)).toEqual(['main.output_panel', 'output.mode_control']);
  });

  it('a tab group without a default, at the top level and below a tab', () => {
    expectOne(problemsOf({ 'page.main': { default: {} } }), 'page.main', 'page.advanced');
    expectOne(problemsOf({ 'advanced.shape_tab': { default: { selected: false } } }), 'advanced.shape_tab',
      'advanced.meter_tab', 'page.advanced');
  });

  it('a tab group with two defaults: the second is the element, and the text names the first too', () => {
    expectOne(problemsOf({ 'page.advanced': { default: { selected: true } } }), 'page.advanced', 'page.main');
    expectOne(problemsOf({ 'advanced.meter_tab': { default: { selected: true } } }), 'advanced.meter_tab',
      'advanced.shape_tab');
  });

  it('an unknown relatedParameters entry: each one is a problem', () => {
    const problems = problemsOf({ 'output.gain_control': { relatedParameters: ['gain', 'output.gain', 'page.main'] } });
    expect(problems.map((p) => p.elementId)).toEqual(['output.gain_control', 'output.gain_control']);
    expect(problems[0]?.text).toContain('"gain"');
    expect(problems[1]?.text).toContain('"page.main"');
  });
});

// Phase 18 FR-011, SC-004 (specs/krate-demo-phase18/plan.md section 3.3; tasks.md T020). The expected texts are plan 3.3's.
describe("presentationProblems: the sidecar's covered elements (Phase 18 FR-011)", () => {
  type Covered = NonNullable<Snapshot['authoring']['coveredElements']>;

  const PANEL = 'main.output_panel';
  const SIDE = 'main.side_panel';
  const MODE = 'output.mode_control';
  /** Beside the fixture's elements: a panel that opens, one that never changes, and a section that only collapses. */
  const ADDED: readonly PresentationElement[] = [
    { id: SIDE, type: 'panel', label: 'Side', parent: 'page.main', actions: ['open', 'close'] },
    { id: 'main.fixed_panel', type: 'panel', label: 'Fixed', parent: 'page.main', actions: ['highlight'], default: { expanded: true } },
    { id: 'main.shut_section', type: 'section', label: 'Shut', parent: 'page.main', actions: ['collapse'], default: { expanded: true } },
  ];

  function coveredProblems(
    coveredElements: Covered,
    edit: (schema: SnapshotPresentation['schema']) => Partial<SnapshotPresentation['schema']> = () => ({}),
  ): Problems {
    const { snapshot, presentation } = goodPair();
    const schema = { ...presentation.schema, elements: [...presentation.schema.elements, ...ADDED] };
    return presentationProblems(
      { ...presentation, schema: { ...schema, ...edit(schema) } },
      { ...snapshot, authoring: { ...snapshot.authoring, coveredElements } },
    );
  }

  it('no relation, an empty one and one that fits give []', () => {
    const { snapshot, presentation } = goodPair();
    expect(snapshot.authoring).not.toHaveProperty('coveredElements');
    expect(presentationProblems(presentation, snapshot)).toEqual([]);
    expect(coveredProblems([])).toEqual([]);
    // Two panels may cover one element; a covering panel offers `expand` or `open`.
    expect(coveredProblems([
      { panelId: PANEL, elementIds: [MODE, 'page.advanced'] },
      { panelId: SIDE, elementIds: [MODE] },
    ])).toEqual([]);
  });

  it.each<{ readonly name: string; readonly covered: Covered; readonly elementId: string; readonly text: string }>([
    {
      name: '1, an unknown covered element', covered: [{ panelId: PANEL, elementIds: ['output.gone'] }], elementId: 'output.gone',
      text: 'coveredElements names "output.gone", which the plugin\'s presentation schema does not have',
    },
    {
      name: '1, an unknown panel', covered: [{ panelId: 'main.gone_panel', elementIds: [MODE] }], elementId: 'main.gone_panel',
      text: 'coveredElements names "main.gone_panel", which the plugin\'s presentation schema does not have',
    },
    {
      name: '2, an element listed twice', covered: [{ panelId: PANEL, elementIds: [MODE, 'page.advanced', MODE] }], elementId: MODE,
      text: 'coveredElements lists "output.mode_control" twice for the panel "main.output_panel"',
    },
    {
      name: '3, two entries for one panel',
      covered: [{ panelId: PANEL, elementIds: [MODE] }, { panelId: PANEL, elementIds: ['page.advanced'] }], elementId: PANEL,
      text: 'coveredElements has two entries for the panel "main.output_panel"',
    },
    {
      name: '4, no panel or section', covered: [{ panelId: 'output.gain_control', elementIds: [MODE] }], elementId: 'output.gain_control',
      text: 'coveredElements names "output.gain_control" as a covering panel, but it is no panel or section that can be expanded',
    },
    {
      name: '4, a panel declared expanded without an expand or open action',
      covered: [{ panelId: 'main.fixed_panel', elementIds: [MODE] }], elementId: 'main.fixed_panel',
      text: 'coveredElements names "main.fixed_panel" as a covering panel, but it is no panel or section that can be expanded',
    },
    {
      name: '4, a section that only collapses', covered: [{ panelId: 'main.shut_section', elementIds: [MODE] }],
      elementId: 'main.shut_section',
      text: 'coveredElements names "main.shut_section" as a covering panel, but it is no panel or section that can be expanded',
    },
    {
      name: '5, the panel itself', covered: [{ panelId: PANEL, elementIds: [PANEL] }], elementId: PANEL,
      text: 'the panel "main.output_panel" cannot cover itself',
    },
    {
      name: '6, an element two levels inside the panel', covered: [{ panelId: PANEL, elementIds: ['output.gain_tooltip'] }],
      elementId: 'output.gain_tooltip',
      text: '"output.gain_tooltip" is inside the panel "main.output_panel", which therefore does not cover it',
    },
    {
      name: '7, a covering panel of a later entry',
      covered: [{ panelId: PANEL, elementIds: [SIDE] }, { panelId: SIDE, elementIds: [MODE] }], elementId: SIDE,
      text: '"main.side_panel" is a covering panel itself and cannot be covered by "main.output_panel"',
    },
  ])('case $name', ({ covered, elementId, text }) => {
    expect(coveredProblems(covered)).toEqual([{ elementId, text, from: 'sidecar' }]);
  });

  it('every finding is a problem of its own', () => {
    const problems = coveredProblems([
      { panelId: PANEL, elementIds: ['output.gone', PANEL, 'output.gain_tooltip'] },
      { panelId: 'output.gain_control', elementIds: [MODE] },
    ]);
    expect(problems.map((p) => [p.elementId, p.from])).toEqual([
      ['output.gone', 'sidecar'], [PANEL, 'sidecar'], ['output.gain_tooltip', 'sidecar'], ['output.gain_control', 'sidecar'],
    ]);
  });

  it("the schema's own problems come first and have no origin", () => {
    const problems = coveredProblems([{ panelId: PANEL, elementIds: ['output.gone'] }], ({ elements }) => ({
      elements: elements.map((e) => (e.id === MODE ? { ...e, parent: 'main.gone_panel' } : e)),
    }));
    expect(problems.map((p) => p.elementId)).toEqual([MODE, 'output.gone']);
    expect(problems[0]).not.toHaveProperty('from');
    expect(problems[1]).toHaveProperty('from', 'sidecar');
  });

  it('a schema that the intake refuses gives only its own problem', () => {
    const problems = coveredProblems([{ panelId: 'main.gone_panel', elementIds: ['output.gone'] }], () => ({ schemaRevision: 0 }));
    expectOneWithoutElement(problems, /\/schemaRevision/);
    expect(problems[0]).not.toHaveProperty('from');
  });
});
