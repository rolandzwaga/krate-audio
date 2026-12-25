// The protocol client (specs/krate-demo-phase5/plan.md section 3.21 `client.ts`; FR-082, FR-086, FR-091, FR-112, DS11,
// PD14): line framing over the child's stdout, requests with a pending map keyed by `id`, every incoming line through
// `validateIncoming`, the protocol major check on `host.ready` and on every message, the heartbeat watchdog's three DS11
// rules on the injected clock, every sent and received line to `<workDir>/protocol.jsonl`, the child's stderr to
// `<workDir>/host-stderr.txt` (T077).

import * as fs from 'node:fs';
import * as path from 'node:path';

import type { Clock } from './clock.ts';
import { HostAdapterError } from './errors.ts';
import type { HostErrorName, RefusedAnswer } from './errors.ts';
import type { HostProcessLike } from './launcher.ts';
import { PROTOCOL_MAJOR } from './protocol.ts';
import type { HostMethod, WireError, WireParams, WireRequest, WireResults } from './protocol.ts';
import { validateIncoming } from './schemas.ts';
import type { HostEvent, HostTimeouts } from './types.ts';

export interface HostClientOptions {
  readonly process: HostProcessLike;
  readonly clock: Clock;
  readonly timeouts: HostTimeouts;
  readonly workDir: string;
}

/**
 * How the host ended, as the client saw it. `hung` (a DS11 rule), `version_mismatch` (FR-082 or a schema failure,
 * PD14) and `killed` (`kill(reason)`) are the client's own kills, each with its `endReason`; `exited` is any exit or
 * stdout close the client did not cause. The adapter decides the session outcome from it (FR-091).
 */
export interface HostClientEnd {
  readonly cause: 'exited' | 'hung' | 'version_mismatch' | 'killed';
  readonly endReason: string | null;
  readonly code: number | null;
  readonly signal: NodeJS.Signals | null;
  readonly readySeen: boolean;
}

/** The adapter's protocol log in the work directory: one `{"dir": "in"|"out", "line": <string>}` record per line. */
export const PROTOCOL_LOG_NAME = 'protocol.jsonl';
/** The host's stderr, captured byte for byte (its one-line refusal before exit, FR-083). */
export const HOST_STDERR_NAME = 'host-stderr.txt';

/** PD18's adapter defaults: 2000 ms per request, heartbeat gap and UI-pump gap; 30 s for the long methods; FR-106's 500 ms. */
export const DEFAULT_HOST_TIMEOUTS: HostTimeouts = {
  defaultMs: 2000,
  longMs: 30_000,
  heartbeatGapMs: 2000,
  uiPumpGapMs: 2000,
  abortPanicMs: 500,
};

/** PD18's methods with the long timeout (`process.stop` and `host.shutdown` run tail blocks, up to 10 s, FR-027). */
export const LONG_TIMEOUT_METHODS: ReadonlySet<HostMethod> = new Set<HostMethod>([
  'plugin.load', 'state.apply', 'state.reset', 'preset.load', 'editor.open', 'editor.close', 'process.stop',
  'host.shutdown',
]);

/**
 * A request's own timeout (FR-112, PD18): DS11 rule 3 kills the host when a request waits longer. A
 * `presentation.waitForOperation` may take its `timeoutMs` before the host answers, so that comes on top of the default
 * (specs/krate-demo-phase12/spec.md FR-015).
 */
export function requestTimeoutMs(method: HostMethod, timeouts: HostTimeouts, params?: WireParams[HostMethod]): number {
  if (method === 'presentation.waitForOperation' && params !== undefined && 'timeoutMs' in params) {
    return params.timeoutMs + timeouts.defaultMs;
  }
  return LONG_TIMEOUT_METHODS.has(method) ? timeouts.longMs : timeouts.defaultMs;
}

type Cause = HostClientEnd['cause'];
type ReadyParams = Extract<HostEvent, { method: 'host.ready' }>['params'];
type HeartbeatParams = Extract<HostEvent, { method: 'host.heartbeat' }>['params'];

/** FR-091: the error every pending call is rejected with, by how the host ended. */
const END_ERROR: Readonly<Record<Cause, HostErrorName>> = {
  exited: 'host_crashed',
  hung: 'host_hung',
  version_mismatch: 'host_protocol_violation',
  killed: 'host_aborted',
};

interface PendingCall {
  readonly method: HostMethod;
  readonly timer: unknown;
  resolve(result: unknown): void;
  reject(error: HostAdapterError): void;
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function endError(cause: Cause, endReason: string | null, refusedAnswer?: RefusedAnswer): HostAdapterError {
  const message = endReason ?? 'the host exited or closed its stdout without being asked to';
  return new HostAdapterError(END_ERROR[cause], message, {
    cause, endReason, ...(refusedAnswer === undefined ? {} : { refusedAnswer }),
  });
}

/**
 * A host error reply as a typed error (FR-084, FR-106): `data.name` is one of FR-084's names, which the schema has
 * already checked against the code. The JSON-RPC reserved codes (parse, request, method, params, internal) carry no
 * name: the host refused a line of this client's, so they map to `host_protocol_violation` without ending the session.
 */
function hostError(error: WireError): HostAdapterError {
  const name = error.data?.name as HostErrorName | undefined;
  return new HostAdapterError(name ?? 'host_protocol_violation', error.message, { code: error.code, ...error.data });
}

export class HostClient {
  readonly protocolLogPath: string;
  readonly stderrPath: string;

  readonly #process: HostProcessLike;
  readonly #clock: Clock;
  readonly #timeouts: HostTimeouts;
  readonly #pending = new Map<number, PendingCall>();
  readonly #listeners = new Set<(event: HostEvent) => void>();
  readonly #ready: Promise<ReadyParams>;
  readonly #resolveReady: (params: ReadyParams) => void;
  readonly #rejectReady: (error: HostAdapterError) => void;
  readonly #ended: Promise<HostClientEnd>;
  readonly #resolveEnded: (end: HostClientEnd) => void;

  #protocolFd: number | undefined;
  #stderrFd: number | undefined;
  #nextId = 1;
  #partial: string[] = [];
  #readySeen = false;
  #cause: Cause | undefined;
  #endReason: string | null = null;
  #endError: HostAdapterError | undefined;
  #exit: { readonly code: number | null; readonly signal: NodeJS.Signals | null } | undefined;
  #stdoutDone = false;
  #stderrDone = false;
  #finished = false;
  /** True while DS11 applies: until the host exits, closes its stdout or the client ends it. */
  #watching = true;
  #heartbeatTimer: unknown;
  #guardTimer: unknown;
  #lastPumpNs: string | undefined;
  #pumpProgressAt: number;

  constructor(options: HostClientOptions) {
    this.#process = options.process;
    this.#clock = options.clock;
    this.#timeouts = options.timeouts;

    fs.mkdirSync(options.workDir, { recursive: true });
    this.protocolLogPath = path.join(options.workDir, PROTOCOL_LOG_NAME);
    this.stderrPath = path.join(options.workDir, HOST_STDERR_NAME);
    this.#protocolFd = fs.openSync(this.protocolLogPath, 'w');
    this.#stderrFd = fs.openSync(this.stderrPath, 'w');

    const ready = Promise.withResolvers<ReadyParams>();
    this.#ready = ready.promise;
    this.#resolveReady = ready.resolve;
    this.#rejectReady = ready.reject;
    void this.#ready.catch(() => undefined); // the rejection reaches whoever awaits ready(); nobody may
    const ended = Promise.withResolvers<HostClientEnd>();
    this.#ended = ended.promise;
    this.#resolveEnded = ended.resolve;

    // DS11 rules 1 and 2 count from the spawn: the host's first heartbeat follows its host.ready.
    this.#pumpProgressAt = this.#clock.now();
    this.#armHeartbeatRule();

    const { stdin, stdout, stderr } = this.#process;
    stdin.on('error', () => undefined); // a write after the child died (EPIPE): its end arrives as 'exit'
    stdout.setEncoding('utf8');
    stdout.on('data', (chunk: string) => {
      this.#onStdout(chunk);
    });
    for (const event of ['end', 'close', 'error'] as const) {
      stdout.on(event, () => {
        this.#onStdoutDone();
      });
      stderr.on(event, () => {
        this.#stderrDone = true;
        this.#maybeFinish();
      });
    }
    stderr.on('data', (chunk: Buffer) => {
      if (this.#stderrFd !== undefined) fs.writeSync(this.#stderrFd, chunk);
    });
    this.#process.once('exit', (code, signal) => {
      this.#onExit(code, signal);
    });
  }

  /** Resolves on a `host.ready` whose `protocol` is 1; rejects when the host ends first. */
  ready(): Promise<Extract<HostEvent, { method: 'host.ready' }>['params']> {
    return this.#ready;
  }

  request<M extends HostMethod>(method: M, params: WireParams[M], timeoutMs: number): Promise<WireResults[M]> {
    if (!this.isAlive()) return Promise.reject(this.#endError ?? endError('exited', null));
    const id = this.#nextId++;
    const request: WireRequest<M> = { jsonrpc: '2.0', protocol: PROTOCOL_MAJOR, id, method, params };
    const line = JSON.stringify(request);
    const { promise, resolve, reject } = Promise.withResolvers<WireResults[M]>();
    // DS11 rule 3: a request that waits longer than its own timeout is a hang (FR-112); the host never times out.
    const timer = this.#clock.setTimeout(() => {
      this.#terminate(
        'hung',
        `request_timeout: ${method} id ${String(id)} unanswered after ${String(timeoutMs)} ms (DS11 rule 3)`,
      );
    }, timeoutMs);
    this.#pending.set(id, {
      method,
      timer,
      resolve: (result) => {
        resolve(result as WireResults[M]);
      },
      reject,
    });
    this.#log('in', line);
    this.#process.stdin.write(`${line}\n`);
    return promise;
  }

  /** Every notification, in arrival order; returns the unsubscribe function. */
  onEvent(listener: (event: HostEvent) => void): () => void {
    this.#listeners.add(listener);
    return () => {
      this.#listeners.delete(listener);
    };
  }

  /** Resolves once, when the host has ended for any cause. */
  ended(): Promise<HostClientEnd> {
    return this.#ended;
  }

  isAlive(): boolean {
    return this.#cause === undefined && this.#exit === undefined && !this.#stdoutDone;
  }

  /** Kills the child at the caller's request: cause `killed`, `endReason` `abort: <reason>`, pending calls rejected `host_aborted`. */
  kill(reason: string): void {
    this.#terminate('killed', `abort: ${reason}`);
  }

  /** Ends the child's stdin (FR-087: the host then shuts down by itself). */
  closeStdin(): void {
    this.#process.stdin.end();
  }

  // ---- Framing and dispatch -----------------------------------------------------------------------------------------

  /** `\n`-terminated UTF-8 lines, a trailing `\r` dropped (plan section 3.4); a line may span many chunks. */
  #onStdout(chunk: string): void {
    let start = 0;
    for (let nl = chunk.indexOf('\n'); nl >= 0; nl = chunk.indexOf('\n', start)) {
      this.#partial.push(chunk.slice(start, nl));
      start = nl + 1;
      const line = this.#partial.join('');
      this.#partial = [];
      this.#onLine(line.endsWith('\r') ? line.slice(0, -1) : line);
    }
    if (start < chunk.length) this.#partial.push(chunk.slice(start));
  }

  #onLine(line: string): void {
    this.#log('out', line);
    if (this.#cause !== undefined) return; // the client already ended the host: later lines are only logged
    let message: unknown;
    try {
      message = JSON.parse(line);
    } catch {
      this.#violation('', 'is not a JSON message');
      return;
    }
    // FR-082 before the schemas, which fix `protocol` to 1: another major is a version mismatch, not a violation.
    if (isRecord(message) && typeof message.protocol === 'number' && message.protocol !== PROTOCOL_MAJOR) {
      this.#terminate('version_mismatch', `protocol_major: expected ${String(PROTOCOL_MAJOR)}, got ${String(message.protocol)}`);
      return;
    }
    if (!this.#readySeen && !(isRecord(message) && message.method === 'host.ready')) {
      this.#violation('/method', 'must be host.ready on the first line (FR-081)');
      return;
    }
    const id = isRecord(message) && !('method' in message) && typeof message.id === 'number' ? message.id : undefined;
    const pending = id === undefined ? undefined : this.#pending.get(id);
    const check = validateIncoming(message, pending?.method);
    if (!check.ok) {
      const refusedAnswer = pending !== undefined && isRecord(message) && 'result' in message
        ? { method: pending.method, result: message.result }
        : undefined;
      this.#violation(check.path, check.message, refusedAnswer);
      return;
    }
    const valid = message as Record<string, unknown>; // the schema accepted an object
    if (typeof valid.method === 'string') {
      this.#onNotification({ method: valid.method, params: valid.params } as HostEvent);
    } else if (id !== undefined && pending !== undefined) {
      // A reply whose id is pending; an error reply with no pending id (id null: the host could not read a line) is
      // only logged.
      this.#pending.delete(id);
      this.#clock.clearTimeout(pending.timer);
      if (isRecord(valid.error)) pending.reject(hostError(valid.error as unknown as WireError));
      else pending.resolve(valid.result);
    }
  }

  #onNotification(event: HostEvent): void {
    if (event.method === 'host.ready') {
      if (this.#readySeen) return;
      this.#readySeen = true;
      this.#resolveReady(event.params);
    } else if (event.method === 'host.heartbeat') {
      this.#onHeartbeat(event.params);
      if (this.#cause !== undefined) return;
    }
    for (const listener of [...this.#listeners]) listener(event);
  }

  // ---- DS11 ---------------------------------------------------------------------------------------------------------

  /** Rule 1: no heartbeat for `heartbeatGapMs`. Re-armed by every heartbeat. */
  #armHeartbeatRule(): void {
    this.#clock.clearTimeout(this.#heartbeatTimer);
    const gapMs = this.#timeouts.heartbeatGapMs;
    this.#heartbeatTimer = this.#clock.setTimeout(() => {
      this.#terminate('hung', `heartbeat_gap: no host.heartbeat for ${String(gapMs)} ms (DS11 rule 1)`);
    }, gapMs);
  }

  /**
   * Rule 2: the UI-pump time has not advanced for `uiPumpGapMs` while `uiBusyWith` is null. A heartbeat naming a
   * request suspends the rule and counts as progress, so the gap after a long UI method starts when it ends; that
   * request's own timeout (rule 3) covers it meanwhile.
   */
  #onHeartbeat(params: HeartbeatParams): void {
    if (!this.#watching) return;
    this.#armHeartbeatRule();
    const now = this.#clock.now();
    if (params.uiBusyWith !== null || params.uiPumpNs !== this.#lastPumpNs) this.#pumpProgressAt = now;
    this.#lastPumpNs = params.uiPumpNs;
    const stalledMs = now - this.#pumpProgressAt;
    if (params.uiBusyWith === null && stalledMs >= this.#timeouts.uiPumpGapMs) {
      this.#terminate(
        'hung',
        `ui_pump_stalled: the UI pump did not advance for ${String(Math.round(stalledMs))} ms with uiBusyWith null (DS11 rule 2)`,
      );
    }
  }

  /** DS11 ends when no answer can come any more: every rule timer stops. */
  #stopWatching(): void {
    this.#watching = false;
    this.#clock.clearTimeout(this.#heartbeatTimer);
    this.#heartbeatTimer = undefined;
    for (const call of this.#pending.values()) this.#clock.clearTimeout(call.timer);
  }

  // ---- Ending -------------------------------------------------------------------------------------------------------

  /** PD14: a message that fails its schema is a contract failure of FR-082's kind. */
  #violation(instancePath: string, message: string, refusedAnswer?: RefusedAnswer): void {
    this.#terminate(
      'version_mismatch', `protocol_violation: ${[instancePath, message].filter((s) => s !== '').join(' ')}`, refusedAnswer,
    );
  }

  /** The client's own end of the host: the first cause wins, pending calls are rejected at once, then the kill. */
  #terminate(cause: Exclude<Cause, 'exited'>, endReason: string, refusedAnswer?: RefusedAnswer): void {
    if (this.#cause !== undefined || this.#finished) return;
    this.#cause = cause;
    this.#endReason = endReason;
    this.#endError = endError(cause, endReason, refusedAnswer);
    this.#stopWatching();
    this.#rejectAll(this.#endError);
    if (this.#exit === undefined) this.#process.kill();
  }

  #rejectAll(error: HostAdapterError): void {
    const calls = [...this.#pending.values()];
    this.#pending.clear();
    for (const call of calls) {
      this.#clock.clearTimeout(call.timer);
      call.reject(error);
    }
    if (!this.#readySeen) this.#rejectReady(error);
  }

  /**
   * Stdout closed. A host that keeps running without it can answer nothing (FR-091 "stdout closing"): it is killed
   * after `heartbeatGapMs` unless it exits first; the end stays `exited`, the client did not cause it.
   */
  #onStdoutDone(): void {
    if (this.#stdoutDone) return;
    this.#stdoutDone = true;
    if (this.#partial.length > 0) {
      this.#log('out', this.#partial.join('')); // bytes after the last newline: logged, never parsed
      this.#partial = [];
    }
    this.#stopWatching();
    if (this.#exit === undefined && this.#guardTimer === undefined) {
      this.#guardTimer = this.#clock.setTimeout(() => {
        this.#guardTimer = undefined;
        this.#process.kill();
      }, this.#timeouts.heartbeatGapMs);
    }
    this.#maybeFinish();
  }

  /**
   * The child exited. Lines it wrote before exiting may still arrive (a reply, `host.exiting`), so the end is decided
   * when stdout and stderr have closed too; a pipe that never closes is given up after `heartbeatGapMs`.
   */
  #onExit(code: number | null, signal: NodeJS.Signals | null): void {
    this.#exit = { code, signal };
    this.#stopWatching();
    this.#clock.clearTimeout(this.#guardTimer);
    this.#guardTimer = this.#clock.setTimeout(() => {
      this.#guardTimer = undefined;
      this.#stdoutDone = true;
      this.#stderrDone = true;
      this.#maybeFinish();
    }, this.#timeouts.heartbeatGapMs);
    this.#maybeFinish();
  }

  #maybeFinish(): void {
    if (this.#finished || this.#exit === undefined || !this.#stdoutDone || !this.#stderrDone) return;
    this.#finished = true;
    this.#clock.clearTimeout(this.#guardTimer);
    this.#guardTimer = undefined;
    if (this.#cause === undefined) {
      this.#cause = 'exited';
      this.#endError = endError('exited', null);
      this.#rejectAll(this.#endError);
    }
    for (const fd of [this.#protocolFd, this.#stderrFd]) if (fd !== undefined) fs.closeSync(fd);
    this.#protocolFd = undefined;
    this.#stderrFd = undefined;
    this.#resolveEnded({
      cause: this.#cause,
      endReason: this.#endReason,
      code: this.#exit.code,
      signal: this.#exit.signal,
      readySeen: this.#readySeen,
    });
  }

  /** `dir` is the host's view, as in its own message logs: `in` = sent to the host, `out` = received from it. */
  #log(dir: 'in' | 'out', line: string): void {
    if (this.#protocolFd !== undefined) fs.writeSync(this.#protocolFd, `${JSON.stringify({ dir, line })}\n`);
  }
}
