// Identifier uniqueness and reference checks over an authoring view (specs/krate-demo-phase6/plan.md section 3.10;
// FR-011, FR-032). The grammar is the schema's: the view is validated before these run.

import { MetadataError } from './errors.ts';
import type { AuthoringView } from './types.ts';

type EntryKind = 'parameter' | 'page' | 'feature' | 'preset' | 'scenarioHint' | 'pattern';

/** Refuses `duplicate_id`, naming both entries (kind and id): IDs are unique across all six kinds (DS1, Q4). */
export function checkIdentifiers(view: AuthoringView): void {
  const lists: readonly (readonly [EntryKind, readonly { readonly id: string }[]])[] = [
    ['parameter', view.parameters],
    ['page', view.pages],
    ['feature', view.features],
    ['preset', view.presets],
    ['scenarioHint', view.scenarioHints],
    ['pattern', view.patterns],
  ];
  const seen = new Map<string, EntryKind>();
  for (const [kind, entries] of lists) {
    for (const { id } of entries) {
      const first = seen.get(id);
      if (first !== undefined) {
        throw new MetadataError('duplicate_id', `${first} ${id} and ${kind} ${id} share the identifier "${id}"`, {
          id,
          entries: [
            { kind: first, id },
            { kind, id },
          ],
        });
      }
      seen.set(id, kind);
    }
  }
}

function unknown(kind: EntryKind, entry: string, field: string, target: EntryKind, id: string): MetadataError {
  return new MetadataError('unknown_reference', `${kind} ${entry}: ${field} names unknown ${target} "${id}"`, {
    entry,
    field,
    id,
  });
}

function requireAll(
  known: ReadonlySet<string>,
  kind: EntryKind,
  entry: string,
  field: string,
  target: EntryKind,
  ids: readonly string[] | undefined,
): void {
  for (const id of ids ?? []) {
    if (!known.has(id)) throw unknown(kind, entry, field, target, id);
  }
}

/**
 * Refuses `unknown_reference` ({ entry, field, id }) for every relation of FR-032 naming an entry that does not exist,
 * and for a parameter whose `page` does not list it; refuses `page_cycle` for a `parentPageId` chain that loops.
 */
export function checkReferences(view: AuthoringView): void {
  const parameterIds = new Set(view.parameters.map((p) => p.id));
  const pages = new Map(view.pages.map((p) => [p.id, p]));
  const pageIds = new Set(pages.keys());
  const featureIds = new Set(view.features.map((f) => f.id));
  const patternIds = new Set(view.patterns.map((p) => p.id));

  for (const p of view.parameters) {
    requireAll(parameterIds, 'parameter', p.id, 'relatedParameterIds', 'parameter', p.relatedParameterIds);
    if (p.page !== undefined) {
      const home = pages.get(p.page);
      if (home === undefined) throw unknown('parameter', p.id, 'page', 'page', p.page);
      if (!home.parameterIds.includes(p.id)) {
        throw new MetadataError(
          'unknown_reference',
          `parameter ${p.id}: page names page "${p.page}", whose parameterIds do not list it`,
          { entry: p.id, field: 'page', id: p.page },
        );
      }
    }
  }
  for (const page of view.pages) {
    requireAll(parameterIds, 'page', page.id, 'parameterIds', 'parameter', page.parameterIds);
    if (page.parentPageId !== undefined && !pageIds.has(page.parentPageId)) {
      throw unknown('page', page.id, 'parentPageId', 'page', page.parentPageId);
    }
  }
  for (const f of view.features) {
    requireAll(parameterIds, 'feature', f.id, 'relatedParameterIds', 'parameter', f.relatedParameterIds);
    requireAll(pageIds, 'feature', f.id, 'relatedPageIds', 'page', f.relatedPageIds);
  }
  for (const h of view.scenarioHints) {
    requireAll(featureIds, 'scenarioHint', h.id, 'relatedFeatureIds', 'feature', h.relatedFeatureIds);
    requireAll(parameterIds, 'scenarioHint', h.id, 'requiredParameterIds', 'parameter', h.requiredParameterIds);
    if (h.suggestedMidiPatternId !== undefined && !patternIds.has(h.suggestedMidiPatternId)) {
      throw unknown('scenarioHint', h.id, 'suggestedMidiPatternId', 'pattern', h.suggestedMidiPatternId);
    }
  }

  // Every parent exists now; walk each chain with a visited set (plan section 3.10).
  for (const start of view.pages) {
    const chain = [start.id];
    let parent = start.parentPageId;
    while (parent !== undefined) {
      const at = chain.indexOf(parent);
      if (at >= 0) {
        const cycle = chain.slice(at);
        const entry = chain[chain.length - 1] ?? start.id;
        throw new MetadataError(
          'page_cycle',
          `page ${entry}: parentPageId "${parent}" closes the cycle ${[...cycle, parent].join(' -> ')}`,
          { entry, field: 'parentPageId', id: parent, cycle },
        );
      }
      chain.push(parent);
      parent = pages.get(parent)?.parentPageId;
    }
  }
}
