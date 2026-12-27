// The narration importer's interface, types only (specs/krate-demo-phase14/plan.md section 3.1; spec FR-042, FR-043,
// FR-049). The implementation is `createNarrationImporter` (src/narration/importer.ts).

import type { ArtifactEntry, ProjectManager, StatusReport } from '../project/index.ts';
import type { HoldPointRef, SegmentHold } from '../validator/timeline.ts';
import type { DemoFile } from '../validator/types.ts';

export type VoiceState = 'current' | 'missing' | 'stale' | 'unusable';
export type FileTimingReason =
  | 'no_current_voice' | 'live_bound' | 'segment_limit' | 'timeline_limit' | 'voice_first_off';
export type SegmentFitResult = 'fits' | 'needs_rerecording' | 'does_not_fit' | 'no_voice' | 'not_recorded';

/** What an operation works on. The caller parsed the document, so no operation reads demo.json itself. */
export interface NarrationProject {
  readonly pm: ProjectManager;
  readonly demo: DemoFile;
  /** A status the caller already has; read once otherwise. */
  readonly status?: StatusReport;
}

export interface VoiceTiming {
  readonly narrationSegmentId: string; readonly demoSegmentId: string; readonly state: VoiceState;
  readonly reason?: string;                                          // for 'unusable'
  readonly sha256?: string; readonly durationMs?: number;            // only with state 'current'
}
export type VoiceTimings = ReadonlyMap<string, VoiceTiming>;         // key: demo segment ID

export interface SegmentFacts {
  readonly id: string; readonly startTimeMs: number; readonly contentMs: number;
  readonly holdPoints: readonly HoldPointRef[];                      // time order; one entry per moment
  /** The segment's first narration wait and its end in the file's timing; absent without one. */
  readonly narrationWait?: { readonly actionIndex: number; readonly endMs: number; readonly isLastAction: boolean };
}

/** The execution log's `narrationTiming` member (FR-023). */
export interface NarrationTiming {
  readonly narrationSegmentId: string; readonly voiceState: VoiceState;
  readonly voiceSha256?: string; readonly voiceDurationMs?: number;
  readonly source: 'voice' | 'file'; readonly reason?: FileTimingReason;
  readonly holdPoints: readonly HoldPointRef[];                      // exactly these two members, never `atMs`
  readonly holds: readonly SegmentHold[];
}
export interface PlannedSegment {
  readonly segmentId: string; readonly timing: NarrationTiming;
  /** Present when the live rule cannot fit the segment (FR-022). */
  readonly misfit?: { readonly neededMs: number; readonly roomMs: number; readonly limitMs: number;
    readonly limit: 'live_bound' | 'segment_limit' | 'timeline_limit' };
}

export interface FreezeHold {
  readonly marker: string | null; readonly atContentMs: number; readonly holdMs: number;
  /** Only for a freeze at a narration wait that has actions after it. */
  readonly place?: 'narration_wait';
}
export interface FitSegment {
  readonly kind: 'segment'; readonly segmentId: string; readonly startMs: number; readonly contentMs: number;
  readonly holds: readonly FreezeHold[];
  readonly narration: { readonly narrationSegmentId: string; readonly source: 'voice' | 'estimate';
    readonly startMs: number; readonly endMs: number; readonly voicePath: string | null };
  readonly voiceState: VoiceState;
  readonly result: Exclude<SegmentFitResult, 'not_recorded'>;
  readonly missingMs: number;                                        // the deficit; 0 when none
}
export interface FitGap { readonly kind: 'gap'; readonly afterSegmentId: string; readonly startMs: number; readonly lengthMs: number }
export interface NarrationFit { readonly items: readonly (FitSegment | FitGap)[]; readonly durationMs: number }

export interface Readiness {
  readonly segments: readonly { readonly segmentId: string; readonly narrationSegmentId: string;
    readonly voiceState: VoiceState; readonly result: SegmentFitResult; readonly missingMs: number;
    readonly voiceReason?: string }[];
  readonly previewAllowed: boolean; readonly missingRecordings: readonly string[];
  readonly exportRefusals: readonly string[];
}

/** FR-009's seven reasons, and `no_matching_file` for a folder that holds no candidate (FR-010). */
export type VoiceRefusalReason =
  | 'unknown_narration_segment' | 'unsupported_format' | 'ambiguous_voice_file' | 'unreadable_audio'
  | 'unsupported_channels' | 'voice_empty' | 'voice_too_long' | 'no_matching_file';
/** `fileName` is a name without a path; for `no_matching_file` it is the source folder's own name. */
export interface VoiceRefusal { readonly fileName: string; readonly reason: VoiceRefusalReason; readonly detail: string }

/** FR-013: none of them blocks the import. */
export interface VoiceWarning {
  readonly narrationSegmentId: string;
  readonly name: 'voice_at_full_scale' | 'voice_starts_late' | 'voice_ends_with_silence';
  readonly detail: string;
}

export interface ImportVoiceOptions {
  /** The folder the user's recordings are in; only ever read. */
  readonly fromDir: string;
  /** Narration IDs whose recording for an earlier text is accepted for the current one (DS13). */
  readonly confirmText: readonly string[];
  readonly env: NodeJS.ProcessEnv;
  /**
   * Called once, after the last check and before the first write. Gives the project to write through, or null when
   * nothing may be written.
   */
  readonly beginWrite: () => Promise<NarrationProject | null>;
}

export type ImportVoiceResult =
  /** At least one file was refused; nothing was written. `ignored`: file names that are no candidate (FR-009). */
  | { readonly kind: 'refused'; readonly refusals: readonly VoiceRefusal[]; readonly ignored: readonly string[] }
  /** `beginWrite` gave null; nothing was written. */
  | { readonly kind: 'not_started' }
  | { readonly kind: 'imported';
      readonly imported: readonly { readonly narrationSegmentId: string; readonly fileName: string;
        readonly durationMs: number; readonly estimatedDurationMs: number }[];
      readonly unchanged: readonly { readonly narrationSegmentId: string; readonly fileName: string }[];
      readonly skipped: readonly { readonly narrationSegmentId: string; readonly fileName: string;
        readonly reason: 'voice_recorded_for_old_text' }[];
      readonly ignored: readonly string[];                           // file names that are no candidate
      readonly warnings: readonly VoiceWarning[];
      readonly stillMissing: readonly string[];                      // narration IDs without a current voice asset
      readonly forgotten: readonly string[] }                        // removed narration IDs (FR-017)
  /** A write failed; both lists hold narration IDs (FR-015). */
  | { readonly kind: 'stopped'; readonly replaced: readonly string[]; readonly notReplaced: readonly string[];
      readonly message: string };

/**
 * Narration importer: import the supplied voice audio and fit it to the timeline (ruling S2; roadmap component table,
 * `Krate-demo-roadmap.md:262`). Built in Phase 14. Every result is plain data.
 *
 * The voice is a file the user supplies; nothing here generates one. The seven adapter aspects of the source plan, as
 * ruling S2 leaves them:
 * - Text input is the script `writeScript` exports.
 * - The accepted formats are WAV, FLAC, MP3 and M4A with one or two channels (`INPUT_FORMATS`).
 * - The length and the metadata of a voice come from the import, which measures the converted audio.
 * - The pronunciation dictionary is the plugin's pronunciation list, which the script carries.
 * - No member names a voice, a language, an accent or a speech rate: the user chooses those when recording, and a
 *   recording is always played at its own speed.
 *
 * The final timeline and `media/narration.wav` cover the demonstration only: `fit` and `buildNarrationTrack` take no
 * length for an opening title or a section card. Phase 15 shifts the picture, the narration, the subtitles and the
 * chapters together by the length of its opening title, and draws section titles in a title band of their own.
 */
export interface NarrationImporter {
  readonly component: 'narration';
  writeScript(project: NarrationProject, outDir: string): Promise<{ readonly text: string; readonly json: string }>;
  importVoice(project: NarrationProject, options: ImportVoiceOptions): Promise<ImportVoiceResult>;
  voiceTimings(project: NarrationProject): Promise<VoiceTimings>;
  planHolds(segments: readonly SegmentFacts[], voices: VoiceTimings): readonly PlannedSegment[];
  segmentResult(project: NarrationProject, segmentId: string, voices?: VoiceTimings): Promise<SegmentFitResult>;
  fit(project: NarrationProject): Promise<NarrationFit>;
  buildNarrationTrack(project: NarrationProject, fit: NarrationFit): Promise<ArtifactEntry>;
  /** The same track at the absolute path `file`; records nothing. */
  writeTrackTo(project: NarrationProject, fit: NarrationFit, file: string): Promise<void>;
  readiness(project: NarrationProject): Promise<Readiness>;
}

export type NarrationErrorName =
  | 'script_write_failed' | 'tools_missing' | 'voice_refused' | 'voice_write_failed' | 'not_recorded' | 'track_write_failed';
