// The change report between two snapshots (specs/krate-demo-phase6/plan.md section 3.14; FR-038). The old snapshot is
// read through `readOldSnapshot`, which never throws: a read that fails the contract's check becomes one `schema` line
// and nothing is compared, so no member of an unchecked file is ever walked. Its checks are `readSnapshot`'s, in the
// same order (UTF-8 and JSON, then `schemaVersion`, then the schema), run here through `schemas.ts` (tasks.md
// correction 2).

import type { PresentationElement } from '../host/presentation-types.ts';
import { canonicalJson } from '../project/canonical.ts';
import { validateSnapshotShape } from './schemas.ts';
import type { DemoParameter, DemoPattern, DemoPreset, ParameterValue, PronunciationEntry, Snapshot } from './types.ts';

export type ChangeEntity =
  | 'plugin' | 'parameter' | 'preset' | 'page' | 'feature' | 'hint' | 'pattern' | 'element' | 'pronunciation'
  | 'covered' | 'midi' | 'value';

/**
 * One line of the report. `from` and `to` are the printed values; a `schema` line carries the reason in `from`. A
 * `changed` line of a page, feature, hint or covering relation has no member (the entry is compared on its canonical
 * JSON); that of a pattern names the part and has no values. A `value` line holds both numbers, or both names (not
 * quoted) when it is `renamed`; an added or removed value has its one number. The `id` of a `pronunciation` line is its
 * term, that of a `covered` line its panel; a `midi` line has none, its member is the list.
 */
export interface ChangeLine {
  readonly entity: ChangeEntity;
  readonly change: 'version' | 'bundle' | 'added' | 'removed' | 'renamed' | 'changed' | 'schema';
  readonly id?: string;
  readonly member?: string;
  readonly from?: string;
  readonly to?: string;
  /** Of a `value` line: the value's name, the old one except for an added value. `id` is the parameter's. */
  readonly name?: string;
}

export type OldSnapshot = { readonly ok: true; readonly snapshot: Snapshot } | { readonly ok: false; readonly reason: string };

/** Never throws: a failed read is `{ ok: false, reason }` with one of plan 3.14's three reasons. */
export function readOldSnapshot(bytes: Uint8Array): OldSnapshot {
  let value: unknown;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes));
  } catch {
    return { ok: false, reason: 'not JSON' };
  }
  const version: unknown =
    typeof value === 'object' && value !== null && !Array.isArray(value)
      ? (value as Readonly<Record<string, unknown>>).schemaVersion
      : undefined;
  if (version !== 1) {
    const named = version === undefined ? 'absent' : typeof version === 'number' ? String(version) : JSON.stringify(version);
    return { ok: false, reason: `version ${named}, this build reads 1` };
  }
  const issues = validateSnapshotShape(value);
  const [first] = issues;
  if (first !== undefined) {
    const at = first.instancePath === '' ? '(root)' : first.instancePath;
    return { ok: false, reason: `schema-invalid (${String(issues.length)} issues; first: ${first.keyword} at ${at})` };
  }
  return { ok: true, snapshot: value as Snapshot };
}

/** Ordinal UTF-16 compare, as plan section 3.15 orders IDs (never `localeCompare`). */
function ordinal(a: string, b: string): number {
  return a < b ? -1 : a > b ? 1 : 0;
}

/** A string member, JSON-quoted; an absent one `none`. */
const text = (v: string | undefined): string => (v === undefined ? 'none' : JSON.stringify(v));
/** A list member in canonical JSON; an absent one `[]`. */
const list = (v: readonly unknown[] | undefined): string => canonicalJson(v ?? []);

function flags(p: DemoParameter | undefined): string {
  const set = [p?.isAutomatable === true ? 'automatable' : '', p?.isReadOnly === true ? 'read-only' : ''].filter((f) => f !== '');
  return set.length === 0 ? 'none' : set.join(', ');
}

/** FR-038's parameter members in its order, each with how it is printed (plan 3.14's labels). */
const PARAMETER_MEMBERS: readonly (readonly [string, (p: DemoParameter | undefined) => string])[] = [
  ['type', (p) => p?.type ?? 'none'],
  ['stepCount', (p) => (p?.stepCount === undefined ? 'none' : String(p.stepCount))],
  ['default', (p) => (p === undefined ? 'none' : String(p.defaultNormalizedValue))],
  ['flags', flags],
  ['unit', (p) => text(p?.displayUnit)],
  ['display table', (p) => (p === undefined ? 'none' : canonicalJson(p.displayFormat))],
  ['page', (p) => text(p?.page)],
  ['section', (p) => text(p?.section)],
  ['description', (p) => text(p?.description)],
  ['relations', (p) => list(p?.relatedParameterIds)],
  ['anchors', (p) => list(p?.documentationSectionIds)],
];

interface PresetSide { readonly preset: DemoPreset | undefined; readonly sha256: string | undefined }

/** FR-038's preset members: the file hash from the adapter view, the rest from the authoring view. */
const PRESET_MEMBERS: readonly (readonly [string, (p: PresetSide) => string])[] = [
  ['file hash', (p) => p.sha256 ?? 'none'],
  ['tags', (p) => list(p.preset?.tags)],
  ['description', (p) => text(p.preset?.description)],
  ['use cases', (p) => list(p.preset?.useCases)],
];

/** An element's members besides its ID and its label. The type refuses this file when an element gets another one. */
const ELEMENT_MEMBER_NAMES: Readonly<Record<Exclude<keyof PresentationElement, 'id' | 'label'>, true>> = {
  type: true, description: true, parent: true, actions: true, relatedParameters: true, tags: true, default: true,
};
const ELEMENT_MEMBERS = (Object.keys(ELEMENT_MEMBER_NAMES) as (keyof typeof ELEMENT_MEMBER_NAMES)[]).map(
  (name) => [name, (e: PresentationElement): string => (e[name] === undefined ? 'none' : canonicalJson(e[name]))] as const,
);
const ELEMENT_LABEL: readonly (readonly [string, (e: PresentationElement) => string])[] = [['label', (e) => text(e.label)]];

/** The parts of a pattern (Phase 22 FR-022): what is played, and what is only read. */
const PATTERN_PARTS: readonly (readonly [string, (p: DemoPattern) => string])[] = [
  ['events', (p) => canonicalJson([p.durationMs, p.events])],
  ['texts', (p) => canonicalJson([p.name, p.description])],
];

/** A pronunciation entry's one member besides its term (Phase 14 FR-039). */
const PRONUNCIATION_MEMBERS: readonly (readonly [string, (e: PronunciationEntry) => string])[] = [
  ['sayAs', (e) => text(e.sayAs)],
];

/** The members whose printed values differ, one line each. */
function memberLines<T>(
  entity: ChangeEntity,
  change: 'renamed' | 'changed',
  id: string,
  members: readonly (readonly [string, (side: T) => string])[],
  a: T,
  b: T,
): ChangeLine[] {
  const lines: ChangeLine[] = [];
  for (const [member, show] of members) {
    const from = show(a);
    const to = show(b);
    if (from !== to) lines.push({ entity, change, id, member, from, to });
  }
  return lines;
}

/**
 * The values of a list parameter (Phase 22 FR-022), in the old list's order, then the added ones. A name that stands
 * once on both sides is matched by it. Of the rest, a value with the same name and number is unchanged; in lists of the
 * same length the one at the same position is the other's successor; what is left was removed or added.
 */
function valueLines(id: string, old: readonly ParameterValue[], next: readonly ParameterValue[]): ChangeLine[] {
  const once = (values: readonly ParameterValue[], name: string): boolean => values.filter((v) => v.name === name).length === 1;
  const byName = (name: string): boolean => once(old, name) && once(next, name);
  const partners = new Map<ParameterValue, ParameterValue>();
  const free = new Set(next);
  const pair = (a: ParameterValue, b: ParameterValue | undefined): void => {
    if (b === undefined || partners.has(a) || !free.delete(b)) return;
    partners.set(a, b);
  };
  for (const a of old) {
    pair(a, next.find((b) => b.name === a.name && (byName(a.name) || b.normalizedValue === a.normalizedValue)));
  }
  if (old.length === next.length) old.forEach((a, i) => { pair(a, next[i]); });

  const lines: ChangeLine[] = [];
  for (const a of old) {
    const line = { entity: 'value', id, name: a.name } as const;
    const from = String(a.normalizedValue);
    const b = partners.get(a);
    if (b === undefined) lines.push({ ...line, change: 'removed', from });
    else if (a.name !== b.name) lines.push({ ...line, change: 'renamed', from: a.name, to: b.name });
    else if (a.normalizedValue !== b.normalizedValue) lines.push({ ...line, change: 'changed', from, to: String(b.normalizedValue) });
  }
  for (const b of free) lines.push({ entity: 'value', change: 'added', id, name: b.name, to: String(b.normalizedValue) });
  return lines;
}

function parameterLines(old: Snapshot, next: Snapshot): ChangeLine[] {
  const oldAuthoring = new Map(old.authoring.parameters.map((p) => [p.id, p]));
  const nextAuthoring = new Map(next.authoring.parameters.map((p) => [p.id, p]));
  const oldByVst = new Map(old.adapter.parameters.map((p) => [p.vstId, p]));
  const nextByVst = new Map(next.adapter.parameters.map((p) => [p.vstId, p]));
  const vstIds = [...new Set([...oldByVst.keys(), ...nextByVst.keys()])].sort((x, y) => x - y);

  const lines: ChangeLine[] = [];
  for (const vstId of vstIds) {
    const a = oldByVst.get(vstId);
    const b = nextByVst.get(vstId);
    if (a === undefined) {
      if (b !== undefined) lines.push({ entity: 'parameter', change: 'added', id: b.semanticId });
      continue;
    }
    if (b === undefined) {
      lines.push({ entity: 'parameter', change: 'removed', id: a.semanticId });
      continue;
    }
    const pa = oldAuthoring.get(a.semanticId);
    const pb = nextAuthoring.get(b.semanticId);
    const renamed: readonly (readonly [string, string | undefined, string | undefined])[] = [
      ['semantic ID', a.semanticId, b.semanticId],
      ['title', a.title, b.title],
      ['name', pa?.name, pb?.name],
    ];
    for (const [member, from, to] of renamed) {
      if (from !== to) {
        lines.push({ entity: 'parameter', change: 'renamed', id: b.semanticId, member, from: text(from), to: text(to) });
      }
    }
    lines.push(...memberLines('parameter', 'changed', b.semanticId, PARAMETER_MEMBERS, pa, pb));
    lines.push(...valueLines(b.semanticId, pa?.values ?? [], pb?.values ?? []));
  }
  return lines;
}

function presetSides(s: Snapshot): Map<string, PresetSide> {
  const authoring = new Map(s.authoring.presets.map((p) => [p.id, p]));
  const hashes = new Map(s.adapter.presets.map((p) => [p.presetId, p.sha256]));
  const sides = new Map<string, PresetSide>();
  for (const id of new Set([...authoring.keys(), ...hashes.keys()])) {
    sides.set(id, { preset: authoring.get(id), sha256: hashes.get(id) });
  }
  return sides;
}

/** Added, removed and `changed` lines for entries matched by ID; `compare` gives the `changed` lines of a pair. */
function byIdLines<T>(
  entity: ChangeEntity,
  old: ReadonlyMap<string, T>,
  next: ReadonlyMap<string, T>,
  compare: (id: string, a: T, b: T) => ChangeLine[],
): ChangeLine[] {
  const lines: ChangeLine[] = [];
  for (const id of [...new Set([...old.keys(), ...next.keys()])].sort(ordinal)) {
    const a = old.get(id);
    const b = next.get(id);
    if (a === undefined) lines.push({ entity, change: 'added', id });
    else if (b === undefined) lines.push({ entity, change: 'removed', id });
    else lines.push(...compare(id, a, b));
  }
  return lines;
}

/**
 * The plugin presets by ID. A removed and an added one with the same file are one `renamed` line at the place of the new
 * ID, when no other removed or added one has that file hash (Phase 22 FR-022).
 */
function presetLines(old: ReadonlyMap<string, PresetSide>, next: ReadonlyMap<string, PresetSide>): ChangeLine[] {
  const only = (side: ReadonlyMap<string, PresetSide>, other: ReadonlyMap<string, PresetSide>, sha256: string): string[] =>
    [...side].filter(([id, p]) => !other.has(id) && p.sha256 === sha256).map(([id]) => id);
  const oldIds = new Map<string, string>();
  for (const [id, { sha256 }] of next) {
    if (old.has(id) || sha256 === undefined) continue;
    const [from, ...others] = only(old, next, sha256);
    if (from !== undefined && others.length === 0 && only(next, old, sha256).length === 1) oldIds.set(id, from);
  }
  const renamed = new Set(oldIds.values());
  const lines = byIdLines('preset', new Map([...old].filter(([id]) => !renamed.has(id))), next, (id, a, b) =>
    memberLines('preset', 'changed', id, PRESET_MEMBERS, a, b),
  );
  return lines.map((line) => {
    const { id } = line;
    const from = id === undefined ? undefined : oldIds.get(id);
    return id === undefined || from === undefined ? line : { entity: 'preset', change: 'renamed', id, member: 'ID', from, to: id };
  });
}

/** Pages, features, hints and covering relations: one bare `changed` line when the canonical JSON differs. */
function wholeEntryLines(
  entity: ChangeEntity,
  old: readonly { readonly id: string }[],
  next: readonly { readonly id: string }[],
): ChangeLine[] {
  const byId = (entries: readonly { readonly id: string }[]): Map<string, string> =>
    new Map(entries.map((e) => [e.id, canonicalJson(e)]));
  return byIdLines(entity, byId(old), byId(next), (id, a, b) => (a === b ? [] : [{ entity, change: 'changed', id }]));
}

/** The elements of the plugin's presentation schema; a snapshot without the schema has none. */
function elementsOf(s: Snapshot): Map<string, PresentationElement> {
  return new Map((s.presentation?.schema.elements ?? []).map((e) => [e.id, e]));
}

function patternsOf(s: Snapshot): Map<string, DemoPattern> {
  return new Map(s.patterns.map((p) => [p.id, p]));
}

/** The covering relations, each with its panel as the ID; a snapshot without the list has none. */
function coveredOf(s: Snapshot): readonly { readonly id: string; readonly elementIds: readonly string[] }[] {
  return (s.authoring.coveredElements ?? []).map(({ panelId, elementIds }) => ({ id: panelId, elementIds }));
}

/** The pronunciation entries by term; a snapshot without the list has none. */
function byTerm(s: Snapshot): Map<string, PronunciationEntry> {
  return new Map((s.authoring.pronunciation ?? []).map((e) => [e.term, e]));
}

/** One line per list of the `midi` member that differs; `added` when the old snapshot was made before there was one. */
function midiLines(old: Snapshot['midi'], next: Snapshot['midi']): ChangeLine[] {
  const lines: ChangeLine[] = [];
  for (const member of ['controllers', 'programs'] as const) {
    const from = old === undefined ? 'none' : canonicalJson(old[member]);
    const to = next === undefined ? 'none' : canonicalJson(next[member]);
    if (from !== to) lines.push({ entity: 'midi', change: old === undefined ? 'added' : 'changed', member, from, to });
  }
  return lines;
}

/**
 * FR-038's change list, in this order: plugin version, bundle hash, parameters (by VST ID, each with its values),
 * presets, pages, features, hints, patterns, presentation elements (Phase 12 FR-020; each by ID, ordinal), then the pronunciation list
 * (by term, Phase 14 FR-039), the covered elements (by panel, Phase 18) and what the plugin listens to (Phase 25). A failed
 * old read gives its one `schema` line and nothing else.
 */
export function diffSnapshots(old: OldSnapshot, next: Snapshot): readonly ChangeLine[] {
  if (!old.ok) return [{ entity: 'plugin', change: 'schema', from: old.reason }];
  const prev = old.snapshot;
  const lines: ChangeLine[] = [];
  if (prev.plugin.version !== next.plugin.version) {
    lines.push({ entity: 'plugin', change: 'version', from: prev.plugin.version, to: next.plugin.version });
  }
  if (prev.build.bundleSha256 !== next.build.bundleSha256) {
    lines.push({ entity: 'plugin', change: 'bundle', from: prev.build.bundleSha256, to: next.build.bundleSha256 });
  }
  lines.push(...parameterLines(prev, next));
  lines.push(...presetLines(presetSides(prev), presetSides(next)));
  lines.push(...wholeEntryLines('page', prev.authoring.pages, next.authoring.pages));
  lines.push(...wholeEntryLines('feature', prev.authoring.features, next.authoring.features));
  lines.push(...wholeEntryLines('hint', prev.authoring.scenarioHints, next.authoring.scenarioHints));
  lines.push(
    ...byIdLines('pattern', patternsOf(prev), patternsOf(next), (id, a, b) =>
      PATTERN_PARTS.filter(([, show]) => show(a) !== show(b)).map(([member]) => ({ entity: 'pattern', change: 'changed', id, member })),
    ),
  );
  lines.push(
    ...byIdLines('element', elementsOf(prev), elementsOf(next), (id, a, b) => [
      ...memberLines('element', 'renamed', id, ELEMENT_LABEL, a, b),
      ...memberLines('element', 'changed', id, ELEMENT_MEMBERS, a, b),
    ]),
  );
  lines.push(
    ...byIdLines('pronunciation', byTerm(prev), byTerm(next), (term, a, b) =>
      memberLines('pronunciation', 'changed', term, PRONUNCIATION_MEMBERS, a, b),
    ),
  );
  lines.push(...wholeEntryLines('covered', coveredOf(prev), coveredOf(next)));
  lines.push(...midiLines(prev.midi, next.midi));
  return lines;
}

/** A value's name and numbers, or both names of a renamed one. A name is free text, so it is JSON-quoted. */
function formatValueLine(line: ChangeLine): string {
  const what = `value ${line.change}: ${line.id ?? ''}:`;
  if (line.change === 'renamed') return `${what} ${text(line.from)} -> ${text(line.to)}`;
  return `${what} ${text(line.name)} ${[line.from, line.to].filter((n) => n !== undefined).join(' -> ')}`;
}

function formatLine(line: ChangeLine): string {
  if (line.entity === 'value') return formatValueLine(line);
  switch (line.change) {
    case 'schema':
      return `schema: old snapshot ${line.from ?? ''}; not compared`;
    case 'version':
      return `plugin version: ${line.from ?? ''} -> ${line.to ?? ''}`;
    case 'bundle':
      return `bundle: ${line.from ?? ''} -> ${line.to ?? ''}`;
    default: {
      const what = `${line.entity} ${line.change}:`;
      const values = `${line.member ?? ''} ${line.from ?? ''} -> ${line.to ?? ''}`;
      if (line.entity === 'midi') return `${what} ${values}`;
      // A term is free text, so it is JSON-quoted as every other free text here; that keeps each change on one line.
      const id = line.entity === 'pronunciation' ? text(line.id) : (line.id ?? '');
      if (line.member === undefined) return `${what} ${id}`;
      return line.entity === 'pattern' ? `${what} ${id}: ${line.member}` : `${what} ${id}: ${values}`;
    }
  }
}

/** One line per change, each ending in a newline; `'no change\n'` for an empty list. */
export function formatChanges(lines: readonly ChangeLine[]): string {
  if (lines.length === 0) return 'no change\n';
  return lines.map((l) => `${formatLine(l)}\n`).join('');
}
