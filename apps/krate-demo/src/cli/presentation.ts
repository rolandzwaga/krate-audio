// `krate-demo presentation <operation>` (specs/krate-demo-phase12/plan.md section 3.14, PD15; FR-054 to FR-057, FR-070): one
// operation of the plugin's Presentation API, for tests and exploration. It writes no project artifact: the host session's
// files go to a temporary directory. Signatures frozen by tasks.md T003.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';

import { lockHeldLine, readLockState } from '../engine/jobs.ts';
import { readRunConfiguration } from '../engine/run-configuration.ts';
import type { RunConfigurationFile } from '../engine/run-configuration.ts';
import { systemClock } from '../host/clock.ts';
import type { Clock } from '../host/clock.ts';
import { HostAdapterError, openHostSession } from '../host/index.ts';
import type { HostPresentationApi, PluginAnswer } from '../host/index.ts';
import type { HostLauncher } from '../host/launcher.ts';
import type { ContractError, OperationRecord, PresentationOperationKind, StartedOperation } from '../host/presentation-types.ts';
import type { HostSessionOptions } from '../host/types.ts';
import { readSnapshot } from '../metadata/snapshot.ts';
import { createHostPresentationAdapter } from '../presentation/index.ts';
import type { PresentationAdapter } from '../presentation/index.ts';
import { canonicalJson } from '../project/canonical.ts';
import { openProject } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import type { BeforeStep, ParsedPresentationCommand } from './presentation-args.ts';
import { processSignals } from './run-command.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, UsageError } from './usage.ts';
import { failureLine, requireCurrentInputs } from './validation-inputs.ts';

export interface PresentationDeps {
  readonly launcher?: HostLauncher;
  readonly clock?: Clock;
}

/** The one JSON document on stdout. */
export interface PresentationOutput {
  readonly schemaVersion: 1;
  readonly operation: string;
  readonly before: readonly { readonly step: string; readonly answer: unknown; readonly record?: OperationRecord }[];
  /**
   * The first answer: a contract document, or `{ supported: false, reason }`. `{ error }` is a request the plugin refused
   * as a whole; null says that the operation was not run, because a `--before` step failed.
   */
  readonly answer: unknown;
  readonly record?: OperationRecord;
  readonly timedOut?: true;
}

const EDITOR_TITLE = 'Krate Demo';

function errorText({ code, reason, message }: ContractError): string {
  return `${code}${reason === undefined ? '' : ` (${reason})`}: ${message}`;
}

/** Whether the command opens the editor. A wait alone needs none: without a `--before` step nothing of it is running. */
function needsEditor({ operation, before }: ParsedPresentationCommand): boolean {
  return before.length > 0 || !(operation === 'get_presentation_schema' || operation === 'get_presentation_capabilities'
    || operation === 'wait_for_presentation_operation');
}

/** The user's stop: once raised, every guarded wait rejects at once. */
class Interrupt {
  #raised = false;
  readonly #stop = Promise.withResolvers<never>();

  constructor() {
    this.#stop.promise.catch(() => undefined); // nothing may be waiting when the signal comes
  }

  readonly raise = (): void => {
    this.#raised = true;
    this.#stop.reject(new Error('interrupted'));
  };

  isRaised(): boolean {
    return this.#raised;
  }

  guard<T>(work: Promise<T>): Promise<T> {
    return Promise.race([this.#stop.promise, work]);
  }
}

// ---- The operations ------------------------------------------------------------------------------------------------------

/** What one request came to. `problem` says why the command exits 1; without it the request was done. */
interface Ran {
  readonly answer: unknown;
  readonly record?: OperationRecord;
  readonly timedOut?: true;
  readonly operationId?: number;
  readonly problem?: string;
}

type ChangeRequest = BeforeStep | Extract<ParsedPresentationCommand, { readonly operation: PresentationOperationKind }>;

const RESET: BeforeStep = { step: 'reset_presentation_state', operation: 'reset_presentation_state' };

function sendChange(api: HostPresentationApi, request: ChangeRequest): Promise<PluginAnswer<StartedOperation>> {
  switch (request.operation) {
    case 'perform_presentation_action': {
      const { elementId, action } = request;
      const args = {
        ...('style' in request ? { style: request.style } : {}),
        ...('durationMs' in request ? { durationMs: request.durationMs } : {}),
      };
      return api.performAction({ elementId, action, ...(Object.keys(args).length === 0 ? {} : { arguments: args }) });
    }
    case 'set_presentation_state':
      return api.setState({ changes: request.changes });
    case 'clear_all_highlights':
      return api.clearAllHighlights();
    case 'reset_presentation_state':
      return api.resetState();
  }
}

function queried(answer: PluginAnswer<object>): Ran {
  return answer.ok ? { answer: answer.value } : { answer: { error: answer.error }, problem: errorText(answer.error) };
}

/** One open session's requests. `--timeout-ms` bounds only this command's waiting; no request carries it. */
class Requests {
  /** Something was changed and not reset since. */
  changed = false;
  readonly #api: HostPresentationApi;
  readonly #timeoutMs: number;
  readonly #interrupt: Interrupt;

  constructor(api: HostPresentationApi, timeoutMs: number, interrupt: Interrupt) {
    this.#api = api;
    this.#timeoutMs = timeoutMs;
    this.#interrupt = interrupt;
  }

  async wait(operationId: number): Promise<Ran> {
    const waited = await this.#interrupt.guard(this.#api.waitForOperation(operationId, this.#timeoutMs));
    if (waited.outcome === 'refused') return queried({ ok: false, error: waited.error });
    const { outcome, record } = waited;
    if (outcome === 'timed_out') {
      return { answer: record, record, timedOut: true,
        problem: `operation ${String(operationId)} did not end within ${String(this.#timeoutMs)} ms (${record.status})` };
    }
    if (record.status === 'completed') return { answer: record, record };
    const why = record.error === undefined ? '' : `: ${errorText(record.error)}`;
    return { answer: record, record, problem: `operation ${String(operationId)} ${record.status}${why}` };
  }

  /** Sends a request that starts an operation; with `waits`, waits for its end. */
  async change(request: ChangeRequest, waits = true): Promise<Ran> {
    this.changed = true;
    const answer = await this.#interrupt.guard(sendChange(this.#api, request));
    if (!answer.ok) return queried(answer);
    const { operationId } = answer.value;
    if (!waits) return { answer: answer.value, operationId };
    const ran: Ran = { ...await this.wait(operationId), answer: answer.value, operationId };
    if (request.operation === 'reset_presentation_state' && ran.problem === undefined) this.changed = false;
    return ran;
  }

  async query(answer: Promise<PluginAnswer<object>>): Promise<Ran> {
    return queried(await this.#interrupt.guard(answer));
  }
}

interface Session {
  readonly adapter: PresentationAdapter;
  readonly clock: Clock;
  readonly interrupt: Interrupt;
  readonly say: (text: string) => void;
}

async function hold(ms: number, { clock, interrupt }: Session): Promise<void> {
  let timer: unknown;
  try {
    await interrupt.guard(new Promise<void>((resolve) => {
      timer = clock.setTimeout(resolve, ms);
    }));
  } finally {
    clock.clearTimeout(timer);
  }
}

/** Plan section 3.14 step 5 without the start and the end of the host. A host failure is a rejection. */
async function perform(command: ParsedPresentationCommand, session: Session):
  Promise<{ readonly output: PresentationOutput; readonly problem?: string }> {
  const { adapter, interrupt } = session;
  const { api } = adapter;
  const { operation } = command;
  const before: PresentationOutput['before'][number][] = [];
  const outputOf = ({ answer, record, timedOut }: Ran): PresentationOutput => ({
    schemaVersion: 1, operation, before, answer,
    ...(record === undefined ? {} : { record }), ...(timedOut === undefined ? {} : { timedOut }),
  });

  // Asked first: without the API no editor has to open.
  const report = await interrupt.guard(api.getCapabilities());
  if (!report.supported) {
    const output = outputOf({ answer: report });
    return operation === 'get_presentation_capabilities' && command.before.length === 0
      ? { output }
      : { output, problem: `the plugin has no Presentation API for this host (${report.reason})` };
  }
  if (needsEditor(command)) await interrupt.guard(adapter.openEditor(EDITOR_TITLE));

  const requests = new Requests(api, command.timeoutMs, interrupt);
  let lastOperationId: number | undefined;
  let failedStep: Ran | undefined;
  for (const [i, step] of command.before.entries()) {
    // wait_for_presentation_operation itself waits for the last step.
    const waits = !(operation === 'wait_for_presentation_operation' && i === command.before.length - 1);
    const ran = await requests.change(step, waits);
    before.push({ step: step.step, answer: ran.answer, ...(ran.record === undefined ? {} : { record: ran.record }) });
    lastOperationId = ran.operationId;
    if (ran.problem !== undefined) {
      failedStep = { answer: null, problem: `--before ${step.step}: ${ran.problem}`,
        ...(ran.timedOut === undefined ? {} : { timedOut: ran.timedOut }) };
      break;
    }
  }

  const run = (): Promise<Ran> => {
    switch (command.operation) {
      case 'get_presentation_capabilities':
        return Promise.resolve({ answer: report.capabilities });
      case 'get_presentation_schema':
        return requests.query(api.getSchema());
      case 'get_presentation_state':
        return requests.query(api.getState(command.elementId === undefined ? undefined : [command.elementId]));
      case 'wait_for_presentation_operation': {
        const operationId = command.operationId ?? lastOperationId;
        if (operationId === undefined) throw new Error('the parser let a wait without an operation through');
        return requests.wait(operationId);
      }
      default:
        return requests.change(command);
    }
  };
  const ran = failedStep ?? await run();
  if (failedStep === undefined && 'holdMs' in command) await hold(command.holdMs, session);

  if (requests.changed) {
    const reset = await requests.change(RESET);
    if (reset.problem !== undefined) session.say(`warning: the presentation state was not reset: ${reset.problem}`);
  }
  return { output: outputOf(ran), ...(ran.problem === undefined ? {} : { problem: ran.problem }) };
}

// ---- The command ---------------------------------------------------------------------------------------------------------

/** The run configuration's seeds, or why an editor may not open without them: the seeds keep it off the network. */
async function readSeeds(projectDir: string):
  Promise<Pick<RunConfigurationFile, 'seeds' | 'zoomSeed'> | { readonly refusal: string }> {
  const read = await readRunConfiguration(projectDir);
  if (!read.ok) {
    const at = read.pointer === undefined || read.pointer === '' ? '' : ` at ${read.pointer}`;
    return { refusal: `${read.path}: ${read.reason}${at}: ${read.message}` };
  }
  const { seeds, zoomSeed } = read.configuration;
  if (seeds === undefined) {
    return { refusal: `${read.path}: no "seeds" member; the editor opens only with one (an empty list: this plugin needs none)` };
  }
  return { seeds, ...(zoomSeed === undefined ? {} : { zoomSeed }) };
}

/** One command's surroundings; `say` prints one stderr line. */
interface Surroundings {
  readonly io: CliIo;
  readonly deps: PresentationDeps;
  readonly interrupt: Interrupt;
  readonly say: (text: string) => void;
}

type SessionSource = Pick<HostSessionOptions, 'hostExe' | 'modulePath' | 'classId' | 'seeds' | 'zoomSeed'>;

/** Steps 4 to 6: the host session with its files under `sessionDir`, the operations, and the printed document. */
async function runSession(command: ParsedPresentationCommand, source: SessionSource, sessionDir: string,
  { io, deps, interrupt, say }: Surroundings): Promise<ExitCode> {
  const clock = deps.clock ?? systemClock;
  const interrupted = (): ExitCode => {
    say('interrupted');
    return 5;
  };
  const hostFailed = (text: string): ExitCode => {
    say(`host_failed: ${text}\nsession directory: ${sessionDir}`);
    return 4;
  };
  try {
    // No parameter and no preset is used, so the maps are empty. An interrupt takes effect once the session is open.
    const host = await openHostSession({
      ...source, parameterMap: { entries: [] }, presetMap: { entries: [] }, recordDir: sessionDir,
      workDir: sessionDir, env: io.env, clock,
      ...(deps.launcher === undefined ? {} : { launcher: deps.launcher }),
    });
    let result;
    let ended;
    try {
      result = await perform(command, { adapter: createHostPresentationAdapter(host, source.zoomSeed), clock, interrupt, say });
    } finally {
      ended = await host.shutdown();
    }
    if (interrupt.isRaised()) return interrupted();
    io.stdout(`${canonicalJson(result.output)}\n`);
    if (result.problem !== undefined) say(`${command.operation}: ${result.problem}`);
    if (ended.outcome !== 'stopped') return hostFailed(`the host did not end as asked (${ended.outcome})`);
    return result.problem === undefined ? 0 : 1;
  } catch (error) {
    if (interrupt.isRaised()) return interrupted();
    if (error instanceof HostAdapterError) return hostFailed(`${error.name_}: ${error.message}`);
    // Refused before a host started: the module path, or a host executable that cannot be read.
    io.stderr(failureLine('presentation', error));
    return 6;
  }
}

async function execute(command: ParsedPresentationCommand, surroundings: Surroundings): Promise<ExitCode> {
  const { io, say } = surroundings;
  const projectDir = path.resolve(io.cwd, command.projectDir);
  let plugin: Pick<SessionSource, 'modulePath' | 'classId'>;
  try {
    const pm = await openProject(projectDir, { env: io.env });
    await requireCurrentInputs(pm);
    const lock = await readLockState(projectDir);
    if (lock.kind === 'live' || lock.kind === 'unreadable') {
      say(lockHeldLine('run', lock).slice('krate-demo run: '.length));
      return 6;
    }
    const snapshot = readSnapshot(path.join(projectDir, ...expectedPath('plugin-metadata', undefined).split('/')));
    plugin = { modulePath: pm.pluginModule, classId: snapshot.plugin.classId };
  } catch (error) {
    io.stderr(failureLine('presentation', error));
    return 6;
  }

  const seeding = needsEditor(command) ? await readSeeds(projectDir) : {};
  if ('refusal' in seeding) {
    say(seeding.refusal);
    return 2;
  }

  const sessionDir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-presentation-'));
  const source = { hostExe: path.resolve(io.cwd, command.host), ...plugin, ...seeding };
  const code = await runSession(command, source, sessionDir, surroundings);
  // A failed host's logs are the evidence, so its directory stays.
  if (code !== 4) fs.rmSync(sessionDir, { recursive: true, force: true, maxRetries: 5 });
  return code;
}

export async function presentationCommand(args: readonly string[], io: CliIo, deps: PresentationDeps = {}): Promise<ExitCode> {
  let command;
  try {
    command = parseCommand('presentation', args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo presentation: ${error.message}\n${error.usage}\n`);
    return 2;
  }
  const interrupt = new Interrupt();
  const signals = io.signals ?? processSignals;
  signals.on('SIGINT', interrupt.raise);
  signals.on('SIGBREAK', interrupt.raise);
  try {
    return await execute(command, { io, deps, interrupt,
      say: (text) => {
        io.stderr(`krate-demo presentation: ${text}\n`);
      } });
  } finally {
    signals.off('SIGINT', interrupt.raise);
    signals.off('SIGBREAK', interrupt.raise);
  }
}
