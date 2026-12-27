// What the measuring needs to know of shots (specs/krate-demo-phase23/plan.md section 3.4; FR-024): an element at a
// moment of its segment, and the actions that can move or hide an element. Pure.

import { EXPANSION_ACTIONS } from './presentation-state.ts';
import type { PresentationIndex } from './presentation-state.ts';

/** `afterAction`: the index in the segment's `actions` of the last layout action before the moment; null: the entry state. */
export interface NeededArea { readonly elementId: string; readonly afterAction: number | null }

/** A needed area with the shots that read it (indexes in `shots`), in file order. Never empty when it comes from a demo file. */
export interface SegmentArea extends NeededArea { readonly shotIndexes: readonly number[] }

/** The presentation actions that move or hide elements, whatever the element's type. */
const LAYOUT_ACTIONS: ReadonlySet<string> = new Set(['select', 'expand', 'collapse', 'scroll_to', 'reset_presentation_state']);

/**
 * True for the actions of the spec's term "Layout action". `open` and `close` count on a panel only, so never without an
 * index. Takes a file's action, or `{ type, ...presentation }` of a `LiveAction`.
 */
export function isLayoutAction(
  action: { readonly type: string; readonly action?: string; readonly elementId?: string }, index: PresentationIndex | null,
): boolean {
  if (action.type === 'select_page') return true;
  if (action.type !== 'presentation' || action.action === undefined) return false;
  if (LAYOUT_ACTIONS.has(action.action)) return true;
  return EXPANSION_ACTIONS.has(action.action) && action.elementId !== undefined
    && index?.byId.get(action.elementId)?.type === 'panel';
}
