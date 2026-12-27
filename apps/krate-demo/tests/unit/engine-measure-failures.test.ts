// SC-008 (specs/krate-demo-phase23/spec.md FR-028, FR-029; plan sections 3.6 and 3.15; tasks.md T048): what a measuring
// that does not end well leaves behind. Every case runs `runSegmentWithRetries` on the fake engine host with the scripted
// plugin, whose film gives the frames (tests/helpers/fake-presentation.ts), the scripted capture and vitest's fake timers.
//
// Most cases run the segment twice in one project: the first run measures and records four artifacts, and the second one,
// a run of its own, fails at the place that the case names. So "untouched" is always seen on files that are there.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import { elementAreasProblem } from '../../src/assembly/schemas.ts';
import type { SegmentFailure } from '../../src/engine/categories.ts';
import type { CleanupStepName } from '../../src/engine/cleanup.ts';
import { RunControl } from '../../src/engine/control.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { nodeEngineFs } from '../../src/engine/fs.ts';
import type { EngineFs } from '../../src/engine/fs.ts';
import { RunJournal } from '../../src/engine/jobs.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { RunContext, SegmentRunResult } from '../../src/engine/segment.ts';
import { systemClock } from '../../src/host/clock.ts';
import type {
  ContractErrorCode, PresentationCapabilities, PresentationSchemaDocument,
} from '../../src/host/presentation-types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import type { ArtifactEntry, ProjectManager } from '../../src/project/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { ArtifactKind } from '../../src/project/kinds.ts';
import type { SegmentArea } from '../../src/validator/semantic-shots.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { TestRunContext } from '../helpers/engine-run-context.ts';
import type { FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type { FakeMeasuringFault, FakePresentationCall, FakePresentationScript } from '../helpers/fake-presentation.ts';
import { SCRIPTED_VIDEO } from '../helpers/scripted-capture.ts';
import type { AttemptScript } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p23-measure-failures-');
const track = useEngineHarness();

type Json = Record<string, unknown>;
const MEASURE_STYLES = ['demo_focus', 'measure_dark', 'measure_light'];
const SCHEMA = { ...(readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument),
  highlightStyles: MEASURE_STYLES };
const CAPABILITIES = { ...(readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities),
  highlightStyles: MEASURE_STYLES };
const PER_MS = 48;
const PROCESS = { ...TEST_RUN_CONFIGURATION.process, sampleRate: PER_MS * 1000, blockSize: PER_MS * 10 };

const SEGMENT = 'intro';
const PANEL = 'env.envelope_panel';
const ATTACK = 'env.attack_control';
const CUTOFF = 'filter.cutoff_control';
const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
/** The note is still released inside the content. The `select_page` is the one layout action. */
const ACTIONS: readonly Json[] = [{ type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 200 },
  wait(300), { type: 'select_page', pageId: 'page.filter' }, wait(2000)];
const LAYOUT_ACTION = 2;
const DEMO = oneSegmentFile(ACTIONS,
  { segment: { entry: { pageId: 'page.main', panels: [{ elementId: PANEL, expanded: true }] } } });

/** The first area is read by the first and the third shot of the file, the second one by the second shot. */
const FIRST: SegmentArea = { elementId: ATTACK, afterAction: null, shotIndexes: [0, 2] };
const SECOND: SegmentArea = { elementId: CUTOFF, afterAction: LAYOUT_ACTION, shotIndexes: [1] };
const AREAS: readonly SegmentArea[] = [FIRST, SECOND];
const PLACES = { [ATTACK]: { x: 120, y: 90, width: 40, height: 30 }, [CUTOFF]: { x: 300, y: 200, width: 64, height: 48 } };

// ---- The rig ---------------------------------------------------------------------------------------------------------

/**
 * The measuring's operations by name; null for a request that starts none. A panel is expanded by an action or by a state
 * change: both have the one name.
 */
function stepOf({ method, params }: FakePresentationCall): string | null {
  switch (method) {
    case 'presentation.resetState':
      return 'reset';
    case 'presentation.setState':
      return params.request.changes.map((c) => `${c.elementId} ${c.property}`).join(', ');
    case 'presentation.performAction': {
      const { elementId, action, arguments: args } = params.request;
      return `${elementId} ${action === 'expand' ? 'expanded' : args?.style ?? action}`;
    }
    default:
      return null;
  }
}

/** The operations of FR-026 for `AREAS`. */
const STEPS = ['reset', 'page.main selected', `${PANEL} expanded`, `${ATTACK} measure_dark`, `${ATTACK} measure_light`,
  `${ATTACK} clear_highlight`, 'page.filter selected', `${CUTOFF} measure_dark`, `${CUTOFF} measure_light`,
  `${CUTOFF} clear_highlight`] as const;

/** What the next takes do. A case changes it between its two runs. */
interface Plan {
  areas: readonly SegmentArea[];
  fault?: ((elementId: string) => FakeMeasuringFault | undefined) | undefined;
  /** Told of each operation of the measuring when it arrives; what it returns, the plugin does. */
  onStep?: ((step: string) => FakePresentationScript | undefined) | undefined;
  /** When the engine asks what to measure. */
  onAsked?: (() => void) | undefined;
  onFinish?: (() => void) | undefined;
  /** When the engine reads the frames of a recording. */
  onFrames?: (() => void) | undefined;
}

interface Rig { readonly rc: TestRunContext; readonly plan: Plan }

async function makeRig(retries = 0, areas: readonly SegmentArea[] = AREAS): Promise<Rig> {
  const plan: Plan = { areas };
  let measuring = false; // from the engine's question to the next take
  const attempt: AttemptScript = {
    onStart: () => {
      measuring = false;
    },
    onFinish: () => plan.onFinish?.(),
  };
  const rc: TestRunContext = track(await makeRunContext(fs.mkdtempSync(path.join(temp.path, 'run-')), {
    demo: DEMO, snapshot: exampleSnapshot(), cfg: { retries, process: PROCESS },
    live: { presentationSchema: SCHEMA, presentationCapabilities: CAPABILITIES },
    capture: { attempts: Array.from({ length: 8 }, () => attempt) },
    host: { presentation: { schema: SCHEMA, areas: PLACES, measuringFault: (elementId) => plan.fault?.(elementId),
      script: (call) => {
        // Once the loop has stopped, a request is the cleanup's.
        const step = measuring && call.sample !== null ? stepOf(call) : null;
        return step === null ? undefined : plan.onStep?.(step);
      } } },
    deps: {
      neededAreas: () => {
        measuring = true;
        plan.onAsked?.();
        return plan.areas;
      },
      frameSource: () => ({
        frames: (video, size) => {
          plan.onFrames?.();
          return rc.host.frameSource(SCRIPTED_VIDEO).frames(video, size);
        },
      }),
    } }));
  await prepareTestRun(rc);
  return { rc, plan };
}

function runSegment(ctx: RunContext): Promise<SegmentRunResult> {
  return driveEngine(runSegmentWithRetries(ctx, 0));
}

/** The fs and the project manager of a second run, each with one thing that fails. */
interface Seams { readonly fs?: EngineFs; readonly pm?: ProjectManager }

/** Another run over the same project: its own ID, journal, control and host session. */
async function secondRun({ rc }: Rig, seams: Seams = {}): Promise<RunContext> {
  const fsSeam = seams.fs ?? nodeEngineFs;
  const runId = '20261227T130000Z-cd34';
  const journal = new RunJournal(rc.ctx.projectDir, runId, fsSeam, systemClock,
    { listeners: new Set(), onError: () => undefined });
  const ctx: RunContext = { ...rc.ctx, deps: { ...rc.ctx.deps, fs: fsSeam }, pm: seams.pm ?? rc.ctx.pm, runId, journal,
    control: new RunControl(), session: null, sessions: [], warnings: [] };
  await journal.update((draft) => {
    draft.mode = 'full';
    draft.segmentIds = [SEGMENT];
    draft.commandLine = ['krate-demo', 'run', ctx.projectDir];
    draft.demoSha256 = ctx.compiled.demoSha256;
    draft.runConfigurationSha256 = ctx.cfgSha256;
  });
  return ctx;
}

const FOUR = ['screen-recording', 'plugin-audio', 'execution-log', 'element-areas'] as const satisfies readonly ArtifactKind[];
const targetOf = (ctx: RunContext, kind: ArtifactKind): string =>
  path.join(ctx.projectDir, ...expectedPath(kind, SEGMENT).split('/'));
const entryOf = (ctx: RunContext, kind: ArtifactKind): ArtifactEntry | undefined =>
  ctx.pm.entries().find((e) => e.kind === kind && e.key === SEGMENT);
const manifestOf = (ctx: RunContext): string => fs.readFileSync(path.join(ctx.projectDir, 'project.json'), 'utf8');

/** The four files by their hash (null: not there). */
const filesOf = (ctx: RunContext): readonly (string | null)[] => FOUR.map((kind) => {
  const file = targetOf(ctx, kind);
  return fs.existsSync(file) ? sha256Hex(fs.readFileSync(file)) : null;
});

/** The entry of the areas as it stands in project.json. */
function areasEntryText(ctx: RunContext): string | null {
  const { artifacts } = JSON.parse(manifestOf(ctx)) as { readonly artifacts: readonly ArtifactEntry[] };
  const entry = artifacts.find((e) => e.kind === 'element-areas');
  return entry === undefined ? null : JSON.stringify(entry);
}

/** project.json without the times of the three replay artifacts: a rollback records those again (phase 10, PD21). */
function untimedManifest(ctx: RunContext): unknown {
  const manifest = JSON.parse(manifestOf(ctx)) as { readonly artifacts: readonly ArtifactEntry[] };
  return { ...manifest, artifacts: manifest.artifacts.map(({ recordedAt, ...entry }) =>
    ((['screen-recording', 'plugin-audio', 'execution-log'] as readonly string[]).includes(entry.kind) ? entry
      : { ...entry, recordedAt })) };
}

/** Backups and temporary files left beside the four. */
function leftovers(ctx: RunContext): readonly string[] {
  return [...new Set(FOUR.map((kind) => path.dirname(targetOf(ctx, kind))))].flatMap((dir) => fs.readdirSync(dir))
    .filter((name) => name.includes('.prev-') || name.endsWith('.tmp'));
}

const attemptFolder = (ctx: RunContext, attemptId: string): readonly string[] => fs.readdirSync(
  path.join(ctx.projectDir, 'execution', 'segments', SEGMENT, 'attempts', attemptId)).sort();
/** What the folder of an attempt holds whose take had started: the case "in the content" shows that it is so today. */
const KEPT = ['capture-log.jsonl', 'capture-record.json', 'execution-log.json', 'plugin-audio.wav', 'screen-recording.mkv'];
/** The same after a promotion that was rolled back: what it had moved is there again. */
const KEPT_WITH_AREAS = [...KEPT, 'element-areas.json'].sort();

function at<T>(list: readonly T[], i: number): T {
  const v = list.at(i);
  if (v === undefined) throw new Error(`no element ${String(i)}`);
  return v;
}

function logOf({ attempts }: SegmentRunResult, i = -1): ExecutionLog {
  const { log } = at(attempts, i);
  if (log === null) throw new Error('the attempt has no log');
  return log;
}

const outcomes = ({ attempts }: SegmentRunResult): readonly string[] => attempts.map((a) => a.outcome);

function failureOf({ failure }: SegmentRunResult): SegmentFailure {
  expect(failure, 'the failure of the segment').toBeDefined();
  if (failure === undefined) throw new Error('unreachable');
  return failure;
}

/** The first run: it measures, and its four artifacts are recorded. */
async function measuredOnce(retries = 0): Promise<Rig> {
  const rig = await makeRig(retries);
  const { ctx } = rig.rc;
  const result = await runSegment(ctx);
  expect([result.outcome, result.failure]).toEqual(['completed', undefined]);
  expect(FOUR.filter((kind) => !fs.existsSync(targetOf(ctx, kind)))).toEqual([]);
  expect(filesOf(ctx)).toEqual(FOUR.map((kind) => entryOf(ctx, kind)?.sha256));
  expect(elementAreasProblem(JSON.parse(fs.readFileSync(targetOf(ctx, 'element-areas'), 'utf8')))).toBeNull();
  return rig;
}

const CLEANUP_STEPS: readonly CleanupStepName[] = ['scheduleCleared', 'notesReleased', 'captureStopped', 'processStopped',
  'editorClosed', 'stateReset'];

/** After a failed attempt whose host lives on: the notes are off, the loop stands, the plugin is as it was loaded. */
function expectCleanedUp({ rc }: Rig, ctx: RunContext, result: SegmentRunResult): void {
  const { cleanup } = logOf(result);
  expect(CLEANUP_STEPS.map((step) => [step, cleanup[step].result])).toEqual(CLEANUP_STEPS.map((step) => [step, 'ok']));
  expect(cleanup.presentationReset).toMatchObject({ result: 'ok' });
  const fake = at(rc.host.sessions, -1);
  expect(fake.exited).toBe(false);
  expect(fake.soundingNotes()).toEqual([]);
  expect(fake.core.sampleClock().processing).toBe(false);
  expect(fake.stateHash()).toBe(at(ctx.sessions, -1).baselineSha256);
}

/** The steps `names` are all among `sent`, in this order. */
function expectInOrder(sent: readonly string[], names: readonly string[]): void {
  const found = names.map((name) => sent.indexOf(name));
  expect(found.every((i) => i >= 0), sent.join(' > ')).toBe(true);
  expect(found, sent.join(' > ')).toEqual([...found].sort((a, b) => a - b));
}

const methodsFrom = (fake: FakeEngineSession, from: number): readonly string[] =>
  fake.received.slice(from).map((m) => m.method);

/** The first run, then a second one that fails before its promotion: every byte in the project's own files is the same. */
async function failsBeforePromotion(rig: Rig, prepare: (ctx: RunContext) => void, seams: Seams = {}):
Promise<{ readonly ctx: RunContext; readonly result: SegmentRunResult }> {
  const ctx = await secondRun(rig, seams);
  const before = { files: filesOf(ctx), manifest: manifestOf(ctx) };
  prepare(ctx);
  const result = await runSegment(ctx);
  expect(result.outcome).not.toBe('completed');
  expect({ files: filesOf(ctx), manifest: manifestOf(ctx) }).toEqual(before);
  expect(leftovers(ctx)).toEqual([]);
  return { ctx, result };
}

/** An fs that throws at the calls that `when` names, and a reader that may change what a file gives. */
function faultyFs(when: (op: 'write' | 'rename' | 'rm', p: string, to: string) => boolean,
  read: (p: string, bytes: Uint8Array) => Uint8Array = (_p, bytes) => bytes): EngineFs {
  const check = (op: 'write' | 'rename' | 'rm', p: string, to = ''): void => {
    if (when(op, p, to)) throw Object.assign(new Error(`EIO: ${op} refused by the test`), { code: 'EIO' });
  };
  return { ...nodeEngineFs,
    readFile: async (p) => read(p, await nodeEngineFs.readFile(p)),
    writeFile: async (p, data, opts) => {
      check('write', p);
      await nodeEngineFs.writeFile(p, data, opts);
    },
    rename: async (from, to) => {
      check('rename', from, to);
      await nodeEngineFs.rename(from, to);
    },
    rm: async (p) => {
      check('rm', p);
      await nodeEngineFs.rm(p);
    } };
}

/** A project manager that refuses `method` for `kind`. */
function refusingPm(pm: ProjectManager, method: 'record' | 'forget', kind: ArtifactKind): ProjectManager {
  const refuses = (asked: string, ref: { readonly kind: ArtifactKind }): boolean => asked === method && ref.kind === kind;
  const refusal = (): Promise<never> => Promise.reject(new Error(`${method} of ${kind} refused by the test`));
  return {
    get projectDir() {
      return pm.projectDir;
    },
    get pluginModule() {
      return pm.pluginModule;
    },
    entries: () => pm.entries(),
    record: (request) => (refuses('record', request) ? refusal() : pm.record(request)),
    forget: (ref) => (refuses('forget', ref) ? refusal() : pm.forget(ref)),
    status: () => pm.status(),
    trace: (ref) => pm.trace(ref),
  };
}

const inAttempt = (p: string): boolean => p.includes(`${path.sep}attempts${path.sep}`);

// ---- A plugin that refuses, a picture that cannot be read --------------------------------------------------------------

describe('the plugin refuses the highlight', () => {
  it('action_failed with the plugin\'s error, one more attempt for the code, and nothing is touched', async () => {
    const rig = await measuredOnce(3);
    const { ctx, result } = await failsBeforePromotion(rig, () => {
      rig.plan.fault = (elementId) => (elementId === CUTOFF ? 'refuse' : undefined);
    });
    expect(outcomes(result)).toEqual(['failed', 'failed']);
    expect(result).toMatchObject({ outcome: 'failed', runEnding: false, failure: { category: 'action_failed',
      contractError: { code: 'action_execution_failed' }, presentation: { action: 'highlight', elementId: CUTOFF } } });
    for (const { attemptId } of result.attempts) expect(attemptFolder(ctx, attemptId)).toEqual(KEPT);
    expectCleanedUp(rig, ctx, result);
  });

  it('a code that is never retried ends the segment at once', async () => {
    const rig = await measuredOnce(3);
    const code: ContractErrorCode = 'element_unavailable';
    const { result } = await failsBeforePromotion(rig, () => {
      rig.plan.onStep = (step) =>
        (step === `${CUTOFF} measure_light` ? { refuse: { code, message: 'The plugin says no.' } } : undefined);
    });
    expect(outcomes(result)).toEqual(['failed']);
    expect(failureOf(result)).toMatchObject({ category: 'action_failed', contractError: { code } });
  });

  it('refused once: the next attempt measures and is promoted', async () => {
    const rig = await makeRig(1);
    let refused = 0;
    rig.plan.fault = () => {
      refused += 1;
      return refused === 1 ? 'refuse' : undefined;
    };
    const result = await runSegment(rig.rc.ctx);
    expect(outcomes(result)).toEqual(['failed', 'completed']);
    expect(filesOf(rig.rc.ctx).every((hash) => hash !== null)).toBe(true);
  });
});

describe('a picture that cannot be read', () => {
  it.each([['one_picture', 'no_filled_rectangle'], ['smeared_edge', 'not_filled'], ['second_spot', 'not_filled']] as const)(
    '%s: capture_failed(element_not_measured) with the word %s, and nothing is touched', async (fault, word) => {
      const rig = await measuredOnce();
      const { ctx, result } = await failsBeforePromotion(rig, () => {
        rig.plan.fault = (elementId) => (elementId === CUTOFF ? fault : undefined);
      });
      expect(outcomes(result)).toEqual(['failed']);
      expect(failureOf(result)).toMatchObject({ category: 'capture_failed', reason: 'element_not_measured' });
      expect(failureOf(result).message).toContain(word);
      expect(logOf(result)).toMatchObject({ outcome: 'failed', category: 'capture_failed', reason: 'element_not_measured',
        artifacts: [] });
      expect(attemptFolder(ctx, at(result.attempts, 0).attemptId)).toEqual(KEPT);
      expectCleanedUp(rig, ctx, result);
    });

  it('it is retried as a failed recording is: until the retries are used up, or until it can be read', async () => {
    const never = await makeRig(2);
    never.plan.fault = () => 'one_picture';
    const failed = await runSegment(never.rc.ctx);
    expect([failed.outcome, outcomes(failed)]).toEqual(['failed', ['failed', 'failed', 'failed']]);
    expect(FOUR.flatMap((kind) => entryOf(never.rc.ctx, kind) ?? [])).toEqual([]);

    const once = await makeRig(2);
    once.plan.fault = () => (once.rc.capture.records.length === 0 ? 'one_picture' : undefined);
    const good = await runSegment(once.rc.ctx);
    expect([good.outcome, outcomes(good)]).toEqual(['completed', ['failed', 'completed']]);
  });
});

// ---- The finding (FR-028) --------------------------------------------------------------------------------------------

describe('the finding', () => {
  /** Runs the segment once, with `areas` and what `prepare` plans, and gives its failure and its log. */
  async function failing(areas: readonly SegmentArea[], prepare: (plan: Plan) => void):
  Promise<{ readonly failure: SegmentFailure; readonly log: ExecutionLog }> {
    const rig = await makeRig(0, areas);
    prepare(rig.plan);
    const result = await runSegment(rig.rc.ctx);
    return { failure: failureOf(result), log: logOf(result) };
  }
  const faultAt = (elementId: string, fault: FakeMeasuringFault) => (plan: Plan): void => {
    plan.fault = (asked) => (asked === elementId ? fault : undefined);
  };
  const refuseAt = (step: (typeof STEPS)[number]) => (plan: Plan): void => {
    plan.onStep = (asked) => (asked === step
      ? { refuse: { code: 'action_execution_failed', message: 'The plugin says no.' } } : undefined);
  };
  /** The numbers of the shots that a message begins with. */
  function shotsNamed({ message }: SegmentFailure): readonly number[] {
    const [, one, many] = /^(?:shot (\d+)|shots (\d+(?:, \d+)* and \d+)): /.exec(message) ?? [];
    return (one ?? many ?? '').split(/, | and /).filter((n) => n !== '').map(Number);
  }

  it.each([['refuse', 'action_failed'], ['smeared_edge', 'capture_failed']] as const)(
    '%s: the path is the first of the shots that share the area, and the message names the element and both', async (fault, category) => {
      const { failure } = await failing(AREAS, faultAt(ATTACK, fault));
      expect(failure).toMatchObject({ category, path: '/shots/0' });
      expect(failure.message).toContain(ATTACK);
      expect(failure.message).not.toContain(CUTOFF);
      const [first, third, ...others] = shotsNamed(failure);
      expect(others).toEqual([]);
      expect(Number(third) - Number(first)).toBe(2);
    });

  it.each([['refuse', 'action_failed'], ['smeared_edge', 'capture_failed']] as const)(
    '%s: an area of one shot has the path of that shot and names no other', async (fault, category) => {
      const { failure } = await failing(AREAS, faultAt(CUTOFF, fault));
      expect(failure).toMatchObject({ category, path: '/shots/1' });
      expect(failure.message).toContain(CUTOFF);
      expect(shotsNamed(failure)).toHaveLength(1);
    });

  it('a refused highlight is in the log as one finding at the shot', async () => {
    const { failure, log } = await failing(AREAS, faultAt(ATTACK, 'refuse'));
    expect(log.findings).toHaveLength(1);
    expect(log.findings[0]).toMatchObject({ ruleId: 'action_failed', severity: 'error', path: '/shots/0',
      message: failure.message, presentation: { elementId: ATTACK, errorCode: 'action_execution_failed' } });
  });

  it('a picture that cannot be read is in the log as one finding at the shot', async () => {
    const { failure, log } = await failing(AREAS, faultAt(ATTACK, 'smeared_edge'));
    expect(log.findings).toHaveLength(1);
    expect(log.findings[0]).toMatchObject({ severity: 'error', path: '/shots/0', message: failure.message });
  });

  it.each(['reset', 'page.main selected', `${PANEL} expanded`] as const)(
    'the fixed part fails at "%s": the finding is that of the first area', async (step) => {
      const { failure } = await failing(AREAS, refuseAt(step));
      expect(failure).toMatchObject({ category: 'action_failed', path: '/shots/0',
        contractError: { code: 'action_execution_failed' } });
      expect(failure.message).toContain(ATTACK);
    });

  it('the fixed part fails at a layout action: the finding is that of the first area not measured yet', async () => {
    const { failure } = await failing(AREAS, refuseAt('page.filter selected'));
    expect(failure).toMatchObject({ category: 'action_failed', path: '/shots/1' });
    expect(failure.message).toContain(CUTOFF);
    expect(failure.message).not.toContain(ATTACK);
  });

  it.each([['refuse', 'action_failed'], ['smeared_edge', 'capture_failed']] as const)(
    '%s: an area without a shot has the path of the segment and names the element', async (fault, category) => {
      const { failure, log } = await failing(AREAS.map((area) => ({ ...area, shotIndexes: [] })), faultAt(CUTOFF, fault));
      expect(failure).toMatchObject({ category, path: '/segments/0' });
      expect(failure.message).toContain(CUTOFF);
      expect(failure.message).not.toMatch(/\bshots?\b/);
      expect(log.findings.map((f) => f.path)).toEqual(['/segments/0']);
    });
});

// ---- An abort ----------------------------------------------------------------------------------------------------------

describe('an abort', () => {
  /**
   * The first run, then a second one in which `arm` gets the abort to call. Whatever the moment: the panic goes out, then
   * the presentation state is reset, then the editor closes. Gives what the host got from the abort on.
   */
  async function aborted(arm: (plan: Plan, abort: () => void) => void): Promise<readonly string[]> {
    const rig = await measuredOnce(3);
    const { rc, plan } = rig;
    let from = -1;
    const { ctx, result } = await failsBeforePromotion(rig, (second) => {
      arm(plan, () => {
        if (from >= 0) return;
        from = at(rc.host.sessions, -1).received.length;
        second.control.requestAbort('user');
      });
    });
    expect(from).toBeGreaterThan(0); // the abort came
    expect(result).toMatchObject({ outcome: 'aborted', runEnding: true, failure: { category: 'aborted' } });
    expect(outcomes(result)).toEqual(['aborted']);
    expect(logOf(result)).toMatchObject({ outcome: 'aborted', artifacts: [] });
    // An abort after the take may find the areas of the attempt written already; they stay there as the recording does.
    expect(attemptFolder(ctx, at(result.attempts, 0).attemptId).filter((name) => name !== 'element-areas.json')).toEqual(KEPT);
    expectCleanedUp(rig, ctx, result);
    const sent = methodsFrom(at(rc.host.sessions, -1), from);
    expect(sent).toContain('transport.panic');
    expect(sent).not.toContain('presentation.performAction'); // no further step of the measuring
    return sent;
  }
  const DURING_THE_LOOP = ['transport.panic', 'process.stop', 'presentation.resetState', 'editor.close'];

  it('in the content: the same, as it was before there was a measuring', async () => {
    const rig = await makeRig(3, []);
    const { rc: { ctx, host, events } } = rig;
    let from = -1;
    const result = await driveEngine(runSegmentWithRetries(ctx, 0), () => {
      const take = events.find((e) => e.type === 'take_started');
      const fake = host.sessions[0];
      if (from >= 0 || take === undefined || fake === undefined) return;
      if (fake.core.sampleClock().loopSample < take.contentStartSample + 500 * PER_MS) return;
      from = fake.received.length;
      ctx.control.requestAbort('user');
    });
    expect(outcomes(result)).toEqual(['aborted']);
    expect(attemptFolder(ctx, at(result.attempts, 0).attemptId)).toEqual(KEPT);
    expectCleanedUp(rig, ctx, result);
    expectInOrder(methodsFrom(at(host.sessions, 0), from), DURING_THE_LOOP);
  });

  it('while the measuring waits for the last change to settle', async () => {
    expectInOrder(await aborted((plan, abort) => {
      plan.onAsked = abort;
    }), DURING_THE_LOOP);
  });

  it.each(STEPS)('at the step "%s"', async (step) => {
    expectInOrder(await aborted((plan, abort) => {
      plan.onStep = (asked) => {
        if (asked === step) abort();
        return undefined;
      };
    }), DURING_THE_LOOP);
  });

  it.each([`${ATTACK} measure_dark`, `${CUTOFF} measure_light`] as const)('while "%s" is held', async (step) => {
    expectInOrder(await aborted((plan, abort) => {
      plan.onStep = (asked) => {
        if (asked === step) systemClock.setTimeout(abort, 60); // the picture stands for eight frames, 133 ms
        return undefined;
      };
    }), DURING_THE_LOOP);
  });

  it('while the capture ends the take', async () => {
    expectInOrder(await aborted((plan, abort) => {
      plan.onFinish = abort;
    }), ['transport.panic', 'presentation.resetState', 'editor.close']);
  });

  it('while the frames are read', async () => {
    await aborted((plan, abort) => {
      plan.onFrames = abort;
    });
  });
});

// ---- element-areas.json cannot be written or promoted -------------------------------------------------------------------

describe('the file of the areas', () => {
  it('cannot be written: artifact_write_failed, no retry, and nothing is touched', async () => {
    const rig = await measuredOnce(3);
    const isAreas = (p: string): boolean => inAttempt(p) && path.basename(p).startsWith('element-areas.json');
    const { ctx, result } = await failsBeforePromotion(rig, () => undefined,
      { fs: faultyFs((op, p) => op === 'write' && isAreas(p)) });
    expect(outcomes(result)).toEqual(['failed']);
    expect(failureOf(result)).toMatchObject({ category: 'artifact_write_failed', path: '/segments/0' });
    expect(attemptFolder(ctx, at(result.attempts, 0).attemptId)).toEqual(KEPT);
    expectCleanedUp(rig, ctx, result);
  });

  const FAULTS: readonly { readonly name: string; readonly seams: (ctx: RunContext) => Seams }[] = [
    { name: 'the earlier file cannot be backed up',
      seams: (ctx) => ({ fs: faultyFs((op, p) => op === 'rename' && p === targetOf(ctx, 'element-areas')) }) },
    { name: 'the new file cannot be moved',
      seams: (ctx) => ({ fs: faultyFs((op, p, to) => op === 'rename' && inAttempt(p) && to === targetOf(ctx, 'element-areas')) }) },
    { name: 'the moved file has another hash',
      seams: (ctx) => ({ fs: faultyFs(() => false, (p, bytes) =>
        (p === targetOf(ctx, 'element-areas') ? Buffer.concat([bytes, Buffer.from(' ')]) : bytes)) }) },
    { name: 'the new file cannot be recorded', seams: (ctx) => ({ pm: refusingPm(ctx.pm, 'record', 'element-areas') }) },
  ];

  it.each(FAULTS)('$name: all four artifacts are those of the earlier take', async ({ seams }) => {
    const rig = await measuredOnce(3);
    const before = { files: filesOf(rig.rc.ctx), entry: areasEntryText(rig.rc.ctx), manifest: untimedManifest(rig.rc.ctx) };
    const ctx = await secondRun(rig, seams(rig.rc.ctx));
    const result = await runSegment(ctx);
    expect(outcomes(result)).toEqual(['failed']);
    expect(failureOf(result)).toMatchObject({ category: 'artifact_write_failed', path: '/segments/0' });
    expect({ files: filesOf(ctx), entry: areasEntryText(ctx), manifest: untimedManifest(ctx) }).toEqual(before);
    expect(leftovers(ctx)).toEqual([]);
    expect(ctx.warnings.map((w) => w.name)).not.toContain('promotion_rollback_failed');
    expect(attemptFolder(ctx, at(result.attempts, 0).attemptId)).toEqual(KEPT_WITH_AREAS);
    expectCleanedUp(rig, ctx, result);
  });
});

// ---- An earlier file, after the shot is gone (FR-029) ---------------------------------------------------------------------

describe('an earlier file', () => {
  const dropFile = (ctx: RunContext): void => {
    fs.rmSync(targetOf(ctx, 'element-areas'));
  };
  const dropEntry = async (ctx: RunContext): Promise<void> => {
    await ctx.pm.forget({ kind: 'element-areas', key: SEGMENT });
  };

  it.each([['the file and its entry', () => undefined], ['the file alone', dropEntry], ['the entry alone', dropFile]] as const)(
    '%s: a take without an area leaves neither', async (_name, prepare) => {
      const rig = await measuredOnce();
      await prepare(rig.rc.ctx);
      const before = filesOf(rig.rc.ctx);
      rig.plan.areas = [];
      const ctx = await secondRun(rig);
      const result = await runSegment(ctx);
      expect([result.outcome, result.failure]).toEqual(['completed', undefined]);
      expect(fs.existsSync(targetOf(ctx, 'element-areas'))).toBe(false);
      expect(entryOf(ctx, 'element-areas')).toBeUndefined();
      expect(areasEntryText(ctx)).toBeNull();
      expect(leftovers(ctx)).toEqual([]);
      const after = filesOf(ctx);
      expect(after).toEqual(FOUR.map((kind) => entryOf(ctx, kind)?.sha256 ?? null));
      expect(after.slice(0, 3).every((hash, i) => hash !== null && hash !== before[i])).toBe(true); // the new take's three
    });

  // The entry comes back byte for byte, its time included, so a rollback cannot record it anew.
  const FAULTS: readonly { readonly name: string; readonly seams: (ctx: RunContext) => Seams }[] = [
    { name: 'the removal', seams: (ctx) => ({ fs: faultyFs((op, p) =>
      (op === 'rename' || op === 'rm') && p === targetOf(ctx, 'element-areas')) }) },
    { name: 'the forget', seams: (ctx) => ({ pm: refusingPm(ctx.pm, 'forget', 'element-areas') }) },
    ...(['screen-recording', 'plugin-audio', 'execution-log'] as const).map((kind) => ({ name: `the record of ${kind}`,
      seams: (ctx: RunContext): Seams => ({ pm: refusingPm(ctx.pm, 'record', kind) }) })),
  ];

  it.each(FAULTS)('the promotion fails at $name: file and entry are back, byte for byte', async ({ seams }) => {
    const rig = await measuredOnce(3);
    const before = { files: filesOf(rig.rc.ctx), entry: areasEntryText(rig.rc.ctx), manifest: untimedManifest(rig.rc.ctx) };
    expect(before.entry).not.toBeNull();
    rig.plan.areas = [];
    const ctx = await secondRun(rig, seams(rig.rc.ctx));
    const result = await runSegment(ctx);
    expect(outcomes(result)).toEqual(['failed']);
    expect(failureOf(result)).toMatchObject({ category: 'artifact_write_failed', path: '/segments/0' });
    expect({ files: filesOf(ctx), entry: areasEntryText(ctx), manifest: untimedManifest(ctx) }).toEqual(before);
    expect(leftovers(ctx)).toEqual([]);
    expect(ctx.warnings.map((w) => w.name)).not.toContain('promotion_rollback_failed');
    expect(attemptFolder(ctx, at(result.attempts, 0).attemptId)).toEqual(KEPT);
    expectCleanedUp(rig, ctx, result);
  });
});
