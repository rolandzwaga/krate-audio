// Narration, IDs and review items (spec FR-030, FR-044, DS12; plan section 3.10): narration links, duplicate IDs, unsafe
// keys, provenance bounds, needs_review and unreferenced_narration.
// One of the seven semantic rule families behind semantic.ts (specs/krate-demo-phase7/tasks.md correction 1).

import { isSafeKey, sameKeyOnDisk } from '../project/keys.ts';
import { checkProvenanceBounds } from '../project/parts.ts';
import { finding, nearestIds, reviewItem } from './findings.ts';
import type { Finding, ReviewItem } from './findings.ts';
import { pointer } from './pointer.ts';
import type { FamilyInput } from './semantic-input.ts';

type Json = Readonly<Record<string, unknown>>;

function isObject(value: unknown): value is Json {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** The plain-object elements of a top-level array member, each with its index; none when the member is not an array. */
function elementsOf(doc: Json, key: string): readonly { readonly index: number; readonly element: Json }[] {
  const list: unknown = doc[key];
  if (!Array.isArray(list)) return [];
  return (list as readonly unknown[]).flatMap((element, index) => (isObject(element) ? [{ index, element }] : []));
}

/** A member that is a string, else undefined. */
function stringAt(element: Json, key: string): string | undefined {
  const value = element[key];
  return typeof value === 'string' ? value : undefined;
}

/**
 * DS12 `duplicate_id`: IDs unique within one kind, ignoring case (sameKeyOnDisk, src/project/keys.ts:12), reported at
 * the later `/id`. Every string ID takes part, also one the schema refused (an upper-case letter): two IDs that differ
 * only in case still name one voice file on NTFS (spec "Segment and narration IDs differing only in case").
 */
function duplicateIds(kind: 'segments' | 'narration', elements: readonly { readonly index: number; readonly element: Json }[]): Finding[] {
  const seen: { readonly id: string; readonly path: string }[] = [];
  const found: Finding[] = [];
  const noun = kind === 'segments' ? 'Segment' : 'Narration';
  for (const { index, element } of elements) {
    const id = stringAt(element, 'id');
    if (id === undefined) continue;
    const path = pointer(kind, index, 'id');
    const earlier = seen.find((s) => sameKeyOnDisk(s.id, id));
    if (earlier === undefined) {
      seen.push({ id, path });
      continue;
    }
    found.push(finding('duplicate_id', path, {
      value: id,
      allowed: { description: `an ID no other ${kind === 'segments' ? 'segment' : 'narration entry'} has, ignoring case` },
      message: `${noun} ID "${id}" is the same as "${earlier.id}" at ${earlier.path}, ignoring case.`,
    }));
  }
  return found;
}

/** DS12 `unsafe_key`: a demo ID the schema admits that is not a safe file key (a Windows reserved device name). */
function unsafeKey(path: string, id: string, what: string): Finding {
  return finding('unsafe_key', path, {
    value: id,
    allowed: { description: 'an ID that is not a Windows reserved device name (con, prn, aux, nul, com1 to com9, lpt1 to lpt9)' },
    message: `${what} "${id}" is a Windows reserved device name, so it cannot name a file.`,
  });
}

export function narrationFindings(input: FamilyInput): { readonly findings: readonly Finding[]; readonly reviewItems: readonly ReviewItem[] } {
  const root: unknown = input.doc;
  if (!isObject(root)) return { findings: [], reviewItems: [] };
  const { valid } = input;
  const segments = elementsOf(root, 'segments');
  const narration = elementsOf(root, 'narration');
  const findings: Finding[] = [];
  const reviewItems: ReviewItem[] = [];

  // The IDs a link may name: every string ID in the file, whatever else is wrong with its element.
  const segmentIds = segments.flatMap(({ element }) => { const id = stringAt(element, 'id'); return id === undefined ? [] : [id]; });
  const narrationIds = narration.flatMap(({ element }) => { const id = stringAt(element, 'id'); return id === undefined ? [] : [id]; });
  const segmentNamed = (id: string): Json | undefined => segments.find(({ element }) => element.id === id)?.element;
  const entryNamed = (id: string): { readonly index: number; readonly element: Json } | undefined =>
    narration.find(({ element }) => element.id === id);

  findings.push(...duplicateIds('segments', segments), ...duplicateIds('narration', narration));

  // unsafe_key: segment, narration and marker IDs the schema admitted.
  for (const { index, element } of segments) {
    const id = stringAt(element, 'id');
    const path = pointer('segments', index, 'id');
    if (id !== undefined && valid(path) && !isSafeKey(id)) findings.push(unsafeKey(path, id, 'Segment ID'));
    const actions: unknown = element.actions;
    if (!Array.isArray(actions)) continue;
    (actions as readonly unknown[]).forEach((action, k) => {
      if (!isObject(action) || action.type !== 'capture_marker') return;
      const marker = stringAt(action, 'marker');
      const markerPath = pointer('segments', index, 'actions', k, 'marker');
      if (marker !== undefined && valid(markerPath) && !isSafeKey(marker)) findings.push(unsafeKey(markerPath, marker, 'Marker'));
    });
  }
  for (const { index, element } of narration) {
    const id = stringAt(element, 'id');
    const path = pointer('narration', index, 'id');
    if (id !== undefined && valid(path) && !isSafeKey(id)) findings.push(unsafeKey(path, id, 'Narration ID'));
  }

  // Links, one-to-one (DS12, Q7). A mismatch is reported once, at the narration entry's demoSegmentId.
  const mismatchAt = new Set<string>();
  const mismatch = (entryIndex: number, entry: Json, message: string, allowed: readonly string[]): void => {
    const path = pointer('narration', entryIndex, 'demoSegmentId');
    if (mismatchAt.has(path)) return;
    mismatchAt.add(path);
    findings.push(finding('narration_link_mismatch', path, {
      value: entry.demoSegmentId,
      allowed: allowed.length > 0
        ? { values: allowed }
        : { description: `the id of the segment whose narrationSegmentId is "${String(entry.id)}"` },
      message,
    }));
  };

  for (const { index, element } of segments) {
    const named = stringAt(element, 'narrationSegmentId');
    const path = pointer('segments', index, 'narrationSegmentId');
    if (named === undefined || !valid(path)) continue;
    const target = entryNamed(named);
    if (target === undefined) {
      findings.push(finding('unknown_narration_segment', path, {
        value: named,
        allowed: nearestIds(narrationIds, named),
        message: `Segment "${String(element.id)}" names narration entry "${named}", but no narration entry has that ID.`,
      }));
      continue;
    }
    const back = stringAt(target.element, 'demoSegmentId');
    if (back === undefined || !valid(pointer('narration', target.index, 'demoSegmentId')) || back === element.id) continue;
    const id = stringAt(element, 'id');
    mismatch(target.index, target.element,
      `Segment "${String(element.id)}" names narration entry "${named}", but that entry's demoSegmentId is "${back}".`,
      id === undefined ? [] : [id]);
  }

  for (const { index, element } of narration) {
    const named = stringAt(element, 'demoSegmentId');
    const path = pointer('narration', index, 'demoSegmentId');
    if (named === undefined || !valid(path)) continue;
    const target = segmentNamed(named);
    if (target === undefined) {
      findings.push(finding('unknown_demo_segment', path, {
        value: named,
        allowed: nearestIds(segmentIds, named),
        message: `Narration entry "${String(element.id)}" names segment "${named}", but no segment has that ID.`,
      }));
      continue;
    }
    const back = stringAt(target, 'narrationSegmentId');
    if (back === undefined || back === element.id) continue;
    const linkedBack = segments.flatMap((s) => (s.element.narrationSegmentId === element.id && typeof s.element.id === 'string' ? [s.element.id] : []));
    mismatch(index, element,
      `Narration entry "${String(element.id)}" names segment "${named}", but that segment's narrationSegmentId is "${back}".`,
      linkedBack);
  }

  // Shots (FR-006): carried, never executed; their segmentId names a segment.
  for (const { index, element } of elementsOf(root, 'shots')) {
    const named = stringAt(element, 'segmentId');
    const path = pointer('shots', index, 'segmentId');
    if (named === undefined || !valid(path) || segmentNamed(named) !== undefined) continue;
    findings.push(finding('unknown_demo_segment', path, {
      value: named,
      allowed: nearestIds(segmentIds, named),
      message: `Shot ${String(index)} names segment "${named}", but no segment has that ID.`,
    }));
  }

  // Provenance within Phase 4 FR-040's bounds (checkProvenanceBounds, src/project/parts.ts:162).
  const provenance = root.provenance;
  if (isObject(provenance) && valid('/provenance')) {
    const bounds = checkProvenanceBounds(provenance);
    if (bounds.kind === 'out-of-bounds') {
      findings.push(finding('provenance_out_of_bounds', '/provenance', {
        value: provenance,
        allowed: { description: 'at most 32 members in any object, nesting depth at most 4, at most 16384 bytes as canonical JSON' },
        message: `"provenance" is out of bounds: ${bounds.detail}.`,
      }));
    }
  }

  // Review items (FR-044): never errors. An entry needs a schema-valid ID to be named.
  for (const { index, element } of narration) {
    const id = stringAt(element, 'id');
    if (id === undefined || !valid(pointer('narration', index, 'id'))) continue;
    const flag = element.needsReview;
    const reasonPath = pointer('narration', index, 'needsReview', 'reason');
    if (isObject(flag) && typeof flag.reason === 'string' && valid(pointer('narration', index, 'needsReview'))) {
      reviewItems.push(reviewItem('needs_review', reasonPath, {
        value: flag.reason,
        allowed: { description: 'a sentence confirmed against the manual, without needsReview' },
        message: `Narration entry "${id}" is flagged for review: ${flag.reason}`,
        narrationId: id,
        reason: flag.reason,
      }));
    }
    const referencesPath = pointer('narration', index, 'references');
    const references: unknown = element.references;
    const present = Object.hasOwn(element, 'references');
    if (present && (!Array.isArray(references) || references.length > 0 || !valid(referencesPath))) continue;
    reviewItems.push(reviewItem('unreferenced_narration', referencesPath, {
      ...(present ? { value: references } : {}),
      allowed: { description: 'one or more { "catalog": <catalog id> } or { "manual": <anchor> } references' },
      message: `Narration entry "${id}" has no references, so nothing supports its sentence.`,
      narrationId: id,
    }));
  }

  return { findings, reviewItems };
}
