// PD19's decision on a supplied presentation schema (specs/krate-demo-phase7/plan.md PD19, section 3.14; tasks.md
// correction 2): absent, refused with a reason, or accepted with its identity. gate.ts binds the identity (T040);
// semantic-host.ts emits the findings (T054).

import { validatePresentationSchemaShape } from './schemas.ts';
import type { ElementAction } from './types.ts';

/** `{pluginId, schemaRevision, schemaGeneration}` of an accepted schema (get-presentation-schema.schema.json:18-20). */
export interface PresentationSchemaIdentity {
  readonly pluginId: string; readonly schemaRevision: number; readonly schemaGeneration: number;
}

/**
 * The success response `contracts/presentation/get-presentation-schema.schema.json` `#/$defs/response` declares (its
 * elements are `contracts/presentation/element.schema.json`, its enums `common.schema.json`), read-only.
 */
export interface AcceptedPresentationSchema {
  readonly apiVersion: { readonly major: 1; readonly minor: number };
  readonly pluginId: string;
  readonly schemaRevision: number;
  readonly schemaGeneration: number;
  readonly elements: readonly {
    readonly id: string;
    readonly type: 'tab' | 'popup' | 'panel' | 'section' | 'control' | 'tooltip' | 'scroll_container' | 'region';
    readonly label: string;
    readonly description?: string;
    readonly parent?: string;
    readonly actions: readonly ElementAction[];
    readonly relatedParameters?: readonly string[];
    readonly tags?: readonly string[];
    readonly default?: { readonly selected?: boolean; readonly expanded?: boolean };
  }[];
  readonly actionTypes: readonly ElementAction[];
  readonly capabilities: readonly (
    | 'tab_selection' | 'popup_control' | 'panel_expansion' | 'highlighting' | 'tooltip_control' | 'scroll_to_element'
    | 'state_inspection' | 'state_restoration' | 'async_completion' | 'event_notifications'
  )[];
  readonly highlightStyles: readonly string[];
}

export type PresentationIntake =
  | { readonly status: 'absent' }
  | { readonly status: 'refused'; readonly reason: string }
  | { readonly status: 'accepted'; readonly identity: PresentationSchemaIdentity; readonly schema: AcceptedPresentationSchema };

function record(value: unknown): Readonly<Record<string, unknown>> | undefined {
  return typeof value === 'object' && value !== null && !Array.isArray(value) ? (value as Record<string, unknown>) : undefined;
}

/**
 * PD19, in order: `apiVersion.major` first (a number other than 1 is refused naming it), then the shape against
 * `get-presentation-schema.schema.json#/$defs/response` (refused with the first issue), then an error response
 * (refused naming its code), then the success response's `pluginId` against the snapshot's (refused naming both).
 */
export function presentationIntake(value: unknown, snapshotPluginId: string): PresentationIntake {
  if (value === undefined) return { status: 'absent' };

  const major = record(record(value)?.apiVersion)?.major;
  if (typeof major === 'number' && major !== 1) {
    return {
      status: 'refused',
      reason: `the presentation schema has apiVersion.major ${String(major)}; this validator reads apiVersion.major 1 only`,
    };
  }

  const [issue] = validatePresentationSchemaShape(value);
  if (issue !== undefined) {
    const at = issue.instancePath === '' ? 'the response' : `"${issue.instancePath}"`;
    return {
      status: 'refused',
      reason: `the presentation schema does not match get-presentation-schema.schema.json: ${at} ${issue.message} (${issue.keyword})`,
    };
  }

  const response = record(value) ?? {};
  const error = record(response.error);
  if (error !== undefined) {
    return {
      status: 'refused',
      reason: `the presentation schema is an error response: ${String(error.code)}: ${String(error.message)}`,
    };
  }

  const schema = value as AcceptedPresentationSchema;
  if (schema.pluginId !== snapshotPluginId) {
    return {
      status: 'refused',
      reason: `the presentation schema is for plugin ${schema.pluginId}, but the catalog is for plugin ${snapshotPluginId}`,
    };
  }
  return {
    status: 'accepted',
    identity: { pluginId: schema.pluginId, schemaRevision: schema.schemaRevision, schemaGeneration: schema.schemaGeneration },
    schema,
  };
}
