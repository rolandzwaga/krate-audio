// SC-015: the must-complete live actions of a recording (specs/krate-demo-phase12/spec.md FR-040 to FR-043, FR-047;
// plan.md section 3.12 "The poll loop"; tasks.md T071). Every case drives `runSegmentWithRetries` on the fake engine host
// with the scripted plugin (tests/helpers/fake-presentation.ts), the scripted capture and vitest's fake timers. A block
// is 10 ms, the period of the poll, so the loop's sample and the clock agree at every look.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import type { ActionRecord, ExecutionLog } from '../../src/engine/execution-log.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import type { FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type { FakePresentation, FakePresentationCall, FakePresentationScript } from '../helpers/fake-presentation.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-must-complete-');
const track = useEngineHarness();

const SCHEMA = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
const CAPABILITIES = readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities;
const LIVE = { presentationSchema: SCHEMA, presentationCapabilities: CAPABILITIES };
const PER_MS = 48;
const CFG = { retries: 0,
  process: { ...TEST_RUN_CONFIGURATION.process, sampleRate: PER_MS * 1000, blockSize: PER_MS * 10 } };

type Json = Record<string, unknown>;
const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const SET: Json = { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.75 };
const act = (action: string, elementId?: string): Json =>
  ({ type: 'presentation', action, ...(elementId === undefined ? {} : { elementId }) });
const selectPage = (pageId: string): Json => ({ type: 'select_page', pageId });

const STARTING: ReadonlySet<string> = new Set(['presentation.performAction', 'presentation.setState',
  'presentation.clearAllHighlights', 'presentation.resetState']);
/** The requests that started an operation while the loop ran, so neither an initial step nor the cleanup. */
const issuedOf = (fake: FakeEngineSession): readonly FakePresentationCall[] =>
  (fake.presentation?.calls ?? []).filter((c) => c.sample !== null && STARTING.has(c.method));

interface Seen {
  readonly call: FakePresentationCall;
  /** Of the issued actions, from 0. */
  readonly index: number;
  /** The segment's time at the request. */
  readonly atMs: number;
  readonly plugin: FakePresentation;
}
type Script = (seen: Seen) => FakePresentationScript | undefined;

interface Ran {
  readonly rc: TestRunContext; readonly fake: FakeEngineSession; readonly result: SegmentRunResult; readonly log: ExecutionLog;
}

/** Runs the one segment of `actions` on the example synth; `script` is asked for each action the engine issues. */
async function run(actions: readonly Json[], script?: Script, more: RunContextOverrides = {}): Promise<Ran> {
  const box: { rc?: TestRunContext } = {};
  const onCall = (call: FakePresentationCall): FakePresentationScript | undefined => {
    const fake = box.rc?.host.sessions[0];
    const take = box.rc?.events.find((e) => e.type === 'take_started');
    if (call.sample === null || !STARTING.has(call.method) || !fake?.presentation || take === undefined) return undefined;
    return script?.({ call, index: issuedOf(fake).length - 1, atMs: (call.sample - take.contentStartSample) / PER_MS,
      plugin: fake.presentation });
  };
  const rc = track(await makeRunContext(fs.mkdtempSync(path.join(temp.path, 'run-')), { demo: oneSegmentFile(actions), snapshot: exampleSnapshot(), cfg: CFG,
    live: LIVE, ...more, host: { presentation: { schema: SCHEMA, script: onCall }, ...more.host } }));
  box.rc = rc;
  await prepareTestRun(rc);
  const result = await driveEngine(runSegmentWithRetries(rc.ctx, 0));
  const fake = rc.host.sessions[0];
  const log = result.attempts[0]?.log;
  if (fake === undefined || log === undefined || log === null) throw new Error('no session or no log');
  return { rc, fake, result, log };
}

function actionAt(log: ExecutionLog, j: number): ActionRecord {
  const action = log.actions[j];
  if (action === undefined) throw new Error(`no action ${String(j)}`);
  return action;
}

const pathOf = (j: number): string => `/segments/0/actions/${String(j)}`;
const own = (reason: string): Json => ({ code: 'action_execution_failed', reason });
const timeoutOf = (call: FakePresentationCall | undefined): number | undefined =>
  (call as { params: { request: { timeoutMs?: number } } } | undefined)?.params.request.timeoutMs;
const sent = (log: ExecutionLog): boolean[] => log.uploads.map((u) => u.result !== 'not_sent');
/** The action at `j` failed with `error`, and nothing after it was uploaded or ran. */
function expectFailed({ log, result }: Ran, j: number, error: Json): void {
  expect(result.outcome).toBe('failed');
  expect(result.failure).toMatchObject({ category: 'action_failed', path: pathOf(j), contractError: error });
  expect(actionAt(log, j).status).toBe('failed');
  expect(log.actions.slice(j + 1).filter((a) => a.status !== 'not_run')).toEqual([]);
}

// ---- The table of FR-041 ---------------------------------------------------------------------------------------------

const PANEL = 'env.envelope_panel';
const POPUP = 'osc.wave_popup';
const TOOLTIP = 'filter.cutoff_control.tooltip';

interface Row {
  readonly name: string;
  readonly before: readonly Json[];
  readonly action: Json;
  /** The state the log must have found; a part of it. */
  readonly state: Json;
  /** Makes the plugin's `completed` untrue; by default nothing changes. */
  readonly disagree?: (plugin: FakePresentation) => FakePresentationScript;
}
const ROWS: readonly Row[] = [
  { name: 'select', before: [], action: act('select', 'page.filter'), state: { 'page.filter': { selected: true } } },
  { name: 'select_page', before: [], action: selectPage('page.filter'), state: { 'page.filter': { selected: true } } },
  { name: 'open of a popup', before: [], action: act('open', POPUP), state: { [POPUP]: { open: true } } },
  { name: 'close of a popup', before: [act('open', POPUP)], action: act('close', POPUP), state: { [POPUP]: { open: false } } },
  { name: 'expand', before: [], action: act('expand', PANEL), state: { [PANEL]: { expanded: true } } },
  { name: 'collapse', before: [act('expand', PANEL)], action: act('collapse', PANEL), state: { [PANEL]: { expanded: false } } },
  { name: 'open of a panel', before: [], action: act('open', PANEL), state: { [PANEL]: { expanded: true } } },
  { name: 'close of a panel', before: [act('open', PANEL)], action: act('close', PANEL), state: { [PANEL]: { expanded: false } } },
  { name: 'show_tooltip', before: [act('select', 'page.filter')], action: act('show_tooltip', TOOLTIP),
    state: { [TOOLTIP]: { tooltipVisible: true } } },
  { name: 'hide_tooltip', before: [act('select', 'page.filter'), act('show_tooltip', TOOLTIP)],
    action: act('hide_tooltip', TOOLTIP), state: { [TOOLTIP]: { tooltipVisible: false } } },
  { name: 'scroll_to', before: [], action: act('scroll_to', 'main.voice_region'),
    state: { 'main.voice_region': { visible: true }, 'main.voice_scroll': { scrollFraction: { vertical: 0 } } },
    disagree: (plugin) => { // another page hides the region before the plugin reports the end
      setTimeout(() => {
        plugin.change('page.filter', 'selected', true);
      }, 10);
      return { delayMs: 30, applies: false };
    } },
  { name: 'reset_presentation_state', before: [act('expand', PANEL)], action: act('reset_presentation_state'),
    state: { [PANEL]: { expanded: false }, 'page.main': { selected: true } } },
];

describe('a must-complete action succeeds when the plugin says so and its state agrees', () => {
  /** Every piece carries a set, so every piece is uploaded. */
  const actionsOf = ({ before, action }: Row): Json[] =>
    [...before.flatMap((b, i) => [b, wait(300), { ...SET, value: 0.25 + i / 8 }]), action, wait(300), SET, wait(1000)];

  it.each(ROWS)('$name: the segment goes on when the state agrees', async (row) => {
    const { result, log } = await run(actionsOf(row));
    expect(result.failure).toBeUndefined();
    expect(result.outcome).toBe('completed');
    expect(log.actions.every((a) => a.status === 'ok')).toBe(true);
    expect(sent(log)).toEqual(Array(row.before.length + 2).fill(true));

    const { live } = actionAt(log, row.before.length * 3);
    expect(live?.presentation).toMatchObject({ status: 'completed', checkedState: row.state });
    expect(live?.presentation?.elementId).toBe(row.action.elementId ?? row.action.pageId);
    expect(live?.presentation?.operationId).toBeGreaterThan(0);
    expect(live?.presentation?.completedAt).toBe(live?.completedAt);
    expect(live?.presentation?.error).toBeUndefined();
    expect(live?.issuedAt).toBeDefined();
    expect(live?.completionSample).toBeGreaterThanOrEqual(live?.issueSample ?? Infinity);
  });

  it.each(ROWS)('$name: the attempt fails when the state disagrees', async (row) => {
    const ran = await run(actionsOf(row), ({ index, plugin }) =>
      (index === row.before.length ? row.disagree?.(plugin) ?? { applies: false } : undefined));
    const j = row.before.length * 3;
    expectFailed(ran, j, own('state_disagrees'));
    expect(sent(ran.log)).toEqual([...Array<boolean>(row.before.length + 1).fill(true), false]);
    const { live } = actionAt(ran.log, j);
    expect(live?.presentation).toMatchObject({ status: 'completed', error: own('state_disagrees') });
    expect(live?.presentation?.checkedState).toBeDefined();
  });

  it('select_page of a nested page sends one request, its ancestor tab first', async () => {
    const snapshot = exampleSnapshot();
    const filter = snapshot.authoring.pages.find((p) => p.id === 'page.filter');
    if (filter === undefined) throw new Error('no page.filter');
    const nested: Snapshot = { ...snapshot, authoring: { ...snapshot.authoring,
      pages: [...snapshot.authoring.pages, { ...filter, id: 'main.filter_tab', name: 'Filter controls' }] } };
    const { fake, result } = await run([selectPage('main.filter_tab'), wait(300), SET, wait(1000)], undefined,
      { snapshot: nested });
    expect(result.outcome).toBe('completed');
    expect(issuedOf(fake)).toEqual([expect.objectContaining({ method: 'presentation.setState', params: { request: {
      changes: [{ elementId: 'page.filter', property: 'selected', value: true },
        { elementId: 'main.filter_tab', property: 'selected', value: true }],
      schemaRevision: 1, schemaGeneration: 1, timeoutMs: expect.any(Number) as number } } })]);
  });

  it('a contract error of the plugin is the failure, with its code and reason, and is in the log', async () => {
    const error = { code: 'element_unavailable', reason: 'not_now', message: 'The plugin says no.' } as const;
    const ran = await run([act('select', 'page.filter'), wait(300), SET, wait(1000)], () => ({ delayMs: 20, end: error }));
    expectFailed(ran, 0, { code: 'element_unavailable', reason: 'not_now' });
    expect(ran.result.failure?.presentation).toEqual({ action: 'select', elementId: 'page.filter' });
    expect(actionAt(ran.log, 0).live?.presentation).toMatchObject({ status: 'failed', error });
  });
});

// ---- The 300 ms ------------------------------------------------------------------------------------------------------

describe('the time a must-complete action has', () => {
  /** The operation ends `ms` after the action's own time `ofMs`; the plugin takes no notice of the request's timeout. */
  const endsAfter = (ms: number, ofMs: number): Script => ({ atMs }) =>
    ({ delayMs: ofMs + ms - atMs, ignoresTimeout: true });
  // The next set stands 500 ms later: a host takes nothing for a sample that has passed.
  const MIDDLE = [SET, wait(500), act('select', 'page.filter'), wait(500), SET, wait(1000)];
  const AT_THE_END = [SET, wait(1000), act('select', 'page.filter')];

  it('passes when it completes 300 ms after its time; nothing after it is uploaded before', async () => {
    const uploadsAt: number[] = [];
    const { fake, result, log } = await run(MIDDLE, endsAfter(300, 500), { wrapHost: (host) => new Proxy(host, {
      get(target, prop) {
        const value: unknown = Reflect.get(target, prop, target);
        if (prop === 'uploadSchedule') uploadsAt.push(performance.now());
        return typeof value === 'function' ? (value as (...a: unknown[]) => unknown).bind(target) : value;
      },
    }) });
    expect(result.failure).toBeUndefined();
    expect(result.outcome).toBe('completed');
    expect(sent(log)).toEqual([true, true]);
    const [select] = issuedOf(fake);
    const query = fake.presentation?.calls.findLast((c) => c.method === 'presentation.getState' && c.sample !== null);
    expect(uploadsAt).toHaveLength(2);
    expect(uploadsAt[0]).toBeLessThan(select?.ms ?? 0);
    expect(uploadsAt[1]).toBeGreaterThanOrEqual(query?.ms ?? Infinity);
    expect(query?.ms).toBeGreaterThanOrEqual((select?.ms ?? Infinity) + 250);
  });

  it('fails when it completes at 301 ms, and nothing after it is uploaded', async () => {
    const ran = await run(MIDDLE, endsAfter(301, 500));
    expectFailed(ran, 2, own('completed_late'));
    expect(sent(ran.log)).toEqual([true, false]);
  });

  it('the request carries the time that is left at the issue', async () => {
    const left: number[] = [];
    const { fake } = await run(MIDDLE, ({ atMs }) => {
      left.push(800 - atMs);
      return undefined;
    });
    expect(issuedOf(fake).map(timeoutOf)).toEqual(left);
    expect(left).toHaveLength(1);
    expect(left[0]).toBeLessThanOrEqual(300);
    expect(left[0]).toBeGreaterThanOrEqual(250);
  });

  it('a plugin that keeps the request\'s timeout fails the action with its own code', async () => {
    expectFailed(await run(MIDDLE, () => ({ delayMs: 400 })), 2, { code: 'operation_timeout' });
  });

  it('at the final cursor: 300 ms pass, and the take waits for them', async () => {
    const { result, log } = await run(AT_THE_END, endsAfter(300, 1000));
    expect(result.failure).toBeUndefined();
    expect(result.outcome).toBe('completed');
    const cs = log.take?.contentStartSample ?? NaN;
    expect(actionAt(log, 2).live?.completionSample).toBeGreaterThanOrEqual(cs + 1300 * PER_MS);
    // Nothing follows it, so nothing is uploaded for a time that has passed.
    expect(sent(log)).toEqual([true, false]);
  });

  it('at the final cursor: 301 ms fail', async () => {
    expectFailed(await run(AT_THE_END, endsAfter(301, 1000)), 2, own('completed_late'));
  });

  it('an action that would be issued more than 50 ms late is not sent and fails', async () => {
    const box: { target: number | null; jumped: boolean } = { target: null, jumped: false };
    const ran = await run(MIDDLE, undefined, {
      capture: { attempts: [{ onStart: async (take) => {
        box.target = Number((await take.host.stats()).samples) + (1500 + 500) * PER_MS;
      } }] },
      wrapHost: (host) => new Proxy(host, {
        get(target, prop) {
          const value: unknown = Reflect.get(target, prop, target);
          if (prop === 'stats') {
            return async () => {
              const stats = await target.stats();
              if (box.jumped || box.target === null || Number(stats.samples) < box.target) return stats;
              box.jumped = true;
              return { ...stats, samples: box.target + 70 * PER_MS };
            };
          }
          return typeof value === 'function' ? (value as (...a: unknown[]) => unknown).bind(target) : value;
        },
      }),
    });
    expectFailed(ran, 2, own('issued_late'));
    expect(ran.result.failure?.presentation).toEqual({ action: 'select', elementId: 'page.filter' });
    expect(issuedOf(ran.fake)).toEqual([]);
    expect(actionAt(ran.log, 2).live).toEqual({ latenessMs: expect.any(Number) as number });
    expect(actionAt(ran.log, 2).live?.latenessMs).toBeGreaterThan(50);
    expect(ran.rc.events.filter((e) => e.type === 'action_started' && e.path === pathOf(2))).toEqual([]);
  });
});

// ---- A reset that waits ----------------------------------------------------------------------------------------------

describe('a reset waits for the highlight before it, and keeps its own deadline', () => {
  const ACTIONS = [SET, wait(500), act('highlight', POPUP), act('reset_presentation_state'), wait(500), SET, wait(1000)];
  /** The highlight ends `highlightMs` after the cursor time that both share, the reset `resetMs` after it. */
  const ends = (highlightMs: number, resetMs: number): Script => ({ index, atMs }) =>
    ({ delayMs: 500 + (index === 0 ? highlightMs : resetMs) - atMs, ignoresTimeout: true });

  it('200 ms: it has at most 100 ms, and passes when it completes 300 ms after its own time', async () => {
    const { fake, result, log } = await run(ACTIONS, ends(200, 300));
    expect(result.failure).toBeUndefined();
    expect(result.outcome).toBe('completed');
    const [highlight, reset] = issuedOf(fake);
    expect([highlight?.method, reset?.method]).toEqual(['presentation.performAction', 'presentation.resetState']);
    expect(timeoutOf(reset)).toBeLessThanOrEqual(100);
    expect(timeoutOf(reset)).toBeGreaterThanOrEqual(50);
    expect(actionAt(log, 2).live?.presentation?.status).toBe('completed');
    // The 50 ms count from the end of the wait.
    expect(actionAt(log, 3).live?.latenessMs).toBeLessThanOrEqual(50);
    expect(actionAt(log, 3).live?.issueSample)
      .toBeGreaterThanOrEqual(actionAt(log, 2).live?.completionSample ?? Infinity);
  });

  it('200 ms: it fails when it completes 301 ms after its own time', async () => {
    const ran = await run(ACTIONS, ends(200, 301));
    expectFailed(ran, 3, own('completed_late'));
    expect(ran.result.failure?.presentation).toEqual({ action: 'reset_presentation_state' });
    expect(actionAt(ran.log, 2).status).toBe('ok');
  });

  it('300 ms: it is not sent and fails', async () => {
    const ran = await run(ACTIONS, ends(300, 300));
    expectFailed(ran, 3, own('issued_late'));
    expect(actionAt(ran.log, 2).status).toBe('ok');
    expect(issuedOf(ran.fake).map((c) => c.method)).toEqual(['presentation.performAction']);
    expect(ran.rc.events.filter((e) => e.type === 'action_started' && e.path === pathOf(3))).toEqual([]);
  });
});

// ---- load_preset -----------------------------------------------------------------------------------------------------

describe('load_preset on the same path', () => {
  const presetId = exampleSnapshot().authoring.presets[0]?.id ?? '';
  /** Without a set after it, whose start value the engine would read before the take with the same load. */
  const ACTIONS = [{ type: 'load_preset', presetId }, wait(1000)];

  it('completes without a presentation member', async () => {
    const { result, log } = await run(ACTIONS, undefined, { host: { presetLoadDelayMs: 100 } });
    expect(result.outcome).toBe('completed');
    expect(Object.keys(actionAt(log, 0).live ?? {}).sort()).toEqual(
      ['completedAt', 'completionSample', 'issueSample', 'issuedAt', 'latenessMs']);
  });

  it.each([
    ['refused', { refusePresets: [presetId] }, /^load_preset at \/segments\/0\/actions\/0 was refused: preset_refused: /],
    ['too slow', { presetLoadDelayMs: 400 },
      /^load_preset at \/segments\/0\/actions\/0 did not complete within the 300 ms settle time$/],
  ])('%s: its message and category stay, without a contract error', async (_, host, message) => {
    const { result } = await run(ACTIONS, undefined, { host });
    expect(result.failure).toEqual({ category: 'action_failed', path: pathOf(0),
      message: expect.stringMatching(message) as string });
  });
});
