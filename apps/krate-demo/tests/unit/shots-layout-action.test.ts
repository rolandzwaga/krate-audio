// The layout actions (specs/krate-demo-phase23/spec.md "Terms", FR-024; plan section 3.4; tasks.md T030): the actions
// that can move or hide an element, asked with an action of the file and with a live action of the engine.

import { describe, expect, it } from 'vitest';

import type { LiveAction } from '../../src/engine/compile.ts';
import type { AcceptedPresentationSchema } from '../../src/validator/presentation-intake.ts';
import { indexSchema } from '../../src/validator/presentation-state.ts';
import { isLayoutAction } from '../../src/validator/semantic-shots.ts';
import { ACTION_KINDS } from '../../src/validator/types.ts';
import type { DemoFileAction, ElementAction, ElementlessAction } from '../../src/validator/types.ts';

type Element = AcceptedPresentationSchema['elements'][number];

const element = (id: string, type: Element['type'], actions: Element['actions']): Element => ({ id, type, label: id, actions });

const INDEX = indexSchema({
  apiVersion: { major: 1, minor: 0 }, pluginId: 'example_synth', schemaRevision: 1, schemaGeneration: 1,
  elements: [
    element('page.main', 'tab', ['select']),
    element('main.panel', 'panel', ['open', 'close', 'expand', 'collapse']),
    element('main.section', 'section', ['expand', 'collapse']),
    element('main.menu', 'popup', ['open', 'close']),
    element('main.weight_control', 'control', ['highlight', 'scroll_to']),
  ],
  actionTypes: ['select', 'open', 'close', 'expand', 'collapse', 'highlight', 'scroll_to'],
  capabilities: ['tab_selection', 'panel_expansion', 'popup_control', 'highlighting'], highlightStyles: ['demo_focus'],
});

const on = (action: ElementAction, elementId: string): DemoFileAction => ({ type: 'presentation', action, elementId });
const all = (action: ElementlessAction): DemoFileAction => ({ type: 'presentation', action });

/** The term's list, one row each. `needsIndex`: only the element's type tells. */
const LAYOUT: readonly { readonly name: string; readonly action: DemoFileAction; readonly needsIndex?: true }[] = [
  { name: 'select_page', action: { type: 'select_page', pageId: 'page.main' } },
  { name: 'select', action: on('select', 'page.main') },
  { name: 'expand', action: on('expand', 'main.section') },
  { name: 'collapse', action: on('collapse', 'main.section') },
  { name: 'scroll_to', action: on('scroll_to', 'main.weight_control') },
  { name: 'reset_presentation_state', action: all('reset_presentation_state') },
  { name: 'open on a panel', action: on('open', 'main.panel'), needsIndex: true },
  { name: 'close on a panel', action: on('close', 'main.panel'), needsIndex: true },
];

const OTHER: readonly { readonly name: string; readonly action: DemoFileAction }[] = [
  { name: 'open on a popup', action: on('open', 'main.menu') },
  { name: 'close on a popup', action: on('close', 'main.menu') },
  { name: 'open on an unknown element', action: on('open', 'main.unknown') },
  { name: 'highlight', action: on('highlight', 'main.panel') },
  { name: 'clear_highlight', action: on('clear_highlight', 'main.panel') },
  { name: 'clear_all_highlights', action: all('clear_all_highlights') },
  { name: 'show_tooltip', action: on('show_tooltip', 'main.panel') },
  { name: 'hide_tooltip', action: on('hide_tooltip', 'main.panel') },
  { name: 'a note', action: { type: 'midi', action: 'play_note', note: 48, velocity: 0.8, durationMs: 500 } },
  { name: 'a parameter action', action: { type: 'set_parameter', parameterId: 'weight', value: 0.5 } },
  { name: 'load_preset', action: { type: 'load_preset', presetId: 'first' } },
];

/** The live action that the compiler makes of a file's action; the others go to the host in another way. */
function live(action: DemoFileAction): LiveAction | undefined {
  const base = { path: '/segments/0/actions/0', atMs: 0, sample: 0, timingClass: 'must_complete' } as const;
  if (action.type === 'select_page') return { ...base, type: 'select_page', pageId: action.pageId, pageTabs: [action.pageId] };
  if (action.type === 'load_preset') return { ...base, type: 'load_preset', presetId: action.presetId };
  if (action.type !== 'presentation') return undefined;
  const { type, ...presentation } = action;
  return { ...base, type, presentation };
}

const LIVE = [...LAYOUT.map((row) => ({ ...row, expected: true })), ...OTHER.map((row) => ({ ...row, expected: false }))]
  .flatMap(({ name, action, expected }) => {
    const compiled = live(action);
    return compiled === undefined ? [] : [{ name, compiled, expected }];
  });

describe('isLayoutAction', () => {
  it.each(LAYOUT)('$name is one', ({ action }) => {
    expect(isLayoutAction(action, INDEX)).toBe(true);
  });

  it.each(OTHER)('$name is none', ({ action }) => {
    expect(isLayoutAction(action, INDEX)).toBe(false);
  });

  it.each(LAYOUT)('$name without an index: $needsIndex means no', ({ action, needsIndex }) => {
    expect(isLayoutAction(action, null)).toBe(needsIndex !== true);
  });

  it.each(LIVE)('the live action of $name has the same answer', ({ compiled, expected }) => {
    expect(isLayoutAction({ type: compiled.type, ...compiled.presentation }, INDEX)).toBe(expected);
  });

  it('over every kind of action, on a panel: exactly the list of the term', () => {
    const names = ACTION_KINDS
      .filter((kind) => isLayoutAction({ ...kind, elementId: 'main.panel' }, INDEX))
      .map((kind) => kind.action ?? kind.type);
    expect(names.sort()).toEqual(['close', 'collapse', 'expand', 'open', 'reset_presentation_state', 'scroll_to', 'select',
      'select_page']);
  });
});
