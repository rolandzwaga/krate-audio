// References (spec FR-024, FR-030 unknown_reference, unknown_feature; plan section 3.10): presets, pages, patterns, features, { catalog } references.
// One of the seven semantic rule families behind semantic.ts (specs/krate-demo-phase7/tasks.md correction 1).

import { finding, nearestIds } from './findings.ts';
import type { Finding } from './findings.ts';
import { pointer } from './pointer.ts';
import type { RuleId } from './rules.ts';
import type { FamilyInput } from './semantic-input.ts';

function isObject(value: unknown): value is Readonly<Record<string, unknown>> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** The array at `value`, else none: a container of the wrong type is the schema's finding (PD8). */
function arrayOf(value: unknown): readonly unknown[] {
  return Array.isArray(value) ? value : [];
}

/**
 * PD8: every element the schema admits (`valid` at the element's pointer). A preset, page, pattern or feature resolves
 * against the catalog IDs of its kind; a `{ catalog }` reference against every catalog ID (plan 3.7 `allIds`); a
 * `{ manual }` anchor is never resolved (S3). Each refusal lists the nearest IDs of what it was resolved against (PD9).
 */
export function referenceFindings(input: FamilyInput): readonly Finding[] {
  const { catalog, valid } = input;
  const out: Finding[] = [];

  /** `id` at `path` against `known`; `kind` names the catalog entry in the message. */
  const resolve = (rule: RuleId, path: string, id: unknown, known: Iterable<string>, kind: string): void => {
    if (typeof id !== 'string') return;
    const candidates = [...known];
    if (candidates.includes(id)) return;
    out.push(finding(rule, path, {
      value: id, allowed: nearestIds(candidates, id), message: `"${id}" names no ${kind} of the catalog of ${catalog.pluginId}.`,
    }));
  };

  /** A `{ catalog }` reference; a `{ manual }` one is never resolved (S3). */
  const reference = (at: readonly (string | number)[], ref: unknown): void => {
    if (!valid(pointer(...at)) || !isObject(ref) || !Object.hasOwn(ref, 'catalog')) return;
    resolve('unknown_reference', pointer(...at, 'catalog'), ref.catalog, catalog.allIds, 'entry');
  };

  const root: unknown = input.doc;
  if (!isObject(root)) return out;

  arrayOf(root.segments).forEach((segment, i) => {
    if (!isObject(segment)) return;
    arrayOf(segment.documentationReferences).forEach((ref, k) => {
      reference(['segments', i, 'documentationReferences', k], ref);
    });
    arrayOf(segment.featureIds).forEach((featureId, k) => {
      const path = pointer('segments', i, 'featureIds', k);
      if (valid(path)) resolve('unknown_feature', path, featureId, catalog.features.keys(), 'feature');
    });
    const entry: unknown = segment.entry;
    if (isObject(entry)) {
      const at = (member: string): string => pointer('segments', i, 'entry', member);
      if (valid(at('presetId'))) resolve('unknown_preset', at('presetId'), entry.presetId, catalog.presets, 'preset');
      if (valid(at('pageId'))) resolve('unknown_page', at('pageId'), entry.pageId, catalog.pages, 'page');
    }
    arrayOf(segment.actions).forEach((action, j) => {
      if (!isObject(action) || !valid(pointer('segments', i, 'actions', j))) return;
      const at = (member: string): string => pointer('segments', i, 'actions', j, member);
      if (action.type === 'load_preset') resolve('unknown_preset', at('presetId'), action.presetId, catalog.presets, 'preset');
      else if (action.type === 'select_page') resolve('unknown_page', at('pageId'), action.pageId, catalog.pages, 'page');
      else if (action.type === 'midi' && action.action === 'play_pattern') {
        resolve('unknown_pattern', at('patternId'), action.patternId, catalog.patterns.keys(), 'pattern');
      }
    });
  });

  arrayOf(root.narration).forEach((entry, n) => {
    if (!isObject(entry)) return;
    arrayOf(entry.references).forEach((ref, k) => {
      reference(['narration', n, 'references', k], ref);
    });
  });
  return out;
}
