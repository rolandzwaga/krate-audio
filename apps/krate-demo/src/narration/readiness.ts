// What still stands in the way of a preview or an export (specs/krate-demo-phase14/plan.md section 3.12 "Readiness"; spec
// DS9, FR-036). Phase 15's commands call this and add no narration rule of their own.

import { judgeProject } from './fit.ts';
import type { JudgedSegment } from './fit.ts';
import type { NarrationProject, Readiness } from './index.ts';

/** One line per reason, the recording first. */
function refusalsOf({ segment, voice, result, missingMs }: JudgedSegment): readonly string[] {
  const reasons: string[] = [];
  if (result === 'not_recorded') reasons.push('it has no current recording');
  if (voice.state === 'missing') reasons.push(`voice file ${voice.narrationSegmentId} is missing`);
  if (voice.state === 'stale') reasons.push(`voice file ${voice.narrationSegmentId} is stale: the text changed since the import`);
  if (voice.state === 'unusable') {
    reasons.push(`voice file ${voice.narrationSegmentId} is unusable: ${voice.reason ?? 'no reason given'}`);
  }
  if (result === 'needs_rerecording') {
    reasons.push(`it has to be recorded again, its narration needs ${String(missingMs)} ms more`);
  }
  if (result === 'does_not_fit') {
    reasons.push(`its narration does not fit, it needs ${String(missingMs)} ms more: shorten the text or lengthen the demonstration`);
  }
  return reasons.map((reason) => `segment ${segment.id}: ${reason}`);
}

export async function readiness(project: NarrationProject, voiceFirst: boolean): Promise<Readiness> {
  const judged = await judgeProject(project, voiceFirst);
  const missingRecordings = judged.filter((j) => j.result === 'not_recorded').map((j) => j.segment.id);
  return {
    segments: judged.map(({ segment, voice, result, missingMs }) => ({
      segmentId: segment.id, narrationSegmentId: voice.narrationSegmentId, voiceState: voice.state, result, missingMs,
      ...(voice.reason === undefined ? {} : { voiceReason: voice.reason }),
    })),
    previewAllowed: missingRecordings.length === 0,
    missingRecordings,
    exportRefusals: judged.flatMap(refusalsOf),
  };
}
