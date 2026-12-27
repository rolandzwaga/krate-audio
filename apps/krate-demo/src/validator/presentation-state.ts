// What a presentation schema says about its elements, and a model of what the editor shows after each step
// (specs/krate-demo-phase12/plan.md section 3.8; FR-024, FR-025, FR-068; the covering relation:
// specs/krate-demo-phase18/plan.md section 3.4). Pure; the rules, the compiler, the tables, the pack and the engine read
// it. It imports types only.

import type { ValidationContext } from './gate.ts';
import type { Limits } from './limits.ts';
import type { AcceptedPresentationSchema } from './presentation-intake.ts';

/** An element of an accepted schema. src/host/presentation-types.ts exports the wire's type of the same name. */
type PresentationElement = AcceptedPresentationSchema['elements'][number];

/** An entry of the snapshot's covering relation: `CoveredElements` of src/metadata/types.ts. */
type CoveredElements = NonNullable<ValidationContext['snapshot']['authoring']['coveredElements']>[number];

/** `LIMITS.settleMs`; its literal type stops the build when the two differ. */
const SETTLE_MS: Limits['settleMs'] = 300;

/** The actions that change an expansion; on a panel `open` and `close` are synonyms (presentation-api.md). */
export const EXPANSION_ACTIONS: ReadonlySet<string> = new Set(['expand', 'collapse', 'open', 'close']);

export interface PresentationIndex {
  readonly byId: ReadonlyMap<string, PresentationElement>;
  /** Nearest first. */
  ancestors(id: string): readonly string[];
  /** The tabs with the same parent, `id` included. */
  tabGroup(id: string): readonly string[];
  readonly defaultTabs: ReadonlySet<string>;
  /**
   * Every panel and section that declares an expansion or offers to change it; an absent default is false. One that does
   * neither cannot collapse: it hides nothing and its state reports no expansion.
   */
  readonly defaultExpanded: ReadonlyMap<string, boolean>;
  /** The page's tab with its ancestor tabs, outermost first; undefined when no tab shows the page (DS7). */
  pageTabs(pageId: string): readonly string[] | undefined;
  /** The panels that cover `id` or an element it is in, whatever the view; [] for an unknown identifier. */
  coveringPanels(id: string): readonly string[];
}

/** The selected tabs, and whether each panel and section that can collapse is expanded. */
export interface ViewModel { readonly selected: ReadonlySet<string>; readonly expanded: ReadonlyMap<string, boolean> }

export type ViewStep =
  | { readonly kind: 'select_page'; readonly tabs: readonly string[] }
  | { readonly kind: 'select'; readonly tab: string }
  | { readonly kind: 'expanded'; readonly elementId: string; readonly value: boolean }
  | { readonly kind: 'reset' };

/** The highlights by element; `durationMs` null: until it is removed. */
export type HighlightModel = ReadonlyMap<string, { readonly startMs: number; readonly durationMs: number | null }>;

export function indexSchema(schema: AcceptedPresentationSchema, coveredElements: readonly CoveredElements[] = []): PresentationIndex {
  const byId = new Map(schema.elements.map((e) => [e.id, e]));
  const tabs = schema.elements.filter((e) => e.type === 'tab');

  // Ends at a repeated ID too: a live schema has not been through the snapshot's cycle check (FR-019).
  const ancestors = (id: string): readonly string[] => {
    const chain: string[] = [];
    let parent = byId.get(id)?.parent;
    while (parent !== undefined && parent !== id && byId.has(parent) && !chain.includes(parent)) {
      chain.push(parent);
      parent = byId.get(parent)?.parent;
    }
    return chain;
  };

  return {
    byId,
    ancestors,
    tabGroup: (id) => {
      const parent = byId.get(id)?.parent;
      return tabs.filter((t) => t.parent === parent).map((t) => t.id);
    },
    defaultTabs: new Set(tabs.filter((t) => t.default?.selected === true).map((t) => t.id)),
    defaultExpanded: new Map(schema.elements
      .filter((e) => (e.type === 'panel' || e.type === 'section')
        && (e.default?.expanded !== undefined || e.actions.some((action) => EXPANSION_ACTIONS.has(action))))
      .map((e) => [e.id, e.default?.expanded === true])),
    pageTabs: (pageId) => {
      const page = byId.get(pageId);
      if (page?.type !== 'tab' || !page.actions.includes('select')) return undefined;
      return [pageId, ...ancestors(pageId).filter((id) => byId.get(id)?.type === 'tab')].reverse();
    },
    coveringPanels: (id) => {
      if (!byId.has(id)) return [];
      const chain = [id, ...ancestors(id)];
      return coveredElements
        .filter((entry) => byId.has(entry.panelId) && entry.elementIds.some((covered) => chain.includes(covered)))
        .map((entry) => entry.panelId);
    },
  };
}

export function defaultView(index: PresentationIndex): ViewModel {
  return { selected: index.defaultTabs, expanded: index.defaultExpanded };
}

export function applyToView(index: PresentationIndex, view: ViewModel, step: ViewStep): ViewModel {
  switch (step.kind) {
    case 'select_page': return { ...view, selected: withSelected(index, view.selected, step.tabs) };
    case 'select': return { ...view, selected: withSelected(index, view.selected, [step.tab]) };
    case 'expanded': return { ...view, expanded: new Map(view.expanded).set(step.elementId, step.value) };
    case 'reset': return defaultView(index);
  }
}

/** `selected` after each of `tabs` has replaced the selected tab of its group. */
function withSelected(index: PresentationIndex, selected: ReadonlySet<string>, tabs: readonly string[]): ReadonlySet<string> {
  const next = new Set(selected);
  for (const tab of tabs) {
    for (const other of index.tabGroup(tab)) next.delete(other);
    next.add(tab);
  }
  return next;
}

/** The outermost ancestor that hides the element: a tab to select or a panel to expand; undefined when none does. */
function hiddenBy(index: PresentationIndex, view: ViewModel, id: string):
  { readonly need: 'select_tab' | 'expand_panel'; readonly elementId: string } | undefined {
  for (const elementId of index.ancestors(id).toReversed()) {
    if (index.byId.get(elementId)?.type === 'tab' && !view.selected.has(elementId)) return { need: 'select_tab', elementId };
    if (view.expanded.get(elementId) === false) return { need: 'expand_panel', elementId };
  }
  return undefined;
}

/**
 * The panel that is expanded, shows, and covers the element or something it is in; undefined when none does. Whether the
 * panel shows is a matter of its ancestors only, so panels that cover each other cannot make this recurse.
 */
export function coveredBy(index: PresentationIndex, view: ViewModel, id: string): string | undefined {
  return index.coveringPanels(id)
    .find((panel) => view.expanded.get(panel) === true && hiddenBy(index, view, panel) === undefined);
}

/**
 * Whether the element shows; when not, `elementId` is the tab to select or the panel to expand first, the outermost, and
 * when no ancestor hides it, the open panel that covers it and has to be collapsed.
 */
export function visibleIn(index: PresentationIndex, view: ViewModel, id: string):
  | { readonly ok: true }
  | { readonly ok: false; readonly need: 'select_tab' | 'expand_panel' | 'collapse_panel'; readonly elementId: string } {
  const hidden = hiddenBy(index, view, id);
  if (hidden !== undefined) return { ok: false, ...hidden };
  const panel = coveredBy(index, view, id);
  return panel === undefined ? { ok: true } : { ok: false, need: 'collapse_panel', elementId: panel };
}

/**
 * The elements highlighted at `atMs`, in order of start (FR-068). A timed highlight counts until `settleMs` past its
 * end: its time starts when the plugin draws it, which may be that much after its cursor time.
 */
export function highlightsAt(model: HighlightModel, atMs: number): readonly string[] {
  return [...model]
    .filter(([, h]) => h.durationMs === null || atMs <= h.startMs + h.durationMs + SETTLE_MS)
    .sort(([, a], [, b]) => a.startMs - b.startMs)
    .map(([id]) => id);
}
