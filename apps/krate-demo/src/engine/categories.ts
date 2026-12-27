// The error model (specs/krate-demo-phase10/spec.md DS6, DS7, FR-039, FR-072; plan section 3.9, Q1 and Q2 as ruled
// 2026-12-19): exactly one category per failure, the retry class of every capture category, the session outcome to
// `host_failed` reason, and the run's exit code by precedence. Pure. Signatures frozen by tasks.md T002; bodies by T012.

import type { FailureCategory, RecordWarning } from '../capture/types.ts';
import type { ContractErrorCode } from '../host/presentation-types.ts';
import type { HostSessionOutcome } from '../host/types.ts';

/** The capture categories a take refuses with before recording, each run-ending as `precondition_failed` (DS7). */
export type ConfigurationCategory = 'recorder_unavailable' | 'host_not_realtime' | 'size_mismatch'
  | 'window_off_output' | 'settle_too_short' | 'slate_unsupported';
export type PreconditionReason = 'input_not_current' | 'plugin_build_changed' | 'bundle_missing' | 'host_start_failed'
  | 'lock_held' | 'demo_file_changed' | ConfigurationCategory;
export type HostFailedReason = 'crashed' | 'hung' | 'killed';
/** The place of an element could not be read from the recording (specs/krate-demo-phase23/spec.md FR-028). The engine's
 * own reason of `capture_failed`: the capture record does not know it. */
type MeasureFailedReason = 'element_not_measured';
/** DS6's names; `engine_defect` by the Q1 ruling of 2026-12-19. */
export type RunCategory = 'validation_failed' | 'precondition_failed' | 'entry_state_failed' | 'action_failed'
  | 'capture_failed' | 'host_failed' | 'editor_unavailable' | 'artifact_write_failed' | 'engine_defect' | 'aborted'
  | 'interrupted';

/** What ended the run before or between segments (plan section 3.9's run-level rows); segments add their own. */
export type RunStop =
  | { readonly kind: 'precondition'; readonly reason: PreconditionReason }
  | { readonly kind: 'validation' }
  | { readonly kind: 'failed'; readonly category: 'artifact_write_failed' | 'engine_defect' }
  | { readonly kind: 'aborted' };

interface FailureAt {
  readonly path: string;
  readonly message: string;
  /** Of a presentation step or action (specs/krate-demo-phase12/plan.md section 3.13): what the retry is judged by. */
  readonly contractError?: { readonly code: ContractErrorCode; readonly reason?: string };
  /** The file's action, or the contract operation an initial step ran. */
  readonly presentation?: { readonly action: string; readonly elementId?: string };
}

export type SegmentFailure =
  | ({ readonly category: 'precondition_failed'; readonly reason: PreconditionReason } & FailureAt)
  | ({ readonly category: 'capture_failed';
      readonly reason: Exclude<FailureCategory, ConfigurationCategory | 'host_failed' | 'aborted'>
        | MeasureFailedReason } & FailureAt)
  | ({ readonly category: 'host_failed'; readonly reason: HostFailedReason } & FailureAt)
  | ({ readonly category: 'editor_unavailable'; readonly reason: 'open' | 'close' } & FailureAt)
  | ({ readonly category: 'entry_state_failed' | 'action_failed' | 'artifact_write_failed' | 'engine_defect' | 'aborted' }
      & FailureAt);

export type RetryClass = 'retried' | 'never_retried' | 'configuration' | 'mapped';

/**
 * The closed list of warning names (plan section 4.4, last paragraph): the engine's own and the capture record's
 * (`contracts/capture/capture-record.schema.json` `$defs/warning`). `narration_does_not_fit` is
 * specs/krate-demo-phase14/spec.md FR-022, the four `presentation_*` names are specs/krate-demo-phase12/plan.md PD12.
 */
export type WarningName = 'editor_unavailable_close' | 'listener_failed'
  | 'recovered_lock_without_record' | 'promotion_rollback_failed' | 'narration_does_not_fit'
  | 'presentation_changed_unexpectedly' | 'presentation_schema_differs' | 'presentation_reset_failed'
  | 'presentation_events_dropped' | RecordWarning['name'];
export type Warning = { readonly name: WarningName; readonly message: string; readonly segmentId: string | null };

/** DS7's four classes, one entry per capture category (a mapped type: a new category fails typecheck). */
export const CAPTURE_CATEGORY_CLASS: { readonly [K in FailureCategory]: RetryClass } = {
  recorder_unavailable: 'configuration',
  host_not_realtime: 'configuration',
  size_mismatch: 'configuration',
  window_off_output: 'configuration',
  settle_too_short: 'configuration',
  slate_unsupported: 'configuration',
  window_not_visible: 'retried',
  recorder_start_timeout: 'retried',
  recorder_exited: 'retried',
  recorder_stalled: 'retried',
  recorder_killed: 'retried',
  frames_dropped: 'retried',
  slate_not_found: 'retried',
  slate_late: 'retried',
  content_uniform: 'retried',
  audio_invalid: 'never_retried',
  audio_clipped: 'never_retried',
  output_unreadable: 'never_retried',
  duration_implausible: 'retried',
  latency_drift: 'retried',
  window_closed: 'never_retried',
  window_resized: 'never_retried',
  window_moved: 'never_retried',
  ui_not_updating: 'retried',
  host_failed: 'retried',
  aborted: 'mapped',
};

/**
 * A take-ending capture category as the segment's one failure (plan section 3.9, error-to-category table): a configuration
 * name is run-ending `precondition_failed(<name>)`, `host_failed` takes the session outcome (read only for it),
 * `aborted` is `aborted`, any other is `capture_failed(<name>)`. The path is `/`: the caller, which knows the segment,
 * replaces it with `/segments/<i>` and may replace the message with the record's own.
 */
export function classifyCaptureCategory(c: FailureCategory, hostOutcome: () => HostFailedReason): SegmentFailure {
  const at = { path: '/', message: `the take ended with the capture category ${c}` };
  switch (c) {
    case 'recorder_unavailable': case 'host_not_realtime': case 'size_mismatch': case 'window_off_output':
    case 'settle_too_short': case 'slate_unsupported':
      return { category: 'precondition_failed', reason: c, ...at };
    case 'host_failed':
      return { category: 'host_failed', reason: hostOutcome(), ...at };
    case 'aborted':
      return { category: 'aborted', ...at };
    default:
      return { category: 'capture_failed', reason: c, ...at };
  }
}

/**
 * `crashed` and `refused` → `crashed`; `hung` → `hung`; `killed` and `version_mismatch` → `killed` (Q2). `stopped`
 * (a session that ended without the engine asking, seen through a host-end error) is `killed` too: the true outcome stays
 * in the embedded host-session record, as for `version_mismatch`.
 */
export function classifyHostOutcome(o: HostSessionOutcome): HostFailedReason {
  switch (o) {
    case 'crashed': case 'refused': return 'crashed';
    case 'hung': return 'hung';
    case 'killed': case 'version_mismatch': case 'stopped': return 'killed';
  }
}

/**
 * `host_failed` is `retried`; `capture_failed` takes its capture class, `element_not_measured` is `retried`; `aborted`
 * is the one `mapped` category; every other category is `never_retried` (`engine_defect` by Q1; `precondition_failed` ends
 * the run before a retry is asked).
 */
export function retryClassOf(f: SegmentFailure): RetryClass {
  switch (f.category) {
    case 'host_failed': return 'retried';
    case 'capture_failed': return f.reason === 'element_not_measured' ? 'retried' : CAPTURE_CATEGORY_CLASS[f.reason];
    case 'aborted': return CAPTURE_CATEGORY_CLASS.aborted;
    default: return 'never_retried';
  }
}

/** `retry_once_per_code`: once for each contract error code of a segment. */
export type RetryVerdict = 'retry' | 'retry_once_per_code' | 'revalidate_then_retry' | 'never';

/** FR-050's reactions, one entry per contract error code (a mapped type: a new code fails typecheck). */
const CONTRACT_ERROR_VERDICT: { readonly [K in ContractErrorCode]: RetryVerdict } = {
  action_execution_failed: 'retry_once_per_code',
  operation_timeout: 'retry_once_per_code',
  editor_unavailable: 'retry_once_per_code',
  schema_revision_mismatch: 'revalidate_then_retry',
  unknown_element: 'never',
  unsupported_action: 'never',
  invalid_action_arguments: 'never',
  element_unavailable: 'never',
  operation_cancelled: 'never',
  unsupported_api_version: 'never',
};

/**
 * Whether another attempt may follow: by `contractError.code` when there is one, whatever the category, else by
 * `retryClassOf` (specs/krate-demo-phase12/plan.md section 3.13; FR-050). The caller holds the `retries` budget and the
 * codes a segment has already retried; `revalidate_then_retry` is once per segment too.
 */
export function retryVerdictOf(f: SegmentFailure): RetryVerdict {
  if (f.contractError !== undefined) return CONTRACT_ERROR_VERDICT[f.contractError.code];
  return retryClassOf(f) === 'retried' ? 'retry' : 'never';
}

/** Precedence 5, 6, 1, 4, 0 (DS6). */
export function runExitCode(r: { aborted: boolean; precondition: boolean; validationFailed: boolean;
  anyFailed: boolean }): 0 | 1 | 4 | 5 | 6 {
  if (r.aborted) return 5;
  if (r.precondition) return 6;
  if (r.validationFailed) return 1;
  if (r.anyFailed) return 4;
  return 0;
}
