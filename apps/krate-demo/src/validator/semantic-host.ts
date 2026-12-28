// Host support, presentation and audio conditions (spec FR-028, FR-029; plan section 3.10, PD19; the pages, the entry
// members, visibility and the highlight count: specs/krate-demo-phase12/plan.md section 3.8, FR-021 to FR-026, FR-068).
// One of the seven semantic rule families behind semantic.ts (specs/krate-demo-phase7/tasks.md correction 1). Report
// paths of the findings without a natural member follow tasks.md correction 13.

import { finding, nearestIds } from './findings.ts';
import type { Finding } from './findings.ts';
import { pointer, resolvePointer } from './pointer.ts';
import type { AcceptedPresentationSchema, PresentationIntake } from './presentation-intake.ts';
import { indexSchema } from './presentation-state.ts';
import type { PresentationIndex } from './presentation-state.ts';
import { walkPresentation } from './presentation-walk.ts';
import type { WalkAction, WalkEntry, WalkProblem } from './presentation-walk.ts';
import type { FamilyInput } from './semantic-input.ts';
import type { DemoFileAction, ElementAction, EntryState } from './types.ts';

/** contracts/presentation/perform-presentation-action.schema.json:17 (`durationMs` 1 to 600000; only `highlight`
 *  takes `arguments`, :25-28), the range DS13 checks. */
const HIGHLIGHT_DURATION = { min: 1, max: 600_000 } as const;

function isObject(value: unknown): value is Readonly<Record<string, unknown>> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

type Panel = NonNullable<EntryState['panels']>[number];

interface SegmentParts {
  readonly index: number;
  readonly actions: readonly { readonly index: number; readonly path: string; readonly action: DemoFileAction }[];
  readonly pageId: string | undefined;
  readonly panels: readonly { readonly index: number; readonly path: string; readonly panel: Panel }[];
}

/**
 * The parts of each segment the schema phase left valid, in file order, each with its pointer (PD8: element rules run on
 * every element `valid` admits). A segment or a member of the wrong shape has its own schema finding and yields nothing.
 */
function validParts(input: FamilyInput): readonly SegmentParts[] {
  const segments: unknown = input.doc.segments;
  if (!Array.isArray(segments)) return [];
  const itemsAt = (value: unknown, ...at: readonly (string | number)[]): { index: number; path: string; item: unknown }[] =>
    (Array.isArray(value) ? value : [])
      .map((item: unknown, index) => ({ index, path: pointer(...at, index), item }))
      .filter(({ path }) => input.valid(path));
  return segments.flatMap((segment: unknown, i): SegmentParts[] => {
    if (!isObject(segment)) return [];
    const entry = isObject(segment.entry) ? segment.entry : {};
    return [{
      index: i,
      actions: itemsAt(segment.actions, 'segments', i, 'actions')
        .map(({ index, path, item }) => ({ index, path, action: item as DemoFileAction })),
      pageId: typeof entry.pageId === 'string' && input.valid(pointer('segments', i, 'entry', 'pageId')) ? entry.pageId : undefined,
      panels: itemsAt(entry.panels, 'segments', i, 'entry', 'panels')
        .map(({ index, path, item }) => ({ index, path, panel: item as Panel })),
    }];
  });
}

/** The element and its allowed actions (DS13). `by` is what names the element; `asks` is the member that asks for `action`. */
function elementFinding(
  schema: AcceptedPresentationSchema, elementId: string, elementAt: string, by: string,
  action: ElementAction, asks: { readonly at: string; readonly value: string },
): Finding | undefined {
  const element = schema.elements.find((e) => e.id === elementId);
  if (element === undefined) {
    return finding('unknown_element', elementAt, {
      value: elementId,
      allowed: nearestIds(schema.elements.map((e) => e.id), elementId),
      message: `${by} names the element ${elementId}, which the presentation schema of ${schema.pluginId} does not declare`,
    });
  }
  if (element.actions.includes(action)) return undefined;
  return finding('unsupported_action', asks.at, {
    value: asks.value,
    allowed: { values: [...element.actions] },
    message: `the element ${element.id} allows ${element.actions.join(', ')}, not ${action}`,
  });
}

/** The three rules an accepted schema feeds (DS13): the element, its allowed actions, and `arguments`. */
function elementFindings(
  schema: AcceptedPresentationSchema, path: string, action: Extract<DemoFileAction, { type: 'presentation'; elementId: string }>,
): Finding[] {
  const out: Finding[] = [];
  const found = elementFinding(schema, action.elementId, `${path}/elementId`, `the ${action.action}`,
    action.action, { at: `${path}/action`, value: action.action });
  if (found !== undefined) out.push(found);

  const args = action.arguments;
  if (args === undefined) return out;
  if (action.action !== 'highlight') {
    out.push(finding('invalid_action_arguments', `${path}/arguments`, {
      value: args,
      allowed: { description: 'no arguments: only highlight takes arguments' },
      message: `the ${action.action} carries arguments, but only highlight takes them`,
    }));
    return out;
  }
  if (args.style !== undefined && !schema.highlightStyles.includes(args.style)) {
    out.push(finding('invalid_action_arguments', `${path}/arguments/style`, {
      value: args.style,
      allowed: { values: [...schema.highlightStyles] },
      message: `the highlight style ${args.style} is not one of the schema's highlight styles `
        + `(${schema.highlightStyles.join(', ')})`,
    }));
  }
  if (args.durationMs !== undefined
    && (args.durationMs < HIGHLIGHT_DURATION.min || args.durationMs > HIGHLIGHT_DURATION.max)) {
    out.push(finding('invalid_action_arguments', `${path}/arguments/durationMs`, {
      value: args.durationMs,
      allowed: { min: HIGHLIGHT_DURATION.min, max: HIGHLIGHT_DURATION.max },
      message: `the highlight lasts ${String(args.durationMs)} ms; it may last ${String(HIGHLIGHT_DURATION.min)} to `
        + `${String(HIGHLIGHT_DURATION.max)} ms`,
    }));
  }
  return out;
}

/** PD19: a second member of `entry.panels` for one element, and the members without one. */
function splitDuplicates(panels: SegmentParts['panels']): { readonly unique: SegmentParts['panels']; readonly findings: readonly Finding[] } {
  const seen = new Set<string>();
  const unique: SegmentParts['panels'][number][] = [];
  const findings: Finding[] = [];
  for (const item of panels) {
    const { elementId } = item.panel;
    if (seen.has(elementId)) {
      findings.push(finding('duplicate_id', `${item.path}/elementId`, {
        value: elementId,
        allowed: { description: 'an element that no other member of this entry.panels names' },
        message: `entry.panels names the element ${elementId} twice`,
        fixHint: 'Name each element once in `entry.panels`.',
      }));
    } else {
      seen.add(elementId);
      unique.push(item);
    }
  }
  return { unique, findings };
}

/**
 * Without an accepted schema no page, element, action or argument is checked (PD19): one finding for each member that
 * needs the schema. An unknown page is the references family's alone.
 */
function unavailableFindings(
  input: FamilyInput, segment: SegmentParts, presentation: Exclude<PresentationIntake, { status: 'accepted' }>,
): Finding[] {
  const why = presentation.status === 'absent' ? 'no presentation schema was supplied' : presentation.reason;
  const unavailable = (path: string, value: unknown, what: string): Finding => finding('presentation_unavailable', path, {
    value,
    allowed: { description: `a presentation schema of API version 1 for plugin ${input.catalog.pluginId}` },
    message: `${what} cannot be checked or performed: ${why}`,
  });

  const out: Finding[] = [];
  const entryAt = (member: string): string => pointer('segments', segment.index, 'entry', member);
  if (segment.pageId !== undefined && input.catalog.pages.has(segment.pageId)) {
    out.push(unavailable(entryAt('pageId'), segment.pageId, 'the start page of the segment'));
  }
  if (segment.panels.length > 0) {
    out.push(unavailable(entryAt('panels'), resolvePointer(input.doc, entryAt('panels')).value, 'the panels the segment starts with'));
  }
  for (const { path, action } of segment.actions) {
    if (action.type === 'presentation') out.push(unavailable(`${path}/action`, action.action, `the ${action.action}`));
    else if (action.type === 'select_page' && input.catalog.pages.has(action.pageId)) {
      out.push(unavailable(`${path}/pageId`, action.pageId, 'the select_page'));
    }
  }
  return out;
}

/** Why the element does not show, in the message of `element_unavailable`. */
function hiddenWhy({ need, elementId }: Extract<WalkProblem, { kind: 'element_unavailable' }>): string {
  switch (need) {
    case 'select_tab': return `the tab ${elementId} is not selected`;
    case 'expand_panel': return `the panel ${elementId} is collapsed`;
    case 'collapse_panel': return `the open panel ${elementId} covers it`;
  }
}

/** The finding of one problem of the walk. */
function walkFinding(input: FamilyInput, segment: SegmentParts, problem: WalkProblem): Finding {
  const { at } = problem;
  const path = typeof at === 'number' ? pointer('segments', segment.index, 'actions', at)
    : 'entry' in at ? pointer('segments', segment.index, 'entry')
      : pointer('segments', segment.index, 'entry', 'panels', at.entryPanel);
  const isPage = typeof at === 'number'
    ? segment.actions.some((a) => a.index === at && a.action.type === 'select_page') : 'entry' in at;
  const named = `${path}/${isPage ? 'pageId' : 'elementId'}`;
  switch (problem.kind) {
    case 'element_unavailable':
      return finding('element_unavailable', named, {
        value: problem.wanted,
        allowed: { values: [problem.elementId] },
        message: `${problem.wanted} does not show at this point: ${hiddenWhy(problem)}`,
      });
    case 'too_many_highlights': {
      const showing = problem.showing.join(', ');
      return finding('too_many_highlights', named, {
        value: resolvePointer(input.doc, named).value,
        allowed: { description: `at most ${String(problem.max)} highlights at once; showing: ${showing}` },
        message: `the plugin shows at most ${String(problem.max)} highlights at once, and at this point it shows ${showing}`,
      });
    }
    case 'page_without_tab':
      return finding('action_not_supported', named, {
        value: problem.pageId,
        allowed: problem.pagesWithTab.length === 0
          ? { description: 'no page: the presentation schema has no tab for any page of the catalog' }
          : { values: [...problem.pagesWithTab] },
        message: `the page ${problem.pageId} cannot be selected: the presentation schema of ${input.catalog.pluginId} has no `
          + 'tab with its ID that allows select',
      });
    case 'highlighting_not_offered':
      return finding('unsupported_action', `${path}/action`, {
        value: 'clear_all_highlights',
        allowed: { values: ['reset_presentation_state'] },
        message: `the plugin ${input.catalog.pluginId} does not offer highlighting, so it cannot perform clear_all_highlights`,
      });
  }
}

/** The element checks, then the walk over every action, page and panel they and `unknown_page` left without a finding. */
function acceptedFindings(
  input: FamilyInput, segment: SegmentParts, presentation: Extract<PresentationIntake, { status: 'accepted' }>, index: PresentationIndex,
): Finding[] {
  const { schema, capabilities, maxHighlights } = presentation;
  const out: Finding[] = [];
  const pages = input.catalog.pages;

  const panels: WalkEntry['panels'][number][] = [];
  for (const { index: k, path, panel: { elementId, expanded } } of segment.panels) {
    const at = `${path}/elementId`;
    const found = elementFinding(schema, elementId, at, 'entry.panels', expanded ? 'expand' : 'collapse', { at, value: elementId });
    if (found === undefined) panels.push({ index: k, elementId, expanded });
    else out.push(found);
  }

  // Without its resolved times (another part of the segment has a schema finding) only what no other action decides is
  // reported.
  const resolved = input.segments.find((s) => s.index === segment.index);
  const actions: WalkAction[] = [];
  for (const { index: j, path, action } of segment.actions) {
    if (action.type === 'select_page') {
      if (!pages.has(action.pageId)) continue;
    } else if (action.type === 'presentation') {
      const found = 'elementId' in action ? elementFindings(schema, path, action) : [];
      out.push(...found);
      if (found.length > 0) continue;
    } else continue;
    actions.push({ index: j, atMs: resolved?.actions[j]?.atMs ?? 0, action });
  }

  const problems = walkPresentation({
    index, tables: { catalog: { pages: [...pages] } }, segment: { actions },
    entry: { ...(segment.pageId !== undefined && pages.has(segment.pageId) ? { pageId: segment.pageId } : {}), panels },
    capabilities, maxHighlights,
  });
  for (const problem of problems) {
    if (resolved === undefined && problem.kind !== 'page_without_tab' && problem.kind !== 'highlighting_not_offered') continue;
    out.push(walkFinding(input, segment, problem));
  }
  return out;
}

/** Every rule about pages, elements and highlights, segment by segment. */
function presentationFindings(input: FamilyInput, segments: readonly SegmentParts[]): Finding[] {
  const { presentation } = input.context;
  let check: (segment: SegmentParts) => Finding[];
  if (presentation.status === 'accepted') {
    const index = indexSchema(presentation.schema, input.context.snapshot.authoring.coveredElements);
    check = (segment) => acceptedFindings(input, segment, presentation, index);
  } else {
    check = (segment) => unavailableFindings(input, segment, presentation);
  }
  return segments.flatMap((segment) => {
    const { unique, findings } = splitDuplicates(segment.panels);
    return [...findings, ...check({ ...segment, panels: unique })];
  });
}

/** FR-029: the run's sample rate among the host's rates and its block size within the host's range, at `/pluginId`. */
function runConfigurationFindings(input: FamilyInput): Finding[] {
  const { hostProfile, runConfiguration: run } = input.context;
  const rateOk = hostProfile.sampleRates.includes(run.sampleRate);
  const blockOk = run.blockSize >= hostProfile.blockSize.min && run.blockSize <= hostProfile.blockSize.max;
  if (rateOk && blockOk) return [];

  const rates = hostProfile.sampleRates.join(', ');
  const block = `${String(hostProfile.blockSize.min)} to ${String(hostProfile.blockSize.max)}`;
  const problems: string[] = [];
  if (!rateOk) problems.push(`the sample rate ${String(run.sampleRate)} Hz is not one of the host's rates (${rates} Hz)`);
  if (!blockOk) problems.push(`the block size ${String(run.blockSize)} is outside the host's range, ${block}`);
  return [finding('run_configuration_unsupported', '/pluginId', {
    value: resolvePointer(input.doc, '/pluginId').value,
    allowed: !blockOk && !rateOk
      ? { description: `a sample rate of ${rates} Hz and a block size of ${block}` }
      : !rateOk ? { values: [...hostProfile.sampleRates] } : { min: hostProfile.blockSize.min, max: hostProfile.blockSize.max },
    message: problems.join('; '),
  })];
}

export function hostFindings(input: FamilyInput): readonly Finding[] {
  const { pluginFacts } = input.context;
  const segments = validParts(input);
  const out: Finding[] = [...presentationFindings(input, segments), ...runConfigurationFindings(input)];

  if (pluginFacts !== undefined) {
    const note = segments.flatMap((s) => s.actions).find(({ action }) => action.type === 'midi');
    if (note !== undefined && pluginFacts.buses.eventInputs === 0) {
      out.push(finding('plugin_has_no_event_input', note.path, {
        value: note.action,
        allowed: { description: 'no note, chord, events or pattern: the plugin has no event input' },
        message: `the file plays notes from ${note.path} on, but the plugin has 0 event inputs`,
      }));
    }
    if (pluginFacts.buses.audioOutputs.length === 0) {
      out.push(finding('plugin_has_no_audio_output', '/pluginId', {
        value: resolvePointer(input.doc, '/pluginId').value,
        allowed: { description: 'a plugin with at least one audio output bus' },
        message: `the plugin ${input.catalog.pluginId} has 0 audio output buses, so its sound cannot be recorded`,
      }));
    }
  }
  return out;
}
