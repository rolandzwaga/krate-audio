// The failed-action outcome (specs/krate-demo-phase7/plan.md section 3.16; spec DS9, FR-054): every segment runs from
// its own entry state; a failed segment attempts through the failed index, the later indices are not run and its
// recording is not usable.

import { comparePointers } from '../validator/pointer.ts';
import type { RunTimeFinding } from '../validator/findings.ts';
import type { CompiledDemo } from './compile.ts';

export interface SegmentOutcome {
  readonly id: string; readonly runs: true; readonly failedActionIndex?: number;
  readonly notRunActionIndices: readonly number[]; readonly recordingUsable: boolean;
}
export interface FailureOutcome {
  readonly status: 'completed' | 'failed'; readonly segments: readonly SegmentOutcome[];
  readonly cleanup: { readonly releaseNotes: true; readonly resetPresentationState: true };
  readonly findings: readonly RunTimeFinding[]; // ruleId 'action_failed' (run-time, outside the registry), one per path
}

/** An action's pointer, canonical indices only (RFC 6901 section 4). */
const ACTION_PATH = /^\/segments\/(0|[1-9][0-9]*)\/actions\/(0|[1-9][0-9]*)$/;

/**
 * DS9 as a pure function: no I/O, no host, deterministic. Each path names an action that failed at run time; its
 * segment stops there (the failed action is the last one attempted), cleanup releases every note and resets the
 * presentation state, the segment's recording is not usable, and later segments still run, each from its own entry
 * state (DS5). The run is `failed` when any path is given, with one `action_failed` finding per path in pointer order.
 *
 * A path that is not `/segments/<i>/actions/<j>` of `compiled`, or that names a second action of a segment that
 * already stopped (that action never ran), throws `RangeError`: a Phase 10 defect. Phase 10 also defines what happens
 * when a segment's entry state cannot be applied (R10); such a failure has no action path and is not taken here.
 */
export function failureOutcome(compiled: CompiledDemo, failedActionPaths: readonly string[]): FailureOutcome {
  const failedAt = new Map<number, number>();
  for (const path of failedActionPaths) {
    const m = ACTION_PATH.exec(path);
    const at = Number(m?.[1]);
    const seg = m === null ? undefined : compiled.segments[at];
    const action = Number(m?.[2]);
    if (seg === undefined || !(action < seg.actionCount)) {
      throw new RangeError(`failureOutcome: ${JSON.stringify(path)} is not an action of the compiled demo`);
    }
    if (failedAt.has(at)) {
      throw new RangeError(`failureOutcome: segment ${String(at)} already stopped at an earlier failure; ${path} never ran`);
    }
    failedAt.set(at, action);
  }

  const segments = compiled.segments.map((seg, at): SegmentOutcome => {
    const failed = failedAt.get(at);
    if (failed === undefined) return { id: seg.id, runs: true, notRunActionIndices: [], recordingUsable: true };
    const notRun = Array.from({ length: seg.actionCount - failed - 1 }, (_, k) => failed + 1 + k);
    return { id: seg.id, runs: true, failedActionIndex: failed, notRunActionIndices: notRun, recordingUsable: false };
  });

  const findings = [...failedActionPaths].sort(comparePointers).map((path): RunTimeFinding => ({
    ruleId: 'action_failed', severity: 'error', path,
    allowed: { description: 'the action completes at run time (a timed action within its settle time)' },
    fixHint: 'Check that the action\'s target exists in this plugin build and that its settle time is long enough; '
      + 'the segment\'s later actions did not run and its recording is not usable, so replay the run.',
    message: `The action at ${path} failed at run time; its segment stopped there and its recording is not usable.`,
  }));

  return {
    status: failedActionPaths.length > 0 ? 'failed' : 'completed',
    segments,
    cleanup: { releaseNotes: true, resetPresentationState: true },
    findings,
  };
}
