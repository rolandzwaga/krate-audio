// What still stands in the way of a preview or an export (specs/krate-demo-phase14/plan.md section 3.12 "Readiness"; spec
// DS9, FR-036). Phase 15's commands call this and add no narration rule of their own. Each line names the command that
// repairs it (specs/krate-demo-phase16/plan.md section 3.2; spec FR-007).

import { judgeProject } from './fit.ts';
import type { JudgedSegment } from './fit.ts';
import type { NarrationProject, Readiness } from './index.ts';

/** The command that records one segment again. */
export function runSegmentCommand(projectDir: string, segmentId: string): string {
  return `krate-demo run "${projectDir}" --host <exe> --segment ${segmentId}`;
}

/** The whole line of a segment without a current recording, for `readiness` and for `preview`. */
export function notRecordedLine(projectDir: string, segmentId: string): string {
  return `segment ${segmentId}: it has no current recording; run ${runSegmentCommand(projectDir, segmentId)}`;
}

/** One line per reason, the recording first. */
function refusalsOf({ segment, voice, result, missingMs }: JudgedSegment, projectDir: string): readonly string[] {
  const lines: string[] = [];
  const refuse = (reason: string): void => {
    lines.push(`segment ${segment.id}: ${reason}`);
  };
  const nid = voice.narrationSegmentId;
  const importVoice = `run krate-demo import-voice "${projectDir}" --from <dir>`;
  if (result === 'not_recorded') lines.push(notRecordedLine(projectDir, segment.id));
  if (voice.state === 'missing') refuse(`voice file ${nid} is missing; ${importVoice}`);
  if (voice.state === 'stale') {
    refuse(`voice file ${nid} is stale: the text changed since the import; ${importVoice}, `
      + `with --confirm-text ${nid} if the old recording still fits the new text`);
  }
  if (voice.state === 'unusable') {
    refuse(`voice file ${nid} is unusable: ${voice.reason ?? 'no reason given'}; ${importVoice}`);
  }
  if (result === 'needs_rerecording') {
    refuse(`it has to be recorded again, its narration needs ${String(missingMs)} ms more; `
      + `run ${runSegmentCommand(projectDir, segment.id)}`);
  }
  if (result === 'does_not_fit') {
    refuse(`its narration does not fit, it needs ${String(missingMs)} ms more: shorten the text or lengthen the demonstration`);
  }
  return lines;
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
    exportRefusals: judged.flatMap((segment) => refusalsOf(segment, project.pm.projectDir)),
  };
}
