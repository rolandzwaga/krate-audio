// What must hold of a plugin's presentation schema before a snapshot stores it (specs/krate-demo-phase12/plan.md section
// 3.7; FR-019). Pure. The rules a JSON Schema cannot say are those of specs/krate-demo/contracts/presentation-api.md,
// "Element metadata" and "Tab groups".

import type { ContractErrorDocument, PresentationCapabilities, PresentationElement } from '../host/presentation-types.ts';
import { schemaRefusal } from './presentation-refusal.ts';
import type { Problem } from './presentation-refusal.ts';
import type { Snapshot, SnapshotPresentation } from './types.ts';

const quoted = (ids: readonly string[]): string => ids.map((id) => `"${id}"`).join(', ');

function duplicateIds(elements: readonly PresentationElement[]): Problem[] {
  const seen = new Set<string>();
  const problems: Problem[] = [];
  for (const { id } of elements) {
    if (seen.has(id)) problems.push({ elementId: id, text: `element "${id}" is in the schema more than once` });
    seen.add(id);
  }
  return problems;
}

/** Every parent that does not exist, and each cycle once. */
function parentProblems(elements: readonly PresentationElement[]): Problem[] {
  const byId = new Map(elements.map((e) => [e.id, e]));
  const problems: Problem[] = [];
  for (const { id, parent } of elements) {
    if (parent !== undefined && !byId.has(parent)) {
      problems.push({ elementId: id, text: `element "${id}" has the parent "${parent}", which is not in the schema` });
    }
  }
  const done = new Set<string>();
  for (const start of elements) {
    const walk: string[] = [];
    let at: string | undefined = start.id;
    while (at !== undefined && !done.has(at)) {
      done.add(at);
      walk.push(at);
      at = byId.get(at)?.parent;
    }
    // The walk ended at the top, or on an element seen before: a cycle when that one is on this walk.
    if (at !== undefined && walk.includes(at)) {
      const cycle = [...walk.slice(walk.indexOf(at)), at];
      problems.push({ elementId: at, text: `the parents of element "${at}" form a cycle: ${quoted(cycle)}` });
    }
  }
  return problems;
}

/** A tab group is the tabs with the same parent, or without one; it has exactly one default. */
function tabGroupProblems(elements: readonly PresentationElement[]): Problem[] {
  const tabs = elements.filter((e) => e.type === 'tab');
  const problems: Problem[] = [];
  for (const [parent, group] of Map.groupBy(tabs, (t) => t.parent)) {
    const defaults = group.filter((t) => t.default?.selected === true);
    if (defaults.length === 1) continue;
    const where = parent === undefined ? 'at the top level' : `below "${parent}"`;
    // The surplus default, or the group's first tab when there is none.
    const element = defaults[1] ?? group[0];
    if (element === undefined) continue;
    const found = defaults.length === 0 ? 'none is' : `${quoted(defaults.map((t) => t.id))} are`;
    problems.push({
      elementId: element.id,
      text: `of the tabs ${where} (${quoted(group.map((t) => t.id))}) exactly one must be selected by default; ${found}`,
    });
  }
  return problems;
}

function relatedParameterProblems(elements: readonly PresentationElement[], snapshot: Snapshot): Problem[] {
  const known = new Set(snapshot.authoring.parameters.map((p) => p.id));
  return elements.flatMap(({ id, relatedParameters = [] }) => relatedParameters
    .filter((parameter) => !known.has(parameter))
    .map((parameter) => ({
      elementId: id,
      text: `element "${id}" relates to the parameter "${parameter}", which the snapshot does not have`,
    })));
}

/**
 * One entry per problem, with the element it is about when there is one (the text names it too); empty when `p` may be
 * stored in `snapshot`.
 */
export function presentationProblems(p: SnapshotPresentation, snapshot: Snapshot):
  readonly { readonly elementId?: string; readonly text: string }[] {
  const problems: Problem[] = [];
  // The snapshot's shape accepts a plugin's error document in place of either answer.
  const capabilities = p.capabilities as PresentationCapabilities | ContractErrorDocument;
  if ('error' in capabilities) {
    const { code, message } = capabilities.error;
    problems.push({ text: `the presentation capabilities are an error response: ${code}: ${message}` });
  }

  const { schema } = p;
  const refusal = schemaRefusal(schema, snapshot.plugin.id);
  if (refusal !== undefined) return [...problems, refusal];
  if ('pluginId' in capabilities && capabilities.pluginId !== schema.pluginId) {
    problems.push({
      text: `the presentation capabilities are for plugin ${capabilities.pluginId}, but the schema is for plugin ${schema.pluginId}`,
    });
  }
  return [
    ...problems,
    ...duplicateIds(schema.elements),
    ...parentProblems(schema.elements),
    ...tabGroupProblems(schema.elements),
    ...relatedParameterProblems(schema.elements, snapshot),
  ];
}
