// Completeness: the catalog against the validator's tables, both directions per list (specs/krate-demo-phase8/plan.md
// section 3.4 and PD6; FR-021 to FR-023). Implemented by tasks.md T021.

import { stepsOf } from '../validator/catalog.ts';
import type { Steps } from '../validator/catalog.ts';
import { HOST_PROFILE } from '../validator/host-profile.ts';
import type { HostProfile } from '../validator/host-profile.ts';
import type { AuthoringTables } from '../validator/tables.ts';
import type { AuthoringCatalog } from './catalog.ts';

export interface CatalogDifference {
  readonly list: 'parameters' | 'presets' | 'pages' | 'features' | 'patterns' | 'scenarioHints' | 'actions'
    | 'midiEventTypes' | 'limits';
  readonly id: string; // the entry's ID, `<type>` or `<type>/<action>`, a MIDI type or a limit key
  readonly kind: 'missing' | 'extra' | 'differs';
  readonly member?: string; // for `differs`: type | isAutomatable | isReadOnly | steps | timingClass | supported | value
  readonly message: string; // one line, for E_CATALOG_INCOMPLETE
}

type List = CatalogDifference['list'];

function missing(list: List, id: string): CatalogDifference {
  return { list, id, kind: 'missing', message: `catalog ${list} lacks "${id}", which the validator's tables list` };
}

function extra(list: List, id: string): CatalogDifference {
  return { list, id, kind: 'extra', message: `catalog ${list} lists "${id}", which the validator's tables lack` };
}

/** `detail`, when given, is the two values already rendered; `steps` omits it (a step list can be 300 entries long). */
function differs(list: List, id: string, member: string, detail?: { catalog: unknown; tables: unknown }): CatalogDifference {
  const values = detail === undefined
    ? ''
    : `: catalog ${JSON.stringify(detail.catalog)}, tables ${JSON.stringify(detail.tables)}`;
  return { list, id, kind: 'differs', member, message: `catalog ${list} "${id}" differs in ${member}${values}` };
}

/** `missing` for each table ID absent from the catalog, `extra` for each catalog ID absent from the tables. */
function membership(list: List, catalogIds: readonly string[], tableIds: readonly string[]): CatalogDifference[] {
  const inCatalog = new Set(catalogIds);
  const inTables = new Set(tableIds);
  return [
    ...[...inTables].filter((id) => !inCatalog.has(id)).map((id) => missing(list, id)),
    ...[...inCatalog].filter((id) => !inTables.has(id)).map((id) => extra(list, id)),
  ];
}

/** Both step lists come from one snapshot, so equal steps are the same numbers: `===`, no tolerance. */
function sameSteps(a: Steps, b: Steps): boolean {
  if (a === 'continuous' || b === 'continuous') return a === b;
  return a.length === b.length
    && a.every((step, i) => step.name === b[i]?.name && step.normalizedValue === b[i]?.normalizedValue);
}

function parameterDifferences(catalog: AuthoringCatalog, tables: AuthoringTables): CatalogDifference[] {
  const out = membership('parameters', catalog.parameters.map((p) => p.id), tables.catalog.parameters.map((p) => p.id));
  const entries = new Map(catalog.parameters.map((p) => [p.id, p] as const));
  for (const table of tables.catalog.parameters) {
    const entry = entries.get(table.id);
    if (entry === undefined) continue; // reported by membership
    if (entry.type !== table.type) out.push(differs('parameters', table.id, 'type', { catalog: entry.type, tables: table.type }));
    if (entry.isAutomatable !== table.isAutomatable) {
      out.push(differs('parameters', table.id, 'isAutomatable', { catalog: entry.isAutomatable, tables: table.isAutomatable }));
    }
    if (entry.isReadOnly !== table.isReadOnly) {
      out.push(differs('parameters', table.id, 'isReadOnly', { catalog: entry.isReadOnly, tables: table.isReadOnly }));
    }
    if (!sameSteps(stepsOf(entry), table.steps)) out.push(differs('parameters', table.id, 'steps'));
  }
  return out;
}

function actionId(a: { readonly type: string; readonly action?: string }): string {
  return a.action === undefined ? a.type : `${a.type}/${a.action}`;
}

function actionDifferences(catalog: AuthoringCatalog, tables: AuthoringTables): CatalogDifference[] {
  const out = membership('actions', catalog.actions.map(actionId), tables.actions.map(actionId));
  const entries = new Map(catalog.actions.map((a) => [actionId(a), a] as const));
  for (const table of tables.actions) {
    const id = actionId(table);
    const entry = entries.get(id);
    if (entry === undefined) continue; // reported by membership
    if (entry.timingClass !== table.timingClass) {
      out.push(differs('actions', id, 'timingClass', { catalog: entry.timingClass, tables: table.timingClass }));
    }
    if (entry.supported !== table.supported) {
      out.push(differs('actions', id, 'supported', { catalog: entry.supported, tables: table.supported }));
    }
  }
  return out;
}

/** Each MIDI type's list: `supported`, `unsupported`, or both when a malformed catalog names it twice. */
function midiLists(midi: { readonly supported: readonly string[]; readonly unsupported: readonly string[] }): Map<string, string> {
  const lists = new Map<string, string>();
  for (const type of midi.supported) lists.set(type, 'supported');
  for (const type of midi.unsupported) lists.set(type, lists.has(type) ? 'supported and unsupported' : 'unsupported');
  return lists;
}

function midiDifferences(catalog: AuthoringCatalog, hostProfile: HostProfile): CatalogDifference[] {
  const inCatalog = midiLists(catalog.midiEventTypes);
  const inHost = midiLists(hostProfile.midi);
  // A type in the other list is one `differs`, not a `missing` plus an `extra` (PD6).
  const out = membership('midiEventTypes', [...inCatalog.keys()], [...inHost.keys()]);
  for (const [type, hostList] of inHost) {
    const catalogList = inCatalog.get(type);
    if (catalogList !== undefined && catalogList !== hostList) {
      out.push(differs('midiEventTypes', type, 'supported', { catalog: catalogList, tables: hostList }));
    }
  }
  return out;
}

function limitDifferences(catalog: AuthoringCatalog, tables: AuthoringTables): CatalogDifference[] {
  const inCatalog: Readonly<Record<string, number>> = catalog.limits;
  const inTables: Readonly<Record<string, number>> = tables.limits;
  const out = membership('limits', Object.keys(inCatalog), Object.keys(inTables));
  for (const [key, value] of Object.entries(inTables)) {
    const entry = inCatalog[key];
    if (entry !== undefined && entry !== value) out.push(differs('limits', key, 'value', { catalog: entry, tables: value }));
  }
  return out;
}

function compareText(a: string, b: string): number {
  return a < b ? -1 : a > b ? 1 : 0;
}

export function checkCatalogComplete(
  catalog: AuthoringCatalog, tables: AuthoringTables, hostProfile: HostProfile = HOST_PROFILE,
): readonly CatalogDifference[] {
  const idLists = ['presets', 'pages', 'features', 'patterns', 'scenarioHints'] as const;
  const differences = [
    ...parameterDifferences(catalog, tables),
    ...idLists.flatMap((list) => membership(list, catalog[list].map((e) => e.id), tables.catalog[list])),
    ...actionDifferences(catalog, tables),
    ...midiDifferences(catalog, hostProfile),
    ...limitDifferences(catalog, tables),
  ];
  // Sorted (list, id, member) by code unit, so the order never depends on the locale.
  return differences.sort((a, b) =>
    compareText(a.list, b.list) || compareText(a.id, b.id) || compareText(a.member ?? '', b.member ?? ''));
}
