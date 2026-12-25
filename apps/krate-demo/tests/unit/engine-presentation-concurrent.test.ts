// SC-016: the concurrent live actions of a recording, and what waits for them (specs/krate-demo-phase12/spec.md FR-028,
// FR-043, FR-044, FR-047, DS12; plan.md section 3.12 "The poll loop"; tasks.md T071). Every case drives
// `runSegmentWithRetries` on the fake engine host with the scripted plugin (tests/helpers/fake-presentation.ts), the
// scripted capture and vitest's fake timers. A block is 10 ms, the period of the poll, so the loop's sample and the clock
// agree at every look.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import type { ActionRecord, ExecutionLog } from '../../src/engine/execution-log.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { TestRunContext } from '../helpers/engine-run-context.ts';
import type { FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type { FakePresentationCall, FakePresentationScript } from '../helpers/fake-presentation.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-concurrent-');
const track = useEngineHarness();

const SCHEMA = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
const CAPABILITIES = readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities;
const PER_MS = 48;
const CFG = { retries: 0,
  process: { ...TEST_RUN_CONFIGURATION.process, sampleRate: PER_MS * 1000, blockSize: PER_MS * 10 } };

type Json = Record<string, unknown>;
const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const SET: Json = { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.75 };
const act = (action: string, elementId?: string): Json =>
  ({ type: 'presentation', action, ...(elementId === undefined ? {} : { elementId }) });
const POPUP = 'osc.wave_popup';
const CUTOFF = 'filter.cutoff_control';

const STARTING: ReadonlySet<string> = new Set(['presentation.performAction', 'presentation.setState',
  'presentation.clearAllHighlights', 'presentation.resetState']);
/** The requests that started an operation while the loop ran, so neither an initial step nor the cleanup. */
const issuedOf = (fake: FakeEngineSession): readonly FakePresentationCall[] =>
  (fake.presentation?.calls ?? []).filter((c) => c.sample !== null && STARTING.has(c.method));

interface Ran {
  readonly rc: TestRunContext; readonly fake: FakeEngineSession; readonly result: SegmentRunResult;
  readonly log: ExecutionLog; readonly contentStart: number;
}

/** Runs the one segment of `demo`; `scripts[i]` is what the plugin does with the `i`th action the engine issues. */
async function run(demo: unknown, scripts: readonly FakePresentationScript[] = [], schema = SCHEMA): Promise<Ran> {
  const box: { rc?: TestRunContext } = {};
  const script = (call: FakePresentationCall): FakePresentationScript | undefined => {
    const fake = box.rc?.host.sessions[0];
    if (call.sample === null || !STARTING.has(call.method) || fake === undefined) return undefined;
    return scripts[issuedOf(fake).length - 1];
  };
  const rc = track(await makeRunContext(fs.mkdtempSync(path.join(temp.path, 'run-')), { demo, snapshot: exampleSnapshot(), cfg: CFG,
    live: { presentationSchema: schema, ...(schema === SCHEMA ? { presentationCapabilities: CAPABILITIES } : {}) },
    host: { presentation: { schema, script } } }));
  box.rc = rc;
  await prepareTestRun(rc);
  const result = await driveEngine(runSegmentWithRetries(rc.ctx, 0));
  const fake = rc.host.sessions[0];
  const log = result.attempts[0]?.log;
  if (fake === undefined || log === undefined || log === null) throw new Error('no session or no log');
  return { rc, fake, result, log, contentStart: log.take?.contentStartSample ?? NaN };
}

function actionAt(log: ExecutionLog, j: number): ActionRecord {
  const action = log.actions[j];
  if (action === undefined) throw new Error(`no action ${String(j)}`);
  return action;
}

function issuedAt(fake: FakeEngineSession, i: number): FakePresentationCall & { readonly sample: number } {
  const call = issuedOf(fake)[i];
  if (call === undefined || call.sample === null) throw new Error(`no issued action ${String(i)}`);
  return call as FakePresentationCall & { readonly sample: number };
}

const pathOf = (j: number): string => `/segments/0/actions/${String(j)}`;
const own = (reason: string): Json => ({ code: 'action_execution_failed', reason });
const startsOf = (rc: TestRunContext, j: number): readonly number[] =>
  rc.events.flatMap((e) => (e.type === 'action_started' && e.path === pathOf(j) ? [e.sample] : []));

function expectCompleted({ result, log }: Ran): void {
  expect(result.failure).toBeUndefined();
  expect(result.outcome).toBe('completed');
  expect(log.actions.filter((a) => a.status !== 'ok')).toEqual([]);
}

describe('a highlight at the same time as a tab selection', () => {
  const ACTIONS = oneSegmentFile(
    [wait(500), act('select', 'page.filter'), act('highlight', CUTOFF), wait(300), SET, wait(1000)]);

  it('is issued after its success and within 50 ms, and announced once, at its issue', async () => {
    const ran = await run(ACTIONS, [{ delayMs: 150 }, { delayMs: 200 }]);
    expectCompleted(ran);
    const { rc, fake, log, contentStart } = ran;
    const success = actionAt(log, 1).live?.completionSample ?? NaN;
    expect(success).toBeGreaterThanOrEqual(contentStart + 650 * PER_MS);
    const highlight = issuedAt(fake, 1);
    expect(highlight.sample).toBeGreaterThanOrEqual(success);
    expect(highlight.sample).toBeLessThanOrEqual(success + 50 * PER_MS);
    // It has the whole settle time from its issue.
    expect(highlight.params).toMatchObject({ request: { elementId: CUTOFF, action: 'highlight', timeoutMs: 300 } });

    const { live, started, ended, sample } = actionAt(log, 2);
    expect(sample).toBe(500 * PER_MS);
    expect(live?.latenessMs).toBeLessThanOrEqual(50);
    expect(live?.presentation).toEqual({ elementId: CUTOFF, operationId: expect.any(Number) as number, status: 'completed',
      completedAt: live?.completedAt });
    expect(startsOf(rc, 2)).toEqual([(live?.issueSample ?? NaN) - contentStart]);
    expect(started?.absoluteSample).toBe(live?.issueSample);
    expect(ended.absoluteSample).toBe(live?.completionSample);
  });

  it('is not run when the selection fails', async () => {
    const { rc, fake, result, log } = await run(ACTIONS, [{ applies: false }]);
    expect(result.failure).toMatchObject({ path: pathOf(1), contractError: own('state_disagrees') });
    expect(issuedOf(fake)).toHaveLength(1);
    expect(actionAt(log, 2)).toMatchObject({ status: 'not_run', started: null });
    expect(startsOf(rc, 2)).toEqual([]);
  });
});

describe('nothing waits for a highlight', () => {
  const ACTIONS = oneSegmentFile(
    [act('highlight', POPUP), wait(100), act('select', 'page.filter'), wait(300), SET, wait(1000)]);

  it('that never ends: the next must-complete action and its upload come in time, then the attempt fails', async () => {
    const { rc, fake, result, log, contentStart } = await run(ACTIONS, [{ end: 'never' }]);
    expect(actionAt(log, 2).status).toBe('ok');
    expect(issuedAt(fake, 1).sample - contentStart).toBeLessThanOrEqual(150 * PER_MS);
    expect(actionAt(log, 2).live?.completionSample).toBeLessThan(contentStart + 250 * PER_MS);
    expect(log.uploads.map((u) => u.result !== 'not_sent')).toEqual([true, true]);
    expect(fake.uploads.map((u) => u.refused)).toEqual([false, false]);

    expect(result.outcome).toBe('failed');
    expect(result.failure).toMatchObject({ category: 'action_failed', path: pathOf(0),
      contractError: own('completed_late'), presentation: { action: 'highlight', elementId: POPUP } });
    expect(actionAt(log, 0).status).toBe('failed');
    expect(actionAt(log, 0).live?.presentation).toMatchObject({ elementId: POPUP, error: own('completed_late') });
    expect(startsOf(rc, 0)).toHaveLength(1);
    expect(actionAt(log, 4).status).toBe('not_run');
  });

  it('that runs while another action fails: the log has the end the cleanup gave it', async () => {
    const { result, log } = await run(ACTIONS, [{ delayMs: 280 }, { applies: false }]);
    expect(result.failure).toMatchObject({ path: pathOf(2) });
    expect(actionAt(log, 0)).toMatchObject({ status: 'failed',
      live: { presentation: { elementId: POPUP, status: 'cancelled', error: { code: 'operation_cancelled' } } } });
  });
});

describe('a reset right after a highlight', () => {
  it('is issued after the highlight has completed, and the attempt succeeds', async () => {
    const ran = await run(oneSegmentFile(
      [wait(500), act('highlight', POPUP), act('reset_presentation_state'), wait(300), SET, wait(1000)]), [{ delayMs: 100 }]);
    expectCompleted(ran);
    const { fake, log } = ran;
    expect(issuedOf(fake).map((c) => c.method)).toEqual(['presentation.performAction', 'presentation.resetState']);
    expect(actionAt(log, 1).live?.presentation?.status).toBe('completed');
    expect(issuedAt(fake, 1).sample).toBeGreaterThanOrEqual(actionAt(log, 1).live?.completionSample ?? Infinity);
  });
});

describe('the upload', () => {
  it('of a file with only concurrent actions is 1 piece', async () => {
    const ran = await run(oneSegmentFile([SET, wait(300), act('highlight', POPUP), wait(300), SET, wait(300),
      act('clear_highlight', POPUP), wait(300), SET, act('clear_all_highlights'), wait(500)]), [{ delayMs: 250 }]);
    expectCompleted(ran);
    expect(ran.log.uploads).toHaveLength(1);
    expect(ran.fake.uploads).toHaveLength(1);
    expect(ran.fake.uploads[0]?.entries).toHaveLength(3);
    // The fixed actions after a highlight start with the piece; each highlight at its own issue.
    expect([2, 6, 9].map((j) => startsOf(ran.rc, j).length)).toEqual([1, 1, 1]);
  });
});

describe('the end of a segment', () => {
  it('show_filter_cutoff, whose last action is a clear_highlight at the final cursor, runs to the end', async () => {
    const ran = await run(readFixtureJson('example/show-filter-cutoff.json'), [{}, {}, { delayMs: 120 }],
      readFixtureJson('example/presentation-schema.json') as PresentationSchemaDocument);
    expectCompleted(ran);
    expect(issuedOf(ran.fake).map((c) => c.params)).toMatchObject([
      { request: { action: 'select', elementId: 'main.filter_tab' } },
      { request: { action: 'highlight', elementId: CUTOFF, arguments: { style: 'demo_focus' } } },
      { request: { action: 'clear_highlight', elementId: CUTOFF } }]);
    expect(ran.log.actions.at(-1)?.live?.completionSample).toBeGreaterThanOrEqual(ran.contentStart + 5420 * PER_MS);
  });

  const DURATION_MS = 1000;
  const ACTIONS = oneSegmentFile([SET, wait(DURATION_MS), act('select', 'page.filter'), act('highlight', CUTOFF)]);
  /** The selection completes 300 ms after the final cursor: 300 ms less than its lateness after its issue. */
  const endsWith = async (highlightMs: number): Promise<Ran> => {
    const probe = await run(ACTIONS);
    const lateMs = (issuedAt(probe.fake, 0).sample - probe.contentStart) / PER_MS - DURATION_MS;
    return run(ACTIONS, [{ delayMs: 300 - lateMs, ignoresTimeout: true }, { delayMs: highlightMs, ignoresTimeout: true }]);
  };

  it('a highlight that waited there passes at 300 ms from its issue; the take ends at most 650 ms past', async () => {
    const ran = await endsWith(300);
    expectCompleted(ran);
    const select = issuedAt(ran.fake, 0);
    const finalCursorMs = select.ms - ((select.sample - ran.contentStart) / PER_MS - DURATION_MS);
    const finished = ran.rc.capture.calls.find((c) => c.method === 'finish');
    const pastMs = (finished?.atMs ?? NaN) - finalCursorMs;
    expect(pastMs).toBeGreaterThanOrEqual(600);
    expect(pastMs).toBeLessThanOrEqual(650);
  });

  it('it fails at 301 ms', async () => {
    const { result, log } = await endsWith(301);
    expect(result.failure).toMatchObject({ category: 'action_failed', path: pathOf(3), contractError: own('completed_late') });
    expect(log.actions.map((a) => a.status)).toEqual(['ok', 'ok', 'ok', 'failed']);
  });
});
