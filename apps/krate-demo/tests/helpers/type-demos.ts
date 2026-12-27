// A demo file of a chosen type and run length for `example_synth` (specs/krate-demo-phase22/plan.md section 7.1; tasks.md
// T026): valid with `exampleContext()`, but for a run that is longer than the limits allow.

import type { DemoType } from '../../src/validator/demo-types.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import type { DemoFile, DemoFileAction, DemoFileSegment } from '../../src/validator/types.ts';

/** `used`: a wait until the narration ends, then a note; `unused`: such a wait with nothing after it; `none`: no such wait. */
export type NarrationWaits = 'used' | 'unused' | 'none';

const NOTE_MS = 500;
/** The note and its release, which the validator takes as `releaseAllowanceMs` without the plugin's facts. */
const LISTEN_MS = NOTE_MS + LIMITS.releaseAllowanceMs;
const NOTE: DemoFileAction = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: NOTE_MS };

/** Waits of `ms` together; with `untilNarrationEnds` the last one is a narration wait. */
function waitsOf(ms: number, untilNarrationEnds: boolean): readonly DemoFileAction[] {
  const waits: DemoFileAction[] = [];
  let left = ms;
  for (; left > LIMITS.waitMsMax; left -= LIMITS.waitMsMax) waits.push({ type: 'wait', durationMs: LIMITS.waitMsMax });
  return [...waits, { type: 'wait', durationMs: left, ...(untilNarrationEnds ? { untilNarrationEnds } : {}) }];
}

function actionsOf(lengthMs: number, waits: NarrationWaits): readonly DemoFileAction[] {
  if (waits === 'used') {
    if (lengthMs <= LISTEN_MS) throw new Error(`typeDemo: ${String(lengthMs)} ms is too short for a wait, a note and its release`);
    return [...waitsOf(lengthMs - LISTEN_MS, true), NOTE, ...waitsOf(LISTEN_MS, false)];
  }
  // A short segment has no room for a note.
  return [...(lengthMs < LISTEN_MS ? [] : [NOTE]), ...waitsOf(lengthMs, waits === 'unused')];
}

/**
 * As few segments of one length as the run needs, at most `segmentsMax`; what they do not fill is a gap before the last
 * one. So a run over the limit is wrong in its length only. `used` needs more than 2500 ms for each segment.
 */
export function typeDemo(type: DemoType | undefined, runMs: number, waits: NarrationWaits): DemoFile {
  const count = Math.min(LIMITS.segmentsMax, Math.ceil(runMs / LIMITS.segmentDurationMsMax));
  const lengthMs = Math.min(LIMITS.segmentDurationMsMax, Math.floor(runMs / count));
  const segments = Array.from({ length: count }, (_, i): DemoFileSegment => ({
    id: `part-${String(i + 1)}`, title: `Part ${String(i + 1)}`, purpose: 'Show the filter.',
    documentationReferences: [{ catalog: 'filter.cutoff' }],
    startTimeMs: i === count - 1 ? runMs - lengthMs : i * lengthMs,
    actions: actionsOf(lengthMs, waits), narrationSegmentId: `part-${String(i + 1)}-voice`,
  }));
  return {
    schemaVersion: 1, pluginId: 'example_synth', pluginVersion: '1.2.0.0', title: 'A demonstration', targetDurationMs: runMs,
    ...(type === undefined ? {} : { demoType: type }),
    segments,
    narration: segments.map(({ id, narrationSegmentId }) => ({ id: narrationSegmentId, demoSegmentId: id,
      text: 'This is the filter.', estimatedDurationMs: 1, references: [{ catalog: 'filter.cutoff' }] })),
  };
}
