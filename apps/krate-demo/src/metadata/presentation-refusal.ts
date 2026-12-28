// Why a plugin's presentation schema is refused as a whole, with the element that breaks the contract
// (specs/krate-demo-phase12/plan.md section 3.7; FR-019). Pure. Used by presentation-check.ts, and by generate.ts for an
// answer that the host connection refused before that check could see it.

import { presentationIntake } from '../validator/presentation-intake.ts';
import { validatePresentationSchemaShape } from '../validator/schemas.ts';

export interface Problem {
  readonly elementId?: string;
  readonly text: string;
  /** Absent: the plugin's schema is wrong. */
  readonly from?: 'sidecar';
}

/** The ID of the element that holds the first shape issue, which is the one `presentationIntake` gives as its reason. */
function malformedElementId(schema: unknown): string | undefined {
  const [issue] = validatePresentationSchemaShape(schema);
  const index = /^\/elements\/(\d+)/.exec(issue?.instancePath ?? '')?.[1];
  if (index === undefined) return undefined;
  const element = (schema as { readonly elements: readonly unknown[] }).elements[Number(index)];
  return typeof element === 'object' && element !== null && 'id' in element && typeof element.id === 'string'
    ? element.id
    : undefined;
}

/** Why the intake refuses `schema` for the plugin, with the element that breaks its shape; undefined when it does not. */
export function schemaRefusal(schema: unknown, pluginId: string): Problem | undefined {
  const intake = presentationIntake(schema, pluginId);
  if (intake.status === 'accepted') return undefined;
  const reason = intake.status === 'refused' ? intake.reason : 'the plugin gave no presentation schema';
  const elementId = malformedElementId(schema);
  return elementId === undefined ? { text: reason } : { elementId, text: `element "${elementId}": ${reason}` };
}
