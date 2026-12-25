// The validation report (specs/krate-demo-phase7/plan.md section 3.12; spec DS16, FR-041 to FR-046; tasks.md
// correction 6). No timestamp and no absolute path is in the report (FR-045).

import { canonicalJson } from '../project/canonical.ts';
import { compareFindings } from './findings.ts';
import type { Finding, ReviewItem } from './findings.ts';
import type { RunConfiguration } from './host-profile.ts';
import { LIMITS } from './limits.ts';
import type { Limits } from './limits.ts';
import { comparePointers, pointer } from './pointer.ts';
import type { PresentationSchemaIdentity } from './presentation-intake.ts';
import type { ResolvedAction, ResolvedSegment } from './timeline.ts';
import type { ActionType, DemoFile, DemoFileAction } from './types.ts';

export interface OutlineSegment {
  readonly id: string; readonly title: string; readonly purpose: string; readonly startTimeMs: number; readonly durationMs: number;
  readonly actions: readonly { readonly path: string; readonly type: ActionType; readonly action?: string; readonly atMs: number; readonly endMs?: number }[];
  readonly markers: readonly { readonly marker: string; readonly path: string; readonly atMs: number; readonly holdable: boolean }[];
  readonly shots: readonly string[];
}

export interface ValidationReport {
  readonly schemaVersion: 1; readonly valid: boolean;
  readonly demoFile: { readonly sha256: string; readonly bytes: number };
  readonly snapshot: { readonly sha256: string; readonly pluginId: string; readonly pluginVersion: string };
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  /** The accepted presentation schema the file was checked against; absent without one (krate-demo-phase12 FR-029). */
  readonly presentationSchema?: PresentationSchemaIdentity;
  readonly limits: Limits; readonly runConfiguration: RunConfiguration;
  readonly outline: readonly OutlineSegment[]; readonly findings: readonly Finding[]; readonly omittedFindings: number;
  readonly reviewItems: readonly ReviewItem[];
  readonly conditionsNotChecked: readonly ('plugin_has_no_audio_output' | 'plugin_has_no_event_input' | 'release_tail')[];
}

/** Ordinal UTF-16 comparison, never locale-aware. */
function ordinal(a: string, b: string): number {
  return a < b ? -1 : a > b ? 1 : 0;
}

/** Sorts by compareFindings, keeps the first 200, sets omittedFindings and `valid` (no error kept or omitted). */
export function buildReport(
  parts: Omit<ValidationReport, 'schemaVersion' | 'valid' | 'findings' | 'omittedFindings'> & { readonly allFindings: readonly Finding[] },
): ValidationReport {
  const sorted = [...parts.allFindings].sort(compareFindings);
  const kept = sorted.slice(0, LIMITS.reportFindingsMax);
  return {
    schemaVersion: 1,
    valid: !sorted.some((f) => f.severity === 'error'),
    demoFile: parts.demoFile,
    snapshot: parts.snapshot,
    pluginBuild: parts.pluginBuild,
    ...(parts.presentationSchema === undefined ? {} : { presentationSchema: parts.presentationSchema }),
    limits: parts.limits,
    runConfiguration: parts.runConfiguration,
    outline: parts.outline,
    findings: kept,
    omittedFindings: sorted.length - kept.length,
    reviewItems: [...parts.reviewItems].sort((a, b) => comparePointers(a.path, b.path)),
    conditionsNotChecked: [...parts.conditionsNotChecked].sort(ordinal),
  };
}

/** canonicalJson (src/project/canonical.ts:6) plus a final newline. */
export function serializeReport(report: ValidationReport): string {
  return canonicalJson(report) + '\n';
}

/** DS16 / FR-046: an end time for a ramp, a sweep and every MIDI action (note, chord, events, pattern); never for an
 *  instant set or any other action, whatever the resolver carries. */
function hasEnd(source: DemoFileAction | undefined, a: ResolvedAction): boolean {
  switch (a.type) {
    case 'sweep_parameter': case 'midi': return true;
    case 'set_parameter': return source?.type === 'set_parameter' && source.rampDurationMs !== undefined;
    default: return false;
  }
}

/** The DS16 / FR-046 outline from the resolved segments and the file's shots. */
export function outlineOf(doc: DemoFile, segments: readonly ResolvedSegment[], valid: (ptr: string) => boolean): readonly OutlineSegment[] {
  return segments.map((seg) => {
    const source = doc.segments[seg.index];
    return {
      id: seg.id,
      title: source?.title ?? '',
      purpose: source?.purpose ?? '',
      startTimeMs: seg.startTimeMs,
      durationMs: seg.durationMs,
      actions: seg.actions.map((a) => ({
        path: a.path, type: a.type,
        ...((a.type === 'midi' || a.type === 'presentation') && a.action !== undefined ? { action: a.action } : {}),
        atMs: a.atMs,
        ...(a.endMs !== undefined && hasEnd(source?.actions[a.index], a) ? { endMs: a.endMs } : {}),
      })),
      markers: seg.markers.map((m) => ({ marker: m.marker, path: m.path, atMs: m.atMs, holdable: m.holdable })),
      shots: (doc.shots ?? []).flatMap((shot, i) => (shot.segmentId === seg.id && valid(pointer('shots', i)) ? [shot.description] : [])),
    };
  });
}
