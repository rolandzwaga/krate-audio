// The quality phase (specs/krate-demo-phase7/plan.md section 3.11, PD7; spec FR-031, FR-032, DS19): warnings only,
// none blocks. It reads only the segments that resolved (PD8); a finding's `value` is the member at its path (FR-042).
// The two rules of the narration wait: specs/krate-demo-phase22/plan.md section 3.2.

import type { CatalogIndex } from './catalog.ts';
import { IN_DEPTH_TYPES } from './demo-types.ts';
import { finding } from './findings.ts';
import type { Finding } from './findings.ts';
import { LIMITS } from './limits.ts';
import { comparePointers, pointer, resolvePointer } from './pointer.ts';
import type { RuleId } from './rules.ts';
import { hasUsedNarrationWait, narrationWaitOf } from './timeline.ts';
import type { ResolvedSegment, ResolvedTransition } from './timeline.ts';
import type { DemoFile, NarrationEntry } from './types.ts';

const ms = (n: number): string => `${String(n)} ms`;

/** FR-036: a finding with a controller brings its own hint, because an event of a `play_events` moves by its `timeMs`. */
const CONTROLLER_SPREAD_HINT =
  'Spread the changes out with `wait` actions, or with later `timeMs` values in a `play_events`, so a listener can follow each one.';

/** PD7: a change `[s, e]` is heard when a note sounds in `[s - audibleWindowMs, e + audibleWindowMs]`. */
function heard(segment: ResolvedSegment, change: ResolvedTransition): boolean {
  const w = LIMITS.audibleWindowMs;
  return segment.notes.some((n) => n.onMs <= change.endMs + w && n.soundsUntilMs >= change.startMs - w);
}

export function qualityFindings(doc: DemoFile, segments: readonly ResolvedSegment[], catalog: CatalogIndex): readonly Finding[] {
  const out: Finding[] = [];
  const emitted = new Set<string>();
  const emit = (rule: RuleId, path: string, description: string, message: string, fixHint?: string): void => {
    const key = `${rule} ${path}`;
    if (emitted.has(key)) return;
    emitted.add(key);
    out.push(finding(rule, path, {
      value: resolvePointer(doc, path).value, allowed: { description }, message, ...(fixHint === undefined ? {} : { fixHint }),
    }));
  };

  for (const segment of segments) {
    const changes = segment.transitions; // the entry is applied before capture: not a change (DS15)

    // too_many_simultaneous_changes (PD7): each change is a closed interval [s, e]; a window [w, w + 500) holds it when
    // s < w + 500 && e >= w. The distinct count is maximal at some w equal to a change's end, so every e_j is tried;
    // in file order, the change that brings the fifth distinct item is the finding's path. An item is a parameter or the
    // target of a controller (specs/krate-demo-phase25/plan.md section 3.12); without a controller the texts stay.
    const items = [
      ...changes.map((c) => ({ ...c, key: c.parameterId, isController: false })),
      ...segment.controllers.map((c) => ({ ...c, key: `controller target ${String(c.target)}`, isController: true })),
    ].sort((a, b) => comparePointers(a.path, b.path));
    for (const j of items) {
      const w = j.endMs;
      const distinct = new Set<string>();
      let anyController = false;
      for (const c of items) {
        if (!(c.startMs < w + LIMITS.simultaneousWindowMs && c.endMs >= w) || distinct.has(c.key)) continue;
        distinct.add(c.key);
        anyController ||= c.isController;
        if (distinct.size === LIMITS.simultaneousParametersMax + 1) {
          emit('too_many_simultaneous_changes', c.path,
            `at most ${String(LIMITS.simultaneousParametersMax)} distinct parameters${anyController ? ' and controllers' : ''} `
              + `changing within any ${ms(LIMITS.simultaneousWindowMs)} window`,
            `${[...distinct].join(', ')} all change within ${ms(LIMITS.simultaneousWindowMs)} from ${ms(w)}`,
            anyController ? CONTROLLER_SPREAD_HINT : undefined);
          break;
        }
      }
    }

    // change_not_heard (DS19, PD7).
    for (const c of changes) {
      if (heard(segment, c)) continue;
      emit('change_not_heard', c.path,
        `a note sounding between ${ms(c.startMs - LIMITS.audibleWindowMs)} and ${ms(c.endMs + LIMITS.audibleWindowMs)}`,
        `no note sounds within ${ms(LIMITS.audibleWindowMs)} of the ${c.kind} of ${c.parameterId} `
          + `(${ms(c.startMs)} to ${ms(c.endMs)})`);
    }

    // feature_not_demonstrated (DS19): an unknown feature is the references family's `unknown_feature`.
    doc.segments[segment.index]?.featureIds?.forEach((featureId, k) => {
      const feature = catalog.features.get(featureId);
      if (feature === undefined) return;
      const related = changes.filter((c) => feature.relatedParameterIds.includes(c.parameterId));
      if (related.some((c) => heard(segment, c))) return;
      emit('feature_not_demonstrated', pointer('segments', segment.index, 'featureIds', k),
        `a change of one of ${feature.relatedParameterIds.join(', ')} while a note sounds within `
          + ms(LIMITS.audibleWindowMs),
        related.length === 0
          ? `segment ${segment.id} names ${featureId} but changes none of ${feature.relatedParameterIds.join(', ')}`
          : `segment ${segment.id} changes ${featureId}'s parameters, but no note sounds within `
            + `${ms(LIMITS.audibleWindowMs)} of any of those changes`);
    });
  }

  // narration_wait_missing (krate-demo-phase22 FR-019): only when every segment resolved.
  if (doc.demoType !== undefined && IN_DEPTH_TYPES.has(doc.demoType) && segments.length > 0
    && segments.length === doc.segments.length && !segments.some(hasUsedNarrationWait)) {
    emit('narration_wait_missing', '/demoType',
      'at least one segment with a `wait` that has `"untilNarrationEnds": true` and a note after it',
      `a ${doc.demoType} talks first and then lets the viewer listen, but in no segment does a note start after a `
        + '`wait` with `"untilNarrationEnds": true`');
  }

  // narration_wait_too_short (krate-demo-phase22 FR-012): the time to the end of the segment's first narration wait.
  // narration_overruns_segment (DS19): the time to the next resolved segment's start; the last one's own duration.
  // An entry is read only when it names a resolved segment and its estimate is a number; a `narration` that is not an
  // array is the schema's finding (PD8).
  const narration = (Array.isArray(doc.narration) ? doc.narration : []) as readonly NarrationEntry[];
  narration.forEach((entry, j) => {
    const k = segments.findIndex((s) => s.id === entry.demoSegmentId);
    const segment = segments[k];
    if (segment === undefined || !Number.isFinite(entry.estimatedDurationMs)) return;
    const wait = narrationWaitOf(segment);
    if (wait !== undefined && entry.estimatedDurationMs > wait.endMs) {
      const waitPath = pointer('segments', segment.index, 'actions', wait.actionIndex);
      emit('narration_wait_too_short', pointer('narration', j, 'estimatedDurationMs'),
        `at most ${ms(wait.endMs)}, from segment ${segment.id}'s start to the end of the wait at ${waitPath}`,
        `the narration ${entry.id} is estimated at ${ms(entry.estimatedDurationMs)}, but the wait at ${waitPath}, which lasts `
          + `until the voice has ended, is over at ${ms(wait.endMs)}`);
    }
    const next = segments[k + 1];
    const available = next === undefined ? segment.durationMs : next.startTimeMs - segment.startTimeMs;
    if (entry.estimatedDurationMs <= available) return;
    emit('narration_overruns_segment', pointer('narration', j, 'estimatedDurationMs'),
      next === undefined
        ? `at most ${ms(available)}, the duration of segment ${segment.id}`
        : `at most ${ms(available)}, from segment ${segment.id}'s start to segment ${next.id}'s start`,
      `the narration ${entry.id} is estimated at ${ms(entry.estimatedDurationMs)}, longer than the ${ms(available)} `
        + `segment ${segment.id} has`);
  });

  return out;
}
