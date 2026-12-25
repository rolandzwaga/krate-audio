// PD19's decision on a supplied presentation schema (specs/krate-demo-phase7/plan.md PD19, section 3.14; tasks.md
// correction 2): absent, refused with a reason, or accepted with its identity. gate.ts binds the identity (T040);
// semantic-host.ts emits the findings (T054). The capabilities that go with the schema can refuse it too
// (specs/krate-demo-phase12/plan.md section 3.8 "Context and report").

import { validatePresentationCapabilitiesShape, validatePresentationSchemaShape } from './schemas.ts';
import type { SchemaIssue } from './schemas.ts';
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
  | {
      readonly status: 'accepted'; readonly identity: PresentationSchemaIdentity; readonly schema: AcceptedPresentationSchema;
      /** Null without capabilities: the schema does not carry the limit. */
      readonly maxHighlights: number | null;
      /** The capabilities document's; without one the schema's own list. */
      readonly capabilities: readonly string[];
    };

function record(value: unknown): Readonly<Record<string, unknown>> | undefined {
  return typeof value === 'object' && value !== null && !Array.isArray(value) ? (value as Record<string, unknown>) : undefined;
}

/**
 * Why `value` is no success response, in order: `apiVersion.major` first (a number other than 1 is refused naming it),
 * then the shape (refused with the first issue), then an error response (refused naming its code). `what` is the
 * subject and its verb's number.
 */
function responseProblem(
  value: unknown, what: { readonly name: string; readonly plural: boolean; readonly file: string },
  shapeIssues: (v: unknown) => readonly SchemaIssue[],
): string | undefined {
  const major = record(record(value)?.apiVersion)?.major;
  if (typeof major === 'number' && major !== 1) {
    return `${what.name} ${what.plural ? 'have' : 'has'} apiVersion.major ${String(major)}; this validator reads apiVersion.major 1 only`;
  }

  const [issue] = shapeIssues(value);
  if (issue !== undefined) {
    const at = issue.instancePath === '' ? 'the response' : `"${issue.instancePath}"`;
    return `${what.name} ${what.plural ? 'do' : 'does'} not match ${what.file}: ${at} ${issue.message} (${issue.keyword})`;
  }

  const error = record(record(value)?.error);
  return error === undefined
    ? undefined
    : `${what.name} ${what.plural ? 'are' : 'is'} an error response: ${String(error.code)}: ${String(error.message)}`;
}

/**
 * PD19, in order: the schema is a success response of API major 1 (`responseProblem`), then its `pluginId` is the
 * snapshot's (refused naming both), then the same of `capabilities`, when given, whose `pluginId` is the schema's.
 */
export function presentationIntake(value: unknown, snapshotPluginId: string, capabilities?: unknown): PresentationIntake {
  if (value === undefined) return { status: 'absent' };

  const schemaProblem = responseProblem(
    value, { name: 'the presentation schema', plural: false, file: 'get-presentation-schema.schema.json' },
    validatePresentationSchemaShape,
  );
  if (schemaProblem !== undefined) return { status: 'refused', reason: schemaProblem };

  const schema = value as AcceptedPresentationSchema;
  if (schema.pluginId !== snapshotPluginId) {
    return {
      status: 'refused',
      reason: `the presentation schema is for plugin ${schema.pluginId}, but the catalog is for plugin ${snapshotPluginId}`,
    };
  }
  const accepted = {
    status: 'accepted',
    identity: { pluginId: schema.pluginId, schemaRevision: schema.schemaRevision, schemaGeneration: schema.schemaGeneration },
    schema,
  } as const;
  if (capabilities === undefined) return { ...accepted, maxHighlights: null, capabilities: schema.capabilities };

  const capabilitiesProblem = responseProblem(
    capabilities, { name: 'the presentation capabilities', plural: true, file: 'get-presentation-capabilities.schema.json' },
    validatePresentationCapabilitiesShape,
  );
  if (capabilitiesProblem !== undefined) return { status: 'refused', reason: capabilitiesProblem };
  const given = capabilities as {
    readonly pluginId: string; readonly capabilities: readonly string[]; readonly maxHighlights: number;
  };
  if (given.pluginId !== schema.pluginId) {
    return {
      status: 'refused',
      reason: `the presentation capabilities are for plugin ${given.pluginId}, but the schema is for plugin ${schema.pluginId}`,
    };
  }
  return { ...accepted, maxHighlights: given.maxHighlights, capabilities: given.capabilities };
}
