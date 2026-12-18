// Completeness (specs/krate-demo-phase8/tasks.md T021; plan PD6 and section 7.2's catalog-complete.test.ts row; spec
// FR-021, FR-023, SC-004's planted half): the example catalog agrees with the validator's tables, and each planted
// difference, in either direction, comes back as exactly one difference naming its list, ID, kind and member.

import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import type { AuthoringCatalog } from '../../src/authoring/catalog.ts';
import { checkCatalogComplete } from '../../src/authoring/complete.ts';
import type { CatalogDifference } from '../../src/authoring/complete.ts';
import { tables } from '../../src/validator/tables.ts';
import type { AuthoringTables } from '../../src/validator/tables.ts';
import { exampleSnapshot } from '../helpers/demo-files.ts';

const CATALOG_FILE = fileURLToPath(new URL('../../contracts/catalog/fixtures/valid/example-catalog.json', import.meta.url));

const catalog = JSON.parse(fs.readFileSync(CATALOG_FILE, 'utf8')) as AuthoringCatalog;
const t = tables(exampleSnapshot());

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

/** Runs one planted case on clones of the catalog and the tables. */
function differencesOf(c: PlantedCase): readonly CatalogDifference[] {
  const draftCatalog = structuredClone(catalog) as DraftCatalog;
  const draftTables = structuredClone(t) as DraftTables;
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
