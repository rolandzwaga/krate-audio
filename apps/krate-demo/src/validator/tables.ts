// The authoring tables (specs/krate-demo-phase7/plan.md section 3.15; spec FR-040; tasks.md correction 3): the action
// kinds with their timing class and host support, the limits, the rules and the snapshot's catalog, which Phase 8's
// catalog.json reads. Phase 8 DS3 (specs/krate-demo-phase8, FR-020): the catalog also lists the scenario-hint IDs.

import type { ParameterType, Snapshot } from '../metadata/types.ts';
import { stepsOf } from './catalog.ts';
import type { Steps } from './catalog.ts';
import { LIMITS } from './limits.ts';
import type { Limits } from './limits.ts';
import { RULES } from './rules.ts';
import type { RuleId, Severity } from './rules.ts';
import { ACTION_KINDS, TIMING_CLASS } from './types.ts';
import type { ActionType, TimingClass } from './types.ts';

export interface AuthoringTables {
  readonly actions: readonly { readonly type: ActionType; readonly action?: string; readonly timingClass: TimingClass | null; readonly supported: boolean }[];
  readonly limits: Limits;
  readonly rules: readonly { readonly id: RuleId; readonly severity: Severity; readonly trigger: string; readonly fixHint: string }[];
  readonly catalog: {
    readonly parameters: readonly { readonly id: string; readonly type: ParameterType; readonly steps: Steps; readonly isAutomatable: boolean; readonly isReadOnly: boolean }[];
    readonly presets: readonly string[]; readonly pages: readonly string[]; readonly features: readonly string[]; readonly patterns: readonly string[];
    readonly scenarioHints: readonly string[];
  };
}

/**
 * Host protocol v1 has no page selection, and no presentation schema exists before Phase 12 sets support from a
 * discovered one (plan 3.15), so those kinds are unsupported; every other kind is.
 */
function isSupported(type: ActionType): boolean {
  return type !== 'select_page' && type !== 'presentation';
}

export function tables(snapshot: Snapshot): AuthoringTables {
  const { authoring } = snapshot;
  return {
    actions: ACTION_KINDS.map((kind) => ({
      type: kind.type,
      ...(kind.action === undefined ? {} : { action: kind.action }),
      timingClass: TIMING_CLASS(kind),
      supported: isSupported(kind.type),
    })),
    limits: { ...LIMITS },
    rules: RULES.map((r) => ({ id: r.id, severity: r.severity, trigger: r.trigger, fixHint: r.fixHint })),
    catalog: {
      parameters: authoring.parameters.map((p) => ({
        id: p.id,
        type: p.type,
        steps: stepsOf(p),
        isAutomatable: p.isAutomatable,
        isReadOnly: p.isReadOnly,
      })),
      presets: authoring.presets.map((p) => p.id),
      pages: authoring.pages.map((p) => p.id),
      features: authoring.features.map((f) => f.id),
      patterns: authoring.patterns.map((p) => p.id),
      scenarioHints: authoring.scenarioHints.map((h) => h.id),
    },
  };
}
