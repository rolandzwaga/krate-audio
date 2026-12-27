// FR-040 (`tables`), tasks.md correction 3: the authoring tables over the example snapshot, which Phase 8's
// catalog.json reads (specs/krate-demo-phase7/plan.md section 3.15; tasks.md T024).

import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot, SnapshotMidi, SnapshotPresentation } from '../../src/metadata/types.ts';
import { indexCatalog, stepsOf } from '../../src/validator/catalog.ts';
import { createDemoFileValidator } from '../../src/validator/index.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { RULES } from '../../src/validator/rules.ts';
import { PLUGIN_MIDI_ACTIONS, tables } from '../../src/validator/tables.ts';
import { ACTION_KINDS, TIMING_CLASS } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR, exampleSnapshot, readFixtureJson } from '../helpers/demo-files.ts';

const snapshot = exampleSnapshot();
const t = tables(snapshot);

describe('tables(exampleSnapshot()).actions', () => {
  it('lists the 28 ACTION_KINDS in order with their timing class', () => {
    expect(t.actions).toHaveLength(28);
    expect(t.actions.map((a) => ({ type: a.type, action: a.action }))).toEqual(
      ACTION_KINDS.map((k) => ({ type: k.type, action: k.action })),
    );
    for (const [i, kind] of ACTION_KINDS.entries()) {
      expect(t.actions[i]?.timingClass).toBe(TIMING_CLASS(kind));
    }
  });

  it('marks select_page and every presentation action unsupported, every other kind supported', () => {
    for (const a of t.actions) {
      const unsupported = a.type === 'select_page' || a.type === 'presentation';
      expect(a.supported, `${a.type}${a.action === undefined ? '' : `/${a.action}`}`).toBe(!unsupported);
    }
    expect(t.actions.filter((a) => !a.supported)).toHaveLength(13);
    expect(t.actions.filter((a) => a.supported)).toHaveLength(15);
  });

  it('carries no action member on a kind without one', () => {
    for (const a of t.actions.filter((x) => x.type !== 'midi' && x.type !== 'presentation')) {
      expect(Object.hasOwn(a, 'action')).toBe(false);
    }
  });
});

describe('tables(exampleSnapshot()).limits and .rules', () => {
  it('limits deep-equal LIMITS', () => {
    expect(t.limits).toEqual(LIMITS);
  });

  it('rules list every registry row with id, severity, trigger and fixHint, in registry order', () => {
    expect(t.rules).toEqual(
      RULES.map((r) => ({ id: r.id, severity: r.severity, trigger: r.trigger, fixHint: r.fixHint })),
    );
    expect(t.rules).toHaveLength(RULES.length);
  });
});

describe('tables(exampleSnapshot()).catalog', () => {
  it('gives each parameter its id, type, steps, isAutomatable and isReadOnly in snapshot order', () => {
    expect(t.catalog.parameters).toEqual(
      snapshot.authoring.parameters.map((p) => ({
        id: p.id,
        type: p.type,
        steps: stepsOf(p),
        isAutomatable: p.isAutomatable,
        isReadOnly: p.isReadOnly,
      })),
    );
    expect(t.catalog.parameters).toHaveLength(8);
    const cutoff = t.catalog.parameters.find((p) => p.id === 'filter.cutoff');
    expect(cutoff?.steps).toBe('continuous');
    const wave = t.catalog.parameters.find((p) => p.id === 'osc.wave');
    expect(Array.isArray(wave?.steps)).toBe(true);
  });

  it('lists presets, pages, features and patterns as ID lists in snapshot order', () => {
    expect(t.catalog.presets).toEqual(snapshot.authoring.presets.map((p) => p.id));
    expect(t.catalog.pages).toEqual(snapshot.authoring.pages.map((p) => p.id));
    expect(t.catalog.features).toEqual(snapshot.authoring.features.map((f) => f.id));
    expect(t.catalog.patterns).toEqual(snapshot.authoring.patterns.map((p) => p.id));
    for (const list of [t.catalog.presets, t.catalog.pages, t.catalog.features, t.catalog.patterns]) {
      expect(list.length).toBeGreaterThan(0);
    }
  });
});

describe('tables().catalog.scenarioHints (Phase 8 FR-020)', () => {
  it('lists scenarioHints in snapshot order', () => {
    const s = exampleSnapshot();
    const hints = tables(s).catalog.scenarioHints;
    expect(hints).toEqual(s.authoring.scenarioHints.map((h) => h.id));
    expect(hints.length).toBeGreaterThanOrEqual(1);
  });

  it.each([
    ['example', exampleSnapshot()],
    ['profundum', readSnapshot(path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json'))],
  ] as const)('FR-020 the catalog ID sets equal indexCatalog\'s (%s)', (name, s) => {
    const tt = tables(s);
    const c = indexCatalog(s);
    const parameters = new Set(tt.catalog.parameters.map((p) => p.id));
    const presets = new Set(tt.catalog.presets);
    const pages = new Set(tt.catalog.pages);
    const features = new Set(tt.catalog.features);
    const patterns = new Set(tt.catalog.patterns);
    const scenarioHints = new Set(tt.catalog.scenarioHints);
    expect(parameters).toEqual(new Set(c.parameters.keys()));
    expect(presets).toEqual(new Set(c.presets));
    expect(pages).toEqual(new Set(c.pages));
    expect(features).toEqual(new Set(c.features.keys()));
    expect(patterns).toEqual(new Set(c.patterns.keys()));
    expect(scenarioHints).toEqual(new Set(s.authoring.scenarioHints.map((h) => h.id)));
    const union = new Set([...parameters, ...presets, ...pages, ...features, ...patterns, ...scenarioHints]);
    expect(union.size).toBe(c.allIds.size);
    for (const id of c.allIds) expect(union.has(id), id).toBe(true);
    if (name === 'profundum') {
      expect([
        tt.catalog.parameters.length,
        tt.catalog.presets.length,
        tt.catalog.pages.length,
        tt.catalog.features.length,
        tt.catalog.patterns.length,
        tt.catalog.scenarioHints.length,
      ]).toEqual([91, 73, 5, 15, 3, 10]);
    }
  });
});

describe('tables().presentation and its action support (krate-demo-phase12 FR-031)', () => {
  const documents: SnapshotPresentation = {
    schema: readFixtureJson('example/presentation/schema.json') as SnapshotPresentation['schema'],
    capabilities: readFixtureJson('example/presentation/capabilities.json') as SnapshotPresentation['capabilities'],
  };
  const withDocuments = (change: Partial<SnapshotPresentation> = {}): Snapshot =>
    ({ ...exampleSnapshot(), presentation: { ...documents, ...change } });
  /** The presentation kinds and select_page that are not supported. */
  const unsupported = (s: Snapshot): string[] =>
    tables(s).actions.filter((a) => !a.supported).map((a) => a.action ?? a.type);
  const withElements = (change: (e: SnapshotPresentation['schema']['elements'][number]) => SnapshotPresentation['schema']['elements'][number]): Snapshot =>
    withDocuments({ schema: { ...documents.schema, elements: documents.schema.elements.map(change) } });

  it('lists the elements in the schema\'s order with name, actions and defaults, the styles and the limit', () => {
    const { presentation } = tables(withDocuments());
    expect(presentation.elements.map((e) => e.id)).toEqual([
      'page.main', 'page.filter', 'main.filter_tab', 'filter.cutoff_control', 'filter.cutoff_control.tooltip',
      'osc.wave_popup', 'env.envelope_panel', 'env.attack_control', 'main.voice_scroll', 'main.voice_region',
    ]);
    expect(presentation.elements[0]).toStrictEqual({
      id: 'page.main', type: 'tab', name: 'Main', description: 'Shows the main page',
      actions: ['select', 'highlight', 'clear_highlight'], relatedParameters: [], default: { selected: true },
    });
    expect(presentation.elements[3]).toStrictEqual({
      id: 'filter.cutoff_control', type: 'control', name: 'Cutoff', parent: 'main.filter_tab',
      actions: ['highlight', 'clear_highlight'], relatedParameters: ['filter.cutoff'],
    });
    expect(presentation.elements[6]?.default).toStrictEqual({ expanded: false });
    expect(presentation.highlightStyles).toEqual(['demo_focus']);
    expect(presentation.maxHighlights).toBe(2);
  });

  it('supports every kind the example documents offer', () => {
    expect(unsupported(withDocuments())).toEqual([]);
  });

  it('does not support scroll_to when no element offers it', () => {
    expect(unsupported(withElements((e) => ({ ...e, actions: e.actions.filter((a) => a !== 'scroll_to') }))))
      .toEqual(['scroll_to']);
  });

  it('does not support clear_all_highlights without the capability highlighting', () => {
    const { capabilities } = documents;
    expect(unsupported(withDocuments({
      capabilities: { ...capabilities, capabilities: capabilities.capabilities.filter((c) => c !== 'highlighting') },
    }))).toEqual(['clear_all_highlights']);
  });

  it('does not support select_page when no page has a tab; one page is enough', () => {
    const noSelect = (ids: readonly string[]): Snapshot => withElements((e) =>
      (ids.includes(e.id) ? { ...e, actions: e.actions.filter((a) => a !== 'select') } : e));
    expect(unsupported(noSelect(['page.main', 'page.filter']))).toEqual(['select_page']);
    expect(unsupported(noSelect(['page.main']))).toEqual([]);
  });

  it('without a schema: no element, no style, no limit, no presentation action', () => {
    expect(t.presentation).toEqual({ elements: [], highlightStyles: [], maxHighlights: null });
    expect(unsupported(snapshot)).toHaveLength(13);
  });

  it('with documents the rules refuse, the same as without', () => {
    const s = withDocuments({ capabilities: { ...documents.capabilities, pluginId: 'other_synth' } });
    expect(tables(s).presentation).toEqual(t.presentation);
    expect(unsupported(s)).toEqual(unsupported(snapshot));
  });
});

describe('tables().midi and its action support (krate-demo-phase25 FR-043, FR-044)', () => {
  const SIX = ['pitch_bend', 'mod_wheel', 'sustain_pedal', 'aftertouch', 'control_change', 'program_change'];
  type Controller = SnapshotMidi['controllers'][number];
  const controller = (change: Pick<Controller, 'type'> & Partial<Controller>): Controller =>
    ({ name: 'Planted', channels: [0], default: 0, target: 1, ...change });
  const withMidi = (midi: Partial<SnapshotMidi>): Snapshot => ({ ...snapshot, midi: { controllers: [], programs: [], ...midi } });
  const withoutMidi = (): Snapshot => {
    const { midi, ...older } = snapshot;
    expect(midi).toBeDefined();
    return older;
  };
  /** Those of the six actions that are supported, in the order of the action kinds. */
  const supported = (s: Snapshot): (string | undefined)[] =>
    tables(s).actions.filter((a) => a.type === 'midi' && SIX.includes(a.action ?? '') && a.supported).map((a) => a.action);

  it('PLUGIN_MIDI_ACTIONS is the six actions that play no notes', () => {
    expect([...PLUGIN_MIDI_ACTIONS]).toEqual(SIX);
    expect(ACTION_KINDS.filter((k) => k.type === 'midi' && !PLUGIN_MIDI_ACTIONS.has(k.action ?? '')).map((k) => k.action))
      .toEqual(['play_note', 'play_chord', 'play_events', 'play_pattern']);
  });

  it('the example plugin supports all six; the controller with a parameterId is left out of the list', () => {
    expect(supported(snapshot)).toEqual(SIX);
    expect(snapshot.midi?.controllers.map((c) => c.controller)).toEqual([undefined, 1, 64, 74, undefined]);
    expect(t.midi).toStrictEqual({
      controllers: snapshot.midi?.controllers.filter((c) => c.controller !== 74),
      programs: snapshot.midi?.programs,
    });
  });

  it.each([
    ['pitch bend', { controllers: [controller({ type: 'pitchBend' })] }, ['pitch_bend']],
    ['controller 1', { controllers: [controller({ type: 'controlChange', controller: 1 })] }, ['mod_wheel', 'control_change']],
    ['controller 64', { controllers: [controller({ type: 'controlChange', controller: 64 })] }, ['sustain_pedal', 'control_change']],
    ['another controller', { controllers: [controller({ type: 'controlChange', controller: 11 })] }, ['control_change']],
    ['channel pressure', { controllers: [controller({ type: 'channelPressure' })] }, ['aftertouch']],
    ['a program list', { programs: [{ channels: [0], count: 8 }] }, ['program_change']],
    ['nothing', {}, []],
  ] satisfies [string, Partial<SnapshotMidi>, string[]][])('a plugin that listens to %s supports exactly what needs it', (_label, midi, expected) => {
    expect(supported(withMidi(midi))).toEqual(expected);
  });

  it('a program entry with a parameterId counts, and keeps it', () => {
    const s = withMidi({ programs: [{ channels: [0], count: 8, parameterId: 'voice.mode' }] });
    expect(supported(s)).toEqual(['program_change']);
    expect(tables(s).midi).toEqual({ controllers: [], programs: [{ channels: [0], count: 8, parameterId: 'voice.mode' }] });
  });

  it('a controller 64 with a parameterId does not count: neither sustain_pedal nor control_change', () => {
    const s = withMidi({ controllers: [controller({ type: 'controlChange', controller: 64, parameterId: 'filter.cutoff' })] });
    expect(supported(s)).toEqual([]);
    expect(tables(s).midi).toEqual({ controllers: [], programs: [] });
  });

  it('a snapshot without the member: no list, none of the six, every other kind as before', () => {
    const older = tables(withoutMidi());
    expect('midi' in older).toBe(false);
    expect(supported(withoutMidi())).toEqual([]);
    expect(older.actions.filter((a) => !SIX.includes(a.action ?? ''))).toEqual(t.actions.filter((a) => !SIX.includes(a.action ?? '')));
  });
});

describe('createDemoFileValidator().tables', () => {
  it('is the same function', () => {
    // toHaveProperty compares by Object.is, and reads the member without separating a method from its object.
    expect(createDemoFileValidator()).toHaveProperty('tables', tables);
  });
});
