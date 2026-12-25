// SC-032: the markers of a recording with presentation actions (specs/krate-demo-phase12/spec.md FR-045; plan.md section
// 3.12 "Finish"; tasks.md T072). Every case drives `runSegmentWithRetries` on the fake engine host with the scripted plugin
// (tests/helpers/fake-presentation.ts), the scripted capture and vitest's fake timers. A block is 10 ms, the period of the
// poll, so the loop's sample and the clock agree at every look.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import type { TakeContent } from '../../src/capture/types.ts';
import type { ActionRecord, ExecutionLog } from '../../src/engine/execution-log.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { FakePresentationScript } from '../helpers/fake-presentation.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-markers-');
const track = useEngineHarness();

const SCHEMA = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
const CAPABILITIES = readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities;
const PER_MS = 48;
const CFG = { retries: 0,
  process: { ...TEST_RUN_CONFIGURATION.process, sampleRate: PER_MS * 1000, blockSize: PER_MS * 10 } };

type Json = Record<string, unknown>;
const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const SET: Json = { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.75 };
const SELECT: Json = { type: 'presentation', action: 'select', elementId: 'page.filter' };
const HIGHLIGHT: Json = { type: 'presentation', action: 'highlight', elementId: 'filter.cutoff_control' };
const MARKER: Json = { type: 'capture_marker', marker: 'filter_page' };

interface Ran {
  readonly result: SegmentRunResult; readonly log: ExecutionLog; readonly contentStart: number;
  /** What the recorder was told at the take's end; null when the take was not finished. */
  readonly content: TakeContent | null;
}

/** Runs the one segment of `actions`; `scripts` is what the plugin does with each action, by the action's name. */
async function run(actions: readonly Json[], scripts: Readonly<Record<string, FakePresentationScript>>): Promise<Ran> {
  const rc = track(await makeRunContext(fs.mkdtempSync(path.join(temp.path, 'run-')), { demo: oneSegmentFile(actions),
    snapshot: exampleSnapshot(), cfg: CFG, live: { presentationSchema: SCHEMA, presentationCapabilities: CAPABILITIES },
    host: { presentation: { schema: SCHEMA, script: (call) =>
      (call.method === 'presentation.performAction' ? scripts[call.params.request.action] : undefined) } } }));
  await prepareTestRun(rc);
  const result = await driveEngine(runSegmentWithRetries(rc.ctx, 0));
  const log = result.attempts[0]?.log;
  if (log === undefined || log === null) throw new Error('no log');
  const finish = rc.capture.calls.find((c) => c.method === 'finish');
  return { result, log, contentStart: log.take?.contentStartSample ?? NaN, content: finish?.content ?? null };
}

function actionAt(log: ExecutionLog, j: number): ActionRecord {
  const action = log.actions[j];
  if (action === undefined) throw new Error(`no action ${String(j)}`);
  return action;
}
const successOf = (log: ExecutionLog, j: number): number => actionAt(log, j).live?.completionSample ?? NaN;

function finished({ result, content }: Ran): TakeContent {
  expect(result.failure).toBeUndefined();
  expect(result.outcome).toBe('completed');
  if (content === null) throw new Error('the take was not finished');
  return content;
}

describe('a marker at the time of a tab selection', () => {
  const ACTIONS = [SET, wait(500), SELECT, MARKER, wait(500), SET, wait(500)];

  it('is recorded at the success of the selection, not at its own time', async () => {
    const ran = await run(ACTIONS, { select: { delayMs: 150 } });
    const { contentEndSample, markers } = finished(ran);
    const { log, contentStart } = ran;
    const success = successOf(log, 2);
    expect(success).toBeGreaterThanOrEqual(contentStart + 650 * PER_MS);
    expect(markers).toEqual([{ path: '/segments/0/actions/3', marker: 'filter_page', sample: success }]);
    expect(actionAt(log, 3)).toMatchObject({ status: 'ok', sample: 500 * PER_MS,
      live: { effectiveSample: success, delayedBy: success - (contentStart + 500 * PER_MS) } });
    // It lies inside the segment, so it does not move the content's end.
    expect(contentEndSample).toBe(contentStart + 1500 * PER_MS);
  });

  it('is not recorded when the selection fails', async () => {
    const { result, log, content } = await run(ACTIONS, { select: { delayMs: 150, applies: false } });
    expect(result.failure).toMatchObject({ path: '/segments/0/actions/2' });
    expect(content).toBeNull();
    expect(actionAt(log, 3)).toMatchObject({ status: 'not_run', started: null });
    expect(actionAt(log, 3).live).toBeUndefined();
    expect(log.capture?.markers).toEqual([]);
  });
});

it('a marker that stands later than the success keeps its own time', async () => {
  const ran = await run([SELECT, wait(300), MARKER, wait(700)], { select: { delayMs: 150 } });
  expect(finished(ran).markers.map((m) => m.sample)).toEqual([ran.contentStart + 300 * PER_MS]);
  expect(actionAt(ran.log, 2).live).toEqual({ effectiveSample: ran.contentStart + 300 * PER_MS, delayedBy: 0 });
});

it('a marker never waits for a highlight', async () => {
  const ran = await run([SELECT, wait(500), HIGHLIGHT, MARKER, wait(500)], { highlight: { delayMs: 250 } });
  expect(finished(ran).markers.map((m) => m.sample)).toEqual([ran.contentStart + 500 * PER_MS]);
  expect(successOf(ran.log, 2)).toBeGreaterThanOrEqual(ran.contentStart + 750 * PER_MS);
});

describe('at the final cursor', () => {
  it('the recorded content ends at the marker that waited for a selection', async () => {
    const ran = await run([SET, wait(1000), SELECT, MARKER], { select: { delayMs: 200 } });
    const { contentEndSample, markers } = finished(ran);
    const success = successOf(ran.log, 2);
    expect(success).toBeGreaterThanOrEqual(ran.contentStart + 1200 * PER_MS);
    expect(markers.map((m) => m.sample)).toEqual([success]);
    expect(contentEndSample).toBe(success);
  });

  it('a highlight that runs on after the marker does not move the end further', async () => {
    const ran = await run([SET, wait(1000), SELECT, MARKER, HIGHLIGHT],
      { select: { delayMs: 200 }, highlight: { delayMs: 200 } });
    const { contentEndSample, markers } = finished(ran);
    expect(markers.map((m) => m.sample)).toEqual([successOf(ran.log, 2)]);
    expect(contentEndSample).toBe(successOf(ran.log, 2));
    expect(successOf(ran.log, 4)).toBeGreaterThan(contentEndSample);
  });

  it('without a marker the content ends with the segment', async () => {
    const ran = await run([SET, wait(1000), SELECT], { select: { delayMs: 200 } });
    expect(finished(ran)).toMatchObject({ contentEndSample: ran.contentStart + 1000 * PER_MS, markers: [] });
  });
});
