// The scripted plugin's own cases (specs/krate-demo-phase12/tasks.md T023, plan.md section 7.1): the harness that every
// Phase 12 test with a Presentation API runs on. Each case talks to it through the fake engine host's transport: a
// `HostClient` (src/host/client.ts) over a process of the helper's launcher, on vitest fake timers. The client checks
// every line it gets against the contract schemas and ends the host at the first that breaks them; after each case the
// protocol log is checked again, in both directions. The schema below is this file's own; it has no position in it.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { DEFAULT_HOST_TIMEOUTS, HostClient } from '../../src/host/client.ts';
import { systemClock } from '../../src/host/clock.ts';
import type {
  ActionRequest,
  ContractError,
  PresentationElementState,
  PresentationEvent,
  PresentationSchemaDocument,
  PresentationStateDocument,
  StartedOperation,
} from '../../src/host/presentation-types.ts';
import type { HostMethod, WireParams, WireResults } from '../../src/host/protocol.ts';
import { loadProtocolValidators } from '../../src/host/schemas.ts';
import type { HostEvent } from '../../src/host/types.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions, FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type { FakePresentation, FakePresentationOptions, FakePresentationScript } from '../helpers/fake-presentation.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-fake-presentation-');

const FILTER_TAB = 'main.filter_tab';
const MOD_TAB = 'main.mod_tab';
const LFO_TAB = 'mod.lfo_tab';
const ENV_TAB = 'mod.env_tab';
const CUTOFF = 'filter.cutoff_control';
const CUTOFF_TIP = 'filter.cutoff_control.tooltip';
const DRIVE = 'filter.drive_control';
const TYPE_POPUP = 'filter.type_popup';
const SLOPE_POPUP = 'filter.slope_popup';
const PANEL = 'filter.advanced_panel';
const SCROLL = 'filter.list_area';
const LAST_REGION = 'filter.last_region';
const RATE = 'mod.rate_control';

const SCHEMA: PresentationSchemaDocument = {
  apiVersion: { major: 1, minor: 0 },
  pluginId: 'scripted_synth',
  schemaRevision: 3,
  schemaGeneration: 1,
  elements: [
    { id: FILTER_TAB, type: 'tab', label: 'Filter', actions: ['select', 'highlight'], default: { selected: true } },
    { id: MOD_TAB, type: 'tab', label: 'Mod', actions: ['select'] },
    { id: LFO_TAB, type: 'tab', label: 'LFO', parent: MOD_TAB, actions: ['select'], default: { selected: true } },
    { id: ENV_TAB, type: 'tab', label: 'Env', parent: MOD_TAB, actions: ['select'] },
    { id: CUTOFF, type: 'control', label: 'Cutoff', parent: FILTER_TAB, actions: ['highlight', 'clear_highlight'] },
    { id: CUTOFF_TIP, type: 'tooltip', label: 'About cutoff', parent: CUTOFF, actions: ['show_tooltip', 'hide_tooltip'] },
    { id: DRIVE, type: 'control', label: 'Drive', parent: FILTER_TAB, actions: ['highlight', 'clear_highlight'] },
    { id: TYPE_POPUP, type: 'popup', label: 'Type', parent: FILTER_TAB, actions: ['open', 'close'] },
    { id: SLOPE_POPUP, type: 'popup', label: 'Slope', parent: FILTER_TAB, actions: ['open', 'close'] },
    { id: PANEL, type: 'panel', label: 'Advanced', parent: FILTER_TAB, actions: ['expand', 'collapse', 'open', 'close'] },
    { id: SCROLL, type: 'scroll_container', label: 'List', parent: FILTER_TAB, actions: [] },
    { id: 'filter.first_region', type: 'region', label: 'First', parent: SCROLL, actions: ['scroll_to'] },
    { id: LAST_REGION, type: 'region', label: 'Last', parent: SCROLL, actions: ['scroll_to'] },
    { id: RATE, type: 'control', label: 'Rate', parent: LFO_TAB, actions: ['highlight', 'clear_highlight'] },
  ],
  actionTypes: ['select', 'open', 'close', 'expand', 'collapse', 'highlight', 'clear_highlight', 'show_tooltip',
    'hide_tooltip', 'scroll_to'],
  capabilities: ['tab_selection', 'popup_control', 'panel_expansion', 'highlighting', 'tooltip_control',
    'scroll_to_element', 'state_inspection', 'state_restoration', 'async_completion', 'event_notifications'],
  highlightStyles: ['demo_focus', 'demo_outline'],
};

// ---- Settling ------------------------------------------------------------------------------------------------------

/** Lets everything that is due now settle: the pipes, the microtasks, the timers at the current fake time. */
async function settleLoop(): Promise<void> {
  for (let i = 0; i < 10; i += 1) {
    await vi.advanceTimersByTimeAsync(0);
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

async function advance(ms: number): Promise<void> {
  await vi.advanceTimersByTimeAsync(ms);
  await settleLoop();
}

// ---- The harness ---------------------------------------------------------------------------------------------------

type EventsParams = Extract<HostEvent, { method: 'presentation.events' }>['params'];

interface Rig {
  readonly client: HostClient;
  readonly session: FakeEngineSession;
  /** The scripted plugin; throws for a session without one. */
  readonly plugin: FakePresentation;
  /** The host's lines since the last call, in order, without heartbeats: a notification's method, or what was answered. */
  wire(): string[];
  readonly notifications: EventsParams[];
  events(): PresentationEvent[];
  call<M extends HostMethod>(method: M, params: WireParams[M]): Promise<WireResults[M]>;
  watch<M extends HostMethod>(method: M, params: WireParams[M]): { result: WireResults[M] | undefined };
  act(request: ActionRequest): Promise<StartedOperation>;
  state(elementIds?: readonly string[]): Promise<PresentationStateDocument>;
  element(id: string): Promise<PresentationElementState>;
}

const live: { host: FakeEngineHost; workDirs: string[] }[] = [];

function makeHost(options: FakeEngineHostOptions): FakeEngineHost {
  const host = fakeEngineHost(options);
  live.push({ host, workDirs: [] });
  return host;
}

/** Spawns the next session of `host` and connects a client to it. */
async function connect(host: FakeEngineHost): Promise<Rig> {
  const index = host.sessions.length;
  const workDir = path.join(temp.path, `work-${String(live.length)}-${String(index)}`);
  live.find((l) => l.host === host)?.workDirs.push(workDir);
  const client = new HostClient({
    process: host.launcher('krate_demo_host.exe', [], {}), clock: systemClock, timeouts: DEFAULT_HOST_TIMEOUTS, workDir,
  });
  const session = host.sessions[index];
  if (session === undefined) throw new Error('the launcher made no session');
  let read = 0;
  const wire = (): string[] => {
    const lines = readLog(workDir).filter((l) => l.dir === 'out' && l.name !== 'host.heartbeat').map((l) => l.name);
    const fresh = lines.slice(read);
    read = lines.length;
    return fresh;
  };
  const notifications: EventsParams[] = [];
  client.onEvent((event) => {
    if (event.method === 'presentation.events') notifications.push(event.params);
  });
  const call: Rig['call'] = async (method, params) => {
    const promise = client.request(method, params, 120_000);
    promise.catch(() => undefined); // the caller awaits it after the loop has settled
    await settleLoop();
    return promise;
  };
  const state: Rig['state'] = async (elementIds) => {
    const { response } = await call('presentation.getState', { request: elementIds === undefined ? {} : { elementIds } });
    if ('error' in response) throw new Error(`the state was refused: ${response.error.code}`);
    return response;
  };
  await settleLoop();
  await client.ready();
  return {
    client,
    session,
    get plugin(): FakePresentation {
      if (session.presentation === null) throw new Error('the session has no scripted plugin');
      return session.presentation;
    },
    wire,
    notifications,
    events: () => notifications.flatMap((n) => n.events),
    call,
    watch: (method, params) => {
      const box: { result: WireResults[typeof method] | undefined } = { result: undefined };
      void client.request(method, params, 120_000).then((result) => {
        box.result = result;
      });
      return box;
    },
    act: async (request) => (await call('presentation.performAction', { request })).response,
    state,
    element: async (id) => {
      const found = (await state([id])).state.elements[id];
      if (found === undefined) throw new Error(`no state for ${id}`);
      return found;
    },
  };
}

/** A session with the scripted plugin and an open editor. */
async function rig(options: Partial<FakePresentationOptions> = {}): Promise<Rig> {
  const r = await connect(makeHost({ presentation: { schema: SCHEMA, ...options } }));
  await r.call('editor.open', { title: 'Scripted' });
  return r;
}

const scripted = (script: FakePresentationScript): Partial<FakePresentationOptions> => ({
  script: (call) => (call.method === 'presentation.performAction' ? script : undefined),
});

const wait = (operationId: number, timeoutMs = 5000): { operationId: number; timeoutMs: number } => ({ operationId, timeoutMs });

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null;
}

interface LogLine { readonly dir: 'in' | 'out'; readonly line: string; readonly message: unknown; readonly name: string }

/** A session's protocol log. `name`: the line's method, or for an answer the method of its request. */
function readLog(workDir: string): LogLine[] {
  const requests = new Map<unknown, string>();
  return fs.readFileSync(path.join(workDir, 'protocol.jsonl'), 'utf8').split('\n').filter((l) => l !== '').map((text) => {
    const { dir, line } = JSON.parse(text) as Pick<LogLine, 'dir' | 'line'>;
    const message: unknown = JSON.parse(line);
    if (!isRecord(message)) throw new Error(`not a message: ${line}`);
    const name = typeof message.method === 'string' ? message.method : requests.get(message.id);
    if (name === undefined) throw new Error(`answers no request: ${line}`);
    if (dir === 'in') requests.set(message.id, name);
    return { dir, line, message, name };
  });
}

/** Checks every line of a session's protocol log against the contract schemas; returns how many lines there were. */
function checkLog(workDir: string): number {
  const validators = loadProtocolValidators();
  const lines = readLog(workDir);
  for (const { dir, line, message, name } of lines) {
    const check = dir === 'in' ? validators.validateRequest(message) : validators.validateIncoming(message, name);
    expect(check, line).toEqual({ ok: true });
  }
  return lines.length;
}

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(async () => {
  const hosts = live.splice(0);
  for (const { host } of hosts) {
    for (const session of host.sessions) if (!session.exited) session.process.exitWith(1, null);
  }
  await settleLoop();
  vi.useRealTimers();
  for (const { workDirs } of hosts) for (const dir of workDirs) expect(checkLog(dir)).toBeGreaterThan(0);
});

// ---- Queries -------------------------------------------------------------------------------------------------------

describe('queries', () => {
  it('capabilities and schema are answered without an editor', async () => {
    const r = await connect(makeHost({ presentation: { schema: SCHEMA, maxHighlights: 2 } }));
    expect(await r.call('presentation.getCapabilities', { request: {} })).toEqual({
      supported: true,
      response: {
        apiVersion: { major: 1, minor: 0 }, pluginId: 'scripted_synth', capabilities: SCHEMA.capabilities,
        highlightStyles: SCHEMA.highlightStyles, maxHighlights: 2,
        editorIndependentOperations: ['negotiate_presentation_version', 'get_presentation_capabilities',
          'get_lifecycle_status', 'get_presentation_schema', 'get_operation_status', 'cancel_operation'],
      },
    });
    expect(await r.call('presentation.getSchema', { request: {} })).toEqual({ response: SCHEMA });
  });

  it('the state needs an editor, starts at the defaults and lists every element with the properties of its type', async () => {
    const r = await connect(makeHost({ presentation: { schema: SCHEMA } }));
    expect(await r.call('presentation.getState', { request: {} })).toMatchObject({
      response: { error: { code: 'editor_unavailable' } },
    });
    await r.call('editor.open', { title: 'Scripted' });
    const { schemaRevision, schemaGeneration, state } = await r.state();
    expect({ schemaRevision, schemaGeneration, selectedTab: state.selectedTab })
      .toEqual({ schemaRevision: 3, schemaGeneration: 1, selectedTab: FILTER_TAB });
    expect(Object.keys(state.elements)).toEqual(SCHEMA.elements.map((e) => e.id));
    expect(state.elements[FILTER_TAB]).toEqual({ visible: true, available: true, selected: true });
    expect(state.elements[LFO_TAB]).toEqual({ visible: false, available: false, selected: true });
    expect(state.elements[TYPE_POPUP]).toEqual({ visible: true, available: true, open: false });
    expect(state.elements[PANEL]).toEqual({ visible: true, available: true, expanded: false });
    expect(state.elements[CUTOFF_TIP]).toEqual({ visible: true, available: true, tooltipVisible: false });
    expect(state.elements[SCROLL])
      .toEqual({ visible: true, available: true, scrollFraction: { vertical: 0, horizontal: 0 } });
    expect(state.elements[RATE]).toEqual({ visible: false, available: false });
  });

  it('a list gives those elements only, an unknown one refuses the query', async () => {
    const r = await rig();
    expect(Object.keys((await r.state([CUTOFF, PANEL])).state.elements)).toEqual([CUTOFF, PANEL]);
    expect(await r.call('presentation.getState', { request: { elementIds: ['filter.nothing'] } })).toMatchObject({
      response: { error: { code: 'unknown_element', elementId: 'filter.nothing' } },
    });
  });

  it('a script refuses a query with a contract error, or lets the transport fail', async () => {
    const refuse: ContractError = { code: 'action_execution_failed', message: 'scripted' };
    const r = await rig({
      script: (call) => (call.method === 'presentation.getSchema' || call.method === 'presentation.getCapabilities'
        ? { refuse }
        : call.method === 'presentation.getState' ? { transportFails: true } : undefined),
    });
    const document = { apiVersion: { major: 1, minor: 0 }, error: refuse };
    expect(await r.call('presentation.getSchema', { request: {} })).toEqual({ response: document });
    expect(await r.call('presentation.getCapabilities', { request: {} })).toEqual({ supported: true, response: document });
    await expect(r.call('presentation.getState', { request: {} }))
      .rejects.toMatchObject({ name_: 'presentation_transport_failed' });
  });
});

// ---- Operations ----------------------------------------------------------------------------------------------------

describe('operations on the clock', () => {
  it('a delayed action gives state events, then the end event, then the answer of the wait', async () => {
    const r = await rig(scripted({ delayMs: 120 }));
    const started = await r.act({ elementId: TYPE_POPUP, action: 'open' });
    expect(started).toEqual({ apiVersion: { major: 1, minor: 0 }, operationId: 1, status: 'accepted' });
    const waiting = r.watch('presentation.waitForOperation', wait(1));
    r.wire();
    await advance(119);
    expect(r.wire()).toEqual([]);
    expect(await r.element(TYPE_POPUP)).toMatchObject({ open: false });
    r.wire();
    await advance(1);
    expect(r.wire()).toEqual(['presentation.events', 'presentation.waitForOperation']);
    expect(r.events()).toEqual([
      { type: 'presentation_state_changed', sequence: 1, elementId: TYPE_POPUP, operationId: 1,
        state: { visible: true, available: true, open: true } },
      { type: 'action_completed', sequence: 2, operationId: 1, status: 'completed' },
    ]);
    expect(waiting.result).toEqual({
      outcome: 'ended',
      record: { apiVersion: { major: 1, minor: 0 }, operationId: 1, operation: 'perform_presentation_action',
        status: 'completed', elementId: TYPE_POPUP, action: 'open' },
    });
    expect(await r.element(TYPE_POPUP)).toMatchObject({ open: true });
  });

  it('without a script an action ends in its own answer, and its events come before the answer of a wait', async () => {
    const r = await rig();
    r.wire();
    const answer = r.watch('presentation.performAction', { request: { elementId: PANEL, action: 'open' } });
    const waiting = r.watch('presentation.waitForOperation', wait(1));
    await settleLoop();
    expect(answer.result).toMatchObject({ response: { operationId: 1, status: 'completed' } });
    expect(waiting.result).toMatchObject({ outcome: 'ended', record: { status: 'completed' } });
    expect(r.wire()).toEqual(['presentation.performAction', 'presentation.events', 'presentation.waitForOperation']);
    expect(await r.element(PANEL)).toMatchObject({ expanded: true });
  });

  it('the delay is per operation', async () => {
    const r = await rig({
      script: (call) => (call.method !== 'presentation.performAction' ? undefined
        : { delayMs: call.params.request.elementId === CUTOFF ? 300 : 50 }),
    });
    await r.act({ elementId: CUTOFF, action: 'highlight' });
    await r.act({ elementId: PANEL, action: 'expand' });
    await advance(50);
    expect(r.events().filter((e) => e.type === 'action_completed').map((e) => e.operationId)).toEqual([2]);
    await advance(250);
    expect(r.events().filter((e) => e.type === 'action_completed').map((e) => e.operationId)).toEqual([2, 1]);
  });

  it('a contract error in the first answer changes nothing and has a record and an end event', async () => {
    const refuse: ContractError = { code: 'action_execution_failed', message: 'scripted', reason: 'view_not_bound' };
    const r = await rig(scripted({ refuse }));
    expect(await r.act({ elementId: PANEL, action: 'expand' }))
      .toMatchObject({ operationId: 1, status: 'failed', error: refuse });
    expect(await r.call('presentation.waitForOperation', wait(1)))
      .toMatchObject({ outcome: 'ended', record: { status: 'failed', error: refuse } });
    expect(r.events()).toEqual([{ type: 'action_failed', sequence: 1, operationId: 1, status: 'failed', error: refuse }]);
    expect(await r.element(PANEL)).toMatchObject({ expanded: false });
  });

  it('a failed end after the delay changes nothing', async () => {
    const end: ContractError = { code: 'action_execution_failed', message: 'scripted' };
    const r = await rig(scripted({ delayMs: 40, end }));
    expect(await r.act({ elementId: PANEL, action: 'expand' })).toMatchObject({ status: 'accepted' });
    const waiting = r.watch('presentation.waitForOperation', wait(1));
    await advance(40);
    expect(waiting.result).toMatchObject({ outcome: 'ended', record: { status: 'failed', error: end } });
    expect(r.events().map((e) => e.type)).toEqual(['action_failed']);
    expect(await r.element(PANEL)).toMatchObject({ expanded: false });
  });

  it('a completed end can leave a state that disagrees', async () => {
    const r = await rig(scripted({ applies: false }));
    expect(await r.act({ elementId: PANEL, action: 'expand' })).toMatchObject({ status: 'completed' });
    expect(await r.element(PANEL)).toMatchObject({ expanded: false });
    expect(r.events().map((e) => e.type)).toEqual(['action_completed']);
  });

  it('an operation that never ends lets a wait time out with its last status, whatever its timeoutMs', async () => {
    const r = await rig(scripted({ end: 'never' }));
    await r.act({ elementId: PANEL, action: 'expand', timeoutMs: 100 });
    const waiting = r.watch('presentation.waitForOperation', wait(1, 60_000));
    await advance(59_999);
    expect(waiting.result).toBeUndefined();
    await advance(1);
    expect(waiting.result).toMatchObject({ outcome: 'timed_out', record: { operationId: 1, status: 'accepted' } });
    expect(r.events()).toEqual([]);
  });

  it('timeoutMs ends a slower operation with operation_timeout, unless the script ignores it', async () => {
    const r = await rig(scripted({ delayMs: 301 }));
    await r.act({ elementId: PANEL, action: 'expand', timeoutMs: 300 });
    await advance(300);
    expect(await r.call('presentation.waitForOperation', wait(1)))
      .toMatchObject({ outcome: 'ended', record: { status: 'failed', error: { code: 'operation_timeout' } } });
    r.plugin.script = () => ({ delayMs: 301, ignoresTimeout: true });
    await r.act({ elementId: PANEL, action: 'expand', timeoutMs: 300 });
    await advance(301);
    expect((await r.element(PANEL)).expanded).toBe(true);
  });

  it('a wait for an identifier the plugin never issued is refused', async () => {
    const r = await rig();
    expect(await r.call('presentation.waitForOperation', wait(7)))
      .toMatchObject({ outcome: 'refused', response: { error: { code: 'invalid_action_arguments' } } });
  });
});

// ---- The state model -----------------------------------------------------------------------------------------------

describe('the state model', () => {
  it('a tab switch clears what it hides, keeps nested selections and reports every flip', async () => {
    const r = await rig();
    await r.act({ elementId: CUTOFF, action: 'highlight' });
    await r.act({ elementId: TYPE_POPUP, action: 'open' });
    await r.act({ elementId: CUTOFF_TIP, action: 'show_tooltip' });
    await r.act({ elementId: MOD_TAB, action: 'select' });
    const { state } = await r.state();
    expect(state.selectedTab).toBe(MOD_TAB);
    expect(state.elements[CUTOFF]).toEqual({ visible: false, available: false });
    expect(state.elements[TYPE_POPUP]).toEqual({ visible: false, available: false, open: false });
    expect(state.elements[CUTOFF_TIP]).toEqual({ visible: false, available: false, tooltipVisible: false });
    expect(state.elements[RATE]).toEqual({ visible: true, available: true });
    const events = r.events().filter((e) => e.operationId === 4);
    expect(events.filter((e) => e.type === 'selected_tab_changed').map((e) => e.elementId)).toEqual([MOD_TAB]);
    const flipped = events.filter((e) => e.type === 'element_visibility_changed').map((e) => e.elementId);
    expect(flipped).toContain(CUTOFF);
    expect(flipped).toContain(RATE);
    expect(events.at(-1)?.type).toBe('action_completed');
  });

  it('a tab of a nested group can be selected while its page is hidden; what the page shows cannot be used', async () => {
    const r = await rig();
    expect(await r.act({ elementId: ENV_TAB, action: 'select' })).toMatchObject({ status: 'completed' });
    expect(await r.act({ elementId: RATE, action: 'highlight' }))
      .toMatchObject({ status: 'failed', error: { code: 'element_unavailable', elementId: RATE } });
    expect(await r.element(LFO_TAB)).toMatchObject({ selected: false });
  });

  it('at most one popup is open, and the other closes first', async () => {
    const r = await rig();
    await r.act({ elementId: TYPE_POPUP, action: 'open' });
    await r.act({ elementId: SLOPE_POPUP, action: 'open' });
    expect(r.events().filter((e) => e.operationId === 2).map((e) => [e.type, e.elementId, e.state?.open])).toEqual([
      ['presentation_state_changed', TYPE_POPUP, false],
      ['presentation_state_changed', SLOPE_POPUP, true],
      ['action_completed', undefined, undefined],
    ]);
  });

  it('a highlight with a duration ends by itself, without an operation; without one it stays', async () => {
    const r = await rig();
    await r.act({ elementId: CUTOFF, action: 'highlight', arguments: { durationMs: 500 } });
    await r.act({ elementId: DRIVE, action: 'highlight', arguments: { style: 'demo_outline' } });
    expect(await r.element(CUTOFF)).toMatchObject({ highlighted: { style: 'demo_focus', persistent: false } });
    const before = r.events().length;
    await advance(499);
    expect(r.events()).toHaveLength(before);
    await advance(1);
    expect(r.events().slice(before)).toEqual([
      { type: 'presentation_state_changed', sequence: before + 1, elementId: CUTOFF, state: { visible: true, available: true } },
    ]);
    expect(await r.element(DRIVE)).toMatchObject({ highlighted: { style: 'demo_outline', persistent: true } });
    await r.call('presentation.clearAllHighlights', { request: {} });
    expect(await r.element(DRIVE)).toEqual({ visible: true, available: true });
  });

  it('one highlight more than the plugin allows is refused; a second one on the same element is not', async () => {
    const r = await rig({ maxHighlights: 1 });
    await r.act({ elementId: CUTOFF, action: 'highlight' });
    expect(await r.act({ elementId: CUTOFF, action: 'highlight', arguments: { style: 'demo_outline' } }))
      .toMatchObject({ status: 'completed' });
    expect(await r.act({ elementId: DRIVE, action: 'highlight' }))
      .toMatchObject({ status: 'failed', error: { code: 'action_execution_failed', reason: 'too_many_highlights' } });
  });

  it('scroll_to moves the container of the element', async () => {
    const r = await rig();
    await r.act({ elementId: LAST_REGION, action: 'scroll_to' });
    expect(await r.element(SCROLL)).toMatchObject({ scrollFraction: { vertical: 1, horizontal: 0 } });
    expect(r.events().map((e) => [e.type, e.elementId])).toEqual([
      ['presentation_state_changed', SCROLL], ['action_completed', undefined],
    ]);
  });

  it('a set request applies its changes in order, each against the state the earlier ones left', async () => {
    const r = await rig();
    const ok = await r.call('presentation.setState', { request: { changes: [
      { elementId: MOD_TAB, property: 'selected', value: true },
      { elementId: RATE, property: 'highlighted', value: true },
    ] } });
    expect(ok.response).toMatchObject({ status: 'completed', results: [{ outcome: 'applied' }, { outcome: 'applied' }] });
    const stopped = await r.call('presentation.setState', { request: { changes: [
      { elementId: ENV_TAB, property: 'selected', value: true },
      { elementId: PANEL, property: 'expanded', value: true },
      { elementId: FILTER_TAB, property: 'selected', value: true },
    ] } });
    expect(stopped.response).toMatchObject({
      status: 'failed',
      error: { code: 'element_unavailable', elementId: PANEL },
      results: [{ outcome: 'applied' }, { outcome: 'failed', error: { code: 'element_unavailable' } }, { outcome: 'not_applied' }],
    });
    expect((await r.state()).state.selectedTab).toBe(MOD_TAB);
  });

  it('a set request with an invalid change applies none', async () => {
    const r = await rig();
    const { response } = await r.call('presentation.setState', { request: { changes: [
      { elementId: PANEL, property: 'expanded', value: true },
      { elementId: PANEL, property: 'open', value: true },
    ] } });
    expect(response).toMatchObject({
      status: 'failed', error: { code: 'invalid_action_arguments' }, results: [{ outcome: 'not_applied' }, { outcome: 'failed' }],
    });
    expect(await r.element(PANEL)).toMatchObject({ expanded: false });
  });

  it.each([
    ['another revision', { elementId: PANEL, action: 'expand', schemaRevision: 2 },
      { code: 'schema_revision_mismatch', expectedSchemaRevision: 2, actualSchemaRevision: 3 }],
    ['another generation', { elementId: PANEL, action: 'expand', schemaGeneration: 9 },
      { code: 'schema_revision_mismatch', expectedSchemaGeneration: 9, actualSchemaGeneration: 1 }],
    ['an unknown element', { elementId: 'filter.nothing', action: 'expand' }, { code: 'unknown_element' }],
    ['an action it does not offer', { elementId: CUTOFF, action: 'scroll_to' }, { code: 'unsupported_action' }],
    ['an undeclared style', { elementId: CUTOFF, action: 'highlight', arguments: { style: 'neon' } },
      { code: 'invalid_action_arguments' }],
  ] as const)('refuses %s', async (_name, request, error) => {
    const r = await rig();
    expect(await r.act(request)).toMatchObject({ status: 'failed', error });
  });

  it('the reset cancels what runs, then brings back every default', async () => {
    const r = await rig({ script: (call) => (call.method === 'presentation.performAction' && call.params.request.elementId === DRIVE
      ? { delayMs: 1000 } : undefined) });
    for (const [elementId, action] of [[LAST_REGION, 'scroll_to'], [PANEL, 'expand'], [CUTOFF, 'highlight'], [ENV_TAB, 'select'],
      [TYPE_POPUP, 'open']] as const) await r.act({ elementId, action });
    const running = await r.act({ elementId: DRIVE, action: 'highlight' });
    const { response } = await r.call('presentation.resetState', { request: {} });
    expect(response).toMatchObject({ status: 'completed' });
    expect(await r.call('presentation.waitForOperation', wait(running.operationId)))
      .toMatchObject({ outcome: 'ended', record: { status: 'cancelled', error: { code: 'operation_cancelled' } } });
    const fresh = await rig();
    expect((await r.state()).state).toEqual((await fresh.state()).state);
  });
});

// ---- Events without an operation, lost events, another schema ------------------------------------------------------

describe('events', () => {
  it('a change by the user has no operation', async () => {
    const r = await rig();
    r.plugin.change(PANEL, 'expanded', true);
    r.plugin.scroll(SCROLL, { vertical: 0.5, horizontal: 0 });
    await settleLoop();
    expect(r.events()).toEqual([
      { type: 'presentation_state_changed', sequence: 1, elementId: PANEL, state: { visible: true, available: true, expanded: true } },
      { type: 'presentation_state_changed', sequence: 2, elementId: SCROLL,
        state: { visible: true, available: true, scrollFraction: { vertical: 0.5, horizontal: 0 } } },
    ]);
  });

  it('lost events are counted by the next notification, also when it carries none', async () => {
    const r = await rig();
    r.plugin.loseEvents(1);
    await r.act({ elementId: PANEL, action: 'expand' });
    expect(r.notifications).toEqual([
      { events: [{ type: 'action_completed', sequence: 2, operationId: 1, status: 'completed' }], dropped: 1 },
    ]);
    r.plugin.loseEvents(1);
    r.plugin.change(PANEL, 'expanded', false);
    r.plugin.change(PANEL, 'expanded', true);
    await settleLoop();
    expect(r.notifications.slice(1)).toMatchObject([{ events: [], dropped: 1 }, { events: [{ sequence: 4 }] }]);
    expect(r.notifications[2]).not.toHaveProperty('dropped');
  });

  it('a schema change raises the generation and is reported', async () => {
    const r = await rig();
    r.plugin.changeSchema({ ...SCHEMA, schemaRevision: 4 });
    await settleLoop();
    expect(r.events()).toEqual([{ type: 'schema_changed', sequence: 1, schemaRevision: 4, schemaGeneration: 2 }]);
    expect(await r.call('presentation.getSchema', { request: {} }))
      .toMatchObject({ response: { schemaRevision: 4, schemaGeneration: 2 } });
  });
});

// ---- Instances, editors, sessions ----------------------------------------------------------------------------------

describe('instances and sessions', () => {
  it('state.reset starts a new instance: identifiers and schemaGeneration start at 1 again, in the default state', async () => {
    const r = await rig({ script: (call) => (call.method === 'presentation.performAction' && call.params.request.elementId === DRIVE
      ? { end: 'never' } : undefined) });
    await r.act({ elementId: PANEL, action: 'expand' });
    r.plugin.changeSchema(SCHEMA);
    await r.act({ elementId: DRIVE, action: 'highlight' });
    r.wire();
    r.watch('presentation.waitForOperation', wait(2));
    r.watch('state.reset', {});
    await settleLoop();
    expect(r.wire()).toEqual(['presentation.waitForOperation', 'state.reset']);
    expect(await r.state()).toMatchObject({ schemaGeneration: 1, state: { elements: { [PANEL]: { expanded: false } } } });
    expect(await r.act({ elementId: PANEL, action: 'expand' })).toMatchObject({ operationId: 1 });
    expect(r.events().at(-1)?.sequence).toBe(2);
    expect(await r.call('presentation.waitForOperation', wait(2))).toMatchObject({ outcome: 'refused' });
  });

  it('a closed editor cancels what runs without an event, and the next editor starts at the defaults', async () => {
    const r = await rig(scripted({ delayMs: 100 }));
    r.plugin.change(PANEL, 'expanded', true);
    await r.act({ elementId: CUTOFF, action: 'highlight' });
    const waiting = r.watch('presentation.waitForOperation', wait(1));
    await settleLoop();
    r.wire();
    await r.call('editor.close', {});
    expect(waiting.result).toMatchObject({
      outcome: 'ended', record: { status: 'cancelled', error: { code: 'operation_cancelled', reason: 'editor_closed' } },
    });
    await advance(1000);
    expect(r.wire().sort()).toEqual(['editor.close', 'presentation.waitForOperation']); // and no event
    expect(await r.act({ elementId: PANEL, action: 'expand' }))
      .toMatchObject({ status: 'failed', error: { code: 'editor_unavailable' } });
    await r.call('editor.open', { title: 'Scripted' });
    expect(await r.element(PANEL)).toMatchObject({ expanded: false });
  });

  it('the call list has each request with the sample and the time of its arrival', async () => {
    const r = await rig();
    const t0 = performance.now();
    await r.call('presentation.getSchema', { request: {} });
    await r.call('process.start', { wavPath: path.join(temp.path, 'take.wav') });
    await advance(1000);
    await r.act({ elementId: PANEL, action: 'expand' });
    const blocks = Math.floor(48000 / 256);
    expect(r.plugin.calls).toEqual([
      { method: 'presentation.getSchema', params: { request: {} }, sample: null, ms: t0 },
      { method: 'presentation.performAction', params: { request: { elementId: PANEL, action: 'expand' } },
        sample: blocks * 256, ms: t0 + 1000 },
    ]);
  });

  it('each session has its own plugin, or none', async () => {
    const host = makeHost({
      presentation: (session) => (session === 2 ? undefined : { schema: { ...SCHEMA, schemaGeneration: session + 1 } }),
    });
    const [first, second, third] = [await connect(host), await connect(host), await connect(host)];
    expect(await first.call('presentation.getSchema', { request: {} })).toMatchObject({ response: { schemaGeneration: 1 } });
    expect(await second.call('presentation.getSchema', { request: {} })).toMatchObject({ response: { schemaGeneration: 2 } });
    expect(first.plugin.calls).toHaveLength(1);
    expect(third.session.presentation).toBeNull();
    expect(await third.call('presentation.getCapabilities', { request: {} })).toEqual({ supported: false, reason: 'no_interface' });
    await expect(third.call('presentation.getSchema', { request: {} })).rejects.toMatchObject({ name_: 'presentation_not_supported' });
  });

  it('without the option a session has no Presentation API', async () => {
    const r = await connect(makeHost({}));
    expect(r.session.presentation).toBeNull();
    expect(await r.call('presentation.getCapabilities', { request: {} })).toEqual({ supported: false, reason: 'no_interface' });
  });

  it('a host of rung 1 does not know the methods', async () => {
    const r = await connect(makeHost({ rung: 1 }));
    expect(await r.call('host.capabilities', {})).toMatchObject({ presentation: { rung: 1 } });
    await expect(r.call('presentation.getSchema', { request: {} })).rejects.toMatchObject({ data: { code: -32601 } });
  });

  it('a plugin can refuse the version, and can stop offering the API', async () => {
    const r = await rig({ unsupported: 'unsupported_api_version' });
    expect(await r.call('presentation.getCapabilities', { request: {} }))
      .toEqual({ supported: false, reason: 'unsupported_api_version' });
    r.plugin.unsupported = null;
    expect(await r.call('presentation.getCapabilities', { request: {} })).toMatchObject({ supported: true });
    r.plugin.unsupported = 'no_interface';
    await expect(r.call('presentation.getState', { request: {} })).rejects.toMatchObject({ name_: 'presentation_not_supported' });
  });
});
