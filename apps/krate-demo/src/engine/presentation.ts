// The engine's presentation work that calls the host (specs/krate-demo-phase12/plan.md section 3.12; FR-036 to FR-047,
// FR-069): the initial steps of an attempt, one presentation action, and the reset. Only this module and run.ts call
// HostPresentationApi in the engine (tests/unit/source-scan.test.ts). It never imports src/capture. Signatures frozen by
// tasks.md T003; the bodies are T052's, the tracker's T036's.

import type { Clock } from '../host/clock.ts';
import { HostAdapterError } from '../host/errors.ts';
import type { HostPresentationApi, PluginAnswer, WaitAnswer } from '../host/presentation-api.ts';
import type {
  ContractError, OperationRecord, PresentationOperationName, PresentationStateDocument, StartedOperation, StateChange,
} from '../host/presentation-types.ts';
import type { PresentationSchemaIdentity } from '../validator/gate.ts';
import { applyToView, defaultView } from '../validator/presentation-state.ts';
import type { PresentationIndex } from '../validator/presentation-state.ts';
import type { SegmentFailure } from './categories.ts';
import type { CompiledSegment, LiveAction } from './compile.ts';
import { EngineError } from './errors.ts';
import { expectedState, restoreRequests } from './presentation-tracker.ts';

export { expectedState, PresentationTracker, restoreRequests } from './presentation-tracker.ts';

/** What the functions below work with; `index` and `identity` are null for a run validated without a schema. */
export type PresentationIo = {
  readonly api: HostPresentationApi;
  readonly clock: Clock;
  /** The host's processed sample now (`host.stats()`). */
  sampleNow(): Promise<number>;
} & (
  | { readonly index: PresentationIndex; readonly identity: PresentationSchemaIdentity }
  | { readonly index: null; readonly identity: null }
);

export type StepName =
  | 'open_editor' | 'discover_schema' | 'query_state' | 'clear_highlights' | 'close_popups' | 'select_page' | 'set_panels'
  | 'verify';

/** `at`: the wall time it ended, null for a step that did not run. */
export interface StepResult {
  readonly name: StepName;
  readonly at: string | null;
  readonly detail?: string;
  readonly result: 'ok' | 'failed' | 'not_requested' | 'not_supported' | 'not_reached';
}

export interface InitialState {
  /** Steps 2 to 8 in order; the attempt puts its own `open_editor` before them. */
  readonly steps: readonly StepResult[];
  /** The state step 3 found, which the reset restores; null when it was not reached. */
  readonly capturedState: PresentationStateDocument | null;
  /** The state step 8 verified, from which the tracker starts; null when it was not reached. */
  readonly verifiedState: PresentationStateDocument | null;
  /** The failed step's failure; null when no step failed. */
  readonly failure: SegmentFailure | null;
}

/** How an issued action ended. `checkedState`: the state a must-complete action was judged by. */
export type ActionEnd =
  | { readonly kind: 'completed'; readonly completionSample: number; readonly record: OperationRecord;
      readonly checkedState: PresentationStateDocument | null }
  | { readonly kind: 'failed'; readonly failure: SegmentFailure; readonly completionSample: number | null;
      readonly record: OperationRecord | null; readonly checkedState: PresentationStateDocument | null }
  /** The host itself failed: the attempt classifies the error as it does for every other host call. */
  | { readonly kind: 'host_error'; readonly error: unknown };

/** An issued action. The poll loop reads the members between its looks. */
export interface RunningAction {
  readonly action: LiveAction;
  /** Null until the plugin's first answer. */
  readonly operationId: number | null;
  /** Null while it runs. */
  readonly end: ActionEnd | null;
  /** The same end as a promise; it never rejects. */
  readonly ended: Promise<ActionEnd>;
}

export interface ResetResult {
  readonly result: 'ok' | 'failed';
  readonly detail?: string;
  /** The state after the reset and the restore; null when the plugin did not answer it. */
  readonly restoredState: PresentationStateDocument | null;
}

/** How long an initial step and the reset wait for one operation. */
const STEP_WAIT_MS = 5000;
/** The differences one text names. */
const MAX_NAMED = 3;

/** The engine's own reasons, which FORMAT.md lists; they travel under the code `action_execution_failed` (PD11). */
type OwnReason = 'completed_late' | 'issued_late' | 'state_disagrees' | 'transport_failed';

const ownError = (reason: OwnReason, message: string): ContractError =>
  ({ code: 'action_execution_failed', reason, message });

const describe = ({ code, reason, message }: ContractError): string =>
  `${code}${reason === undefined ? '' : ` (${reason})`}: ${message}`;

/** What a failure carries of `error`, by which the retry is judged (`retryVerdictOf`). */
const judgedBy = ({ code, reason }: ContractError): NonNullable<SegmentFailure['contractError']> =>
  ({ code, ...(reason === undefined ? {} : { reason }) });

/** `call`'s answer. A host error about the plugin becomes an error answer; any other is the host's own and is thrown. */
async function ask<T>(call: () => Promise<PluginAnswer<T>>): Promise<PluginAnswer<T>> {
  try {
    return await call();
  } catch (error) {
    if (!(error instanceof HostAdapterError)) throw error;
    switch (error.name_) {
      case 'presentation_transport_failed':
        return { ok: false, error: ownError('transport_failed', `${error.name_}: ${error.message}`) };
      case 'presentation_not_supported': // the plugin offered the API when the file was validated
      case 'unsupported':
        return { ok: false, error: { code: 'schema_revision_mismatch',
          message: `the plugin no longer offers the Presentation API: ${error.message}` } };
      default:
        throw error;
    }
  }
}

type Waited = Exclude<WaitAnswer, { readonly outcome: 'refused' }>;

/**
 * Starts an operation and waits for its end, also when its first answer is terminal: the host sends the operation's
 * events before it answers the wait (PD3). `waitMs` is asked when the wait begins.
 */
function follow(api: HostPresentationApi, start: () => Promise<PluginAnswer<StartedOperation>>, waitMs: () => number,
  onStarted?: (operationId: number) => void): Promise<PluginAnswer<Waited>> {
  return ask(async () => {
    const started = await start();
    if (!started.ok) return started;
    const { operationId } = started.value;
    onStarted?.(operationId);
    const waited = await api.waitForOperation(operationId, waitMs());
    return waited.outcome === 'refused' ? { ok: false, error: waited.error } : { ok: true, value: waited };
  });
}

/** Why a followed operation did not complete, or null. */
function endError({ outcome, record }: Waited, limitMs: number): ContractError | null {
  if (outcome === 'timed_out') return ownError('completed_late', `it has not ended after ${String(limitMs)} ms`);
  if (record.status === 'completed') return null;
  return record.error ?? { code: 'action_execution_failed', message: `it ended ${record.status}` };
}

/** Starts an operation without a time limit of its own and waits for it: null when it completed. */
async function complete(api: HostPresentationApi, start: () => Promise<PluginAnswer<StartedOperation>>):
Promise<ContractError | null> {
  const ended = await follow(api, start, () => STEP_WAIT_MS);
  return ended.ok ? endError(ended.value, STEP_WAIT_MS) : ended.error;
}

/** Why a step failed; `path` is below the segment's own. */
interface StepFault { readonly error: ContractError; readonly path?: string; readonly elementId?: string }

/** `operation`: what the step runs, as the finding names it. `run` is null when the entry asks for nothing. */
interface InitialStep {
  readonly name: StepName;
  readonly operation: PresentationOperationName;
  readonly run: (() => Promise<StepFault | null>) | null;
}

/** Steps 2 to 8 of the initial state. A failed step ends them; it rejects only when the host failed. */
export async function runInitialSteps(io: PresentationIo, seg: CompiledSegment): Promise<InitialState> {
  if (io.index === null) {
    const names: readonly StepName[] =
      ['discover_schema', 'query_state', 'clear_highlights', 'close_popups', 'select_page', 'set_panels', 'verify'];
    return { steps: names.map((name) => ({ name, at: null, result: 'not_supported' })), capturedState: null,
      verifiedState: null, failure: null };
  }
  const { api, index, identity } = io;
  const { page, panels = [] } = seg.entry;
  let capturedState: PresentationStateDocument | null = null;
  let verifiedState: PresentationStateDocument | null = null;

  const completes = async (begin: () => Promise<PluginAnswer<StartedOperation>>): Promise<StepFault | null> => {
    const error = await complete(api, begin);
    return error === null ? null : { error };
  };

  /** Null when every change was applied, else the one to blame: the first that failed, or the first not applied. */
  const setAll = async (changes: readonly StateChange[]):
  Promise<{ readonly at: number; readonly error: ContractError } | null> => {
    const { schemaRevision, schemaGeneration } = identity;
    const ended = await follow(api, () => api.setState({ changes, schemaRevision, schemaGeneration }), () => STEP_WAIT_MS);
    if (!ended.ok) return { at: 0, error: ended.error };
    const { results = [] } = ended.value.record;
    const failed = results.findIndex((r) => r.outcome === 'failed');
    const at = failed >= 0 ? failed : results.findIndex((r) => r.outcome !== 'applied');
    const error = results[at]?.error ?? endError(ended.value, STEP_WAIT_MS)
      ?? (at >= 0 ? ownError('state_disagrees', 'it completed without applying every change') : null);
    return error === null ? null : { at: Math.max(at, 0), error };
  };

  const discoverSchema = async (): Promise<StepFault | null> => {
    const schema = await ask(() => api.getSchema());
    if (!schema.ok) return { error: schema.error };
    const differing = (['pluginId', 'schemaRevision', 'schemaGeneration'] as const)
      .filter((member) => schema.value[member] !== identity[member])
      .map((member) => `${member} is ${String(schema.value[member])}, validated was ${String(identity[member])}`);
    return differing.length === 0 ? null
      : { error: { code: 'schema_revision_mismatch', message: differing.join('; ') } };
  };

  const queryState = async (): Promise<StepFault | null> => {
    const state = await ask(() => api.getState());
    if (!state.ok) return { error: state.error };
    capturedState = state.value;
    return null;
  };

  const selectPage = async ({ pageId, tabs }: NonNullable<typeof page>): Promise<StepFault | null> => {
    const fault = await setAll(tabs.map(selected));
    return fault === null ? null : { error: fault.error, path: '/entry/pageId', elementId: pageId };
  };

  const setPanels = async (): Promise<StepFault | null> => {
    const fault = await setAll(
      panels.map(({ elementId, expanded }) => ({ elementId, property: 'expanded', value: expanded })));
    if (fault === null) return null;
    const elementId = panels[fault.at]?.elementId;
    return { error: fault.error, path: `/entry/panels/${String(fault.at)}`,
      ...(elementId === undefined ? {} : { elementId }) };
  };

  const verify = async (): Promise<StepFault | null> => {
    const state = await ask(() => api.getState());
    if (!state.ok) return { error: state.error };
    verifiedState = state.value;
    let view = defaultView(index);
    if (page !== undefined) view = applyToView(index, view, { kind: 'select_page', tabs: page.tabs });
    for (const { elementId, expanded } of panels) {
      view = applyToView(index, view, { kind: 'expanded', elementId, value: expanded });
    }
    // What a reset must leave, with the entry's tabs and panels in the place of the defaults.
    const wanted = { ...index, defaultTabs: view.selected, defaultExpanded: view.expanded };
    const disagreement = expectedState(wanted, RESET_ACTION)(state.value);
    return disagreement === null ? null : { error: ownError('state_disagrees', disagreement) };
  };

  const plan: readonly InitialStep[] = [
    { name: 'discover_schema', operation: 'get_presentation_schema', run: discoverSchema },
    { name: 'query_state', operation: 'get_presentation_state', run: queryState },
    { name: 'clear_highlights', operation: 'clear_all_highlights', run: () => completes(() => api.clearAllHighlights()) },
    { name: 'close_popups', operation: 'reset_presentation_state', run: () => completes(() => api.resetState()) },
    { name: 'select_page', operation: 'set_presentation_state', run: page === undefined ? null : () => selectPage(page) },
    { name: 'set_panels', operation: 'set_presentation_state', run: panels.length === 0 ? null : setPanels },
    { name: 'verify', operation: 'get_presentation_state', run: verify },
  ];
  const steps: StepResult[] = [];
  let failure: SegmentFailure | null = null;
  for (const { name, operation, run } of plan) {
    if (failure !== null || run === null) {
      steps.push({ name, at: null, result: failure === null ? 'not_requested' : 'not_reached' });
      continue;
    }
    const fault = await run();
    const at = new Date().toISOString();
    if (fault === null) {
      steps.push({ name, at, result: 'ok' });
      continue;
    }
    const { error, path = '', elementId = error.elementId } = fault;
    const message = `the initial step ${name} failed: ${describe(error)}`;
    steps.push({ name, at, detail: message, result: 'failed' });
    failure = { category: 'entry_state_failed', path: `/segments/${String(seg.index)}${path}`, message,
      contractError: judgedBy(error),
      presentation: { action: operation, ...(elementId === undefined ? {} : { elementId }) } };
  }
  return { steps, capturedState, verifiedState, failure };
}

const selected = (elementId: string): StateChange => ({ elementId, property: 'selected', value: true });

/** Stands for the reset in `expectedState`, which reads nothing else of it. */
const RESET_ACTION: LiveAction = { path: '', type: 'presentation', atMs: 0, sample: 0, timingClass: 'must_complete',
  presentation: { action: 'reset_presentation_state' } };

/** Sends the one request of `a`. */
function start(api: HostPresentationApi, identity: PresentationSchemaIdentity, a: LiveAction, timeoutMs: number):
Promise<PluginAnswer<StartedOperation>> {
  const { schemaRevision, schemaGeneration } = identity;
  if (a.type === 'select_page' && a.pageTabs !== undefined) {
    return api.setState({ changes: a.pageTabs.map(selected), schemaRevision, schemaGeneration, timeoutMs });
  }
  if (a.type === 'presentation' && a.presentation !== undefined) {
    const { action, elementId, arguments: args } = a.presentation;
    if (action === 'clear_all_highlights') return api.clearAllHighlights({ timeoutMs });
    if (action === 'reset_presentation_state') return api.resetState({ timeoutMs });
    if (elementId !== undefined) {
      return api.performAction({ elementId, action, ...(args === undefined ? {} : { arguments: args }), schemaRevision,
        schemaGeneration, timeoutMs });
    }
  }
  throw new EngineError('invariant', `the ${a.type} at ${a.path} is no complete presentation action`);
}

/** The elements whose state shows what `a` did, a scrolled element's container included; undefined for all. */
function concerned(index: PresentationIndex, a: LiveAction): readonly string[] | undefined {
  if (a.pageTabs !== undefined) return a.pageTabs;
  const elementId = a.presentation?.elementId;
  if (elementId === undefined) return undefined;
  const container = a.presentation?.action === 'scroll_to'
    ? index.ancestors(elementId).find((id) => index.byId.get(id)?.type === 'scroll_container') : undefined;
  return container === undefined ? [elementId] : [elementId, container];
}

/** The action from its issue to its end; it rejects with what the host failed with. */
async function perform(io: PresentationIo, a: LiveAction, timeoutMs: number,
  onStarted: (operationId: number) => void): Promise<ActionEnd> {
  if (io.index === null) {
    throw new EngineError('invariant', `the ${a.type} at ${a.path} was compiled without a presentation schema`);
  }
  const { api, clock, index, identity } = io;
  const action = a.presentation?.action ?? a.type;
  const elementId = a.presentation?.elementId ?? a.pageId;

  let record: OperationRecord | null = null;
  let completionSample: number | null = null;
  const fail = (error: ContractError, checkedState: PresentationStateDocument | null = null): ActionEnd => ({
    kind: 'failed', completionSample, record, checkedState,
    failure: { category: 'action_failed', path: a.path, message: `${action} at ${a.path} failed: ${describe(error)}`,
      contractError: judgedBy(error), presentation: { action, ...(elementId === undefined ? {} : { elementId }) } },
  });

  // The contract counts whole milliseconds, at least 1.
  const requestMs = Math.floor(timeoutMs);
  if (requestMs < 1) return fail(ownError('issued_late', 'no time was left for it, so it was not issued'));
  const issuedMs = clock.now();
  const elapsedMs = (): number => clock.now() - issuedMs;
  const ended = await follow(api, () => start(api, identity, a, requestMs),
    () => Math.max(1, Math.ceil(timeoutMs - elapsedMs())), onStarted);
  const tookMs = elapsedMs();
  if (!ended.ok) return fail(ended.error);
  record = ended.value.record;
  const error = endError(ended.value, timeoutMs);
  if (error !== null) return fail(error);

  completionSample = await io.sampleNow();
  if (tookMs > timeoutMs) {
    return fail(ownError('completed_late',
      `it completed ${tookMs.toFixed(1)} ms after its issue, more than the ${timeoutMs.toFixed(1)} ms it had`));
  }
  if (a.timingClass !== 'must_complete') return { kind: 'completed', completionSample, record, checkedState: null };

  const state = await ask(() => api.getState(concerned(index, a)));
  if (!state.ok) return fail(state.error);
  const disagreement = expectedState(index, a)(state.value);
  if (disagreement !== null) return fail(ownError('state_disagrees', disagreement), state.value);
  return { kind: 'completed', completionSample, record, checkedState: state.value };
}

/** Issues `a` now and follows it to its end, for at most `timeoutMs`. */
export function issueAction(io: PresentationIo, a: LiveAction, timeoutMs: number): RunningAction {
  let operationId: number | null = null;
  let end: ActionEnd | null = null;
  const ended = perform(io, a, timeoutMs, (id) => {
    operationId = id;
  }).catch((error: unknown): ActionEnd => ({ kind: 'host_error', error })).then((e) => {
    end = e;
    return e;
  });
  return {
    action: a,
    get operationId() {
      return operationId;
    },
    get end() {
      return end;
    },
    ended,
  };
}

/** The state of every element, for a tracker that lost events (FR-008); null when the plugin did not give it. */
export async function queryState({ api }: PresentationIo): Promise<PresentationStateDocument | null> {
  const state = await ask(() => api.getState());
  return state.ok ? state.value : null;
}

/** Where `restored` has another selection or expansion than `captured`, or null. */
function differenceOf(captured: PresentationStateDocument, restored: PresentationStateDocument): string | null {
  const texts = Object.entries(captured.state.elements).flatMap(([id, was]) => {
    const is = restored.state.elements[id];
    return (['selected', 'expanded'] as const).filter((property) => is?.[property] !== was[property])
      .map((property) => `${id}: ${property} is ${String(is?.[property])}, captured as ${String(was[property])}`);
  });
  if (texts.length === 0) return null;
  const more = texts.length - MAX_NAMED;
  return [...texts.slice(0, MAX_NAMED), ...(more > 0 ? [`and ${String(more)} more`] : [])].join('; ');
}

/**
 * Resets the presentation state and restores `captured`; with null it only resets. The state is queried also after a
 * step that failed. It never rejects: a host that failed is a `failed` reset too.
 */
export async function resetAndRestore(io: PresentationIo, captured: PresentationStateDocument | null): Promise<ResetResult> {
  const { api, index } = io;
  const problems: string[] = [];
  const completes = async (what: PresentationOperationName, begin: () => Promise<PluginAnswer<StartedOperation>>):
  Promise<boolean> => {
    const error = await complete(api, begin);
    if (error !== null) problems.push(`${what} failed: ${describe(error)}`);
    return error === null;
  };
  const restores = async (): Promise<boolean> => {
    const answer = await ask<boolean>(async () => {
      const found = await api.getCapabilities();
      return { ok: true, value: found.supported && found.capabilities.capabilities.includes('state_restoration') };
    });
    if (!answer.ok) problems.push(`get_presentation_capabilities failed: ${describe(answer.error)}`);
    return answer.ok && answer.value;
  };

  let restoredState: PresentationStateDocument | null = null;
  try {
    const reset = await completes('reset_presentation_state', () => api.resetState());
    if (reset && captured !== null && index !== null && await restores()) {
      for (const request of restoreRequests(index, captured)) {
        if (!await completes('set_presentation_state', () => api.setState(request))) break;
      }
    }
    const state = await ask(() => api.getState());
    if (state.ok) restoredState = state.value;
    if (captured !== null) {
      const difference = state.ok ? differenceOf(captured, state.value)
        : `get_presentation_state failed: ${describe(state.error)}`;
      if (difference !== null) problems.push(difference);
    }
  } catch (error) {
    problems.push(error instanceof HostAdapterError ? `${error.name_}: ${error.message}` : String(error));
  }
  return problems.length === 0 ? { result: 'ok', restoredState }
    : { result: 'failed', detail: problems.join('; '), restoredState };
}
