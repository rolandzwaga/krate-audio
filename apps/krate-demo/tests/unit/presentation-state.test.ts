// FR-023, FR-026, FR-068: what a presentation schema says about its elements, and the model of what the editor shows
// after each step (specs/krate-demo-phase12/plan.md section 3.8; tasks.md T018).
// The covering relation: SC-005 of Phase 18 (specs/krate-demo-phase18/plan.md section 3.4).

import * as fs from 'node:fs';

import { describe, expect, it } from 'vitest';

import type { CoveredElements } from '../../src/metadata/types.ts';
import type { AcceptedPresentationSchema } from '../../src/validator/presentation-intake.ts';
import { applyToView, defaultView, highlightsAt, indexSchema, visibleIn } from '../../src/validator/presentation-state.ts';
import { coveredBy } from '../../src/validator/presentation-state.ts';
import type { PresentationIndex, ViewModel, ViewStep } from '../../src/validator/presentation-state.ts';

type Element = AcceptedPresentationSchema['elements'][number];

function schema(elements: readonly Element[]): AcceptedPresentationSchema {
  return {
    apiVersion: { major: 1, minor: 0 }, pluginId: 'test.plugin', schemaRevision: 1, schemaGeneration: 1, elements,
    actionTypes: ['select', 'expand', 'collapse', 'highlight', 'clear_highlight'],
    capabilities: ['tab_selection', 'panel_expansion', 'highlighting'], highlightStyles: ['demo_focus'],
  };
}

function element(id: string, type: Element['type'], parent?: string, more: Partial<Element> = {}): Element {
  return { id, type, label: id, actions: [], ...(parent === undefined ? {} : { parent }), ...more };
}

const tab = (id: string, parent?: string, selected?: boolean): Element =>
  element(id, 'tab', parent, { actions: ['select'], ...(selected === undefined ? {} : { default: { selected } }) });

// Three top pages. The advanced page has its own tab group; its LFO page holds a panel inside a section.
const ELEMENTS: readonly Element[] = [
  tab('page.main', undefined, true),
  tab('page.advanced', undefined, false),
  tab('page.about'),
  element('page.advanced.strip', 'region', 'page.advanced'),
  tab('page.env', 'page.advanced.strip', true),
  tab('page.lfo', 'page.advanced.strip'),
  element('page.locked', 'tab', 'page.advanced.strip', { actions: ['highlight'] }),
  element('main.cutoff', 'control', 'page.main'),
  element('main.panel', 'panel', 'page.main', { default: { expanded: true } }),
  element('main.panel.mix', 'control', 'main.panel'),
  element('lfo.section', 'section', 'page.lfo', { actions: ['expand', 'collapse'] }),
  element('lfo.panel', 'panel', 'lfo.section', { default: { expanded: false } }),
  element('lfo.rate', 'control', 'lfo.panel'),
  element('page.header', 'region'),
];

const indexed = (): PresentationIndex => indexSchema(schema(ELEMENTS));

const after = (index: PresentationIndex, ...steps: readonly ViewStep[]): ViewModel =>
  steps.reduce((view, step) => applyToView(index, view, step), defaultView(index));
const selected = (view: ViewModel): readonly string[] => [...view.selected].sort();
const selectLfo: ViewStep = { kind: 'select_page', tabs: ['page.advanced', 'page.lfo'] };
const expandLfo: readonly ViewStep[] = [
  { kind: 'expanded', elementId: 'lfo.section', value: true },
  { kind: 'expanded', elementId: 'lfo.panel', value: true },
];

describe('indexSchema', () => {
  it('finds every element by its ID', () => {
    const index = indexed();
    expect([...index.byId.keys()]).toEqual(ELEMENTS.map((e) => e.id));
    expect(index.byId.get('lfo.panel')?.type).toBe('panel');
  });

  it('lists the ancestors nearest first', () => {
    const index = indexed();
    expect(index.ancestors('lfo.rate')).toEqual(
      ['lfo.panel', 'lfo.section', 'page.lfo', 'page.advanced.strip', 'page.advanced']);
    expect(index.ancestors('page.main')).toEqual([]);
  });

  it('ends the ancestors at a parent that is missing or closes a cycle', () => {
    const broken = indexSchema(schema([
      element('a', 'region', 'b'), element('b', 'region', 'a'), element('c', 'region', 'no.such'),
    ]));
    expect(broken.ancestors('a')).toEqual(['b']);
    expect(broken.ancestors('c')).toEqual([]);
  });

  it('groups the tabs by their parent, own included', () => {
    const index = indexed();
    expect(index.tabGroup('page.about')).toEqual(['page.main', 'page.advanced', 'page.about']);
    expect(index.tabGroup('page.lfo')).toEqual(['page.env', 'page.lfo', 'page.locked']);
  });

  it('collects the default tab of each group', () => {
    expect([...indexed().defaultTabs].sort()).toEqual(['page.env', 'page.main']);
  });

  it('gives every panel and section its default expansion, false when absent', () => {
    expect([...indexed().defaultExpanded]).toEqual([['main.panel', true], ['lfo.section', false], ['lfo.panel', false]]);
  });

  it.each(['expand', 'collapse', 'open', 'close'] as const)('a panel that offers only %s can be collapsed', (action) => {
    const index = indexSchema(schema([element('a.panel', 'panel', undefined, { actions: [action] })]));
    expect([...index.defaultExpanded]).toEqual([['a.panel', false]]);
  });

  it('gives a section that neither declares an expansion nor offers one no expansion, so what it holds shows', () => {
    const index = indexSchema(schema([
      element('a.section', 'section', undefined, { actions: ['highlight', 'clear_highlight'] }),
      element('a.popup', 'popup', 'a.section', { actions: ['open', 'close'] }),
    ]));
    expect(index.defaultExpanded.size).toBe(0);
    expect(visibleIn(index, defaultView(index), 'a.popup')).toEqual({ ok: true });
  });
});

describe('pageTabs', () => {
  it('gives the tab of the page with its ancestor tabs, outermost first', () => {
    const index = indexed();
    expect(index.pageTabs('page.main')).toEqual(['page.main']);
    expect(index.pageTabs('page.lfo')).toEqual(['page.advanced', 'page.lfo']);
  });

  it.each([
    ['a page without an element', 'page.unknown'],
    ['an element with the ID of the page that is no tab', 'page.header'],
    ['a tab that does not offer select', 'page.locked'],
  ])('is undefined for %s', (_, pageId) => {
    expect(indexed().pageTabs(pageId)).toBeUndefined();
  });
});

describe('defaultView and applyToView', () => {
  it('starts on the default tabs and expansions', () => {
    const index = indexed();
    const view = defaultView(index);
    expect(selected(view)).toEqual(['page.env', 'page.main']);
    expect(view.expanded).toEqual(index.defaultExpanded);
  });

  it('select replaces the selected tab of its own group only', () => {
    const index = indexed();
    expect(selected(after(index, { kind: 'select', tab: 'page.about' }))).toEqual(['page.about', 'page.env']);
    expect(selected(after(index, { kind: 'select', tab: 'page.lfo' }))).toEqual(['page.lfo', 'page.main']);
  });

  it('select_page of a nested page under a hidden page selects all its tabs, and the page shows', () => {
    const index = indexed();
    expect(visibleIn(index, defaultView(index), 'lfo.section').ok).toBe(false);
    const view = after(index, selectLfo);
    expect(selected(view)).toEqual(['page.advanced', 'page.lfo']);
    expect(visibleIn(index, view, 'lfo.section')).toEqual({ ok: true });
  });

  it('expanded sets one panel or section and keeps the rest', () => {
    const index = indexed();
    const view = after(index, { kind: 'expanded', elementId: 'lfo.panel', value: true });
    expect([...view.expanded]).toEqual([['main.panel', true], ['lfo.section', false], ['lfo.panel', true]]);
    expect(selected(view)).toEqual(['page.env', 'page.main']);
    const collapsed = after(index, { kind: 'expanded', elementId: 'main.panel', value: false });
    expect(collapsed.expanded.get('main.panel')).toBe(false);
  });

  it('a tab switch keeps the expansions', () => {
    expect(after(indexed(), ...expandLfo, selectLfo).expanded.get('lfo.panel')).toBe(true);
  });

  it('reset brings back all defaults', () => {
    const index = indexed();
    expect(after(index, selectLfo, ...expandLfo, { kind: 'reset' })).toEqual(defaultView(index));
  });

  it('leaves the view it is given as it was', () => {
    const index = indexed();
    const view = defaultView(index);
    applyToView(index, view, selectLfo);
    applyToView(index, view, { kind: 'expanded', elementId: 'main.panel', value: false });
    applyToView(index, view, { kind: 'reset' });
    expect(selected(view)).toEqual(['page.env', 'page.main']);
    expect(view.expanded.get('main.panel')).toBe(true);
  });
});

describe('visibleIn', () => {
  it.each(['main.cutoff', 'main.panel.mix', 'page.header', 'page.about'])('%s shows by default', (id) => {
    const index = indexed();
    expect(visibleIn(index, defaultView(index), id)).toEqual({ ok: true });
  });

  it('names the tab or the panel that is needed, the outermost first', () => {
    const index = indexed();
    const rate = (...steps: readonly ViewStep[]): unknown => visibleIn(index, after(index, ...steps), 'lfo.rate');
    const advanced: ViewStep = { kind: 'select', tab: 'page.advanced' };
    const lfo: ViewStep = { kind: 'select', tab: 'page.lfo' };
    const section: ViewStep = { kind: 'expanded', elementId: 'lfo.section', value: true };
    expect(rate()).toEqual({ ok: false, need: 'select_tab', elementId: 'page.advanced' });
    expect(rate(advanced)).toEqual({ ok: false, need: 'select_tab', elementId: 'page.lfo' });
    expect(rate(advanced, lfo)).toEqual({ ok: false, need: 'expand_panel', elementId: 'lfo.section' });
    expect(rate(advanced, lfo, section)).toEqual({ ok: false, need: 'expand_panel', elementId: 'lfo.panel' });
    expect(rate(advanced, lfo, ...expandLfo)).toEqual({ ok: true });
  });

  it('a panel is not inside itself', () => {
    const index = indexed();
    const view = after(index, { kind: 'expanded', elementId: 'main.panel', value: false });
    expect(visibleIn(index, view, 'main.panel')).toEqual({ ok: true });
    expect(visibleIn(index, view, 'main.panel.mix'))
      .toEqual({ ok: false, need: 'expand_panel', elementId: 'main.panel' });
  });
});

// The plugin above with a drawer on the main page, and elements beside the tabs that the open drawer covers.
const withDrawer = (expanded: boolean): AcceptedPresentationSchema => schema([
  ...ELEMENTS,
  element('main.drawer', 'panel', 'page.main', { actions: ['expand', 'collapse'], default: { expanded } }),
  element('dock.meter', 'control'),
  element('dock.box', 'section'),
  element('dock.box.mode', 'control', 'dock.box'),
  element('dock.clock', 'control'),
]);
const DRAWER: readonly CoveredElements[] = [{ panelId: 'main.drawer', elementIds: ['dock.meter', 'dock.box'] }];
const drawer = (value: boolean): ViewStep => ({ kind: 'expanded', elementId: 'main.drawer', value });
const byDrawer = { ok: false, need: 'collapse_panel', elementId: 'main.drawer' };

describe('visibleIn with a covering relation', () => {
  const states: readonly { state: string; startsOpen: boolean; steps: readonly ViewStep[]; covers: boolean }[] = [
    { state: 'collapsed', startsOpen: false, steps: [], covers: false },
    { state: 'expanded', startsOpen: false, steps: [drawer(true)], covers: true },
    { state: 'collapsed again', startsOpen: false, steps: [drawer(true), drawer(false)], covers: false },
    { state: 'expanded from the start', startsOpen: true, steps: [], covers: true },
    { state: 'expanded on a tab that is not selected', startsOpen: false,
      steps: [drawer(true), { kind: 'select', tab: 'page.about' }], covers: false },
  ];
  const elements = [
    { id: 'dock.meter', what: 'a covered element', covered: true },
    { id: 'dock.box', what: 'a covered section', covered: true },
    { id: 'dock.box.mode', what: 'a child of a covered section', covered: true },
    { id: 'dock.clock', what: 'an element that is not covered', covered: false },
    { id: 'main.drawer', what: 'the covering panel itself', covered: false },
  ];
  // The drawer itself is on the main page: a page that is not selected hides it, which the relation does not change.
  const cases = states.flatMap((s) => elements.map((e) => ({ ...s, ...e })))
    .filter((c) => !(c.id === 'main.drawer' && c.state === 'expanded on a tab that is not selected'));

  it.each(cases)('$what, the panel $state', ({ id, covered, startsOpen, steps, covers }) => {
    const index = indexSchema(withDrawer(startsOpen), DRAWER);
    expect(visibleIn(index, after(index, ...steps), id)).toEqual(covered && covers ? byDrawer : { ok: true });
  });

  it('names a hidden tab or a collapsed panel before the covering panel', () => {
    const index = indexSchema(withDrawer(true), [{ panelId: 'main.drawer', elementIds: ['lfo.rate', 'main.panel.mix'] }]);
    const panelClosed = after(index, { kind: 'expanded', elementId: 'main.panel', value: false });
    expect(visibleIn(index, defaultView(index), 'lfo.rate'))
      .toEqual({ ok: false, need: 'select_tab', elementId: 'page.advanced' });
    expect(visibleIn(index, panelClosed, 'main.panel.mix'))
      .toEqual({ ok: false, need: 'expand_panel', elementId: 'main.panel' });
    expect(visibleIn(index, defaultView(index), 'main.panel.mix')).toEqual(byDrawer);
  });

  it('without a relation every element answers as before', () => {
    const index = indexed();
    const hidden = ['page.advanced.strip', 'page.env', 'page.lfo', 'page.locked', 'lfo.section', 'lfo.panel', 'lfo.rate'];
    for (const { id } of ELEMENTS) {
      expect(visibleIn(index, defaultView(index), id), id).toEqual(
        hidden.includes(id) ? { ok: false, need: 'select_tab', elementId: 'page.advanced' } : { ok: true });
      expect(index.coveringPanels(id), id).toEqual([]);
    }
  });
});

describe('coveringPanels', () => {
  // The parent's entry comes before the child's own, so an order by nearness would differ.
  const RELATION: readonly CoveredElements[] = [
    { panelId: 'main.panel', elementIds: ['dock.box'] },
    { panelId: 'no.such.panel', elementIds: ['dock.box', 'dock.meter'] },
    { panelId: 'main.drawer', elementIds: ['dock.box.mode', 'dock.meter', 'no.such.element'] },
  ];

  it.each([
    ['its own entry and those of its ancestors, in the order of the relation', 'dock.box.mode', ['main.panel', 'main.drawer']],
    ['no entry of a child', 'dock.box', ['main.panel']],
    ['no panel that the schema does not have', 'dock.meter', ['main.drawer']],
    ['nothing for an element that is not covered', 'dock.clock', []],
    ['nothing for an unknown element, also when the relation lists it', 'no.such.element', []],
  ])('gives %s', (_, id, panels) => {
    expect(indexSchema(withDrawer(false), RELATION).coveringPanels(id)).toEqual(panels);
  });
});

describe('coveredBy', () => {
  it('gives the first covering panel that is expanded and shows', () => {
    const index = indexSchema(withDrawer(false), ['lfo.panel', 'main.panel', 'main.drawer']
      .map((panelId) => ({ panelId, elementIds: ['dock.meter'] })));
    const by = (...steps: readonly ViewStep[]): string | undefined =>
      coveredBy(index, after(index, ...steps), 'dock.meter');
    const closePanel: ViewStep = { kind: 'expanded', elementId: 'main.panel', value: false };
    expect(by()).toBe('main.panel');
    expect(by(drawer(true))).toBe('main.panel');
    expect(by(closePanel, drawer(true))).toBe('main.drawer');
    expect(by(closePanel)).toBeUndefined();
    // On its page the LFO panel shows only when the section around it is expanded too.
    expect(by(selectLfo, { kind: 'expanded', elementId: 'lfo.panel', value: true })).toBeUndefined();
    expect(by(selectLfo, ...expandLfo)).toBe('lfo.panel');
    expect(coveredBy(index, defaultView(index), 'dock.clock')).toBeUndefined();
  });

  it('ends when two panels cover each other', () => {
    const index = indexSchema(withDrawer(true), [
      { panelId: 'main.drawer', elementIds: ['main.panel'] }, { panelId: 'main.panel', elementIds: ['main.drawer'] },
    ]);
    const view = defaultView(index);
    expect(coveredBy(index, view, 'main.panel')).toBe('main.drawer');
    expect(coveredBy(index, view, 'main.drawer')).toBe('main.panel');
    expect(visibleIn(index, view, 'main.panel')).toEqual(byDrawer);
  });
});

describe('highlightsAt', () => {
  it('counts a timed highlight up to 300 ms past its end', () => {
    const model = new Map([['a', { startMs: 1000, durationMs: 500 }]]);
    expect(highlightsAt(model, 1000)).toEqual(['a']);
    expect(highlightsAt(model, 1000 + 500 + 300)).toEqual(['a']);
    expect(highlightsAt(model, 1000 + 500 + 301)).toEqual([]);
  });

  it('counts a highlight without a duration until it is removed', () => {
    const model = new Map([['a', { startMs: 0, durationMs: null }]]);
    expect(highlightsAt(model, 600_000)).toEqual(['a']);
    model.delete('a');
    expect(highlightsAt(model, 600_000)).toEqual([]);
  });

  it('a second highlight of one element replaces the first, and the order is by start', () => {
    const model = new Map<string, { startMs: number; durationMs: number | null }>([
      ['a', { startMs: 0, durationMs: 100 }], ['b', { startMs: 200, durationMs: null }],
    ]);
    expect(highlightsAt(model, 300)).toEqual(['a', 'b']);
    model.set('a', { startMs: 300, durationMs: 1000 });
    expect(highlightsAt(model, 1600)).toEqual(['b', 'a']);
    expect(highlightsAt(model, 1601)).toEqual(['b']);
  });
});

it('is pure: it imports types of the validator only', () => {
  const source = fs.readFileSync(new URL('../../src/validator/presentation-state.ts', import.meta.url), 'utf8');
  const imports = source.split(/\r?\n/).filter((line) => /^import\b|\bfrom\s+['"]|\bimport\s*\(/.test(line));
  expect(imports.length).toBeGreaterThan(0);
  for (const line of imports) expect(line).toMatch(/^import type \{[^}]+\} from '\.\/[a-z-]+\.ts';$/);
});
