// Jobs (specs/krate-demo-phase10/spec.md DS10, FR-053 to FR-057, FR-070; plan section 3.3, PD6, PD11): the project
// lock shared by run, validate and metadata, the run record and the run event log of one run, and stale-lock recovery.
// Imports no host module. `RunRecord` and `RunEvent` are the TypeScript forms of `urn:krate-demo:run-record:v1` and
// `urn:krate-demo:run-event:v1` (plan sections 4.3, 4.4), written out member by member. Signatures frozen by tasks.md
// T002 (with its correction 9: the journal takes the listeners); bodies are T031's. Every write goes through `EngineFs`.

import { randomBytes } from 'node:crypto';
import * as path from 'node:path';

import type { HostSessionRecord } from '../host/types.ts';
import type { Clock } from '../host/clock.ts';
import type { FailureCategory } from '../capture/types.ts';
import type { RunCategory, Warning } from './categories.ts';
import type { CleanupRecord } from './cleanup.ts';
import { EngineError } from './errors.ts';
import type { LoggedFinding } from './execution-log.ts';
import { type EngineFs, nodeEngineFs, writeFileAtomic } from './fs.ts';
import type { RunMode } from './index.ts';
import { executionAjv, type ExecutionSchemaId, validatorFor } from './schemas.ts';

export const LOCK_FILE = 'execution/run.lock';

const LOCK_ID: ExecutionSchemaId = 'urn:krate-demo:run-lock:v1';
const RECORD_ID: ExecutionSchemaId = 'urn:krate-demo:run-record:v1';
const EVENT_ID: ExecutionSchemaId = 'urn:krate-demo:run-event:v1';
const RECORD_FILE = 'run-record.json';
const EVENTS_FILE = 'run-events.jsonl';

function lockPathOf(projectDir: string): string {
  return path.join(projectDir, LOCK_FILE);
}

/** `execution/runs/<runId>`: the run record, the run events and the attempt directories of one run. */
function runDirOf(projectDir: string, runId: string): string {
  return path.join(projectDir, 'execution', 'runs', runId);
}

function codeOf(error: unknown): unknown {
  return error instanceof Error && 'code' in error ? error.code : undefined;
}

function messageOf(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function decode(bytes: Uint8Array): string {
  return new TextDecoder().decode(bytes);
}

/** Undefined when `validate` accepts the value, else its first errors as `<instance path> <message>`. */
function problemOf(validate: ReturnType<typeof validatorFor>, value: unknown): string | undefined {
  if (validate(value)) return undefined;
  const errors = (validate.errors ?? []).slice(0, 5).map((e) => {
    const extra = e.keyword === 'additionalProperties' ? ` (${String(e.params.additionalProperty)})` : '';
    return `${e.instancePath === '' ? '/' : e.instancePath} ${e.message ?? e.keyword}${extra}`;
  });
  return errors.length === 0 ? 'fails its schema' : errors.join('; ');
}

/** The 14 event types (plan section 4.3); a mapped type, so a new member of `RunEvent` fails typecheck here. */
const RUN_EVENT_TYPES: { readonly [K in RunEvent['type']]: true } = {
  run_started: true, gate_passed: true, host_started: true, run_ended: true, segment_started: true,
  entry_applied: true, segment_ended: true, take_started: true, take_finished: true, action_started: true,
  action_ended: true, retry_scheduled: true, paused: true, continued: true,
};

/**
 * The run event's problem. The schema is a `oneOf` of 14 closed objects, so its own errors list every branch; the
 * message is taken from the branch the event's `type` names (`<id>#/$defs/<type>`), the verdict from the whole schema.
 */
function eventProblem(value: Record<string, unknown>): string | undefined {
  const wholeProblem = problemOf(validatorFor(EVENT_ID), value);
  if (wholeProblem === undefined) return undefined;
  const type = value.type;
  const branch = typeof type === 'string' && Object.hasOwn(RUN_EVENT_TYPES, type)
    ? executionAjv().getSchema(`${EVENT_ID}#/$defs/${type}`)
    : undefined;
  return (branch === undefined ? undefined : problemOf(branch, value)) ?? wholeProblem;
}

function recordProblem(value: unknown): string | undefined {
  return problemOf(validatorFor(RECORD_ID), value);
}

function lockProblem(value: unknown): string | undefined {
  return problemOf(validatorFor(LOCK_ID), value);
}

/** Throws `EngineError('invariant')` naming the file and the problem. */
function requireNoProblem(file: string, problem: string | undefined): void {
  if (problem !== undefined) throw new EngineError('invariant', `${file}: ${problem}`);
}

/**
 * FR-069 and plan section 4 "Version check": parses the JSON, reads `schemaVersion` alone and refuses any value but 1
 * by name before the schema runs, then applies the schema. Every refusal is `EngineError('invariant')`.
 */
function readVersioned(text: string, file: string, problem: (value: Record<string, unknown>) => string | undefined):
  Record<string, unknown> {
  let value: unknown;
  try {
    value = JSON.parse(text);
  } catch (error) {
    throw new EngineError('invariant', `${file}: not JSON: ${messageOf(error)}`);
  }
  if (!isObject(value)) throw new EngineError('invariant', `${file}: not a JSON object`);
  if (value.schemaVersion !== 1) {
    const found = value.schemaVersion === undefined ? 'missing' : JSON.stringify(value.schemaVersion);
    throw new EngineError('invariant', `${file}: schemaVersion ${found}, this build reads 1`);
  }
  requireNoProblem(file, problem(value));
  return value;
}

/**
 * The wall time on `clock` (`Clock.now()` is monotonic milliseconds, `src/host/clock.ts:16-17`): the wall time when
 * this was made plus the clock's elapsed time since, so the times never go backwards and a fake clock drives them.
 */
function wallClockOn(clock: Clock): () => string {
  const wallMs = Date.now();
  const startMs = clock.now();
  return () => new Date(wallMs + Math.max(0, clock.now() - startMs)).toISOString();
}

export interface RunLock {
  readonly schemaVersion: 1; readonly runId: string; readonly pid: number;
  readonly startedAt: string; readonly commandLine: readonly string[];
}

export type LockState =
  | { readonly kind: 'none' }
  | { readonly kind: 'live'; readonly lock: RunLock; readonly path: string }
  | { readonly kind: 'stale'; readonly lock: RunLock; readonly path: string }
  | { readonly kind: 'unreadable'; readonly path: string; readonly message: string };  // treated as live (refused)

/** Shared by run, validate and metadata (PD11). */
export type PidProbe = (pid: number) => 'alive' | 'gone';

/**
 * `process.kill(pid, 0)`: ESRCH gone, EPERM alive (a process the caller may not signal). Any other error also counts
 * as alive: a lock is only ever recovered when its process is proven gone.
 */
export const processPidProbe: PidProbe = (pid) => {
  try {
    process.kill(pid, 0);
    return 'alive';
  } catch (error) {
    return codeOf(error) === 'ESRCH' ? 'gone' : 'alive';
  }
};

/**
 * `none` without a lock file; `unreadable` for a lock that cannot be read, is not JSON, has a `schemaVersion` other
 * than 1 or fails `urn:krate-demo:run-lock:v1`; else `live` or `stale` by the probe. A pid reused by an unrelated
 * process probes alive, so its lock is `live` (DS10).
 */
export async function readLockState(projectDir: string, fs: EngineFs = nodeEngineFs,
  probe: PidProbe = processPidProbe): Promise<LockState> {
  const p = lockPathOf(projectDir);
  let text: string;
  try {
    text = decode(await fs.readFile(p));
  } catch (error) {
    if (codeOf(error) === 'ENOENT') return { kind: 'none' };
    return { kind: 'unreadable', path: p, message: `run.lock: ${messageOf(error)}` };
  }
  let lock: RunLock;
  try {
    lock = readVersioned(text, 'run.lock', lockProblem) as unknown as RunLock;
  } catch (error) {
    return { kind: 'unreadable', path: p, message: messageOf(error) };
  }
  return probe(lock.pid) === 'alive' ? { kind: 'live', lock, path: p } : { kind: 'stale', lock, path: p };
}

/**
 * The refusal line (plan section 3.3): the lock path, the run, the pid and the exact command that removes the lock once
 * the user has checked that no `krate-demo run` with that pid is running (`del` works in cmd and in PowerShell).
 */
export function lockHeldLine(command: 'run' | 'validate' | 'metadata' | 'import-voice' | 'preview' | 'export',
  s: Extract<LockState, { kind: 'live' | 'unreadable' }>): string {
  const head = `krate-demo ${command}: precondition_failed: lock_held: ${s.path}`;
  if (s.kind === 'unreadable') {
    return `${head} cannot be read (${s.message}). If no krate-demo run is running, delete the lock: del "${s.path}"`;
  }
  const pid = String(s.lock.pid);
  return `${head} is held by run ${s.lock.runId}, pid ${pid}, started ${s.lock.startedAt}. If no krate-demo run with ` +
    `pid ${pid} is running, delete the lock: del "${s.path}"`;
}

/** `open(path, 'wx')`. The lock is validated first; one failing its schema is `EngineError('invariant')`. */
export async function takeLock(projectDir: string, lock: RunLock, fs: EngineFs): Promise<'taken' | 'exists'> {
  requireNoProblem('run.lock', lockProblem(lock));
  const p = lockPathOf(projectDir);
  await fs.mkdir(path.dirname(p));
  try {
    await fs.writeFile(p, `${JSON.stringify(lock, null, 2)}\n`, { flag: 'wx' });
    return 'taken';
  } catch (error) {
    if (codeOf(error) === 'EEXIST') return 'exists';
    throw error;
  }
}

/** Removes only its own lock: a missing lock, an unreadable one or another run's lock is left as it is. */
export async function removeLock(projectDir: string, runId: string, fs: EngineFs): Promise<void> {
  const p = lockPathOf(projectDir);
  let lock: Record<string, unknown>;
  try {
    lock = readVersioned(decode(await fs.readFile(p)), 'run.lock', lockProblem);
  } catch {
    return;
  }
  if (lock.runId === runId) await fs.rm(p);
}

/** The next `seq` of an events file, and whether its last line was torn (no final newline: a crash mid-append). */
async function eventsTail(fs: EngineFs, eventsPath: string): Promise<{ nextSeq: number; torn: boolean }> {
  let text: string;
  try {
    text = decode(await fs.readFile(eventsPath));
  } catch (error) {
    if (codeOf(error) === 'ENOENT') return { nextSeq: 0, torn: false };
    throw error;
  }
  let nextSeq = 0;
  for (const line of text.split('\n')) {
    if (line === '') continue;
    try {
      nextSeq = Math.max(nextSeq, parseRunEvent(line).seq + 1);
    } catch {
      // A torn or foreign line carries no seq to continue from.
    }
  }
  return { nextSeq, torn: text !== '' && !text.endsWith('\n') };
}

/**
 * FR-056: the dead run's record (when it exists and reads) becomes `interrupted` (state and category, `endedAt` now,
 * every `running` segment and attempt `interrupted`), rewritten atomically; a `run_ended` with `state: 'interrupted'`
 * is appended to its `run-events.jsonl`; then the stale lock is removed. A missing or unreadable record is not an
 * error: the lock is removed and the `recovered_lock_without_record` warning is returned for the new run's
 * `warnings` (plan section 3.3), else null.
 */
export async function recoverStale(projectDir: string, s: Extract<LockState, { kind: 'stale' }>, fs: EngineFs,
  clock: Clock): Promise<Warning | null> {
  const now = wallClockOn(clock)();
  const { runId } = s.lock;
  const dir = runDirOf(projectDir, runId);
  const recordPath = path.join(dir, RECORD_FILE);
  let record: RunRecord;
  try {
    record = readRunRecord(decode(await fs.readFile(recordPath)));
  } catch (error) {
    await removeLock(projectDir, runId, fs);
    const why = codeOf(error) === 'ENOENT' ? `${recordPath} does not exist` : messageOf(error);
    return { name: 'recovered_lock_without_record', segmentId: null,
      message: `the stale lock of run ${runId} (pid ${String(s.lock.pid)}) was recovered without its run record: ${why}` };
  }
  const draft = structuredClone(record) as RunRecordDraft;
  draft.state = 'interrupted';
  draft.category = 'interrupted';
  draft.reason = null;
  draft.endedAt = now;
  for (const segment of draft.segments) {
    if (segment.outcome === 'running') segment.outcome = 'interrupted';
    for (const attempt of segment.attempts) {
      if (attempt.outcome === 'running') attempt.outcome = 'interrupted';
    }
  }
  requireNoProblem(RECORD_FILE, recordProblem(draft));
  await writeFileAtomic(fs, recordPath, `${JSON.stringify(draft, null, 2)}\n`);

  const eventsPath = path.join(dir, EVENTS_FILE);
  const { nextSeq, torn } = await eventsTail(fs, eventsPath);
  const ended = { schemaVersion: 1, seq: nextSeq, type: 'run_ended', at: now, runId, state: 'interrupted',
    exitCode: null, category: 'interrupted', reason: null };
  requireNoProblem(EVENTS_FILE, eventProblem(ended));
  await fs.appendFile(eventsPath, `${torn ? '\n' : ''}${JSON.stringify(ended)}\n`);

  await removeLock(projectDir, runId, fs);
  return null;
}

/** `<yyyymmddThhmmssZ>-<4 hex>` (PD6), the time in UTC. */
export function newRunId(now: Date): string {
  const iso = now.toISOString();  // yyyy-mm-ddThh:mm:ss.sssZ
  const stamp = `${iso.slice(0, 4)}${iso.slice(5, 7)}${iso.slice(8, 10)}T${iso.slice(11, 13)}${iso.slice(14, 16)}` +
    `${iso.slice(17, 19)}Z`;
  return `${stamp}-${randomBytes(2).toString('hex')}`;
}

/** `<runId>-<segIndex>-<attempt>` (PD6). */
export function attemptIdOf(runId: string, segIndex: number, attempt: number): string {
  return `${runId}-${String(segIndex)}-${String(attempt)}`;
}

// ---- The run record (plan section 4.4) ------------------------------------------------------------------------------

type RunState = 'running' | 'paused' | 'completed' | 'failed' | 'aborted' | 'interrupted';
type RunExitCode = 0 | 1 | 4 | 5 | 6;
type SegmentRecordOutcome = 'pending' | 'running' | 'completed' | 'failed' | 'not_run' | 'kept' | 'aborted'
  | 'interrupted';
type AttemptRecordOutcome = 'running' | 'completed' | 'failed' | 'aborted' | 'paused' | 'interrupted';
type ForgottenKind = 'execution-log' | 'screen-recording' | 'plugin-audio' | 'element-areas';

interface AttemptRecord {
  readonly attemptId: string; readonly attempt: number; readonly dir: string; readonly outcome: AttemptRecordOutcome;
  readonly category: RunCategory | null; readonly reason: string | null; readonly countsAsRetry: boolean;
  readonly hostSessionNumber: number; readonly logPath: string | null;
}
interface SegmentRecord {
  readonly id: string; readonly index: number; readonly outcome: SegmentRecordOutcome;
  readonly category: RunCategory | null; readonly reason: string | null; readonly attempts: readonly AttemptRecord[];
}
interface HostSessionEntry {
  readonly number: number; readonly recordDir: string; readonly endedAt: string | null;
  readonly record: HostSessionRecord | null;
  /** FR-042 at the end of the run, for a session still live then; absent for one that ended during the run. */
  readonly cleanup?: CleanupRecord;
}
interface ForgottenEntry { readonly kind: ForgottenKind; readonly key: string }

export interface RunRecord {
  readonly schemaVersion: 1;
  readonly runId: string; readonly pid: number; readonly mode: RunMode; readonly segmentIds: readonly string[];
  readonly commandLine: readonly string[];
  readonly state: RunState; readonly category: RunCategory | null; readonly reason: string | null;
  readonly startedAt: string; readonly endedAt: string | null;
  readonly demoSha256: string; readonly runConfigurationSha256: string;
  readonly segments: readonly SegmentRecord[];
  readonly hostSessions: readonly HostSessionEntry[];
  readonly forgotten: readonly ForgottenEntry[];
  readonly findings: readonly LoggedFinding[];
  readonly warnings: readonly Warning[];
  readonly exitCode: RunExitCode | null;
}

/** A deep mutable copy of `RunRecord`, the form `RunJournal.update` hands to its change. */
export type RunRecordDraft = Mutable<RunRecord>;
type Mutable<T> = T extends readonly (infer E)[]
  ? Mutable<E>[]
  : T extends object
    ? { -readonly [K in keyof T]: Mutable<T[K]> }
    : T;

// ---- The run events (plan section 4.3) ------------------------------------------------------------------------------

interface EventBase<T extends string> {
  readonly schemaVersion: 1; readonly seq: number; readonly type: T; readonly at: string; readonly runId: string;
}

export type RunEvent =
  | (EventBase<'run_started'> & { readonly mode: RunMode; readonly segmentIds: readonly string[]; readonly dryRun: false;
      readonly pid: number })
  | (EventBase<'gate_passed'> & { readonly demoSha256: string; readonly runConfigurationSha256: string;
      readonly forgotten: readonly ForgottenEntry[] })
  | (EventBase<'host_started'> & { readonly hostSessionNumber: number; readonly recordDir: string })
  | (EventBase<'run_ended'> & { readonly state: RunState; readonly exitCode: RunExitCode | null;
      readonly category: RunCategory | null; readonly reason: string | null })
  | (EventBase<'segment_started'> & { readonly segmentId: string; readonly segmentIndex: number;
      readonly attemptId: string; readonly attempt: number })
  | (EventBase<'entry_applied'> & { readonly segmentId: string; readonly attemptId: string;
      readonly entryStateSha256: string; readonly baselineSha256: string })
  | (EventBase<'segment_ended'> & { readonly segmentId: string; readonly attemptId: string;
      readonly outcome: 'completed' | 'failed' | 'aborted' | 'paused'; readonly category: RunCategory | null;
      readonly reason: string | null })
  | (EventBase<'take_started'> & { readonly attemptId: string; readonly takeId: string;
      readonly contentStartSample: number; readonly sampleRate: number; readonly blockSize: number })
  | (EventBase<'take_finished'> & { readonly attemptId: string; readonly outcome: 'completed' | 'failed';
      readonly category: FailureCategory | null })
  | (EventBase<'action_started'> & { readonly attemptId: string; readonly path: string; readonly sample: number })
  | (EventBase<'action_ended'> & { readonly attemptId: string; readonly path: string;
      readonly status: 'ok' | 'failed' | 'not_run'; readonly sample: number })
  | (EventBase<'retry_scheduled'> & { readonly segmentId: string; readonly nextAttempt: number;
      readonly category: RunCategory; readonly reason: string | null })
  | (EventBase<'paused'> & { readonly segmentId: string | null; readonly attemptId: string | null })
  | (EventBase<'continued'> & { readonly segmentId: string | null; readonly nextAttemptId: string | null });

/** A `RunEvent` without the members the journal supplies (`schemaVersion`, `seq`, `at`, `runId`). */
export type RunEventInput = OmitEach<RunEvent, 'schemaVersion' | 'seq' | 'at' | 'runId'>;
type OmitEach<T, K extends PropertyKey> = T extends unknown ? Omit<T, K> : never;

/** The engine's listener set and where a listener's throw goes (a `listener_failed` warning). */
export interface Listeners {
  readonly listeners: ReadonlySet<(event: RunEvent) => void>;
  readonly onError: (message: string) => void;
}

/** One per run; owns `run-record.json` and `run-events.jsonl`. */
export class RunJournal {
  /** `execution/runs/<runId>/run-record.json`. */
  readonly recordPath: string;
  readonly #runDir: string;
  readonly #eventsPath: string;
  readonly #runId: string;
  readonly #fs: EngineFs;
  readonly #wallNow: () => string;
  readonly #listeners: Listeners;
  #seq = 0;
  #record: RunRecord | null = null;
  /** The one promise chain every append and rewrite is queued on, so they land in call order. */
  #chain: Promise<void> = Promise.resolve();
  #dirMade = false;
  /** The first append that failed; `flush` rejects with it. */
  #appendFailure: Error | undefined;

  constructor(projectDir: string, runId: string, fs: EngineFs, clock: Clock, listeners: Listeners) {
    this.#runDir = runDirOf(projectDir, runId);
    this.#eventsPath = path.join(this.#runDir, EVENTS_FILE);
    this.#runId = runId;
    this.#fs = fs;
    this.#wallNow = wallClockOn(clock);
    this.#listeners = listeners;
    this.recordPath = path.join(this.#runDir, RECORD_FILE);
  }

  /**
   * Validates, delivers to the listeners in emit order, then queues one appended line. The event takes the next `seq`
   * and the wall time; one failing its schema is `EngineError('invariant')`, takes no `seq` and is neither delivered
   * nor written. Each listener gets its own copy of the line's object; a listener's throw goes to `onError` and the
   * next listener still runs (FR-057).
   */
  emit(event: RunEventInput): void {
    const seq = this.#seq;
    const { type, ...members } = event;
    const full = { schemaVersion: 1, seq, type, at: this.#wallNow(), runId: this.#runId, ...members };
    requireNoProblem(`${EVENTS_FILE} (${type})`, eventProblem(full));
    this.#seq = seq + 1;
    const line = `${JSON.stringify(full)}\n`;
    for (const listener of this.#listeners.listeners) {
      try {
        listener(structuredClone(full) as RunEvent);
      } catch (error) {
        this.#listeners.onError(`a run event listener threw on ${type} (seq ${String(seq)}): ${messageOf(error)}`);
      }
    }
    void this.#enqueue(async () => {
      await this.#ensureRunDir();
      await this.#fs.appendFile(this.#eventsPath, line);
    }).catch((error: unknown) => {
      this.#appendFailure ??= error instanceof Error ? error : new Error(String(error));
    });
  }

  /**
   * An atomic rewrite (temporary file and rename), validated first. The change gets a deep copy of the current record;
   * the first update's copy is a skeleton (this run's id, this process's pid, `startedAt` now, `state: 'running'`, empty
   * lists and nulls) whose remaining members (`mode`, `segmentIds`, `commandLine`, the two hashes) the change must
   * fill. A draft failing the schema is `EngineError('invariant')`; the record and the file stay as they were.
   */
  async update(change: (draft: RunRecordDraft) => void): Promise<void> {
    const draft = structuredClone(this.#record ?? this.#skeleton()) as RunRecordDraft;
    change(draft);
    requireNoProblem(RECORD_FILE, recordProblem(draft));
    const record: RunRecord = draft;
    this.#record = record;
    const text = `${JSON.stringify(record, null, 2)}\n`;
    await this.#enqueue(async () => {
      await this.#ensureRunDir();
      await writeFileAtomic(this.#fs, this.recordPath, text);
    });
  }

  /** Waits for every queued append and rewrite; rejects when an append failed (an update rejects to its own caller). */
  async flush(): Promise<void> {
    await this.#chain;
    if (this.#appendFailure !== undefined) throw this.#appendFailure;
  }

  #enqueue(op: () => Promise<void>): Promise<void> {
    const run = this.#chain.then(op);
    this.#chain = run.then(() => undefined, () => undefined);
    return run;
  }

  async #ensureRunDir(): Promise<void> {
    if (this.#dirMade) return;
    await this.#fs.mkdir(this.#runDir);
    this.#dirMade = true;
  }

  #skeleton(): RunRecord {
    return {
      schemaVersion: 1, runId: this.#runId, pid: process.pid, mode: 'full', segmentIds: [], commandLine: [],
      state: 'running', category: null, reason: null, startedAt: this.#wallNow(), endedAt: null,
      demoSha256: '', runConfigurationSha256: '', segments: [], hostSessions: [], forgotten: [], findings: [],
      warnings: [], exitCode: null,
    };
  }
}

/** The version first, then the schema (FR-069). */
export function readRunRecord(text: string): RunRecord {
  return readVersioned(text, RECORD_FILE, recordProblem) as unknown as RunRecord;
}

/** The version first, then the schema (FR-069). */
export function parseRunEvent(line: string): RunEvent {
  return readVersioned(line, EVENTS_FILE, eventProblem) as unknown as RunEvent;
}
