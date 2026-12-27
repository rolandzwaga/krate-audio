// One segment's attempts (specs/krate-demo-phase10/spec.md DS4, FR-006, FR-019 to FR-027, FR-044 to FR-046, FR-075;
// plan section 3.5, PD16, PD18, PD21, PD23): opening a demo-host session, one attempt from the rehash to the promotion,
// and the retry loop. `RunContext` is the run's state the attempts share (tasks.md correction 5: T040 and then T050 may
// add members, never remove or retype one). Signatures frozen by tasks.md T002; bodies are T040's.

import { createHash } from 'node:crypto';
import * as path from 'node:path';

import type { ElementAreas } from '../assembly/areas.ts';
import { elementAreasProblem } from '../assembly/schemas.ts';
import { resolveConfiguration } from '../capture/configuration.ts';
import { CaptureRefusal, CaptureTakeFailed } from '../capture/errors.ts';
import type { CaptureController } from '../capture/index.ts';
import { readCaptureRecord } from '../capture/record.ts';
import type { CaptureRecord, SampleRange, TakeContent, TakeRequest, TakeStarted } from '../capture/types.ts';
import { waitUntil } from '../host/clock.ts';
import { HostAdapterError } from '../host/errors.ts';
import type { HostAdapter } from '../host/index.ts';
import { expandMidi, isNoteEntry } from '../host/midi.ts';
import type {
  ContractErrorCode, PresentationOperationStatus, PresentationStateDocument,
} from '../host/presentation-types.ts';
import { msToSamples } from '../host/transitions.ts';
import type { HostEvent, ParameterDisplay, StateBlob } from '../host/types.ts';
import { bundleSha256 } from '../metadata/bundle-hash.ts';
import type { Snapshot } from '../metadata/types.ts';
import { adapterMaps } from '../metadata/views.ts';
import type { NarrationTiming } from '../narration/index.ts';
import type { ArtifactEntry, ProjectManager } from '../project/index.ts';
import { sha256Hex } from '../project/hash.ts';
import { expectedPath } from '../project/kinds.ts';
import type { PluginBuildFacts } from '../cli/validation-inputs.ts';
import { indexCatalog } from '../validator/catalog.ts';
import { LIMITS } from '../validator/limits.ts';
import { indexSchema } from '../validator/presentation-state.ts';
import { isLayoutAction } from '../validator/semantic-shots.ts';
import type { SegmentArea } from '../validator/semantic-shots.ts';
import { releaseModel, resolveSegment } from '../validator/timeline.ts';
import type { ResolvedAction } from '../validator/timeline.ts';
import type { DemoFile } from '../validator/types.ts';
import { applyHolds } from './apply-holds.ts';
import { classifyCaptureCategory, classifyHostOutcome, retryVerdictOf } from './categories.ts';
import type { RunStop, SegmentFailure, Warning } from './categories.ts';
import { cleanupAttempt, fireClearAndPanic, resetPresentation } from './cleanup.ts';
import type { CleanupRecord, CleanupStepResult, TakePresentation } from './cleanup.ts';
import type { CompiledDemo, CompiledSegment, LiveAction } from './compile.ts';
import type { RunControl } from './control.ts';
import { EngineError } from './errors.ts';
import { buildExecutionLog, emptyCleanupRecord, writeExecutionLog } from './execution-log.ts';
import type {
  ActionRecord, ExecutionLog, ExecutionLogParts, LoggedFinding, LoggedHostEvent, PresentationLog, PresentationView,
} from './execution-log.ts';
import { failureOutcome } from './failure.ts';
import { writeFileAtomic } from './fs.ts';
import type { EngineDeps, RunRequest } from './index.ts';
import { attemptIdOf } from './jobs.ts';
import type { RunJournal, RunRecordDraft } from './jobs.ts';
import { areaFailure, measureElements, readAreas } from './measure.ts';
import type { MeasuredArea, MeasuringLog } from './measure.ts';
import { audibleIntervals, blockingActions, cutPieces } from './pieces.ts';
import type { Piece } from './pieces.ts';
import { issueAction, PresentationTracker, queryState, runInitialSteps } from './presentation.ts';
import type { ActionEnd, PresentationIo, RunningAction, StepName, StepResult } from './presentation.ts';
import type { RunConfigurationFile } from './run-configuration.ts';
import { resolveStartValues, restingValue } from './start-values.ts';
import type { StartValuesResult } from './start-values.ts';

/** The run's shared state (correction 5). */
export interface RunContext {
  readonly request: RunRequest;
  readonly deps: EngineDeps;
  readonly cfg: RunConfigurationFile;
  readonly cfgSha256: string;
  readonly runId: string;
  readonly projectDir: string;
  readonly demoFilePath: string;
  readonly pm: ProjectManager;
  readonly snapshot: Snapshot;                     // the type src/metadata/views.ts:24 takes
  readonly pluginBuild: PluginBuildFacts;
  readonly bundlePath: string;
  readonly validationReportSha256: string;
  readonly compiled: CompiledDemo;
  readonly capture: CaptureController;
  readonly control: RunControl;
  readonly journal: RunJournal;
  session: SessionHandle | null;
  sessions: SessionHandle[];
  warnings: Warning[];
  /** By segment ID: what the log's `narrationTiming` holds (specs/krate-demo-phase14/spec.md FR-023). */
  readonly narration: ReadonlyMap<string, NarrationTiming>;
  /** By segment ID: the `narration_does_not_fit` warning of a segment that has one (FR-022). */
  readonly narrationWarnings: ReadonlyMap<string, Warning>;
  /**
   * Stage 2 again on this session: the plugin's live schema, validation, narration and compile
   * (specs/krate-demo-phase12/plan.md section 3.11; FR-050).
   */
  readonly revalidate: (session: SessionHandle) => Promise<{ readonly ok: true } | { readonly stop: RunStop }>;
}

export interface SessionHandle {
  readonly number: number;                        // 1-based in the run (hostSessions[] index + 1)
  readonly host: HostAdapter;
  readonly recordDir: string; readonly workDir: string;   // execution/runs/<runId>/host-sessions/<n>/{record,work}
  readonly baseline: StateBlob; readonly baselineSha256: string;
  readonly ready: HostEvent & { method: 'host.ready' } | null;   // PD3
  ended: boolean;
}

// ---- Module state and small helpers ----------------------------------------------------------------------------------

/** A host notification as the session's `onEvent` saw it, with its wall time. */
interface SeenEvent { readonly wallTime: string; readonly event: HostEvent }

/** The notifications a log copies (plan section 3.10 `LoggedHostEvent`). */
const LOGGED_METHODS: ReadonlySet<string> = new Set(['host.ready', 'plugin.edit', 'plugin.restart', 'editor.closed',
  'host.error', 'host.exiting']);
/** What a session keeps of its notifications: the logged ones, `host.log` (PD15 `start`) and `schedule.applied`. */
const KEPT_METHODS: ReadonlySet<string> = new Set([...LOGGED_METHODS, 'host.log', 'schedule.applied']);

/** The adapter's errors that mean the session has ended (FR-091). */
const HOST_END: ReadonlySet<string> = new Set(['host_crashed', 'host_hung', 'host_aborted', 'host_protocol_violation']);

/**
 * FR-025: a live action whose issue would come later than this after the sample it is due at is not issued. It is also how
 * long after the content's end a visible change still belongs to it (specs/krate-demo-phase12/spec.md FR-046).
 */
const LATE_MS = 50;
/** How long a take that the closed editor ended waits for the end of its presentation actions. */
const CUT_OFF_MS = 300;
/** FR-025, PD4: the time from one question of the take poll to the next. */
const POLL_MS = 5;

/** How many elements one segment may have measured (specs/krate-demo-phase23/plan.md section 3.6). */
const MAX_AREAS = 16;

const REPLAY_KINDS = ['screen-recording', 'plugin-audio', 'execution-log'] as const;
/** What a promotion replaces: a take without areas leaves no element-areas (specs/krate-demo-phase23/spec.md FR-029). */
const PROMOTED_KINDS = [...REPLAY_KINDS, 'element-areas'] as const;
type PromotedKind = (typeof PROMOTED_KINDS)[number];

const sessionEvents = new WeakMap<SessionHandle, SeenEvent[]>();
const wallClocks = new WeakMap<object, () => string>();
const hostExeHashes = new WeakMap<RunContext, Promise<string>>();
/** Set by `runSegmentWithRetries` for the attempt it starts next: whether that attempt uses a retry. */
const nextCountsAsRetry = new WeakMap<RunContext, boolean>();
/** Set by `runSegmentWithRetries` when it read demo.json for a retry's step 0 already (one read per attempt, FR-007). */
const nextDemoBytes = new WeakMap<RunContext, Uint8Array>();
/**
 * The runs whose plugin has another presentation schema than the validated one, as a `schema_changed` or a
 * `schema_revision_mismatch` said: stage 2 runs again before the next attempt, in whichever segment (FR-050, FR-052).
 */
const schemaOutdated = new WeakSet<RunContext>();

/** The wall time on the run's clock (as src/engine/jobs.ts `wallClockOn`): never backwards, driven by a fake clock. */
function wallNow(ctx: RunContext): string {
  const { clock } = ctx.deps;
  let now = wallClocks.get(clock);
  if (now === undefined) {
    const wallMs = Date.now();
    const startMs = clock.now();
    now = () => new Date(wallMs + Math.max(0, clock.now() - startMs)).toISOString();
    wallClocks.set(clock, now);
  }
  return now();
}

/** The engine's state hash (plan section 3.5 `openSession` step 4). */
function stateSha256(blob: StateBlob): string {
  return createHash('sha256').update(`${blob.component.sha256}\n${blob.controller.sha256}`).digest('hex');
}

function messageOf(error: unknown): string {
  if (error instanceof HostAdapterError || error instanceof CaptureRefusal || error instanceof EngineError) {
    return `${error.name_}: ${error.message}`;
  }
  return error instanceof Error ? error.message : String(error);
}

function isHostEnd(error: unknown): boolean {
  return error instanceof HostAdapterError && HOST_END.has(error.name_);
}

/** A project-relative path with '/'. */
function relativeTo(ctx: RunContext, file: string): string {
  return path.relative(ctx.projectDir, file).split(path.sep).join('/');
}

function inProject(ctx: RunContext, relative: string): string {
  return path.join(ctx.projectDir, ...relative.split('/'));
}

/** An action's index `j` in `/segments/<i>/actions/<j>`. */
function actionIndexOf(pointer: string): number {
  const j = Number(pointer.slice(pointer.lastIndexOf('/') + 1));
  if (!Number.isInteger(j)) throw new EngineError('invariant', `${pointer} is not an action path`);
  return j;
}

function reasonOf(f: SegmentFailure | undefined): string | null {
  return f !== undefined && 'reason' in f ? f.reason : null;
}

function sleep(ctx: RunContext, ms: number): Promise<void> {
  return new Promise((resolve) => {
    ctx.deps.clock.setTimeout(resolve, ms);
  });
}

/** The attempt fails with this segment failure (thrown inside the attempt). */
class AttemptFailed extends Error {
  readonly failure: SegmentFailure;
  readonly value: unknown;
  constructor(failure: SegmentFailure, value?: unknown) {
    super(failure.message);
    this.failure = failure;
    this.value = value;
  }
}

/** An abort or pause was requested (thrown at the attempt's next check). */
class StopRequested extends Error {
  constructor() {
    super('a stop was requested');
  }
}

/** The capture ended the take itself: thrown at the take poll's next look, replaced by the take's record (`#runTake`). */
class CaptureEnded extends Error {
  constructor() {
    super('the capture ended the take');
  }
}

/** `openSession` refused before a spawn: a run-ending precondition (FR-044). */
class SessionRefused extends Error {
  readonly failure: SegmentFailure;
  constructor(failure: SegmentFailure) {
    super(failure.message);
    this.failure = failure;
  }
}

function hostExeSha256(ctx: RunContext): Promise<string> {
  let hash = hostExeHashes.get(ctx);
  if (hash === undefined) {
    hash = ctx.deps.fs.readFile(ctx.request.hostExe).then((bytes) => sha256Hex(bytes));
    hostExeHashes.set(ctx, hash);
  }
  return hash;
}

/** The initial steps after `open_editor`, for an attempt that did not reach them. */
const STEPS_IN_THE_EDITOR: readonly StepName[] = ['discover_schema', 'query_state', 'clear_highlights', 'close_popups',
  'select_page', 'set_panels', 'verify'];

/** What the log keeps of a state (specs/krate-demo-phase12/spec.md FR-037). */
function viewOf({ state: { elements } }: PresentationStateDocument): PresentationView {
  const states = Object.entries(elements);
  return { selected: states.flatMap(([id, s]) => (s.selected === true ? [id] : [])),
    expanded: Object.fromEntries(states.flatMap(([id, { expanded }]) => (expanded === undefined ? [] : [[id, expanded]]))) };
}

/** What the file's author can do about each contract error (a mapped type: a new code fails typecheck). */
const FIX_HINT: { readonly [K in ContractErrorCode]: string } = {
  action_execution_failed: 'The plugin could not do it, or the editor did not show the result in time. Put a longer ' +
    '`wait` before it, or change less at the same moment; when it fails at the same place again, leave it out.',
  operation_timeout: 'The plugin did not finish in time. Put a longer `wait` before it, or change less at the same moment.',
  editor_unavailable: 'The plugin had no open editor. Leave the editor window open during the run and replay the file.',
  schema_revision_mismatch: 'The plugin has other elements than the file was checked against. Run `krate-demo metadata` ' +
    'again, check the file against the new catalog and replay it.',
  unknown_element: 'Use an element ID of this plugin build: run `krate-demo metadata` again and take the ID from the new ' +
    'catalog.',
  unsupported_action: 'Use an action that the catalog lists for this element.',
  invalid_action_arguments: 'Give only arguments that the action takes, with a highlight style that the catalog lists.',
  element_unavailable: 'Make the element visible first: select its page or tab, or expand its panel, in an earlier ' +
    'action or in the segment\'s entry.',
  operation_cancelled: 'It was cut off, and the reason says by what. Leave the editor window open during the run, and put ' +
    'a `wait` between it and the action that takes its place.',
  unsupported_api_version: 'This plugin build has another version of the presentation interface. Use a build that this ' +
    'version of krate-demo supports, or leave the presentation actions out.',
};

/** What a finding says of a failed initial step or presentation action; null for any other failure (FR-051). */
function presentationFinding({ contractError, presentation, message }: SegmentFailure):
Pick<LoggedFinding, 'fixHint' | 'message' | 'presentation'> | null {
  if (contractError === undefined || presentation === undefined) return null;
  const { code: errorCode, ...reason } = contractError;
  return { fixHint: FIX_HINT[errorCode], message, presentation: { ...presentation, errorCode, ...reason } };
}

/** Whether `f` is the failure of a needed area (`areaFailure`); every other `action_failed` has the path of an action. */
function isAreaFailure(f: SegmentFailure): boolean {
  return f.category === 'capture_failed' ? f.reason === 'element_not_measured'
    : f.category === 'action_failed' && !f.path.includes('/actions/');
}

/** The statuses of an operation that has ended. */
const ENDED: ReadonlySet<PresentationOperationStatus> = new Set(['completed', 'failed', 'cancelled']);

/** The element a presentation action names; for a `select_page` the page's own tab, which has the page's ID. */
function elementIdOf({ presentation, pageId }: LiveAction): string | undefined {
  return presentation?.elementId ?? pageId;
}

function segmentEntry(draft: RunRecordDraft, seg: CompiledSegment): RunRecordDraft['segments'][number] {
  let entry = draft.segments.find((s) => s.id === seg.id);
  if (entry === undefined) {
    entry = { id: seg.id, index: seg.index, outcome: 'pending', category: null, reason: null, attempts: [] };
    draft.segments.push(entry);
  }
  return entry;
}

// ---- openSession ---------------------------------------------------------------------------------------------------

/**
 * Opens host session `sessions.length + 1` (plan section 3.5 `openSession`): the bundle check for every session after
 * the first (FR-044, a refusal rejects before any spawn), `deps.openHost` with the snapshot's adapter maps, the run
 * configuration's seeds by reference (FR-011) and the PD3 `onEvent`, the baseline, the run record's `hostSessions[]`
 * entry and `host_started`. The handle becomes `ctx.session`.
 */
export async function openSession(ctx: RunContext): Promise<SessionHandle> {
  if (ctx.sessions.length > 0) {
    let actual: string;
    try {
      actual = bundleSha256(ctx.bundlePath);
    } catch (error) {
      throw new SessionRefused({ category: 'precondition_failed', reason: 'bundle_missing', path: '/',
        message: `the plugin bundle ${ctx.bundlePath} cannot be read: ${messageOf(error)}` });
    }
    if (actual !== ctx.pluginBuild.bundleSha256) {
      throw new SessionRefused({ category: 'precondition_failed', reason: 'plugin_build_changed', path: '/',
        message: `the plugin bundle changed during the run: sha256 ${actual}, recorded ${ctx.pluginBuild.bundleSha256}` });
    }
  }
  const number = ctx.sessions.length + 1;
  const sessionDir = `execution/runs/${ctx.runId}/host-sessions/${String(number)}`;
  const recordDir = inProject(ctx, `${sessionDir}/record`);
  const workDir = inProject(ctx, `${sessionDir}/work`);
  await ctx.deps.fs.mkdir(recordDir);
  await ctx.deps.fs.mkdir(workDir);
  const maps = adapterMaps(ctx.snapshot);
  const seen: SeenEvent[] = [];
  const host = await ctx.deps.openHost({
    hostExe: ctx.request.hostExe, modulePath: ctx.bundlePath, classId: ctx.snapshot.plugin.classId,
    parameterMap: maps.parameterMap, presetMap: maps.presetMap,
    ...(ctx.cfg.seeds === undefined ? {} : { seeds: ctx.cfg.seeds }),
    ...(ctx.cfg.zoomSeed === undefined ? {} : { zoomSeed: ctx.cfg.zoomSeed }),
    recordDir, workDir, env: ctx.request.env, clock: ctx.deps.clock,
    onEvent: (event) => {
      if (KEPT_METHODS.has(event.method)) seen.push({ wallTime: wallNow(ctx), event });
      if (event.method === 'presentation.events' && event.params.events.some((e) => e.type === 'schema_changed')) {
        schemaOutdated.add(ctx);
      }
    },
  });
  let baseline: StateBlob;
  try {
    baseline = await host.captureState();
  } catch (error) {
    await host.abort(`the session baseline could not be captured: ${messageOf(error)}`);
    throw error;
  }
  const ready = seen.find((s) => s.event.method === 'host.ready')?.event;
  const session: SessionHandle = { number, host, recordDir, workDir, baseline, baselineSha256: stateSha256(baseline),
    ready: ready?.method === 'host.ready' ? ready : null, ended: false };
  sessionEvents.set(session, seen);
  ctx.sessions.push(session);
  ctx.session = session;
  await ctx.journal.update((draft) => {
    draft.hostSessions.push({ number, recordDir: `${sessionDir}/record`, endedAt: null, record: null });
  });
  ctx.journal.emit({ type: 'host_started', hostSessionNumber: number, recordDir: `${sessionDir}/record` });
  return session;
}

/** An ended session: its outcome and host-session record go into the run record (FR-046); it is no longer current. */
async function retireSession(ctx: RunContext, session: SessionHandle): Promise<void> {
  session.ended = true;
  const outcome = await session.host.shutdown();
  await ctx.journal.update((draft) => {
    const entry = draft.hostSessions.find((h) => h.number === session.number);
    if (entry === undefined) return;
    entry.endedAt = outcome.record.endedAt;
    entry.record = structuredClone(outcome.record) as typeof entry.record;
  });
  if (ctx.session === session) ctx.session = null;
}

// ---- runAttempt ----------------------------------------------------------------------------------------------------

export interface AttemptResult {
  readonly attemptId: string; readonly attempt: number; readonly countsAsRetry: boolean;
  readonly outcome: 'completed' | 'failed' | 'aborted' | 'paused';
  readonly failure?: SegmentFailure;              // plan section 3.9
  readonly log: ExecutionLog | null;              // null only when the log itself could not be written
  readonly sessionEnded: boolean;                 // the caller opens a new session before the next attempt
  readonly warnings: readonly Warning[];
}

/**
 * One attempt, plan section 3.5 steps 0 to 16. Step 0 (the rehash) fails before anything is recorded; every later
 * failure runs the FR-042 cleanup and writes the attempt's log; only a completed take whose files hash as the record
 * says is promoted, all or nothing (PD21).
 */
export async function runAttempt(ctx: RunContext, session: SessionHandle, seg: CompiledSegment,
  attemptId: string, attempt: number): Promise<AttemptResult> {
  const countsAsRetry = nextCountsAsRetry.get(ctx) ?? false;
  nextCountsAsRetry.delete(ctx);
  const demoBytes = nextDemoBytes.get(ctx) ?? await ctx.deps.fs.readFile(ctx.demoFilePath);
  nextDemoBytes.delete(ctx);
  const demoSha256 = sha256Hex(demoBytes);
  if (demoSha256 !== ctx.compiled.demoSha256) {
    return { attemptId, attempt, countsAsRetry, outcome: 'failed', log: null, sessionEnded: session.ended, warnings: [],
      failure: { category: 'precondition_failed', reason: 'demo_file_changed', path: `/segments/${String(seg.index)}`,
        message: `demo.json changed after validation: sha256 ${demoSha256}, validated ${ctx.compiled.demoSha256}` } };
  }
  const demo = JSON.parse(Buffer.from(demoBytes).toString('utf8')) as DemoFile;
  const source = demo.segments[seg.index];
  if (source === undefined) throw new EngineError('invariant', `demo.json has no segment ${String(seg.index)}`);
  // The release model only places note ends; the action list (paths, types, cursor times) does not depend on it. The
  // compiled holds move it as `compile` moved the schedule (specs/krate-demo-phase14/plan.md PD1).
  const resolved = applyHolds(resolveSegment(source, seg.index, indexCatalog(ctx.snapshot),
    releaseModel(ctx.cfg.process, undefined)), seg.holds ?? []);
  const run = new Attempt(ctx, session, seg, attemptId, attempt, countsAsRetry, resolved.actions,
    resolved.transitions.map((t) => t.path), resolved.clears.map((c) => c.path));
  await run.prime();
  return run.run();
}

type UploadEntry = ExecutionLog['uploads'][number];
type LiveRecord = NonNullable<ActionRecord['live']>;
type Mark = { wallTime: string; sample: number };
type AttemptOutcome = AttemptResult['outcome'];

/** An issued live action. */
interface Issued {
  readonly action: LiveAction;
  /** The transport sample of its cursor time. */
  readonly target: number;
  readonly record: LiveRecord;
  /** Null for a `load_preset`, and until the plugin's first answer. */
  operationId: () => number | null;
  /**
   * Null while it runs. `completionSample` is null for a `load_preset`: the look that sees the end gives it. `error` is
   * what the attempt ends with.
   */
  settled: { readonly ok: true; readonly at: string; readonly completionSample: number | null }
    | { readonly ok: false; readonly error: unknown } | null;
}

/** An answer of the host to the take poll: the processed sample, and the clock's time when it came. */
interface Look { readonly loop: number; readonly atMs: number }

/**
 * FR-025: asks for `stats()` every `POLL_MS` until `stop`, also while an earlier answer is still to come: a slow answer
 * of the host must not delay the next question.
 */
class TakePoll {
  readonly #host: HostAdapter;
  readonly #clock: EngineDeps['clock'];
  #look: Look | null = null;
  #failure: { readonly error: unknown } | null = null;
  #wake: (() => void) | null = null;
  #stopped = false;

  constructor(host: HostAdapter, clock: EngineDeps['clock']) {
    this.#host = host;
    this.#clock = clock;
    void this.#run();
  }

  /** The newest answer not yet taken, or the next one; rejects with what `stats()` rejected with. */
  async next(): Promise<Look> {
    for (;;) {
      if (this.#failure !== null) throw this.#failure.error;
      const look = this.#look;
      if (look !== null) {
        this.#look = null;
        return look;
      }
      await new Promise<void>((resolve) => {
        this.#wake = resolve;
      });
    }
  }

  stop(): void {
    this.#stopped = true;
  }

  async #run(): Promise<void> {
    while (!this.#stopped) {
      const askedMs = this.#clock.now();
      void this.#ask();
      await waitUntil(this.#clock, askedMs + POLL_MS);
    }
  }

  async #ask(): Promise<void> {
    try {
      const { samples } = await this.#host.stats();
      this.#look = { loop: Number(samples), atMs: this.#clock.now() };
    } catch (error) {
      this.#failure ??= { error };
      this.#stopped = true;
    }
    this.#wake?.();
  }
}

class Attempt {
  readonly #ctx: RunContext;
  readonly #session: SessionHandle;
  readonly #seg: CompiledSegment;
  readonly #attemptId: string;
  readonly #attempt: number;
  readonly #countsAsRetry: boolean;
  readonly #actions: readonly ResolvedAction[];
  readonly #transitionOrder: readonly string[];
  readonly #clears: readonly string[];
  readonly #segPath: string;
  readonly #rate: number;
  readonly #dir: string;
  readonly #paths: TakeRequest['paths'];
  readonly #areasPath: string;
  readonly #liveIndices: readonly number[];
  /** Those of the live actions at which `cutPieces` cuts the schedule. */
  readonly #blockingIndices: readonly number[];

  #startedAt = '';
  #eventsFrom = 0;
  #resetVerified = false;
  #entryState: StateBlob | null = null;
  #starts: StartValuesResult | null = null;
  #pieces: readonly Piece[] = [];
  #uploads: UploadEntry[] = [];
  #uploaded = new Set<number>();
  /** The wall time the take poll first saw the loop at or past each uploaded action's start (FR-031). */
  #startedSeen = new Map<string, string>();
  /** The same for its end. */
  #endedSeen = new Map<string, string>();
  #transitionNumbers = new Map<number, string>();
  #editorOpen = false;
  readonly #io: PresentationIo;
  /** Null when the file was validated without a presentation schema: the plugin has no such API. */
  readonly #presentation: TakePresentation | null;
  #openStep: StepResult = { name: 'open_editor', at: null, result: 'not_reached' };
  /** Steps 2 to 8 (specs/krate-demo-phase12/spec.md FR-036). */
  #steps: readonly StepResult[];
  #verifiedState: PresentationStateDocument | null = null;
  /** What the plugin reports from the verified state on; null before it and after the take. */
  #tracker: PresentationTracker | null = null;
  /** The presentation events that never arrived while the tracker ran. */
  #droppedEvents = 0;
  /** The operations that ran while the state of the tracker was not known. */
  #ranInGap: readonly number[] = [];
  #unsubscribe: (() => void) | null = null;
  #captureStarted = false;
  #finished = false;
  #take: TakeStarted | null = null;
  #takeStartedAt = '';
  #takeFinishedAt: string | null = null;
  #takeCompleted = false;
  #record: CaptureRecord | null = null;
  /** What was measured after the content; null in a take without a needed area. */
  #measured: { readonly areas: readonly MeasuredArea[]; readonly log: MeasuringLog } | null = null;
  /** The hash of the attempt's element-areas.json; null when there is none. */
  #areasSha256: string | null = null;
  #lastLoop = -1;
  /** The clock's time when the answer with `#lastLoop` came. */
  #lastLookMs = 0;
  #live = new Map<string, { status: 'ok' | 'failed'; record: LiveRecord; started: Mark | null; ended: Mark | null }>();
  #completions = new Map<string, number>();
  #markers = new Map<string, LiveRecord>();
  #readbacks = new Map<string, ParameterDisplay>();
  #early: Promise<{ cleared: CleanupStepResult; released: CleanupStepResult }> | null = null;
  #cleanup: CleanupRecord = emptyCleanupRecord();
  #failure: SegmentFailure | null = null;
  #findingValue: unknown;
  /** The PD18 hook fired in this attempt: it stops even when `continue` came before its next check (FR-075). */
  #interrupted = false;
  #stopped: 'aborted' | 'paused' | null = null;
  #hostFailed = false;
  #abortSession = false;
  /** Why the session is aborted after the promotion; null when it stays. */
  #abortAfterPromotion: string | null = null;
  #logUnwritable = false;
  #artifacts: ExecutionLog['artifacts'] = [];
  #exeSha256 = '';
  /** The preset load issued and not yet answered when the attempt stopped; it never rejects. */
  #inFlight: Promise<void> | null = null;
  /** One per issued presentation action, resolved when its end is in its log record; none rejects. */
  readonly #presentationEnds: Promise<void>[] = [];
  readonly #presentationIssued: Issued[] = [];
  #warnings: Warning[];

  constructor(ctx: RunContext, session: SessionHandle, seg: CompiledSegment, attemptId: string, attempt: number,
    countsAsRetry: boolean, actions: readonly ResolvedAction[], transitionOrder: readonly string[],
    clears: readonly string[]) {
    this.#ctx = ctx;
    this.#session = session;
    this.#seg = seg;
    this.#attemptId = attemptId;
    this.#attempt = attempt;
    this.#countsAsRetry = countsAsRetry;
    this.#actions = actions;
    this.#transitionOrder = transitionOrder;
    this.#clears = clears;
    this.#segPath = `/segments/${String(seg.index)}`;
    this.#rate = ctx.cfg.process.sampleRate;
    this.#dir = path.join(ctx.projectDir, 'execution', 'segments', seg.id, 'attempts', attemptId);
    this.#paths = { video: path.join(this.#dir, 'screen-recording.mkv'), wav: path.join(this.#dir, 'plugin-audio.wav'),
      record: path.join(this.#dir, 'capture-record.json'), log: path.join(this.#dir, 'capture-log.jsonl') };
    this.#areasPath = path.join(this.#dir, 'element-areas.json');
    this.#liveIndices = seg.liveActions.map((l) => actionIndexOf(l.path));
    this.#blockingIndices = blockingActions(seg).map((l) => actionIndexOf(l.path));
    // The run's list holds this one already: the run adds it once, before the first take (FR-022 of phase 14).
    const narrationWarning = ctx.narrationWarnings.get(seg.id);
    this.#warnings = narrationWarning === undefined ? [] : [narrationWarning];

    const { host } = session;
    const { presentation: validated, presentationSchema: identity } = ctx.compiled;
    const seams = { api: host.presentationApi, clock: ctx.deps.clock,
      sampleNow: async () => Number((await host.stats()).samples) };
    this.#io = validated === undefined || identity === undefined ? { ...seams, index: null, identity: null }
      : { ...seams, index: indexSchema(validated.schema, ctx.snapshot.authoring.coveredElements), identity };
    const supported = this.#io.index !== null;
    this.#presentation = supported ? { io: this.#io, captured: null, reset: null, restored: null } : null;
    this.#steps = STEPS_IN_THE_EDITOR.map((name) => ({ name, at: null, result: supported ? 'not_reached' : 'not_supported' }));
  }

  async run(): Promise<AttemptResult> {
    await this.#open();
    try {
      await this.#prepare();
      await this.#runTake();
      await this.#readBack();
    } catch (error) {
      await this.#classify(error);
    }
    if (this.#failure === null) {
      await this.#resetPresentation();
      await this.#closeEditor();
      await this.#checkFiles();
    }
    if (this.#failure === null && this.#measured !== null && !this.#stopRequested()) {
      await this.#writeAreas(this.#measured.areas);
    }
    if (this.#failure === null) {
      if (this.#stopRequested()) this.#stop();
      else await this.#promote();
    }
    if (this.#failure !== null) await this.#runCleanup();
    this.#unsubscribe?.();
    return this.#finish();
  }

  // ---- Steps 1 to 6 ------------------------------------------------------------------------------------------------

  /** Step 1: the attempt directory, the record's attempt entry, `segment_started`, and the PD18 hook armed. */
  async #open(): Promise<void> {
    const ctx = this.#ctx;
    this.#startedAt = wallNow(ctx);
    await ctx.deps.fs.mkdir(this.#dir);
    this.#eventsFrom = this.#seen().length;
    await ctx.journal.update((draft) => {
      const entry = segmentEntry(draft, this.#seg);
      entry.outcome = 'running';
      entry.category = null;
      entry.reason = null;
      entry.attempts.push({ attemptId: this.#attemptId, attempt: this.#attempt, dir: relativeTo(ctx, this.#dir),
        outcome: 'running', category: null, reason: null, countsAsRetry: this.#countsAsRetry,
        hostSessionNumber: this.#session.number, logPath: null });
    });
    ctx.journal.emit({ type: 'segment_started', segmentId: this.#seg.id, segmentIndex: this.#seg.index,
      attemptId: this.#attemptId, attempt: this.#attempt });
    ctx.control.onAbortOrPause = () => {
      this.#interrupted = true;
      this.#early ??= fireClearAndPanic(this.#session.host, ctx.deps.clock);
      if (this.#captureStarted && !this.#finished) {
        // The take ends now (FR-050); the cleanup's own capture.abort then returns the same record.
        ctx.capture.abort(this.#stopReason()).catch(() => undefined);
      }
    };
  }

  /** Steps 2 to 6: the loop stopped, the verified reset, the entry, the run-time starts and the pieces. */
  async #prepare(): Promise<void> {
    const { host } = this.#session;
    const stats = await host.stats();
    this.#checkStop();
    if (stats.processing) {
      await host.stop();
      this.#checkStop();
    }
    await this.#resetAndVerify();
    this.#resetVerified = true;
    this.#checkStop();
    const entryHash = await this.#applyEntry();
    this.#checkStop();
    this.#ctx.journal.emit({ type: 'entry_applied', segmentId: this.#seg.id, attemptId: this.#attemptId,
      entryStateSha256: entryHash, baselineSha256: this.#session.baselineSha256 });
    this.#starts = await this.#entryStep('the run-time start reads were refused', () =>
      resolveStartValues(host, this.#seg, async () => {
        await this.#resetAndVerify();
        const again = await this.#applyEntry();
        if (again !== entryHash) {
          throw new AttemptFailed({ category: 'entry_state_failed', path: this.#segPath,
            message: `the entry state hash ${again} after the run-time reads differs from the attempt's ${entryHash}` });
        }
      }));
    this.#checkStop();
    this.#pieces = cutPieces(this.#seg, this.#starts.starts, this.#rate);
    this.#uploads = this.#pieces.map((p) => ({ index: p.index, actionPaths: [...p.actionPaths], baseMs: p.baseMs,
      atSample: p.baseSamples, result: 'not_sent' }));
  }

  /** FR-019, FR-039: a host refusal while the entry state is reached is `entry_state_failed`; a host end stays one. */
  async #entryStep<T>(what: string, work: () => Promise<T>): Promise<T> {
    try {
      return await work();
    } catch (error) {
      if (!(error instanceof HostAdapterError) || isHostEnd(error)) throw error;
      throw new AttemptFailed({ category: 'entry_state_failed', path: this.#segPath, message: `${what}: ${messageOf(error)}` });
    }
  }

  /** FR-019: the reset, verified against the session's baseline. */
  async #resetAndVerify(): Promise<void> {
    const { host } = this.#session;
    const hash = await this.#entryStep('the reset to the session baseline was refused', async () => {
      await host.resetToKnownState();
      return stateSha256(await host.captureState());
    });
    if (hash !== this.#session.baselineSha256) {
      throw new AttemptFailed({ category: 'entry_state_failed', path: this.#segPath,
        message: `the reset state hash ${hash} differs from the session baseline ${this.#session.baselineSha256}` });
    }
  }

  /** FR-020, FR-021: the entry preset, then each entry parameter in order; the state captured, its hash returned. */
  async #applyEntry(): Promise<string> {
    const { host } = this.#session;
    const { entry } = this.#seg;
    if (entry.presetId !== undefined) {
      try {
        await host.loadPreset(entry.presetId);
      } catch (error) {
        if (isHostEnd(error)) throw error;
        throw new AttemptFailed({ category: 'entry_state_failed', path: `${this.#segPath}/entry/presetId`,
          message: `the entry preset ${entry.presetId} was refused: ${messageOf(error)}` }, entry.presetId);
      }
    }
    for (const [k, p] of entry.parameters.entries()) {
      try {
        await host.setParameter(p.parameterId, p.value);
      } catch (error) {
        if (isHostEnd(error)) throw error;
        throw new AttemptFailed({ category: 'entry_state_failed', path: `${this.#segPath}/entry/parameters/${String(k)}`,
          message: `the entry parameter ${p.parameterId} = ${String(p.value)} was refused: ${messageOf(error)}` }, p);
      }
    }
    this.#entryState = await this.#entryStep('the entry state could not be captured', () => host.captureState());
    return stateSha256(this.#entryState);
  }

  // ---- Steps 7 to 12 -----------------------------------------------------------------------------------------------

  async #runTake(): Promise<void> {
    const ctx = this.#ctx;
    const { host } = this.#session;
    const editorTitle = `Krate Demo ${this.#attemptId}`;
    try {
      await host.presentation.openEditor(editorTitle);
    } catch (error) {
      if (!(error instanceof HostAdapterError) || isHostEnd(error)) throw error;
      this.#abortSession = true;
      this.#openStep = { name: 'open_editor', at: new Date().toISOString(), result: 'failed', detail: messageOf(error) };
      // FR-071: the finding's value is the host error's name and message.
      throw new AttemptFailed({ category: 'editor_unavailable', reason: 'open', path: this.#segPath,
        message: `the editor could not be opened: ${messageOf(error)}` }, { name: error.name_, message: error.message });
    }
    this.#editorOpen = true;
    this.#unsubscribe = host.onEvent((event) => {
      this.#onHostEvent(event);
    });
    this.#openStep = { name: 'open_editor', at: new Date().toISOString(), result: 'ok' };
    this.#checkStop();
    await this.#enterPresentation();

    const request: TakeRequest = { takeId: this.#attemptId, host, editorTitle,
      process: { ...ctx.cfg.process, pacing: 'realtime' }, env: ctx.request.env, paths: this.#paths,
      configuration: ctx.cfg.capture };
    this.#captureStarted = true;
    const started = await ctx.capture.start(request);
    this.#take = started;
    this.#takeStartedAt = wallNow(ctx);
    for (const u of this.#uploads) u.atSample = started.contentStartSample + (this.#pieces[u.index]?.baseSamples ?? 0);
    ctx.journal.emit({ type: 'take_started', attemptId: this.#attemptId, takeId: started.takeId,
      contentStartSample: started.contentStartSample, sampleRate: started.sampleRate, blockSize: started.blockSize });
    this.#checkStop();

    await this.#whileRecording(async () => {
      await this.#upload(0);
      const poll = new TakePoll(host, ctx.deps.clock);
      try {
        await this.#poll(poll);
      } finally {
        poll.stop();
      }
    });
    await this.#finishTake();
  }

  /** FR-045: when the capture ended the take, its record names the failure, whatever `work` ran into after it. */
  async #whileRecording<T>(work: () => Promise<T>): Promise<T> {
    const { capture } = this.#ctx;
    try {
      return await work();
    } catch (error) {
      if (!(error instanceof StopRequested) && !isHostEnd(error) && capture.status().state === 'failed') {
        throw new CaptureTakeFailed(await capture.abort('the capture ended the take'));
      }
      throw error;
    }
  }

  /** Steps 2 to 8 of the initial presentation state (specs/krate-demo-phase12/spec.md FR-036 to FR-039). */
  async #enterPresentation(): Promise<void> {
    const { steps, capturedState, verifiedState, failure } = await runInitialSteps(this.#io, this.#seg);
    this.#steps = steps;
    this.#verifiedState = verifiedState;
    if (this.#presentation !== null) this.#presentation.captured = capturedState;
    this.#checkStop();
    if (failure !== null) throw new AttemptFailed(failure);
    if (this.#io.index !== null && verifiedState !== null) {
      this.#tracker = new PresentationTracker(this.#io.index, verifiedState);
    }
  }

  /** While the editor is open: the plugin's presentation events, and a window that somebody closed. */
  #onHostEvent(event: HostEvent): void {
    if (event.method === 'editor.closed') {
      this.#editorOpen = false;
    } else if (event.method === 'presentation.events' && this.#tracker !== null) {
      const { events, dropped = 0 } = event.params;
      this.#tracker.onEvents(events, { ms: this.#ctx.deps.clock.now() }, dropped);
      this.#droppedEvents += dropped;
    }
  }

  /**
   * The tracking ends with the take: one warning for each element that changed without an action of the file (FR-069), and
   * one when events were lost, since a change in that gap cannot be told from the file's own.
   */
  #endTracking(): void {
    const tracker = this.#tracker;
    const take = this.#take;
    this.#tracker = null;
    if (tracker === null || take === null || this.#lastLoop < 0) return; // the poll never looked: nothing was recorded
    const lookMs = ((this.#lastLoop - take.contentStartSample) * 1000) / this.#rate;
    const inSegment = (ms: number): string => `${String(Math.round(lookMs + ms - this.#lastLookMs))} ms`;
    for (const { elementId, properties, count, firstMs, lastMs } of tracker.takeUnexpected()) {
      const when = count === 1 ? `at ${inSegment(firstMs)}`
        : `${String(count)} times, first at ${inSegment(firstMs)} and last at ${inSegment(lastMs)}`;
      this.#warn('presentation_changed_unexpectedly',
        `${elementId} changed (${properties.join(', ')}) ${when} of the segment, and no action of the file asked for it`);
    }
    if (this.#droppedEvents > 0) {
      this.#warn('presentation_events_dropped', `${String(this.#droppedEvents)} presentation events of the plugin were ` +
        'lost during the take: a change that no action asked for may have gone unnoticed');
    }
  }

  /**
   * Steps 9 and 10's uploads: piece `k`, after a check in the same turn. A later piece without an item is not sent: its
   * base is the content end, which has passed when a must-complete action at the final cursor completes.
   */
  async #upload(k: number): Promise<void> {
    const piece = this.#pieces[k];
    const entry = this.#uploads[k];
    if (piece === undefined || entry === undefined || this.#take === null) {
      throw new EngineError('invariant', `there is no piece ${String(k)} to upload`);
    }
    this.#checkStop();
    if (k === 0 || piece.items.length > 0) await this.#send(piece, entry);
    this.#uploaded.add(k);
    this.#observeStarts(this.#take.contentStartSample); // a later piece's first actions may be due already
  }

  /** The upload of `piece` at `contentStartSample + baseSamples`; its result goes into `entry`. */
  async #send(piece: Piece, entry: UploadEntry): Promise<void> {
    let summary;
    try {
      summary = await this.#session.host.uploadSchedule(piece.items, { atSample: entry.atSample });
    } catch (error) {
      if (!(error instanceof HostAdapterError) || isHostEnd(error)) throw error;
      entry.result = { refused: { name: error.name_, message: error.message } };
      const after = piece.afterLiveAction;
      if (after === null) throw error; // piece 0 refused: an engine defect (plan section 3.9)
      this.#failLive(after);
      throw new AttemptFailed({ category: 'action_failed', path: after,
        message: `the piece after ${after} was refused: ${messageOf(error)}` });
    }
    entry.result = { accepted: summary.accepted, transitionCount: summary.transitions.length,
      firstSample: Number(summary.firstSample), lastSample: Number(summary.lastSample) };
    if (summary.transitions.length !== piece.transitionPaths.length) {
      throw new EngineError('invariant', `upload ${String(piece.index)} numbered ${String(summary.transitions.length)} ` +
        `transitions for ${String(piece.transitionPaths.length)} transition forms`);
    }
    summary.transitions.forEach((n, i) => {
      const p = piece.transitionPaths[i];
      if (p !== undefined) this.#transitionNumbers.set(n, p);
    });
  }

  /**
   * Step 10 (FR-025, PD4; specs/krate-demo-phase12/spec.md FR-040 to FR-044): the take poll. It issues the live actions
   * in file order. A must-complete one holds back every later one and the next piece until it has succeeded. Only two
   * things wait for a concurrent one: a presentation reset, which would cancel it, and the end of the take.
   */
  async #poll(poll: TakePoll): Promise<void> {
    const ctx = this.#ctx;
    const take = this.#take;
    if (take === null) throw new EngineError('invariant', 'the take poll runs only during a take');
    const cs = take.contentStartSample;
    const end = cs + this.#seg.durationSamples;
    const lives = this.#seg.liveActions;
    let next = 0;
    let piece = 0;
    let blocking: Issued | null = null;
    const concurrent = new Set<Issued>();
    /** The success of the last must-complete action, and the end of the last concurrent one. */
    let releaseSample = cs;
    let concurrentEndSample = cs;

    for (;;) {
      this.#checkStop();
      const { loop, atMs } = await poll.next();
      this.#lastLoop = loop;
      this.#lastLookMs = atMs;
      this.#observeStarts(cs);
      this.#checkStop();
      if (ctx.capture.status().state === 'failed') throw new CaptureEnded();
      this.#observeEnds(cs, loop);
      if (this.#tracker?.needsResync === true) {
        const running = blocking === null ? [...concurrent] : [blocking, ...concurrent];
        if (await this.#resync(this.#tracker, running)) continue; // the query took time, as an upload does
      }

      if (blocking !== null) {
        const success = this.#settle(blocking, loop);
        if (success !== null) {
          this.#completions.set(blocking.action.path, success);
          releaseSample = success;
          blocking = null;
          piece += 1;
          await this.#upload(piece);
          continue; // the upload took time: whether the next action is due is for a new look
        }
      }
      for (const issued of concurrent) {
        const ended = this.#settle(issued, loop);
        if (ended === null) continue;
        concurrent.delete(issued);
        concurrentEndSample = Math.max(concurrentEndSample, ended);
      }
      for (let action = lives[next]; action !== undefined && blocking === null; action = lives[next]) {
        const blocks = action.timingClass === 'must_complete';
        const resets = action.presentation?.action === 'reset_presentation_state';
        if (resets && concurrent.size > 0) break;
        const target = cs + action.sample;
        const due = resets ? Math.max(target, concurrentEndSample) : blocks ? target : Math.max(target, releaseSample);
        if (loop < due) break;
        this.#checkStop();
        const issued = this.#issue(action, target, due, loop);
        next += 1;
        if (blocks) blocking = issued;
        else concurrent.add(issued);
      }
      if (blocking === null && concurrent.size === 0 && next >= lives.length && loop >= end) return;
    }
  }

  /**
   * Issues `action`, which fell due at the sample `due`, unless that is too long ago. A must-complete action has
   * `settleMs` from its cursor time, also when it had to wait; a concurrent one has them from its issue (FR-041, FR-043).
   */
  #issue(action: LiveAction, target: number, due: number, loop: number): Issued {
    const ctx = this.#ctx;
    const ms = (samples: number): number => (samples * 1000) / this.#rate;
    const latenessMs = ms(loop - due);
    const leftMs = action.timingClass === 'must_complete' ? LIMITS.settleMs - ms(loop - target) : LIMITS.settleMs;
    if (latenessMs > LATE_MS || leftMs < 1) {
      this.#live.set(action.path, { status: 'failed', record: { latenessMs }, started: null, ended: null });
      const name = action.presentation?.action ?? action.type;
      const elementId = elementIdOf(action);
      const why = latenessMs > LATE_MS ? `would be issued ${latenessMs.toFixed(1)} ms late (more than ${String(LATE_MS)} ms)`
        : `had to wait until nothing was left of its ${String(LIMITS.settleMs)} ms settle time`;
      throw new AttemptFailed({ category: 'action_failed', path: action.path,
        message: `${name} at ${action.path} ${why}: not issued`,
        ...(action.type === 'load_preset' ? {} : {
          contractError: { code: 'action_execution_failed', reason: 'issued_late' },
          presentation: { action: name, ...(elementId === undefined ? {} : { elementId }) } }) });
    }

    const { presetId } = action;
    if (action.type === 'load_preset' && presetId === undefined) {
      throw new EngineError('invariant', `the load_preset at ${action.path} names no preset`);
    }
    const issuedAt = wallNow(ctx);
    const sample = loop - target + action.sample;
    const issued: Issued = { action, target, record: { issueSample: loop, issuedAt, latenessMs },
      operationId: () => null, settled: null };
    this.#live.set(action.path, { status: 'failed', record: issued.record, started: { wallTime: issuedAt, sample },
      ended: null });
    ctx.journal.emit({ type: 'action_started', attemptId: this.#attemptId, path: action.path,
      sample: presetId === undefined ? sample : action.sample });
    if (presetId === undefined) {
      const { elementId, arguments: args } = action.presentation ?? {};
      if (elementId !== undefined && args?.durationMs !== undefined) {
        this.#tracker?.expectExpiry(elementId, ctx.deps.clock.now() + args.durationMs);
      }
      this.#presentationIssued.push(issued);
      const running = issueAction(this.#io, action, leftMs);
      issued.operationId = () => running.operationId;
      this.#presentationEnds.push(running.ended.then((ended) => {
        this.#presentationEnded(issued, running, ended);
      }));
    } else {
      this.#inFlight = this.#session.host.loadPreset(presetId).then(() => {
        issued.settled = { ok: true, at: wallNow(ctx), completionSample: null };
      }, (error: unknown) => {
        issued.settled = { ok: false, error: isHostEnd(error) ? error : new AttemptFailed({ category: 'action_failed',
          path: action.path, message: `${action.type} at ${action.path} was refused: ${messageOf(error)}` }) };
      });
    }
    return issued;
  }

  /** Takes the end of a presentation action into its log record (FR-047) and for the poll's next look. */
  #presentationEnded(issued: Issued, { operationId }: RunningAction, end: ActionEnd): void {
    if (end.kind === 'host_error') {
      issued.settled = { ok: false, error: end.error };
      return;
    }
    const { action, record } = issued;
    const at = wallNow(this.#ctx);
    const { completionSample, record: operation, checkedState } = end;
    issued.settled = end.kind === 'completed' ? { ok: true, at, completionSample }
      : { ok: false, error: new AttemptFailed(end.failure) };

    const completed = operation !== null && ENDED.has(operation.status) ? { completedAt: at } : {};
    Object.assign(record, completed, completionSample === null ? {} : { completionSample });
    if (operationId === null) return; // refused without an operation: only the failure names the error
    const elementId = elementIdOf(action);
    const failure = end.kind === 'failed' ? end.failure : undefined;
    const error = operation?.error
      ?? (failure?.contractError === undefined ? undefined : { ...failure.contractError, message: failure.message });
    record.presentation = { ...(elementId === undefined ? {} : { elementId }), operationId,
      status: operation?.status ?? 'accepted', ...completed,
      ...(checkedState === null ? {} : { checkedState: checkedState.state.elements }),
      ...(error === undefined ? {} : { error }) };
  }

  /**
   * The sample at which `issued` completed, null while it runs; throws what it failed with. `issueAction` holds a
   * presentation action to its limit, so only a preset load is measured here.
   */
  #settle(issued: Issued, loop: number): number | null {
    const { action: { path: at, type }, target, record, settled } = issued;
    const overdue = type === 'load_preset' && loop - target > msToSamples(LIMITS.settleMs, this.#rate);
    if (settled === null) {
      if (!overdue) return null;
      throw new AttemptFailed({ category: 'action_failed', path: at,
        message: `${type} at ${at} did not complete within the ${String(LIMITS.settleMs)} ms settle time` });
    }
    if (!settled.ok) throw settled.error;
    const completionSample = settled.completionSample ?? loop;
    record.completedAt = settled.at;
    record.completionSample = completionSample;
    if (overdue) {
      throw new AttemptFailed({ category: 'action_failed', path: at, message: `${type} at ${at} completed ` +
        `${String(Math.round(((loop - target) * 1000) / this.#rate))} ms after its time, more than the ` +
        `${String(LIMITS.settleMs)} ms settle time` });
    }
    const live = this.#live.get(at);
    if (live !== undefined) {
      live.status = 'ok';
      live.ended = { wallTime: settled.at, sample: completionSample - target + issued.action.sample };
    }
    return completionSample;
  }

  /**
   * The tracker takes the state of every element after lost events (specs/krate-demo-phase12/spec.md FR-008); false when
   * the plugin did not give it, and the next look asks again. `running`: the actions the poll has not settled.
   */
  async #resync(tracker: PresentationTracker, running: readonly Issued[]): Promise<boolean> {
    const state = await queryState(this.#io);
    const operations = [...this.#ranInGap, ...running.flatMap(({ operationId }) => operationId() ?? [])];
    this.#ranInGap = state === null ? operations : [];
    if (state !== null) tracker.resync(state, operations);
    return state !== null;
  }

  /**
   * FR-031: `action_started` for each uploaded action whose sample the last look saw the loop reach. `#statusOf` uses the
   * same comparison, so an action that ends `not_run` has no start.
   */
  #observeStarts(contentStartSample: number): void {
    for (const a of this.#actions) {
      const k = this.#pieceOf(a);
      if (k === null || !this.#uploaded.has(k) || this.#startedSeen.has(a.path)) continue;
      const sample = this.#sampleOf(a.atMs);
      if (this.#lastLoop < contentStartSample + sample) continue;
      this.#startedSeen.set(a.path, wallNow(this.#ctx));
      this.#ctx.journal.emit({ type: 'action_started', attemptId: this.#attemptId, path: a.path, sample });
    }
  }

  /** FR-031: the wall time of each uploaded action whose end the loop has reached since the last poll. */
  #observeEnds(contentStartSample: number, loop: number): void {
    const now = wallNow(this.#ctx);
    for (const a of this.#actions) {
      const k = this.#pieceOf(a);
      if (k === null || !this.#uploaded.has(k) || this.#endedSeen.has(a.path)) continue;
      if (loop >= contentStartSample + this.#endSampleOf(a)) this.#endedSeen.set(a.path, now);
    }
  }

  /**
   * Steps 11 and 12: the markers' effective samples (PD5), the measuring when an element needs it, `capture.finish`, the
   * hook disarmed, `take_finished`.
   */
  async #finishTake(): Promise<void> {
    const ctx = this.#ctx;
    const take = this.#take;
    if (take === null) throw new EngineError('invariant', 'finish follows a started take');
    const cs = take.contentStartSample;
    const markers = this.#seg.markers.map((m) => {
      const j = actionIndexOf(m.path);
      let completion: number | null = null;
      for (const l of this.#seg.liveActions) {
        if (actionIndexOf(l.path) < j && l.timingClass === 'must_complete') completion = this.#completions.get(l.path) ?? null;
      }
      const own = cs + m.sample;
      const effectiveSample = completion === null ? own : Math.max(own, completion);
      this.#markers.set(m.path, { effectiveSample, delayedBy: effectiveSample - own });
      return { path: m.path, marker: m.marker, sample: effectiveSample };
    });
    // A marker that waited for an action at the final cursor lies after it; the recorder refuses one outside the content.
    const contentEndSample = Math.max(cs + this.#seg.durationSamples, ...markers.map((m) => m.sample));
    // Phase 18 FR-024: with window 0, a segment that has an interval under any other window must be heard once.
    const soundExpected = ctx.cfg.audibleWindowMs === 0 && audibleIntervals(this.#seg, cs, this.#rate, 1).length > 0;
    const content: TakeContent = { contentEndSample, markers,
      audibleIntervals: audibleIntervals(this.#seg, cs, this.#rate, ctx.cfg.audibleWindowMs),
      ...(soundExpected ? { soundExpected } : {}),
      visibleChanges: this.#visibleChanges(contentEndSample) };
    const areas = this.#neededAreas();
    const measuring = areas.length === 0 ? null : await this.#whileRecording(() => this.#measure(areas, content));
    const record = await ctx.capture.finish(measuring === null ? content : { ...content, measuring });
    this.#finished = true;
    this.#endTracking(); // with a measuring it has ended before that
    delete ctx.control.onAbortOrPause;
    this.#takeRecord(record);
    if (record.outcome !== 'completed') throw new CaptureTakeFailed(record);
    this.#takeCompleted = true;
  }

  /** What the seam wants measured. An entry that does not fit this segment is a defect of the engine (PD19 of phase 23). */
  #neededAreas(): readonly SegmentArea[] {
    const { index } = this.#io;
    const areas = this.#ctx.deps.neededAreas(this.#seg);
    const refusal = (why: string): EngineError =>
      new EngineError('invariant', `the needed areas of the segment ${this.#seg.id}: ${why}`);
    if (areas.length > MAX_AREAS) throw refusal(`${String(areas.length)} are more than ${String(MAX_AREAS)}`);
    const layoutActions = this.#seg.liveActions.filter((a) => isLayoutAction({ type: a.type, ...a.presentation }, index))
      .map((a) => actionIndexOf(a.path));
    for (const { elementId, afterAction } of areas) {
      const element = index?.byId.get(elementId);
      if (element === undefined) throw refusal(`the plugin declares no element ${elementId}`);
      if (element.type === 'popup' || element.type === 'tooltip' || !element.actions.includes('highlight')) {
        throw refusal(`${elementId} (${element.type}) cannot be measured`);
      }
      if (afterAction !== null && !layoutActions.includes(afterAction)) {
        throw refusal(`${elementId} is needed after the action ${String(afterAction)}, which is no layout action of it`);
      }
    }
    return areas;
  }

  /**
   * Measures `areas` once the last visible change of `content` has had its time to show, and gives the range of the
   * measuring (specs/krate-demo-phase23/plan.md section 2.2). The tracking ends first: no change by it is unexpected.
   */
  async #measure(areas: readonly SegmentArea[], content: TakeContent): Promise<SampleRange> {
    const { frameRate, uiResponseMs } = resolveConfiguration(this.#ctx.cfg.capture);
    const response = msToSamples(uiResponseMs, this.#rate);
    const afterSample = Math.max(content.contentEndSample, ...content.visibleChanges.map((c) => c.sample + response));
    await this.#waitUntilSample(afterSample);
    this.#endTracking();
    const outcome = await measureElements({ presentation: this.#io, sampleRate: this.#rate, frameRate,
      waitUntilSample: (sample) => this.#waitUntilSample(sample),
      checkStop: () => {
        this.#checkRecording();
      } }, this.#seg, areas, afterSample);
    if (!outcome.ok) throw new AttemptFailed(outcome.failure);
    this.#measured = { areas: outcome.areas, log: outcome.log };
    return outcome.range;
  }

  /** Waits until the loop has processed `sample`, with the content's poll. */
  async #waitUntilSample(sample: number): Promise<void> {
    const poll = new TakePoll(this.#session.host, this.#ctx.deps.clock);
    try {
      for (;;) {
        this.#checkRecording();
        if ((await poll.next()).loop >= sample) return;
      }
    } finally {
      poll.stop();
    }
  }

  /** Throws when a stop was requested or the capture has ended the take. */
  #checkRecording(): void {
    this.#checkStop();
    if (this.#ctx.capture.status().state === 'failed') throw new CaptureEnded();
  }

  /**
   * One entry for each action that changed something that shows (specs/krate-demo-phase12/spec.md FR-046), at its issue:
   * the recording is compared from there on. A change issued well after the content's end is no part of it.
   */
  #visibleChanges(contentEndSample: number): TakeContent['visibleChanges'] {
    const latest = contentEndSample + msToSamples(LATE_MS, this.#rate);
    return this.#presentationIssued.flatMap(({ action: { path: label }, record: { issueSample, presentation } }) => {
      if (issueSample === undefined || issueSample > latest || presentation === undefined) return [];
      if (this.#tracker?.changedVisibly(presentation.operationId) !== true) return [];
      return [{ sample: Math.min(issueSample, contentEndSample), label }];
    });
  }

  /** Step 13 (DS5, FR-032): the readbacks, once the loop has stopped, on each parameter's last uncleared change. */
  async #readBack(): Promise<void> {
    const last = new Map<string, string>();
    for (const p of this.#transitionOrder) {
      const t = this.#seg.transitions.find((x) => x.path === p);
      if (t !== undefined && 'parameter' in t) last.set(t.parameter, p);
    }
    for (const [parameter, p] of last) {
      if (this.#clears.some((c) => actionIndexOf(c) > actionIndexOf(p))) continue;
      this.#checkStop();
      this.#readbacks.set(p, await this.#session.host.getParameterDisplay(parameter));
    }
  }

  // ---- Steps 14 to 16 ----------------------------------------------------------------------------------------------

  /**
   * Before step 14 (specs/krate-demo-phase12/spec.md FR-048): the presentation state reset in the editor that is still
   * open. A failure is a warning; the recording stays valid and the session is aborted after the promotion.
   */
  async #resetPresentation(): Promise<void> {
    if (this.#presentation === null) return;
    const reset = await resetPresentation(this.#presentation, this.#editorOpen);
    this.#cleanup = { ...this.#cleanup, presentationReset: reset };
    if (reset.result !== 'failed') return;
    this.#warnOfReset(reset);
    this.#abortAfterPromotion = 'the presentation state could not be reset after the take';
  }

  #warnOfReset(reset: CleanupStepResult): void {
    this.#warn('presentation_reset_failed', `the presentation state could not be reset: ${reset.detail ?? 'no detail'}`);
  }

  /** Step 14 (FR-071): a refusal after a completed take is a warning; the session is aborted after the promotion. */
  async #closeEditor(): Promise<void> {
    try {
      await this.#session.host.presentation.closeEditor();
      this.#editorOpen = false;
    } catch (error) {
      this.#warn('editor_unavailable_close', `the editor could not be closed after the take: ${messageOf(error)}`);
      this.#abortAfterPromotion = 'the editor could not be closed after the take (FR-071)';
    }
  }

  /** Step 15 (FR-027): every action ok, and the attempt's video and WAV hash as the record says. */
  async #checkFiles(): Promise<void> {
    const record = this.#record;
    const notOk = this.#actions.filter((a) => this.#statusOf(a) !== 'ok').map((a) => a.path);
    if (record === null || notOk.length > 0) {
      this.#failure = { category: 'engine_defect', path: this.#segPath,
        message: `a completed take left actions not ok: ${notOk.join(', ')}` };
      return;
    }
    for (const [what, file, expected] of [['video', this.#paths.video, record.files.video?.sha256],
      ['WAV', this.#paths.wav, record.files.wav?.sha256]] as const) {
      const actual = expected === undefined ? null : sha256Hex(await this.#ctx.deps.fs.readFile(file));
      if (actual === null || actual !== expected) {
        this.#failure = { category: 'artifact_write_failed', path: this.#segPath,
          message: `the take's ${what} ${file} hashes ${actual ?? '(missing)'}, the capture record says ` +
            (expected ?? '(none)') };
        return;
      }
    }
    this.#artifacts = [
      { kind: 'screen-recording', path: expectedPath('screen-recording', this.#seg.id),
        sha256: record.files.video?.sha256 ?? '' },
      { kind: 'plugin-audio', path: expectedPath('plugin-audio', this.#seg.id), sha256: record.files.wav?.sha256 ?? '' },
    ];
  }

  /**
   * After step 15: the places of the measured elements, read from the finished recording into the attempt's
   * element-areas.json (specs/krate-demo-phase23/spec.md FR-027 to FR-029).
   */
  async #writeAreas(measured: readonly MeasuredArea[]): Promise<void> {
    const { deps } = this.#ctx;
    const record = this.#record;
    const [first] = measured;
    if (record === null || first === undefined) throw new EngineError('invariant', 'areas follow a completed measuring');
    const { videoSize } = record.configuration;
    let read: Awaited<ReturnType<typeof readAreas>>;
    try {
      read = await readAreas(deps.frameSource(), this.#paths.video, videoSize, measured, this.#frameOf(record));
    } catch (error) {
      read = { failed: first, why: `the recording could not be read: ${messageOf(error)}` };
    }
    if (this.#stopRequested()) return;
    if ('failed' in read) {
      this.#failure = areaFailure(this.#seg, read.failed, { unusable: read.why });
      return;
    }
    const document: ElementAreas = { schemaVersion: 1, segmentId: this.#seg.id,
      recording: { sha256: record.files.video?.sha256 ?? '', ...videoSize }, areas: read };
    const text = `${JSON.stringify(document, null, 2)}\n`;
    try {
      const problem = elementAreasProblem(document);
      if (problem !== null) throw new Error(`they fail their schema: ${problem.pointer} ${problem.message}`);
      await writeFileAtomic(deps.fs, this.#areasPath, text);
    } catch (error) {
      this.#failure = { category: 'artifact_write_failed', path: this.#segPath,
        message: `the element areas could not be written: ${messageOf(error)}` };
      return;
    }
    this.#areasSha256 = sha256Hex(Buffer.from(text));
  }

  /** The frame that shows a sample, counted from the pre-roll slate, whose frame and time the record has. */
  #frameOf({ configuration: { frameRate }, latency, slates: { preRoll } }: CaptureRecord): (sample: number) => number {
    const firstFrame = preRoll?.firstFrame ?? null;
    const firstFrameMs = preRoll?.firstFrameMs ?? null;
    if (latency === null || firstFrame === null || firstFrameMs === null) throw new Error('its record has no pre-roll slate');
    return (sample) => {
      const videoMs = (sample * 1000) / this.#rate + latency.preRollOffsetMs;
      return firstFrame + Math.floor(((videoMs - firstFrameMs) * frameRate) / 1000);
    };
  }

  /**
   * Step 16 (FR-036, FR-059, PD21): the log written, then the triple and the areas promoted and recorded, all or nothing.
   * Without areas an earlier element-areas.json and its entry go (specs/krate-demo-phase23/spec.md FR-029).
   */
  async #promote(): Promise<void> {
    const ctx = this.#ctx;
    const { fs } = ctx.deps;
    let log: ExecutionLog;
    try {
      log = buildExecutionLog(this.#parts('completed'));
    } catch (error) {
      this.#logUnwritable = true;
      this.#failure = { category: 'artifact_write_failed', path: this.#segPath,
        message: `the execution log fails its schema: ${messageOf(error)}` };
      return;
    }
    try {
      await writeExecutionLog(path.join(this.#dir, 'execution-log.json'), log, fs);
    } catch (error) {
      this.#failure = { category: 'artifact_write_failed', path: this.#segPath,
        message: `the execution log could not be written: ${messageOf(error)}` };
      return;
    }
    const areasSha256 = this.#areasSha256;
    const target = (kind: PromotedKind): string => inProject(ctx, expectedPath(kind, this.#seg.id));
    const earlier = new Map<PromotedKind, ArtifactEntry | undefined>(PROMOTED_KINDS.map((k) =>
      [k, ctx.pm.entries().find((e) => e.kind === k && e.key === this.#seg.id)]));
    const done = { backups: [] as { target: string; backup: string }[], moved: [] as { from: string; to: string }[],
      logWritten: false, recorded: [] as PromotedKind[] };
    const moves: readonly (readonly [string, PromotedKind])[] = [[this.#paths.video, 'screen-recording'],
      [this.#paths.wav, 'plugin-audio'], ...(areasSha256 === null ? [] : [[this.#areasPath, 'element-areas'] as const])];
    const hashed = [...this.#artifacts, ...(areasSha256 === null ? []
      : [{ path: expectedPath('element-areas', this.#seg.id), sha256: areasSha256 }])];
    try {
      for (const kind of PROMOTED_KINDS) {
        this.#checkStop();
        if ((await fs.stat(target(kind))) === null) continue;
        const backup = `${target(kind)}.prev-${this.#attemptId}`;
        await fs.rename(target(kind), backup);
        done.backups.push({ target: target(kind), backup });
      }
      for (const [from, kind] of moves) {
        this.#checkStop();
        await fs.mkdir(path.dirname(target(kind)));
        await fs.rename(from, target(kind));
        done.moved.push({ from, to: target(kind) });
      }
      for (const a of hashed) {
        this.#checkStop();
        const actual = sha256Hex(await fs.readFile(inProject(ctx, a.path)));
        if (actual !== a.sha256) throw new Error(`the promoted ${a.path} hashes ${actual}, the record says ${a.sha256}`);
      }
      this.#checkStop();
      await fs.mkdir(path.dirname(target('execution-log')));
      done.logWritten = true;
      await writeFileAtomic(fs, target('execution-log'), `${JSON.stringify(log, null, 2)}\n`);
      for (const kind of areasSha256 === null ? REPLAY_KINDS : PROMOTED_KINDS) {
        this.#checkStop();
        await ctx.pm.record({ kind, key: this.#seg.id, path: expectedPath(kind, this.#seg.id) });
        done.recorded.push(kind);
      }
      if (areasSha256 === null && earlier.get('element-areas') !== undefined) {
        this.#checkStop();
        // Last, so that no rollback has to put the entry back: recording it again would give it another time.
        await ctx.pm.forget({ kind: 'element-areas', key: this.#seg.id });
      }
    } catch (error) {
      await this.#rollback(done, earlier);
      if (error instanceof StopRequested) {
        this.#stop();
      } else {
        this.#failure = { category: 'artifact_write_failed', path: this.#segPath,
          message: `the promotion failed and was rolled back: ${messageOf(error)}` };
      }
      return;
    }
    for (const { backup } of done.backups) {
      // A backup left behind is harmless: the next promotion backs up under its own attempt's name.
      await fs.rm(backup).catch(() => undefined);
    }
  }

  /** PD21's rollback, in reverse; a step that fails is the warning `promotion_rollback_failed` (its file stays). */
  async #rollback(done: { backups: readonly { target: string; backup: string }[];
    moved: readonly { from: string; to: string }[]; logWritten: boolean; recorded: readonly PromotedKind[] },
  earlier: ReadonlyMap<PromotedKind, ArtifactEntry | undefined>): Promise<void> {
    const ctx = this.#ctx;
    const { fs } = ctx.deps;
    const blocked = new Set<string>();
    const attempt = async (file: string, work: () => Promise<void>): Promise<void> => {
      try {
        await work();
      } catch (error) {
        blocked.add(file);
        this.#warn('promotion_rollback_failed', `the rollback could not restore ${relativeTo(ctx, file)}: ` +
          messageOf(error));
      }
    };
    const logTarget = inProject(ctx, expectedPath('execution-log', this.#seg.id));
    if (done.logWritten) await attempt(logTarget, () => fs.rm(logTarget));
    for (const { from, to } of [...done.moved].reverse()) await attempt(to, () => fs.rename(to, from));
    for (const { target, backup } of [...done.backups].reverse()) {
      if (blocked.has(target)) continue;
      await attempt(target, () => fs.rename(backup, target));
    }
    for (const kind of [...done.recorded].reverse()) {
      const before = earlier.get(kind);
      await attempt(inProject(ctx, expectedPath(kind, this.#seg.id)), async () => {
        if (before === undefined) await ctx.pm.forget({ kind, key: this.#seg.id });
        else await ctx.pm.record({ kind, key: this.#seg.id, path: before.path });
      });
    }
  }

  // ---- Failure, cleanup and the result -----------------------------------------------------------------------------

  /** Plan section 3.9's error table: one segment failure for whatever ended the attempt. */
  async #classify(error: unknown): Promise<void> {
    delete this.#ctx.control.onAbortOrPause;
    this.#endTracking();
    if (error instanceof StopRequested) {
      this.#stop();
    } else if (error instanceof AttemptFailed) {
      this.#failure = error.failure;
      this.#findingValue = error.value;
    } else if (error instanceof CaptureTakeFailed) {
      this.#takeRecord(error.record);
      await this.#fromCaptureRecord(error.record);
    } else if (isHostEnd(error)) {
      await this.#hostEnded();
    } else {
      // CaptureRefusal, a transition-count mismatch, a refused first piece, anything unexpected: Q1's engine defect.
      this.#abortSession = true;
      this.#failure = { category: 'engine_defect', path: this.#segPath, message: messageOf(error) };
    }
  }

  async #fromCaptureRecord(record: CaptureRecord): Promise<void> {
    const category = record.category;
    if (category === null) {
      this.#abortSession = true;
      this.#failure = { category: 'engine_defect', path: this.#segPath, message: 'a failed take named no category' };
    } else if (category === 'aborted' && this.#stopRequested()) {
      this.#stop();
    } else if (category === 'host_failed') {
      await this.#hostEnded();
    } else {
      const f = classifyCaptureCategory(category, () => 'killed');
      this.#failure = (category === 'window_closed' ? await this.#cutOff() : null)
        ?? { ...f, path: this.#segPath, message: record.failures[0]?.message ?? f.message };
    }
  }

  /**
   * The failure of the first presentation action that the closed editor cut off, or null
   * (specs/krate-demo-phase12/plan.md PD13): it names the action, which the capture's record cannot.
   */
  async #cutOff(): Promise<SegmentFailure | null> {
    const unfinished = this.#presentationIssued.filter(({ action }) => this.#live.get(action.path)?.status !== 'ok');
    if (unfinished.length === 0) return null;
    await Promise.race([Promise.all(this.#presentationEnds), sleep(this.#ctx, CUT_OFF_MS)]);
    for (const { settled } of unfinished) {
      if (settled?.ok !== false || !(settled.error instanceof AttemptFailed)) continue;
      const { failure } = settled.error;
      const code = failure.contractError?.code;
      // The plugin ends what runs as cancelled; what reaches it after the close finds no editor.
      if (code === 'operation_cancelled' || code === 'editor_unavailable') return failure;
    }
    return null;
  }

  /** A host-end error (FR-045): the session has ended; the outcome comes from its record. */
  async #hostEnded(): Promise<void> {
    this.#hostFailed = true;
    this.#session.ended = true;
    const { outcome } = await this.#session.host.shutdown();
    this.#failure = { category: 'host_failed', reason: classifyHostOutcome(outcome), path: this.#segPath,
      message: `the host session ended (${outcome})` };
  }

  #stop(): void {
    this.#stopped = this.#ctx.control.state === 'abort_requested' ? 'aborted' : 'paused';
    this.#failure = { category: 'aborted', path: this.#segPath, message: this.#stopReason() };
  }

  #stopReason(): string {
    const { control } = this.#ctx;
    return control.state === 'abort_requested' ? `abort: ${control.abortReason ?? 'requested'}` : 'pause requested';
  }

  /** An abort or a pause was requested, now or earlier in this attempt (a `continue` does not undo the ended take). */
  #stopRequested(): boolean {
    return this.#interrupted || this.#ctx.control.stopRequested();
  }

  #checkStop(): void {
    if (this.#stopRequested()) throw new StopRequested();
  }

  /**
   * FR-042 steps 1 to 6 with the presentation reset (cleanup.ts), then the session aborted for an engine defect or an
   * editor that never opened.
   */
  async #runCleanup(): Promise<void> {
    const ctx = this.#ctx;
    delete ctx.control.onAbortOrPause;
    const f = this.#failure;
    const reason = f === null ? 'cleanup' : `${f.category}${reasonOf(f) === null ? '' : `(${String(reasonOf(f))})`} ` +
      `at ${f.path}`;
    if (this.#inFlight !== null && !this.#hostFailed) {
      // Steps 1 and 2 go out now; the reset waits for the live call in flight, which would change the state after it.
      this.#early ??= fireClearAndPanic(this.#session.host, ctx.deps.clock);
      await this.#inFlight;
    }
    const p = this.#presentation;
    const resetBefore = p?.reset ?? null;
    const { record } = await cleanupAttempt(ctx, this.#session, { captureStarted: this.#captureStarted,
      editorOpen: this.#editorOpen, hostFailed: this.#hostFailed, ...(p === null ? {} : { presentation: p }) },
    this.#early, reason);
    this.#cleanup = record;
    if (resetBefore === null && p?.reset?.result === 'failed') this.#warnOfReset(p.reset);
    if (this.#abortSession && !this.#session.ended) {
      await this.#session.host.abort(reason);
      this.#session.ended = true;
    }
    // The presentation reset cancelled what still ran, or the session has ended: the log gets those ends too.
    await Promise.all(this.#presentationEnds);
    if (this.#captureStarted && this.#record === null) {
      try {
        this.#takeRecord(readCaptureRecord(this.#paths.record));
      } catch (error) {
        // ENOENT: no record was written (the take never got that far), the log's `capture` stays null. Any other refusal
        // (another schemaVersion, a record that fails its schema) is named in the attempt's failure.
        if (!(error instanceof Error && 'code' in error && error.code === 'ENOENT') && this.#failure !== null) {
          this.#failure = { ...this.#failure, message: `${this.#failure.message}; the capture record was refused: ` +
            messageOf(error) };
        }
      }
    }
  }

  /** The capture record of the take: its warnings join the attempt's and the run's (FR-029); `take_finished` once. */
  #takeRecord(record: CaptureRecord): void {
    if (this.#record !== null) return;
    this.#record = record;
    for (const w of record.warnings) this.#warn(w.name, w.message);
    if (this.#take !== null && this.#takeFinishedAt === null) {
      this.#takeFinishedAt = wallNow(this.#ctx);
      this.#ctx.journal.emit({ type: 'take_finished', attemptId: this.#attemptId, outcome: record.outcome,
        category: record.category });
    }
  }

  #warn(name: Warning['name'], message: string): void {
    const warning: Warning = { name, message, segmentId: this.#seg.id };
    this.#warnings.push(warning);
    this.#ctx.warnings.push(warning);
  }

  #failLive(p: string): void {
    const live = this.#live.get(p);
    if (live !== undefined) live.status = 'failed';
    else this.#live.set(p, { status: 'failed', record: {}, started: null, ended: null });
  }

  async #finish(): Promise<AttemptResult> {
    const ctx = this.#ctx;
    const failure = this.#failure ?? undefined;
    const outcome: AttemptOutcome = failure === undefined ? 'completed' : this.#stopped ?? 'failed';
    const logOutcome = outcome === 'paused' ? 'aborted' : outcome;
    const findings = this.#findings();
    let log: ExecutionLog | null = null;
    if (!this.#logUnwritable) {
      try {
        log = buildExecutionLog(this.#parts(logOutcome, findings));
        if (outcome !== 'completed') await writeExecutionLog(path.join(this.#dir, 'execution-log.json'), log, ctx.deps.fs);
      } catch {
        log = null;
      }
    }
    await ctx.journal.update((draft) => {
      const entry = segmentEntry(draft, this.#seg);
      const own = [...entry.attempts].reverse().find((a) => a.attemptId === this.#attemptId);
      if (own !== undefined) {
        own.outcome = outcome;
        own.category = failure?.category ?? null;
        own.reason = reasonOf(failure);
        own.logPath = log === null ? null : relativeTo(ctx, path.join(this.#dir, 'execution-log.json'));
      }
      draft.findings.push(...structuredClone(findings) as typeof draft.findings);
      draft.warnings = structuredClone(ctx.warnings);
    });
    for (const a of this.#actions) {
      const status = this.#statusOf(a);
      ctx.journal.emit({ type: 'action_ended', attemptId: this.#attemptId, path: a.path, status,
        sample: this.#endSampleOf(a) });
    }
    ctx.journal.emit({ type: 'segment_ended', segmentId: this.#seg.id, attemptId: this.#attemptId, outcome,
      category: failure?.category ?? null, reason: reasonOf(failure) });
    if (this.#abortAfterPromotion !== null && !this.#session.ended) {
      await this.#session.host.abort(this.#abortAfterPromotion);
      this.#session.ended = true;
    }
    return { attemptId: this.#attemptId, attempt: this.#attempt, countsAsRetry: this.#countsAsRetry, outcome,
      ...(failure === undefined ? {} : { failure }), log, sessionEnded: this.#session.ended,
      warnings: [...this.#warnings] };
  }

  #findings(): LoggedFinding[] {
    const f = this.#failure;
    const ofPresentation = f === null ? null : presentationFinding(f);
    if (f !== null && isAreaFailure(f)) {
      return [{ ruleId: 'action_failed', severity: 'error', path: f.path,
        allowed: { description: 'the place of every element that a shot shows can be measured in the recording' },
        fixHint: 'Run the segment again. When it fails at the same element again, let the shot show another element.',
        message: f.message, ...ofPresentation }];
    }
    if (f?.category === 'action_failed') {
      return failureOutcome(this.#ctx.compiled, [f.path]).findings.map((finding) => ({ ...finding, ...ofPresentation }));
    }
    if (f?.category === 'entry_state_failed' && ofPresentation !== null) {
      return [{ ruleId: 'entry_state_failed', severity: 'error', path: f.path,
        allowed: { description: 'the editor reaches the segment\'s first page and panels before the recording starts' },
        ...ofPresentation }];
    }
    if (f?.category === 'entry_state_failed') {
      return [{ ruleId: 'entry_state_failed', severity: 'error', path: f.path,
        ...(this.#findingValue === undefined ? {} : { value: this.#findingValue }),
        allowed: { description: 'the reset reaches the session baseline and the entry preset and parameters apply' },
        fixHint: 'Check that the entry preset and parameters exist in this plugin build and that the plugin returns to ' +
          'its loaded state on reset; run `krate-demo metadata` again if the build changed.',
        message: f.message }];
    }
    if (f?.category === 'editor_unavailable') {
      // FR-071: the host error's name and message, and what to do; the open refusal is never retried (DS7).
      return [{ ruleId: 'editor_unavailable', severity: 'error', path: f.path,
        ...(this.#findingValue === undefined ? {} : { value: this.#findingValue }),
        allowed: { description: 'the plugin editor opens in the demo host before the take' },
        fixHint: 'A retry does not help: the plugin editor or the host session is at fault. Check that this plugin ' +
          'build opens its editor in a host, then run the segment again.',
        message: f.message }];
    }
    return [];
  }

  // ---- The log ------------------------------------------------------------------------------------------------------

  #presentationLog(): PresentationLog {
    const schema = this.#io.identity;
    const captured = this.#presentation?.captured ?? null;
    const verified = this.#verifiedState;
    const restored = this.#presentation?.restored ?? null;
    return {
      ...(schema === null ? {} : { schema }),
      steps: [this.#openStep, ...this.#steps],
      ...(captured === null ? {} : { capturedState: viewOf(captured) }),
      ...(verified === null ? {} : { verifiedState: viewOf(verified) }),
      ...(restored === null ? {} : { restoredState: viewOf(restored) }),
    };
  }

  #seen(): readonly SeenEvent[] {
    return sessionEvents.get(this.#session) ?? [];
  }

  /** The piece that carries `a`; null for a live action, which is in none. */
  #pieceOf(a: ResolvedAction): number | null {
    const j = actionIndexOf(a.path);
    if (this.#liveIndices.includes(j)) return null;
    const k = this.#blockingIndices.findIndex((l) => j < l);
    return k === -1 ? this.#blockingIndices.length : k;
  }

  #sampleOf(ms: number): number {
    return msToSamples(ms, this.#rate);
  }

  #endSampleOf(a: ResolvedAction): number {
    const live = this.#live.get(a.path);
    if (live?.ended != null) return live.ended.sample;
    return this.#sampleOf(a.endMs ?? a.atMs);
  }

  #statusOf(a: ResolvedAction): 'ok' | 'failed' | 'not_run' {
    const live = this.#live.get(a.path);
    if (live !== undefined) return live.status;
    const k = this.#pieceOf(a);
    if (k === null || !this.#uploaded.has(k) || this.#take === null) return 'not_run';
    if (this.#takeCompleted) return 'ok';
    return this.#take.contentStartSample + this.#sampleOf(a.atMs) <= this.#lastLoop ? 'ok' : 'not_run';
  }

  /** `appliedAt`: per transition form, when the `schedule.applied` that completed it was observed. */
  #actionRecord(a: ResolvedAction, appliedAt: ReadonlyMap<string, string>, endedAt: string): ActionRecord {
    const cs = this.#take?.contentStartSample ?? null;
    const absolute = (sample: number): number | null => (cs === null ? null : cs + sample);
    const sample = this.#sampleOf(a.atMs);
    const status = this.#statusOf(a);
    const live = this.#live.get(a.path);
    const startWall = live?.started?.wallTime ?? this.#startedSeen.get(a.path) ?? endedAt;
    const started = status === 'not_run' ? null
      : { wallTime: startWall, sample: live?.started?.sample ?? sample, absoluteSample: absolute(live?.started?.sample ?? sample) };
    const endSample = this.#endSampleOf(a);
    const endWall = status === 'not_run' ? endedAt
      : live?.ended?.wallTime ?? appliedAt.get(a.path) ?? this.#endedSeen.get(a.path) ?? this.#takeFinishedAt ?? endedAt;
    const out: { -readonly [K in keyof ActionRecord]: ActionRecord[K] } = {
      path: a.path, type: a.type, timingClass: a.timingClass ?? 'fixed', // a wait has no class (TIMING_CLASS): 'fixed'
      cursorMs: a.atMs, sample, absoluteSample: absolute(sample), status, started,
      ended: { wallTime: endWall, sample: endSample, absoluteSample: absolute(endSample) },
    };
    const ti = this.#seg.transitions.findLastIndex((t) => t.path === a.path);
    const t = this.#seg.transitions[ti];
    if (t !== undefined) {
      const before = this.#starts?.before.get(ti);
      if (before !== undefined) out.before = { value: before.value, valueString: before.valueString, source: before.source };
      const readback = this.#readbacks.get(a.path);
      out.after = { value: restingValue(t), valueString: null, source: 'scheduled', confirmed: appliedAt.has(a.path),
        ...(readback === undefined ? {} : { readback: { value: readback.value, valueString: readback.valueString,
          source: 'read_after_take' as const } }) };
    }
    const midi = this.#seg.midi.find((m) => m.path === a.path);
    if (midi !== undefined) {
      const { blockSize } = this.#ctx.cfg.process; // a ramp's points are the ones the adapter sent
      const entries = expandMidi([midi], { sampleRate: this.#rate, blockSize }).map((e) => {
        const at = { sample: Number(e.sample), absoluteSample: absolute(Number(e.sample)) };
        if (isNoteEntry(e)) return { type: e.kind, note: e.note, velocity: e.velocity ?? 0, channel: e.channel, ...at };
        const { kind, ...moved } = e;
        return { type: kind, ...moved, ...at };
      });
      // The cast: `ActionRecord` types the note entries only; the schema has every shape (phase 25 plan section 4.5).
      out.midi = entries as NonNullable<ActionRecord['midi']>;
    }
    if (live !== undefined && Object.keys(live.record).length > 0) out.live = { ...live.record };
    const marker = this.#markers.get(a.path);
    if (marker !== undefined) out.live = { ...marker };
    return out;
  }

  #parts(outcome: ExecutionLog['outcome'], findings: readonly LoggedFinding[] = []): ExecutionLogParts {
    const ctx = this.#ctx;
    const seen = this.#seen();
    const window = seen.slice(this.#eventsFrom);
    const appliedAt = new Map<string, string>();
    let wavStartSample: number | null = null;
    for (const { event, wallTime } of window) {
      if (event.method === 'schedule.applied') {
        for (const n of event.params.completedTransitions) {
          const p = this.#transitionNumbers.get(n);
          if (p !== undefined) appliedAt.set(p, wallTime);
        }
      } else if (event.method === 'host.log' && event.params.event === 'start') {
        wavStartSample = Number(event.params.fields.startSample);
      }
    }
    const logged = (s: SeenEvent): LoggedHostEvent =>
      ({ method: s.event.method, wallTime: s.wallTime, params: s.event.params }) as LoggedHostEvent;
    const ready = seen.find((s) => s.event.method === 'host.ready');
    const hostEvents = [...(ready === undefined ? [] : [logged(ready)]), ...window
      .filter((s) => LOGGED_METHODS.has(s.event.method) && s.event.method !== 'host.ready').map(logged)];
    const endedAt = wallNow(ctx);
    const f = this.#failure;
    const take = this.#take;
    const record = this.#record;
    const state = this.#entryState;
    const { entry } = this.#seg;
    const narrationTiming = ctx.narration.get(this.#seg.id);
    return {
      runId: ctx.runId, attemptId: this.#attemptId, attempt: this.#attempt,
      segment: { id: this.#seg.id, index: this.#seg.index, path: this.#segPath },
      demoSha256: ctx.compiled.demoSha256, snapshotSha256: ctx.compiled.snapshotSha256,
      validationReportSha256: ctx.validationReportSha256,
      pluginBuild: { pluginVersion: ctx.pluginBuild.pluginVersion, bundleSha256: ctx.pluginBuild.bundleSha256 },
      host: { version: this.#session.ready?.params.hostVersion ?? 'unknown', exeSha256: this.#exeSha256 },
      runConfiguration: ctx.cfg, runConfigurationSha256: ctx.cfgSha256,
      outcome, category: outcome === 'completed' ? null : f?.category ?? null,
      reason: outcome === 'completed' ? null : reasonOf(f ?? undefined),
      startedAt: this.#startedAt, endedAt,
      entry: { resetVerified: this.#resetVerified, baselineSha256: this.#session.baselineSha256,
        ...(entry.presetId === undefined ? {} : { presetId: entry.presetId }),
        parameters: entry.parameters.map((p) => ({ parameterId: p.parameterId, value: p.value })),
        state: state === null ? null : { sha256: stateSha256(state), component: state.component,
          controller: state.controller } },
      runTimeStarts: (this.#starts?.starts ?? []).map((s) => ({ parameter: s.parameter, clearedBy: s.clearedBy,
        value: s.value, valueString: s.valueString,
        transitionPath: this.#seg.transitions[s.transitionIndex]?.path ?? '' })),
      uploads: this.#uploads,
      take: take === null ? null : { takeId: take.takeId, contentStartSample: take.contentStartSample, wavStartSample,
        sampleRate: take.sampleRate, blockSize: take.blockSize, startedAt: this.#takeStartedAt },
      actions: this.#actions.map((a) => this.#actionRecord(a, appliedAt, endedAt)),
      hostSessionNumber: this.#session.number,
      runRecordPath: relativeTo(ctx, ctx.journal.recordPath),
      hostEvents,
      capture: record,
      captureRecordPath: record === null ? null : relativeTo(ctx, this.#paths.record),
      captureLogPath: this.#captureStarted ? relativeTo(ctx, this.#paths.log) : null,
      artifacts: outcome === 'completed' ? this.#artifacts : [],
      findings, warnings: this.#warnings,
      cleanup: this.#cleanup,
      ...(narrationTiming === undefined ? {} : { narrationTiming }),
      presentation: this.#presentationLog(),
      ...(this.#measured === null ? {} : { measuring: this.#measured.log }),
    };
  }

  /** The host executable's hash, read once per run, before the attempt starts. */
  async prime(): Promise<void> {
    this.#exeSha256 = await hostExeSha256(this.#ctx);
  }
}

// ---- runSegmentWithRetries ---------------------------------------------------------------------------------------

export interface SegmentRunResult {
  readonly segmentId: string;
  readonly index: number;
  readonly outcome: 'completed' | 'failed' | 'not_run' | 'aborted';
  readonly attempts: readonly AttemptResult[];
  readonly failure?: SegmentFailure;
  readonly runEnding: boolean;
  /** What ends the run when stage 2, run again, did not accept the file; `failure` is then the last attempt's, if any. */
  readonly stop?: RunStop;
}

function compiledSegment(ctx: RunContext, segIndex: number): CompiledSegment {
  const seg = ctx.compiled.segments[segIndex];
  if (seg === undefined) throw new EngineError('invariant', `the compiled demo has no segment ${String(segIndex)}`);
  return seg;
}

/**
 * Stage 2 again, before an attempt, when the plugin's schema is not the validated one any more. Null: the attempt can
 * start. A host that cannot be asked is `host_start_failed`, as it is before the run's first stage 2.
 */
async function revalidateIfOutdated(ctx: RunContext, session: SessionHandle): Promise<RunStop | null> {
  if (!schemaOutdated.delete(ctx)) return null;
  try {
    const result = await ctx.revalidate(session);
    return 'stop' in result ? result.stop : null;
  } catch (error) {
    if (!(error instanceof HostAdapterError)) throw error;
    return { kind: 'precondition', reason: 'host_start_failed' };
  }
}

/**
 * The retry loop (FR-044 to FR-046, FR-075): a session for each attempt (the current one, or a new one after the last
 * ended), a paused attempt waits for `continue` (no retry used) or ends the segment aborted, a run-ending failure
 * returns at once, and any other failure is judged by `retryVerdictOf`. All further attempts share the one budget
 * `cfg.retries`; a contract error code gets at most one of them (specs/krate-demo-phase12/spec.md FR-050).
 */
export async function runSegmentWithRetries(ctx: RunContext, segIndex: number): Promise<SegmentRunResult> {
  const seg = compiledSegment(ctx, segIndex);
  const segPath = `/segments/${String(segIndex)}`;
  const attempts: AttemptResult[] = [];
  const end = async (outcome: SegmentRunResult['outcome'], failure: SegmentFailure | undefined,
    runEnding: boolean): Promise<SegmentRunResult> => {
    await ctx.journal.update((draft) => {
      const entry = segmentEntry(draft, seg);
      entry.outcome = outcome;
      entry.category = failure?.category ?? null;
      entry.reason = reasonOf(failure);
    });
    return { segmentId: seg.id, index: segIndex, outcome, attempts, ...(failure === undefined ? {} : { failure }),
      runEnding };
  };

  let retriesUsed = 0;
  const retriedCodes = new Set<ContractErrorCode>();
  let lastFailure: SegmentFailure | undefined;
  let countsAsRetry = false;
  for (let n = 1; ; n += 1) {
    let session = ctx.session;
    if (session === null || session.ended) {
      try {
        session = await openSession(ctx);
      } catch (error) {
        nextDemoBytes.delete(ctx);
        const failure: SegmentFailure = error instanceof SessionRefused ? { ...error.failure, path: segPath }
          : { category: 'precondition_failed', reason: 'host_start_failed', path: segPath,
            message: `the demo host could not be started: ${messageOf(error)}` };
        return end('not_run', failure, true);
      }
    }
    const stop = await revalidateIfOutdated(ctx, session);
    if (stop !== null) {
      nextDemoBytes.delete(ctx);
      return { ...await end(lastFailure === undefined ? 'not_run' : 'failed', lastFailure, true), stop };
    }
    nextCountsAsRetry.set(ctx, countsAsRetry);
    // Read again for each attempt: a revalidation replaces the compile result.
    const r = await runAttempt(ctx, session, compiledSegment(ctx, segIndex), attemptIdOf(ctx.runId, segIndex, n), n);
    if (r.sessionEnded) await retireSession(ctx, session);
    const failure = r.failure;
    if (failure?.category === 'precondition_failed' && failure.reason === 'demo_file_changed' && r.log === null) {
      return end('not_run', failure, true); // step 0: no attempt was recorded
    }
    attempts.push(r);
    if (r.outcome === 'paused') {
      ctx.control.markPaused();
      await ctx.journal.update((draft) => {
        draft.state = 'paused';
      });
      ctx.journal.emit({ type: 'paused', segmentId: seg.id, attemptId: r.attemptId });
      if (await ctx.control.waitForContinue() === 'abort') {
        return end('aborted', { category: 'aborted', path: segPath, message: `aborted while paused: ${
          ctx.control.abortReason ?? 'requested'}` }, true);
      }
      await ctx.journal.update((draft) => {
        draft.state = 'running';
      });
      ctx.journal.emit({ type: 'continued', segmentId: seg.id, nextAttemptId: attemptIdOf(ctx.runId, segIndex, n + 1) });
      countsAsRetry = false;
      continue;
    }
    if (r.outcome === 'completed') return end('completed', undefined, false);
    if (r.outcome === 'aborted') return end('aborted', failure, true);
    if (failure === undefined) throw new EngineError('invariant', `attempt ${r.attemptId} failed without a failure`);
    if (failure.category === 'precondition_failed') return end('not_run', failure, true);
    const code = failure.contractError?.code;
    if (code === 'schema_revision_mismatch') schemaOutdated.add(ctx); // also without a retry: the next segment needs it
    const retried = retryVerdictOf(failure) !== 'never' && (code === undefined || !retriedCodes.has(code));
    if (!retried || retriesUsed >= ctx.cfg.retries) return end('failed', failure, false);
    // The retry's step 0 (the rehash) runs before it is announced: a changed file schedules no retry (SC-006).
    const demoBytes = await ctx.deps.fs.readFile(ctx.demoFilePath);
    const demoSha256 = sha256Hex(demoBytes);
    if (demoSha256 !== ctx.compiled.demoSha256) {
      return end('not_run', { category: 'precondition_failed', reason: 'demo_file_changed', path: segPath,
        message: `demo.json changed after validation: sha256 ${demoSha256}, validated ${ctx.compiled.demoSha256}` }, true);
    }
    nextDemoBytes.set(ctx, demoBytes);
    retriesUsed += 1;
    if (code !== undefined) retriedCodes.add(code);
    lastFailure = failure;
    countsAsRetry = true;
    ctx.journal.emit({ type: 'retry_scheduled', segmentId: seg.id, nextAttempt: n + 1, category: failure.category,
      reason: reasonOf(failure) });
  }
}
