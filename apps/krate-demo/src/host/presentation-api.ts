// The plugin's Presentation API over the host (specs/krate-demo-phase12/plan.md section 3.5; FR-014, FR-017): the eight
// operations of the roadmap's table, each one `presentation.*` call of the host.

import { HostAdapterError } from './errors.ts';
import type {
  ActionRequest,
  ContractError,
  ContractErrorDocument,
  OperationOptions,
  OperationRecord,
  PresentationCapabilities,
  PresentationSchemaDocument,
  PresentationStateDocument,
  StartedOperation,
  StateChangeRequest,
} from './presentation-types.ts';
import type { HostMethod, WireParams, WireResults } from './protocol.ts';
import type { HostCapabilities } from './types.ts';

/**
 * The plugin answered. A host error is a rejection with HostAdapterError instead. `ok: false` is a request refused as a
 * whole. An operation that fails at once is a `StartedOperation` with `status` "failed" and its `error`, so `ok: true`:
 * it has an identifier and can be waited for like any other.
 */
export type PluginAnswer<T> =
  | { readonly ok: true; readonly value: T }
  | { readonly ok: false; readonly error: ContractError };

export type CapabilitiesAnswer =
  | { readonly supported: true; readonly capabilities: PresentationCapabilities }
  | { readonly supported: false; readonly reason: 'no_interface' | 'unsupported_api_version' };

/** `timed_out`: the time was up first; the record has the last status. */
export type WaitAnswer =
  | { readonly outcome: 'ended' | 'timed_out'; readonly record: OperationRecord }
  | { readonly outcome: 'refused'; readonly error: ContractError };

/** With `rung` 1 every call rejects with the HostAdapterError `unsupported` and sends nothing. */
export interface HostPresentationApi {
  /** From the capabilities of `host.ready`. */
  readonly rung: 1 | 2;
  readonly hostVersion: string;
  getSchema(): Promise<PluginAnswer<PresentationSchemaDocument>>;
  /** Every element without `elementIds`. */
  getState(elementIds?: readonly string[]): Promise<PluginAnswer<PresentationStateDocument>>;
  getCapabilities(): Promise<CapabilitiesAnswer>;
  performAction(request: ActionRequest): Promise<PluginAnswer<StartedOperation>>;
  setState(request: StateChangeRequest): Promise<PluginAnswer<StartedOperation>>;
  waitForOperation(operationId: number, timeoutMs: number): Promise<WaitAnswer>;
  clearAllHighlights(options?: OperationOptions): Promise<PluginAnswer<StartedOperation>>;
  resetState(options?: OperationOptions): Promise<PluginAnswer<StartedOperation>>;
}

type PresentationMethod = Extract<HostMethod, `presentation.${string}`>;

/** What the API needs of its session: the facts of `host.ready`, and the session's checked JSON-RPC call. */
export interface PresentationLink {
  readonly capabilities: Pick<HostCapabilities, 'hostVersion' | 'presentation'>;
  call<M extends PresentationMethod>(method: M, params: WireParams[M]): Promise<WireResults[M]>;
}

/** A document with an operation identifier is the operation's own answer, also when it carries an error. */
function isErrorDocument(response: object): response is ContractErrorDocument {
  return 'error' in response && !('operationId' in response);
}

function answerOf<T extends object>({ response }: { readonly response: T | ContractErrorDocument }): PluginAnswer<T> {
  return isErrorDocument(response) ? { ok: false, error: response.error } : { ok: true, value: response };
}

function capabilitiesOf(result: WireResults['presentation.getCapabilities']): CapabilitiesAnswer {
  if (!result.supported) return { supported: false, reason: result.reason };
  const { response } = result;
  if (!isErrorDocument(response)) return { supported: true, capabilities: response };
  const { code, message } = response.error;
  if (code === 'unsupported_api_version') return { supported: false, reason: code };
  // The contract gives this query no other error: the answer says nothing about what the plugin supports.
  throw new HostAdapterError(
    'presentation_transport_failed',
    `presentation.getCapabilities: the plugin answered ${code}: ${message}`,
    { contractError: response.error },
  );
}

export function createPresentationApi(link: PresentationLink): HostPresentationApi {
  const { hostVersion, presentation: { rung } } = link.capabilities;

  /** Every operation goes here, so a host without the methods is asked for none of them (FR-017). */
  const call = async <M extends PresentationMethod>(method: M, params: WireParams[M]): Promise<WireResults[M]> => {
    if (rung !== 2) {
      throw new HostAdapterError(
        'unsupported',
        `rung 2 (the Presentation API of the plugin) not_available: demo host ${hostVersion} has no ${method}`,
        { rung: 2, answer: 'not_available', hostVersion },
      );
    }
    return link.call(method, params);
  };

  return {
    rung,
    hostVersion,
    getSchema: async () => answerOf(await call('presentation.getSchema', { request: {} })),
    getState: async (elementIds) =>
      answerOf(await call('presentation.getState', { request: elementIds === undefined ? {} : { elementIds } })),
    getCapabilities: async () => capabilitiesOf(await call('presentation.getCapabilities', { request: {} })),
    performAction: async (request) => answerOf(await call('presentation.performAction', { request })),
    setState: async (request) => answerOf(await call('presentation.setState', { request })),
    waitForOperation: async (operationId, timeoutMs) => {
      const result = await call('presentation.waitForOperation', { operationId, timeoutMs });
      return result.outcome === 'refused' ? { outcome: 'refused', error: result.response.error } : result;
    },
    clearAllHighlights: async (options = {}) =>
      answerOf(await call('presentation.clearAllHighlights', { request: options })),
    resetState: async (options = {}) => answerOf(await call('presentation.resetState', { request: options })),
  };
}
