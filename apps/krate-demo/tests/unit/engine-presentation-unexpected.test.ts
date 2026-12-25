// SC-036: what the plugin reports during a recording and no action asked for (specs/krate-demo-phase12/spec.md FR-069), the
// events that got lost (FR-008) and an editor that somebody closes (plan.md PD13; section 3.12 "Unexpected changes",
// "Dropped events", "Closed editor"; tasks.md T072). Every case drives `runSegmentWithRetries` on the fake engine host with
// the scripted plugin (tests/helpers/fake-presentation.ts), the scripted capture and vitest's fake timers. A block is
// 10 ms, the step of the clock, so the loop's sample and the clock agree at every look.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import { renderRunReport } from '../../src/cli/run-command.ts';
import type { Warning } from '../../src/engine/categories.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import type { RunRecord } from '../../src/engine/jobs.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import type { FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type { FakePresentation, FakePresentationCall, FakePresentationScript } from '../helpers/fake-presentation.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-unexpected-');
const track = useEngineHarness();

const SCHEMA = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
const CAPABILITIES = readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities;
const PER_MS = 48;
const CFG = { retries: 0,
  process: { ...TEST_RUN_CONFIGURATION.process, sampleRate: PER_MS * 1000, blockSize: PER_MS * 10 } };

type Json = Record<string, unknown>;
const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const act = (action: string, elementId?: string, args?: Json): Json => ({ type: 'presentation', action,
  ...(elementId === undefined ? {} : { elementId }), ...(args === undefined ? {} : { arguments: args }) });
const POPUP = 'osc.wave_popup';
const PANEL = 'env.envelope_panel';
const SCROLL = 'main.voice_scroll';

type Moment = (plugin: FakePresentation, fake: FakeEngineSession) => void;
type Script = (call: FakePresentationCall, plugin: FakePresentation) => FakePresentationScript | undefined;

interface Ran {
  readonly rc: TestRunContext; readonly fake: FakeEngineSession; readonly result: SegmentRunResult;
  readonly log: ExecutionLog; readonly record: RunRecord;
}

/**
 * Runs the one segment of `actions`. `moments` lists what happens in the editor, by the segment's time in ms; `script` is
 * asked for each request of the plugin while the loop runs.
 */
async function run(actions: readonly Json[], moments: readonly (readonly [number, Moment])[] = [], script?: Script,
  more: RunContextOverrides = {}): Promise<Ran> {
  const box: { rc?: TestRunContext } = {};
  const pluginOf = (): FakePresentation | null => box.rc?.host.sessions[0]?.presentation ?? null;
  const rc = track(await makeRunContext(fs.mkdtempSync(path.join(temp.path, 'run-')), { demo: oneSegmentFile(actions),
    snapshot: exampleSnapshot(), cfg: CFG, live: { presentationSchema: SCHEMA, presentationCapabilities: CAPABILITIES },
    host: { presentation: { schema: SCHEMA, script: (call) => {
      const plugin = pluginOf();
      return call.sample === null || plugin === null ? undefined : script?.(call, plugin);
    } } }, ...more }));
  box.rc = rc;
  await prepareTestRun(rc);
  const left = [...moments];
  const result = await driveEngine(runSegmentWithRetries(rc.ctx, 0), () => {
    const fake = rc.host.sessions[0];
    const take = rc.events.find((e) => e.type === 'take_started');
    const plugin = pluginOf();
    if (fake === undefined || plugin === null || take === undefined) return;
    const atMs = (fake.core.sampleClock().loopSample - take.contentStartSample) / PER_MS;
    for (let next = left[0]; next !== undefined && atMs >= next[0]; next = left[0]) {
      left.shift();
      next[1](plugin, fake);
    }
  });
  expect(left).toEqual([]);
  const fake = rc.host.sessions[0];
  const log = result.attempts[0]?.log;
  if (fake === undefined || log === undefined || log === null) throw new Error('no session or no log');
  const record = JSON.parse(fs.readFileSync(rc.ctx.journal.recordPath, 'utf8')) as RunRecord;
  return { rc, fake, result, log, record };
}

const named = (warnings: readonly Warning[], name: Warning['name']): readonly string[] =>
  warnings.flatMap((w) => (w.name === name ? [w.message] : []));
const unexpectedOf = ({ log }: Ran): readonly string[] => named(log.warnings, 'presentation_changed_unexpectedly');
/** The times that a warning names, in ms of the segment. */
const timesIn = (message: string | undefined): readonly number[] =>
  [...(message ?? '').matchAll(/(-?\d+) ms/g)].map((m) => Number(m[1]));

function expectNear(times: readonly number[], expected: readonly number[]): void {
  expect(times).toHaveLength(expected.length);
  expected.forEach((ms, i) => {
    expect(times[i]).toBeGreaterThanOrEqual(ms);
    expect(times[i]).toBeLessThanOrEqual(ms + 20);
  });
}

function expectCompleted({ result }: Ran): void {
  expect(result.failure).toBeUndefined();
  expect(result.outcome).toBe('completed');
}

/** The queries for the state of every element while the loop ran. */
const fullQueries = (fake: FakeEngineSession): number => (fake.presentation?.calls ?? []).filter((c) =>
  c.method === 'presentation.getState' && c.sample !== null && c.params.request.elementIds === undefined).length;

describe('a change that no action asked for', () => {
  it('keeps the take and gives a warning with the element and the time, in the log, the run record and the report', async () => {
    const ran = await run([wait(1000)], [[400, (plugin) => {
      plugin.change(POPUP, 'open', true);
    }]]);
    expectCompleted(ran);
    const messages = unexpectedOf(ran);
    expect(messages).toHaveLength(1);
    const [message = ''] = messages;
    expect(message).toContain(POPUP);
    expect(message).toContain('(open)');
    expectNear(timesIn(message), [400]);

    expect(named(ran.rc.ctx.warnings, 'presentation_changed_unexpectedly')).toEqual([message]);
    expect(ran.record.warnings).toContainEqual({ name: 'presentation_changed_unexpectedly', message, segmentId: 'intro' });
    expect(renderRunReport(ran.record)).toContain(message);
    expect(fullQueries(ran.fake)).toBe(0);
  });

  it('two changes of one element give one warning with the count and both times', async () => {
    const ran = await run([wait(1000)], [
      [300, (plugin) => {
        plugin.scroll(SCROLL, { vertical: 0.25, horizontal: 0 });
      }],
      [700, (plugin) => {
        plugin.scroll(SCROLL, { vertical: 0.5, horizontal: 0 });
      }]]);
    expectCompleted(ran);
    const messages = unexpectedOf(ran);
    expect(messages).toHaveLength(1);
    expect(messages[0]).toContain(SCROLL);
    expect(messages[0]).toContain('2 times');
    expectNear(timesIn(messages[0]), [300, 700]);
  });

  it('two elements give a warning each', async () => {
    const ran = await run([wait(1000)], [[300, (plugin) => {
      plugin.change(POPUP, 'open', true);
      plugin.change(PANEL, 'expanded', true);
    }]]);
    expectCompleted(ran);
    expect(unexpectedOf(ran)).toEqual([expect.stringContaining(POPUP), expect.stringContaining(PANEL)]);
  });

  it('is told of a take that fails, too', async () => {
    const ran = await run([wait(1000)], [[400, (plugin) => {
      plugin.change(POPUP, 'open', true);
    }]], undefined, { capture: { attempts: [{ fail: { at: 'recording', category: 'recorder_stalled', afterMs: 2200 } }] } });
    expect(ran.result.failure).toMatchObject({ category: 'capture_failed', reason: 'recorder_stalled' });
    expect(unexpectedOf(ran)).toHaveLength(1);
    expectNear(timesIn(unexpectedOf(ran)[0]), [400]);
  });

  it('a timed highlight that goes before its duration gives one', async () => {
    const ran = await run([wait(200), act('highlight', PANEL, { durationMs: 600 }), wait(1000)], [[500, (plugin) => {
      plugin.change(PANEL, 'highlighted', false);
    }]]);
    expectCompleted(ran);
    const messages = unexpectedOf(ran);
    expect(messages).toHaveLength(1);
    expect(messages[0]).toContain(`${PANEL} changed (highlighted)`);
    expectNear(timesIn(messages[0]), [500]);
  });
});

describe('no warning', () => {
  it('for the end of a timed highlight, which comes no earlier than its duration', async () => {
    const ran = await run([wait(200), act('highlight', PANEL, { durationMs: 600 }), wait(1000)]);
    expectCompleted(ran);
    expect(ran.log.warnings).toEqual([]);
  });

  it('for what the file\'s own actions change, the initial steps and the reset at the end included', async () => {
    const ran = await run([act('open', POPUP), wait(300), act('highlight', PANEL), wait(300), act('select', 'page.filter'),
      wait(300), act('reset_presentation_state'), wait(300), act('expand', PANEL), wait(300)]);
    expectCompleted(ran);
    expect(ran.log.warnings).toEqual([]);
    expect(ran.record.warnings).toEqual([]);
  });

  it('for a visible flip alone', async () => {
    const ran = await run([wait(1000)], [[400, (_, fake) => {
      fake.core.notify('presentation.events', { events: [{ sequence: 9000, type: 'element_visibility_changed',
        elementId: 'filter.cutoff_control', state: { visible: true, available: true } }] });
    }]]);
    expectCompleted(ran);
    expect(ran.log.warnings).toEqual([]);
  });
});

describe('lost events', () => {
  const droppedOf = ({ log }: Ran): readonly string[] => named(log.warnings, 'presentation_events_dropped');
  const labels = ({ rc }: Ran): readonly (string | undefined)[] =>
    rc.capture.calls.flatMap((c) => (c.method === 'finish' ? c.content.visibleChanges.map((v) => v.label) : []));

  /** The state events of the next change are lost while `action` runs. */
  const losing = (action: string): Script => (call, plugin) => {
    if (call.method !== 'presentation.performAction' || call.params.request.action !== action) return undefined;
    plugin.loseEvents(1);
    return { delayMs: 100 };
  };

  it('of a running action: one full query, one warning, and an entry because the state differs', async () => {
    const ran = await run([wait(300), act('open', POPUP), wait(700)], [], losing('open'));
    expectCompleted(ran);
    expect(fullQueries(ran.fake)).toBe(1);
    expect(droppedOf(ran)).toEqual([expect.stringContaining('1 ')]);
    expect(named(ran.record.warnings, 'presentation_events_dropped')).toEqual(droppedOf(ran));
    expect(unexpectedOf(ran)).toEqual([]);
    expect(labels(ran)).toEqual(['/segments/0/actions/1']);
  });

  it('of an action that changed nothing: the same query and warning, and no entry', async () => {
    const ran = await run([wait(300), act('close', POPUP), wait(700)], [], losing('close'));
    expectCompleted(ran);
    expect(fullQueries(ran.fake)).toBe(1);
    expect(droppedOf(ran)).toHaveLength(1);
    expect(labels(ran)).toEqual([]);
  });

  it('of a change that nobody asked for: no warning about it, and the next change is judged by the queried state', async () => {
    const ran = await run([wait(1000)], [
      [300, (plugin) => {
        plugin.loseEvents(1);
        plugin.change(POPUP, 'open', true);
      }],
      [600, (plugin) => {
        plugin.change(POPUP, 'open', false);
      }]]);
    expectCompleted(ran);
    expect(fullQueries(ran.fake)).toBe(1);
    expect(droppedOf(ran)).toHaveLength(1);
    expect(unexpectedOf(ran)).toHaveLength(1);
    expectNear(timesIn(unexpectedOf(ran)[0]), [600]);
  });

  it('a query that is refused is asked again at the next look, and the action still gets its entry', async () => {
    let queries = 0;
    const lose = losing('open');
    const ran = await run([wait(300), act('open', POPUP), wait(700)], [], (call, plugin) => {
      if (call.method === 'presentation.getState' && call.params.request.elementIds === undefined) {
        queries += 1;
        return queries === 1 ? { refuse: { code: 'action_execution_failed', message: 'Not now.' } } : undefined;
      }
      return lose(call, plugin);
    });
    expectCompleted(ran);
    expect(fullQueries(ran.fake)).toBe(2);
    expect(droppedOf(ran)).toHaveLength(1);
    expect(labels(ran)).toEqual(['/segments/0/actions/1']);
  });

  it('without a loss there is no such query', async () => {
    const ran = await run([wait(300), act('open', POPUP), wait(700)]);
    expectCompleted(ran);
    expect(fullQueries(ran.fake)).toBe(0);
    expect(ran.log.warnings).toEqual([]);
  });
});

describe('an editor that somebody closes', () => {
  /** The capture ends the take in the turn of the host's `editor.closed`. */
  const CLOSED = { capture: { attempts: [{ fail: { at: 'recording', category: 'window_closed',
    afterMs: 'editor.closed' } }] } } as const;
  const ACTIONS = [wait(500), act('highlight', PANEL), wait(1000)];
  const neverEnds: Script = (call) => (call.method === 'presentation.performAction' ? { end: 'never' } : undefined);
  const windowCloses: Moment = (_, fake) => {
    fake.core.notify('editor.closed', { byUser: true });
  };
  const operationsEnd: Moment = (plugin) => {
    plugin.editorClosed();
  };

  /** The loop stops with the take, so the late record comes on the clock. */
  const operationsEndLate: Moment = (plugin) => {
    setTimeout(() => {
      plugin.editorClosed();
    }, 110);
  };

  it.each<[string, Moment]>([
    ['at once', operationsEnd], ['100 ms later', operationsEndLate],
  ])('during a highlight whose record comes %s: the highlight is the failure, not the window', async (_, end) => {
    const { fake, result, log } = await run(ACTIONS, [[590, windowCloses], [590, end]], neverEnds, CLOSED);
    expect(result.outcome).toBe('failed');
    expect(result.failure).toMatchObject({ category: 'action_failed', path: '/segments/0/actions/1',
      contractError: { code: 'operation_cancelled', reason: 'editor_closed' },
      presentation: { action: 'highlight', elementId: PANEL } });
    expect(log.actions[1]).toMatchObject({ status: 'failed', live: { presentation: { status: 'cancelled' } } });
    // The capture still says what ended the take.
    expect(log.capture?.category).toBe('window_closed');
    // There is no editor left to reset.
    expect(log.cleanup.presentationReset).toMatchObject({ result: 'skipped' });
    expect(fake.presentation?.calls.filter((c) => c.method === 'presentation.resetState')).toHaveLength(1); // step 5
  });

  it('the record is waited for 300 ms and no longer: without one the closed window is the failure', async () => {
    // The host answers no wait any more, so the highlight has no end. The capture clears the schedule when it
    // ends the take; the cleanup, which waited, starts with the last clear.
    const cleanupAt: number[] = [];
    const { rc, result } = await run(ACTIONS, [
      [400, (_, fake) => {
        fake.core.on('presentation.waitForOperation', () => 'none');
      }],
      [590, windowCloses]], neverEnds, { ...CLOSED, wrapHost: (host) => new Proxy(host, {
      get(target, prop) {
        const value: unknown = Reflect.get(target, prop, target);
        if (prop === 'clearSchedule') cleanupAt.push(performance.now());
        return typeof value === 'function' ? (value as (...a: unknown[]) => unknown).bind(target) : value;
      },
    }) });
    expect(result.failure).toMatchObject({ category: 'capture_failed', reason: 'window_closed' });
    const waitedMs = (cleanupAt.at(-1) ?? NaN) - (rc.capture.calls.find((c) => c.method === 'abort')?.atMs ?? NaN);
    expect(waitedMs).toBeGreaterThanOrEqual(300);
    expect(waitedMs).toBeLessThanOrEqual(330);
  });

  it('with no action unfinished the closed window is the failure', async () => {
    const { result, log } = await run(ACTIONS, [[590, windowCloses], [590, operationsEnd]], undefined, CLOSED);
    expect(result.failure).toMatchObject({ category: 'capture_failed', reason: 'window_closed' });
    expect(log.actions[1]?.status).toBe('ok');
    expect(log.cleanup.presentationReset).toMatchObject({ result: 'skipped' });
  });
});
