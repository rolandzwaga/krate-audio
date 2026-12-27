// Completeness (specs/krate-demo-phase8/tasks.md T021; plan PD6 and section 7.2's catalog-complete.test.ts row; spec
// FR-021, FR-023, SC-004's planted half): the example catalog agrees with the validator's tables, and each planted
// difference, in either direction, comes back as exactly one difference naming its list, ID, kind and member. The
// presentation cases (specs/krate-demo-phase12/tasks.md T060; FR-032, SC-012) start from the fixture plugin's committed
// snapshot, which has a presentation schema.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { buildCatalog } from '../../src/authoring/catalog.ts';
import type { AuthoringCatalog } from '../../src/authoring/catalog.ts';
import { checkCatalogComplete } from '../../src/authoring/complete.ts';
import type { CatalogDifference } from '../../src/authoring/complete.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { authoringView } from '../../src/metadata/views.ts';
import { tables } from '../../src/validator/tables.ts';
import type { AuthoringTables } from '../../src/validator/tables.ts';
import { DEMO_FILES_DIR, exampleSnapshot } from '../helpers/demo-files.ts';

const CATALOG_FILE = fileURLToPath(new URL('../../contracts/catalog/fixtures/valid/example-catalog.json', import.meta.url));

const catalog = JSON.parse(fs.readFileSync(CATALOG_FILE, 'utf8')) as AuthoringCatalog;
const t = tables(exampleSnapshot());

const fixtureSnapshot = readSnapshot(path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json'));
const fixtureTables = tables(fixtureSnapshot);
const fixtureCatalog = buildCatalog({
  view: authoringView(fixtureSnapshot),
  tables: fixtureTables,
  snapshotSha256: 'ab'.repeat(32),
  pluginBuild: { pluginVersion: fixtureSnapshot.build.pluginVersion, bundleSha256: fixtureSnapshot.build.bundleSha256 },
  krateDemoVersion: '0.1.0',
  formatVersion: 1,
});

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
      lists.unsupported = lists.unsupported.filter((m) => m !== 'pitchBend');
    },
    expected: { list: 'midiEventTypes', id: 'pitchBend', kind: 'missing' } },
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
