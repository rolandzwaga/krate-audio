// Presentation actions, `select_page` and the two entry members on whole files (specs/krate-demo-phase12/spec.md SC-010,
// FR-021 to FR-026, FR-059; plan section 3.8, PD19; tasks.md T050). The walk alone is presentation-walk.test.ts's.
// An open panel that covers other elements: SC-005 of Phase 18 (specs/krate-demo-phase18/plan.md section 3.4).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { ruleOf } from '../../src/validator/rules.ts';
import { DEMO_FILES_DIR, demoBytes, exampleContext, oneSegmentFile, presentationContext, readFixtureJson } from '../helpers/demo-files.ts';

type Json = Record<string, unknown>;

const WAIT = { type: 'wait', durationMs: 300 };
const TAIL = { type: 'wait', durationMs: 1000 };
const page = (pageId: string): Json => ({ type: 'select_page', pageId });
const act = (action: string, elementId: string): Json => ({ type: 'presentation', action, elementId });
const reset = { type: 'presentation', action: 'reset_presentation_state' };
const clearAll = { type: 'presentation', action: 'clear_all_highlights' };

/** The findings of a one-segment file: `actions`, then a wait, with `entry` when given. */
function findingsOf(actions: readonly unknown[], entry?: Json, context: ValidationContext = presentationContext()): readonly Finding[] {
  const file = oneSegmentFile([...actions, TAIL], entry === undefined ? undefined : { segment: { entry } });
  return validateDemo(demoBytes(file), context).report.findings;
}

const summary = (findings: readonly Finding[]): readonly string[] => findings.map((f) => `${f.ruleId} ${f.path}`);

/** The file's only finding. */
function only(findings: readonly Finding[]): Finding {
  expect(findings, summary(findings).join(', ')).toHaveLength(1);
  const [f] = findings;
  if (f === undefined) throw new Error('no finding');
  return f;
}

/** The example schema with `change` applied to a copy of the element `id`. */
function schemaWith(id: string, change: (element: Json) => void): unknown {
  const schema = readFixtureJson('example/presentation/schema.json') as { elements: Json[] };
  const element = schema.elements.find((e) => e.id === id);
  if (element === undefined) throw new Error(`no element ${id}`);
  change(element);
  return schema;
}

const action = (i: number, member: string): string => `/segments/0/actions/${String(i)}/${member}`;

describe('SC-010 element_unavailable: tabs', () => {
  const CUTOFF = act('highlight', 'filter.cutoff_control');

  it('an element on a hidden page is refused, naming the tab to select', () => {
    const f = only(findingsOf([CUTOFF]));
    expect(f).toMatchObject({
      ruleId: 'element_unavailable', path: action(0, 'elementId'), value: 'filter.cutoff_control',
      allowed: { values: ['page.filter'] },
    });
    expect(f.message).toContain('filter.cutoff_control');
    expect(f.message).toContain('page.filter');
  });

  it('it is accepted after select_page, after select, and through entry.pageId', () => {
    expect(findingsOf([page('page.filter'), WAIT, CUTOFF])).toEqual([]);
    expect(findingsOf([act('select', 'page.filter'), WAIT, CUTOFF])).toEqual([]);
    expect(findingsOf([CUTOFF], { pageId: 'page.filter' })).toEqual([]);
  });

  it('it is refused again after a reset and after another page', () => {
    expect(summary(findingsOf([page('page.filter'), WAIT, reset, WAIT, CUTOFF]))).toEqual([`element_unavailable ${action(4, 'elementId')}`]);
    expect(summary(findingsOf([page('page.main'), WAIT, CUTOFF], { pageId: 'page.filter' })))
      .toEqual([`element_unavailable ${action(2, 'elementId')}`]);
  });

  // The sub-tab of page.filter as a page of the catalog: from page.main it is nested under another top-level page.
  const nested = (): ValidationContext => {
    const base = presentationContext();
    const authoring = base.snapshot.authoring;
    const [first] = authoring.pages;
    if (first === undefined) throw new Error('no page');
    return { ...base, snapshot: { ...base.snapshot, authoring: { ...authoring, pages: [{ ...first, id: 'main.filter_tab' }, ...authoring.pages] } } };
  };

  it('select_page of a page nested under another top-level page is accepted, and a highlight on it afterwards', () => {
    expect(findingsOf([page('main.filter_tab'), WAIT, CUTOFF], undefined, nested())).toEqual([]);
    expect(findingsOf([CUTOFF], { pageId: 'main.filter_tab' }, nested())).toEqual([]);
  });

  it('a select of the nested tab alone is accepted only when its parent is visible', () => {
    // presentation-api.md: a tab may be selected when its group's parent shows; page.filter, a top-level tab, does.
    expect(findingsOf([act('select', 'main.filter_tab')])).toEqual([]);
    const inPanel = schemaWith('page.filter', (e) => { e.parent = 'env.envelope_panel'; });
    const f = only(findingsOf([act('select', 'main.filter_tab')], undefined, presentationContext({ presentationSchema: inPanel })));
    expect(f).toMatchObject({
      ruleId: 'element_unavailable', path: action(0, 'elementId'), value: 'main.filter_tab',
      allowed: { values: ['env.envelope_panel'] },
    });
  });

  it('a page whose tab sits in a collapsed panel is refused at pageId', () => {
    const inPanel = schemaWith('page.filter', (e) => { e.parent = 'env.envelope_panel'; });
    const f = only(findingsOf([page('page.filter')], undefined, presentationContext({ presentationSchema: inPanel })));
    expect(f).toMatchObject({
      ruleId: 'element_unavailable', path: action(0, 'pageId'), value: 'page.filter', allowed: { values: ['env.envelope_panel'] },
    });
  });
});

describe('SC-010 element_unavailable: panels', () => {
  const ATTACK = act('highlight', 'env.attack_control');
  const refused = (i: number): readonly string[] => [`element_unavailable ${action(i, 'elementId')}`];

  it('an element inside a panel that is collapsed by default is refused, naming the panel to expand', () => {
    const f = only(findingsOf([ATTACK]));
    expect(f).toMatchObject({
      ruleId: 'element_unavailable', path: action(0, 'elementId'), value: 'env.attack_control',
      allowed: { values: ['env.envelope_panel'] },
    });
    expect(f.message).toContain('env.envelope_panel');
  });

  it('it is accepted after expand, after open and through entry.panels', () => {
    expect(findingsOf([act('expand', 'env.envelope_panel'), WAIT, ATTACK])).toEqual([]);
    expect(findingsOf([act('open', 'env.envelope_panel'), WAIT, ATTACK])).toEqual([]);
    expect(findingsOf([ATTACK], { panels: [{ elementId: 'env.envelope_panel', expanded: true }] })).toEqual([]);
  });

  it('it is refused again after collapse, close and a reset', () => {
    for (const undo of [act('collapse', 'env.envelope_panel'), act('close', 'env.envelope_panel'), reset]) {
      expect(summary(findingsOf([act('expand', 'env.envelope_panel'), WAIT, undo, WAIT, ATTACK])), String(undo.action)).toEqual(refused(4));
    }
  });

  it('a member of entry.panels on a page that is not the start page is refused, and accepted when entry.pageId shows its page', () => {
    const onFilterPage = schemaWith('env.envelope_panel', (e) => { e.parent = 'page.filter'; });
    const context = presentationContext({ presentationSchema: onFilterPage });
    const panels = [{ elementId: 'env.envelope_panel', expanded: true }];
    const f = only(findingsOf([], { panels }, context));
    expect(f).toMatchObject({
      ruleId: 'element_unavailable', path: '/segments/0/entry/panels/0/elementId', value: 'env.envelope_panel',
      allowed: { values: ['page.filter'] },
    });
    expect(findingsOf([ATTACK], { pageId: 'page.filter', panels }, context)).toEqual([]);
  });
});

describe('Phase 18 SC-005 element_unavailable: an open panel that covers other elements', () => {
  const PANEL = 'env.envelope_panel';
  const POPUP = 'osc.wave_popup';
  /** The example's snapshot with a relation: the open envelope panel covers the wave popup. */
  const covering = (): ValidationContext => {
    const base = presentationContext();
    const { authoring } = base.snapshot;
    const coveredElements = [{ panelId: PANEL, elementIds: [POPUP] }];
    return { ...base, snapshot: { ...base.snapshot, authoring: { ...authoring, coveredElements } } };
  };

  it('an action on a covered element is refused, naming the panel to collapse', () => {
    const f = only(findingsOf([act('expand', PANEL), WAIT, act('highlight', POPUP)], undefined, covering()));
    expect(f).toMatchObject({
      ruleId: 'element_unavailable', path: action(2, 'elementId'), value: POPUP, allowed: { values: [PANEL] },
      message: 'osc.wave_popup does not show at this point: the open panel env.envelope_panel covers it',
    });
  });

  it('it is accepted with the panel collapsed, and by a snapshot without the relation', () => {
    const steps = [act('expand', PANEL), WAIT, act('collapse', PANEL), WAIT, act('highlight', POPUP)];
    expect(findingsOf(steps, undefined, covering())).toEqual([]);
    expect(findingsOf([act('expand', PANEL), WAIT, act('highlight', POPUP)])).toEqual([]);
  });

  it('the messages for a hidden tab and a collapsed panel stay as they were', () => {
    expect(only(findingsOf([act('highlight', 'filter.cutoff_control')], undefined, covering())).message)
      .toBe('filter.cutoff_control does not show at this point: the tab page.filter is not selected');
    expect(only(findingsOf([act('highlight', 'env.attack_control')], undefined, covering())).message)
      .toBe('env.attack_control does not show at this point: the panel env.envelope_panel is collapsed');
  });
});

describe('SC-010 the entry members', () => {
  it('an entry page that does not exist is unknown_page alone', () => {
    const f = only(findingsOf([], { pageId: 'page.filtr' }));
    expect(f).toMatchObject({
      ruleId: 'unknown_page', path: '/segments/0/entry/pageId', value: 'page.filtr', allowed: { values: ['page.filter', 'page.main'] },
    });
  });

  it('a panel that does not exist is unknown_element, with the nearest elements', () => {
    const f = only(findingsOf([], { panels: [{ elementId: 'env.envelope_panl', expanded: true }] }));
    expect(f).toMatchObject({ ruleId: 'unknown_element', path: '/segments/0/entry/panels/0/elementId', value: 'env.envelope_panl' });
    expect((f.allowed as { values: string[] }).values[0]).toBe('env.envelope_panel');
  });

  it('an element that cannot expand or collapse is unsupported_action, with the actions it allows', () => {
    for (const expanded of [true, false]) {
      const f = only(findingsOf([], { panels: [{ elementId: 'osc.wave_popup', expanded }] }));
      expect(f).toMatchObject({
        ruleId: 'unsupported_action', path: '/segments/0/entry/panels/0/elementId', value: 'osc.wave_popup',
        allowed: { values: ['open', 'close', 'highlight', 'clear_highlight'] },
      });
      expect(f.message).toContain(expanded ? 'expand' : 'collapse');
    }
  });

  it('PD19 a second member of entry.panels for the same element is duplicate_id at the second, with and without a schema', () => {
    const panels = [{ elementId: 'env.envelope_panel', expanded: true }, { elementId: 'env.envelope_panel', expanded: false }];
    const f = only(findingsOf([], { panels }));
    expect(f).toMatchObject({ ruleId: 'duplicate_id', path: '/segments/0/entry/panels/1/elementId', value: 'env.envelope_panel' });
    expect(f.fixHint).toContain('entry.panels');
    expect(summary(findingsOf([], { panels }, exampleContext()))).toEqual([
      'presentation_unavailable /segments/0/entry/panels', 'duplicate_id /segments/0/entry/panels/1/elementId',
    ]);
  });
});

describe('SC-010 pages without a tab', () => {
  const noTab = (): ValidationContext => presentationContext({
    presentationSchema: schemaWith('page.filter', (e) => { e.actions = ['highlight', 'clear_highlight']; }),
  });

  it('select_page and entry.pageId give action_not_supported, with exactly the pages that have a tab', () => {
    const f = only(findingsOf([page('page.filter')], undefined, noTab()));
    expect(f).toMatchObject({
      ruleId: 'action_not_supported', path: action(0, 'pageId'), value: 'page.filter', allowed: { values: ['page.main'] },
    });
    const atEntry = only(findingsOf([], { pageId: 'page.filter' }, noTab()));
    expect(atEntry).toMatchObject({
      ruleId: 'action_not_supported', path: '/segments/0/entry/pageId', value: 'page.filter', allowed: { values: ['page.main'] },
    });
  });

  it('with no page that has a tab, allowed says so', () => {
    const none = presentationContext({ presentationSchema: readFixtureJson('example/presentation-schema.json') });
    const f = only(findingsOf([page('page.filter')], undefined, none));
    expect(f.ruleId).toBe('action_not_supported');
    expect((f.allowed as { description: string }).description).toMatch(/no page/);
  });

  it('a page that does not exist is unknown_page alone, with and without a schema', () => {
    for (const context of [presentationContext(), noTab(), exampleContext()]) {
      expect(summary(findingsOf([page('page.filtr')], undefined, context))).toEqual([`unknown_page ${action(0, 'pageId')}`]);
    }
  });

  it('a schema finding elsewhere in the segment does not hide it', () => {
    expect(summary(findingsOf([page('page.filter'), { type: 'wait' }], undefined, noTab())).toSorted()).toEqual([
      `action_not_supported ${action(0, 'pageId')}`, 'schema_violation /segments/0/actions/1/durationMs',
    ]);
  });
});

describe('SC-010 the other presentation rules', () => {
  it('clear_all_highlights without the capability highlighting is unsupported_action', () => {
    const capabilities = readFixtureJson('example/presentation/capabilities.json') as { capabilities: string[] };
    const without = { ...capabilities, capabilities: capabilities.capabilities.filter((c) => c !== 'highlighting') };
    const f = only(findingsOf([clearAll], undefined, presentationContext({ presentationCapabilities: without })));
    expect(f).toMatchObject({
      ruleId: 'unsupported_action', path: action(0, 'action'), value: 'clear_all_highlights',
      allowed: { values: ['reset_presentation_state'] },
    });
    expect(findingsOf([clearAll])).toEqual([]);
  });

  it('a missing element is unknown_element with a list of valid ones, and nothing else', () => {
    const f = only(findingsOf([act('highlight', 'filter.cutof_control')]));
    expect(f).toMatchObject({ ruleId: 'unknown_element', path: action(0, 'elementId'), value: 'filter.cutof_control' });
    expect((f.allowed as { values: string[] }).values[0]).toBe('filter.cutoff_control');
  });

  it('without a schema every member that needs one is presentation_unavailable, and the hint names both causes', () => {
    const findings = findingsOf(
      [page('page.filter'), WAIT, act('highlight', 'filter.cutoff_control')],
      { pageId: 'page.main', panels: [{ elementId: 'env.envelope_panel', expanded: true }] }, exampleContext(),
    );
    expect([...summary(findings)].sort()).toEqual([
      `presentation_unavailable ${action(0, 'pageId')}`,
      `presentation_unavailable ${action(2, 'action')}`,
      'presentation_unavailable /segments/0/entry/pageId',
      'presentation_unavailable /segments/0/entry/panels',
    ].sort());
    for (const f of findings) {
      expect(f.fixHint).toBe('The snapshot has no presentation schema: it was made before Krate Demo stored one, or the plugin '
        + 'build has no Presentation API. Run `krate-demo metadata` again with a build that has it, or remove the '
        + 'presentation actions.');
    }
  });

  it('FR-021 a state, schema, capabilities, set-state or wait action is refused by the schema', () => {
    for (const name of [
      'set_presentation_state', 'get_presentation_state', 'get_presentation_schema', 'get_presentation_capabilities',
      'wait', 'wait_for_operation',
    ]) {
      for (const bad of [{ type: 'presentation', action: name }, act(name, 'page.main'), { type: name }]) {
        if (bad.type === 'wait') continue; // a timeline wait without a duration is not the point here
        const ids = findingsOf([bad]).map((f) => `${ruleOf(f.ruleId).phase} ${f.severity}`);
        expect(ids.length, JSON.stringify(bad)).toBeGreaterThan(0);
        expect(new Set(ids), JSON.stringify(bad)).toEqual(new Set(['schema error']));
      }
    }
  });

  it('the two new rules are errors of check 9 that need a context', () => {
    for (const id of ['element_unavailable', 'too_many_highlights'] as const) {
      expect(ruleOf(id)).toMatchObject({ severity: 'error', phase: 'semantic', planCheck: 9, constraint: null, needsContext: true });
    }
  });
});

describe('FR-059 the fixture plugin\'s stored schema', () => {
  it('select_page and entry.pageId of both pages validate against the snapshot that names the tabs', () => {
    const file = path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json');
    const snapshot = readSnapshot(file);
    const { presentation } = snapshot;
    if (presentation === undefined) throw new Error('the snapshot has no schema');
    const context: ValidationContext = {
      snapshot,
      snapshotSha256: sha256Hex(fs.readFileSync(file)),
      pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
      presentationSchema: presentation.schema,
      presentationCapabilities: presentation.capabilities,
    };
    const pages = ['main.controls_tab', 'main.about_tab'];
    expect(snapshot.authoring.pages.map((p) => p.id).sort()).toEqual([...pages].sort());
    const reference = { catalog: 'main.about_tab' };
    for (const pageId of pages) {
      const doc = oneSegmentFile([page(pageId), TAIL], {
        segment: { documentationReferences: [reference], entry: { pageId } },
        narration: { references: [reference] },
        top: { pluginId: snapshot.plugin.id, pluginVersion: snapshot.build.pluginVersion },
      });
      expect(summary(validateDemo(demoBytes(doc), context).report.findings), pageId).toEqual([]);
    }
  });
});
