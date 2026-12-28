// catalog.json (specs/krate-demo-phase8/tasks.md T020, correction 3; plan PD5 and section 3.3; spec FR-010, FR-011,
// FR-013, FR-014, FR-015, SC-008): buildCatalog over the example pack input, its schema check and its serialisation,
// and the committed valid contract fixture equal to the example catalog byte for byte. The pronunciation list
// (specs/krate-demo-phase14/spec.md FR-040, SC-014): copied from the snapshot when it has one, absent otherwise. The
// example snapshot has no presentation schema, so elements is [] and the two highlight members are absent
// (specs/krate-demo-phase12/spec.md FR-030; authoring-presentation.test.ts has the plugin with a schema). The controllers,
// the programs and the event types of `play_events`: specs/krate-demo-phase25/spec.md FR-044, SC-011.

import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';

import { describe, expect, it } from 'vitest';

import { buildCatalog, playEventTypes, serializeCatalog } from '../../src/authoring/catalog.ts';
import type { AuthoringCatalog } from '../../src/authoring/catalog.ts';
import { validateCatalogShape } from '../../src/authoring/catalog-schema.ts';
import type { PronunciationEntry, Snapshot } from '../../src/metadata/types.ts';
import { authoringView } from '../../src/metadata/views.ts';
import { HOST_PROFILE } from '../../src/validator/host-profile.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { PLUGIN_MIDI_ACTIONS, tables } from '../../src/validator/tables.ts';
import { ACTION_KINDS } from '../../src/validator/types.ts';
import { examplePackInput } from '../helpers/authoring-fixtures.ts';

const CATALOG_SCHEMA_FILE = fileURLToPath(new URL('../../contracts/catalog/catalog.schema.json', import.meta.url));
const DEMO_FILE_SCHEMA_FILE = fileURLToPath(new URL('../../contracts/demo-file/demo-file.schema.json', import.meta.url));
const VALID_FIXTURE_FILE = fileURLToPath(
  new URL('../../contracts/catalog/fixtures/valid/example-catalog.json', import.meta.url),
);
const PRONUNCIATION_FIXTURE_FILE = fileURLToPath(
  new URL('../../contracts/catalog/fixtures/valid/example-catalog-pronunciation.json', import.meta.url),
);

const input = examplePackInput();
const view = authoringView(input.snapshot);
const catalog = buildCatalog({
  view,
  tables: tables(input.snapshot),
  snapshotSha256: input.snapshotSha256,
  pluginBuild: input.pluginBuild,
  krateDemoVersion: '0.1.0',
  formatVersion: 1,
});

/** A snapshot's list, in the snapshot's order (ordinal: an upper-case letter sorts before a lower-case one). */
const PRONUNCIATION: readonly PronunciationEntry[] = [
  { term: 'LFO', sayAs: 'el eff oh' },
  { term: 'cutoff', sayAs: 'cut-off' },
];

/** The example catalog, from the example snapshot with `PRONUNCIATION` in its authoring view. */
const catalogWithList = buildCatalog({
  view: authoringView({ ...input.snapshot, authoring: { ...input.snapshot.authoring, pronunciation: PRONUNCIATION } }),
  tables: tables(input.snapshot),
  snapshotSha256: input.snapshotSha256,
  pluginBuild: input.pluginBuild,
  krateDemoVersion: '0.1.0',
  formatVersion: 1,
});

/** The catalog of `snapshot` with the example's identity. */
function catalogOf(snapshot: Snapshot): AuthoringCatalog {
  return buildCatalog({
    view: authoringView(snapshot),
    tables: tables(snapshot),
    snapshotSha256: input.snapshotSha256,
    pluginBuild: input.pluginBuild,
    krateDemoVersion: '0.1.0',
    formatVersion: 1,
  });
}

function record(value: unknown): Record<string, unknown> {
  if (typeof value !== 'object' || value === null || Array.isArray(value)) throw new Error('not an object');
  return value as Record<string, unknown>;
}

/** Every object key `value` holds, at any depth. */
function memberNames(value: unknown): string[] {
  if (Array.isArray(value)) return value.flatMap((element: unknown) => memberNames(element));
  if (typeof value !== 'object' || value === null) return [];
  return Object.entries(value).flatMap(([key, member]) => [key, ...memberNames(member)]);
}

/** A recursive key sort, written here independently of src/project/canonical.ts. */
function sortKeys(value: unknown): unknown {
  if (Array.isArray(value)) return value.map((element: unknown) => sortKeys(element));
  if (typeof value !== 'object' || value === null) return value;
  const sorted: Record<string, unknown> = {};
  for (const key of Object.keys(value).sort()) sorted[key] = sortKeys((value as Record<string, unknown>)[key]);
  return sorted;
}

describe('buildCatalog and validateCatalogShape', () => {
  it('catalog.json validates against catalog.schema.json', () => {
    expect(validateCatalogShape(catalog)).toEqual([]);
    expect(validateCatalogShape({ ...catalog, schemaVersion: 2 })).not.toEqual([]);
    const planted = structuredClone(catalog) as unknown as { parameters: Record<string, unknown>[] };
    const first = planted.parameters[0];
    if (first === undefined) throw new Error('the example catalog has no parameter');
    first.vstId = 42;
    const issues = validateCatalogShape(planted);
    expect(issues).not.toEqual([]);
    expect(issues.some((i) => i.keyword === 'additionalProperties' && i.instancePath === '/parameters/0')).toBe(true);
  });

  it("the catalog schema's action type enum equals the set of ACTION_KINDS[].type", () => {
    const schema = record(JSON.parse(fs.readFileSync(CATALOG_SCHEMA_FILE, 'utf8')));
    const action = record(record(schema.$defs).action);
    const typeEnum = record(record(action.properties).type).enum;
    if (!Array.isArray(typeEnum)) throw new Error('the action type has no enum');
    const kinds = new Set(ACTION_KINDS.map((k) => k.type));
    expect(kinds.size).toBe(8);
    expect(typeEnum).toHaveLength(8);
    expect(new Set(typeEnum)).toEqual(kinds);
  });

  it("FR-011 every catalog list equals the authoring view's", () => {
    expect(catalog.plugin).toEqual(view.plugin);
    expect(catalog.parameters).toEqual(view.parameters);
    expect(catalog.pages).toEqual(view.pages);
    expect(catalog.features).toEqual(view.features);
    expect(catalog.presets).toEqual(view.presets);
    expect(catalog.scenarioHints).toEqual(view.scenarioHints);
    expect(catalog.patterns).toEqual(view.patterns);
  });

  it('FR-014 snapshot and pluginBuild equal the inputs', () => {
    expect(catalog.snapshot).toEqual({ sha256: input.snapshotSha256, pluginId: 'example_synth', pluginVersion: '1.2.0.0' });
    expect(catalog.pluginBuild).toEqual(input.pluginBuild);
    expect(catalog.generatedBy).toEqual({ name: 'krate-demo', version: '0.1.0' });
    expect(catalog.schemaVersion).toBe(1);
    expect(catalog.formatVersion).toBe(1);
    expect(catalog.limits).toEqual(LIMITS);
    expect(catalog.midiEventTypes).toEqual({ supported: ['noteOn', 'noteOff', 'controlChange', 'pitchBend'], unsupported: [] });
    expect(catalog.midiEventTypes).toEqual(playEventTypes(HOST_PROFILE));
  });

  it('FR-015 no presentation element; select_page and the 12 presentation kinds unsupported, 15 supported', () => {
    const { actions, ...rest } = catalog;
    expect(memberNames(rest).filter((name) => name.toLowerCase().includes('presentation'))).toEqual([]);
    expect(actions).toHaveLength(28);
    const unsupported = actions.filter((a) => !a.supported);
    expect(unsupported).toHaveLength(13);
    expect(unsupported.every((a) => a.type === 'select_page' || a.type === 'presentation')).toBe(true);
    expect(unsupported.filter((a) => a.type === 'presentation')).toHaveLength(12);
    expect(actions.filter((a) => a.supported)).toHaveLength(15);
  });

  it("krate-demo-phase25 FR-044 playEventTypes keeps the profile's kinds that the midiEvent schema has, list by list", () => {
    const defs = record(record(JSON.parse(fs.readFileSync(DEMO_FILE_SCHEMA_FILE, 'utf8'))).$defs);
    const eventTypes = record(record(record(defs.midiEvent).properties).type).enum;
    if (!Array.isArray(eventTypes)) throw new Error('the midiEvent type has no enum');
    const { supported, unsupported } = playEventTypes(HOST_PROFILE);
    expect(new Set(supported)).toEqual(new Set(eventTypes));
    expect(unsupported).toEqual([]);
    const otherHost = { ...HOST_PROFILE, midi: { supported: ['programChange', 'noteOff', 'noteOn'], unsupported: ['pitchBend'] } } as const;
    expect(playEventTypes(otherHost)).toEqual({ supported: ['noteOff', 'noteOn'], unsupported: ['pitchBend'] });
  });

  it('krate-demo-phase25 FR-044 the controllers without a parameterId and the programs; a program keeps its parameterId', () => {
    const midi = input.snapshot.midi;
    expect(midi?.controllers.some((c) => c.parameterId !== undefined)).toBe(true);
    expect(catalog.midiControllers).toEqual(midi?.controllers.filter((c) => c.parameterId === undefined));
    expect(catalog.midiControllers).toHaveLength(4);
    expect(catalog.midiPrograms).toEqual(midi?.programs);
    expect(catalog.midiPrograms).toHaveLength(1);
    const withParameter = catalogOf({
      ...input.snapshot, midi: { controllers: [], programs: [{ channels: [0], count: 8, parameterId: 'voice.mode' }] },
    });
    expect(withParameter.midiPrograms).toEqual([{ channels: [0], count: 8, parameterId: 'voice.mode' }]);
    expect(withParameter.midiControllers).toEqual([]);
    expect(validateCatalogShape(withParameter)).toEqual([]);
  });

  it('krate-demo-phase25 FR-044 both lists are absent when the snapshot has no midi member', () => {
    const { midi, ...older } = input.snapshot;
    expect(midi).toBeDefined();
    const olderCatalog = catalogOf(older);
    expect('midiControllers' in olderCatalog).toBe(false);
    expect('midiPrograms' in olderCatalog).toBe(false);
    expect(validateCatalogShape(olderCatalog)).toEqual([]);
  });

  it('krate-demo-phase12 FR-030 without a presentation schema elements is [], highlightStyles and maxHighlights are absent', () => {
    expect(catalog.elements).toEqual([]);
    expect('highlightStyles' in catalog).toBe(false);
    expect('maxHighlights' in catalog).toBe(false);
  });

  it("SC-014 the catalog carries the snapshot's list, same entries and order", () => {
    expect(catalogWithList.pronunciation).toEqual(PRONUNCIATION);
    expect(validateCatalogShape(catalogWithList)).toEqual([]);
    const { pronunciation, ...rest } = catalogWithList;
    expect(pronunciation).toHaveLength(2);
    expect(rest).toEqual(catalog);
  });

  it('SC-014 without a list the member is absent', () => {
    expect('pronunciation' in view).toBe(false);
    expect('pronunciation' in catalog).toBe(false);
  });
});

describe('serializeCatalog', () => {
  it('SC-008 catalog.json is the canonical value pretty-printed', () => {
    const text = serializeCatalog(catalog);
    expect(text).toBe(`${JSON.stringify(sortKeys(JSON.parse(text)), null, 2)}\n`);
    expect(text).toBe(`${JSON.stringify(sortKeys(catalog), null, 2)}\n`);
    expect(text.endsWith('}\n')).toBe(true);
    expect(text.endsWith('\n\n')).toBe(false);
    expect(text.split('\n')[1]).toMatch(/^ {2}"[a-zA-Z]+": /);
  });

  it('the committed valid contract fixture equals the example catalog', () => {
    const bytes = new Uint8Array(fs.readFileSync(VALID_FIXTURE_FILE));
    expect(new TextEncoder().encode(serializeCatalog(catalog))).toEqual(bytes);
  });

  it('SC-014 the committed fixture with a list equals the example catalog with that list', () => {
    // The fixture was written before Krate Demo Phase 12 and stays as it is, to show that such a catalog is still valid:
    // it has no `elements`, which the catalog now always has, and nothing that Phase 25 added.
    const { elements, midiControllers, midiPrograms, ...rest } = catalogWithList;
    expect(elements).toEqual([]);
    expect(midiControllers).toHaveLength(4);
    expect(midiPrograms).toHaveLength(1);
    const beforeElements = {
      ...rest,
      actions: rest.actions.filter((a) => !PLUGIN_MIDI_ACTIONS.has(a.action ?? '')),
      midiEventTypes: { supported: ['noteOn', 'noteOff'], unsupported: ['controlChange', 'pitchBend'] },
    };
    expect(validateCatalogShape(beforeElements)).toEqual([]);
    const bytes = new Uint8Array(fs.readFileSync(PRONUNCIATION_FIXTURE_FILE));
    expect(new TextEncoder().encode(serializeCatalog(beforeElements))).toEqual(bytes);
  });
});
