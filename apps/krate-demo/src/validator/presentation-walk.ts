// The walk over one segment's presentation actions in cursor order (specs/krate-demo-phase12/plan.md section 3.8 "The
// walk"; FR-022, FR-023, FR-025, FR-026, FR-068): what each action finds on the screen the actions before it left. Pure.

import { applyToView, coveredBy, defaultView, highlightsAt, visibleIn } from './presentation-state.ts';
import type { HighlightModel, PresentationIndex, ViewModel, ViewStep } from './presentation-state.ts';
import type { AuthoringTables } from './tables.ts';
import type { DemoFileAction } from './types.ts';

/** An action of the segment with its place in `actions` and its cursor time. */
export interface WalkAction {
  readonly index: number;
  readonly atMs: number;
  readonly action: Extract<DemoFileAction, { type: 'select_page' | 'presentation' }>;
}

/** The segment's entry state; `index` is the member's place in `entry.panels`. */
export interface WalkEntry {
  readonly pageId?: string;
  readonly panels: readonly { readonly index: number; readonly elementId: string; readonly expanded: boolean }[];
}

/** The caller leaves out every action, page and panel that already has a finding: the walk neither judges nor applies it. */
export interface WalkInput {
  readonly index: PresentationIndex;
  readonly tables: { readonly catalog: Pick<AuthoringTables['catalog'], 'pages'> };
  readonly segment: { readonly actions: readonly WalkAction[] };
  readonly entry: WalkEntry;
  /** The plugin's capabilities. */
  readonly capabilities: readonly string[];
  /** Null: the limit is not known, and `too_many_highlights` is not judged. */
  readonly maxHighlights: number | null;
}

/** An action index, the entry's page, or the entry's panel k. */
export type WalkPlace = number | { readonly entry: 'pageId' } | { readonly entryPanel: number };

export type WalkProblem =
  /** `elementId` is the tab to select or the panel to expand or collapse; `wanted` is the element that does not show. */
  | { readonly kind: 'element_unavailable'; readonly at: WalkPlace;
      readonly need: 'select_tab' | 'expand_panel' | 'collapse_panel'; readonly elementId: string; readonly wanted: string }
  | { readonly kind: 'too_many_highlights'; readonly at: WalkPlace; readonly showing: readonly string[]; readonly max: number }
  | { readonly kind: 'page_without_tab'; readonly at: WalkPlace; readonly pageId: string; readonly pagesWithTab: readonly string[] }
  | { readonly kind: 'highlighting_not_offered'; readonly at: WalkPlace };

export function walkPresentation(input: WalkInput): readonly WalkProblem[] {
  return walk(input).problems;
}

/** The view before each of `input.segment.actions`. */
export function followView(input: WalkInput): readonly ViewModel[] {
  return walk(input).views;
}

type Visibility = ReturnType<typeof visibleIn>;

/** Whether the tabs above the element are selected; a collapsed panel is no obstacle, and hides no highlight. */
function visibleByTabs(index: PresentationIndex, view: ViewModel, id: string): Visibility {
  return visibleIn(index, { selected: view.selected, expanded: new Map() }, id);
}

/**
 * A tab can be selected when its group's parent shows, also when that parent is a tab that is not selected
 * (specs/krate-demo/contracts/presentation-api.md "Visibility and availability"), and is not collapsed (FR-026), and no
 * open panel covers the tab itself (specs/krate-demo-phase18/spec.md FR-013).
 */
function selectable(index: PresentationIndex, view: ViewModel, tab: string): Visibility {
  const parent = index.byId.get(tab)?.parent;
  if (parent !== undefined) {
    const shown = visibleIn(index, view, parent);
    if (!shown.ok) return shown;
    if (view.expanded.get(parent) === false) return { ok: false, need: 'expand_panel', elementId: parent };
  }
  const panel = coveredBy(index, view, tab);
  return panel === undefined ? { ok: true } : { ok: false, need: 'collapse_panel', elementId: panel };
}

/**
 * A page can be selected when each of its tabs can, one after the other, outermost first, as the engine sends them. The
 * view after all of them would not do: a page that replaces the covering panel's own page has then hidden that panel.
 */
function pageSelectable(index: PresentationIndex, view: ViewModel, pageId: string): Visibility {
  let current = view;
  for (const tab of index.pageTabs(pageId) ?? []) {
    const found = selectable(index, current, tab);
    if (!found.ok) return found;
    current = applyToView(index, current, { kind: 'select', tab });
  }
  return { ok: true };
}

/** What an element action does to the view; undefined when it changes no tab and no panel. */
function stepOf(index: PresentationIndex, action: string, elementId: string): ViewStep | undefined {
  switch (action) {
    case 'select': return { kind: 'select', tab: elementId };
    case 'expand': return { kind: 'expanded', elementId, value: true };
    case 'collapse': return { kind: 'expanded', elementId, value: false };
    // On a panel they are synonyms of expand and collapse; a popup is not followed (DS10).
    case 'open': case 'close':
      return index.byId.get(elementId)?.type === 'panel' ? { kind: 'expanded', elementId, value: action === 'open' } : undefined;
    default: return undefined;
  }
}

/** One pass over the entry state and the actions. An action with a problem is not applied. */
function walk(input: WalkInput): { readonly problems: readonly WalkProblem[]; readonly views: readonly ViewModel[] } {
  const { index, entry, maxHighlights } = input;
  const problems: WalkProblem[] = [];
  const views: ViewModel[] = [];
  const highlights = new Map<string, { readonly startMs: number; readonly durationMs: number | null }>();
  let view = defaultView(index);

  const apply = (step: ViewStep): void => {
    view = applyToView(index, view, step);
    for (const id of highlights.keys()) if (!visibleByTabs(index, view, id).ok) highlights.delete(id);
  };
  /** Whether the element can be used; a problem when not. */
  const usable = (at: WalkPlace, wanted: string, found: Visibility): boolean => {
    if (!found.ok) problems.push({ kind: 'element_unavailable', at, need: found.need, elementId: found.elementId, wanted });
    return found.ok;
  };
  /** The step that shows the page; undefined, with a problem, when no tab does. */
  const pageStep = (at: WalkPlace, pageId: string): ViewStep | undefined => {
    const tabs = index.pageTabs(pageId);
    if (tabs !== undefined) return { kind: 'select_page', tabs };
    const pagesWithTab = input.tables.catalog.pages.filter((p) => index.pageTabs(p) !== undefined);
    problems.push({ kind: 'page_without_tab', at, pageId, pagesWithTab });
    return undefined;
  };

  if (entry.pageId !== undefined) {
    const step = pageStep({ entry: 'pageId' }, entry.pageId);
    if (step !== undefined) apply(step);
  }
  for (const { index: k, elementId, expanded } of entry.panels) {
    if (usable({ entryPanel: k }, elementId, visibleByTabs(index, view, elementId))) {
      apply({ kind: 'expanded', elementId, value: expanded });
    }
  }

  for (const { index: at, atMs, action } of input.segment.actions) {
    views.push(view);
    if (action.type === 'select_page') {
      const step = pageStep(at, action.pageId);
      if (step !== undefined && usable(at, action.pageId, pageSelectable(index, view, action.pageId))) apply(step);
    } else if (!('elementId' in action)) {
      if (action.action === 'reset_presentation_state') {
        highlights.clear();
        apply({ kind: 'reset' });
      } else if (input.capabilities.includes('highlighting')) {
        highlights.clear();
      } else {
        problems.push({ kind: 'highlighting_not_offered', at });
      }
    } else {
      const { elementId } = action;
      const found = action.action === 'select' ? selectable(index, view, elementId) : visibleIn(index, view, elementId);
      if (!usable(at, elementId, found)) continue;
      if (action.action === 'highlight') {
        const showing = othersShowing(highlights, atMs, elementId);
        if (maxHighlights !== null && showing.length >= maxHighlights) {
          problems.push({ kind: 'too_many_highlights', at, showing, max: maxHighlights });
        } else {
          highlights.set(elementId, { startMs: atMs, durationMs: action.arguments?.durationMs ?? null });
        }
      } else if (action.action === 'clear_highlight') {
        highlights.delete(elementId);
      } else {
        const step = stepOf(index, action.action, elementId);
        if (step !== undefined) apply(step);
      }
    }
  }
  return { problems, views };
}

/** The highlights beside the element's own, which a new highlight of it replaces. */
function othersShowing(highlights: HighlightModel, atMs: number, elementId: string): readonly string[] {
  return highlightsAt(highlights, atMs).filter((id) => id !== elementId);
}
