// FR-022, FR-023, FR-025, FR-026, FR-068: what each presentation action finds on the screen the actions before it left
// (specs/krate-demo-phase12/plan.md section 3.8 "The walk" and "Highlight count"; tasks.md T038; SC-010, SC-035).
// The covering relation: SC-005 of Phase 18 (specs/krate-demo-phase18/plan.md section 3.4).

import * as fs from 'node:fs';

import { describe, expect, it } from 'vitest';

import type { CoveredElements } from '../../src/metadata/types.ts';
import type { AcceptedPresentationSchema } from '../../src/validator/presentation-intake.ts';
import { defaultView, indexSchema, visibleIn } from '../../src/validator/presentation-state.ts';
import { followView, walkPresentation } from '../../src/validator/presentation-walk.ts';
import type { WalkAction, WalkEntry, WalkInput, WalkProblem } from '../../src/validator/presentation-walk.ts';
import type { ElementAction, ElementlessAction } from '../../src/validator/types.ts';
import { readFixtureJson } from '../helpers/demo-files.ts';

type Element = AcceptedPresentationSchema['elements'][number];
type Action = WalkAction['action'];
type Step = Action | { readonly at: number; readonly action: Action };

const EXAMPLE = readFixtureJson('example/presentation/schema.json') as AcceptedPresentationSchema;

const tab = (id: string, parent?: string, selected = false): Element => ({
  id, type: 'tab', label: id, actions: ['select', 'highlight', 'clear_highlight'], default: { selected },
  ...(parent === undefined ? {} : { parent }),
});

// The example's pages (page.main, and page.filter with a tab strip of its own), and beside them: a page whose nested tabs
// stand in a region, a collapsed panel that holds tabs, a section inside a collapsed panel, and a panel on page.filter.
const ELEMENTS: readonly Element[] = [
  ...EXAMPLE.elements,
  tab('page.expert'),
  { id: 'expert.strip', type: 'region', label: 'Strip', parent: 'page.expert', actions: [] },
  tab('page.expert_a', 'expert.strip', true),
  tab('page.expert_b', 'expert.strip'),
  { id: 'expert_b.depth', type: 'control', label: 'Depth', parent: 'page.expert_b', actions: ['highlight', 'clear_highlight'] },
  { id: 'main.drawer', type: 'panel', label: 'Drawer', parent: 'page.main', actions: ['expand', 'collapse'] },
  tab('page.drawer_a', 'main.drawer', true),
  tab('page.drawer_b', 'main.drawer'),
  { id: 'env.curve_section', type: 'section', label: 'Curve', parent: 'env.envelope_panel', actions: ['expand', 'collapse'] },
  { id: 'filter.panel', type: 'panel', label: 'Drive', parent: 'page.filter', actions: ['expand', 'collapse'] },
];

const PAGES = ['page.credits', 'page.main', 'page.filter', 'page.expert_b', 'page.drawer_b'];
const PAGES_WITH_TAB = PAGES.slice(1);

function input(steps: readonly Step[], more: Partial<WalkInput> = {}): WalkInput {
  return {
    index: indexSchema({ ...EXAMPLE, elements: ELEMENTS }),
    tables: { catalog: { pages: PAGES } },
    segment: {
      actions: steps.map((s, index) => ('at' in s ? { index, atMs: s.at, action: s.action } : { index, atMs: 0, action: s })),
    },
    entry: { panels: [] },
    capabilities: EXAMPLE.capabilities,
    maxHighlights: 2,
    ...more,
  };
}

const walk = (steps: readonly Step[], more?: Partial<WalkInput>): readonly WalkProblem[] =>
  walkPresentation(input(steps, more));

const page = (pageId: string): Action => ({ type: 'select_page', pageId });
const act = (action: ElementAction, elementId: string): Action => ({ type: 'presentation', action, elementId });
const all = (action: ElementlessAction): Action => ({ type: 'presentation', action });
const highlight = (elementId: string, durationMs?: number): Action => ({
  type: 'presentation', action: 'highlight', elementId, ...(durationMs === undefined ? {} : { arguments: { durationMs } }),
});
const at = (ms: number, action: Action): Step => ({ at: ms, action });
const panels = (...members: readonly (readonly [string, boolean])[]): WalkEntry['panels'] =>
  members.map(([elementId, expanded], index) => ({ index, elementId, expanded }));

const needsTab = (place: WalkProblem['at'], elementId: string, wanted: string): WalkProblem =>
  ({ kind: 'element_unavailable', at: place, need: 'select_tab', elementId, wanted });
const needsPanel = (place: WalkProblem['at'], elementId: string, wanted: string): WalkProblem =>
  ({ kind: 'element_unavailable', at: place, need: 'expand_panel', elementId, wanted });
const needsCollapse = (place: WalkProblem['at'], elementId: string, wanted: string): WalkProblem =>
  ({ kind: 'element_unavailable', at: place, need: 'collapse_panel', elementId, wanted });
const tooMany = (place: number, showing: readonly string[], max = 2): WalkProblem =>
  ({ kind: 'too_many_highlights', at: place, showing, max });

const CUTOFF = 'filter.cutoff_control';
const ATTACK = 'env.attack_control';
const PANEL = 'env.envelope_panel';
const POPUP = 'osc.wave_popup';
const SCROLL = 'main.voice_scroll';
const REGION = 'main.voice_region';

describe('pages and tabs (SC-010)', () => {
  it('refuses an action on a hidden page and names the tab to select', () => {
    expect(walk([highlight(CUTOFF)])).toEqual([needsTab(0, 'page.filter', CUTOFF)]);
  });

  it('refuses every element action there, one that would change nothing included', () => {
    const tooltip = 'filter.cutoff_control.tooltip';
    expect(walk([act('clear_highlight', CUTOFF), act('hide_tooltip', tooltip)]))
      .toEqual([needsTab(0, 'page.filter', CUTOFF), needsTab(1, 'page.filter', tooltip)]);
  });

  it('accepts it after select_page', () => {
    expect(walk([page('page.filter'), highlight(CUTOFF)])).toEqual([]);
  });

  it('accepts it after select of the tab', () => {
    expect(walk([act('select', 'page.filter'), highlight(CUTOFF)])).toEqual([]);
  });

  it('accepts it through entry.pageId', () => {
    expect(walk([highlight(CUTOFF)], { entry: { pageId: 'page.filter', panels: [] } })).toEqual([]);
  });

  it('refuses it again after a switch back', () => {
    expect(walk([page('page.filter'), page('page.main'), highlight(CUTOFF)])).toEqual([needsTab(2, 'page.filter', CUTOFF)]);
  });

  it('refuses it again after a reset, which goes to the default page and not to entry.pageId', () => {
    expect(walk([all('reset_presentation_state'), highlight(CUTOFF)], { entry: { pageId: 'page.filter', panels: [] } }))
      .toEqual([needsTab(1, 'page.filter', CUTOFF)]);
  });

  it('accepts select_page of a page nested under another top page, and a highlight on it afterwards', () => {
    expect(walk([page('page.filter'), page('page.expert_b'), highlight('page.expert_b'), highlight('expert_b.depth')]))
      .toEqual([]);
  });

  it('accepts a select of the nested tab alone only with a visible parent', () => {
    expect(walk([act('select', 'page.expert_b')])).toEqual([needsTab(0, 'page.expert', 'page.expert_b')]);
    expect(walk([page('page.expert'), act('select', 'page.expert_b'), highlight('expert_b.depth')])).toEqual([]);
  });

  // specs/krate-demo/contracts/presentation-api.md "Visibility and availability": page.filter shows as a tab of the top
  // strip although it is not selected, so a tab of its own group can be selected.
  it('accepts a select of a tab whose parent is an unselected tab that shows; its page stays hidden', () => {
    expect(walk([act('select', 'main.filter_tab'), highlight('main.filter_tab')]))
      .toEqual([needsTab(1, 'page.filter', 'main.filter_tab')]);
  });

  it('a page without a tab gives exactly the pages that have one, for the action and for entry.pageId', () => {
    expect(walk([page('page.credits')]))
      .toEqual([{ kind: 'page_without_tab', at: 0, pageId: 'page.credits', pagesWithTab: PAGES_WITH_TAB }]);
    expect(walk([], { entry: { pageId: 'page.credits', panels: [] } })).toEqual(
      [{ kind: 'page_without_tab', at: { entry: 'pageId' }, pageId: 'page.credits', pagesWithTab: PAGES_WITH_TAB }]);
    expect(walk([page('page.credits')], { tables: { catalog: { pages: ['page.credits'] } } }))
      .toEqual([{ kind: 'page_without_tab', at: 0, pageId: 'page.credits', pagesWithTab: [] }]);
  });
});

describe('collapsed panels (SC-010)', () => {
  const attack = highlight(ATTACK);

  it('refuses an action inside a panel that is collapsed by default, and names the panel', () => {
    expect(walk([attack])).toEqual([needsPanel(0, PANEL, ATTACK)]);
  });

  it('the panel is not inside itself', () => {
    expect(walk([highlight(PANEL), act('collapse', PANEL)])).toEqual([]);
  });

  it.each(['expand', 'open'] as const)('accepts it after %s', (action) => {
    expect(walk([act(action, PANEL), attack])).toEqual([]);
  });

  it('accepts it through entry.panels', () => {
    expect(walk([attack], { entry: { panels: panels([PANEL, true]) } })).toEqual([]);
  });

  it.each([
    ['collapse', act('collapse', PANEL)], ['close', act('close', PANEL)], ['a reset', all('reset_presentation_state')],
  ])('refuses it again after %s', (_, step) => {
    expect(walk([act('expand', PANEL), step, attack])).toEqual([needsPanel(2, PANEL, ATTACK)]);
    expect(walk([step, attack], { entry: { panels: panels([PANEL, true]) } })).toEqual([needsPanel(1, PANEL, ATTACK)]);
  });

  it('opening a popup expands nothing', () => {
    expect(walk([act('open', POPUP), attack])).toEqual([needsPanel(1, PANEL, ATTACK)]);
  });

  it('refuses a tab inside the panel, by select and by select_page, and accepts it after expand', () => {
    expect(walk([act('select', 'page.drawer_b'), page('page.drawer_b')]))
      .toEqual([needsPanel(0, 'main.drawer', 'page.drawer_b'), needsPanel(1, 'main.drawer', 'page.drawer_b')]);
    expect(walk([act('expand', 'main.drawer'), act('select', 'page.drawer_b'), page('page.drawer_b')])).toEqual([]);
  });
});

describe('entry.panels (SC-010)', () => {
  it('refuses a member on a page that is not the start page, and accepts it when entry.pageId shows its page', () => {
    expect(walk([], { entry: { panels: panels([PANEL, true], ['filter.panel', true]) } }))
      .toEqual([needsTab({ entryPanel: 1 }, 'page.filter', 'filter.panel')]);
    expect(walk([], { entry: { pageId: 'page.filter', panels: panels(['filter.panel', true]) } })).toEqual([]);
  });

  it('names a refused member by its own place in the file', () => {
    expect(walk([], { entry: { pageId: 'page.filter', panels: [{ index: 7, elementId: PANEL, expanded: true }] } }))
      .toEqual([needsTab({ entryPanel: 7 }, 'page.main', PANEL)]);
  });

  it('a collapsed outer panel does not refuse a member', () => {
    expect(walk([], { entry: { panels: panels(['env.curve_section', true]) } })).toEqual([]);
    expect(walk([], { entry: { panels: panels([PANEL, false], ['env.curve_section', true]) } })).toEqual([]);
  });
});

describe('the actions without an element (SC-010)', () => {
  it('refuses clear_all_highlights without the capability highlighting; a reset needs none', () => {
    expect(walk([all('clear_all_highlights'), all('reset_presentation_state')], { capabilities: ['tab_selection'] }))
      .toEqual([{ kind: 'highlighting_not_offered', at: 0 }]);
  });

  it('accepts clear_all_highlights with the capability', () => {
    expect(walk([all('clear_all_highlights')])).toEqual([]);
  });
});

describe('the highlight count (SC-035)', () => {
  const two = [at(0, highlight(POPUP)), at(100, highlight(SCROLL))];

  it('accepts N highlights and refuses the next with the names of those showing, in order of start', () => {
    expect(walk(two)).toEqual([]);
    expect(walk([...two, at(200, highlight(REGION))])).toEqual([tooMany(2, [POPUP, SCROLL])]);
    expect(walk(two, { maxHighlights: 1 })).toEqual([tooMany(1, [POPUP], 1)]);
  });

  it.each([
    ['clear_highlight of one', act('clear_highlight', POPUP)],
    ['clear_all_highlights', all('clear_all_highlights')],
    ['a reset', all('reset_presentation_state')],
  ])('accepts the next after %s', (_, step) => {
    expect(walk([...two, at(200, step), at(200, highlight(REGION))])).toEqual([]);
  });

  it.each([
    ['select_page', page('page.filter')], ['select', act('select', 'page.filter')],
  ])('accepts the next after a tab switch by %s that hides one, and frees only that one', (_, step) => {
    const steps = [at(0, highlight(POPUP)), at(0, highlight('page.main')), at(100, step), at(100, highlight(CUTOFF))];
    expect(walk(steps)).toEqual([]);
    expect(walk([...steps, at(100, highlight('page.filter'))])).toEqual([tooMany(4, ['page.main', CUTOFF])]);
  });

  it('a highlight that a tab switch hid does not come back with its page', () => {
    expect(walk([...two, at(200, page('page.filter')), at(300, page('page.main')), at(400, highlight(REGION)),
      at(400, highlight(PANEL))])).toEqual([]);
  });

  it('a timed highlight counts at 300 ms past its end and no longer at 301', () => {
    const timed = [at(0, highlight(POPUP)), at(1000, highlight(SCROLL, 500))];
    expect(walk([...timed, at(1800, highlight(REGION))])).toEqual([tooMany(2, [POPUP, SCROLL])]);
    expect(walk([...timed, at(1801, highlight(REGION))])).toEqual([]);
  });

  it('a second highlight of one element adds none', () => {
    expect(walk([...two, at(200, highlight(POPUP)), at(300, highlight(SCROLL))])).toEqual([]);
  });

  it('a second highlight of one element replaces its duration', () => {
    const replaced = [at(0, highlight(POPUP)), at(0, highlight(SCROLL)), at(1000, highlight(SCROLL, 500))];
    expect(walk([...replaced, at(1800, highlight(REGION))])).toEqual([tooMany(3, [POPUP, SCROLL])]);
    expect(walk([...replaced, at(1801, highlight(REGION))])).toEqual([]);
  });

  it('collapsing a panel frees none, nor does a later tab switch that leaves its page showing', () => {
    const inside = [at(0, act('expand', PANEL)), at(0, highlight(ATTACK)), at(0, highlight(POPUP)), at(100, act('collapse', PANEL))];
    expect(walk([...inside, at(200, highlight(REGION))])).toEqual([tooMany(4, [ATTACK, POPUP])]);
    expect(walk([...inside, at(150, act('select', 'main.filter_tab')), at(200, highlight(REGION))]))
      .toEqual([tooMany(5, [ATTACK, POPUP])]);
  });

  it('a tab switch frees a highlight inside a collapsed panel that it hides', () => {
    expect(walk([act('expand', PANEL), highlight(ATTACK), act('collapse', PANEL), page('page.filter'), highlight(CUTOFF),
      highlight('page.filter')])).toEqual([]);
  });

  it('is judged after the visibility', () => {
    expect(walk([...two, at(200, highlight(CUTOFF))])).toEqual([needsTab(2, 'page.filter', CUTOFF)]);
  });

  it('is not judged without a limit', () => {
    expect(walk([...two, at(200, highlight(REGION)), at(200, highlight('page.main'))], { maxHighlights: null })).toEqual([]);
  });
});

describe('an open panel that covers other elements (Phase 18 SC-005)', () => {
  const METER = 'dock.meter';
  const CLOCK = 'dock.clock';
  const NESTED_TAB = 'page.voices';
  const TOP_TAB = 'page.about';
  const RELATION: readonly CoveredElements[] = [{ panelId: PANEL, elementIds: [POPUP, SCROLL, METER, NESTED_TAB, TOP_TAB] }];
  // Beside the elements above: two controls outside every tab, and a covered tab with and one without a parent.
  const index = indexSchema({ ...EXAMPLE, elements: [
    ...ELEMENTS,
    { id: METER, type: 'control', label: 'Meter', actions: ['highlight', 'clear_highlight'] },
    { id: CLOCK, type: 'control', label: 'Clock', actions: ['highlight', 'clear_highlight'] },
    tab(NESTED_TAB, 'page.main'),
    tab(TOP_TAB),
  ] }, RELATION);
  const covered = (steps: readonly Step[], more: Partial<WalkInput> = {}): readonly WalkProblem[] =>
    walk(steps, { index, tables: { catalog: { pages: [...PAGES, NESTED_TAB, TOP_TAB] } }, ...more });

  const expand = act('expand', PANEL);
  const collapse = act('collapse', PANEL);
  const open: WalkEntry = { panels: panels([PANEL, true]) };
  const closed: WalkEntry = { panels: [] };

  const states: readonly { state: string; steps: readonly Action[]; entry: WalkEntry; covers: boolean; leftPage: boolean }[] = [
    { state: 'collapsed', steps: [], entry: closed, covers: false, leftPage: false },
    { state: 'expanded by an action', steps: [expand], entry: closed, covers: true, leftPage: false },
    { state: 'collapsed again', steps: [expand, collapse], entry: closed, covers: false, leftPage: false },
    { state: 'expanded through entry.panels', steps: [], entry: open, covers: true, leftPage: false },
    { state: 'expanded on a tab that is not selected', steps: [expand, page('page.filter')], entry: closed, covers: false, leftPage: true },
  ];
  const elements = [
    { what: 'a covered element', id: POPUP, isCovered: true, onPage: true },
    { what: 'an element inside a covered one', id: REGION, isCovered: true, onPage: true },
    { what: 'an element that is not covered', id: 'main.drawer', isCovered: false, onPage: true },
    { what: 'a covered element outside every tab', id: METER, isCovered: true, onPage: false },
    { what: 'an element outside every tab that is not covered', id: CLOCK, isCovered: false, onPage: false },
  ];

  it.each(states.flatMap((s) => elements.map((e) => ({ ...s, ...e }))))('$what, the panel $state',
    ({ steps, entry, covers, leftPage, id, isCovered, onPage }) => {
      const k = steps.length;
      for (const action of ['highlight', 'clear_highlight'] as const) {
        const expected = leftPage && onPage ? [needsTab(k, 'page.main', id)]
          : covers && isCovered ? [needsCollapse(k, PANEL, id)] : [];
        expect(covered([...steps, act(action, id)], { entry }), action).toEqual(expected);
      }
    });

  it.each([['with a parent', NESTED_TAB], ['without a parent', TOP_TAB]])(
    'refuses a covered tab %s, by select and by select_page, until the panel is collapsed', (_, id) => {
      for (const step of [act('select', id), page(id)]) {
        expect(covered([step], { entry: open }), step.type).toEqual([needsCollapse(0, PANEL, id)]);
        expect(covered([expand, step, collapse, step]), step.type).toEqual([needsCollapse(1, PANEL, id)]);
        expect(covered([step]), step.type).toEqual([]);
      }
    });

  it('still selects a tab that is only not selected, also below a tab that is not selected', () => {
    expect(covered([expand, act('select', 'main.filter_tab'), act('select', 'page.filter')])).toEqual([]);
    expect(covered([expand, page('page.expert_b'), highlight('expert_b.depth')])).toEqual([]);
  });

  it('selects the tabs of a page one after the other: the first can hide the panel that covers the second', () => {
    const coversNested = indexSchema({ ...EXAMPLE, elements: ELEMENTS }, [{ panelId: PANEL, elementIds: ['page.expert_b'] }]);
    expect(covered([page('page.expert_b')], { index: coversNested, entry: open })).toEqual([]);
  });

  it('names the collapsed panel around a covered tab first', () => {
    const inDrawer = indexSchema({ ...EXAMPLE, elements: ELEMENTS }, [{ panelId: PANEL, elementIds: ['page.drawer_b'] }]);
    for (const step of [act('select', 'page.drawer_b'), page('page.drawer_b')]) {
      expect(covered([step, act('expand', 'main.drawer'), step], { index: inDrawer, entry: open }), step.type)
        .toEqual([needsPanel(0, 'main.drawer', 'page.drawer_b'), needsCollapse(2, PANEL, 'page.drawer_b')]);
    }
  });

  it('a covered highlight still counts', () => {
    expect(covered([highlight(POPUP), highlight(SCROLL), expand, highlight(CLOCK)])).toEqual([tooMany(3, [POPUP, SCROLL])]);
  });

  it('accepts clear_all_highlights and a reset, which removes the covered highlights and collapses the panel', () => {
    const two = [highlight(POPUP), highlight(SCROLL), expand];
    expect(covered([...two, all('clear_all_highlights'), highlight(CLOCK), highlight('page.main'), highlight(POPUP)]))
      .toEqual([needsCollapse(6, PANEL, POPUP)]);
    expect(covered([...two, all('reset_presentation_state'), highlight(POPUP), highlight(METER)])).toEqual([]);
  });
});

describe('an action with a problem is not applied', () => {
  it('a refused highlight does not count', () => {
    expect(walk([highlight(CUTOFF), highlight(POPUP), highlight(SCROLL)])).toEqual([needsTab(0, 'page.filter', CUTOFF)]);
    expect(walk([highlight(POPUP), highlight(SCROLL), highlight(REGION), act('clear_highlight', POPUP), highlight('page.main')]))
      .toEqual([tooMany(2, [POPUP, SCROLL])]);
  });

  it('a refused tab, page, panel or entry member changes nothing, and what needs it gets its own problem', () => {
    expect(walk([act('select', 'page.expert_b'), act('select', 'page.expert'), highlight('expert_b.depth')]))
      .toEqual([needsTab(0, 'page.expert', 'page.expert_b'), needsTab(2, 'page.expert_b', 'expert_b.depth')]);
    expect(walk([page('page.credits'), highlight(POPUP)]).map((p) => p.at)).toEqual([0]);
    expect(walk([page('page.filter'), act('expand', PANEL), page('page.main'), highlight(ATTACK)]))
      .toEqual([needsTab(1, 'page.main', PANEL), needsPanel(3, PANEL, ATTACK)]);
    expect(walk([page('page.main'), highlight(ATTACK)], { entry: { pageId: 'page.filter', panels: panels([PANEL, true]) } }))
      .toEqual([needsTab({ entryPanel: 0 }, 'page.main', PANEL), needsPanel(1, PANEL, ATTACK)]);
  });

  it('the problem carries the index the action has in the file', () => {
    const actions = [{ index: 9, atMs: 0, action: highlight(CUTOFF) }];
    expect(walk([], { segment: { actions } })).toEqual([needsTab(9, 'page.filter', CUTOFF)]);
  });
});

describe('followView', () => {
  it('gives the view before each action, with the entry page applied and a refused action left out', () => {
    const given = input([page('page.expert_b'), act('expand', PANEL), page('page.main'), all('reset_presentation_state'),
      highlight(POPUP)], { entry: { pageId: 'page.filter', panels: [] } });
    const views = followView(given);
    const shows = (id: string): readonly boolean[] => views.map((view) => visibleIn(given.index, view, id).ok);
    expect(shows(CUTOFF)).toEqual([true, false, false, false, false]);
    expect(shows('expert_b.depth')).toEqual([false, true, true, false, false]);
    expect(shows(POPUP)).toEqual([false, false, false, true, true]);
    expect(views.map((view) => view.expanded.get(PANEL))).toEqual([false, false, false, false, false]);
    expect(views[4]).toEqual(defaultView(given.index));
  });

  it('follows the panels from entry.panels on', () => {
    const given = input([act('close', PANEL), act('open', PANEL), highlight(POPUP)], { entry: { panels: panels([PANEL, true]) } });
    expect(followView(given).map((view) => view.expanded.get(PANEL))).toEqual([true, false, true]);
  });

  it('is empty without actions', () => {
    expect(followView(input([]))).toEqual([]);
  });
});

it('is pure: it imports presentation-state.ts and types of the validator only', () => {
  const source = fs.readFileSync(new URL('../../src/validator/presentation-walk.ts', import.meta.url), 'utf8');
  const imports = source.split(/\r?\n/).filter((line) => /^import\b|\bfrom\s+['"]|\bimport\s*\(/.test(line));
  expect(imports.length).toBeGreaterThan(0);
  for (const line of imports) {
    expect(line).toMatch(/^import (type \{[^}]+\} from '\.\/[a-z-]+\.ts'|\{[^}]+\} from '\.\/presentation-state\.ts');$/);
  }
});
