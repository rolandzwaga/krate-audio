// The status text (plan §3.8; FR-050): one line per entry or implied key in manifest order, then the narration's lines
// (specs/krate-demo-phase14/spec.md FR-037), then the summary.

import type { Readiness } from '../narration/index.ts';
import type { StatusReport } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';

/** The judged segments of demo.json, or why they could not be judged. */
export type NarrationStatus = Pick<Readiness, 'segments'> | { readonly notChecked: string };

/** A line only for what the artifact lines do not say: an unusable voice, and a voice the recording has no room for. */
function narrationLines(projectDir: string, narration: NarrationStatus): readonly string[] {
  // One line, whatever the message holds.
  if ('notChecked' in narration) return [`narration not checked: ${narration.notChecked.replace(/\s+/g, ' ')}`];
  return narration.segments.flatMap((s) => {
    if (s.voiceState === 'unusable') {
      const id = s.narrationSegmentId;
      return [`unusable voice-audio:${id} ${expectedPath('voice-audio', id)} (${s.voiceReason ?? 'no reason given'})`];
    }
    const missing = `${s.result} segment ${s.segmentId}: ${String(s.missingMs)} ms missing`;
    if (s.result === 'needs_rerecording') {
      return [`${missing}; krate-demo run "${projectDir}" --host <exe> --segment ${s.segmentId}`];
    }
    if (s.result === 'does_not_fit') return [`${missing}; shorten the text or lengthen the demonstration`];
    return [];
  });
}

export function formatStatus(projectDir: string, report: StatusReport, narration: NarrationStatus): string {
  const lines = [`project ${projectDir}`];
  for (const line of report.lines) {
    const id = line.key === undefined ? line.kind : `${line.kind}:${line.key}`;
    if (line.state === 'not-recorded') {
      lines.push(`not-recorded ${id}`);
      continue;
    }
    const reason = line.reason === undefined ? '' : ` (${line.reason})`;
    lines.push(`${line.state} ${id} ${line.path ?? ''}${reason}`);
  }
  lines.push(...narrationLines(projectDir, narration));
  const c = report.counts;
  lines.push(
    `summary: current ${String(c.current)}, modified ${String(c.modified)}, missing ${String(c.missing)}, ` +
      `stale ${String(c.stale)}, not-recorded ${String(c['not-recorded'])}`,
  );
  return `${lines.join('\n')}\n`;
}
