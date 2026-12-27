// The capture controller's types (specs/krate-demo-phase9/plan.md section 3.2; PD4). `CaptureRecord` is the TypeScript
// form of `contracts/capture/capture-record.schema.json` (plan section 4.1), written out member by member: each `$defs`
// entry is its own interface below, and a member the plan marks nullable is `| null`.

import type { HostAdapter } from '../host/index.ts';
import type { ProcessConfiguration } from '../host/types.ts';

/** FR-053's closed list of take-ending categories (26 names). */
export type FailureCategory =
  | 'recorder_unavailable' | 'host_not_realtime' | 'size_mismatch'
  | 'window_off_output' | 'settle_too_short' | 'slate_unsupported' | 'window_not_visible' | 'recorder_start_timeout'
  | 'recorder_exited' | 'recorder_stalled' | 'recorder_killed' | 'frames_dropped' | 'slate_not_found' | 'slate_late'
  | 'content_uniform' | 'audio_invalid' | 'audio_clipped' | 'output_unreadable' | 'duration_implausible'
  | 'latency_drift' | 'window_closed' | 'window_resized' | 'window_moved' | 'ui_not_updating' | 'host_failed' | 'aborted';
/** The checks in FR-053's run order. */
export type CheckName = 'preflight' | 'start' | 'recording' | 'started' | 'source' | 'audio' | 'completed' | 'readable'
  | 'duration' | 'latency' | 'not_clipped' | 'window_kept' | 'ui_updates';
export type TakeState = 'idle' | 'starting' | 'recording' | 'finishing' | 'completed' | 'failed';
/** `SHQueryUserNotificationState`'s seven states, and `unknown` for a query that failed or timed out (plan 3.6). */
export type NotificationState = 'QUNS_NOT_PRESENT' | 'QUNS_BUSY' | 'QUNS_RUNNING_D3D_FULL_SCREEN'
  | 'QUNS_PRESENTATION_MODE' | 'QUNS_ACCEPTS_NOTIFICATIONS' | 'QUNS_QUIET_TIME' | 'QUNS_APP' | 'unknown';

/** FR-020; every member but `videoSize` has a default (plan section 3.3). */
export interface CaptureConfigurationInput {
  readonly videoSize: { readonly width: number; readonly height: number };
  readonly frameRate?: number; readonly contentScale?: number;
  readonly slateLeadMs?: number; readonly holdMs?: number; readonly settleMs?: number; readonly minSettlePairs?: number;
  readonly slateMarginMs?: number; readonly uiResponseMs?: number;
  readonly startTimeoutMs?: number; readonly quitGraceMs?: number; readonly stallMs?: number; readonly hostPollMs?: number;
  readonly audioFloorDbfs?: number; readonly notificationPolicy?: 'warn';
}
export interface TakeRequest {
  /** `^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$`; names the take in the record. */
  readonly takeId: string;
  /** An open session with its editor open. */
  readonly host: HostAdapter;
  /** The title given to `editor.open` (FR-023). */
  readonly editorTitle: string;
  /** Applied by `configure()`; pacing must be `realtime` (FR-006). */
  readonly process: ProcessConfiguration;
  /** FR-010: never `process.env` implicitly. */
  readonly env: NodeJS.ProcessEnv;
  readonly paths: { readonly video: string; readonly wav: string; readonly record: string; readonly log: string };
  readonly configuration: CaptureConfigurationInput;
}
export interface TakeStarted {
  readonly takeId: string; readonly contentStartSample: number; readonly sampleRate: number; readonly blockSize: number;
}
export interface TakeContent {
  readonly contentEndSample: number;
  readonly markers: readonly { readonly path: string; readonly marker: string; readonly sample: number }[];
  readonly audibleIntervals: readonly { readonly startSample: number; readonly endSample: number }[];
  /** Set when the run configuration's audibleWindowMs is 0 and the segment has a note: it must be heard once (Phase 18 FR-024). */
  readonly soundExpected?: true;
  readonly visibleChanges: readonly { readonly sample: number; readonly label?: string }[];
  /** The time after the content in which elements were measured; no member of the record (krate-demo-phase23 FR-025). */
  readonly measuring?: SampleRange;
}
export interface CaptureStatus {
  readonly state: TakeState; readonly frames: number; readonly dropFrames: number; readonly dupFrames: number;
  readonly errors: readonly { readonly category: FailureCategory; readonly message: string }[];
}
export type CaptureEvent =
  | { readonly type: 'state'; readonly state: TakeState; readonly atMs: number }
  | { readonly type: 'progress'; readonly frames: number; readonly dropFrames: number; readonly dupFrames: number }
  | { readonly type: 'failure'; readonly category: FailureCategory; readonly message: string };
export type PreflightResult =
  | { readonly ok: true; readonly ffmpeg: string; readonly ffprobe: string; readonly ffmpegVersion: string;
      readonly ffprobeVersion: string; readonly notificationState: NotificationState;
      readonly warnings: readonly { readonly name: 'notifications_not_suppressed'; readonly message: string }[] }
  | { readonly ok: false; readonly category: 'recorder_unavailable'; readonly message: string };

// ---- CaptureRecord (plan section 4.1) --------------------------------------------------------------------------------

/** `$defs/failure`. */
export interface RecordFailure {
  readonly check: CheckName; readonly category: FailureCategory; readonly message: string;
}
/** `$defs/warning`. */
export interface RecordWarning {
  readonly name: 'notifications_not_suppressed'; readonly message: string;
}
/** `$defs/configuration`: plan section 3.3's members, every default resolved. */
export interface RecordConfiguration {
  readonly videoSize: { readonly width: number; readonly height: number };
  readonly frameRate: number; readonly contentScale: number;
  readonly slateLeadMs: number; readonly holdMs: number; readonly settleMs: number; readonly minSettlePairs: number;
  readonly slateMarginMs: number; readonly uiResponseMs: number;
  readonly startTimeoutMs: number; readonly quitGraceMs: number; readonly stallMs: number; readonly hostPollMs: number;
  readonly audioFloorDbfs: number; readonly notificationPolicy: 'warn';
}
/** `$defs/bars`: the fixed verification bars (plan section 3.3, amendment A-9). */
export interface RecordBars {
  readonly maxDropRatio: number; readonly durationTolerance: number; readonly residualMs: number;
  readonly rmsWindowMs: number; readonly uniformTolerance: number; readonly changeTolerance: number;
  readonly purity: number;
}
/** `$defs/tools`. */
export interface RecordTools {
  readonly ffmpeg: { readonly path: string; readonly version: string };
  readonly ffprobe: { readonly path: string; readonly version: string };
}
/** One item of `$defs/recorder`'s `args`: a literal argument (never an offset), or the `ddagrab` source without its
 *  offsets (DS9, FR-051). */
export type RecordRecorderArg =
  | { readonly arg: string }
  | { readonly source: 'ddagrab'; readonly output_idx: number; readonly framerate: number; readonly draw_mouse: number;
      readonly video_size: { readonly width: number; readonly height: number } };
/** `$defs/recorder`. `exitCode` is Node's exit code, null when the process ended by a signal or never ran. */
export interface RecordRecorder {
  readonly args: readonly RecordRecorderArg[]; readonly startDelayMs: number; readonly exitCode: number | null;
  readonly killed: boolean; readonly progressEnded: boolean; readonly frames: number; readonly dropFrames: number;
  readonly dupFrames: number; readonly reports: number;
}
/** `$defs/host`. */
export interface RecordHost {
  readonly pacing: 'realtime' | 'unpaced'; readonly sampleRate: number; readonly blockSize: number;
  readonly channels: 'stereo' | 'mono'; readonly hostVersion: string; readonly slateVersion: number;
  readonly sessionRecord: string | null;
}
/** One file of `$defs/files`. */
export interface RecordFile {
  readonly path: string; readonly bytes: number; readonly sha256: string;
}
/** `$defs/files`. */
export interface RecordFiles {
  readonly video: RecordFile | null; readonly wav: RecordFile | null; readonly log: string;
}
/** `$defs/sampleRange`. */
export interface SampleRange {
  readonly startSample: number; readonly endSample: number;
}
/**
 * `$defs/slate`. A slate the host reported `ok: false` has no `drawnSample` (PD3) and is never found in the video, so
 * the drawn, removed, frame and offset members are null for it; `hostReason` is that report's reason (A-10).
 */
export interface RecordSlate {
  readonly slateId: number; readonly scheduledSample: number;
  readonly drawnSample: number | null; readonly removedSample: number | null;
  readonly firstFrame: number | null; readonly firstFrameMs: number | null;
  readonly lastFrame: number | null; readonly lastFrameMs: number | null;
  readonly consecutiveFrames: number; readonly offsetMs: number | null;
  readonly size: { readonly width: number; readonly height: number } | null;
  readonly hostReason: string | null;
}
/** `$defs/latency`. */
export interface RecordLatency {
  readonly preRollOffsetMs: number; readonly postRollOffsetMs: number; readonly residualMs: number;
}
/** `$defs/marker`. */
export interface RecordMarker {
  readonly path: string; readonly marker: string; readonly sample: number; readonly videoMs: number;
  readonly frameIndex: number;
}
/** `$defs/check`; `measured` and `bar` are closed objects per check name in the schema. */
export interface RecordCheck {
  readonly name: CheckName; readonly pass: boolean; readonly category: FailureCategory | null;
  readonly message: string; readonly measured: Readonly<Record<string, unknown>>;
  readonly bar: Readonly<Record<string, unknown>>;
}
/** `$defs/audio`; `peak` holds one value per channel. */
export interface RecordAudio {
  readonly peak: readonly number[]; readonly rmsDbfs: number; readonly frames: number; readonly sampleRate: number;
  readonly channels: number;
}

/** The capture record, `urn:krate-demo:capture-record:v1` (FR-060). */
export interface CaptureRecord {
  readonly schemaVersion: 1;
  readonly takeId: string;
  readonly outcome: 'completed' | 'failed';
  readonly category: FailureCategory | null;
  readonly failures: readonly RecordFailure[];
  readonly warnings: readonly RecordWarning[];
  readonly configuration: RecordConfiguration;
  readonly bars: RecordBars;
  readonly tools: RecordTools;
  readonly recorder: RecordRecorder;
  readonly host: RecordHost;
  readonly files: RecordFiles;
  readonly content: SampleRange | null;
  readonly slates: { readonly preRoll: RecordSlate | null; readonly postRoll: RecordSlate | null };
  readonly latency: RecordLatency | null;
  readonly markers: readonly RecordMarker[];
  readonly checks: readonly RecordCheck[];
  readonly audio: RecordAudio | null;
  readonly notificationState: NotificationState;
  readonly outputIdx: number | null;
}
