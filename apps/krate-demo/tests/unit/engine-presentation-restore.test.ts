// SC-019, the vitest part: the requests that bring back a captured state (specs/krate-demo-phase12/plan.md section 3.13;
// specs/krate-demo/contracts/presentation-api.md "Capture and restore"; tasks.md T036). The round trips run on the
// scripted plugin, which refuses a change to an element whose page does not show. The last part runs whole attempts: when
// the reset comes, what the log says of it, and what a failed one does (spec.md FR-048, FR-049; tasks.md T070).

import { describe, expect, it } from 'vitest';

import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { restoreRequests } from '../../src/engine/presentation-tracker.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { AttemptResult } from '../../src/engine/segment.ts';
import { systemClock } from '../../src/host/clock.ts';
import type {
  PresentationElement, PresentationSchemaDocument, PresentationStateDocument, StateChange, StateChangeRequest,
} from '../../src/host/presentation-types.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { indexSchema } from '../../src/validator/presentation-state.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import { FAKE_CRASH_EXIT_CODE } from '../helpers/fake-engine-host.ts';
import type { FakeEngineSession } from '../helpers/fake-engine-host.ts';
import { FakePresentation } from '../helpers/fake-presentation.ts';
import type { FakePresentationScript } from '../helpers/fake-presentation.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const tab = (id: string, parent?: string, selected = false): PresentationElement =>
  ({ id, type: 'tab', label: id, actions: ['select'], default: { selected }, ...(parent === undefined ? {} : { parent }) });
const panel = (id: string, parent: string): PresentationElement =>
  ({ id, type: 'panel', label: id, actions: ['expand', 'collapse'], parent });

// Three pages. The mod page has two nested tabs; the shape tab's panel has a section in it.
const ELEMENTS: readonly PresentationElement[] = [
  tab('page.main', undefined, true),
  tab('page.mod'),
  tab('page.about'),
  tab('mod.lfo', 'page.mod', true),
  tab('mod.shape', 'page.mod'),
  panel('main.panel', 'page.main'),
  panel('shape.panel', 'mod.shape'),
  { id: 'shape.section', type: 'section', label: 'More', parent: 'shape.panel', actions: ['expand', 'collapse'] },
];

const schemaOf = (elements: readonly PresentationElement[]): PresentationSchemaDocument => ({
  apiVersion: { major: 1, minor: 0 }, pluginId: 'test.plugin', schemaRevision: 3, schemaGeneration: 2, elements,
  actionTypes: ['select', 'expand', 'collapse'], capabilities: ['tab_selection', 'panel_expansion', 'state_restoration'],
  highlightStyles: [],
});

const select = (elementId: string): StateChange => ({ elementId, property: 'selected', value: true });
const expanded = (elementId: string, value: boolean): StateChange => ({ elementId, property: 'expanded', value });

function openPlugin(schema: PresentationSchemaDocument): FakePresentation {
  const plugin = new FakePresentation({ schema }, { clock: systemClock, sample: () => null, notify: () => undefined });
  plugin.editorOpened();
  return plugin;
}

function answer(plugin: FakePresentation, method: string, request: unknown): unknown {
  return (plugin.handle(method, { request }) as { result: { response: unknown } }).result.response;
}

const capture = (plugin: FakePresentation): PresentationStateDocument =>
  answer(plugin, 'presentation.getState', {}) as PresentationStateDocument;

function send(plugin: FakePresentation, requests: readonly StateChangeRequest[]): void {
  for (const request of requests) {
    expect(answer(plugin, 'presentation.setState', request)).toMatchObject({ status: 'completed' });
  }
}

/** Every `selected` and `expanded`, which is what a restore brings back. */
const kept = (doc: PresentationStateDocument): unknown =>
  Object.entries(doc.state.elements).map(([id, s]) => [id, s.selected, s.expanded]);

describe('restoreRequests', () => {
  it('selects the ancestor tabs before what they show, and the captured selections last', () => {
    const schema = schemaOf(ELEMENTS);
    const plugin = openPlugin(schema);
    send(plugin, [{ changes: [
      select('page.mod'), select('mod.shape'), expanded('shape.panel', true), expanded('shape.section', true),
      select('page.about'),
    ] }]);
    const captured = capture(plugin);
    expect(captured.state.elements['shape.panel']).toMatchObject({ visible: false, expanded: true });

    expect(restoreRequests(indexSchema(schema), captured)).toEqual([{
      changes: [
        select('page.main'), expanded('main.panel', false),
        select('page.mod'), select('mod.shape'), expanded('shape.panel', true), expanded('shape.section', true),
        select('mod.shape'), select('page.about'),
      ],
      schemaRevision: 3,
      schemaGeneration: 2,
    }]);
  });

  it('selects the page of a hidden nested tab before that tab', () => {
    const schema = schemaOf(ELEMENTS.filter((e) => e.type === 'tab'));
    const plugin = openPlugin(schema);
    send(plugin, [{ changes: [select('page.mod'), select('mod.shape'), select('page.about')] }]);
    expect(restoreRequests(indexSchema(schema), capture(plugin)).flatMap((r) => r.changes))
      .toEqual([select('page.mod'), select('mod.shape'), select('page.about')]);
  });

  it.each<[string, readonly StateChange[]]>([
    ['a page and an expanded panel', [expanded('main.panel', true), select('page.about')]],
    ['a nested tab that shows', [select('page.mod'), select('mod.shape')]],
    ['a nested tab and an expanded panel, both hidden',
      [select('page.mod'), select('mod.shape'), expanded('shape.panel', true), expanded('shape.section', true),
        select('page.main')]],
    ['an expanded panel under a nested tab that is not selected',
      [select('page.mod'), select('mod.shape'), expanded('shape.panel', true), select('mod.lfo'), select('page.about')]],
  ])('brings back %s, after a reset and from another state', (_, changes) => {
    const schema = schemaOf(ELEMENTS);
    const plugin = openPlugin(schema);
    send(plugin, [{ changes }]);
    const captured = capture(plugin);
    const requests = restoreRequests(indexSchema(schema), captured);

    answer(plugin, 'presentation.resetState', {});
    expect(kept(capture(plugin))).not.toEqual(kept(captured));
    send(plugin, requests);
    expect(kept(capture(plugin))).toEqual(kept(captured));

    const other = [select('page.main'), expanded('main.panel', captured.state.elements['main.panel']?.expanded !== true)];
    send(plugin, [{ changes: other }]);
    expect(kept(capture(plugin))).not.toEqual(kept(captured));
    send(plugin, requests);
    expect(kept(capture(plugin))).toEqual(kept(captured));
  });

  it('puts at most 64 changes in a request and keeps their order over the split', () => {
    const panels = (page: string): PresentationElement[] =>
      Array.from({ length: 40 }, (_, i) => panel(`${page}.panel_${String(i)}`, page));
    const schema = schemaOf([
      tab('page.main', undefined, true), tab('page.one'), tab('page.two'), ...panels('page.one'), ...panels('page.two'),
    ]);
    const plugin = openPlugin(schema);
    for (const page of ['page.one', 'page.two']) {
      send(plugin, [{ changes: [select(page), ...panels(page).map((p) => expanded(p.id, true))] }]);
    }
    const captured = capture(plugin);
    const requests = restoreRequests(indexSchema(schema), captured);
    // 80 panels, the two pages above them, and the captured page.
    expect(requests.map((r) => r.changes.length)).toEqual([64, 19]);
    expect(requests[1]?.changes.at(-1)).toEqual(select('page.two'));

    answer(plugin, 'presentation.resetState', {});
    send(plugin, requests);
    expect(kept(capture(plugin))).toEqual(kept(captured));
  });

  it('asks for nothing when there is nothing to bring back', () => {
    const schema = schemaOf([{ id: 'main.cutoff', type: 'control', label: 'Cutoff', actions: ['highlight'] }]);
    expect(restoreRequests(indexSchema(schema), capture(openPlugin(schema)))).toEqual([]);
  });
});

describe('the reset at the end of an attempt', () => {
  const temp = useTempDir('krate-demo-p12-restore-');
  const track = useEngineHarness();

  const SCHEMA = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
  const LIVE = { presentationSchema: SCHEMA, presentationCapabilities: readFixtureJson('example/presentation/capabilities.json') };
  /** A note that sounds when a case ends the take early. */
  const DEMO = oneSegmentFile([
    { type: 'midi', action: 'play_note', note: 48, velocity: 100, durationMs: 900 },
    { type: 'wait', durationMs: 3000 },
  ], { segment: { entry: { pageId: 'page.filter' } } });

  interface Ran { readonly rc: TestRunContext; readonly fake: FakeEngineSession; readonly attempt: AttemptResult;
    readonly log: ExecutionLog }

  /** One attempt. `each` runs after every step of the clock; `onReset` scripts the reset that is not an initial step. */
  async function attempt(overrides: RunContextOverrides = {}, each?: (rc: TestRunContext) => void,
    onReset?: FakePresentationScript): Promise<Ran> {
    let resets = 0;
    const rc = track(await makeRunContext(temp.path, { demo: DEMO, snapshot: exampleSnapshot(), live: LIVE,
      cfg: { retries: 0 }, ...overrides, host: { presentation: { schema: SCHEMA, script: (call) => {
        if (call.method === 'presentation.resetState') resets += 1;
        return call.method === 'presentation.resetState' && resets === 2 ? onReset : undefined;
      } }, ...overrides.host } }));
    await prepareTestRun(rc);
    const result = await driveEngine(runSegmentWithRetries(rc.ctx, 0), () => each?.(rc));
    const [fake] = rc.host.sessions;
    const [first] = result.attempts;
    if (fake === undefined || first === undefined || first.log === null) throw new Error('no session, attempt or log');
    return { rc, fake, attempt: first, log: first.log };
  }

  const recorded = (rc: TestRunContext): string[] => rc.ctx.pm.entries().map((e) => e.path)
    .filter((p) => p === expectedPath('screen-recording', 'intro') || p === expectedPath('plugin-audio', 'intro'));

  const resetWarnings = (rc: TestRunContext): string[] =>
    rc.ctx.warnings.flatMap((w) => (w.name === 'presentation_reset_failed' ? [w.message] : []));

  const abortWhileRecording = (rc: TestRunContext): void => {
    if (rc.capture.status().state === 'recording') rc.ctx.control.requestAbort('the test');
  };

  it.each<[string, RunContextOverrides, ((rc: TestRunContext) => void) | undefined, AttemptResult['outcome']]>([
    ['success', {}, undefined, 'completed'],
    ['a failure', { capture: { attempts: [{ fail: { at: 'recording', category: 'recorder_stalled' } }] } }, undefined, 'failed'],
    ['an abort', {}, abortWhileRecording, 'aborted'],
  ])('comes on %s after the notes are released and the loop has stopped, and before the editor closes',
    async (_, overrides, each, outcome) => {
      const { fake, attempt: { outcome: ended }, log } = await attempt(overrides, each);
      expect(ended).toBe(outcome);
      expect(log.cleanup.presentationReset).toMatchObject({ result: 'ok' });
      // The attempt entered on another page than the default; the captured state is the new editor's.
      expect(log.presentation?.verifiedState?.selected).toContain('page.filter');
      expect(log.presentation?.capturedState?.selected).toContain('page.main');
      expect(log.presentation?.restoredState).toEqual(log.presentation?.capturedState);

      const sent = fake.received.map((m) => m.method);
      const reset = sent.lastIndexOf('presentation.resetState');
      expect(sent.lastIndexOf('process.start')).toBeLessThan(sent.indexOf('transport.panic'));
      expect(sent.indexOf('transport.panic')).toBeLessThan(reset);
      expect(sent.lastIndexOf('process.stop')).toBeLessThan(reset);
      expect(sent.indexOf('process.stop')).toBeGreaterThan(-1);
      expect(sent.filter((m) => m === 'editor.close')).toHaveLength(1);
      expect(sent.indexOf('editor.close')).toBeGreaterThan(reset);
      expect(sent.filter((m) => m === 'presentation.resetState')).toHaveLength(2); // step 5 and this one
    });

  it('a failed one after a completed take: a warning, the recording is kept, the session is closed', async () => {
    const { rc, fake, attempt: ran, log } = await attempt({}, undefined, { transportFails: true });
    expect(ran.outcome).toBe('completed');
    expect(recorded(rc)).toHaveLength(2);
    expect(log.cleanup.presentationReset).toMatchObject({ result: 'failed',
      detail: expect.stringContaining('presentation_transport_failed') as string });
    expect(resetWarnings(rc)).toEqual([expect.stringContaining('presentation_transport_failed')]);
    expect(log.warnings.map((w) => w.name)).toEqual(['presentation_reset_failed']);
    expect(fake.received.map((m) => m.method)).toContain('editor.close');
    expect(ran.sessionEnded).toBe(true);
    expect(fake.exited).toBe(true);
  });

  it('a restore that the plugin refuses counts as failed too', async () => {
    let changes = 0;
    const { rc, attempt: ran, log } = await attempt({ host: { presentation: { schema: SCHEMA, script: (call) => {
      if (call.method !== 'presentation.setState') return undefined;
      changes += 1; // the first is step 6
      return changes === 2 ? { refuse: { code: 'action_execution_failed', message: 'scripted refusal' } } : undefined;
    } } } });
    expect(ran.outcome).toBe('completed');
    expect(recorded(rc)).toHaveLength(2);
    expect(log.cleanup.presentationReset).toMatchObject({ result: 'failed',
      detail: expect.stringContaining('scripted refusal') as string });
    expect(resetWarnings(rc)).toHaveLength(1);
    expect(ran.sessionEnded).toBe(true);
  });

  it('a failed one after a failed take: one warning, the session is closed at once', async () => {
    const { rc, fake, attempt: ran, log } = await attempt(
      { capture: { attempts: [{ fail: { at: 'finish', category: 'ui_not_updating' } }] } }, undefined, { transportFails: true });
    expect(ran.failure).toMatchObject({ category: 'capture_failed', reason: 'ui_not_updating' });
    expect(log.cleanup.presentationReset).toMatchObject({ result: 'failed' });
    expect(log.cleanup.editorClosed.result).toBe('skipped');
    expect(resetWarnings(rc)).toHaveLength(1);
    expect(ran.sessionEnded).toBe(true);
    expect(fake.exited).toBe(true);
  });

  it('is skipped when the editor never opened', async () => {
    const closed = await attempt({ host: { presentation: { schema: SCHEMA }, editorOpenError: true } });
    expect(closed.log.cleanup.presentationReset).toEqual({ result: 'skipped', at: null });
    expect(closed.log.presentation?.restoredState).toBeUndefined();
    expect(resetWarnings(closed.rc)).toEqual([]);
  });

  it('is skipped when the host is gone', async () => {
    const { rc, log } = await attempt({}, ({ capture, host: { sessions: [session] } }) => {
      if (capture.status().state === 'recording' && session?.exited === false) session.process.exitWith(FAKE_CRASH_EXIT_CODE);
    });
    expect(log.category).toBe('host_failed');
    expect(log.cleanup.presentationReset).toEqual({ result: 'skipped', at: null });
    expect(log.presentation?.restoredState).toBeUndefined();
    expect(resetWarnings(rc)).toEqual([]);
  });

  it('is not_applicable without the API', async () => {
    const plain = oneSegmentFile([{ type: 'wait', durationMs: 1000 }]);
    const rc = track(await makeRunContext(temp.path, { demo: plain, snapshot: exampleSnapshot() }));
    await prepareTestRun(rc);
    const result = await driveEngine(runSegmentWithRetries(rc.ctx, 0));
    expect(result.outcome).toBe('completed');
    expect(result.attempts[0]?.log?.cleanup.presentationReset).toBe('not_applicable');
  });
});
