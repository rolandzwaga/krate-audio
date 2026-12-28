// SC-008, the host port: the eight operations of `HostAdapter.presentationApi` against the in-memory fake host on vitest
// fake timers (specs/krate-demo-phase12/spec.md FR-014, FR-015, FR-017; plan.md sections 3.4, 3.5; tasks.md T017). The
// plugin's answers are the valid fixtures of contracts/host-protocol/, so every document is one the contract allows.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { DEFAULT_HOST_TIMEOUTS, requestTimeoutMs } from '../../src/host/client.ts';
import { HostAdapterError, openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, HostPresentationApi, ParameterIdMap } from '../../src/host/index.ts';
import type { ActionRequest, StateChangeRequest } from '../../src/host/presentation-types.ts';
import { METHODS } from '../../src/host/protocol.ts';
import { loadProtocolValidators } from '../../src/host/schemas.ts';
import type { VstParamId } from '../../src/host/types.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import type { FakeHostOptions } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const PARAMETER_MAP: ParameterIdMap = { entries: [{ semanticId: 'gain', vstId: 0 as VstParamId }] };
const DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: '', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false, isHidden: false,
    isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.5',
  },
];

const VERSION = { major: 1, minor: 0 };
const ACTION: ActionRequest = {
  elementId: 'main.filter_tab', action: 'highlight', arguments: { style: 'demo_focus', durationMs: 1500 },
  schemaRevision: 1, schemaGeneration: 1, timeoutMs: 300,
};
const CHANGE: StateChangeRequest = {
  changes: [{ elementId: 'main.filter_tab', property: 'selected', value: true }], schemaRevision: 1, schemaGeneration: 1,
};

/** The `result` of a valid response fixture of contracts/host-protocol/. */
function fixtureResult(method: string, name = 'response'): Record<string, unknown> {
  const file = new URL(`../../contracts/host-protocol/fixtures/valid/${method.replace('.', '-')}/${name}.json`, import.meta.url);
  return (JSON.parse(fs.readFileSync(file, 'utf8')) as { readonly result: Record<string, unknown> }).result;
}

type Call = readonly [method: string, call: (api: HostPresentationApi) => Promise<unknown>, params: unknown];

/** Each operation, its method and the `params` that must reach the host. */
const CALLS: readonly Call[] = [
  ['presentation.getSchema', (api) => api.getSchema(), { request: {} }],
  ['presentation.getState', (api) => api.getState(['main.filter_tab']), { request: { elementIds: ['main.filter_tab'] } }],
  ['presentation.getCapabilities', (api) => api.getCapabilities(), { request: {} }],
  ['presentation.performAction', (api) => api.performAction(ACTION), { request: ACTION }],
  ['presentation.setState', (api) => api.setState(CHANGE), { request: CHANGE }],
  ['presentation.clearAllHighlights', (api) => api.clearAllHighlights({ timeoutMs: 200 }), { request: { timeoutMs: 200 } }],
  ['presentation.resetState', (api) => api.resetState({ timeoutMs: 5000 }), { request: { timeoutMs: 5000 } }],
  ['presentation.waitForOperation', (api) => api.waitForOperation(3, 250), { operationId: 3, timeoutMs: 250 }],
];

/** Lets nextTick, microtasks and stream events run (setImmediate is not faked); the fake clock does not move. */
async function flush(rounds = 20): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

/** Advances the fake clock by `ms`, then lets everything that became due settle. */
async function advance(ms: number): Promise<void> {
  await vi.advanceTimersByTimeAsync(ms);
  await flush();
}

/** Awaits a call that must reject with a HostAdapterError and returns it. */
async function hostErrorOf(promise: Promise<unknown>): Promise<HostAdapterError> {
  const outcome = await promise.then(() => 'resolved', (error: unknown) => error);
  expect(outcome).toBeInstanceOf(HostAdapterError);
  return outcome as HostAdapterError;
}

describe('SC-008: the host port of the Presentation API', () => {
  const temp = useTempDir('krate-demo-p12-port-');
  let close: (() => Promise<unknown>) | undefined;

  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
  });

  afterEach(async () => {
    const end = close;
    close = undefined;
    if (end !== undefined) await end();
    vi.useRealTimers();
  });

  async function openSession(options: Pick<FakeHostOptions, 'rung' | 'onPresentation'> = {}): Promise<{
    readonly host: HostAdapter;
    readonly api: HostPresentationApi;
    /** The requests received since the session opened. */
    readonly sent: () => readonly { readonly method: string; readonly params: unknown }[];
  }> {
    const dir = (name: string): string => {
      const full = path.join(temp.path, name);
      fs.mkdirSync(full, { recursive: true });
      return full;
    };
    const hostExe = path.join(temp.path, 'krate_demo_host.exe');
    fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');

    const core = new FakeHostCore({ dump: DUMP, ...options });
    const host = await openHostSession({
      hostExe,
      modulePath: dir('Fixture.vst3'),
      parameterMap: PARAMETER_MAP,
      presetMap: { entries: [] },
      recordDir: dir('record'),
      workDir: dir('work'),
      launcher: fakeLauncher(() => core).launcher,
      env: { ...stubVst3Roots(temp.path).overrides },
    });
    close = () => host.shutdown();
    const opened = core.received.length;
    return {
      host,
      api: host.presentationApi,
      sent: () => core.received.slice(opened).map(({ method, params }) => ({ method, params })),
    };
  }

  it('the table names every presentation method', () => {
    expect(CALLS.map(([method]) => method).sort()).toEqual(METHODS.filter((m) => m.startsWith('presentation.')).sort());
  });

  it('takes the rung and the host version from host.ready', async () => {
    const { api } = await openSession();
    expect(api.rung).toBe(2);
    expect(api.hostVersion).toBe('0.0.0');
  });

  it.each(CALLS)('%s sends one valid request with the document of the caller', async (method, call, params) => {
    const name = method === 'presentation.waitForOperation' ? 'response-ended' : 'response';
    const { api, sent } = await openSession({ onPresentation: (m) => ({ result: fixtureResult(m, name) }) });
    await call(api);
    expect(sent()).toEqual([{ method, params }]);
    const line = { jsonrpc: '2.0', protocol: 1, id: 1, method, params };
    expect(loadProtocolValidators().validateRequest(line)).toEqual({ ok: true });
  });

  it('without options the request document is empty', async () => {
    const { api, sent } = await openSession({ onPresentation: (m) => ({ result: fixtureResult(m) }) });
    await api.getState();
    await api.clearAllHighlights();
    await api.resetState();
    expect(sent().map(({ params }) => params)).toEqual([{ request: {} }, { request: {} }, { request: {} }]);
  });

  it('returns the documents of the plugin unchanged, as values', async () => {
    const { api } = await openSession({ onPresentation: (m) => ({ result: fixtureResult(m) }) });
    const document = (method: string): unknown => fixtureResult(method).response;
    expect(await api.getSchema()).toEqual({ ok: true, value: document('presentation.getSchema') });
    expect(await api.getState()).toEqual({ ok: true, value: document('presentation.getState') });
    expect(await api.getCapabilities()).toEqual({ supported: true, capabilities: document('presentation.getCapabilities') });
    expect(await api.performAction(ACTION)).toEqual({ ok: true, value: document('presentation.performAction') });
    expect(await api.clearAllHighlights()).toEqual({ ok: true, value: document('presentation.clearAllHighlights') });
    expect(await api.resetState()).toEqual({ ok: true, value: document('presentation.resetState') });
  });

  it('a contract error is a value: a refused query is not ok, a failed operation keeps its identifier and error', async () => {
    const error = { code: 'editor_unavailable', message: 'The editor is closed.', reason: 'editor_closed' };
    const { api } = await openSession({
      onPresentation: (m) => ({
        result: m === 'presentation.setState' ? fixtureResult(m) : { response: { apiVersion: VERSION, error } },
      }),
    });
    expect(await api.getState()).toEqual({ ok: false, error });
    expect(await api.getSchema()).toEqual({ ok: false, error });
    // An operation that fails at once has an identifier too, by which it can be waited for (plan section 3.12).
    const started = await api.setState(CHANGE);
    expect(started).toEqual({ ok: true, value: fixtureResult('presentation.setState').response });
    expect(started).toMatchObject({ value: { operationId: 2, status: 'failed', error: { code: 'invalid_action_arguments' } } });
  });

  it.each(['no_interface', 'unsupported_api_version'] as const)('getCapabilities answers supported false: %s', async (reason) => {
    const { api } = await openSession({ onPresentation: () => ({ result: { supported: false, reason } }) });
    expect(await api.getCapabilities()).toEqual({ supported: false, reason });
  });

  it('getCapabilities: a refused version is supported false, another contract error is a rejection that names its code', async () => {
    let code = 'unsupported_api_version';
    const { api } = await openSession({
      onPresentation: () => ({ result: { supported: true, response: { apiVersion: VERSION, error: { code, message: 'no' } } } }),
    });
    expect(await api.getCapabilities()).toEqual({ supported: false, reason: 'unsupported_api_version' });
    code = 'action_execution_failed';
    const error = await hostErrorOf(api.getCapabilities());
    expect(error.name_).toBe('presentation_transport_failed');
    expect(error.message).toContain('action_execution_failed');
  });

  it.each([
    ['response-ended', 'ended'], ['response-ended-failed', 'ended'], ['response-timed-out', 'timed_out'],
  ])('waitForOperation: %s carries the record', async (name, outcome) => {
    const result = fixtureResult('presentation.waitForOperation', name);
    const { api } = await openSession({ onPresentation: () => ({ result }) });
    expect(await api.waitForOperation(3, 100)).toEqual({ outcome, record: result.record });
  });

  it('waitForOperation: an unknown identifier is refused with the contract error', async () => {
    const result = fixtureResult('presentation.waitForOperation', 'response-refused');
    const { api } = await openSession({ onPresentation: () => ({ result }) });
    const { error } = result.response as { readonly error: unknown };
    expect(await api.waitForOperation(99, 100)).toEqual({ outcome: 'refused', error });
  });

  it.each(['presentation_not_supported', 'presentation_transport_failed'] as const)(
    'the host error %s is a rejection with HostAdapterError, and nothing else is sent',
    async (name) => {
      const { api, sent } = await openSession({ onPresentation: () => ({ error: name }) });
      for (const [method, call] of CALLS) expect((await hostErrorOf(call(api))).name_, method).toBe(name);
      expect(sent().map(({ method }) => method)).toEqual(CALLS.map(([method]) => method));
    },
  );

  it('with a rung-1 host every call rejects unsupported, names the host version and sends nothing', async () => {
    const { api, sent } = await openSession({ rung: 1 });
    expect(api.rung).toBe(1);
    for (const [method, call] of CALLS) {
      const error = await hostErrorOf(call(api));
      expect(error.name_, method).toBe('unsupported');
      expect(error.data, method).toEqual({ rung: 2, answer: 'not_available', hostVersion: '0.0.0' });
      expect(error.message, method).toMatch(/rung 2\b.*not_available.*0\.0\.0/);
    }
    expect(sent()).toEqual([]);
  });

  // ---- FR-015: the wait's own request timeout ------------------------------------------------------------------------

  it('the request timeout of a wait is its timeoutMs plus the default; the other seven keep the default', () => {
    const timeouts = { ...DEFAULT_HOST_TIMEOUTS, defaultMs: 1234 };
    expect(requestTimeoutMs('presentation.waitForOperation', timeouts, { operationId: 1, timeoutMs: 60_000 })).toBe(61_234);
    expect(requestTimeoutMs('presentation.waitForOperation', timeouts, { operationId: 1, timeoutMs: 1 })).toBe(1235);
    expect(requestTimeoutMs('presentation.performAction', timeouts, { request: ACTION })).toBe(1234);
    expect(requestTimeoutMs('presentation.resetState', timeouts, { request: { timeoutMs: 5000 } })).toBe(1234);
  });

  it('a 60000 ms wait does not end a host that lives', async () => {
    const answer = Promise.withResolvers<{ readonly result: unknown }>();
    const { host, api } = await openSession({ onPresentation: () => answer.promise });
    let settled = false;
    const wait = api.waitForOperation(3, 60_000).finally(() => {
      settled = true;
    });
    await advance(60_000);
    expect(settled).toBe(false);
    const result = fixtureResult('presentation.waitForOperation', 'response-timed-out');
    answer.resolve({ result });
    expect(await wait).toEqual({ outcome: 'timed_out', record: result.record });
    expect((await host.stats()).processing).toBe(false); // the session still takes calls
    expect((await host.shutdown()).outcome).toBe('stopped');
  });

  it('a host that stops answering is ended at timeoutMs plus the default', async () => {
    const { host, api } = await openSession({ onPresentation: () => 'none' });
    let settled = false;
    const failed = hostErrorOf(api.waitForOperation(3, 60_000)).finally(() => {
      settled = true;
    });
    await advance(60_000 + DEFAULT_HOST_TIMEOUTS.defaultMs - 1);
    expect(settled).toBe(false);
    await advance(1);
    expect(settled).toBe(true);
    expect((await failed).name_).toBe('host_hung');
    const { outcome, record } = await host.shutdown();
    expect(outcome).toBe('hung');
    expect(record.endReason).toContain('presentation.waitForOperation');
    expect(record.endReason).toContain('62000 ms');
  });
});
