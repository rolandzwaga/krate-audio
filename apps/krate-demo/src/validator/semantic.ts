// The semantic phase (specs/krate-demo-phase7/plan.md section 3.10, PD8; spec FR-021 step 5, FR-022 to FR-030,
// FR-034): resolves each structurally valid segment once and calls the seven rule families (tasks.md correction 1)
// with one FamilyInput, then appends the timeline findings of every resolved segment.

import type { Finding, ReviewItem } from './findings.ts';
import { pointer } from './pointer.ts';
import { hostFindings } from './semantic-host.ts';
import { identityFindings } from './semantic-identity.ts';
import type { FamilyInput, SemanticInput } from './semantic-input.ts';
import { midiFindings } from './semantic-midi.ts';
import { narrationFindings } from './semantic-narration.ts';
import { parameterFindings } from './semantic-parameters.ts';
import { referenceFindings } from './semantic-references.ts';
import { segmentFindings } from './semantic-segments.ts';
import { resolveSegment, timelineFindings } from './timeline.ts';
import type { ResolvedSegment } from './timeline.ts';
import type { DemoFileSegment } from './types.ts';

export type { SemanticInput } from './semantic-input.ts';

/**
 * PD8: the element rules run in the families on every element `valid` admits; a segment is resolved, and its timeline
 * rules run, only when nothing at or below `/segments/<i>` has a schema finding (one bad action would shift every later
 * cursor). A root that is not a plain object has no element to check: the result is empty.
 */
export function semanticFindings(input: SemanticInput): {
  readonly findings: readonly Finding[]; readonly reviewItems: readonly ReviewItem[];
  readonly segments: readonly ResolvedSegment[];
} {
  const root: unknown = input.doc;
  if (typeof root !== 'object' || root === null || Array.isArray(root)) return { findings: [], reviewItems: [], segments: [] };

  const sources: unknown = input.doc.segments;
  const resolved: { readonly segment: ResolvedSegment; readonly source: DemoFileSegment }[] = [];
  if (Array.isArray(sources)) {
    (sources as readonly DemoFileSegment[]).forEach((source, i) => {
      if (!input.valid(pointer('segments', i))) return;
      resolved.push({ segment: resolveSegment(source, i, input.catalog, input.context.release), source });
    });
  }
  const segments = resolved.map((r) => r.segment);

  const family: FamilyInput = { ...input, segments };
  const findings: Finding[] = [
    ...identityFindings(family),
    ...parameterFindings(family),
    ...referenceFindings(family),
    ...midiFindings(family),
    ...hostFindings(family),
    ...segmentFindings(family),
  ];
  const narration = narrationFindings(family);
  findings.push(...narration.findings);
  for (const { segment, source } of resolved) findings.push(...timelineFindings(segment, source));
  return { findings, reviewItems: narration.reviewItems, segments };
}
