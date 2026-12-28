// SC-015, SC-033, SC-036 (the pure part): what an action must have left (FR-041), which operations changed something that
// shows (FR-046), and which changes no operation caused (FR-069). specs/krate-demo-phase12/plan.md section 3.12;
// tasks.md T036. A hidden highlight that goes: specs/krate-demo-phase13/spec.md FR-063, SC-041; a covered one:
// specs/krate-demo-phase18/spec.md FR-014, SC-007.

import { describe, expect, it } from 'vitest';

import type { LiveAction } from '../../src/engine/compile.ts';
import { expectedState, PresentationTracker } from '../../src/engine/presentation-tracker.ts';
import type {
  PresentationElementState, PresentationEvent, PresentationStateDocument,
} from '../../src/host/presentation-types.ts';
import type { AcceptedPresentationSchema } from '../../src/validator/presentation-intake.ts';
import { indexSchema } from '../../src/validator/presentation-state.ts';
import type { PresentationIndex } from '../../src/validator/presentation-state.ts';

// Two pages; the mod page has two nested tabs and a panel, the main page a panel with a tab and a control below that tab.
const SCHEMA: AcceptedPresentationSchema = {
  apiVersion: { major: 1, minor: 0 }, pluginId: 'test.plugin', schemaRevision: 3, schemaGeneration: 1,
  elements: [
    { id: 'page.main', type: 'tab', label: 'Main', actions: ['select'], default: { selected: true } },
    { id: 'page.mod', type: 'tab', label: 'Mod', actions: ['select'] },
    { id: 'mod.lfo', type: 'tab', label: 'LFO', parent: 'page.mod', actions: ['select'], default: { selected: true } },
    { id: 'mod.shape', type: 'tab', label: 'Shape', parent: 'page.mod', actions: ['select'] },
    { id: 'mod.panel', type: 'panel', label: 'More', parent: 'page.mod', actions: ['expand', 'collapse'] },
    { id: 'main.panel', type: 'panel', label: 'Voice', parent: 'page.main', actions: ['open', 'close'],
      default: { expanded: true } },
    { id: 'voice.tab', type: 'tab', label: 'Glide', parent: 'main.panel', actions: ['select', 'highlight', 'clear_highlight'],
      default: { selected: true } },
    { id: 'voice.time', type: 'control', label: 'Time', parent: 'voice.tab', actions: ['highlight', 'clear_highlight'] },
    { id: 'main.popup', type: 'popup', label: 'Wave', parent: 'page.main', actions: ['open', 'close'] },
    { id: 'main.cutoff', type: 'control', label: 'Cutoff', parent: 'page.main', actions: ['highlight', 'clear_highlight'] },
    { id: 'main.tip', type: 'tooltip', label: 'Help', parent: 'main.cutoff', actions: ['show_tooltip', 'hide_tooltip'] },
    { id: 'main.list', type: 'scroll_container', label: 'List', parent: 'page.main', actions: [] },
    { id: 'main.row', type: 'region', label: 'Row', parent: 'main.list', actions: ['scroll_to'] },
  ],
  actionTypes: ['select'], capabilities: ['tab_selection'], highlightStyles: ['demo_focus'],
};
const INDEX = indexSchema(SCHEMA);

type States = Readonly<Record<string, PresentationElementState>>;

const SHOWS = { visible: true, available: true };
const HIDDEN = { visible: false, available: false };
const TIMED = { style: 'demo_focus', persistent: false };
const PERSISTENT = { style: 'demo_focus', persistent: true };

const DEFAULTS: States = {
  'page.main': { ...SHOWS, selected: true },
  'page.mod': { ...SHOWS, selected: false },
  'mod.lfo': { ...HIDDEN, selected: true },
  'mod.shape': { ...HIDDEN, selected: false },
  'mod.panel': { ...HIDDEN, expanded: false },
  'main.panel': { ...SHOWS, expanded: true },
  'voice.tab': { ...SHOWS, selected: true },
  'voice.time': SHOWS,
  'main.popup': { ...SHOWS, open: false },
  'main.cutoff': SHOWS,
  'main.tip': { ...SHOWS, tooltipVisible: false },
  'main.list': { ...SHOWS, scrollFraction: { vertical: 0, horizontal: 0 } },
  'main.row': SHOWS,
};

/** The default state; each member of `changes` replaces that element's state. */
function stateWith(changes: States = {}): PresentationStateDocument {
  return {
    apiVersion: { major: 1, minor: 0 }, schemaRevision: 3, schemaGeneration: 1,
    state: { elements: { ...DEFAULTS, ...changes } },
  };
}

function changed(
  elementId: string, state: PresentationElementState, operationId?: number,
  type: 'presentation_state_changed' | 'selected_tab_changed' = 'presentation_state_changed',
): PresentationEvent {
  return { type, sequence: 1, elementId, state, ...(operationId === undefined ? {} : { operationId }) };
}

const ended = (operationId: number): PresentationEvent =>
  ({ type: 'action_completed', sequence: 1, operationId, status: 'completed' });

const tracker = (state = stateWith()): PresentationTracker => new PresentationTracker(INDEX, state);

describe('expectedState', () => {
  const live = (more: Partial<LiveAction>): LiveAction =>
    ({ path: '/segments/0/actions/0', type: 'presentation', atMs: 0, sample: 0, timingClass: 'must_complete', ...more });
  const act = (action: NonNullable<LiveAction['presentation']>['action'], elementId?: string): LiveAction =>
    live({ presentation: { action, ...(elementId === undefined ? {} : { elementId }) } });
  const selectShape = live({ type: 'select_page', pageId: 'mod.shape', pageTabs: ['page.mod', 'mod.shape'] });

  it.each<[string, LiveAction, States, States, string]>([
    ['select', act('select', 'page.mod'), { 'page.mod': { ...SHOWS, selected: true } }, {},
      'page.mod: selected is false, expected true'],
    ['select_page', selectShape,
      { 'page.mod': { ...SHOWS, selected: true }, 'mod.shape': { ...SHOWS, selected: true } },
      { 'mod.shape': { ...HIDDEN, selected: true } }, 'page.mod: selected is false, expected true'],
    ['open a popup', act('open', 'main.popup'), { 'main.popup': { ...SHOWS, open: true } }, {},
      'main.popup: open is false, expected true'],
    ['close a popup', act('close', 'main.popup'), {}, { 'main.popup': { ...SHOWS, open: true } },
      'main.popup: open is true, expected false'],
    ['open a panel', act('open', 'main.panel'), {}, { 'main.panel': { ...SHOWS, expanded: false } },
      'main.panel: expanded is false, expected true'],
    ['close a panel', act('close', 'main.panel'), { 'main.panel': { ...SHOWS, expanded: false } }, {},
      'main.panel: expanded is true, expected false'],
    ['expand', act('expand', 'mod.panel'), { 'mod.panel': { ...SHOWS, expanded: true } }, {},
      'mod.panel: expanded is false, expected true'],
    ['collapse', act('collapse', 'main.panel'), { 'main.panel': { ...SHOWS, expanded: false } }, {},
      'main.panel: expanded is true, expected false'],
    ['show_tooltip', act('show_tooltip', 'main.tip'), { 'main.tip': { ...SHOWS, tooltipVisible: true } }, {},
      'main.tip: tooltipVisible is false, expected true'],
    ['hide_tooltip', act('hide_tooltip', 'main.tip'), {}, { 'main.tip': { ...SHOWS, tooltipVisible: true } },
      'main.tip: tooltipVisible is true, expected false'],
    ['scroll_to', act('scroll_to', 'main.row'), {}, { 'main.row': HIDDEN }, 'main.row: visible is false, expected true'],
    ['reset', act('reset_presentation_state'), {}, { 'main.popup': { ...SHOWS, open: true } },
      'main.popup: open is true, expected false'],
  ])('%s', (_, action, agreeing, disagreeing, text) => {
    const check = expectedState(INDEX, action);
    expect(check(stateWith(agreeing))).toBeNull();
    expect(check(stateWith(disagreeing))).toBe(text);
  });

  it('select_page names every tab that is not selected', () => {
    expect(expectedState(INDEX, selectShape)(stateWith())).toBe(
      'page.mod: selected is false, expected true; mod.shape: selected is false, expected true');
  });

  it('a tooltip that is not reported counts as hidden; an expansion that is not reported agrees with nothing', () => {
    expect(expectedState(INDEX, act('hide_tooltip', 'main.tip'))(stateWith({ 'main.tip': SHOWS }))).toBeNull();
    expect(expectedState(INDEX, act('collapse', 'main.panel'))(stateWith({ 'main.panel': SHOWS })))
      .toBe('main.panel: expanded is not reported, expected false');
  });

  it('an element that the state leaves out disagrees', () => {
    const empty: PresentationStateDocument = { ...stateWith(), state: { elements: {} } };
    expect(expectedState(INDEX, act('hide_tooltip', 'main.tip'))(empty)).toBe('main.tip: not in the state');
  });

  it.each<[string, States, string]>([
    ['another tab', { 'page.main': { ...SHOWS, selected: false }, 'page.mod': { ...SHOWS, selected: true } },
      'page.main: selected is false, expected true; page.mod: selected is true, expected false'],
    ['a hidden nested tab', { 'mod.lfo': { ...HIDDEN, selected: false }, 'mod.shape': { ...HIDDEN, selected: true } },
      'mod.lfo: selected is false, expected true; mod.shape: selected is true, expected false'],
    ['a panel that is expanded by default', { 'main.panel': { ...SHOWS, expanded: false } },
      'main.panel: expanded is false, expected true'],
    ['a panel without a default', { 'mod.panel': { ...HIDDEN, expanded: true } },
      'mod.panel: expanded is true, expected false'],
    ['a highlight', { 'main.cutoff': { ...SHOWS, highlighted: PERSISTENT } },
      'main.cutoff: highlighted is true, expected false'],
    ['a tooltip', { 'main.tip': { ...SHOWS, tooltipVisible: true } }, 'main.tip: tooltipVisible is true, expected false'],
  ])('reset compares with the defaults: %s', (_, changes, text) => {
    expect(expectedState(INDEX, act('reset_presentation_state'))(stateWith(changes))).toBe(text);
  });

  it('reset expects no expansion of a section that cannot collapse', () => {
    const elements = [...SCHEMA.elements, { id: 'main.section', type: 'section' as const, label: 'Mass', parent: 'page.main',
      actions: ['highlight' as const] }];
    const check = expectedState(indexSchema({ ...SCHEMA, elements }), act('reset_presentation_state'));
    expect(check(stateWith({ 'main.section': SHOWS }))).toBeNull();
  });

  it('names three disagreements and counts the rest', () => {
    const lit = { ...SHOWS, highlighted: PERSISTENT };
    const text = expectedState(INDEX, act('reset_presentation_state'))(stateWith({
      'main.popup': { ...SHOWS, open: true }, 'main.cutoff': lit, 'main.tip': lit, 'main.list': lit, 'main.row': lit,
    }));
    expect(text).toBe('main.popup: open is true, expected false; main.cutoff: highlighted is true, expected false; '
      + 'main.tip: highlighted is true, expected false; and 2 more');
  });

  it.each([
    ['highlight', act('highlight', 'main.cutoff')],
    ['clear_highlight', act('clear_highlight', 'main.cutoff')],
    ['clear_all_highlights', act('clear_all_highlights')],
    ['load_preset', live({ type: 'load_preset', presetId: 'p' })],
  ])('expects nothing of %s, which has no row in FR-041', (_, action) => {
    expect(expectedState(INDEX, action)(stateWith({ 'main.cutoff': { ...SHOWS, highlighted: TIMED } }))).toBeNull();
  });

  it('refuses an action without its target, which would agree with every state', () => {
    expect(() => expectedState(INDEX, live({ type: 'select_page', pageId: 'mod.shape' }))).toThrow('/segments/0/actions/0');
    expect(() => expectedState(INDEX, act('select'))).toThrow('/segments/0/actions/0');
  });
});

describe('changedVisibly', () => {
  it('is true for a change of an element that shows', () => {
    const t = tracker();
    t.onEvents([changed('main.cutoff', { ...SHOWS, highlighted: TIMED }, 7), ended(7)], { ms: 10 });
    expect(t.changedVisibly(7)).toBe(true);
    expect(t.changedVisibly(8)).toBe(false);
  });

  it.each([['appears', HIDDEN, SHOWS], ['disappears', SHOWS, HIDDEN]])('is true for an element that %s', (_, before, after) => {
    const t = tracker(stateWith({ 'main.row': before }));
    t.onEvents([changed('main.row', after, 7)], { ms: 10 });
    expect(t.changedVisibly(7)).toBe(true);
  });

  it('is false for a nested tab and a panel on a page that does not show', () => {
    const t = tracker(stateWith({
      'mod.lfo': { ...HIDDEN, selected: false }, 'mod.shape': { ...HIDDEN, selected: true },
      'mod.panel': { ...HIDDEN, expanded: true },
    }));
    t.onEvents([
      changed('mod.shape', { ...HIDDEN, selected: false }, 7),
      changed('mod.lfo', { ...HIDDEN, selected: true }, 7),
      changed('mod.lfo', { ...HIDDEN, selected: true }, 7, 'selected_tab_changed'),
      ended(7),
    ], { ms: 10 });
    t.onEvents([changed('mod.panel', { ...HIDDEN, expanded: false }, 8), ended(8)], { ms: 20 });
    expect(t.changedVisibly(7)).toBe(false);
    expect(t.changedVisibly(8)).toBe(false);
  });

  it('is true when one of several changes shows', () => {
    const t = tracker(stateWith({ 'main.popup': { ...SHOWS, open: true }, 'mod.lfo': { ...HIDDEN, selected: false } }));
    t.onEvents([changed('main.popup', { ...SHOWS, open: false }, 7), changed('mod.lfo', { ...HIDDEN, selected: true }, 7)],
      { ms: 10 });
    expect(t.changedVisibly(7)).toBe(true);
  });

  it('takes `visible` before the change from the events since the first state', () => {
    const t = tracker();
    t.onEvents([changed('main.panel', { ...HIDDEN, expanded: true }, 6)], { ms: 10 });
    t.onEvents([changed('main.panel', { ...HIDDEN, expanded: false }, 7)], { ms: 20 });
    expect(t.changedVisibly(6)).toBe(true);
    expect(t.changedVisibly(7)).toBe(false);
  });

  it('is false for an operation that only ended', () => {
    const t = tracker();
    t.onEvents([ended(7)], { ms: 10 });
    expect(t.changedVisibly(7)).toBe(false);
  });
});

const COLLAPSED = { ...SHOWS, expanded: false };
const EXPANDED = { ...SHOWS, expanded: true };
const lit = (state: PresentationElementState): PresentationElementState => ({ ...state, highlighted: PERSISTENT });

/** Whether operation 7 changed something visible: once told by its events, once by a full state after a drop. */
const judging = (index: PresentationIndex) => ({
  byEvents: (before: States, ...events: readonly (readonly [string, PresentationElementState])[]): boolean => {
    const t = new PresentationTracker(index, stateWith(before));
    t.onEvents([...events.map(([id, state]) => changed(id, state, 7)), ended(7)], { ms: 10 });
    return t.changedVisibly(7);
  },
  byResync: (before: States, after: States): boolean => {
    const t = new PresentationTracker(index, stateWith(before));
    t.onEvents([], { ms: 10 }, 1);
    t.resync(stateWith(after), [7]);
    return t.changedVisibly(7);
  },
});

// An element in a collapsed panel stays `visible` in the state; only its views are not drawn.
describe('a highlight that goes in a collapsed panel', () => {
  const TAB = { ...SHOWS, selected: true };
  const { byEvents, byResync } = judging(INDEX);

  it.each<[string, string, PresentationElementState]>([
    ['directly in the panel', 'voice.tab', TAB], ['two levels below the panel', 'voice.time', SHOWS],
  ])('is no visible change: %s, by an event', (_, id, state) => {
    expect(byEvents({ 'main.panel': COLLAPSED, [id]: lit(state) }, [id, state])).toBe(false);
  });

  it.each<[string, string, PresentationElementState]>([
    ['directly in the panel', 'voice.tab', TAB], ['two levels below the panel', 'voice.time', SHOWS],
  ])('is no visible change: %s, by a resync', (_, id, state) => {
    expect(byResync({ 'main.panel': COLLAPSED, [id]: lit(state) }, { 'main.panel': COLLAPSED, [id]: state })).toBe(false);
  });

  it.each<[string, States, string, PresentationElementState]>([
    ['the panel is expanded', { 'main.panel': EXPANDED, 'voice.time': lit(SHOWS) }, 'voice.time', SHOWS],
    ['the highlight is the panel\'s own', { 'main.panel': lit(COLLAPSED) }, 'main.panel', COLLAPSED],
    ['the element is outside any panel', { 'main.panel': COLLAPSED, 'main.cutoff': lit(SHOWS) }, 'main.cutoff', SHOWS],
    ['the highlight is added', { 'main.panel': COLLAPSED }, 'voice.time', lit(SHOWS)],
    ['the element also changes its selection', { 'main.panel': COLLAPSED, 'voice.tab': lit(TAB) }, 'voice.tab',
      { ...SHOWS, selected: false }],
  ])('still counts when %s', (_, before, id, after) => {
    expect(byEvents(before, [id, after])).toBe(true);
    expect(byResync(before, { ...before, [id]: after })).toBe(true);
  });

  it.each<[string, string, PresentationElementState, PresentationElementState]>([
    ['open', 'main.popup', { ...SHOWS, open: true }, { ...SHOWS, open: false }],
    ['selected', 'page.mod', { ...SHOWS, selected: false }, { ...SHOWS, selected: true }],
  ])('still counts when the operation also changes `%s` of another element', (_, id, was, is) => {
    const before = { 'main.panel': COLLAPSED, 'voice.time': lit(SHOWS), [id]: was };
    expect(byEvents(before, ['voice.time', SHOWS], [id, is])).toBe(true);
    expect(byEvents(before, [id, is], ['voice.time', SHOWS])).toBe(true);
    expect(byResync(before, { 'main.panel': COLLAPSED, [id]: is })).toBe(true);
  });

  it('still counts when a reset removes it in the expanded panel and then collapses the panel', () => {
    const before = { 'main.panel': EXPANDED, 'voice.time': lit(SHOWS) };
    expect(byEvents(before, ['voice.time', SHOWS], ['main.panel', COLLAPSED])).toBe(true);
    expect(byResync(before, { 'main.panel': COLLAPSED })).toBe(true);
  });
});

// A covered element stays `visible` in the state too: the open panel is drawn over it.
describe('a highlight that goes on an element that an open panel covers', () => {
  const { byEvents, byResync } = judging(indexSchema(SCHEMA, [{ panelId: 'main.panel', elementIds: ['main.list'] }]));
  const HIDDEN_BY_PANEL = [['the covered element', 'main.list'], ['an element inside it', 'main.row']] as const;

  it.each(HIDDEN_BY_PANEL)('is no visible change: %s, by an event', (_, id) => {
    expect(byEvents({ 'main.panel': EXPANDED, [id]: lit(SHOWS) }, [id, SHOWS])).toBe(false);
  });

  it.each(HIDDEN_BY_PANEL)('is no visible change: %s, by a resync', (_, id) => {
    expect(byResync({ 'main.panel': EXPANDED, [id]: lit(SHOWS) }, { 'main.panel': EXPANDED, [id]: SHOWS })).toBe(false);
  });

  it.each<[string, States, string, PresentationElementState]>([
    ['the panel is collapsed', { 'main.panel': COLLAPSED, 'main.list': lit(SHOWS) }, 'main.list', SHOWS],
    ['the expanded panel does not show', { 'main.panel': { ...HIDDEN, expanded: true }, 'main.list': lit(SHOWS) },
      'main.list', SHOWS],
    ['the panel does not cover the element', { 'main.panel': EXPANDED, 'main.cutoff': lit(SHOWS) }, 'main.cutoff', SHOWS],
    ['the highlight is the covering panel\'s own', { 'main.panel': lit(EXPANDED) }, 'main.panel', EXPANDED],
    ['the highlight is added', { 'main.panel': EXPANDED }, 'main.row', lit(SHOWS)],
  ])('still counts when %s', (_, before, id, after) => {
    expect(byEvents(before, [id, after])).toBe(true);
    expect(byResync(before, { ...before, [id]: after })).toBe(true);
  });

  it('still counts when the operation also removes a highlight that shows', () => {
    const before = { 'main.panel': EXPANDED, 'main.row': lit(SHOWS), 'main.cutoff': lit(SHOWS) };
    expect(byEvents(before, ['main.cutoff', SHOWS], ['main.row', SHOWS])).toBe(true);
    expect(byEvents(before, ['main.row', SHOWS], ['main.cutoff', SHOWS])).toBe(true);
    expect(byResync(before, { 'main.panel': EXPANDED })).toBe(true);
  });

  it('still counts when a reset also collapses the covering panel', () => {
    const before = { 'main.panel': EXPANDED, 'main.row': lit(SHOWS) };
    expect(byEvents(before, ['main.row', SHOWS], ['main.panel', COLLAPSED])).toBe(true);
    expect(byEvents(before, ['main.panel', COLLAPSED], ['main.row', SHOWS])).toBe(true);
    expect(byResync(before, { 'main.panel': COLLAPSED })).toBe(true);
  });
});

describe('takeUnexpected', () => {
  it('gives one entry per element with its properties, the count and both times', () => {
    const t = tracker();
    const scrolled = { ...SHOWS, scrollFraction: { vertical: 0.2, horizontal: 0 } };
    t.onEvents([changed('main.list', { ...SHOWS, scrollFraction: { vertical: 0.1, horizontal: 0 } })], { ms: 100 });
    t.onEvents([changed('main.list', scrolled), changed('main.popup', { ...SHOWS, open: true })], { ms: 150 });
    t.onEvents([changed('main.list', { ...scrolled, highlighted: PERSISTENT })], { ms: 200 });
    expect(t.takeUnexpected()).toEqual([
      { elementId: 'main.list', properties: ['highlighted', 'scrollFraction'], count: 3, firstMs: 100, lastMs: 200 },
      { elementId: 'main.popup', properties: ['open'], count: 1, firstMs: 150, lastMs: 150 },
    ]);
    expect(t.takeUnexpected()).toEqual([]);
  });

  it.each<[string, string, PresentationElementState]>([
    ['selected', 'page.mod', { ...SHOWS, selected: true }],
    ['open', 'main.popup', { ...SHOWS, open: true }],
    ['expanded', 'main.panel', { ...SHOWS, expanded: false }],
    ['highlighted', 'main.cutoff', { ...SHOWS, highlighted: PERSISTENT }],
    ['tooltipVisible', 'main.tip', { ...SHOWS, tooltipVisible: true }],
    ['scrollFraction', 'main.list', { ...SHOWS, scrollFraction: { vertical: 0, horizontal: 0.5 } }],
  ])('sees a change of %s', (property, elementId, state) => {
    const t = tracker();
    t.onEvents([changed(elementId, state)], { ms: 5 });
    expect(t.takeUnexpected()).toEqual([{ elementId, properties: [property], count: 1, firstMs: 5, lastMs: 5 }]);
  });

  it('counts a tab change that comes as two events once', () => {
    const t = tracker();
    const state = { ...SHOWS, selected: true };
    t.onEvents([changed('page.mod', state), changed('page.mod', state, undefined, 'selected_tab_changed')], { ms: 5 });
    expect(t.takeUnexpected()).toMatchObject([{ elementId: 'page.mod', count: 1 }]);
  });

  it('gives none for the changes of an operation, and compares the next change with them', () => {
    const t = tracker();
    t.onEvents([changed('main.popup', { ...SHOWS, open: true }, 7)], { ms: 5 });
    t.onEvents([changed('main.popup', { ...SHOWS, open: true })], { ms: 6 });
    expect(t.takeUnexpected()).toEqual([]);
  });

  it('gives none for a flip of `visible` or `available` alone', () => {
    const t = tracker();
    // A property that was false and is no longer reported has not changed.
    t.onEvents([changed('main.panel', { ...HIDDEN, expanded: true }), changed('main.tip', HIDDEN)], { ms: 5 });
    expect(t.takeUnexpected()).toEqual([]);
  });

  it.each([
    ['at its time', 1500, []],
    ['later', 1700, []],
    ['earlier', 1499,
      [{ elementId: 'main.cutoff', properties: ['highlighted'], count: 1, firstMs: 1499, lastMs: 1499 }]],
  ])('the end of a timed highlight %s', (_, ms, unexpected) => {
    const t = tracker();
    t.expectExpiry('main.cutoff', 1500);
    t.onEvents([changed('main.cutoff', { ...SHOWS, highlighted: TIMED }, 7)], { ms: 510 });
    t.onEvents([changed('main.cutoff', SHOWS)], { ms });
    expect(t.takeUnexpected()).toEqual(unexpected);
  });

  it('a second highlight of the same element moves its expected end', () => {
    const t = tracker(stateWith({ 'main.cutoff': { ...SHOWS, highlighted: TIMED } }));
    t.expectExpiry('main.cutoff', 1000);
    t.expectExpiry('main.cutoff', 2000);
    t.onEvents([changed('main.cutoff', SHOWS)], { ms: 1500 });
    expect(t.takeUnexpected()).toHaveLength(1);
  });

  it('a persistent highlight never ends by itself, also after a timed one of the same element', () => {
    const t = tracker();
    t.expectExpiry('main.cutoff', 1000);
    t.onEvents([changed('main.cutoff', { ...SHOWS, highlighted: PERSISTENT }, 7)], { ms: 1100 });
    t.onEvents([changed('main.cutoff', SHOWS)], { ms: 1500 });
    expect(t.takeUnexpected()).toMatchObject([{ elementId: 'main.cutoff', properties: ['highlighted'] }]);
  });

  it('an expected end does not hide another change in the same event', () => {
    const t = tracker(stateWith({ 'main.panel': { ...SHOWS, expanded: true, highlighted: TIMED } }));
    t.expectExpiry('main.panel', 1000);
    t.onEvents([changed('main.panel', { ...SHOWS, expanded: false })], { ms: 1000 });
    expect(t.takeUnexpected()).toMatchObject([{ elementId: 'main.panel', properties: ['expanded'] }]);
  });
});

describe('dropped events', () => {
  it('needs a full state after a drop, until it gets one', () => {
    const t = tracker();
    expect(t.needsResync).toBe(false);
    t.onEvents([], { ms: 5 }, 0);
    expect(t.needsResync).toBe(false);
    t.onEvents([], { ms: 5 }, 3);
    t.onEvents([ended(7)], { ms: 6 });
    expect(t.needsResync).toBe(true);
    t.resync(stateWith(), []);
    expect(t.needsResync).toBe(false);
  });

  it.each<[string, PresentationElementState, PresentationElementState]>([
    ['shows', SHOWS, { ...SHOWS, highlighted: TIMED }], ['appears', HIDDEN, SHOWS], ['disappears', SHOWS, HIDDEN],
  ])('a difference on an element that %s counts for every running operation', (_, before, after) => {
    const t = tracker(stateWith({ 'main.cutoff': before }));
    t.onEvents([], { ms: 5 }, 1);
    t.resync(stateWith({ 'main.cutoff': after }), [7, 8]);
    expect([7, 8, 9].map((id) => t.changedVisibly(id))).toEqual([true, true, false]);
  });

  it('no difference, or one on an element that stays hidden, counts for none', () => {
    const t = tracker();
    t.onEvents([], { ms: 5 }, 1);
    t.resync(stateWith(), [7]);
    expect(t.changedVisibly(7)).toBe(false);
    t.onEvents([], { ms: 6 }, 1);
    t.resync(stateWith({ 'mod.panel': { ...HIDDEN, expanded: true } }), [7]);
    expect(t.changedVisibly(7)).toBe(false);
  });

  it('gives no unexpected change for a difference, and goes on from the new state', () => {
    const t = tracker();
    const open = { ...SHOWS, open: true };
    t.onEvents([], { ms: 5 }, 1);
    t.resync(stateWith({ 'main.popup': open }), []);
    t.onEvents([changed('main.popup', open)], { ms: 6 });
    expect(t.takeUnexpected()).toEqual([]);
    t.onEvents([changed('main.popup', { ...SHOWS, open: false })], { ms: 7 });
    expect(t.takeUnexpected()).toMatchObject([{ elementId: 'main.popup', firstMs: 7 }]);
  });

  it('judges the events that came with the count, and none after the gap', () => {
    const t = tracker();
    t.onEvents([changed('main.popup', { ...SHOWS, open: true })], { ms: 5 }, 1);
    t.onEvents([changed('main.tip', { ...SHOWS, tooltipVisible: true })], { ms: 6 });
    expect(t.takeUnexpected()).toMatchObject([{ elementId: 'main.popup' }]);
  });
});
