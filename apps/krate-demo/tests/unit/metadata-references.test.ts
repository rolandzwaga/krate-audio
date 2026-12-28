// Identifier uniqueness and reference checks over an authoring view: specs/krate-demo-phase6/spec.md FR-011, FR-032
// and SC-011; plan section 3.10 and section 7.2 row `metadata-references.test.ts`; tasks.md T015.

import { describe, expect, it } from 'vitest';

import { MetadataError } from '../../src/metadata/errors.ts';
import { checkIdentifiers, checkReferences } from '../../src/metadata/references.ts';
import type { AuthoringView, DemoPage, DemoParameter } from '../../src/metadata/types.ts';
import { fixtureDump, fixtureSidecar } from '../helpers/metadata-fixtures.ts';

/**
 * The fixture plugin's authoring view, built by hand from `fixtureSidecar()` (the semantic facts) and `fixtureDump()`
 * (the dump facts): Gain continuous with an 11-point table, Bypass boolean with the dump's two value names.
 */
function fixtureView(): AuthoringView {
  const sidecar = fixtureSidecar();
  const [gainDump, bypassDump] = fixtureDump();
  const [gainSide, bypassSide] = sidecar.parameters;
  if (gainDump === undefined || bypassDump === undefined || gainSide === undefined || bypassSide === undefined) {
    throw new Error('the fixture sidecar and dump each have two parameters');
  }
  const gain: DemoParameter = {
    id: gainSide.id,
    name: gainDump.title,
    description: gainSide.description,
    type: 'continuous',
    normalizedRange: [0, 1],
    defaultNormalizedValue: gainDump.defaultNormalizedValue,
    displayUnit: gainDump.units,
    displayFormat: {
      kind: 'table',
      default: '0.5',
      points: Array.from({ length: 11 }, (_, i) => ({ normalizedValue: i / 10, display: (i / 10).toFixed(1) })),
    },
    isAutomatable: gainDump.canAutomate,
    isReadOnly: gainDump.isReadOnly,
    page: 'main.controls_tab',
    documentationSectionIds: ['output-gain'],
  };
  const bypass: DemoParameter = {
    id: bypassSide.id,
    name: bypassDump.title,
    description: bypassSide.description,
    type: 'boolean',
    normalizedRange: [0, 1],
    defaultNormalizedValue: bypassDump.defaultNormalizedValue,
    displayUnit: bypassDump.units,
    displayFormat: { kind: 'values' },
    isAutomatable: bypassDump.canAutomate,
    isReadOnly: bypassDump.isReadOnly,
    stepCount: 1,
    values: [
      { index: 0, name: 'Off', normalizedValue: 0 },
      { index: 1, name: 'On', normalizedValue: 1 },
    ],
    page: 'main.controls_tab',
    documentationSectionIds: ['output-bypass'],
  };
  return {
    plugin: { id: sidecar.plugin.id, name: 'KrateDemoFixture', vendor: 'Krate Audio', version: '0.1.0' },
    parameters: [gain, bypass],
    pages: sidecar.pages,
    features: sidecar.features,
    presets: [],
    scenarioHints: [],
    patterns: [],
  };
}

/**
 * The fixture view with every relation of FR-032 in use and valid: a child page under `main.controls_tab`, a preset, a hint
 * naming the feature, both parameters and a pattern, and the pattern itself.
 */
function richView(): AuthoringView {
  const base = fixtureView();
  return {
    ...base,
    parameters: base.parameters.map((p) =>
      p.id === 'output.gain' ? { ...p, relatedParameterIds: ['output.bypass'] } : p,
    ),
    pages: [...base.pages, { id: 'page.detail', name: 'Detail', parameterIds: ['output.gain'], parentPageId: 'main.controls_tab' }],
    presets: [{ id: 'init.default', name: 'Default', category: '' }],
    scenarioHints: [
      {
        id: 'hint.level',
        title: 'Level',
        description: 'Ride the output level while a phrase plays.',
        relatedFeatureIds: ['feature.output'],
        requiredParameterIds: ['output.gain', 'output.bypass'],
        suggestedMidiPatternId: 'pattern.single_note',
      },
    ],
    patterns: [
      {
        id: 'pattern.single_note',
        name: 'Single note',
        description: 'One middle C for one second.',
        durationMs: 1000,
        events: [
          { timeMs: 0, type: 'noteOn', note: 60, velocity: 100 },
          { timeMs: 1000, type: 'noteOff', note: 60 },
        ],
      },
    ],
  };
}

function caught(run: () => void): MetadataError {
  try {
    run();
  } catch (e) {
    if (e instanceof MetadataError) return e;
    throw e;
  }
  throw new Error('expected a MetadataError, nothing was thrown');
}

/** Asserts `checkReferences(view)` refuses `unknown_reference` naming entry, field and ID in data and message. */
function expectUnknown(view: AuthoringView, entry: string, field: string, id: string): void {
  const error = caught(() => {
    checkReferences(view);
  });
  expect(error.name_).toBe('unknown_reference');
  expect(error.data).toEqual({ entry, field, id });
  expect(error.message).toContain(entry);
  expect(error.message).toContain(field);
  expect(error.message).toContain(id);
}

function withPages(view: AuthoringView, change: (p: DemoPage) => DemoPage): AuthoringView {
  return { ...view, pages: view.pages.map(change) };
}

describe('checkIdentifiers (FR-011)', () => {
  it('full fixture view accepted', () => {
    expect(() => {
      checkIdentifiers(fixtureView());
    }).not.toThrow();
    expect(() => {
      checkIdentifiers(richView());
    }).not.toThrow();
  });

  it('page and preset sharing an ID → duplicate_id naming both', () => {
    const view: AuthoringView = { ...fixtureView(), presets: [{ id: 'main.controls_tab', name: 'Main', category: '' }] };
    const error = caught(() => {
      checkIdentifiers(view);
    });
    expect(error.name_).toBe('duplicate_id');
    expect(error.data).toEqual({
      id: 'main.controls_tab',
      entries: [
        { kind: 'page', id: 'main.controls_tab' },
        { kind: 'preset', id: 'main.controls_tab' },
      ],
    });
    expect(error.message).toContain('page main.controls_tab');
    expect(error.message).toContain('preset main.controls_tab');
  });

  it('two entries of one kind sharing an ID → duplicate_id', () => {
    const base = fixtureView();
    const [gain] = base.parameters;
    if (gain === undefined) throw new Error('fixture has a gain parameter');
    const error = caught(() => {
      checkIdentifiers({ ...base, parameters: [...base.parameters, gain] });
    });
    expect(error.name_).toBe('duplicate_id');
    expect(error.data).toEqual({
      id: 'output.gain',
      entries: [
        { kind: 'parameter', id: 'output.gain' },
        { kind: 'parameter', id: 'output.gain' },
      ],
    });
  });

  it('a scenario hint and a pattern sharing an ID → duplicate_id', () => {
    const base = richView();
    const error = caught(() => {
      checkIdentifiers({ ...base, scenarioHints: base.scenarioHints.map((h) => ({ ...h, id: 'pattern.single_note' })) });
    });
    expect(error.name_).toBe('duplicate_id');
    expect(error.data).toEqual({
      id: 'pattern.single_note',
      entries: [
        { kind: 'scenarioHint', id: 'pattern.single_note' },
        { kind: 'pattern', id: 'pattern.single_note' },
      ],
    });
  });
});

describe('checkReferences (FR-032)', () => {
  it('full fixture view accepted', () => {
    expect(() => {
      checkReferences(fixtureView());
    }).not.toThrow();
  });

  it('every relation in use and valid accepted', () => {
    expect(() => {
      checkReferences(richView());
    }).not.toThrow();
  });

  it("a parameter's relatedParameterIds naming an unknown parameter", () => {
    const base = fixtureView();
    expectUnknown(
      {
        ...base,
        parameters: base.parameters.map((p) =>
          p.id === 'output.gain' ? { ...p, relatedParameterIds: ['output.missing'] } : p,
        ),
      },
      'output.gain',
      'relatedParameterIds',
      'output.missing',
    );
  });

  it("a feature's relatedParameterIds naming an unknown parameter", () => {
    const base = fixtureView();
    expectUnknown(
      { ...base, features: base.features.map((f) => ({ ...f, relatedParameterIds: ['output.gain', 'output.missing'] })) },
      'feature.output',
      'relatedParameterIds',
      'output.missing',
    );
  });

  it("a scenario hint's requiredParameterIds naming an unknown parameter", () => {
    const base = richView();
    expectUnknown(
      { ...base, scenarioHints: base.scenarioHints.map((h) => ({ ...h, requiredParameterIds: ['output.missing'] })) },
      'hint.level',
      'requiredParameterIds',
      'output.missing',
    );
  });

  it("a page's parameterIds naming an unknown parameter", () => {
    expectUnknown(
      withPages(fixtureView(), (p) => ({ ...p, parameterIds: [...p.parameterIds, 'output.missing'] })),
      'main.controls_tab',
      'parameterIds',
      'output.missing',
    );
  });

  it("a parameter's page naming an unknown page", () => {
    const base = fixtureView();
    expectUnknown(
      { ...base, parameters: base.parameters.map((p) => (p.id === 'output.bypass' ? { ...p, page: 'page.missing' } : p)) },
      'output.bypass',
      'page',
      'page.missing',
    );
  });

  it("a feature's relatedPageIds naming an unknown page", () => {
    const base = fixtureView();
    expectUnknown(
      { ...base, features: base.features.map((f) => ({ ...f, relatedPageIds: ['page.missing'] })) },
      'feature.output',
      'relatedPageIds',
      'page.missing',
    );
  });

  it("a page's parentPageId naming an unknown page", () => {
    expectUnknown(
      withPages(fixtureView(), (p) => ({ ...p, parentPageId: 'page.missing' })),
      'main.controls_tab',
      'parentPageId',
      'page.missing',
    );
  });

  it("a scenario hint's relatedFeatureIds naming an unknown feature", () => {
    const base = richView();
    expectUnknown(
      { ...base, scenarioHints: base.scenarioHints.map((h) => ({ ...h, relatedFeatureIds: ['feature.missing'] })) },
      'hint.level',
      'relatedFeatureIds',
      'feature.missing',
    );
  });

  it("a scenario hint's suggestedMidiPatternId naming an unknown pattern", () => {
    const base = richView();
    expectUnknown(
      { ...base, scenarioHints: base.scenarioHints.map((h) => ({ ...h, suggestedMidiPatternId: 'pattern.missing' })) },
      'hint.level',
      'suggestedMidiPatternId',
      'pattern.missing',
    );
  });

  it('a reference to an entry of another kind is unknown (a parameter ID as a page)', () => {
    const base = fixtureView();
    expectUnknown(
      { ...base, features: base.features.map((f) => ({ ...f, relatedPageIds: ['output.gain'] })) },
      'feature.output',
      'relatedPageIds',
      'output.gain',
    );
  });

  it("a parameter naming a page that does not list it in parameterIds", () => {
    const view = withPages(fixtureView(), (p) => ({ ...p, parameterIds: ['output.gain'] }));
    const error = caught(() => {
      checkReferences(view);
    });
    expect(error.name_).toBe('unknown_reference');
    expect(error.data).toEqual({ entry: 'output.bypass', field: 'page', id: 'main.controls_tab' });
    expect(error.message).toContain('output.bypass');
    expect(error.message).toContain('main.controls_tab');
    expect(error.message).toContain('parameterIds');
  });

  it('a parameter with no page may be listed by a page (Q2: a page lists every parameter visible on it)', () => {
    const base = richView();
    const view: AuthoringView = {
      ...base,
      parameters: base.parameters.map((p) => {
        if (p.id !== 'output.gain') return p;
        const { page, ...rest } = p;
        expect(page).toBe('main.controls_tab'); // the home dropped here is the page that lists it
        return rest;
      }),
    };
    expect(() => {
      checkReferences(view);
    }).not.toThrow();
  });

  it('parentPageId cycle → page_cycle', () => {
    const base = richView();
    const view = withPages(base, (p) => (p.id === 'main.controls_tab' ? { ...p, parentPageId: 'page.detail' } : p));
    const error = caught(() => {
      checkReferences(view);
    });
    expect(error.name_).toBe('page_cycle');
    expect(error.data).toEqual({
      entry: 'page.detail',
      field: 'parentPageId',
      id: 'main.controls_tab',
      cycle: ['main.controls_tab', 'page.detail'],
    });
    expect(error.message).toContain('main.controls_tab');
    expect(error.message).toContain('page.detail');
  });

  it('self-parent → page_cycle', () => {
    const view = withPages(fixtureView(), (p) => ({ ...p, parentPageId: p.id }));
    const error = caught(() => {
      checkReferences(view);
    });
    expect(error.name_).toBe('page_cycle');
    expect(error.data).toEqual({ entry: 'main.controls_tab', field: 'parentPageId', id: 'main.controls_tab', cycle: ['main.controls_tab'] });
  });
});
