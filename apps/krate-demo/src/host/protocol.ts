// Host control protocol v1, the adapter's side (specs/krate-demo-phase5/plan.md section 3.21 `protocol.ts`, PD3 for the
// names, section 3.5 for the payloads, section 4 for `schedule.upload`'s entries). Internal: the wire types carry the
// VST `VstParamId`, and index.ts re-exports none of them (D-3).

import type {
  EditorInfo,
  EditorSize,
  HostCapabilities,
  HostStep,
  NoteRef,
  ParameterDumpEntry,
  PluginMidi,
  ProcessConfiguration,
  ProcessStats,
  SampleCount,
  StateBlob,
  StopSummary,
  UploadSummary,
  VstParamId,
} from './types.ts';
import type {
  ActionRequest,
  ContractErrorDocument,
  EmptyRequest,
  OperationOptions,
  OperationRecord,
  PresentationCapabilities,
  PresentationSchemaDocument,
  PresentationStateDocument,
  StartedOperation,
  StateChangeRequest,
  StateQuery,
} from './presentation-types.ts';

export const PROTOCOL_MAJOR = 1;

/** PD3's 26 methods, then the eight of specs/krate-demo-phase12/plan.md section 3.4 in its order. */
export const METHODS = [
  'host.capabilities', 'host.ping', 'plugin.load', 'plugin.unload', 'plugin.listParameters', 'process.configure',
  'process.start', 'process.stop', 'process.stats', 'param.set', 'param.get', 'schedule.upload', 'schedule.clear',
  'transport.panic', 'preset.load', 'state.capture', 'state.apply', 'state.reset', 'editor.open', 'editor.close',
  'window.focus', 'window.setContentScale', 'window.setSize', 'window.info', 'window.setTheme', 'host.shutdown',
  'presentation.getSchema', 'presentation.getState', 'presentation.getCapabilities', 'presentation.performAction',
  'presentation.setState', 'presentation.clearAllHighlights', 'presentation.resetState', 'presentation.waitForOperation',
] as const;
export type HostMethod = (typeof METHODS)[number];

/** PD3's 9 notifications, Phase 9's `slate.drawn` (specs/krate-demo-phase9/plan.md PD3, section 3.13) and Phase 12's event. */
export const NOTIFICATIONS = [
  'host.ready', 'host.heartbeat', 'host.log', 'schedule.applied', 'plugin.edit', 'plugin.restart', 'editor.closed',
  'host.error', 'host.exiting', 'slate.drawn', 'presentation.events',
] as const;
export type HostNotificationMethod = (typeof NOTIFICATIONS)[number];

/** A `schedule.upload` `param` entry (plan section 4 `paramEntry`). */
export interface WireParamEntry {
  readonly sample: SampleCount;
  readonly kind: 'param';
  readonly id: VstParamId;
  readonly value: number;
  readonly transition: number;
}

/** A `schedule.upload` note entry (plan section 4 `noteEntry`). */
export interface WireNoteEntry {
  readonly sample: SampleCount;
  readonly kind: 'noteOn' | 'noteOff';
  readonly channel: number;
  readonly note: number;
  readonly velocity?: number;
}

/** The `schedule.upload` controller and program entries (specs/krate-demo-phase25/plan.md section 3.7): MIDI numbers. */
export type WireControllerEntry =
  | { readonly sample: SampleCount; readonly kind: 'controlChange'; readonly channel: number; readonly controller: number; readonly value: number }
  | { readonly sample: SampleCount; readonly kind: 'pitchBend' | 'channelPressure'; readonly channel: number; readonly value: number }
  | { readonly sample: SampleCount; readonly kind: 'programChange'; readonly channel: number; readonly program: number };

export type WireMidiEntry = WireNoteEntry | WireControllerEntry;

/** A `schedule.upload` slate entry (specs/krate-demo-phase9/plan.md section 4.2 `slateEntry`, FR-030). */
export interface WireSlateEntry {
  readonly sample: SampleCount;
  readonly kind: 'slate';
  readonly slateId: number;
  readonly token: number;
  readonly holdMs: number;
}

/** A parameter that controller entries had moved and its default, as `transport.panic` and `process.stop` answer it. */
export interface WireReturnedController { readonly id: VstParamId; readonly value: number }

type NoParams = Readonly<Record<string, never>>;

/** Each method's `params` (plan section 3.5). */
export interface WireParams {
  readonly 'host.capabilities': NoParams;
  readonly 'host.ping': NoParams;
  readonly 'plugin.load': { readonly path: string; readonly classId?: string };
  readonly 'plugin.unload': NoParams;
  readonly 'plugin.listParameters': NoParams;
  readonly 'process.configure': ProcessConfiguration;
  readonly 'process.start': { readonly wavPath: string; readonly startSample?: number };
  readonly 'process.stop': NoParams;
  readonly 'process.stats': NoParams;
  readonly 'param.set': { readonly id: VstParamId; readonly value: number };
  readonly 'param.get': { readonly id: VstParamId };
  readonly 'schedule.upload': { readonly baseSample: SampleCount; readonly entries: readonly (WireParamEntry | WireMidiEntry | WireSlateEntry)[] };
  readonly 'schedule.clear': NoParams;
  readonly 'transport.panic': NoParams;
  readonly 'preset.load': { readonly path: string };
  readonly 'state.capture': NoParams;
  readonly 'state.apply': { readonly component: string; readonly controller: string };
  readonly 'state.reset': NoParams;
  readonly 'editor.open': { readonly title: string };
  readonly 'editor.close': NoParams;
  readonly 'window.focus': NoParams;
  readonly 'window.setContentScale': { readonly factor: number };
  readonly 'window.setSize': { readonly width: number; readonly height: number };
  readonly 'window.info': NoParams;
  readonly 'window.setTheme': { readonly theme?: string };
  readonly 'host.shutdown': NoParams;
  readonly 'presentation.getSchema': { readonly request: EmptyRequest };
  readonly 'presentation.getState': { readonly request: StateQuery };
  readonly 'presentation.getCapabilities': { readonly request: EmptyRequest };
  readonly 'presentation.performAction': { readonly request: ActionRequest };
  readonly 'presentation.setState': { readonly request: StateChangeRequest };
  readonly 'presentation.clearAllHighlights': { readonly request: OperationOptions };
  readonly 'presentation.resetState': { readonly request: OperationOptions };
  readonly 'presentation.waitForOperation': { readonly operationId: number; readonly timeoutMs: number };
}

/** The `plugin.load` result. */
export interface WirePluginLoadResult {
  readonly classInfo: {
    readonly name: string;
    readonly vendor: string;
    readonly version: string;
    readonly sdkVersion: string;
    readonly category: string;
    readonly classId: string;
    readonly controllerClassId: string;
  };
  readonly parameterCount: number;
  readonly tailSamples: string;
  readonly latencySamples: number;
  readonly buses: {
    readonly audioInputs: readonly { readonly name: string; readonly channels: number }[];
    readonly audioOutputs: readonly { readonly name: string; readonly channels: number }[];
    readonly eventInputs: number;
  };
  readonly setupCalls: readonly { readonly call: string; readonly result: number; readonly resultName: string; readonly thread: string }[];
}

/**
 * Each method's `result` (plan section 3.5). `window.setTheme` always answers the error `unsupported`. A host built
 * before Phase 25 omits `midi` and `returnedControllers` (specs/krate-demo-phase25/plan.md section 4.2).
 */
export interface WireResults {
  readonly 'host.capabilities': HostCapabilities;
  readonly 'host.ping': { readonly nowNs: string; readonly audioBlock: string; readonly uiPumpNs: string };
  readonly 'plugin.load': WirePluginLoadResult;
  readonly 'plugin.unload': { readonly steps: readonly HostStep[] };
  readonly 'plugin.listParameters': { readonly parameters: readonly ParameterDumpEntry[]; readonly midi?: PluginMidi };
  readonly 'process.configure': Required<ProcessConfiguration>;
  readonly 'process.start': { readonly run: number; readonly startSample: SampleCount; readonly queuedEntries: number };
  readonly 'process.stop': Omit<StopSummary, 'returnedControllers'>
    & { readonly returnedControllers?: readonly WireReturnedController[] };
  readonly 'process.stats': ProcessStats;
  readonly 'param.set': { readonly id: VstParamId; readonly value: number; readonly block: number | null; readonly sample: string | null };
  readonly 'param.get': { readonly id: VstParamId; readonly value: number; readonly valueString: string };
  readonly 'schedule.upload': UploadSummary;
  readonly 'schedule.clear': { readonly dropped: number };
  readonly 'transport.panic': {
    readonly released: readonly NoteRef[];
    readonly returnedControllers?: readonly WireReturnedController[];
  };
  readonly 'preset.load': { readonly loaded: true };
  readonly 'state.capture': StateBlob & {
    readonly lastBlock: { readonly run: number; readonly index: number; readonly projectTimeSamples: SampleCount } | null;
  };
  readonly 'state.apply': StateBlob & { readonly editorReopened: boolean };
  readonly 'state.reset': StateBlob & { readonly editorReopened: boolean };
  readonly 'editor.open': EditorSize;
  readonly 'editor.close': { readonly closed: true };
  readonly 'window.focus': { readonly visible: boolean; readonly foreground: boolean };
  readonly 'window.setContentScale': EditorSize;
  readonly 'window.setSize': { readonly width: number; readonly height: number; readonly accepted: boolean };
  readonly 'window.info': EditorInfo;
  readonly 'window.setTheme': never;
  readonly 'host.shutdown': { readonly exiting: true };
  readonly 'presentation.getSchema': { readonly response: PresentationSchemaDocument | ContractErrorDocument };
  readonly 'presentation.getState': { readonly response: PresentationStateDocument | ContractErrorDocument };
  readonly 'presentation.getCapabilities':
    | { readonly supported: true; readonly response: PresentationCapabilities | ContractErrorDocument }
    | { readonly supported: false; readonly reason: 'no_interface' | 'unsupported_api_version' };
  readonly 'presentation.performAction': { readonly response: StartedOperation };
  readonly 'presentation.setState': { readonly response: StartedOperation };
  readonly 'presentation.clearAllHighlights': { readonly response: StartedOperation };
  readonly 'presentation.resetState': { readonly response: StartedOperation };
  readonly 'presentation.waitForOperation':
    | { readonly outcome: 'ended' | 'timed_out'; readonly record: OperationRecord }
    | { readonly outcome: 'refused'; readonly response: ContractErrorDocument };
}

/** A request line (the common envelope: `jsonrpc` "2.0", `protocol` 1). */
export interface WireRequest<M extends HostMethod = HostMethod> {
  readonly jsonrpc: '2.0';
  readonly protocol: typeof PROTOCOL_MAJOR;
  readonly id: number;
  readonly method: M;
  readonly params: WireParams[M];
}

/** The error object of an error response (plan section 3.3): `data.name` is FR-084's name, `data.path` a JSON pointer. */
export interface WireError {
  readonly code: number;
  readonly message: string;
  readonly data?: { readonly name?: string; readonly path?: string; readonly [extra: string]: unknown };
}
