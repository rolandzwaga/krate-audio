// Drift between a sidecar and the plugin's dump and preset tree (specs/krate-demo-phase6/plan.md section 3.11;
// FR-033). Pure: the caller raises `MetadataError('drift', formatDrift(f), { findings: f })` on a non-empty list.
// `class_mismatch` is never produced here: it is decided at the dump session's open (plan sections 3.1, 3.16).

import type { ParameterDumpEntry } from '../host/index.ts';
import type { DriftFinding, DriftKind } from './errors.ts';
import type { PresetFile } from './presets.ts';
import type { Sidecar } from './types.ts';

/** Sort order of the kinds (FR-033's order). */
const KIND_ORDER: readonly DriftKind[] = [
  'parameter_added', 'parameter_removed', 'parameter_renamed', 'preset_added', 'preset_removed', 'class_mismatch',
];

/** Ordinal UTF-16 compare, as plan section 3.15 orders IDs (never `localeCompare`). */
function ordinal(a: string, b: string): number {
  return a < b ? -1 : a > b ? 1 : 0;
}

function compareFindings(a: DriftFinding, b: DriftFinding): number {
  const byKind = KIND_ORDER.indexOf(a.kind) - KIND_ORDER.indexOf(b.kind);
  if (byKind !== 0) return byKind;
  const byId = (a.vstId ?? 0) - (b.vstId ?? 0);
  if (byId !== 0) return byId;
  const byFile = ordinal(a.file ?? '', b.file ?? '');
  return byFile !== 0 ? byFile : ordinal(a.detail, b.detail);
}

export function driftFindings(
  sidecar: Sidecar,
  dump: readonly ParameterDumpEntry[],
  presetFiles: readonly PresetFile[],
): readonly DriftFinding[] {
  const findings: DriftFinding[] = [];

  const dumpById = new Map<number, ParameterDumpEntry>(dump.map((e) => [e.id, e]));
  const mapped = new Set<number>(sidecar.parameters.map((p) => p.vstId));
  for (const entry of dump) {
    if (entry.isHidden || mapped.has(entry.id)) continue;
    findings.push({
      kind: 'parameter_added',
      detail: `ParamID ${String(entry.id)} "${entry.title}"`,
      vstId: entry.id,
      title: entry.title,
    });
  }
  for (const p of sidecar.parameters) {
    const entry = dumpById.get(p.vstId);
    if (entry === undefined) {
      findings.push({
        kind: 'parameter_removed',
        detail: `ParamID ${String(p.vstId)} "${p.title}" (sidecar ${p.id})`,
        vstId: p.vstId,
        title: p.title,
      });
    } else if (entry.title !== p.title) {
      findings.push({
        kind: 'parameter_renamed',
        detail: `ParamID ${String(p.vstId)} sidecar "${p.title}", plugin "${entry.title}" (sidecar ${p.id})`,
        vstId: p.vstId,
        title: entry.title,
      });
    }
  }

  const named = new Set<string>(sidecar.presets.map((p) => p.file));
  const listed = new Set<string>(presetFiles.map((f) => f.relative));
  for (const f of presetFiles) {
    if (!named.has(f.relative)) findings.push({ kind: 'preset_added', detail: f.relative, file: f.relative });
  }
  for (const p of sidecar.presets) {
    if (!listed.has(p.file)) {
      findings.push({ kind: 'preset_removed', detail: `${p.file} (sidecar ${p.id})`, file: p.file });
    }
  }

  return findings.sort(compareFindings);
}

/** One line per finding: `<kind>: <detail>`, each ending in a newline; the empty list gives `''`. */
export function formatDrift(findings: readonly DriftFinding[]): string {
  return findings.map((f) => `${f.kind}: ${f.detail}\n`).join('');
}
