// The report's text rendering (specs/krate-demo-phase7/plan.md section 3.13, PD10; spec DS16): findings, review
// items, then the outline; LF only, one final newline. The header counts are of the listed findings: an omitted
// finding's severity is not in the report.

import { canonicalJson } from '../project/canonical.ts';
import type { Allowed, Finding } from './findings.ts';
import type { OutlineSegment, ValidationReport } from './report.ts';

function moreSuffix(more: number | undefined): string {
  return more !== undefined && more > 0 ? ` (and ${String(more)} more)` : '';
}

function renderAllowed(allowed: Allowed): string {
  if ('min' in allowed) return `${String(allowed.min)}..${String(allowed.max)}`;
  if ('values' in allowed) return allowed.values.map(String).join(', ') + moreSuffix(allowed.more);
  if ('steps' in allowed) {
    const steps = allowed.steps.map((s) => (s.name === undefined ? String(s.value) : `${s.name} (${String(s.value)})`));
    return steps.join(', ') + moreSuffix(allowed.more);
  }
  return allowed.description;
}

function findingBlock(f: Finding): string[] {
  return [
    `${f.severity.toUpperCase()} ${f.ruleId} at ${f.path}`,
    `  value: ${f.value === undefined ? '(absent)' : canonicalJson(f.value)}`,
    `  allowed: ${renderAllowed(f.allowed)}`,
    `  fix: ${f.fixHint}`,
    `  ${f.message}`,
  ];
}

function segmentBlock(s: OutlineSegment): string[] {
  return [
    `segment ${s.id} "${s.title}": starts ${String(s.startTimeMs)} ms, lasts ${String(s.durationMs)} ms`,
    `  purpose: ${s.purpose}`,
    ...s.actions.map((a) => {
      const end = a.endMs === undefined ? '' : ` to ${String(a.endMs)} ms`;
      const kind = a.action === undefined ? a.type : `${a.type} ${a.action}`;
      return `  ${String(a.atMs)} ms${end}  ${kind}  ${a.path}`;
    }),
    ...s.markers.map((m) => `  marker ${m.marker} at ${String(m.atMs)} ms, ${m.holdable ? 'holdable' : 'not holdable'}`),
    ...s.shots.map((d) => `  shot: ${d}`),
  ];
}

export function renderReportText(report: ValidationReport): string {
  const errors = report.findings.filter((f) => f.severity === 'error').length;
  const warnings = report.findings.filter((f) => f.severity === 'warning').length;
  const run = report.runConfiguration;
  const sections: string[][] = [[
    `krate-demo validation report: ${report.valid ? 'VALID' : 'INVALID'} (${String(errors)} errors, ${String(warnings)} warnings, ${String(report.reviewItems.length)} review items)`,
    `demo.json sha256 ${report.demoFile.sha256} (${String(report.demoFile.bytes)} bytes)`,
    `snapshot sha256 ${report.snapshot.sha256}: plugin ${report.snapshot.pluginId} ${report.snapshot.pluginVersion}; plugin build ${report.pluginBuild.pluginVersion}, bundle sha256 ${report.pluginBuild.bundleSha256}`,
    `run configuration ${String(run.sampleRate)} Hz, block ${String(run.blockSize)}, ${run.channels}`,
  ]];
  if (report.findings.length > 0 || report.omittedFindings > 0) {
    const block = report.findings.flatMap(findingBlock);
    if (report.omittedFindings > 0) block.push(`(${String(report.omittedFindings)} more findings not listed)`);
    sections.push(block);
  }
  if (report.reviewItems.length > 0) {
    sections.push(report.reviewItems.map((r) => `REVIEW ${r.ruleId} at ${r.path} (narration ${r.narrationId}): ${r.reason ?? r.message}`));
  }
  sections.push([`Not checked: ${report.conditionsNotChecked.length > 0 ? report.conditionsNotChecked.join(', ') : 'none'}`]);
  sections.push(['Outline', ...report.outline.flatMap(segmentBlock)]);
  return sections.map((lines) => lines.join('\n')).join('\n\n') + '\n';
}
