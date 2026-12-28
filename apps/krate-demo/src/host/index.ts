import type { HostPresentationApi } from './presentation-api.ts';
import type {
  HostCapabilities,
  HostEvent,
  HostOutcome,
  HostPresentationPort,
  ParameterDisplay,
  ParameterDumpEntry,
  PluginControl,
  PluginInfo,
  PluginMidi,
  ProcessConfiguration,
  ProcessStats,
  ReleaseSummary,
  ScheduleItem,
  StateBlob,
  StopSummary,
  UploadSummary,
} from './types.ts';

export type { PluginControl, HostSessionOptions, HostTimeouts, ParameterIdMap, PresetPathMap, SeedFile,
  ZoomSeedDescriptor, ScheduleItem, ProcessConfiguration, ProcessStats, StateBlob, ParameterDumpEntry, HostOutcome,
  PluginInfo, ParameterDisplay, PluginMidi, ReleaseSummary, ReturnedController }
  from './types.ts';
export type { ControllerType, MidiEvent } from './midi.ts';
export type { CapabilitiesAnswer, HostPresentationApi, PluginAnswer, WaitAnswer } from './presentation-api.ts';
export { openHostSession } from './adapter.ts';
export { HostAdapterError } from './errors.ts';
export { expandMidi } from './midi.ts';

/**
 * VST host adapter: load the plugin, set parameters, send MIDI, manage state, through the demo host process (roadmap
 * component table, `Krate-demo-roadmap.md:259`). Built in Phase 5, which defines its operations.
 */
export interface HostAdapter extends PluginControl {
  readonly component: 'host';
  configure(config: ProcessConfiguration): Promise<ProcessConfiguration>;
  start(wavPath: string, options?: { readonly startSample?: number }): Promise<void>;
  stop(): Promise<StopSummary>;
  stats(): Promise<ProcessStats>;
  uploadSchedule(items: readonly ScheduleItem[], options: { readonly atSample: number }): Promise<UploadSummary>;
  clearSchedule(): Promise<number>;
  panic(): Promise<ReleaseSummary>;
  captureState(): Promise<StateBlob>;
  applyState(state: StateBlob): Promise<void>;
  registerBaseline(state: StateBlob): void;
  listParameters(): Promise<readonly ParameterDumpEntry[]>;
  /** What the plugin listens to, from `plugin.listParameters`; undefined: the host did not say (an older host). */
  pluginMidi(): Promise<PluginMidi | undefined>;
  /** Sets a program while stopped, in its place among the values set before and after it (phase 25 plan section 3.8). */
  setProgram(channel: number, program: number): Promise<void>;
  /** The loaded plugin's `plugin.load` facts (specs/krate-demo-phase6/plan.md section 3.18). */
  pluginInfo(): PluginInfo;
  /** `param.get` of a mapped parameter: its value and the plugin's display string (plan section 3.18). */
  getParameterDisplay(semanticParameterId: string): Promise<ParameterDisplay>;
  capabilities(): Promise<HostCapabilities>;
  shutdown(): Promise<HostOutcome>;
  abort(reason: string): Promise<HostOutcome>;
  /** The rung-1 calls `PresentationAdapter` delegates to. */
  readonly presentation: HostPresentationPort;
  /** The plugin's own Presentation API (rung 2; specs/krate-demo-phase12/plan.md section 3.5). */
  readonly presentationApi: HostPresentationApi;
  onEvent(listener: (event: HostEvent) => void): () => void;
}
