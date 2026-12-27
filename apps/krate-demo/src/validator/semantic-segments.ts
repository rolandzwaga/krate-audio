// Cross-segment rules and durations (spec FR-026, FR-027, DS11, DS15; plan section 3.10, PD8).
// One of the seven semantic rule families behind semantic.ts (specs/krate-demo-phase7/tasks.md correction 1).

import { finding } from './findings.ts';
import type { Finding } from './findings.ts';
import type { FamilyInput } from './semantic-input.ts';
import { LIMITS } from './limits.ts';
import { pointer, resolvePointer } from './pointer.ts';

const ms = (n: number): string => `${String(n)} ms`;

/** The DS15 duration member of one action, with its limits; none for an action without one. */
function actionDuration(action: unknown): { member: string; min: number; max: number; what: string } | undefined {
  if (typeof action !== 'object' || action === null) return undefined;
  const a = action as Record<string, unknown>;
  switch (a.type) {
    case 'wait': return { member: 'durationMs', min: LIMITS.waitMsMin, max: LIMITS.waitMsMax, what: 'the wait' };
    case 'set_parameter':
      return a.rampDurationMs === undefined ? undefined
        : { member: 'rampDurationMs', min: LIMITS.rampDurationMsMin, max: LIMITS.rampDurationMsMax, what: 'the ramp' };
    case 'sweep_parameter':
      return { member: 'durationMs', min: LIMITS.sweepDurationMsMin, max: LIMITS.sweepDurationMsMax, what: 'the sweep' };
    case 'midi':
      if (a.action === 'play_note' || a.action === 'play_chord') {
        return { member: 'durationMs', min: LIMITS.noteDurationMsMin, max: LIMITS.noteDurationMsMax, what: `the ${a.action}` };
      }
      // A controller's ramp has the limits of a parameter's (specs/krate-demo-phase25/spec.md FR-030).
      return a.rampDurationMs === undefined ? undefined
        : { member: 'rampDurationMs', min: LIMITS.rampDurationMsMin, max: LIMITS.rampDurationMsMax, what: 'the ramp' };
    default: return undefined;
  }
}

/**
 * Element rules (PD8): each structurally valid action's DS15 duration, and `targetDurationMs`. Cross-segment rules on
 * the segments that resolved, in file order (DS11): `segments_out_of_order`, `segments_overlap`, each segment's
 * duration (the cursor's final value), the run's duration (the last resolved segment's start plus its duration) and
 * `run_differs_from_target`. Paths per tasks.md correction 13; `value` is the member at the path.
 */
export function segmentFindings(input: FamilyInput): readonly Finding[] {
  const { doc, segments, valid } = input;
  const out: Finding[] = [];
  const outside = (n: number, min: number, max: number): boolean => n < min || n > max;
  const emit = (rule: 'duration_out_of_limits' | 'segments_out_of_order' | 'segments_overlap' | 'run_differs_from_target',
    path: string, allowed: { min: number; max: number } | { description: string }, message: string): void => {
    out.push(finding(rule, path, { value: resolvePointer(doc, path).value, allowed, message }));
  };

  // Action durations.
  const sources: unknown = doc.segments;
  if (Array.isArray(sources)) {
    sources.forEach((segment: unknown, i) => {
      const actions = typeof segment === 'object' && segment !== null ? (segment as Record<string, unknown>).actions : undefined;
      if (!Array.isArray(actions)) return;
      actions.forEach((action: unknown, j) => {
        const actionPath = pointer('segments', i, 'actions', j);
        const limit = actionDuration(action);
        if (limit === undefined || !valid(actionPath)) return;
        const value = (action as Record<string, unknown>)[limit.member];
        if (typeof value !== 'number' || !outside(value, limit.min, limit.max)) return;
        emit('duration_out_of_limits', `${actionPath}/${limit.member}`, { min: limit.min, max: limit.max },
          `${limit.what}'s ${limit.member} is ${ms(value)}, outside ${ms(limit.min)} to ${ms(limit.max)}`);
      });
    });
  }

  // targetDurationMs.
  const target: unknown = doc.targetDurationMs;
  const targetValid = typeof target === 'number' && valid('/targetDurationMs');
  const targetInLimits = targetValid && !outside(target, LIMITS.targetDurationMsMin, LIMITS.targetDurationMsMax);
  if (targetValid && !targetInLimits) {
    emit('duration_out_of_limits', '/targetDurationMs', { min: LIMITS.targetDurationMsMin, max: LIMITS.targetDurationMsMax },
      `targetDurationMs is ${ms(target)}, outside ${ms(LIMITS.targetDurationMsMin)} to ${ms(LIMITS.targetDurationMsMax)}`);
  }

  // Segment order, overlap and duration (DS11, DS15).
  segments.forEach((s, k) => {
    if (outside(s.durationMs, LIMITS.segmentDurationMsMin, LIMITS.segmentDurationMsMax)) {
      emit('duration_out_of_limits', pointer('segments', s.index, 'id'),
        { min: LIMITS.segmentDurationMsMin, max: LIMITS.segmentDurationMsMax },
        `segment ${s.id} lasts ${ms(s.durationMs)} (the sum of its waits), outside ${ms(LIMITS.segmentDurationMsMin)} `
          + `to ${ms(LIMITS.segmentDurationMsMax)}`);
    }
    const previous = segments[k - 1];
    if (previous === undefined) return;
    const startPath = pointer('segments', s.index, 'startTimeMs');
    const previousEnd = previous.startTimeMs + previous.durationMs;
    if (s.startTimeMs < previous.startTimeMs) {
      emit('segments_out_of_order', startPath, { description: `a startTimeMs at or after ${ms(previousEnd)}` },
        `segment ${s.id} starts at ${ms(s.startTimeMs)}, before segment ${previous.id} listed above it, which starts at `
          + ms(previous.startTimeMs));
    } else if (s.startTimeMs < previousEnd) {
      emit('segments_overlap', startPath, { description: `a startTimeMs at or after ${ms(previousEnd)}` },
        `segment ${s.id} starts at ${ms(s.startTimeMs)}, before segment ${previous.id} ends at ${ms(previousEnd)} `
          + `(its start ${ms(previous.startTimeMs)} plus its duration ${ms(previous.durationMs)})`);
    }
  });

  // The run's duration (DS11) and its distance from the target.
  const last = segments[segments.length - 1];
  if (last === undefined) return out;
  const run = last.startTimeMs + last.durationMs;
  if (run > LIMITS.runDurationMsMax) {
    emit('duration_out_of_limits', pointer('segments', last.index, 'startTimeMs'), { min: 0, max: LIMITS.runDurationMsMax },
      `the run lasts ${ms(run)} (segment ${last.id}'s start ${ms(last.startTimeMs)} plus its duration `
        + `${ms(last.durationMs)}), over ${ms(LIMITS.runDurationMsMax)}`);
  }
  // Integer arithmetic, so exactly runDiffersFromTargetPercent is no warning. An out-of-limits target already has its
  // error at the same path.
  if (targetInLimits && Math.abs(run - target) * 100 > LIMITS.runDiffersFromTargetPercent * target) {
    emit('run_differs_from_target', '/targetDurationMs',
      { description: `a run within ${String(LIMITS.runDiffersFromTargetPercent)} % of targetDurationMs, ${ms(target)}` },
      `the run lasts ${ms(run)}, which differs from targetDurationMs ${ms(target)} by more than `
        + `${String(LIMITS.runDiffersFromTargetPercent)} %`);
  }
  return out;
}
