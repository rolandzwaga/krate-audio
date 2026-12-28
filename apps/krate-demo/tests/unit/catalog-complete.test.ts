// Completeness (specs/krate-demo-phase8/tasks.md T021; plan PD6 and section 7.2's catalog-complete.test.ts row; spec
// FR-021, FR-023, SC-004's planted half): the example catalog agrees with the validator's tables, and each planted
// difference, in either direction, comes back as exactly one difference naming its list, ID, kind and member. The
// presentation cases (specs/krate-demo-phase12/tasks.md T060; FR-032, SC-012) start from the fixture plugin's committed
// snapshot, which has a presentation schema. The controllers and programs: specs/krate-demo-phase25/plan.md section 3.13
// (FR-044, SC-011).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { buildCatalog } from '../../src/authoring/catalog.ts';
import type { AuthoringCatalog } from '../../src/authoring/catalog.ts';
import { validateCatalogShape } from '../../src/authoring/catalog-schema.ts';
import { checkCatalogComplete } from '../../src/authoring/complete.ts';
import type { CatalogDifference } from '../../src/authoring/complete.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { authoringView } from '../../src/metadata/views.ts';
import { PLUGIN_MIDI_ACTIONS, tables } from '../../src/validator/tables.ts';
import type { AuthoringTables } from '../../src/validator/tables.ts';
import { DEMO_FILES_DIR, exampleSnapshot } from '../helpers/demo-files.ts';

const CATALOG_FILE = fileURLToPath(new URL('../../contracts/catalog/fixtures/valid/example-catalog.json', import.meta.url));

const catalog = JSON.parse(fs.readFileSync(CATALOG_FILE, 'utf8')) as AuthoringCatalog;
const t = tables(exampleSnapshot());

const fixtureSnapshot = readSnapshot(path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json'));
const fixtureTables = tables(fixtureSnapshot);
const fixtureCatalog = catalogOf(fixtureSnapshot);

function catalogOf(snapshot: Snapshot): AuthoringCatalog {
  return buildCatalog({
    view: authoringView(snapshot),
    tables: tables(snapshot),
    snapshotSha256: 'ab'.repeat(32),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    krateDemoVersion: '0.1.0',
    formatVersion: 1,
  });
}

type DeepMutable<T> = T extends object ? { -readonly [K in keyof T]: DeepMutable<T[K]> } : T;
type DraftCatalog = DeepMutable<AuthoringCatalog>;
type DraftTables = DeepMutable<AuthoringTables>;

/** The entry of `entries` whose `id` is `id`; throws when there is none (a broken fixture, not a planted case). */
function byId<E extends { readonly id: string }>(entries: readonly E[], id: string): E {
  const entry = entries.find((e) => e.id === id);
  if (entry === undefined) throw new Error(`no entry ${id}`);
  return entry;
}

/** The action of `actions` with this `type` and `action`; throws when there is none. */
function actionOf<A extends { readonly type: string; readonly action?: string }>(
  actions: readonly A[], type: string, action?: string,
): A {
  const found = actions.find((a) => a.type === type && a.action === action);
  if (found === undefined) throw new Error(`no action ${type}/${String(action)}`);
  return found;
}

/** A mutable view of the catalog's MIDI lists, so a planted case can put a type in the other list. */
function midiLists(c: DraftCatalog): { supported: string[]; unsupported: string[] } {
  return c.midiEventTypes;
}

/** The catalog's controllers; throws when it has no list (a broken fixture, not a planted case). */
function controllersOf(c: DraftCatalog): NonNullable<DraftCatalog['midiControllers']> {
  if (c.midiControllers === undefined) throw new Error('the catalog has no midiControllers');
  return c.midiControllers;
}

/** The catalog's entry of this type and controller number. */
function controllerOf(c: DraftCatalog, type: string, controller?: number): NonNullable<DraftCatalog['midiControllers']>[number] {
  const found = controllersOf(c).find((e) => e.type === type && e.controller === controller);
  if (found === undefined) throw new Error(`no controller ${type}/${String(controller)}`);
  return found;
}

/** The first program entry of a catalog or of its tables. */
function firstProgram(programs: DraftCatalog['midiPrograms']): NonNullable<DraftCatalog['midiPrograms']>[number] {
  const [program] = programs ?? [];
  if (program === undefined) throw new Error('no program entry');
  return program;
}

interface PlantedCase {
  readonly name: string;
  readonly plantCatalog?: (c: DraftCatalog) => void;
  readonly plantTables?: (tb: DraftTables) => void;
  readonly expected: { readonly list: CatalogDifference['list']; readonly id: string; readonly kind: CatalogDifference['kind'];
    readonly member?: string };
}

/** Runs one planted case on clones of a catalog and its tables, the example's by default. */
function differencesOf(c: PlantedCase, base: AuthoringCatalog = catalog, baseTables: AuthoringTables = t): readonly CatalogDifference[] {
  const draftCatalog = structuredClone(base) as DraftCatalog;
  const draftTables = structuredClone(baseTables) as DraftTables;
  c.plantCatalog?.(draftCatalog);
  c.plantTables?.(draftTables);
  return checkCatalogComplete(draftCatalog, draftTables);
}

const PLANTED: readonly PlantedCase[] = [
  // FR-023: one entry removed from each list (missing) ...
  { name: 'parameter removed', plantCatalog: (c) => { c.parameters = c.parameters.filter((p) => p.id !== 'amp.level'); },
    expected: { list: 'parameters', id: 'amp.level', kind: 'missing' } },
  { name: 'preset removed', plantCatalog: (c) => { c.presets = c.presets.filter((p) => p.id !== 'preset.pad.wide'); },
    expected: { list: 'presets', id: 'preset.pad.wide', kind: 'missing' } },
  { name: 'page removed', plantCatalog: (c) => { c.pages = c.pages.filter((p) => p.id !== 'page.main'); },
    expected: { list: 'pages', id: 'page.main', kind: 'missing' } },
  { name: 'feature removed', plantCatalog: (c) => { c.features = c.features.filter((f) => f.id !== 'feature.filter'); },
    expected: { list: 'features', id: 'feature.filter', kind: 'missing' } },
  { name: 'pattern removed', plantCatalog: (c) => { c.patterns = c.patterns.filter((p) => p.id !== 'pattern.low_pulse'); },
    expected: { list: 'patterns', id: 'pattern.low_pulse', kind: 'missing' } },
  { name: 'scenario hint removed',
    plantCatalog: (c) => { c.scenarioHints = c.scenarioHints.filter((h) => h.id !== 'hint.filter_sweep'); },
    expected: { list: 'scenarioHints', id: 'hint.filter_sweep', kind: 'missing' } },
  // ... and one entry added with a new ID (extra).
  { name: 'parameter added',
    plantCatalog: (c) => { c.parameters.push({ ...byId(c.parameters, 'amp.level'), id: 'planted.parameter' }); },
    expected: { list: 'parameters', id: 'planted.parameter', kind: 'extra' } },
  { name: 'preset added',
    plantCatalog: (c) => { c.presets.push({ ...byId(c.presets, 'preset.pad.wide'), id: 'planted.preset' }); },
    expected: { list: 'presets', id: 'planted.preset', kind: 'extra' } },
  { name: 'page added', plantCatalog: (c) => { c.pages.push({ ...byId(c.pages, 'page.main'), id: 'planted.page' }); },
    expected: { list: 'pages', id: 'planted.page', kind: 'extra' } },
  { name: 'feature added',
    plantCatalog: (c) => { c.features.push({ ...byId(c.features, 'feature.filter'), id: 'planted.feature' }); },
    expected: { list: 'features', id: 'planted.feature', kind: 'extra' } },
  { name: 'pattern added',
    plantCatalog: (c) => { c.patterns.push({ ...byId(c.patterns, 'pattern.low_pulse'), id: 'planted.pattern' }); },
    expected: { list: 'patterns', id: 'planted.pattern', kind: 'extra' } },
  { name: 'scenario hint added',
    plantCatalog: (c) => { c.scenarioHints.push({ ...byId(c.scenarioHints, 'hint.filter_sweep'), id: 'planted.hint' }); },
    expected: { list: 'scenarioHints', id: 'planted.hint', kind: 'extra' } },
  // FR-021: a parameter's members.
  { name: 'step removed from a stepped parameter',
    plantCatalog: (c) => { byId(c.parameters, 'osc.wave').values?.pop(); },
    expected: { list: 'parameters', id: 'osc.wave', kind: 'differs', member: 'steps' } },
  { name: 'parameter type changed', plantCatalog: (c) => { byId(c.parameters, 'filter.cutoff').type = 'discrete'; },
    expected: { list: 'parameters', id: 'filter.cutoff', kind: 'differs', member: 'type' } },
  { name: 'isAutomatable flipped', plantCatalog: (c) => { byId(c.parameters, 'voice.mode').isAutomatable = true; },
    expected: { list: 'parameters', id: 'voice.mode', kind: 'differs', member: 'isAutomatable' } },
  { name: 'isReadOnly flipped (in the tables)',
    plantTables: (tb) => { byId(tb.catalog.parameters, 'meter.level').isReadOnly = false; },
    expected: { list: 'parameters', id: 'meter.level', kind: 'differs', member: 'isReadOnly' } },
  // The action kinds.
  { name: 'wait action kind removed', plantCatalog: (c) => { c.actions = c.actions.filter((a) => a.type !== 'wait'); },
    expected: { list: 'actions', id: 'wait', kind: 'missing' } },
  { name: 'action timingClass changed',
    plantCatalog: (c) => { actionOf(c.actions, 'midi', 'play_chord').timingClass = 'delayable'; },
    expected: { list: 'actions', id: 'midi/play_chord', kind: 'differs', member: 'timingClass' } },
  { name: 'action supported flipped', plantCatalog: (c) => { actionOf(c.actions, 'select_page').supported = true; },
    expected: { list: 'actions', id: 'select_page', kind: 'differs', member: 'supported' } },
  // The host's MIDI event types and the limits.
  { name: 'noteOn moved from supported to unsupported',
    plantCatalog: (c) => {
      const lists = midiLists(c);
      lists.supported = lists.supported.filter((m) => m !== 'noteOn');
      lists.unsupported.push('noteOn');
    },
    expected: { list: 'midiEventTypes', id: 'noteOn', kind: 'differs', member: 'supported' } },
  { name: 'limit changed',
    plantCatalog: (c) => { (c.limits as Record<string, number>).settleMs = 301; },
    expected: { list: 'limits', id: 'settleMs', kind: 'differs', member: 'value' } },
  { name: 'MIDI event type removed from both lists',
    plantCatalog: (c) => {
      const lists = midiLists(c);
      lists.supported = lists.supported.filter((m) => m !== 'pitchBend');
      lists.unsupported = lists.unsupported.filter((m) => m !== 'pitchBend');
    },
    expected: { list: 'midiEventTypes', id: 'pitchBend', kind: 'missing' } },
];

const ALL_CHANNELS = 'channels 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15';

/** The controllers, the programs and the six actions that need them (krate-demo-phase25 FR-044), over the example's catalog. */
const MIDI_PLANTED: readonly PlantedCase[] = [
  { name: 'controller action kind removed',
    plantCatalog: (c) => { c.actions = c.actions.filter((a) => a.action !== 'pitch_bend'); },
    expected: { list: 'actions', id: 'midi/pitch_bend', kind: 'missing' } },
  { name: 'program_change supported flipped',
    plantCatalog: (c) => { actionOf(c.actions, 'midi', 'program_change').supported = false; },
    expected: { list: 'actions', id: 'midi/program_change', kind: 'differs', member: 'supported' } },
  { name: 'an event type play_events does not have', plantCatalog: (c) => { midiLists(c).supported.push('channelPressure'); },
    expected: { list: 'midiEventTypes', id: 'channelPressure', kind: 'extra' } },
  { name: 'controller removed',
    plantCatalog: (c) => { c.midiControllers = controllersOf(c).filter((e) => e.controller !== 64); },
    expected: { list: 'midiControllers', id: `controlChange 64, ${ALL_CHANNELS}`, kind: 'missing' } },
  { name: 'controller added',
    plantCatalog: (c) => { controllersOf(c).push({ ...controllerOf(c, 'controlChange', 64), controller: 11 }); },
    expected: { list: 'midiControllers', id: `controlChange 11, ${ALL_CHANNELS}`, kind: 'extra' } },
  { name: 'the controller that moves a catalog parameter listed',
    plantCatalog: (c) => {
      const entry = exampleSnapshot().midi?.controllers.find((e) => e.parameterId !== undefined);
      if (entry === undefined) throw new Error('the example snapshot has no controller with a parameterId');
      controllersOf(c).push({ ...entry, channels: [...entry.channels] });
    },
    expected: { list: 'midiControllers', id: `controlChange 74, ${ALL_CHANNELS}`, kind: 'extra' } },
  { name: 'controller name changed', plantCatalog: (c) => { controllerOf(c, 'controlChange', 1).name = 'Wheel'; },
    expected: { list: 'midiControllers', id: `controlChange 1, ${ALL_CHANNELS}`, kind: 'differs', member: 'name' } },
  { name: 'controller default changed', plantCatalog: (c) => { controllerOf(c, 'pitchBend').default = 8191; },
    expected: { list: 'midiControllers', id: `pitchBend, ${ALL_CHANNELS}`, kind: 'differs', member: 'default' } },
  { name: 'controller target changed', plantCatalog: (c) => { controllerOf(c, 'channelPressure').target = 1; },
    expected: { list: 'midiControllers', id: `channelPressure, ${ALL_CHANNELS}`, kind: 'differs', member: 'target' } },
  { name: 'program entry removed', plantCatalog: (c) => { c.midiPrograms = []; },
    expected: { list: 'midiPrograms', id: ALL_CHANNELS, kind: 'missing' } },
  { name: 'program entry added', plantTables: (tb) => { if (tb.midi !== undefined) tb.midi.programs = []; },
    expected: { list: 'midiPrograms', id: ALL_CHANNELS, kind: 'extra' } },
  { name: 'program count changed', plantCatalog: (c) => { firstProgram(c.midiPrograms).count = 16; },
    expected: { list: 'midiPrograms', id: ALL_CHANNELS, kind: 'differs', member: 'count' } },
  { name: 'program parameterId invented', plantCatalog: (c) => { firstProgram(c.midiPrograms).parameterId = 'voice.mode'; },
    expected: { list: 'midiPrograms', id: ALL_CHANNELS, kind: 'differs', member: 'parameterId' } },
  { name: 'program parameterId lost', plantTables: (tb) => { firstProgram(tb.midi?.programs).parameterId = 'voice.mode'; },
    expected: { list: 'midiPrograms', id: ALL_CHANNELS, kind: 'differs', member: 'parameterId' } },
  { name: 'controller list lost', plantCatalog: (c) => { delete c.midiControllers; },
    expected: { list: 'midiControllers', id: 'midiControllers', kind: 'missing' } },
  { name: 'program list lost', plantCatalog: (c) => { delete c.midiPrograms; },
    expected: { list: 'midiPrograms', id: 'midiPrograms', kind: 'missing' } },
];

/** The catalog's elements; throws when it has none (a broken fixture, not a planted case). */
function elementsOf(c: DraftCatalog): NonNullable<DraftCatalog['elements']> {
  if (c.elements === undefined) throw new Error('the fixture catalog has no elements');
  return c.elements;
}

const SCROLL_AREA = 'about.scroll_area';

/** The fixture plugin's tables with a covering relation (krate-demo-phase18 FR-015): its panel covers the gain control. */
const coveredTables = tables({
  ...fixtureSnapshot,
  authoring: {
    ...fixtureSnapshot.authoring,
    coveredElements: [{ panelId: 'controls.tone_panel', elementIds: ['controls.gain_control'] }],
  },
});

/** Puts the elements of `coveredTables` into a planted case's tables. */
function coverTables(tb: DraftTables): void {
  tb.presentation = structuredClone(coveredTables.presentation) as DraftTables['presentation'];
}

/** Puts the same elements into its catalog, as `buildCatalog` passes them on, and returns them. */
function coverCatalog(c: DraftCatalog): NonNullable<DraftCatalog['elements']> {
  c.elements = structuredClone(coveredTables.presentation.elements) as NonNullable<DraftCatalog['elements']>;
  return c.elements;
}

/** One or more cases per kind of difference, in both directions, over the fixture plugin's catalog and tables. */
const PRESENTATION_PLANTED: readonly PlantedCase[] = [
  // A region at the end of the tree, so nothing else names it.
  { name: 'element removed', plantCatalog: (c) => { c.elements = elementsOf(c).filter((e) => e.id !== 'about.notes_region'); },
    expected: { list: 'elements', id: 'about.notes_region', kind: 'missing' } },
  { name: 'element added',
    plantCatalog: (c) => { elementsOf(c).push({ ...byId(elementsOf(c), SCROLL_AREA), id: 'planted.element' }); },
    expected: { list: 'elements', id: 'planted.element', kind: 'extra' } },
  { name: 'element action removed',
    plantCatalog: (c) => { byId(elementsOf(c), SCROLL_AREA).actions = ['highlight']; },
    expected: { list: 'elementActions', id: `${SCROLL_AREA}/clear_highlight`, kind: 'missing' } },
  { name: 'element action added',
    plantCatalog: (c) => { byId(elementsOf(c), SCROLL_AREA).actions.push('scroll_to'); },
    expected: { list: 'elementActions', id: `${SCROLL_AREA}/scroll_to`, kind: 'extra' } },
  { name: 'highlight style removed', plantCatalog: (c) => { c.highlightStyles = []; },
    expected: { list: 'highlightStyles', id: 'demo_focus', kind: 'missing' } },
  { name: 'highlight style added', plantCatalog: (c) => { c.highlightStyles?.push('planted_style'); },
    expected: { list: 'highlightStyles', id: 'planted_style', kind: 'extra' } },
  { name: 'selected tab changed',
    plantCatalog: (c) => { byId(elementsOf(c), 'main.about_tab').default = { selected: true }; },
    expected: { list: 'elements', id: 'main.about_tab', kind: 'differs', member: 'default' } },
  { name: 'expanded panel changed',
    plantCatalog: (c) => { byId(elementsOf(c), 'controls.tone_panel').default = { expanded: true }; },
    expected: { list: 'elements', id: 'controls.tone_panel', kind: 'differs', member: 'default' } },
  { name: 'default lost', plantCatalog: (c) => { delete byId(elementsOf(c), 'controls.tone_panel').default; },
    expected: { list: 'elements', id: 'controls.tone_panel', kind: 'differs', member: 'default' } },
  { name: 'default invented', plantCatalog: (c) => { byId(elementsOf(c), 'controls.mode_popup').default = { expanded: false }; },
    expected: { list: 'elements', id: 'controls.mode_popup', kind: 'differs', member: 'default' } },
  { name: 'element type changed', plantCatalog: (c) => { byId(elementsOf(c), SCROLL_AREA).type = 'region'; },
    expected: { list: 'elements', id: SCROLL_AREA, kind: 'differs', member: 'type' } },
  { name: 'parent changed', plantCatalog: (c) => { byId(elementsOf(c), SCROLL_AREA).parent = 'main.controls_tab'; },
    expected: { list: 'elements', id: SCROLL_AREA, kind: 'differs', member: 'parent' } },
  { name: 'parent lost', plantCatalog: (c) => { delete byId(elementsOf(c), SCROLL_AREA).parent; },
    expected: { list: 'elements', id: SCROLL_AREA, kind: 'differs', member: 'parent' } },
  { name: 'parent invented', plantCatalog: (c) => { byId(elementsOf(c), 'main.about_tab').parent = 'main.controls_tab'; },
    expected: { list: 'elements', id: 'main.about_tab', kind: 'differs', member: 'parent' } },
  { name: 'related parameter removed',
    plantCatalog: (c) => { byId(elementsOf(c), 'controls.gain_control').relatedParameters = []; },
    expected: { list: 'elements', id: 'controls.gain_control', kind: 'differs', member: 'relatedParameters' } },
  { name: 'related parameter added',
    plantCatalog: (c) => { byId(elementsOf(c), 'controls.mode_popup').relatedParameters.push('output.gain'); },
    expected: { list: 'elements', id: 'controls.mode_popup', kind: 'differs', member: 'relatedParameters' } },
  { name: 'covering panels removed', plantTables: coverTables,
    plantCatalog: (c) => { delete byId(coverCatalog(c), 'controls.gain_control').coveredWhileExpanded; },
    expected: { list: 'elements', id: 'controls.gain_control', kind: 'differs', member: 'coveredWhileExpanded' } },
  { name: 'covering panels changed', plantTables: coverTables,
    plantCatalog: (c) => { byId(coverCatalog(c), 'controls.gain_control').coveredWhileExpanded = ['main.header_section']; },
    expected: { list: 'elements', id: 'controls.gain_control', kind: 'differs', member: 'coveredWhileExpanded' } },
  { name: 'covering panels invented', plantTables: coverTables,
    plantCatalog: (c) => { byId(coverCatalog(c), 'controls.mode_popup').coveredWhileExpanded = ['controls.tone_panel']; },
    expected: { list: 'elements', id: 'controls.mode_popup', kind: 'differs', member: 'coveredWhileExpanded' } },
  { name: 'highlight limit changed', plantCatalog: (c) => { c.maxHighlights = 5; },
    expected: { list: 'maxHighlights', id: 'maxHighlights', kind: 'differs', member: 'value' } },
  { name: 'highlight limit removed', plantCatalog: (c) => { delete c.maxHighlights; },
    expected: { list: 'maxHighlights', id: 'maxHighlights', kind: 'missing' } },
  { name: 'highlight limit without one in the tables', plantTables: (tb) => { tb.presentation.maxHighlights = null; },
    expected: { list: 'maxHighlights', id: 'maxHighlights', kind: 'extra' } },
];

describe('checkCatalogComplete over a presentation schema (krate-demo-phase12 FR-032, SC-012)', () => {
  it('no difference for the fixture plugin, whose catalog has 9 elements', () => {
    expect(fixtureCatalog.elements).toHaveLength(9);
    expect(checkCatalogComplete(fixtureCatalog, fixtureTables)).toEqual([]);
  });

  it.each(PRESENTATION_PLANTED)('planted: $name', (c) => {
    const differences = differencesOf(c, fixtureCatalog, fixtureTables);
    expect(differences.map((d) => ({ list: d.list, id: d.id, kind: d.kind, member: d.member }))).toEqual([
      { list: c.expected.list, id: c.expected.id, kind: c.expected.kind, member: c.expected.member },
    ]);
    expect(differences[0]?.message).not.toMatch(/[\r\n]/);
    expect(differences[0]?.message).toContain(c.expected.list);
    expect(differences[0]?.message).toContain(c.expected.id);
  });

  it('no difference for the same plugin with a covering relation (krate-demo-phase18 FR-015)', () => {
    expect(byId(coveredTables.presentation.elements, 'controls.gain_control').coveredWhileExpanded).toEqual(['controls.tone_panel']);
    const covered = structuredClone(fixtureCatalog) as DraftCatalog;
    coverCatalog(covered);
    expect(checkCatalogComplete(covered, coveredTables)).toEqual([]);
  });

  it('a catalog without the three members has every element, style and the limit missing', () => {
    const { elements, highlightStyles, maxHighlights, ...older } = fixtureCatalog;
    const differences = checkCatalogComplete(older, fixtureTables);
    expect(differences.every((d) => d.kind === 'missing')).toBe(true);
    expect(differences.map((d) => d.id).sort()).toEqual(
      [...(elements ?? []).map((e) => e.id), ...(highlightStyles ?? []), 'maxHighlights'].sort());
    expect(maxHighlights).toBe(4);
  });
});

describe('checkCatalogComplete over controllers and programs (krate-demo-phase25 FR-044, SC-011)', () => {
  it.each(MIDI_PLANTED)('planted: $name', (c) => {
    const differences = differencesOf(c);
    expect(differences.map((d) => ({ list: d.list, id: d.id, kind: d.kind, member: d.member }))).toEqual([
      { list: c.expected.list, id: c.expected.id, kind: c.expected.kind, member: c.expected.member },
    ]);
    expect(differences[0]?.message).not.toMatch(/[\r\n]/);
    expect(differences[0]?.message).toContain(c.expected.list);
    expect(differences[0]?.message).toContain(c.expected.id);
  });

  it('lists that only the catalog has, empty ones too, are one difference each', () => {
    const { midi, ...older } = t;
    expect(midi).toBeDefined();
    for (const lists of [{}, { midiControllers: [], midiPrograms: [] }]) {
      expect(checkCatalogComplete({ ...catalog, ...lists }, older).map((d) => [d.list, d.id, d.kind])).toEqual([
        ['midiControllers', 'midiControllers', 'extra'],
        ['midiPrograms', 'midiPrograms', 'extra'],
      ]);
    }
  });

  const snapshotOf = (file: string): Snapshot => readSnapshot(path.join(DEMO_FILES_DIR, file));
  const FIVE = ['pitch_bend', 'mod_wheel', 'sustain_pedal', 'aftertouch', 'control_change'];
  it.each([
    ['example/plugin-metadata.json', [...FIVE, 'program_change'], 4, 1],
    ['fixture-reference/plugin-metadata.json', [...FIVE, 'program_change'], 4, 1],
    ['profundum/plugin-metadata-presentation.json', FIVE, 4, 0],
    ['profundum/plugin-metadata.json', [], undefined, undefined],
    ['seraphis/plugin-metadata.json', [], 0, 0],
  ] satisfies [string, string[], number | undefined, number | undefined][])(
    'the catalog of %s is valid and complete, with the actions the plugin offers and no ParamID', (file, offered, controllers, programs) => {
      const snapshot = snapshotOf(file);
      const built = catalogOf(snapshot);
      expect(validateCatalogShape(built)).toEqual([]);
      expect(checkCatalogComplete(built, tables(snapshot))).toEqual([]);
      expect(built.midiEventTypes).toEqual({ supported: ['noteOn', 'noteOff', 'controlChange', 'pitchBend'], unsupported: [] });
      expect(built.actions.filter((a) => a.supported && PLUGIN_MIDI_ACTIONS.has(a.action ?? '')).map((a) => a.action)).toEqual(offered);
      expect(built.midiControllers?.length).toBe(controllers);
      expect(built.midiPrograms?.length).toBe(programs);
      expect(JSON.stringify(built)).not.toMatch(/vstId|paramId/i);
    });
});

describe('checkCatalogComplete', () => {
  it('no difference for the example pack', () => {
    expect(checkCatalogComplete(catalog, t)).toEqual([]);
  });

  it('plants 22 cases', () => {
    expect(PLANTED).toHaveLength(22);
  });

  it.each(PLANTED)('planted: $name', (c) => {
    const differences = differencesOf(c);
    expect(differences).toHaveLength(1);
    const [d] = differences;
    expect({ list: d?.list, id: d?.id, kind: d?.kind, member: d?.member }).toEqual({
      list: c.expected.list, id: c.expected.id, kind: c.expected.kind, member: c.expected.member,
    });
  });

  it('the result is sorted (list, id, member)', () => {
    const draft = structuredClone(catalog) as DraftCatalog;
    draft.parameters = draft.parameters.filter((p) => p.id !== 'amp.level');
    (draft.limits as Record<string, number>).settleMs = 301;
    draft.actions = draft.actions.filter((a) => a.type !== 'wait');
    byId(draft.parameters, 'filter.cutoff').type = 'discrete';
    expect(checkCatalogComplete(draft, t).map((d) => [d.list, d.id, d.kind])).toEqual([
      ['actions', 'wait', 'missing'],
      ['limits', 'settleMs', 'differs'],
      ['parameters', 'amp.level', 'missing'],
      ['parameters', 'filter.cutoff', 'differs'],
    ]);
  });

  it("every difference's message is one line naming its list and ID", () => {
    for (const c of PLANTED) {
      for (const d of differencesOf(c)) {
        expect(d.message).not.toMatch(/[\r\n]/);
        expect(d.message).toContain(d.list);
        expect(d.message).toContain(d.id);
      }
    }
  });
});
