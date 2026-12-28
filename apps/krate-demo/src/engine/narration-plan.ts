// The narration part of one run (specs/krate-demo-phase14/plan.md section 3.5; spec FR-020, FR-022): the segments' facts
// for the importer, its answers for `compile`, the execution log and the run's warnings. Narration is imported as types
// only (FR-026). Signature frozen by tasks.md T002; the body is T036's.

import type {
  NarrationImporter, NarrationTiming, PlannedSegment, SegmentFacts, VoiceTimings,
} from '../narration/index.ts';
import { indexCatalog } from '../validator/catalog.ts';
import type { ValidatedDemo } from '../validator/gate.ts';
import { liveHoldPoints, narrationWaitOf, releaseModel, resolveSegment } from '../validator/timeline.ts';
import type { SegmentHold } from '../validator/timeline.ts';
import type { DemoFile } from '../validator/types.ts';
import type { Warning } from './categories.ts';

export interface RunNarration {
  readonly timings: ReadonlyMap<string, NarrationTiming>;            // every segment of the file
  readonly holds: ReadonlyMap<string, readonly SegmentHold[]>;       // only non-empty lists
  readonly warnings: ReadonlyMap<string, Warning>;                   // narration_does_not_fit by segment ID
}

type Misfit = NonNullable<PlannedSegment['misfit']>;

const LIMIT_TEXT: { readonly [K in Misfit['limit']]: (limitMs: number) => string } = {
  live_bound: (ms) => `live holds can add ${String(ms)} ms`,
  segment_limit: (ms) => `a segment can last at most ${String(ms)} ms`,
  timeline_limit: (ms) => `the whole timeline can last at most ${String(ms)} ms`,
};

/** A voice's length is a number of samples, so the needed time is rounded up as the deficit is (PD4). */
function misfitWarning(segmentId: string, { neededMs, roomMs, limitMs, limit }: Misfit): Warning {
  return {
    name: 'narration_does_not_fit',
    message: `the narration needs ${String(Math.ceil(neededMs - 1e-6))} ms, the segment has ${String(roomMs)} ms and `
      + `${LIMIT_TEXT[limit](limitMs)}: recorded with the file's timing`,
    segmentId,
  };
}

/** Plans every segment of the file, selected or not; each is resolved as `compile` resolves it. */
export function planNarration(importer: NarrationImporter, validated: ValidatedDemo, demo: DemoFile,
  voices: VoiceTimings): RunNarration {
  const catalog = indexCatalog(validated.snapshot);
  const release = releaseModel(validated.runConfiguration, validated.pluginFacts);
  const facts = demo.segments.map((segment, i): SegmentFacts => {
    const resolved = resolveSegment(segment, i, catalog, release);
    const wait = narrationWaitOf(resolved);
    return { id: resolved.id, startTimeMs: resolved.startTimeMs, contentMs: resolved.durationMs,
      holdPoints: liveHoldPoints(resolved),
      ...(wait === undefined ? {}
        : { narrationWait: { ...wait, isLastAction: wait.actionIndex === resolved.actions.length - 1 } }) };
  });

  const timings = new Map<string, NarrationTiming>();
  const holds = new Map<string, readonly SegmentHold[]>();
  const warnings = new Map<string, Warning>();
  for (const { segmentId, timing, misfit } of importer.planHolds(facts, voices)) {
    timings.set(segmentId, timing);
    if (timing.holds.length > 0) holds.set(segmentId, timing.holds);
    if (misfit !== undefined) warnings.set(segmentId, misfitWarning(segmentId, misfit));
  }
  return { timings, holds, warnings };
}
