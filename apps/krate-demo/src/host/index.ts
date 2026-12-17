import type {
  HostCapabilities,
  HostEvent,
  HostOutcome,
  HostPresentationPort,
  NoteRef,
  ParameterDumpEntry,
  PluginControl,
  ProcessConfiguration,
  ProcessStats,
  ScheduleItem,
  StateBlob,
  StopSummary,
  UploadSummary,
} from './types.ts';

export type { PluginControl, HostSessionOptions, HostTimeouts, ParameterIdMap, PresetPathMap, SeedFile,
  ZoomSeedDescriptor, ScheduleItem, ProcessConfiguration, ProcessStats, StateBlob, ParameterDumpEntry, HostOutcome }
  from './types.ts';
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
  panic(): Promise<readonly NoteRef[]>;
  captureState(): Promise<StateBlob>;
  applyState(state: StateBlob): Promise<void>;
  registerBaseline(state: StateBlob): void;
  listParameters(): Promise<readonly ParameterDumpEntry[]>;
  capabilities(): Promise<HostCapabilities>;
  shutdown(): Promise<HostOutcome>;
  abort(reason: string): Promise<HostOutcome>;
  /** The rung-1 calls `PresentationAdapter` delegates to. */
  readonly presentation: HostPresentationPort;
  onEvent(listener: (event: HostEvent) => void): () => void;
}
