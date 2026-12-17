// The status text (plan §3.8; FR-050): one line per entry or implied key in manifest order, then the summary.

import type { StatusReport } from '../project/index.ts';

export function formatStatus(projectDir: string, report: StatusReport): string {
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
  const c = report.counts;
  lines.push(
    `summary: current ${String(c.current)}, modified ${String(c.modified)}, missing ${String(c.missing)}, ` +
      `stale ${String(c.stale)}, not-recorded ${String(c['not-recorded'])}`,
  );
  return `${lines.join('\n')}\n`;
}
