// The host adapter's public types (specs/krate-demo-phase5/plan.md section 3.21 `types.ts`, section 3.5 for the result
// shapes, section 4 for the session record; tasks.md T005 item 6). `HostAdapter` itself is declared in index.ts
// (tasks.md correction 1). Nothing here carries a screen position (DS12). 64-bit counters and nanosecond times are
// decimal strings on the wire (plan section 3.5); a sample position is a `SampleCount`, the schemas' `sampleCount`.

import type { Clock } from './clock.ts';
import type { HostLauncher } from './launcher.ts';
import type { ControllerType, MidiForm } from './midi.ts';
import type { PresentationEvent } from './presentation-types.ts';
import type { TransitionForm } from './transitions.ts';

export type VstParamId = number & { readonly __vstParamId: unique symbol };

/** A non-negative integer, or a decimal string of one when it may exceed 2^53 (the schemas' `sampleCount`). */
export type SampleCount = number | string;

export interface ParameterIdMap { readonly entries: readonly { readonly semanticId: string; readonly vstId: VstParamId }[] }
export interface PresetPathMap { readonly entries: readonly { readonly presetId: string; readonly path: string }[] }
export interface SeedFile {
  readonly relativePath: string;
  readonly content: string;
  /** JSON keys (top level) the adapter sets to the session start time in epoch seconds (DS8). */
  readonly sessionStartKeys?: readonly string[];
}
export interface ZoomSeedDescriptor { readonly relativePath: string; readonly key: string; readonly steps: readonly number[] }
export interface HostTimeouts {
  readonly defaultMs: number;
  readonly longMs: number;
  readonly heartbeatGapMs: number;
  readonly uiPumpGapMs: number;
  readonly abortPanicMs: number;
}
export interface HostSessionOptions {
  readonly hostExe: string;
  readonly modulePath: string;
  readonly classId?: string;
  readonly parameterMap: ParameterIdMap;
  readonly presetMap: PresetPathMap;
  readonly seeds?: readonly SeedFile[];
  readonly zoomSeed?: ZoomSeedDescriptor;
  readonly recordDir: string;
  readonly workDir: string;
  readonly timeouts?: Partial<HostTimeouts>;
  readonly clock?: Clock;
  readonly launcher?: HostLauncher;
  readonly env?: NodeJS.ProcessEnv;
  /**
   * Every host notification from the first, `host.ready`, on (specs/krate-demo-phase10/plan.md PD3): registered before
   * the open sequence awaits `host.ready`, which arrives before `openHostSession` resolves. A throw is caught and dropped.
   */
  readonly onEvent?: (event: HostEvent) => void;
}

export interface PluginControl {
  setParameter(semanticParameterId: string, normalizedValue: number, options?: { readonly rampDurationMs?: number }): Promise<void>;
  getParameter(semanticParameterId: string): Promise<number>;
  loadPreset(presetId: string): Promise<void>;
  resetToKnownState(): Promise<void>;
}

/**
 * A slate the host draws over the editor (specs/krate-demo-phase9/plan.md section 3.13, FR-030): placed at the upload's
 * `atSample` (offset 0), shown for `holdMs`, reported by `slate.drawn` under its `slateId`.
 */
export type SlateForm = { readonly kind: 'slate'; readonly slateId: number; readonly token: number; readonly holdMs: number };

export type ScheduleItem = TransitionForm | MidiForm | SlateForm;

/** Why a slate was never drawn (plan PD3). */
export type SlateNotDrawnReason = 'editor_closed' | 'editor_unavailable' | 'not_reached' | 'signal_overflow' | 'compositor_failed';

/**
 * `slate.drawn`'s `params` (plan PD3, contracts/host-protocol/slate-drawn.schema.json): `ok` true carries both samples on
 * the run's nominal clock and no reason; `ok` false carries no `drawnSample` and the reason. Never a position.
 */
export type SlateDrawn = {
  readonly slateId: number;
  readonly run: number;
  readonly scheduledSample: SampleCount;
  readonly paced: boolean;
} & (
  | { readonly ok: true; readonly drawnSample: SampleCount; readonly removedSample: SampleCount; readonly reason: null }
  | {
      readonly ok: false;
      readonly drawnSample: null;
      readonly removedSample: SampleCount | null;
      readonly reason: SlateNotDrawnReason;
    }
);

/** `process.configure`'s fields (plan section 3.5), all optional on input; the reply holds every field. */
export interface ProcessConfiguration {
  readonly sampleRate?: number;
  readonly blockSize?: number;
  readonly channels?: 'stereo' | 'mono';
  readonly tempo?: number;
  readonly timeSignature?: { readonly numerator: number; readonly denominator: 1 | 2 | 4 | 8 | 16 | 32 };
  readonly pacing?: 'realtime' | 'unpaced';
  readonly wavRingBlocks?: number;
  readonly mirrorCapacity?: number;
  readonly tailBlocks?: number;
  readonly maxPointsPerBlock?: number;
  readonly maxEventsPerBlock?: number;
}

/** The `process.stats` result. */
export interface ProcessStats {
  readonly run: number;
  readonly processing: boolean;
  readonly blocks: number;
  readonly samples: SampleCount;
  readonly wavFrames: number;
  readonly lateBlocks: number;
  readonly lastLatenessNs: string;
  readonly maxLatenessNs: string;
  readonly wavRingOverflows: number;
  readonly mirrorOverflows: number;
  readonly droppedLogRecords: number;
  readonly latencySamples: number;
  readonly lastBlock: { readonly index: number; readonly projectTimeSamples: SampleCount } | null;
}

export interface NoteRef { readonly channel: number; readonly note: number }

/** A controller the host returned to its default (specs/krate-demo-phase25/plan.md section 3.8). */
export type ReturnedController =
  | { readonly type: ControllerType; readonly controller?: number; readonly value: number } // value: the default as a MIDI number
  | { readonly type: 'unmapped' };                                                         // the plugin changed its mapping meanwhile

/** What a panic released and returned. */
export interface ReleaseSummary { readonly notes: readonly NoteRef[]; readonly controllers: readonly ReturnedController[] }

/** What the running plugin listens to, with ParamIDs. Only the adapter, the metadata command and tests read it. */
export interface PluginMidi {
  readonly controllers: readonly {
    readonly kind: ControllerType; readonly controller?: number; readonly channel: number; readonly id: VstParamId;
    readonly default: number;
  }[];
  readonly programs: readonly { readonly channel: number; readonly id: VstParamId; readonly count: number }[];
}

/** One step of a host sequence (`process.stop`, `plugin.unload`) and the thread it ran on. */
export interface HostStep { readonly step: string; readonly thread: string }

/** The `process.stop` result, its returned controllers without their ParamIDs. */
export interface StopSummary {
  readonly steps: readonly (HostStep & {
    readonly step: 'note_offs' | 'tail_blocks' | 'wav_closed' | 'setProcessing(false)' | 'setActive(false)';
  })[];
  readonly tailBlocks: number;
  readonly blocks: number;
  readonly frames: number;
  readonly wavFrames: number;
  readonly wavRingOverflows: number;
  readonly mirrorOverflows: number;
  readonly releasedNotes: readonly NoteRef[];
  readonly returnedControllers: readonly ReturnedController[];
}

/** The `schedule.upload` result. */
export interface UploadSummary {
  readonly uploadId: number;
  readonly accepted: number;
  readonly firstSample: SampleCount;
  readonly lastSample: SampleCount;
  readonly transitions: readonly number[];
}

export interface StateBytes { readonly base64: string; readonly sha256: string; readonly bytes: number }
export interface StateBlob { readonly component: StateBytes; readonly controller: StateBytes }

/** One `plugin.listParameters` entry (DS13). */
export interface ParameterDumpEntry {
  readonly index: number;
  readonly id: VstParamId;
  readonly title: string;
  readonly shortTitle: string;
  readonly units: string;
  readonly stepCount: number;
  readonly defaultNormalizedValue: number;
  readonly unitId: number;
  readonly flags: number;
  readonly canAutomate: boolean;
  readonly isReadOnly: boolean;
  readonly isWrapAround: boolean;
  readonly isList: boolean;
  readonly isHidden: boolean;
  readonly isProgramChange: boolean;
  readonly isBypass: boolean;
  readonly value: number;
  readonly valueString: string;
  readonly valueStrings?: readonly string[];
  readonly valueStringsOmitted?: true;
}

/**
 * The loaded plugin's `plugin.load` facts the session kept (specs/krate-demo-phase6/plan.md section 3.18). The bus
 * shape repeats `WirePluginLoadResult['buses']` structurally so this file stays free of protocol.ts.
 */
export interface PluginInfo {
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
  readonly buses: {
    readonly audioInputs: readonly { readonly name: string; readonly channels: number }[];
    readonly audioOutputs: readonly { readonly name: string; readonly channels: number }[];
    readonly eventInputs: number;
  };
  /** `plugin.load`'s `tailSamples`, the decimal string as sent (`WirePluginLoadResult.tailSamples`; phase 10 FR-008). */
  readonly tailSamples: string;
}

/** One `param.get` reading: the normalized value and the plugin's own display string for it (plan section 3.18). */
export interface ParameterDisplay { readonly value: number; readonly valueString: string }

/** The `host.capabilities` result. */
export interface HostCapabilities {
  readonly hostVersion: string;
  readonly methods: readonly string[];
  readonly midi: {
    readonly supported: readonly ('noteOn' | 'noteOff' | ControllerType | 'programChange')[];
    readonly unsupported: readonly ('controlChange' | 'pitchBend')[];
  };
  readonly sampleRates: readonly number[];
  readonly blockSize: { readonly min: number; readonly max: number };
  readonly pacing: readonly ('realtime' | 'unpaced')[];
  /** 2: the host offers the `presentation.*` methods; 1: a host built before Phase 12. */
  readonly presentation: { readonly rung: 1 | 2 };
  /** The slate pattern format the host draws (Phase 9 PD3); absent on a host built before it. */
  readonly slate?: { readonly version: 1 };
}

export interface EditorSize { readonly width: number; readonly height: number; readonly contentScale: number }

/** The `window.info` result. Sizes and scales only, never a position. */
export interface EditorInfo {
  readonly open: boolean;
  readonly visible: boolean;
  readonly width: number;
  readonly height: number;
  readonly contentScale: number;
  readonly contentScaleSupported: boolean;
  readonly canResize: boolean;
  readonly offeredMonitorScale: number | null;
}

/** `host.log`'s `params`: `fields` is closed per event (plan section 3.5, section 4). */
export type HostLogParams = { readonly thread: string } & (
  | { readonly event: 'load'; readonly fields: { readonly path: string; readonly classId: string; readonly result: number } }
  | { readonly event: 'unload'; readonly fields: { readonly steps: readonly HostStep[] } }
  | { readonly event: 'start'; readonly fields: { readonly run: number; readonly startSample: SampleCount; readonly wavPath: string } }
  | { readonly event: 'stop'; readonly fields: { readonly run: number; readonly blocks: number; readonly frames: number } }
  | { readonly event: 'restart'; readonly fields: { readonly flags: number; readonly named: readonly string[] } }
  | { readonly event: 'editor_open'; readonly fields: EditorSize }
  | { readonly event: 'editor_close'; readonly fields: { readonly byUser: boolean } }
  | { readonly event: 'monitor_scale_offer'; readonly fields: { readonly offeredDpi: number; readonly offeredScale: number } }
  | { readonly event: 'resize_view'; readonly fields: { readonly width: number; readonly height: number; readonly accepted: boolean } }
  | { readonly event: 'dump_reread'; readonly fields: { readonly count: number } }
  | { readonly event: 'shutdown'; readonly fields: { readonly reason: string } }
);

/** A host notification (plan PD3, section 3.5), keyed by `method`. */
export type HostEvent =
  | { readonly method: 'host.ready'; readonly params: { readonly hostVersion: string; readonly pid: number; readonly capabilities: HostCapabilities } }
  | {
      readonly method: 'host.heartbeat';
      readonly params: {
        readonly seq: number;
        readonly nowNs: string;
        readonly audioBlock: string;
        readonly uiPumpNs: string;
        readonly uiBusyWith: { readonly method: string; readonly id: number; readonly startedNs: string } | null;
      };
    }
  | { readonly method: 'host.log'; readonly params: HostLogParams }
  | {
      readonly method: 'schedule.applied';
      readonly params: {
        readonly uploadId: number;
        readonly applied: number;
        readonly dropped: number;
        readonly firstAppliedSample: SampleCount | null;
        readonly lastAppliedSample: SampleCount | null;
        readonly mismatches: number;
        readonly completedTransitions: readonly number[];
        readonly final: boolean;
      };
    }
  | {
      readonly method: 'plugin.edit';
      readonly params: {
        readonly phase: 'begin' | 'perform' | 'end';
        readonly id: number;
        readonly value?: number;
        readonly thread: string;
        readonly origin: 'plugin';
      };
    }
  | { readonly method: 'plugin.restart'; readonly params: { readonly flags: number; readonly named: readonly string[]; readonly unhandled: readonly number[] } }
  | { readonly method: 'editor.closed'; readonly params: { readonly byUser: boolean } }
  | { readonly method: 'host.error'; readonly params: { readonly name: string; readonly message: string } }
  | { readonly method: 'host.exiting'; readonly params: { readonly reason: 'shutdown' | 'stdin_closed' | 'framing_error' } }
  | { readonly method: 'slate.drawn'; readonly params: SlateDrawn }
  /** The plugin's presentation events in order; `dropped` counts events lost before this notification. */
  | {
      readonly method: 'presentation.events';
      readonly params: { readonly events: readonly PresentationEvent[]; readonly dropped?: number };
    };

/** The rung-1 window calls the `PresentationAdapter` delegates to (plan section 3.22). */
export interface HostPresentationPort {
  /** The session's marked settings directory (`APPDATA` and `USERPROFILE` of the host), where the zoom seed lives. */
  readonly sessionDir: string;
  openEditor(title: string): Promise<EditorSize>;
  closeEditor(): Promise<void>;
  focus(): Promise<{ readonly visible: boolean; readonly foreground: boolean }>;
  setContentScale(f: number): Promise<EditorSize>;
  setSize(w: number, h: number): Promise<{ readonly width: number; readonly height: number; readonly accepted: boolean }>;
  info(): Promise<EditorInfo>;
  setTheme(theme: string): Promise<never>;
}

/** FR-091's six outcomes. */
export type HostSessionOutcome = 'stopped' | 'crashed' | 'hung' | 'killed' | 'refused' | 'version_mismatch';

/** `host-session.json` (plan section 4, `urn:krate-demo:host-session:v1`; FR-090). */
export interface HostSessionRecord {
  readonly schemaVersion: 1;
  readonly hostExe: string;
  readonly hostSha256: string;
  readonly modulePath: string;
  readonly protocol: number;
  readonly startedAt: string;
  readonly endedAt: string;
  readonly outcome: HostSessionOutcome;
  readonly exit: { readonly code: number | null; readonly signal: string | null };
  readonly ok: boolean;
  readonly failures: readonly { readonly name: 'wav_ring_overflow' | 'mirror_overflow'; readonly count: number }[];
  readonly hostLog: string;
  readonly protocolLog: string;
  readonly runs: readonly { readonly wavPath: string; readonly frames: number }[];
  readonly lastStats: ProcessStats | null;
  readonly lastPanicReleased: readonly NoteRef[];
  readonly seeds: readonly { readonly relativePath: string; readonly sha256Before: string; readonly sha256After: string }[];
  readonly wavMayBeTruncated: boolean;
  readonly sessionStartEpochSeconds?: number;
  /** Required for every outcome the adapter caused: `version_mismatch`, `hung`, `killed` (PD14). */
  readonly endReason?: string;
}

export interface HostOutcome {
  readonly outcome: HostSessionOutcome;
  readonly recordPath: string;
  readonly record: HostSessionRecord;
}
