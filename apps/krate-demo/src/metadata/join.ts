// The parameter join (specs/krate-demo-phase6/plan.md section 3.6; DS2, FR-023 to FR-026, FR-029): dump facts from the
// host, semantic facts from the sidecar, no member from both.

import type { ParameterDumpEntry } from '../host/index.ts';
import { MetadataError } from './errors.ts';
import type { DemoParameter, ParameterType, ParameterValue, Sidecar, SidecarParameter } from './types.ts';

/** FR-026: value names are listed only up to this many steps (PD11). */
const MAX_NAMED_STEPS = 256;

/** DS2, literally: `stepCount` 0 → continuous, then `isList` → enumerated, then `stepCount` 1 → boolean, else discrete. */
export function parameterType(entry: ParameterDumpEntry): ParameterType {
  if (entry.stepCount === 0) return 'continuous';
  if (entry.isList) return 'enumerated';
  if (entry.stepCount === 1) return 'boolean';
  return 'discrete';
}

export interface JoinedParameter extends Omit<DemoParameter, 'displayFormat'> {
  readonly vstId: number;
  readonly title: string;
  readonly needs: 'values' | 'table' | 'current';
}

export interface JoinResult {
  /** VST-ID order; the display format is still unresolved for tables. */
  readonly parameters: readonly JoinedParameter[];
  readonly hidden: readonly { readonly vstId: number; readonly title: string }[];
  readonly warnings: readonly string[];
}

/**
 * Joins the sidecar with the dump (plan section 3.6). Drift (added, removed, renamed) is `drift.ts`'s and runs first
 * (plan section 3.11), so every sidecar entry here names a dump entry.
 */
export function joinParameters(sidecar: Sidecar, dump: readonly ParameterDumpEntry[]): JoinResult {
  const byVstId = new Map<number, ParameterDumpEntry>(dump.map((entry) => [entry.id, entry]));

  // Refusal 1 (FR-024): a sidecar entry naming a hidden dump entry.
  for (const p of sidecar.parameters) {
    const entry = byVstId.get(p.vstId);
    if (entry?.isHidden === true) {
      throw new MetadataError(
        'hidden_parameter_mapped',
        `${p.id}: VST ID ${String(p.vstId)} "${entry.title}" is hidden by the plugin and cannot be mapped`,
        { semanticId: p.id, vstId: p.vstId, title: entry.title },
      );
    }
  }

  // Refusal 2 (FR-025): two sidecar entries for one VST ID.
  const mappedBy = new Map<number, string>();
  for (const p of sidecar.parameters) {
    const first = mappedBy.get(p.vstId);
    if (first !== undefined) {
      throw new MetadataError(
        'duplicate_mapping',
        `VST ID ${String(p.vstId)} is mapped by both ${first} and ${p.id}`,
        { vstId: p.vstId, semanticIds: [first, p.id] },
      );
    }
    mappedBy.set(p.vstId, p.id);
  }

  const warnings: string[] = [];
  const parameters = [...sidecar.parameters]
    .sort((a, b) => a.vstId - b.vstId)
    .map((p) => {
      const entry = byVstId.get(p.vstId);
      if (entry === undefined) {
        throw new Error(`${p.id}: VST ID ${String(p.vstId)} is not in the dump; drift is checked before the join`);
      }
      return joinOne(p, entry, warnings);
    });

  const hidden = dump
    .filter((entry) => entry.isHidden)
    .map((entry) => ({ vstId: entry.id, title: entry.title }))
    .sort((a, b) => a.vstId - b.vstId);

  return { parameters, hidden, warnings };
}

function joinOne(p: SidecarParameter, entry: ParameterDumpEntry, warnings: string[]): JoinedParameter {
  const type = parameterType(entry);
  const values = type === 'continuous' ? undefined : valueList(entry);
  if (type === 'enumerated' && values === undefined) {
    throw new MetadataError(
      'enumeration_unnamed',
      `${p.id}: enumerated VST ID ${String(p.vstId)} "${entry.title}" has ${String(entry.stepCount)} steps and the dump names none`,
      { semanticId: p.id, vstId: p.vstId, stepCount: entry.stepCount },
    );
  }
  if (values !== undefined) warnings.push(...duplicateNameWarnings(p.id, values));

  const needs = values !== undefined ? 'values' : entry.isReadOnly ? 'current' : 'table';
  return {
    id: p.id,
    name: p.name ?? entry.title,
    description: p.description,
    type,
    normalizedRange: [0, 1],
    defaultNormalizedValue: entry.defaultNormalizedValue,
    displayUnit: entry.units,
    isAutomatable: entry.canAutomate,
    isReadOnly: entry.isReadOnly,
    ...(type === 'continuous' ? {} : { stepCount: entry.stepCount }),
    ...(values === undefined ? {} : { values }),
    ...(p.page === undefined ? {} : { page: p.page }),
    ...(p.section === undefined ? {} : { section: p.section }),
    ...(p.relatedParameterIds === undefined ? {} : { relatedParameterIds: p.relatedParameterIds }),
    ...(p.documentationSectionIds === undefined ? {} : { documentationSectionIds: p.documentationSectionIds }),
    vstId: p.vstId,
    title: entry.title,
    needs,
  };
}

/** FR-026: `valueStrings[i]` at `i / stepCount` for a stepped entry of at most 256 steps whose dump names every step. */
function valueList(entry: ParameterDumpEntry): ParameterValue[] | undefined {
  const strings = entry.valueStrings;
  if (entry.stepCount > MAX_NAMED_STEPS || strings?.length !== entry.stepCount + 1) return undefined;
  return strings.map((name, index) => ({ index, name, normalizedValue: index / entry.stepCount }));
}

/** One warning per name that appears more than once: `<id>: value name "<n>" appears <k> times` (FR-026). */
function duplicateNameWarnings(id: string, values: readonly ParameterValue[]): string[] {
  const counts = new Map<string, number>();
  for (const v of values) counts.set(v.name, (counts.get(v.name) ?? 0) + 1);
  return [...counts]
    .filter(([, k]) => k > 1)
    .map(([name, k]) => `${id}: value name "${name}" appears ${String(k)} times`);
}
