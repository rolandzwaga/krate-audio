// The pure half of the engine's presentation work (specs/krate-demo-phase12/plan.md sections 3.12 and 3.13; FR-041,
// FR-046, FR-048, FR-069): the state the plugin reported, what an action must have left, and the requests that restore a
// captured state. It calls no host and reads no clock. Signatures frozen by tasks.md T003.

import type {
  PresentationElementState, PresentationEvent, PresentationStateDocument, StateChange, StateChangeRequest,
} from '../host/presentation-types.ts';
import type { PresentationIndex } from '../validator/presentation-state.ts';
import type { LiveAction } from './compile.ts';

/** The properties whose change without an operation is unexpected (FR-069); `visible` and `available` only follow. */
const PROPERTIES = ['selected', 'open', 'expanded', 'highlighted', 'tooltipVisible', 'scrollFraction'] as const;
type Property = typeof PROPERTIES[number];

/** What a change that an operation caused can be about. */
const COMPARED = [...PROPERTIES, 'visible', 'available'] as const;

type State = PresentationElementState | undefined;

/** A property that is not reported counts as not set. */
function differs(a: State, b: State, property: Property | 'visible' | 'available'): boolean {
  switch (property) {
    case 'highlighted':
      return a?.highlighted?.style !== b?.highlighted?.style || a?.highlighted?.persistent !== b?.highlighted?.persistent;
    case 'scrollFraction':
      return (a?.scrollFraction?.vertical ?? 0) !== (b?.scrollFraction?.vertical ?? 0)
        || (a?.scrollFraction?.horizontal ?? 0) !== (b?.scrollFraction?.horizontal ?? 0);
    default:
      return (a?.[property] ?? false) !== (b?.[property] ?? false);
  }
}

/** Whether a change from `before` to `after` can be seen (FR-046). */
const shows = (before: State, after: State): boolean => before?.visible === true || after?.visible === true;

/**
 * True when all that changed is that the element's highlight went, while a panel or section above it is collapsed or an
 * open panel that shows covers it: the highlight could not be seen, so no pixel moves (specs/krate-demo-phase13/spec.md
 * FR-063, specs/krate-demo-phase18/spec.md FR-014). `states`: from before the change.
 */
function onlyHiddenHighlightRemoved(
  index: PresentationIndex, states: ReadonlyMap<string, PresentationElementState>, elementId: string,
  before: State, after: State,
): boolean {
  if (before?.highlighted === undefined || after === undefined || after.highlighted !== undefined) return false;
  if (COMPARED.some((p) => p !== 'highlighted' && differs(before, after, p))) return false;
  return index.ancestors(elementId).some((id) => states.get(id)?.expanded === false)
    || index.coveringPanels(elementId).some((id) => {
      const panel = states.get(id);
      return panel?.expanded === true && panel.visible;
    });
}

const statesOf = (doc: PresentationStateDocument): Map<string, PresentationElementState> =>
  new Map(Object.entries(doc.state.elements));

/** What the plugin reported, kept current by events between queries. */
export class PresentationTracker {
  readonly #index: PresentationIndex;
  #states: Map<string, PresentationElementState>;
  #needsResync = false;
  readonly #visibleOperations = new Set<number>();
  readonly #expiries = new Map<string, number>();
  #unexpected = new Map<string, { readonly properties: Set<Property>; count: number; readonly firstMs: number; lastMs: number }>();

  /** The states carry their own `visible`; the index tells what an element is in. */
  constructor(index: PresentationIndex, state: PresentationStateDocument) {
    this.#index = index;
    this.#states = statesOf(state);
  }

  /**
   * `dropped`: the notification's count of events that never arrived. Above 0 it sets `needsResync`. The host drops the
   * newest events, so the ones that came with the count are from before the gap. Until `resync` no later event is judged
   * unexpected: the state to compare it with is not known.
   */
  onEvents(events: readonly PresentationEvent[], at: { readonly ms: number }, dropped = 0): void {
    for (const event of events) {
      switch (event.type) {
        case 'presentation_state_changed':
        case 'selected_tab_changed':
        case 'element_visibility_changed': {
          const { elementId, state, operationId } = event;
          const before = this.#states.get(elementId);
          if (operationId === undefined) this.#judge(elementId, before, state, at.ms);
          else if (shows(before, state) && !onlyHiddenHighlightRemoved(this.#index, this.#states, elementId, before, state)) {
            this.#visibleOperations.add(operationId);
          }
          this.#states.set(elementId, state);
          break;
        }
        case 'action_completed':
        case 'action_failed':
        case 'schema_changed':
          break;
      }
    }
    if (dropped > 0) this.#needsResync = true;
  }

  get needsResync(): boolean {
    return this.#needsResync;
  }

  /** Takes a full state after dropped events. `running`: the operations that are not settled yet. */
  resync(state: PresentationStateDocument, running: readonly number[]): void {
    const before = this.#states;
    this.#states = statesOf(state);
    this.#needsResync = false;
    const changedVisibly = [...new Set([...before.keys(), ...this.#states.keys()])].some((id) => {
      const [was, is] = [before.get(id), this.#states.get(id)];
      return shows(was, is) && COMPARED.some((p) => differs(was, is, p))
        && !onlyHiddenHighlightRemoved(this.#index, before, id, was, is);
    });
    if (changedVisibly) for (const operationId of running) this.#visibleOperations.add(operationId);
  }

  /**
   * True when an event of the operation was about an element visible before or after it (FR-046), other than the removal of
   * a highlight in a collapsed panel or under an open one (specs/krate-demo-phase13/spec.md FR-063,
   * specs/krate-demo-phase18/spec.md FR-014).
   */
  changedVisibly(operationId: number): boolean {
    return this.#visibleOperations.has(operationId);
  }

  /** The changes no operation caused, one entry per element since the last call (FR-069). */
  takeUnexpected(): readonly { readonly elementId: string; readonly properties: readonly string[]; readonly count: number;
    readonly firstMs: number; readonly lastMs: number }[] {
    const taken = [...this.#unexpected].map(([elementId, u]) =>
      ({ elementId, properties: PROPERTIES.filter((p) => u.properties.has(p)), count: u.count, firstMs: u.firstMs, lastMs: u.lastMs }));
    this.#unexpected = new Map();
    return taken;
  }

  /** The highlight of `elementId` may end by itself from `notBeforeMs` on. */
  expectExpiry(elementId: string, notBeforeMs: number): void {
    this.#expiries.set(elementId, notBeforeMs);
  }

  /** Notes what an event without an operation changed. */
  #judge(elementId: string, before: State, after: PresentationElementState, ms: number): void {
    if (this.#needsResync) return;
    const expired = before?.highlighted?.persistent === false && after.highlighted === undefined
      && ms >= (this.#expiries.get(elementId) ?? Infinity);
    const properties = PROPERTIES.filter((p) => differs(before, after, p) && !(p === 'highlighted' && expired));
    if (properties.length === 0) return;
    const known = this.#unexpected.get(elementId);
    if (known === undefined) {
      this.#unexpected.set(elementId, { properties: new Set(properties), count: 1, firstMs: ms, lastMs: ms });
      return;
    }
    for (const p of properties) known.properties.add(p);
    known.count += 1;
    known.lastMs = ms;
  }
}

/** One value the state must show. */
interface Expectation {
  readonly elementId: string;
  readonly property: Exclude<Property, 'scrollFraction'> | 'visible';
  readonly value: boolean;
}

/** The disagreements one text names; a reset can leave thousands. */
const MAX_NAMED = 3;

/** What the state shows otherwise than `e`, or null. What a hidden element need not report counts as not set. */
function disagreement(
  states: ReadonlyMap<string, PresentationElementState>, { elementId, property, value }: Expectation,
): string | null {
  const element = states.get(elementId);
  if (element === undefined) return `${elementId}: not in the state`;
  let actual: boolean | undefined;
  if (property === 'highlighted') actual = element.highlighted !== undefined;
  else if (property === 'open' || property === 'tooltipVisible') actual = element[property] ?? false;
  else actual = element[property];
  if (actual === value) return null;
  return `${elementId}: ${property} is ${actual === undefined ? 'not reported' : String(actual)}, expected ${String(value)}`;
}

/** The default state: no highlight, popup or tooltip, the default tabs and panels (FR-036 step 8). */
function defaultsOf(index: PresentationIndex): readonly Expectation[] {
  return [...index.byId.values()].flatMap(({ id: elementId, type }) => {
    const expected: Expectation[] = [{ elementId, property: 'highlighted', value: false }];
    if (type === 'tab') expected.push({ elementId, property: 'selected', value: index.defaultTabs.has(elementId) });
    if (type === 'popup') expected.push({ elementId, property: 'open', value: false });
    if (type === 'tooltip') expected.push({ elementId, property: 'tooltipVisible', value: false });
    const expanded = index.defaultExpanded.get(elementId);
    if (expanded !== undefined) expected.push({ elementId, property: 'expanded', value: expanded });
    return expected;
  });
}

/** The table of FR-041; empty for `load_preset` and the concurrent actions, which no state query follows. */
function expectationsOf(index: PresentationIndex, a: LiveAction): readonly Expectation[] {
  const missing = (what: string): Error => new Error(`expectedState invariant: the ${a.type} at ${a.path} has no ${what}`);
  if (a.type === 'load_preset') return [];
  if (a.type === 'select_page') {
    if (a.pageTabs === undefined) throw missing('pageTabs');
    return a.pageTabs.map((elementId) => ({ elementId, property: 'selected', value: true }));
  }
  if (a.presentation === undefined) throw missing('presentation');
  const { action, elementId } = a.presentation;
  const on = (property: Expectation['property'], value: boolean): readonly Expectation[] => {
    if (elementId === undefined) throw missing('elementId');
    return [{ elementId, property, value }];
  };
  // `open` and `close` of a panel are its `expand` and `collapse` (presentation-api.md, "Element types").
  const openProperty = elementId !== undefined && index.byId.get(elementId)?.type === 'popup' ? 'open' : 'expanded';
  switch (action) {
    case 'select': return on('selected', true);
    case 'open': return on(openProperty, true);
    case 'close': return on(openProperty, false);
    case 'expand': return on('expanded', true);
    case 'collapse': return on('expanded', false);
    case 'show_tooltip': return on('tooltipVisible', true);
    case 'hide_tooltip': return on('tooltipVisible', false);
    case 'scroll_to': return on('visible', true);
    case 'reset_presentation_state': return defaultsOf(index);
    case 'highlight': case 'clear_highlight': case 'clear_all_highlights': return [];
  }
}

/** Judges the state after action `a`: null when it agrees, else what does not. */
export function expectedState(index: PresentationIndex, a: LiveAction): (s: PresentationStateDocument) => string | null {
  const expectations = expectationsOf(index, a);
  return (s) => {
    const states = statesOf(s);
    // One element that is not in the state fails each of its expectations with the same text.
    const texts = [...new Set(expectations.map((e) => disagreement(states, e)).filter((text) => text !== null))];
    if (texts.length === 0) return null;
    const more = texts.length - MAX_NAMED;
    return [...texts.slice(0, MAX_NAMED), ...(more > 0 ? [`and ${String(more)} more`] : [])].join('; ');
  };
}

/** The most changes of one request (contracts/presentation/set-presentation-state.schema.json). */
const MAX_CHANGES = 64;

/**
 * The requests that bring back `captured` after a reset, at most 64 changes each, its selected tabs last. They do not
 * rely on the state they start from: a tab is selected before what it shows, also when it may be selected already, which
 * the contract makes a success without a change.
 */
export function restoreRequests(index: PresentationIndex, captured: PresentationStateDocument): readonly StateChangeRequest[] {
  const states = statesOf(captured);
  const changes: StateChange[] = [];
  /** The tab these changes have selected in each group, by the group's parent. */
  const selectedIn = new Map<string | undefined, string>();
  const groupOf = (tab: string): string | undefined => index.byId.get(tab)?.parent;
  const select = (tab: string): void => {
    changes.push({ elementId: tab, property: 'selected', value: true });
    selectedIn.set(groupOf(tab), tab);
  };
  /** Outermost first. */
  const tabsAbove = (id: string): readonly string[] =>
    index.ancestors(id).filter((ancestor) => index.byId.get(ancestor)?.type === 'tab').toReversed();
  const show = (id: string): void => {
    for (const tab of tabsAbove(id)) if (selectedIn.get(groupOf(tab)) !== tab) select(tab);
  };

  for (const id of index.defaultExpanded.keys()) {
    const value = states.get(id)?.expanded;
    if (value === undefined) continue;
    show(id);
    changes.push({ elementId: id, property: 'expanded', value });
  }
  // The deepest first: showing a nested tab moves only the selections above it, and those follow.
  const selected = [...index.byId.keys()].filter((id) => states.get(id)?.selected === true)
    .sort((a, b) => tabsAbove(b).length - tabsAbove(a).length);
  for (const tab of selected) {
    show(tab);
    select(tab);
  }

  const { schemaRevision, schemaGeneration } = captured;
  return Array.from({ length: Math.ceil(changes.length / MAX_CHANGES) }, (_, i) =>
    ({ changes: changes.slice(i * MAX_CHANGES, (i + 1) * MAX_CHANGES), schemaRevision, schemaGeneration }));
}
