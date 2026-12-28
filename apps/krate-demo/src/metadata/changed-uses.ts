// Which segments of a demo file use which changed entries (specs/krate-demo-phase22/plan.md section 3.5; spec FR-024,
// FR-026, FR-034). Pure: the change lines are `diffSnapshots`'s, and nothing is read or started.

import type { ControllerType } from '../host/midi.ts';
import { matchesStep } from '../validator/catalog.ts';
import { pointer } from '../validator/pointer.ts';
import { controlOf } from '../validator/timeline.ts';
import type { DemoFile, DemoFileAction, Reference } from '../validator/types.ts';
import type { ChangeEntity, ChangeLine } from './diff.ts';
import type { Snapshot } from './types.ts';

export interface ChangedUse {
  readonly segmentId: string;
  /** The member that names the entry or holds the number; of a `midi` line the action or the event. */
  readonly pointer: string;
  readonly line: ChangeLine;
  /** `change` counts for the verdict; `to_read` is prose. */
  readonly weight: 'change' | 'to_read';
}

const PROSE_ENTITIES: ReadonlySet<ChangeEntity> = new Set<ChangeEntity>(['page', 'feature', 'hint', 'pronunciation', 'covered']);
const PROSE_MEMBERS: Partial<Readonly<Record<ChangeEntity, readonly string[]>>> = {
  parameter: ['description', 'anchors', 'relations', 'page', 'section'],
  preset: ['tags', 'description', 'use cases'],
  pattern: ['texts'],
  element: ['description'],
};

/** FR-034: the line is text for a reader and never changes a verdict. */
export function isProse(line: ChangeLine): boolean {
  if (PROSE_ENTITIES.has(line.entity)) return true;
  return line.member !== undefined && PROSE_MEMBERS[line.entity]?.includes(line.member) === true;
}

/** One entry per changed default (FR-026). */
export function changedDefaults(lines: readonly ChangeLine[]): readonly ChangeLine[] {
  return lines.filter((line) => line.entity === 'parameter' && line.change === 'changed' && line.member === 'default');
}

/** What a `{ catalog }` reference can name (`allIds` in src/validator/catalog.ts): no element, term or covering panel. */
const CATALOG_ENTITIES: ReadonlySet<ChangeEntity> = new Set<ChangeEntity>([
  'parameter', 'preset', 'page', 'feature', 'hint', 'pattern']);

/** One entry of a `midi` line's list; a program has no type. */
interface Listened {
  readonly type?: ControllerType; readonly controller?: number; readonly channels: readonly number[];
  readonly name?: string; readonly default?: number; readonly parameterId?: string; readonly count?: number;
}
/** What an action or an event moves or selects; without a type it is a program. */
interface Moved { readonly type?: ControllerType; readonly controller?: number | undefined; readonly channel: number }

/** The printed list; `none` is a snapshot without the member. */
function listOf(printed: string | undefined): readonly Listened[] {
  return printed === undefined || printed === 'none' ? [] : JSON.parse(printed) as readonly Listened[];
}

/** FR-024: the old entry is gone or means something else. `target` is a running number and is not compared. */
function isAffected(moved: Moved, line: ChangeLine): boolean {
  if (line.member !== (moved.type === undefined ? 'programs' : 'controllers')) return false;
  const entryIn = (list: readonly Listened[]): Listened | undefined =>
    list.find((e) => e.type === moved.type && e.controller === moved.controller && e.channels.includes(moved.channel));
  const before = entryIn(listOf(line.from));
  if (before === undefined) return false;
  const after = entryIn(listOf(line.to));
  return after === undefined
    || (['name', 'default', 'parameterId', 'count'] as const).some((member) => before[member] !== after[member]);
}

/** A renamed entry's old ID: a parameter's is printed as a JSON string, a plugin preset's bare. */
function oldIdOf(line: ChangeLine): string | undefined {
  if (line.change !== 'renamed' || line.from === undefined) return undefined;
  if (line.entity === 'parameter' && line.member === 'semantic ID') return JSON.parse(line.from) as string;
  return line.entity === 'preset' && line.member === 'ID' ? line.from : undefined;
}

/** Every pointer of the document with its place in the file. */
function placesOf(value: unknown, at = '', places = new Map<string, number>()): ReadonlyMap<string, number> {
  places.set(at, places.size);
  if (typeof value === 'object' && value !== null) {
    for (const [key, member] of Object.entries(value)) placesOf(member, at + pointer(key), places);
  }
  return places;
}

/** A place in the file that can use a changed entry. */
interface Site { readonly pointer: string; readonly uses: (line: ChangeLine) => boolean }

/**
 * The uses of the removed, renamed and changed entries, by segment, by pointer in file order, then by the order of the
 * lines. The file was written for the old plugin or already follows the new one, so a renamed parameter or preset is
 * found by both its IDs. An added entry has no use. A segment's narration entry counts as the segment.
 */
export function changedUses(demo: DemoFile, lines: readonly ChangeLine[], old: Snapshot): readonly ChangedUse[] {
  const oldIds = new Map<string, string>();
  for (const line of lines) {
    const oldId = oldIdOf(line);
    if (oldId !== undefined && line.id !== undefined) oldIds.set(`${line.entity} ${line.id}`, oldId);
  }
  /** The old ID of the line's entry. A removed entry has only that one; the ID of a value's line is its parameter's. */
  const oldIdFor = (line: ChangeLine): string | undefined => {
    if (line.change === 'removed' && line.entity !== 'value') return line.id;
    return oldIds.get(`${line.entity === 'value' ? 'parameter' : line.entity} ${line.id ?? ''}`) ?? line.id;
  };

  const isNamed = (line: ChangeLine, id: string): boolean => id === line.id || id === oldIdFor(line);
  const names = (at: string, entity: ChangeEntity, id: string): Site =>
    ({ pointer: at, uses: (line) => line.entity === entity && isNamed(line, id) });
  const holds = (at: string, parameterId: string, value: number): Site => ({
    pointer: at,
    uses: (line) => {
      if (line.entity !== 'value' || !isNamed(line, parameterId)) return false;
      const oldId = oldIdFor(line);
      const parameter = old.authoring.parameters.find((p) => p.id === oldId);
      const values = parameter?.values?.filter((v) => v.name === line.name) ?? [];
      return parameter !== undefined && matchesStep({ ...parameter, values }, value);
    },
  });
  const moves = (at: string, moved: Moved): Site =>
    ({ pointer: at, uses: (line) => line.entity === 'midi' && isAffected(moved, line) });
  const references = (at: string, refs: readonly Reference[]): readonly Site[] => refs.flatMap(({ catalog }, k) =>
    catalog === undefined ? [] : [{
      pointer: at + pointer(k, 'catalog'),
      uses: (line: ChangeLine) => CATALOG_ENTITIES.has(line.entity) && isProse(line) && isNamed(line, catalog),
    }]);

  const actionSites = (at: string, action: DemoFileAction): readonly Site[] => {
    switch (action.type) {
      case 'set_parameter': {
        const named = names(`${at}/parameterId`, 'parameter', action.parameterId);
        return action.rampDurationMs === undefined ? [named, holds(`${at}/value`, action.parameterId, action.value)] : [named];
      }
      case 'sweep_parameter': return [names(`${at}/parameterId`, 'parameter', action.parameterId)];
      case 'load_preset': return [names(`${at}/presetId`, 'preset', action.presetId)];
      case 'select_page': return [names(`${at}/pageId`, 'page', action.pageId)];
      case 'presentation': return 'elementId' in action ? [names(`${at}/elementId`, 'element', action.elementId)] : [];
      case 'wait': case 'capture_marker': return [];
      case 'midi':
        switch (action.action) {
          case 'play_note': case 'play_chord': return [];
          case 'play_pattern': return [names(`${at}/patternId`, 'pattern', action.patternId)];
          case 'play_events': return action.events.flatMap((e, k) =>
            e.type === 'controlChange' || e.type === 'pitchBend'
              ? [moves(at + pointer('events', k), { type: e.type, controller: e.controller, channel: e.channel ?? 0 })] : []);
          case 'program_change': return [moves(at, { channel: action.channel ?? 0 })];
          default: {
            const { type, controller } = controlOf(action);
            return [moves(at, { type, controller, channel: action.channel ?? 0 })];
          }
        }
    }
  };

  const places = placesOf(demo);
  const used = lines.filter((line) => line.change !== 'added');
  return demo.segments.flatMap((segment, i) => {
    const at = pointer('segments', i);
    const { entry } = segment;
    const sites: readonly Site[] = [
      ...references(`${at}/documentationReferences`, segment.documentationReferences),
      ...(segment.featureIds ?? []).map((id, k) => names(at + pointer('featureIds', k), 'feature', id)),
      ...(entry?.presetId === undefined ? [] : [names(`${at}/entry/presetId`, 'preset', entry.presetId)]),
      ...(entry?.parameters ?? []).flatMap(({ parameterId, value }, k) => {
        const parameterAt = at + pointer('entry', 'parameters', k);
        return [names(`${parameterAt}/parameterId`, 'parameter', parameterId), holds(`${parameterAt}/value`, parameterId, value)];
      }),
      ...(entry?.pageId === undefined ? [] : [names(`${at}/entry/pageId`, 'page', entry.pageId)]),
      ...(entry?.panels ?? []).map((p, k) => names(at + pointer('entry', 'panels', k, 'elementId'), 'element', p.elementId)),
      ...segment.actions.flatMap((action, j) => actionSites(at + pointer('actions', j), action)),
      ...demo.narration.flatMap((n, k) =>
        n.demoSegmentId === segment.id ? references(pointer('narration', k, 'references'), n.references ?? []) : []),
    ];
    const place = (site: Site): number => places.get(site.pointer) ?? 0;
    return [...sites].sort((a, b) => place(a) - place(b)).flatMap((site) =>
      used.filter(site.uses).map((line): ChangedUse =>
        ({ segmentId: segment.id, pointer: site.pointer, line, weight: isProse(line) ? 'to_read' : 'change' })));
  });
}
