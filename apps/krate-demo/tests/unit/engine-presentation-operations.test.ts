// SC-014, SC-015, SC-019 (the operations without a segment): the initial steps 2 to 8, one issued action, and the reset
// with its restore, against the scripted plugin (specs/krate-demo-phase12/plan.md sections 3.12 and 3.13; tasks.md T052).
// Every request is checked against the contract schemas. The clock is vitest's; no pipe and no host process is involved.

import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import type { CompiledSegment, LiveAction } from '../../src/engine/compile.ts';
import { EngineError } from '../../src/engine/errors.ts';
import { issueAction, resetAndRestore, runInitialSteps } from '../../src/engine/presentation.ts';
import type { ActionEnd, InitialState, PresentationIo, StepName } from '../../src/engine/presentation.ts';
import { systemClock } from '../../src/host/clock.ts';
import { HostAdapterError } from '../../src/host/errors.ts';
import { createPresentationApi } from '../../src/host/presentation-api.ts';
import type { PresentationLink } from '../../src/host/presentation-api.ts';
import type {
  ContractError, PresentationElement, PresentationSchemaDocument, PresentationStateDocument, PresentationStateProperty,
} from '../../src/host/presentation-types.ts';
import { loadProtocolValidators } from '../../src/host/schemas.ts';
import { indexSchema } from '../../src/validator/presentation-state.ts';
import type { FakePresentationAnswer } from '../helpers/fake-host-core.ts';
import { FakePresentation } from '../helpers/fake-presentation.ts';
import type { FakePresentationScript } from '../helpers/fake-presentation.ts';

// ---- The plugin ------------------------------------------------------------------------------------------------------

const tab = (id: string, parent?: string, selected = false): PresentationElement =>
  ({ id, type: 'tab', label: id, actions: ['select'], default: { selected }, ...(parent === undefined ? {} : { parent }) });
const panel = (id: string, parent: string): PresentationElement =>
  ({ id, type: 'panel', label: id, actions: ['open', 'close', 'expand', 'collapse'], parent });

const SCHEMA: PresentationSchemaDocument = {
  apiVersion: { major: 1, minor: 0 }, pluginId: 'scripted_synth', schemaRevision: 3, schemaGeneration: 2,
  elements: [
    tab('page.main', undefined, true),
    tab('page.mod'),
    tab('mod.lfo', 'page.mod', true),
    tab('mod.shape', 'page.mod'),
    panel('main.panel', 'page.main'),
    panel('main.extra', 'page.main'),
    panel('shape.panel', 'mod.shape'),
    { id: 'main.popup', type: 'popup', label: 'Wave', parent: 'page.main', actions: ['open', 'close'] },
    { id: 'main.cutoff', type: 'control', label: 'Cutoff', parent: 'page.main', actions: ['highlight', 'clear_highlight'] },
    { id: 'main.tip', type: 'tooltip', label: 'Help', parent: 'main.cutoff', actions: ['show_tooltip', 'hide_tooltip'] },
    { id: 'main.list', type: 'scroll_container', label: 'List', parent: 'page.main', actions: [] },
    { id: 'main.first', type: 'region', label: 'First', parent: 'main.list', actions: ['scroll_to'] },
    { id: 'main.last', type: 'region', label: 'Last', parent: 'main.list', actions: ['scroll_to'] },
  ],
  actionTypes: ['select', 'open', 'close', 'expand', 'collapse', 'highlight', 'clear_highlight', 'show_tooltip',
    'hide_tooltip', 'scroll_to'],
  capabilities: ['tab_selection', 'popup_control', 'panel_expansion', 'highlighting', 'tooltip_control',
    'scroll_to_element', 'state_inspection', 'state_restoration'],
  highlightStyles: ['demo_focus'],
};
const INDEX = indexSchema(SCHEMA);
const IDENTITY = { pluginId: 'scripted_synth', schemaRevision: 3, schemaGeneration: 2 };
const GUARDS = { schemaRevision: 3, schemaGeneration: 2 };

const select = (elementId: string): object => ({ elementId, property: 'selected', value: true });
const expand = (elementId: string): object => ({ elementId, property: 'expanded', value: true });

// ---- The rig ---------------------------------------------------------------------------------------------------------

/** What the wire does with a call: `error` and `answer` instead of the plugin, `delayMs` after its answer. */
interface Wire { readonly error?: Error; readonly answer?: FakePresentationAnswer; readonly delayMs?: number }

/** Both are asked with the call's index, from 0. */
interface RigOptions {
  readonly schema?: PresentationSchemaDocument;
  readonly script?: (index: number) => FakePresentationScript | undefined;
  readonly wire?: (index: number) => Wire | undefined;
}

interface Rig {
  readonly plugin: FakePresentation;
  readonly io: PresentationIo;
  /** Since the last `take`: each call as its method without the prefix and its request (a wait's parameters), and
   *  `['sample']` for a sample query. */
  readonly take: () => (readonly [string, unknown?])[];
}

const SAMPLE = 48_000;

function openRig({ schema = SCHEMA, script, wire }: RigOptions = {}): Rig {
  const validators = loadProtocolValidators();
  let calls: (readonly [string, unknown?])[] = [];
  let count = 0;
  const plugin = new FakePresentation({ schema }, { clock: systemClock, sample: () => null, notify: () => undefined });
  plugin.editorOpened();
  const link = {
    capabilities: { hostVersion: '0.3.0', presentation: { rung: 2 } },
    call: async (method: string, params: { readonly request?: unknown }): Promise<unknown> => {
      const index = count;
      count += 1;
      expect(validators.validateRequest({ jsonrpc: '2.0', protocol: 1, id: index + 1, method, params }))
        .toMatchObject({ ok: true });
      calls.push([method.replace('presentation.', ''), params.request ?? params]);
      const { error, answer: given, delayMs } = wire?.(index) ?? {};
      if (error !== undefined) throw error;
      plugin.script = () => script?.(index);
      const answer = given ?? await plugin.handle(method, params);
      if (delayMs !== undefined) {
        await new Promise<void>((resolve) => {
          systemClock.setTimeout(resolve, delayMs);
        });
      }
      if (answer === 'none') throw new Error('the rig needs an answer');
      if ('error' in answer) throw new HostAdapterError(answer.error, `${method} failed`);
      return answer.result;
    },
  } as PresentationLink;
  return {
    plugin,
    io: {
      api: createPresentationApi(link), clock: systemClock, index: INDEX, identity: IDENTITY,
      sampleNow: () => {
        calls.push(['sample']);
        return Promise.resolve(SAMPLE);
      },
    },
    take: () => {
      const taken = calls;
      calls = [];
      return taken;
    },
  };
}

const methods = (calls: readonly (readonly [string, unknown?])[]): string[] => calls.map(([method]) => method);

/** Runs the timers for `ms` and gives what `promise` resolved with by then, or `pending`. */
async function within<T>(promise: Promise<T>, ms: number): Promise<T | 'pending'> {
  const seen: { value: T | 'pending' } = { value: 'pending' };
  void promise.then((value) => {
    seen.value = value;
  });
  await vi.advanceTimersByTimeAsync(ms);
  return seen.value;
}

async function settled<T>(promise: Promise<T>, ms = 0): Promise<T> {
  const value = await within(promise, ms);
  if (value === 'pending') throw new Error(`not settled after ${String(ms)} ms`);
  return value;
}

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(() => {
  vi.useRealTimers();
});

const REFUSAL: ContractError = { code: 'element_unavailable', message: 'The plugin says no.', reason: 'not_now' };
const REFUSED = { code: 'element_unavailable', reason: 'not_now' };
/** The engine's own reasons travel under one code (PD11). */
const own = (reason: string): object => ({ code: 'action_execution_failed', reason });
/** A request refused as a whole: the document has no operation identifier. */
const WHOLE: FakePresentationAnswer = { result: { response: { apiVersion: { major: 1, minor: 0 }, error: REFUSAL } } };

/** The script of the call at `index` alone. */
const at = (index: number, script: FakePresentationScript): RigOptions =>
  ({ script: (i) => (i === index ? script : undefined) });
/** What the wire does with the call at `index` alone. */
const wireAt = (index: number, wire: Wire): RigOptions => ({ wire: (i) => (i === index ? wire : undefined) });

// ---- Steps 2 to 8 ----------------------------------------------------------------------------------------------------

function segmentWith(entry: Partial<CompiledSegment['entry']> = {}): CompiledSegment {
  return {
    id: 'intro', index: 4, startTimeMs: 0, actionCount: 0, durationMs: 1000, durationSamples: SAMPLE, transitions: [],
    spans: [], midi: [], live: [], markers: [], entry: { parameters: [], ...entry },
  } as unknown as CompiledSegment;
}

const FULL = segmentWith({
  page: { pageId: 'mod.shape', tabs: ['page.mod', 'mod.shape'] },
  panels: [{ elementId: 'shape.panel', expanded: true }],
});

const NAMES: readonly StepName[] =
  ['discover_schema', 'query_state', 'clear_highlights', 'close_popups', 'select_page', 'set_panels', 'verify'];

describe('runInitialSteps', () => {
  it('makes the calls of steps 2 to 8 in order, with the validated revision and generation', async () => {
    const { plugin, io, take } = openRig();
    plugin.change('main.popup', 'open', true);
    const state = await settled(runInitialSteps(io, FULL));
    const wait = (operationId: number): unknown => ['waitForOperation', { operationId, timeoutMs: 5000 }];
    expect(take()).toEqual([
      ['getSchema', {}],
      ['getState', {}],
      ['clearAllHighlights', {}], wait(1),
      ['resetState', {}], wait(2),
      ['setState', { changes: [select('page.mod'), select('mod.shape')], ...GUARDS }], wait(3),
      ['setState', { changes: [expand('shape.panel')], ...GUARDS }], wait(4),
      ['getState', {}],
    ]);
    expect(state.failure).toBeNull();
    expect(state.steps.map((s) => [s.name, s.result])).toEqual(NAMES.map((name) => [name, 'ok']));
    for (const step of state.steps) expect(step.at).toMatch(/^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z$/);
    expect(state.capturedState?.state.elements['main.popup']?.open).toBe(true);
    expect(state.verifiedState?.state.elements).toMatchObject({
      'main.popup': { open: false }, 'mod.shape': { selected: true }, 'shape.panel': { expanded: true },
    });
  });

  it.each<[string, Partial<CompiledSegment['entry']>]>([['no entry member', {}], ['an empty panel list', { panels: [] }]])(
    'records steps 6 and 7 as not_requested with %s', async (_, entry) => {
      const { io, take } = openRig();
      const state = await settled(runInitialSteps(io, segmentWith(entry)));
      expect(methods(take())).not.toContain('setState');
      expect(state.failure).toBeNull();
      expect(state.steps.filter((s) => s.result !== 'ok')).toEqual([
        { name: 'select_page', at: null, result: 'not_requested' },
        { name: 'set_panels', at: null, result: 'not_requested' },
      ]);
    });

  it('records all seven as not_supported without the API, and asks for nothing', async () => {
    const { io, take } = openRig();
    const state = await settled(runInitialSteps({ ...io, index: null, identity: null }, FULL));
    expect(take()).toEqual([]);
    expect(state).toEqual({
      steps: NAMES.map((name) => ({ name, at: null, result: 'not_supported' })),
      capturedState: null, verifiedState: null, failure: null,
    });
  });

  interface Step {
    readonly name: StepName;
    /** Of its request among the calls for FULL. */
    readonly index: number;
    readonly path: string;
    readonly action: string;
    readonly elementId?: string;
  }
  const DISCOVER: Step = { name: 'discover_schema', index: 0, path: '/segments/4', action: 'get_presentation_schema' };
  /** The steps that start an operation; each has its wait right after its request. */
  const STARTING: readonly Step[] = [
    { name: 'clear_highlights', index: 2, path: '/segments/4', action: 'clear_all_highlights' },
    { name: 'close_popups', index: 4, path: '/segments/4', action: 'reset_presentation_state' },
    { name: 'select_page', index: 6, path: '/segments/4/entry/pageId', action: 'set_presentation_state',
      elementId: 'mod.shape' },
    { name: 'set_panels', index: 8, path: '/segments/4/entry/panels/0', action: 'set_presentation_state',
      elementId: 'shape.panel' },
  ];
  const QUERIES: readonly Step[] = [
    DISCOVER,
    { name: 'query_state', index: 1, path: '/segments/4', action: 'get_presentation_state' },
    { name: 'verify', index: 10, path: '/segments/4', action: 'get_presentation_state' },
  ];

  function expectFailure(state: InitialState, step: Step, contractError: object, text: string): void {
    const { name, path, action, elementId } = step;
    const { failure, steps } = state;
    expect(failure).toEqual({
      category: 'entry_state_failed', path, message: expect.stringContaining(name) as string, contractError,
      presentation: { action, ...(elementId === undefined ? {} : { elementId }) },
    });
    expect(failure?.message).toContain(text);
    const failedAt = NAMES.indexOf(name);
    expect(steps.map((s) => [s.name, s.result])).toEqual(
      NAMES.map((n, i) => [n, i < failedAt ? 'ok' : i === failedAt ? 'failed' : 'not_reached']));
    expect(steps[failedAt]).toMatchObject({ detail: failure?.message, at: expect.any(String) as string });
    for (const later of steps.slice(failedAt + 1)) expect(later.at).toBeNull();
    expect(state.capturedState === null).toBe(failedAt <= 1);
  }

  it.each([...QUERIES, ...STARTING])('$name: a contract error in the first answer', async (step) => {
    const { io, take } = openRig(at(step.index, { refuse: REFUSAL }));
    expectFailure(await settled(runInitialSteps(io, FULL)), step, REFUSED, 'The plugin says no.');
    // An operation that failed at once is waited for like any other; nothing follows it.
    expect(take()).toHaveLength(step.index + (STARTING.includes(step) ? 2 : 1));
  });

  it.each(STARTING)('$name: refused as a whole', async (step) => {
    const { io, take } = openRig(wireAt(step.index, { answer: WHOLE }));
    expectFailure(await settled(runInitialSteps(io, FULL)), step, REFUSED, 'The plugin says no.');
    expect(take()).toHaveLength(step.index + 1);
  });

  it.each(STARTING)('$name: a contract error in the operation\'s record', async (step) => {
    const { io } = openRig(at(step.index, { delayMs: 20, end: REFUSAL }));
    expectFailure(await settled(runInitialSteps(io, FULL), 20), step, REFUSED, 'The plugin says no.');
  });

  it.each([...QUERIES, ...STARTING])('$name: the transport fails', async (step) => {
    const { io } = openRig(at(step.index, { transportFails: true }));
    expectFailure(await settled(runInitialSteps(io, FULL)), step, own('transport_failed'), 'presentation_transport_failed');
  });

  it.each(STARTING)('$name: not ended after 5000 ms', async (step) => {
    const { io } = openRig(at(step.index, { end: 'never' }));
    const run = runInitialSteps(io, FULL);
    expect(await within(run, 4999)).toBe('pending');
    expectFailure(await settled(run, 1), step, own('completed_late'), '5000 ms');
  });

  it.each([
    ['pluginId', { ...IDENTITY, pluginId: 'other_synth' }],
    ['schemaRevision', { ...IDENTITY, schemaRevision: 1 }],
    ['schemaGeneration', { ...IDENTITY, schemaGeneration: 1 }],
  ])('discover_schema: another %s than the validated one', async (member, identity) => {
    const { io } = openRig();
    const state = await settled(runInitialSteps({ ...io, index: INDEX, identity }, FULL));
    expectFailure(state, DISCOVER, { code: 'schema_revision_mismatch' }, member);
  });

  it('discover_schema: the plugin no longer offers the API', async () => {
    const { io, plugin } = openRig();
    plugin.unsupported = 'no_interface';
    expectFailure(await settled(runInitialSteps(io, FULL)), DISCOVER, { code: 'schema_revision_mismatch' }, 'no longer');
  });

  it.each<[string, readonly string[], object]>([
    // The page of the second does not show, so it fails while the changes are applied.
    ['while the changes are applied', ['main.panel', 'shape.panel', 'main.extra'],
      { path: '/segments/4/entry/panels/1', contractError: { code: 'element_unavailable' },
        presentation: { elementId: 'shape.panel' } }],
    // Nothing is applied then; the two valid ones before it are not to blame.
    ['before any is applied', ['main.panel', 'main.extra', 'main.gone'],
      { path: '/segments/4/entry/panels/2', contractError: { code: 'unknown_element' },
        presentation: { elementId: 'main.gone' } }],
  ])('set_panels: names the panel that failed %s, with its own error', async (_, ids, failure) => {
    const seg = segmentWith({ panels: ids.map((elementId) => ({ elementId, expanded: true })) });
    expect((await settled(runInitialSteps(openRig().io, seg))).failure).toMatchObject(failure);
  });

  it.each<[string, CompiledSegment, number, string]>([
    ['the page', segmentWith({ page: { pageId: 'page.mod', tabs: ['page.mod'] } }), 6,
      'page.mod: selected is false, expected true'],
    ['a panel', FULL, 8, 'shape.panel: expanded is false, expected true'],
    ['the reset', segmentWith(), 4, 'main.popup: open is true, expected false'],
  ])('verify: %s completed but the state disagrees', async (_, seg, index, text) => {
    const { io, plugin } = openRig(at(index, { applies: false }));
    plugin.change('main.popup', 'open', true);
    const state = await settled(runInitialSteps(io, seg));
    expect(state.failure).toMatchObject({ category: 'entry_state_failed', path: '/segments/4',
      contractError: own('state_disagrees'), presentation: { action: 'get_presentation_state' } });
    expect(state.failure?.message).toContain(text);
    expect(state.steps.at(-1)).toMatchObject({ name: 'verify', result: 'failed' });
    expect(state.verifiedState).not.toBeNull();
  });

  it.each([0, 3, 10])('rejects when the host fails at call %i', async (index) => {
    const error = new HostAdapterError('host_crashed', 'gone');
    await expect(runInitialSteps(openRig(wireAt(index, { error })).io, FULL)).rejects.toBe(error);
  });
});

// ---- One action ------------------------------------------------------------------------------------------------------

const PATH = '/segments/4/actions/7';
const live = (more: Partial<LiveAction>): LiveAction =>
  ({ path: PATH, type: 'presentation', atMs: 0, sample: 0, timingClass: 'must_complete', ...more });
type Presentation = NonNullable<LiveAction['presentation']>;
const act = (action: Presentation['action'], elementId?: string): LiveAction =>
  live({ presentation: { action, ...(elementId === undefined ? {} : { elementId }) } });

const SELECT_PAGE = live({ type: 'select_page', pageId: 'mod.shape', pageTabs: ['page.mod', 'mod.shape'] });
const POPUP = act('open', 'main.popup');
const RESET = act('reset_presentation_state');
const HIGHLIGHT = live({ timingClass: 'concurrent',
  presentation: { action: 'highlight', elementId: 'main.cutoff', arguments: { style: 'demo_focus', durationMs: 900 } } });
const CLEAR_ALL = live({ timingClass: 'concurrent', presentation: { action: 'clear_all_highlights' } });

function failed(end: ActionEnd): Extract<ActionEnd, { kind: 'failed' }> {
  if (end.kind !== 'failed') throw new Error(`the action ended ${end.kind}`);
  return end;
}

describe('issueAction', () => {
  it.each<[string, LiveAction, readonly [string, unknown]]>([
    ['select_page, the outermost tab first', SELECT_PAGE,
      ['setState', { changes: [select('page.mod'), select('mod.shape')], ...GUARDS, timeoutMs: 300 }]],
    ['an element action', POPUP,
      ['performAction', { elementId: 'main.popup', action: 'open', ...GUARDS, timeoutMs: 300 }]],
    ['a highlight with its arguments', HIGHLIGHT, ['performAction', { elementId: 'main.cutoff', action: 'highlight',
      arguments: { style: 'demo_focus', durationMs: 900 }, ...GUARDS, timeoutMs: 300 }]],
    ['clear_all_highlights', CLEAR_ALL, ['clearAllHighlights', { timeoutMs: 300 }]],
    ['reset_presentation_state', RESET, ['resetState', { timeoutMs: 300 }]],
  ])('sends one request for %s, in the call itself', async (_, action, request) => {
    const { io, take } = openRig();
    const running = issueAction(io, action, 300);
    expect(take()).toEqual([request]);
    expect(await settled(running.ended)).toMatchObject({ kind: 'completed' });
    expect(methods(take())).not.toContain(request[0]);
  });

  it('waits also after a terminal first answer, then reads the sample, then queries the state', async () => {
    const { io, take } = openRig();
    const end = await settled(issueAction(io, POPUP, 300).ended);
    expect(take().slice(1)).toEqual([
      ['waitForOperation', { operationId: 1, timeoutMs: 300 }], ['sample'], ['getState', { elementIds: ['main.popup'] }],
    ]);
    expect(end).toMatchObject({ kind: 'completed', completionSample: SAMPLE, record: { operationId: 1, status: 'completed' },
      checkedState: { state: { elements: { 'main.popup': { open: true } } } } });
  });

  it('queries no state for a concurrent action', async () => {
    const { io, take } = openRig();
    const end = await settled(issueAction(io, HIGHLIGHT, 300).ended);
    expect(methods(take())).toEqual(['performAction', 'waitForOperation', 'sample']);
    expect(end).toMatchObject({ kind: 'completed', completionSample: SAMPLE, checkedState: null });
  });

  it.each<[string, LiveAction, unknown]>([
    ['the page\'s tabs', SELECT_PAGE, { elementIds: ['page.mod', 'mod.shape'] }],
    ['the element and its scroll container', act('scroll_to', 'main.last'), { elementIds: ['main.last', 'main.list'] }],
    ['every element for a reset', RESET, {}],
  ])('queries %s', async (_, action, request) => {
    const { io, take } = openRig();
    await settled(issueAction(io, action, 300).ended);
    expect(take().at(-1)).toEqual(['getState', request]);
  });

  it('shows the identifier after the first answer and the end once it has ended; the time counts from the issue', async () => {
    const { io, take } = openRig({ ...at(0, { delayMs: 200 }), ...wireAt(0, { delayMs: 40 }) });
    const running = issueAction(io, HIGHLIGHT, 299.5);
    expect(running).toMatchObject({ action: HIGHLIGHT, operationId: null, end: null });
    await vi.advanceTimersByTimeAsync(40);
    expect(running).toMatchObject({ operationId: 1, end: null });
    // The contract's times are whole: the plugin gets no more than there is, the wait no less.
    expect(take()).toMatchObject([
      ['performAction', { timeoutMs: 299 }], ['waitForOperation', { operationId: 1, timeoutMs: 260 }]]);
    await vi.advanceTimersByTimeAsync(160);
    expect(running.end).toMatchObject({ kind: 'completed' });
    expect(await running.ended).toBe(running.end);
  });

  it.each<[string, LiveAction, string, (readonly [string, PresentationStateProperty])?]>([
    ['select', act('select', 'page.mod'), 'page.mod: selected'],
    ['select_page', SELECT_PAGE, 'page.mod: selected'],
    ['open a popup', POPUP, 'main.popup: open'],
    ['close a popup', act('close', 'main.popup'), 'main.popup: open', ['main.popup', 'open']],
    ['open a panel', act('open', 'main.panel'), 'main.panel: expanded'],
    ['close a panel', act('close', 'main.panel'), 'main.panel: expanded', ['main.panel', 'expanded']],
    ['expand', act('expand', 'main.panel'), 'main.panel: expanded'],
    ['collapse', act('collapse', 'main.panel'), 'main.panel: expanded', ['main.panel', 'expanded']],
    ['show_tooltip', act('show_tooltip', 'main.tip'), 'main.tip: tooltipVisible'],
    ['hide_tooltip', act('hide_tooltip', 'main.tip'), 'main.tip: tooltipVisible', ['main.tip', 'tooltipVisible']],
    ['reset', RESET, 'main.popup: open', ['main.popup', 'open']],
  ])('%s: completes when the state agrees, fails when it disagrees', async (_, action, text, before) => {
    const issue = async (applies: boolean): Promise<ActionEnd> => {
      const { io, plugin } = openRig(at(0, { applies }));
      if (before !== undefined) plugin.change(before[0], before[1], true);
      return settled(issueAction(io, action, 300).ended);
    };
    expect(await issue(true)).toMatchObject({ kind: 'completed' });
    const { failure, completionSample, record, checkedState } = failed(await issue(false));
    expect(failure).toMatchObject({ category: 'action_failed', path: PATH, contractError: own('state_disagrees') });
    expect(failure.message).toContain(text);
    expect(completionSample).toBe(SAMPLE);
    expect(record?.status).toBe('completed');
    expect(checkedState).not.toBeNull();
  });

  it('scroll_to: fails when the element does not show afterwards', async () => {
    const { io, plugin } = openRig({ wire: (i) => {
      if (i === 2) plugin.change('page.mod', 'selected', true); // before the state query
      return undefined;
    } });
    const { failure } = failed(await settled(issueAction(io, act('scroll_to', 'main.last'), 300).ended));
    expect(failure).toMatchObject({ contractError: own('state_disagrees'),
      presentation: { action: 'scroll_to', elementId: 'main.last' } });
    expect(failure.message).toContain('main.last: visible is false');
  });

  it('passes at 300 ms and fails at 301 ms', async () => {
    const endAt = (delayMs: number): Promise<ActionEnd> =>
      settled(issueAction(openRig(at(0, { delayMs, ignoresTimeout: true })).io, POPUP, 300).ended, delayMs);
    expect(await endAt(300)).toMatchObject({ kind: 'completed' });
    expect(failed(await endAt(301))).toMatchObject(
      { failure: { contractError: own('completed_late') }, completionSample: null, checkedState: null });
  });

  // The calls: the request 0, the wait 1, the state query 2.
  it.each<[string, RigOptions, object, string | null, number | null]>([
    ['a contract error in the first answer', at(0, { refuse: REFUSAL }), REFUSED, 'failed', null],
    ['a request refused as a whole', wireAt(0, { answer: WHOLE }), REFUSED, null, null],
    ['a contract error in the record', at(0, { delayMs: 30, end: REFUSAL }), REFUSED, 'failed', null],
    ['the plugin\'s own timeout', at(0, { delayMs: 400 }), { code: 'operation_timeout' }, 'failed', null],
    ['a wait that is refused', at(1, { refuse: REFUSAL }), REFUSED, null, null],
    ['completed, but after its limit', { ...at(0, { delayMs: 290 }), ...wireAt(1, { delayMs: 20 }) },
      own('completed_late'), 'completed', SAMPLE],
    ['not ended at its limit', at(0, { end: 'never' }), own('completed_late'), 'accepted', null],
    ['a transport that fails at the request', at(0, { transportFails: true }), own('transport_failed'), null, null],
    ['a transport that fails at the wait', at(1, { transportFails: true }), own('transport_failed'), null, null],
    ['a transport that fails at the state query', at(2, { transportFails: true }), own('transport_failed'), 'completed', SAMPLE],
    ['a state query that is refused', at(2, { refuse: REFUSAL }), REFUSED, 'completed', SAMPLE],
  ])('fails with %s', async (_, options, contractError, status, completionSample) => {
    const end = failed(await settled(issueAction(openRig(options).io, POPUP, 300).ended, 320));
    expect(end.failure).toEqual({ category: 'action_failed', path: PATH, message: expect.stringContaining(PATH) as string,
      contractError, presentation: { action: 'open', elementId: 'main.popup' } });
    expect(end.record?.status ?? null).toBe(status);
    expect(end.completionSample).toBe(completionSample);
    expect(end.checkedState).toBeNull();
  });

  it.each([0, 0.9, -5])('is not issued with %d ms left', async (timeoutMs) => {
    const { io, take } = openRig();
    const running = issueAction(io, POPUP, timeoutMs);
    expect(failed(await settled(running.ended)))
      .toMatchObject({ failure: { contractError: own('issued_late') }, record: null, completionSample: null });
    expect(running.operationId).toBeNull();
    expect(take()).toEqual([]);
  });

  it('fails when the schema changed since the validation', async () => {
    const { io, plugin } = openRig();
    plugin.changeSchema(SCHEMA);
    expect(failed(await settled(issueAction(io, POPUP, 300).ended)).failure)
      .toMatchObject({ contractError: { code: 'schema_revision_mismatch' } });
  });

  it('fails as cancelled when the editor closes', async () => {
    const { io, plugin } = openRig(at(0, { end: 'never' }));
    const running = issueAction(io, HIGHLIGHT, 300);
    expect(await within(running.ended, 10)).toBe('pending');
    plugin.editorClosed();
    expect(failed(await settled(running.ended))).toMatchObject({ record: { status: 'cancelled' }, failure: {
      contractError: { code: 'operation_cancelled', reason: 'editor_closed' },
      presentation: { action: 'highlight', elementId: 'main.cutoff' } } });
  });

  it.each<[string, LiveAction, object]>([
    ['the page of a select_page', SELECT_PAGE, { action: 'select_page', elementId: 'mod.shape' }],
    ['no element for a reset', RESET, { action: 'reset_presentation_state' }],
  ])('names %s', async (_, action, presentation) => {
    const { io } = openRig(at(0, { end: { code: 'action_execution_failed', message: 'No.' } }));
    expect(failed(await settled(issueAction(io, action, 300).ended)).failure).toMatchObject({
      contractError: { code: 'action_execution_failed' }, presentation });
  });

  it.each([0, 1, 2])('hands on the host\'s own error at call %i and does not reject', async (index) => {
    const error = new HostAdapterError('host_hung', 'no answer');
    expect(await settled(issueAction(openRig(wireAt(index, { error })).io, POPUP, 300).ended))
      .toEqual({ kind: 'host_error', error });
  });

  it('hands on an error of the sample query', async () => {
    const error = new HostAdapterError('host_crashed', 'gone');
    const io: PresentationIo = { ...openRig().io, sampleNow: () => Promise.reject(error) };
    expect(await settled(issueAction(io, HIGHLIGHT, 300).ended)).toEqual({ kind: 'host_error', error });
  });

  it('takes no load_preset', async () => {
    const { io, take } = openRig();
    const end = await settled(issueAction(io, live({ type: 'load_preset', presetId: 'a' }), 300).ended);
    expect(end).toMatchObject({ kind: 'host_error', error: expect.any(EngineError) as Error });
    expect(take()).toEqual([]);
  });
});

// ---- The reset -------------------------------------------------------------------------------------------------------

describe('resetAndRestore', () => {
  /** The main page with an expanded panel; behind it another nested tab, also with an expanded panel. */
  function rearrange(plugin: FakePresentation): void {
    plugin.change('page.mod', 'selected', true);
    plugin.change('mod.shape', 'selected', true);
    plugin.change('shape.panel', 'expanded', true);
    plugin.change('page.main', 'selected', true);
    plugin.change('main.panel', 'expanded', true);
  }

  async function capture(io: PresentationIo): Promise<PresentationStateDocument> {
    const answer = await io.api.getState();
    if (!answer.ok) throw new Error(answer.error.message);
    return answer.value;
  }

  const NO_RESTORATION: PresentationSchemaDocument =
    { ...SCHEMA, capabilities: SCHEMA.capabilities.filter((c) => c !== 'state_restoration') };

  it('resets, restores a nested tab and the panels, and ends with the state', async () => {
    const { io, plugin, take } = openRig();
    rearrange(plugin);
    const captured = await capture(io);
    expect(captured.state.elements).toMatchObject({ 'mod.shape': { selected: true }, 'shape.panel': { expanded: true } });
    plugin.change('page.mod', 'selected', true);
    plugin.change('mod.lfo', 'selected', true);
    take();

    const result = await settled(resetAndRestore(io, captured));
    const calls = take();
    expect(methods(calls)).toEqual(
      ['resetState', 'waitForOperation', 'getCapabilities', 'setState', 'waitForOperation', 'getState']);
    expect(calls[1]).toEqual(['waitForOperation', { operationId: 1, timeoutMs: 5000 }]);
    expect(calls[3]).toMatchObject(['setState', GUARDS]);
    expect(calls[5]).toEqual(['getState', {}]);
    expect(result).toEqual({ result: 'ok', restoredState: captured });
  });

  it('sends no restore without state_restoration, and names what then differs', async () => {
    const { io, plugin, take } = openRig({ schema: NO_RESTORATION });
    const defaults = await capture(io);
    expect(await settled(resetAndRestore(io, defaults))).toEqual({ result: 'ok', restoredState: defaults });
    plugin.change('main.panel', 'expanded', true);
    const captured = await capture(io);
    take();
    const result = await settled(resetAndRestore(io, captured));
    expect(methods(take())).toEqual(['resetState', 'waitForOperation', 'getCapabilities', 'getState']);
    expect(result).toEqual({ result: 'failed', restoredState: defaults,
      detail: 'main.panel: expanded is false, captured as true' });
  });

  it('only resets when nothing was captured', async () => {
    const { io, plugin, take } = openRig();
    rearrange(plugin);
    const result = await settled(resetAndRestore(io, null));
    expect(methods(take())).toEqual(['resetState', 'waitForOperation', 'getState']);
    expect(result.result).toBe('ok');
    expect(result.restoredState?.state.elements['main.panel']?.expanded).toBe(false);
  });

  it('does not bring back a popup or a highlight, and does not miss them', async () => {
    const { io, plugin } = openRig();
    plugin.change('main.popup', 'open', true);
    plugin.change('main.cutoff', 'highlighted', true);
    const result = await settled(resetAndRestore(io, await capture(io)));
    expect(result).toMatchObject({ result: 'ok', restoredState: { state: { elements: { 'main.popup': { open: false } } } } });
  });

  // The calls: the capture 0, the reset 1 and its wait 2, the capabilities 3, the restore 4 and its wait 5, the state 6.
  it.each<[string, RigOptions, string, boolean]>([
    ['the reset is refused', at(1, { refuse: REFUSAL }), 'The plugin says no.', true],
    ['the reset does not end', at(1, { end: 'never' }), '5000 ms', true],
    ['the capabilities do not arrive', at(3, { transportFails: true }), 'transport_failed', true],
    ['the restore is refused', at(4, { refuse: REFUSAL }), 'The plugin says no.', true],
    ['the restore changed nothing', at(4, { applies: false }), 'main.panel: expanded is false, captured as true', true],
    ['the state does not arrive', at(6, { transportFails: true }), 'transport_failed', false],
    ['the host is gone', wireAt(1, { error: new HostAdapterError('host_crashed', 'gone') }), 'host_crashed: gone', false],
  ])('fails when %s, and does not reject', async (_, options, text, hasState) => {
    const { io, plugin } = openRig(options);
    rearrange(plugin);
    const result = await settled(resetAndRestore(io, await capture(io)), 5000);
    expect(result.result).toBe('failed');
    expect(result.detail).toContain(text);
    expect(result.restoredState !== null).toBe(hasState);
  });
});
