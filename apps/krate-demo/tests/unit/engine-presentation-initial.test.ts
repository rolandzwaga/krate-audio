// SC-014: the eight steps before the recording, in a segment's attempts (specs/krate-demo-phase12/spec.md FR-036 to
// FR-039; plan.md sections 3.12 and 3.13; tasks.md T070). Every case drives `runSegmentWithRetries` on the fake engine
// host with the scripted plugin (tests/helpers/fake-presentation.ts), the scripted capture and vitest's fake timers. What
// each step asks for in detail is engine-presentation-operations.test.ts's.

import { describe, expect, it } from 'vitest';

import type { ExecutionLog, LoggedFinding } from '../../src/engine/execution-log.ts';
import type { StepName } from '../../src/engine/presentation.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import type { ContractError, PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import type { FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type { FakePresentationOptions, FakePresentationScript } from '../helpers/fake-presentation.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-initial-');
const track = useEngineHarness();

const SCHEMA = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
const CAPABILITIES = readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities;
const LIVE = { presentationSchema: SCHEMA, presentationCapabilities: CAPABILITIES };
const PANEL = 'env.envelope_panel';
const WALL_TIME = /^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z$/;

const demoWith = (entry?: object): unknown =>
  oneSegmentFile([{ type: 'wait', durationMs: 1000 }], entry === undefined ? {} : { segment: { entry } });
const FULL = demoWith({ pageId: 'page.main', panels: [{ elementId: PANEL, expanded: true }] });
const PLAIN = demoWith();

const NAMES: readonly StepName[] = ['open_editor', 'discover_schema', 'query_state', 'clear_highlights', 'close_popups',
  'select_page', 'set_panels', 'verify'];

interface Ran { readonly rc: TestRunContext; readonly fake: FakeEngineSession; readonly result: SegmentRunResult }

/** Runs the one segment of `demo` on the example synth. */
async function runOn(demo: unknown, overrides: RunContextOverrides): Promise<Ran> {
  const rc = track(await makeRunContext(temp.path, { demo, snapshot: exampleSnapshot(), ...overrides }));
  await prepareTestRun(rc);
  const result = await driveEngine(runSegmentWithRetries(rc.ctx, 0));
  const fake = rc.host.sessions[0];
  if (fake === undefined) throw new Error('no fake session');
  return { rc, fake, result };
}

/** The same with a plugin that offers the API; `plugin` changes what it does. */
const presenting = (demo: unknown, plugin: Partial<FakePresentationOptions> = {}, more: RunContextOverrides = {}):
Promise<Ran> => runOn(demo, { live: LIVE, host: { presentation: { schema: SCHEMA, ...plugin } }, ...more });

function logOf(result: SegmentRunResult, k = 0): ExecutionLog {
  const log = result.attempts[k]?.log;
  if (log === undefined || log === null) throw new Error(`attempt ${String(k)} has no log`);
  return log;
}

function presentationOf(log: ExecutionLog): NonNullable<ExecutionLog['presentation']> {
  if (log.presentation === undefined) throw new Error('the log has no presentation member');
  return log.presentation;
}

const starts = (rc: TestRunContext): number => rc.capture.calls.filter((c) => c.method === 'start').length;

const stepResults = (log: ExecutionLog): unknown => presentationOf(log).steps.map((s) => [s.name, s.result]);

/** For each take, the editor and presentation requests that came before `capture.start` touched the host. */
function beforeEachTake(fake: FakeEngineSession): string[][] {
  const all = fake.received.map((m) => m.method);
  return all.flatMap((method, i) => (method === 'process.configure' ? [all.slice(all.lastIndexOf('editor.open', i), i)] : []));
}

describe('the steps before the recorder starts', () => {
  const STEPS = ['editor.open', 'presentation.getSchema', 'presentation.getState',
    'presentation.clearAllHighlights', 'presentation.waitForOperation',
    'presentation.resetState', 'presentation.waitForOperation',
    'presentation.setState', 'presentation.waitForOperation',
    'presentation.setState', 'presentation.waitForOperation',
    'presentation.getState'];

  it('run in order in every attempt, each on a new editor', async () => {
    const { rc, fake, result } = await presenting(FULL, {}, { capture: { attempts: [
      { fail: { at: 'finish', category: 'ui_not_updating' } }, {}] } });
    expect(result.attempts.map((a) => a.outcome)).toEqual(['failed', 'completed']);
    expect(starts(rc)).toBe(2);
    expect(beforeEachTake(fake)).toEqual([STEPS, STEPS]);
    for (const k of [0, 1]) expect(stepResults(logOf(result, k))).toEqual(NAMES.map((name) => [name, 'ok']));
  });

  it('are in the log with their times, the validated identity and the three states', async () => {
    const { result } = await presenting(FULL);
    const log = presentationOf(logOf(result));
    expect(log.schema).toEqual({ pluginId: 'example_synth', schemaRevision: 1, schemaGeneration: 1 });
    for (const step of log.steps) expect(step.at).toMatch(WALL_TIME);
    const times = log.steps.map((s) => Date.parse(s.at ?? ''));
    expect(times).toEqual([...times].sort((a, b) => a - b));
    const defaults = { selected: ['main.filter_tab', 'page.main'], expanded: { [PANEL]: false } };
    expect(log.capturedState).toEqual(defaults);
    expect(log.verifiedState).toEqual({ ...defaults, expanded: { [PANEL]: true } });
    expect(log.restoredState).toEqual(defaults);
  });

  it('6 and 7 are not_requested when the entry asks for nothing', async () => {
    const { rc, result } = await presenting(PLAIN);
    expect(starts(rc)).toBe(1);
    expect(stepResults(logOf(result))).toEqual(
      NAMES.map((name) => [name, name === 'select_page' || name === 'set_panels' ? 'not_requested' : 'ok']));
  });
});

describe('without the API (FR-039)', () => {
  it('the recorder starts, and the steps after the editor are not_supported', async () => {
    const { rc, fake, result } = await runOn(PLAIN, {});
    expect(result.outcome).toBe('completed');
    expect(starts(rc)).toBe(1);
    expect(fake.received.filter((m) => m.method.startsWith('presentation.'))).toEqual([]);
    const { steps, ...rest } = presentationOf(logOf(result));
    expect(steps.map((s) => [s.name, s.result])).toEqual(
      NAMES.map((name) => [name, name === 'open_editor' ? 'ok' : 'not_supported']));
    expect(steps[0]?.at).toMatch(WALL_TIME);
    expect(rest).toEqual({});
  });
});

describe('an attempt that ends before the steps', () => {
  it('an editor that does not open: step 1 failed, the others not_reached, 0 recorder starts', async () => {
    const { rc, result } = await presenting(FULL, {}, { host: { presentation: { schema: SCHEMA }, editorOpenError: true } });
    expect(result.failure?.category).toBe('editor_unavailable');
    expect(starts(rc)).toBe(0);
    const { steps } = presentationOf(logOf(result));
    expect(steps.map((s) => [s.name, s.result])).toEqual(
      NAMES.map((name) => [name, name === 'open_editor' ? 'failed' : 'not_reached']));
    expect(steps[0]).toMatchObject({ at: expect.stringMatching(WALL_TIME) as string,
      detail: expect.stringContaining('editor_unavailable') as string });
  });

  it('an entry preset that is refused: no step was reached', async () => {
    const presetId = exampleSnapshot().authoring.presets[0]?.id;
    if (presetId === undefined) throw new Error('the example snapshot has no preset');
    const { rc, result } = await presenting(demoWith({ presetId }), {}, {
      host: { presentation: { schema: SCHEMA }, refusePresets: [presetId] } });
    expect(result.failure?.category).toBe('entry_state_failed');
    expect(starts(rc)).toBe(0);
    expect(stepResults(logOf(result))).toEqual(NAMES.map((name) => [name, 'not_reached']));
    expect(logOf(result).findings.map((f: LoggedFinding) => f.presentation)).toEqual([undefined]);
  });

  it('an abort during a step: the attempt is aborted, 0 recorder starts', async () => {
    const box: { rc: TestRunContext | null } = { rc: null };
    const rc = track(await makeRunContext(temp.path, { demo: FULL, snapshot: exampleSnapshot(), live: LIVE,
      host: { presentation: { schema: SCHEMA, script: (call) => {
        if (call.method === 'presentation.clearAllHighlights') box.rc?.ctx.control.requestAbort('the test');
        return undefined;
      } } } }));
    box.rc = rc;
    await prepareTestRun(rc);
    const result = await driveEngine(runSegmentWithRetries(rc.ctx, 0));
    expect(result.outcome).toBe('aborted');
    expect(starts(rc)).toBe(0);
    expect(logOf(result).cleanup.presentationReset).toMatchObject({ result: 'ok' });
  });
});

// ---- One failing step ------------------------------------------------------------------------------------------------

const REFUSAL: ContractError = { code: 'element_unavailable', message: 'The plugin says no.', reason: 'not_now' };
const REFUSED = { code: 'element_unavailable', reason: 'not_now' };
/** The engine's own reasons travel under one code (PD11). */
const own = (reason: string): { code: string; reason: string } => ({ code: 'action_execution_failed', reason });

interface Step {
  readonly name: StepName;
  /** Of its request among the presentation calls of the attempt. */
  readonly index: number;
  readonly path: string;
  readonly action: string;
  readonly elementId?: string;
}
const DISCOVER: Step = { name: 'discover_schema', index: 0, path: '/segments/0', action: 'get_presentation_schema' };
const VERIFY: Step = { name: 'verify', index: 10, path: '/segments/0', action: 'get_presentation_state' };
const PANELS: Step = { name: 'set_panels', index: 8, path: '/segments/0/entry/panels/0', action: 'set_presentation_state',
  elementId: PANEL };
/** The steps that start an operation. */
const STARTING: readonly Step[] = [
  { name: 'clear_highlights', index: 2, path: '/segments/0', action: 'clear_all_highlights' },
  { name: 'close_popups', index: 4, path: '/segments/0', action: 'reset_presentation_state' },
  { name: 'select_page', index: 6, path: '/segments/0/entry/pageId', action: 'set_presentation_state',
    elementId: 'page.main' },
  PANELS,
];
const ALL: readonly Step[] = [DISCOVER,
  { name: 'query_state', index: 1, path: '/segments/0', action: 'get_presentation_state' }, ...STARTING, VERIFY];

/** The plugin does `script` with the request at `index`, and all others as asked. */
function at(index: number, script: FakePresentationScript): Partial<FakePresentationOptions> {
  let count = 0;
  return { script: () => {
    count += 1;
    return count - 1 === index ? script : undefined;
  } };
}

function expectFailedStep({ rc, result }: Ran, step: Step, error: { readonly code: string; readonly reason?: string }): void {
  const { name, path, action, elementId } = step;
  expect(starts(rc)).toBe(0);
  expect(result.outcome).toBe('failed');
  expect(result.failure).toMatchObject({ category: 'entry_state_failed', path, contractError: error });

  const log = logOf(result);
  const failedAt = NAMES.indexOf(name);
  expect(stepResults(log)).toEqual(
    NAMES.map((n, i) => [n, i < failedAt ? 'ok' : i === failedAt ? 'failed' : 'not_reached']));
  expect(presentationOf(log).capturedState === undefined).toBe(failedAt <= NAMES.indexOf('query_state'));
  if (name !== 'verify') expect(presentationOf(log).verifiedState).toBeUndefined();

  const [finding, ...others]: readonly LoggedFinding[] = log.findings;
  expect(others).toEqual([]);
  expect(finding).toMatchObject({ ruleId: 'entry_state_failed', path });
  expect(finding?.message).toContain(`initial step ${name} failed`);
  const { code: errorCode, ...reason } = error;
  expect(finding?.presentation).toEqual({ action, ...(elementId === undefined ? {} : { elementId }), errorCode, ...reason });
}

describe('a step that fails: no recorder start, and a finding that names it', () => {
  // One attempt each; engine-presentation-failures.test.ts has the second attempt of FR-050.
  const failing = (plugin: Partial<FakePresentationOptions>): Promise<Ran> => presenting(FULL, plugin, { cfg: { retries: 0 } });

  it.each(ALL)('$name: a contract error in the first answer', async (step) => {
    expectFailedStep(await failing(at(step.index, { refuse: REFUSAL })), step, REFUSED);
  });

  it.each(STARTING)('$name: a contract error in the operation\'s record', async (step) => {
    expectFailedStep(await failing(at(step.index, { delayMs: 20, end: REFUSAL })), step, REFUSED);
  });

  it.each(STARTING)('$name: not ended after 5000 ms', async (step) => {
    expectFailedStep(await failing(at(step.index, { end: 'never' })), step, own('completed_late'));
  });

  it.each(ALL)('$name: the transport fails', async (step) => {
    expectFailedStep(await failing(at(step.index, { transportFails: true })), step, own('transport_failed'));
  });

  it.each([
    ['revision', { ...SCHEMA, schemaRevision: 2 }],
    ['generation', { ...SCHEMA, schemaGeneration: 2 }],
    ['plugin ID', { ...SCHEMA, pluginId: 'another_synth' }],
  ])('discover_schema: another %s than the validated one', async (_, schema) => {
    expectFailedStep(await failing({ schema }), DISCOVER, { code: 'schema_revision_mismatch' });
  });

  it('discover_schema: the plugin no longer offers the API', async () => {
    expectFailedStep(await failing({ unsupported: 'no_interface' }), DISCOVER, { code: 'schema_revision_mismatch' });
  });

  it('verify: a panel that the plugin says it expanded is not expanded', async () => {
    expectFailedStep(await failing(at(PANELS.index, { applies: false })), VERIFY, own('state_disagrees'));
  });
});
