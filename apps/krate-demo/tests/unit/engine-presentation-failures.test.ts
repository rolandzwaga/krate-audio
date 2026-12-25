// SC-018: what follows a failed presentation step or action (specs/krate-demo-phase12/spec.md FR-049 to FR-052; plan.md
// sections 3.11 and 3.13; tasks.md T073). `runOne` drives `runSegmentWithRetries` on one segment, where stage 2 is a
// counter; `runFile` drives `createExecutionEngine(deps).run` on a whole file, with the real stage 2. Both use the fake
// engine host with the scripted plugin (tests/helpers/fake-presentation.ts), the scripted capture and vitest's fake
// timers. A block is 10 ms, the period of the poll.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { afterEach, describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo } from '../../src/engine/compile.ts';
import type { ExecutionLog, LoggedFinding } from '../../src/engine/execution-log.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import type { RunResult } from '../../src/engine/index.ts';
import type { RunEvent } from '../../src/engine/jobs.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { SegmentRunResult } from '../../src/engine/segment.ts';
import { systemClock } from '../../src/host/clock.ts';
import type {
  ContractError, ContractErrorCode, PresentationCapabilities, PresentationSchemaDocument,
} from '../../src/host/presentation-types.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import {
  driveEngine, makeRunContext, prepareTestRun, settleEngine, TEST_RUN_CONFIGURATION, useEngineHarness,
} from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions, FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type {
  FakePresentation, FakePresentationCall, FakePresentationOptions, FakePresentationScript,
} from '../helpers/fake-presentation.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import type { CaptureScript, ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-failures-');
const track = useEngineHarness();

const SCHEMA = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
const CAPABILITIES = readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities;
const PER_MS = 48;
const PROCESS = { ...TEST_RUN_CONFIGURATION.process, sampleRate: PER_MS * 1000, blockSize: PER_MS * 10 };

type Json = Record<string, unknown>;
const PANEL = 'env.envelope_panel';
const NOTE: Json = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 1000 };
const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const act = (action: string, elementId: string): Json => ({ type: 'presentation', action, elementId });
/** The action at index 2 is the one the plugin refuses, while the note sounds; the last wait covers its release. */
const HIGHLIGHTING: readonly Json[] = [NOTE, wait(300), act('highlight', PANEL), wait(2800)];
const SELECTING: readonly Json[] = [NOTE, wait(300), act('select', 'page.filter'), wait(2800)];
const AT_ACTION = '/segments/0/actions/2';

const refusal = (code: ContractErrorCode): ContractError => ({ code, message: 'The plugin says no.', reason: 'not_now' });
const refuse = (code: ContractErrorCode): FakePresentationScript => ({ refuse: refusal(code) });

const RETRIED_ONCE = ['action_execution_failed', 'operation_timeout', 'editor_unavailable'] as const;
const NEVER_RETRIED = ['unknown_element', 'unsupported_action', 'invalid_action_arguments', 'element_unavailable',
  'operation_cancelled', 'unsupported_api_version'] as const;
const ALL_CODES: readonly ContractErrorCode[] = [...RETRIED_ONCE, 'schema_revision_mismatch', ...NEVER_RETRIED];

const freshDir = (): string => fs.mkdtempSync(path.join(temp.path, 'run-'));
const methodsOf = (fake: FakeEngineSession): readonly string[] => fake.received.map((m) => m.method);
const isAction = (call: FakePresentationCall): boolean => call.method === 'presentation.performAction';

/** The plugin does `scripts[i]` with the `i`th request that `matches`; past the end what it is asked. */
function nth(matches: (call: FakePresentationCall) => boolean, scripts: readonly (FakePresentationScript | undefined)[]):
NonNullable<FakePresentationOptions['script']> {
  let count = 0;
  return (call) => {
    if (!matches(call)) return undefined;
    count += 1;
    return scripts[count - 1];
  };
}
/** The plugin refuses every request that `matches` with `code`. */
const always = (code: ContractErrorCode, matches = isAction): NonNullable<FakePresentationOptions['script']> =>
  (call) => (matches(call) ? refuse(code) : undefined);

// ---- One segment -----------------------------------------------------------------------------------------------------

interface One {
  readonly rc: TestRunContext;
  readonly fake: FakeEngineSession;
  readonly result: SegmentRunResult;
  /** How often the engine asked for stage 2 again. */
  readonly revalidations: number;
}

async function runOne(script: FakePresentationOptions['script'], retries: number,
  { actions = HIGHLIGHTING, entry, each, ...more }: Omit<RunContextOverrides, 'demo' | 'cfg' | 'live'> &
  { readonly actions?: readonly Json[]; readonly entry?: Json; readonly each?: (rc: TestRunContext) => void } = {}): Promise<One> {
  const rc = track(await makeRunContext(freshDir(), {
    demo: oneSegmentFile(actions, entry === undefined ? {} : { segment: { entry } }), snapshot: exampleSnapshot(),
    cfg: { retries, process: PROCESS },
    live: { presentationSchema: SCHEMA, presentationCapabilities: CAPABILITIES },
    host: { presentation: { schema: SCHEMA, ...(script === undefined ? {} : { script }) } }, ...more }));
  await prepareTestRun(rc);
  let revalidations = 0;
  const ctx = { ...rc.ctx, revalidate: () => {
    revalidations += 1;
    return Promise.resolve({ ok: true } as const);
  } };
  const result = await driveEngine(runSegmentWithRetries(ctx, 0), () => {
    each?.(rc);
  });
  const fake = rc.host.sessions[0];
  if (fake === undefined) throw new Error('no fake session');
  return { rc, fake, result, revalidations };
}

const outcomes = ({ result }: One): readonly string[] => result.attempts.map((a) => a.outcome);

function logOf({ result }: One, k = 0): ExecutionLog {
  const log = result.attempts[k]?.log;
  if (log === undefined || log === null) throw new Error(`attempt ${String(k)} has no log`);
  return log;
}

function onlyFinding(log: ExecutionLog): LoggedFinding {
  const [finding, ...others] = log.findings;
  if (finding === undefined || others.length > 0) throw new Error(`${String(log.findings.length)} findings, not 1`);
  return finding;
}

describe('the attempts of a failed action (FR-050)', () => {
  it.each(RETRIED_ONCE)('%s: one more attempt, which may complete', async (code) => {
    const one = await runOne(nth(isAction, [refuse(code)]), 1);
    expect(outcomes(one)).toEqual(['failed', 'completed']);
    expect(one.result.outcome).toBe('completed');
    expect(one.result.attempts.map((a) => a.countsAsRetry)).toEqual([false, true]);
    // The next attempt opens the editor again.
    expect(methodsOf(one.fake).filter((m) => m === 'editor.open')).toHaveLength(2);
    expect(one.revalidations).toBe(0);
  });

  it.each(RETRIED_ONCE)('%s twice: the segment ends after 2 attempts, also with retries 3', async (code) => {
    const one = await runOne(always(code), 3);
    expect(outcomes(one)).toEqual(['failed', 'failed']);
    expect(one.result).toMatchObject({ outcome: 'failed', runEnding: false,
      failure: { category: 'action_failed', path: AT_ACTION, contractError: { code } } });
  });

  it('schema_revision_mismatch: stage 2 again and one more attempt, once', async () => {
    const good = await runOne(nth(isAction, [refuse('schema_revision_mismatch')]), 1);
    expect(outcomes(good)).toEqual(['failed', 'completed']);
    expect(good.revalidations).toBe(1);
    const bad = await runOne(always('schema_revision_mismatch'), 3);
    expect(outcomes(bad)).toEqual(['failed', 'failed']);
    expect(bad.result.outcome).toBe('failed');
    expect(bad.revalidations).toBe(1);
  });

  it.each(NEVER_RETRIED)('%s: no retry', async (code) => {
    const one = await runOne(always(code), 3);
    expect(outcomes(one)).toEqual(['failed']);
    expect(one.result).toMatchObject({ outcome: 'failed', runEnding: false, failure: { contractError: { code } } });
    expect(one.revalidations).toBe(0);
  });

  it('retries 0: one attempt, whatever the code', async () => {
    for (const code of ALL_CODES) {
      const one = await runOne(always(code), 0);
      expect([code, outcomes(one), one.revalidations]).toEqual([code, ['failed'], 0]);
    }
  });

  it('a state that disagrees after completed counts as action_execution_failed', async () => {
    const one = await runOne((call) => (isAction(call) ? { applies: false } : undefined), 3, { actions: SELECTING });
    expect(outcomes(one)).toEqual(['failed', 'failed']);
    expect(one.result.failure?.contractError).toEqual({ code: 'action_execution_failed', reason: 'state_disagrees' });
  });
});

describe('the one budget', () => {
  const TWO = [refuse('action_execution_failed'), refuse('operation_timeout')];

  it('two different codes take one attempt each', async () => {
    expect(outcomes(await runOne(nth(isAction, TWO), 2))).toEqual(['failed', 'failed', 'completed']);
    expect(outcomes(await runOne(nth(isAction, TWO), 1))).toEqual(['failed', 'failed']);
  });

  it('a code that comes back after another one ends the segment', async () => {
    const one = await runOne(nth(isAction, [...TWO, refuse('action_execution_failed')]), 3);
    expect(outcomes(one)).toEqual(['failed', 'failed', 'failed']);
    expect(one.result.outcome).toBe('failed');
  });

  it('a failed recording takes from it too', async () => {
    const capture: CaptureScript = { attempts: [{}, { fail: { at: 'finish', category: 'ui_not_updating' } }] };
    const script = (): ReturnType<typeof nth> => nth(isAction, [refuse('action_execution_failed')]);
    expect(outcomes(await runOne(script(), 2, { capture }))).toEqual(['failed', 'failed', 'completed']);
    expect(outcomes(await runOne(script(), 1, { capture }))).toEqual(['failed', 'failed']);
  });
});

describe('the attempts of a failed initial step (SC-014): 1 with retries 0, 2 with retries 1, 1 for never', () => {
  const ENTRY = { pageId: 'page.main', panels: [{ elementId: PANEL, expanded: true }] };
  /** The step's request among the presentation calls of one attempt. */
  const STEPS = [['discover_schema', 0], ['query_state', 1], ['clear_highlights', 2], ['close_popups', 4],
    ['select_page', 6], ['set_panels', 8], ['verify', 10]] as const;

  it.each(STEPS)('%s', async (_name, index) => {
    const failsOnce = (code: ContractErrorCode, retries: number): Promise<One> =>
      runOne(nth(() => true, [...Array<undefined>(index).fill(undefined), refuse(code)]), retries, { entry: ENTRY });
    expect(outcomes(await failsOnce('operation_timeout', 0))).toEqual(['failed']);
    expect(outcomes(await failsOnce('operation_timeout', 1))).toEqual(['failed', 'completed']);
    expect(outcomes(await failsOnce('element_unavailable', 0))).toEqual(['failed']);
    const never = await failsOnce('element_unavailable', 1);
    expect(outcomes(never)).toEqual(['failed']);
    expect(never.result.failure?.category).toBe('entry_state_failed');
  });
});

describe('the finding (FR-051)', () => {
  it('of an action has path, element, action, code, reason, the plugin\'s message and a hint for the code', async () => {
    const hints = new Set<string>();
    for (const code of ALL_CODES) {
      const finding = onlyFinding(logOf(await runOne(always(code), 0)));
      expect(finding).toEqual({ ruleId: 'action_failed', severity: 'error', path: AT_ACTION,
        allowed: { description: expect.any(String) as string }, fixHint: expect.stringMatching(/\S/) as string,
        message: expect.stringContaining('The plugin says no.') as string,
        presentation: { action: 'highlight', elementId: PANEL, errorCode: code, reason: 'not_now' } });
      hints.add(finding.fixHint);
    }
    expect(hints.size).toBe(ALL_CODES.length);
  });

  it('of an initial step is entry_state_failed, with a hint for the code too', async () => {
    const hints = new Set<string>();
    for (const code of ALL_CODES) {
      const one = await runOne(always(code, (call) => call.method === 'presentation.clearAllHighlights'), 0);
      const finding = onlyFinding(logOf(one));
      expect(finding).toMatchObject({ ruleId: 'entry_state_failed', severity: 'error', path: '/segments/0',
        message: expect.stringContaining('The plugin says no.') as string,
        presentation: { action: 'clear_all_highlights', errorCode: code, reason: 'not_now' } });
      hints.add(finding.fixHint);
    }
    expect(hints.size).toBe(ALL_CODES.length);
  });

  it('of an action that is no presentation action stays as it was', async () => {
    const presetId = exampleSnapshot().authoring.presets[0]?.id;
    if (presetId === undefined) throw new Error('the example snapshot has no preset');
    const one = await runOne(undefined, 3, { actions: [wait(300), { type: 'load_preset', presetId }, wait(1200)],
      host: { presentation: { schema: SCHEMA }, refusePresets: [presetId] } });
    expect(outcomes(one)).toEqual(['failed']);
    const finding = onlyFinding(logOf(one));
    expect(finding).toMatchObject({ ruleId: 'action_failed', path: '/segments/0/actions/1' });
    expect(finding.presentation).toBeUndefined();
    expect(finding.fixHint).toContain('settle time');
  });
});

describe('an editor that the user closes during a highlight', () => {
  it('fails the attempt without a retry, names the highlight, releases the notes and skips the reset', async () => {
    const sounding: number[] = [];
    let closed = false;
    const one = await runOne((call) => (isAction(call) ? { end: 'never' } : undefined), 3, {
      capture: { attempts: [{ fail: { at: 'recording', category: 'window_closed', afterMs: 2100 } }] }, // at 600 ms
      each: (rc) => {
        const fake = rc.host.sessions[0];
        const take = rc.events.find((e) => e.type === 'take_started');
        if (closed || !fake?.presentation || take === undefined) return;
        if (fake.core.sampleClock().loopSample < take.contentStartSample + 590 * PER_MS) return;
        closed = true;
        sounding.push(fake.soundingNotes().length);
        fake.core.notify('editor.closed', { byUser: true });
        fake.presentation.editorClosed();
      },
    });
    expect(sounding).toEqual([1]);
    expect(outcomes(one)).toEqual(['failed']);
    const log = logOf(one);
    expect(onlyFinding(log)).toMatchObject({ ruleId: 'action_failed', path: AT_ACTION,
      presentation: { action: 'highlight', elementId: PANEL, errorCode: 'operation_cancelled', reason: 'editor_closed' } });
    expect(log.cleanup).toMatchObject({ notesReleased: { result: 'ok' }, presentationReset: { result: 'skipped' } });
    expect(one.fake.soundingNotes()).toEqual([]);
  });
});

// ---- A whole file ----------------------------------------------------------------------------------------------------

interface Plugin { schema: PresentationSchemaDocument; script?: NonNullable<FakePresentationOptions['script']> }

interface FileRun {
  readonly result: Extract<RunResult, { kind: 'ran' }>;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  /** One per accepted stage 2. */
  readonly compiles: readonly CompiledDemo[];
}

const hosts: FakeEngineHost[] = [];

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
});

/** A file with one segment for each list of actions; the segments are `part_0`, `part_1` and so on. */
function fileOf(...parts: readonly (readonly Json[])[]): Json {
  const segments: unknown[] = [];
  const narration: unknown[] = [];
  let startTimeMs = 0;
  for (const [i, actions] of parts.entries()) {
    const id = `part_${String(i)}`;
    const voice = `${id}_voice`;
    const one = oneSegmentFile(actions, { segment: { id, startTimeMs, narrationSegmentId: voice },
      narration: { id: voice, demoSegmentId: id } });
    segments.push(...one.segments as unknown[]);
    narration.push(...one.narration as unknown[]);
    startTimeMs += one.targetDurationMs as number;
  }
  return { ...oneSegmentFile([]), targetDurationMs: startTimeMs, segments, narration };
}

/** Runs `demo`; `onEvent` is told of the run's events and sees the host. */
async function runFile(demo: Json, retries: number, options: FakeEngineHostOptions,
  onEvent?: (event: RunEvent, host: FakeEngineHost) => void): Promise<FileRun> {
  const snapshot = { ...exampleSnapshot(), presentation: { capabilities: CAPABILITIES, schema: SCHEMA } };
  const project = await buildEngineProject(freshDir(), { demo, snapshot,
    runConfiguration: { ...TEST_RUN_CONFIGURATION, process: PROCESS, retries } });
  const host = fakeEngineHost({ clock: systemClock, snapshot, ...options });
  hosts.push(host);
  const capture = scriptedCapture({}, { clock: systemClock });
  const compiles: CompiledDemo[] = [];
  const engine = createExecutionEngine({ openHost: host.openHost, createCapture: () => capture, clock: systemClock,
    compile: async (validated, compileOptions) => {
      const compiled = await compile(validated, compileOptions);
      compiles.push(compiled);
      return compiled;
    } });
  engine.onEvent((event) => {
    onEvent?.(event, host);
  });
  const result = await driveEngine(engine.run({ projectDir: project.dir, hostExe: project.hostExe, mode: 'full',
    dryRun: false, env: project.env, commandLine: ['krate-demo', 'run', project.dir] }));
  if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}: ${JSON.stringify(result).slice(0, 2000)}`);
  return { result, host, capture, compiles };
}

const segmentsOf = ({ result }: FileRun): unknown =>
  result.record.segments.map((s) => [s.outcome, s.attempts.map((a) => a.outcome)]);
const recordings = ({ capture }: FileRun): number => capture.calls.filter((c) => c.method === 'start').length;
const generationOf = ({ compiles }: FileRun): readonly (number | undefined)[] =>
  compiles.map((c) => c.presentationSchema?.schemaGeneration);

function pluginOf(host: FakeEngineHost, session = 0): FakePresentation {
  const plugin = host.sessions[session]?.presentation;
  if (!plugin) throw new Error(`session ${String(session)} has no plugin`);
  return plugin;
}

describe('after a failure (FR-049)', () => {
  it.each([
    ['a must-complete action', SELECTING, isAction],
    ['a concurrent action', HIGHLIGHTING, isAction],
    ['an initial step', HIGHLIGHTING, (call: FakePresentationCall) => call.method === 'presentation.clearAllHighlights'],
  ] as const)('%s: notes released, then the reset, then the editor closes, and the next segment runs', async (_, first, matches) => {
    let failedAt = -1;
    const sounding: number[] = [];
    const box: { host?: FakeEngineHost } = {};
    const run = await runFile(fileOf(first, [wait(1200)]), 3, { presentation: { schema: SCHEMA, script: (call) => {
      const fake = box.host?.sessions[0];
      if (fake === undefined) return undefined;
      if (failedAt >= 0) {
        if (call.method === 'presentation.resetState') sounding.push(fake.soundingNotes().length);
        return undefined;
      }
      if (!matches(call)) return undefined;
      failedAt = fake.received.length;
      return refuse('element_unavailable');
    } } }, (_event, host) => {
      box.host = host;
    });
    expect(run.result.exitCode).toBe(4);
    expect(segmentsOf(run)).toEqual([['failed', ['failed']], ['completed', ['completed']]]);

    const fake = run.host.sessions[0];
    if (fake === undefined) throw new Error('no session');
    const after = methodsOf(fake).slice(failedAt);
    const order = ['schedule.clear', 'transport.panic', 'presentation.resetState', 'editor.close', 'editor.open']
      .map((method) => after.indexOf(method));
    expect(order.every((i) => i >= 0)).toBe(true);
    expect(order).toEqual([...order].sort((a, b) => a - b));
    expect(sounding[0]).toBe(0);
    expect(run.result.record.findings.map((f) => f.path.startsWith('/segments/0'))).toEqual([true]);
  });
});

describe('revalidation (FR-050, FR-052)', () => {
  const REVISION_2: PresentationSchemaDocument = { ...SCHEMA, schemaRevision: 2 };
  const WITHOUT_PANEL: PresentationSchemaDocument = { ...REVISION_2,
    elements: SCHEMA.elements.filter((e) => e.id !== PANEL && e.parent !== PANEL) };
  const TWO_PARTS = fileOf([wait(1200)], HIGHLIGHTING);

  /** Runs `TWO_PARTS`; between the segments the plugin changes its schema to `next`, which its next instance has too. */
  function changedBetween(next: PresentationSchemaDocument, retries: number): Promise<FileRun> {
    const plugin: Plugin = { schema: SCHEMA };
    return runFile(TWO_PARTS, retries, { presentation: plugin }, (event, host) => {
      if (event.type !== 'segment_ended' || event.segmentId !== 'part_0') return;
      plugin.schema = next;
      pluginOf(host).changeSchema(next);
    });
  }

  it('schema_changed between two segments: stage 2 again before the next attempt, which uses the new schema', async () => {
    const run = await changedBetween(REVISION_2, 0);
    expect(run.result.exitCode).toBe(0);
    expect(segmentsOf(run)).toEqual([['completed', ['completed']], ['completed', ['completed']]]);
    expect(run.compiles.map((c) => c.presentationSchema?.schemaRevision)).toEqual([1, 2]);
    const action = pluginOf(run.host).calls.find(isAction);
    expect(action?.params).toMatchObject({ request: { schemaRevision: 2, schemaGeneration: 1 } });
  });

  it('without a schema_changed there is no second stage 2', async () => {
    const run = await runFile(TWO_PARTS, 1, { presentation: { schema: SCHEMA } });
    expect(run.result.exitCode).toBe(0);
    expect(run.compiles).toHaveLength(1);
  });

  it('the new schema refuses the file: the run ends with exit 1 and the next segment does not run', async () => {
    const run = await changedBetween(WITHOUT_PANEL, 3);
    expect(run.result.exitCode).toBe(1);
    expect(run.result.record.category).toBe('validation_failed');
    expect(run.result.stage2Report?.findings.map((f) => f.ruleId)).toEqual(['unknown_element']);
    expect(segmentsOf(run)).toEqual([['completed', ['completed']], ['not_run', []]]);
    expect(recordings(run)).toBe(1);
  });

  it('a mismatch in an action, and the new schema refuses the file: exit 1 after one attempt', async () => {
    const plugin: Plugin = { schema: SCHEMA };
    plugin.script = nth(isAction, [refuse('schema_revision_mismatch')]);
    const run = await runFile(fileOf(HIGHLIGHTING, [wait(1200)]), 3, { presentation: plugin }, (event) => {
      if (event.type === 'segment_ended') plugin.schema = WITHOUT_PANEL;
    });
    expect(run.result.exitCode).toBe(1);
    expect(run.result.record.category).toBe('validation_failed');
    expect(segmentsOf(run)).toEqual([['failed', ['failed']], ['not_run', []]]);
  });

  /** The first session ends after the first segment, so the second one opens a session whose plugin counts from 5. */
  const newSession = (retries: number, ...parts: readonly (readonly Json[])[]): Promise<FileRun> =>
    runFile(fileOf([wait(1200)], ...parts), retries, { editorCloseError: [true, null],
      presentation: (session) => ({ schema: session === 0 ? SCHEMA : { ...SCHEMA, schemaGeneration: 5 } }) });

  it('a new session with another generation: attempt 1 fails at step 2, attempt 2 uses the new generation', async () => {
    const run = await newSession(1, HIGHLIGHTING);
    expect(run.result.exitCode).toBe(0);
    expect(segmentsOf(run)).toEqual([['completed', ['completed']], ['completed', ['failed', 'completed']]]);
    expect(generationOf(run)).toEqual([1, 5]);
    expect(run.result.record.findings).toMatchObject([{ ruleId: 'entry_state_failed', path: '/segments/1',
      presentation: { action: 'get_presentation_schema', errorCode: 'schema_revision_mismatch' } }]);

    const session = run.host.sessions[1];
    if (session === undefined) throw new Error('no second session');
    // Stage 2 comes after a reset of its own, and the attempt after it makes the next instance.
    const all = methodsOf(session);
    const between = all.slice(all.indexOf('editor.close') + 1, all.lastIndexOf('editor.open'))
      .filter((m) => m === 'state.apply' || m === 'presentation.getSchema');
    expect(between).toEqual(['state.apply', 'state.apply', 'presentation.getSchema', 'state.apply']);
    const action = pluginOf(run.host, 1).calls.find(isAction);
    expect(action?.params).toMatchObject({ request: { schemaGeneration: 5 } });
  });

  it('a mismatch without a retry left fails the segment, and the next one starts with a revalidation', async () => {
    const run = await newSession(0, HIGHLIGHTING, HIGHLIGHTING);
    expect(run.result.exitCode).toBe(4);
    expect(segmentsOf(run)).toEqual([['completed', ['completed']], ['failed', ['failed']], ['completed', ['completed']]]);
    expect(generationOf(run)).toEqual([1, 5]);
  });

  it('a plugin that cannot be asked again ends the run as host_start_failed', async () => {
    const plugin: Plugin = { schema: SCHEMA };
    const run = await runFile(TWO_PARTS, 3, { presentation: plugin }, (event, host) => {
      if (event.type !== 'segment_ended' || event.segmentId !== 'part_0') return;
      pluginOf(host).changeSchema(REVISION_2);
      pluginOf(host).script = () => ({ transportFails: true });
    });
    expect(run.result.exitCode).toBe(6);
    expect(run.result.record.reason).toBe('host_start_failed');
    expect(recordings(run)).toBe(1);
  });
});
