// Parameters (spec FR-023; plan section 3.10, PD9) for set_parameter, sweep_parameter and entry parameters.
// One of the seven semantic rule families behind semantic.ts (specs/krate-demo-phase7/tasks.md correction 1).

import { matchesStep, stepsOf } from './catalog.ts';
import type { CatalogIndex } from './catalog.ts';
import { finding, nearestIds, nearestSteps } from './findings.ts';
import type { Finding } from './findings.ts';
import { pointer } from './pointer.ts';
import type { FamilyInput } from './semantic-input.ts';
import type { DemoFileAction, EntryState } from './types.ts';

type Tokens = readonly (string | number)[];

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** The items of an array member, else none (a schema finding already names it). */
function itemsOf(value: unknown): readonly unknown[] {
  return Array.isArray(value) ? value : [];
}

/**
 * One parameter use: the ID at `at/parameterId` and its values at `at/<member>`. `ramp` is the pointer tokens of what
 * makes it a transition (`rampDurationMs` for a ramp, `parameterId` for a sweep), absent for an instant set. Returns
 * the findings: an unknown or read-only parameter stops there (DS7: its values and transition say nothing more).
 */
function checkUse(
  catalog: CatalogIndex, at: Tokens, parameterId: string, values: readonly { readonly member: string; readonly value: number }[],
  ramp: { readonly member: string; readonly value: unknown; readonly kind: 'ramp' | 'sweep' } | undefined,
): Finding[] {
  const idPath = pointer(...at, 'parameterId');
  const p = catalog.parameters.get(parameterId);
  if (p === undefined) {
    return [finding('unknown_parameter', idPath, {
      value: parameterId, allowed: nearestIds([...catalog.parameters.keys()], parameterId),
      message: `"${parameterId}" is not a parameter of ${catalog.pluginId}.`,
    })];
  }
  if (p.isReadOnly) {
    return [finding('parameter_read_only', idPath, {
      value: parameterId, allowed: { description: 'a parameter the catalog marks writable' },
      message: `"${parameterId}" is read-only: the plugin only shows its value, nothing can set it.`,
    })];
  }

  const out: Finding[] = [];
  const steps = stepsOf(p);
  if (ramp !== undefined) {
    const rampPath = pointer(...at, ramp.member);
    const verb = ramp.kind === 'ramp' ? 'ramped' : 'swept';
    if (p.type !== 'continuous') {
      out.push(finding('ramp_on_stepped_parameter', rampPath, {
        value: ramp.value, allowed: { description: 'an instant set (no rampDurationMs) to one of the parameter\'s steps' },
        message: `"${parameterId}" (${p.type}) moves in steps, so it cannot be ${verb}.`,
      }));
    }
    if (!p.isAutomatable) {
      out.push(finding('ramp_not_automatable', rampPath, {
        value: ramp.value, allowed: { description: 'an instant set (no rampDurationMs)' },
        message: `"${parameterId}" is not automatable, so it cannot be ${verb}; an instant set of it is accepted.`,
      }));
    }
  }
  for (const { member, value } of values) {
    const valuePath = pointer(...at, member);
    if (value < 0 || value > 1) {
      out.push(finding('value_out_of_range', valuePath, {
        value, allowed: { min: 0, max: 1 },
        message: `"${member}" ${String(value)} of "${parameterId}" is outside the normalized range 0 to 1.`,
      }));
    } else if (!matchesStep(p, value)) {
      out.push(finding('not_a_step_value', valuePath, {
        value, allowed: nearestSteps(steps, value),
        message: `"${member}" ${String(value)} is not within 1e-6 of a step of the ${p.type} parameter "${parameterId}".`,
      }));
    }
  }
  return out;
}

function actionFindings(catalog: CatalogIndex, at: Tokens, a: DemoFileAction): Finding[] {
  if (a.type === 'set_parameter') {
    const ramp = a.rampDurationMs === undefined
      ? undefined
      : { member: 'rampDurationMs', value: a.rampDurationMs, kind: 'ramp' as const };
    return checkUse(catalog, at, a.parameterId, [{ member: 'value', value: a.value }], ramp);
  }
  if (a.type === 'sweep_parameter') {
    return checkUse(
      catalog, at, a.parameterId, [{ member: 'from', value: a.from }, { member: 'to', value: a.to }],
      { member: 'parameterId', value: a.parameterId, kind: 'sweep' },
    );
  }
  return [];
}

/** FR-023 on every structurally valid `set_parameter`, `sweep_parameter` and entry parameter (PD8). */
export function parameterFindings(input: FamilyInput): readonly Finding[] {
  const { catalog, valid } = input;
  const root: unknown = input.doc;
  if (!isObject(root)) return [];
  const out: Finding[] = [];
  itemsOf(root.segments).forEach((segment, i) => {
    if (!isObject(segment)) return;
    const entry = segment.entry;
    if (isObject(entry)) {
      itemsOf(entry.parameters).forEach((item, k) => {
        const at = ['segments', i, 'entry', 'parameters', k];
        if (!isObject(item) || !valid(pointer(...at))) return;
        const p = item as NonNullable<EntryState['parameters']>[number];
        out.push(...checkUse(catalog, at, p.parameterId, [{ member: 'value', value: p.value }], undefined));
      });
    }
    itemsOf(segment.actions).forEach((action, j) => {
      const at = ['segments', i, 'actions', j];
      if (!isObject(action) || !valid(pointer(...at))) return;
      out.push(...actionFindings(catalog, at, action as unknown as DemoFileAction));
    });
  });
  return out;
}
