// The execution log of one attempt and its deterministic view (specs/krate-demo-phase10/spec.md DS12, FR-031 to FR-038,
// FR-076; plan section 3.10, PD14, PD15, PD19, PD20): `urn:krate-demo:execution-log:v1`, its builder (validated, in
// member order), its reader (the version first), its writer (validated, then atomic), DS12's closed list of
// run-variable members, and the comparison that names the first differing JSON Pointer. Signatures frozen by tasks.md
// T002; bodies, `buildExecutionLog` and `emptyCleanupRecord` are T032's.

import { createHash } from 'node:crypto';
import * as path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

import type { CaptureRecord } from '../capture/types.ts';
import type {
  ContractError, ContractErrorCode, PresentationElementState, PresentationOperationStatus,
} from '../host/presentation-types.ts';
import type { HostEvent, StateBytes } from '../host/types.ts';
import type { NarrationTiming } from '../narration/index.ts';
import { ProjectError } from '../project/errors.ts';
import type { RunTimeFinding } from '../validator/findings.ts';
import type { PresentationSchemaIdentity } from '../validator/gate.ts';
import type { TimingClass } from '../validator/types.ts';
import type { RunCategory, Warning } from './categories.ts';
import type { CleanupRecord, CleanupStepResult } from './cleanup.ts';
import { EngineError } from './errors.ts';
import type { EngineFs } from './fs.ts';
import type { StepResult } from './presentation.ts';
import type { RunConfigurationFile } from './run-configuration.ts';
import { validatorFor } from './schemas.ts';

export interface ExecutionLog {
  readonly schemaVersion: 1;
  readonly runId: string; readonly attemptId: string; readonly attempt: number;
  readonly segment: { readonly id: string; readonly index: number; readonly path: string };
  readonly demoSha256: string; readonly snapshotSha256: string; readonly validationReportSha256: string;
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly host: { readonly version: string; readonly exeSha256: string };
  readonly runConfiguration: RunConfigurationFile; readonly runConfigurationSha256: string;
  readonly outcome: 'completed' | 'failed' | 'aborted';
  readonly category: RunCategory | null; readonly reason: string | null;
  readonly startedAt: string; readonly endedAt: string;
  readonly entry: { readonly resetVerified: boolean; readonly baselineSha256: string; readonly presetId?: string;
    readonly parameters: readonly { parameterId: string; value: number }[];
    readonly state: { readonly sha256: string; readonly component: StateBytes; readonly controller: StateBytes } | null };
  readonly runTimeStarts: readonly { parameter: string; clearedBy: string; value: number; valueString: string;
    transitionPath: string }[];
  readonly uploads: readonly { index: number; actionPaths: string[]; baseMs: number; atSample: number;
    result: { accepted: number; transitionCount: number; firstSample: number; lastSample: number }
          | { refused: { name: string; message: string } } | 'not_sent' }[];
  readonly take: { takeId: string; contentStartSample: number; wavStartSample: number | null; sampleRate: number;
    blockSize: number; startedAt: string } | null;
  readonly actions: readonly ActionRecord[];
  readonly hostSessionNumber: number; readonly runRecordPath: string;
  readonly hostEvents: readonly LoggedHostEvent[];
  readonly capture: CaptureRecord | null;            // $ref urn:krate-demo:capture-record:v1 (PD14: null when no take)
  readonly captureRecordPath: string | null; readonly captureLogPath: string | null;
  readonly artifacts: readonly { kind: 'screen-recording' | 'plugin-audio'; path: string; sha256: string }[];
  readonly findings: readonly LoggedFinding[]; readonly warnings: readonly Warning[];
  readonly cleanup: CleanupRecord;
  /** Absent: file timing, no holds (specs/krate-demo-phase14/spec.md FR-023). */
  readonly narrationTiming?: NarrationTiming;
  /** Absent in a log written before specs/krate-demo-phase12 (its FR-037). */
  readonly presentation?: PresentationLog;
  /** Absent: no element was measured. */
  readonly measuring?: MeasuringLog;
}

/**
 * The times of the measuring (specs/krate-demo-phase23/spec.md FR-030), never a place: `fixedMs` for the reset, the
 * entry and the layout actions; `ms` from the request for `measure_dark` to the end of the clearing.
 */
export interface MeasuringLog {
  readonly fixedMs: number;
  readonly areas: readonly { readonly elementId: string; readonly afterAction: number | null; readonly ms: number }[];
}

/** A state as the log holds it: the selected tabs (the builder sorts them) and the expansion of every panel and section. */
export interface PresentationView {
  readonly selected: readonly string[]; readonly expanded: Readonly<Record<string, boolean>>;
}

/** The eight initial steps in order, and the states of steps 3 and 8 and of the cleanup; one never queried is absent. */
export interface PresentationLog {
  readonly schema?: PresentationSchemaIdentity;
  readonly steps: readonly StepResult[];
  readonly capturedState?: PresentationView; readonly verifiedState?: PresentationView;
  readonly restoredState?: PresentationView;
}

/** What the plugin answered to a presentation action (specs/krate-demo-phase12/spec.md FR-047). */
export interface ActionPresentation {
  readonly elementId?: string; readonly operationId: number; readonly status: PresentationOperationStatus;
  readonly completedAt?: string;
  /** The queried properties of the elements concerned, by element ID. */
  readonly checkedState?: Readonly<Record<string, PresentationElementState>>;
  readonly error?: ContractError;
}

/** A run-time finding; `presentation` when a presentation action or an initial step failed (FR-051). */
export type LoggedFinding = RunTimeFinding & {
  readonly presentation?: { readonly action: string; readonly elementId?: string; readonly errorCode: ContractErrorCode;
    readonly reason?: string };
};

export interface ActionRecord {
  readonly path: string; readonly type: string; readonly timingClass: TimingClass;
  readonly cursorMs: number; readonly sample: number; readonly absoluteSample: number | null;
  readonly status: 'ok' | 'failed' | 'not_run';
  readonly started: { wallTime: string; sample: number; absoluteSample: number | null } | null;  // null for not_run
  readonly ended: { wallTime: string; sample: number; absoluteSample: number | null };
  readonly before?: { value: number; valueString: string; source: 'read_stopped' | 'derived' };
  readonly after?: { value: number; valueString: null; source: 'scheduled'; confirmed: boolean;
    readback?: { value: number; valueString: string; source: 'read_after_take' } };
  readonly midi?: readonly { type: 'noteOn' | 'noteOff'; note: number; velocity: number; channel: number;
    sample: number; absoluteSample: number | null }[];
  readonly live?: { issueSample?: number; issuedAt?: string; completedAt?: string; completionSample?: number;
    latenessMs?: number; effectiveSample?: number; delayedBy?: number; presentation?: ActionPresentation };
}

/** The six listed notifications, each with the closed `params` of its HostEvent member (src/host/types.ts:243-282). */
export type LoggedHostEvent = { readonly wallTime: string } & Extract<HostEvent, { method:
  'host.ready' | 'plugin.edit' | 'plugin.restart' | 'editor.closed' | 'host.error' | 'host.exiting' }>;

/** Every member of the log but `schemaVersion`, which `buildExecutionLog` supplies. */
export type ExecutionLogParts = Omit<ExecutionLog, 'schemaVersion'>;

const LOG_SCHEMA_ID = 'urn:krate-demo:execution-log:v1';
const LOG_SCHEMA_VERSION = 1;

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** Undefined when `value` is a log of the schema, else its first errors as `<instance path> <message>`. */
function schemaProblem(value: unknown): string | undefined {
  const validate = validatorFor(LOG_SCHEMA_ID);
  if (validate(value)) return undefined;
  const errors = (validate.errors ?? []).slice(0, 5).map((e) => {
    const extra = e.keyword === 'additionalProperties' ? ` (${String(e.params.additionalProperty)})` : '';
    return `${e.instancePath === '' ? '/' : e.instancePath} ${e.message ?? e.keyword}${extra}`;
  });
  return errors.length === 0 ? 'failed its schema' : errors.join('; ');
}

function requireValid(value: unknown, what: string): void {
  const problem = schemaProblem(value);
  if (problem !== undefined) throw new EngineError('invariant', `${what} fails its schema: ${problem}`);
}

/** Every cleanup step `not_applicable` with no wall time: the record of an attempt whose cleanup did not run. */
export function emptyCleanupRecord(): CleanupRecord {
  const step = (): CleanupStepResult => ({ result: 'not_applicable', at: null });
  return { scheduleCleared: step(), notesReleased: step(), captureStopped: step(), processStopped: step(),
    editorClosed: step(), stateReset: step(), presentationReset: 'not_applicable' };
}

/** `value` with `order`'s members first, in that order; any other member stays behind them, for the schema to judge. */
function inOrder<T extends object>(value: T, order: readonly (keyof T & string)[]): T {
  const keys = new Set<string>([...order.filter((k) => Object.hasOwn(value, k)), ...Object.keys(value)]);
  return Object.fromEntries([...keys].map((k) => [k, Reflect.get(value, k) as unknown])) as T;
}

function orderedView(view: PresentationView): PresentationView {
  return inOrder({ ...view, selected: [...view.selected].sort() }, ['selected', 'expanded']);
}

/** The `presentation` member in the schema's order, each state's selected tabs sorted. */
function orderedPresentation(p: PresentationLog): PresentationLog {
  return inOrder({
    ...p,
    ...(p.schema === undefined ? {} : { schema: inOrder(p.schema, ['pluginId', 'schemaRevision', 'schemaGeneration']) }),
    steps: p.steps.map((s) => inOrder(s, ['name', 'result', 'at', 'detail'])),
    ...(p.capturedState === undefined ? {} : { capturedState: orderedView(p.capturedState) }),
    ...(p.verifiedState === undefined ? {} : { verifiedState: orderedView(p.verifiedState) }),
    ...(p.restoredState === undefined ? {} : { restoredState: orderedView(p.restoredState) }),
  }, ['schema', 'steps', 'capturedState', 'verifiedState', 'restoredState']);
}

function orderedMeasuring(m: MeasuringLog): MeasuringLog {
  return inOrder({ ...m, areas: m.areas.map((a) => inOrder(a, ['elementId', 'afterAction', 'ms'])) }, ['fixedMs', 'areas']);
}

function orderedAction(a: ActionRecord): ActionRecord {
  if (a.live?.presentation === undefined) return a;
  const { presentation, ...live } = a.live;
  return { ...a, live: { ...live, presentation: inOrder(presentation,
    ['elementId', 'operationId', 'status', 'completedAt', 'checkedState', 'error']) } };
}

function orderedFinding(f: LoggedFinding): LoggedFinding {
  if (f.presentation === undefined) return f;
  const { presentation, ...finding } = f;
  return { ...finding, presentation: inOrder(presentation, ['action', 'elementId', 'errorCode', 'reason']) };
}

/**
 * Assembles the log in the schema's member order with `schemaVersion` 1, keeping only `accepted`, `transitionCount`,
 * `firstSample` and `lastSample` of an accepted upload's result (PD19), and validates it: a log that fails its own
 * schema throws `EngineError('invariant')` (FR-036). Pure: `parts` is not changed and the log shares none of it.
 */
export function buildExecutionLog(parts: ExecutionLogParts): ExecutionLog {
  const p = structuredClone(parts);
  const log: ExecutionLog = {
    schemaVersion: LOG_SCHEMA_VERSION,
    runId: p.runId, attemptId: p.attemptId, attempt: p.attempt,
    segment: p.segment,
    demoSha256: p.demoSha256, snapshotSha256: p.snapshotSha256, validationReportSha256: p.validationReportSha256,
    pluginBuild: p.pluginBuild,
    host: p.host,
    runConfiguration: p.runConfiguration, runConfigurationSha256: p.runConfigurationSha256,
    outcome: p.outcome,
    category: p.category, reason: p.reason,
    startedAt: p.startedAt, endedAt: p.endedAt,
    entry: p.entry,
    runTimeStarts: p.runTimeStarts,
    uploads: p.uploads.map((u) => ({ ...u, result: typeof u.result === 'string' || 'refused' in u.result ? u.result
      : { accepted: u.result.accepted, transitionCount: u.result.transitionCount, firstSample: u.result.firstSample,
          lastSample: u.result.lastSample } })),
    take: p.take,
    actions: p.actions.map(orderedAction),
    hostSessionNumber: p.hostSessionNumber, runRecordPath: p.runRecordPath,
    hostEvents: p.hostEvents,
    capture: p.capture,
    captureRecordPath: p.captureRecordPath, captureLogPath: p.captureLogPath,
    artifacts: p.artifacts,
    findings: p.findings.map(orderedFinding), warnings: p.warnings,
    cleanup: p.cleanup,
    ...(p.narrationTiming === undefined ? {} : { narrationTiming: p.narrationTiming }),
    ...(p.presentation === undefined ? {} : { presentation: orderedPresentation(p.presentation) }),
    ...(p.measuring === undefined ? {} : { measuring: orderedMeasuring(p.measuring) }),
  };
  requireValid(log, 'the execution log');
  return log;
}

/** The version first (FR-069), then the schema. */
export function readExecutionLog(text: string): ExecutionLog {
  let value: unknown;
  try {
    value = JSON.parse(text);
  } catch (error) {
    if (!(error instanceof SyntaxError)) throw error;
    throw new EngineError('invariant', `execution-log.json is not JSON: ${error.message}`);
  }
  if (!isRecord(value)) throw new EngineError('invariant', 'execution-log.json is not a JSON object');
  const found = value.schemaVersion;
  if (found !== LOG_SCHEMA_VERSION) {
    throw new EngineError('invariant', `execution-log.json: schemaVersion ${found === undefined ? 'missing'
      : JSON.stringify(found)}, this build reads ${String(LOG_SCHEMA_VERSION)}`);
  }
  requireValid(value, 'execution-log.json');
  return value as unknown as ExecutionLog;
}

// The rename retry of src/engine/fs.ts (`renameWithRetry`, module-private there): an indexer or antivirus holding the
// file open is retried; any other error fails at once.
const RENAME_ATTEMPTS = 5;
const RENAME_RETRY_MS = 50;
const TRANSIENT_RENAME_CODES: readonly unknown[] = ['EPERM', 'EACCES', 'EBUSY'];

async function renameWithRetry(fs: EngineFs, from: string, to: string): Promise<void> {
  for (let attempt = 1; ; attempt += 1) {
    try {
      await fs.rename(from, to);
      return;
    } catch (error) {
      const code = error instanceof Error && 'code' in error ? error.code : undefined;
      if (attempt >= RENAME_ATTEMPTS || !TRANSIENT_RENAME_CODES.includes(code)) throw error;
      await delay(RENAME_RETRY_MS);
    }
  }
}

/**
 * Validates (a log that fails its schema rejects `EngineError('invariant')` and nothing is written), serialises with
 * 2-space indentation and one trailing newline, writes `<file>.tmp-<pid>` and renames it over `file` (FR-036), and
 * resolves to the written bytes' SHA-256. A write or rename failure removes the temporary file and rejects
 * `ProjectError('E_WRITE_FAILED')` naming the file, as `writeFileAtomic` does.
 */
export async function writeExecutionLog(file: string, log: ExecutionLog, fs: EngineFs): Promise<string> {
  requireValid(log, path.basename(file));
  const bytes = Buffer.from(`${JSON.stringify(log, null, 2)}\n`, 'utf8');
  const tmp = `${file}.tmp-${String(process.pid)}`;
  try {
    await fs.writeFile(tmp, bytes);
    await renameWithRetry(fs, tmp, file);
  } catch (error) {
    await fs.rm(tmp);
    const cause = error instanceof Error ? error.message : String(error);
    throw new ProjectError('E_WRITE_FAILED', `${path.basename(file)} could not be written: ${cause}`, file);
  }
  return createHash('sha256').update(bytes).digest('hex');
}

/** DS12's closed list as JSON Pointer patterns, `*` = any key or index (plan section 3.10, SC-027, user ruling
 * 2026-12-19): wall times, ids and the attempt number, `hostSessionNumber`, absolute samples, `live`, the capture
 * record's run-variable members, host event wall times and the pid, media hashes, and paths holding a run or attempt
 * id; and the times and operation identifiers of the presentation members (specs/krate-demo-phase12/plan.md section 4.5;
 * those of an action are listed before `live`, which holds them). */
export const DETERMINISTIC_VIEW_EXCLUSIONS: readonly string[] = Object.freeze([
  '/runId', '/attemptId', '/attempt', '/hostSessionNumber', '/startedAt', '/endedAt', '/runRecordPath',
  '/captureRecordPath', '/captureLogPath',
  '/take/takeId', '/take/contentStartSample', '/take/wavStartSample', '/take/startedAt',
  '/uploads/*/atSample', '/uploads/*/result/firstSample', '/uploads/*/result/lastSample',
  '/actions/*/absoluteSample', '/actions/*/started/wallTime', '/actions/*/started/absoluteSample',
  '/actions/*/ended/wallTime', '/actions/*/ended/absoluteSample', '/actions/*/midi/*/absoluteSample',
  '/actions/*[live]/started/sample', '/actions/*[live]/ended/sample',
  '/actions/*/live/presentation/operationId', '/actions/*/live/presentation/completedAt', '/actions/*/live',
  '/presentation/steps/*/at',
  '/hostEvents/*/wallTime', '/hostEvents/*/params/pid',
  '/artifacts/*/sha256',
  '/cleanup/*/at',
  '/capture/takeId', '/capture/failures', '/capture/warnings', '/capture/tools', '/capture/recorder', '/capture/host',
  '/capture/files',
  '/capture/content', '/capture/slates', '/capture/latency', '/capture/markers', '/capture/audio',
  '/capture/notificationState',
  '/capture/outputIdx', '/capture/checks/*/message', '/capture/checks/*/measured',
]);

export function deterministicViewExclusions(): readonly string[] {
  return DETERMINISTIC_VIEW_EXCLUSIONS;
}

/** `*[live]`: every entry that has a `live` member (a live action's measured samples; user ruling 2026-12-24). */
const LIVE_ENTRIES = '*[live]';

/** Deletes every object member the pattern's tokens name below `node`; `*` walks every key or index. */
function removeMatching(node: unknown, tokens: readonly string[]): void {
  const [head, ...rest] = tokens;
  if (head === undefined || typeof node !== 'object' || node === null) return;
  const keys = head === '*' ? Object.keys(node)
    : head === LIVE_ENTRIES ? Object.entries(node).filter(([, v]) => isRecord(v) && Object.hasOwn(v, 'live')).map(([k]) => k)
      : [head];
  for (const key of keys) {
    if (rest.length > 0) removeMatching(Reflect.get(node, key), rest);
    else if (!Array.isArray(node)) Reflect.deleteProperty(node, key);
  }
}

/** The log without exactly the members of `DETERMINISTIC_VIEW_EXCLUSIONS`, in a structured clone (the input is kept). */
export function deterministicView(log: ExecutionLog): unknown {
  const view: unknown = structuredClone(log);
  for (const pattern of DETERMINISTIC_VIEW_EXCLUSIONS) removeMatching(view, pattern.split('/').slice(1));
  return view;
}

/** RFC 6901 escaping of one reference token. */
function escapeToken(key: string): string {
  return key.replace(/~/g, '~0').replace(/\//g, '~1');
}

/** The first JSON Pointer at which `a` and `b` differ, walking `a`'s key order then `b`'s extra keys; null when equal. */
function firstDifference(a: unknown, b: unknown, at: string): string | null {
  if (Array.isArray(a) && Array.isArray(b)) {
    for (let i = 0; i < Math.max(a.length, b.length); i += 1) {
      const here = `${at}/${String(i)}`;
      if (i >= a.length || i >= b.length) return here;
      const found = firstDifference(a[i], b[i], here);
      if (found !== null) return found;
    }
    return null;
  }
  if (isRecord(a) && isRecord(b)) {
    const keys = [...Object.keys(a), ...Object.keys(b).filter((k) => !Object.hasOwn(a, k))];
    for (const key of keys) {
      const here = `${at}/${escapeToken(key)}`;
      if (!Object.hasOwn(a, key) || !Object.hasOwn(b, key)) return here;
      const found = firstDifference(a[key], b[key], here);
      if (found !== null) return found;
    }
    return null;
  }
  return a === b ? null : at;
}

/** Compares the two views and names the first differing member's JSON Pointer (FR-076: `/entry/baselineSha256`). */
export function compareDeterministicViews(a: ExecutionLog, b: ExecutionLog): { equal: true } | { equal: false; pointer: string } {
  const pointer = firstDifference(deterministicView(a), deterministicView(b), '');
  return pointer === null ? { equal: true } : { equal: false, pointer };
}
