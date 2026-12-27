// The rules of the Krate Demo Phase 16 trial (specs/krate-demo-phase16 plan.md section 3.9, PD1; spec FR-012 to FR-014):
// the request, the fixed texts, a change that a viewer can see, and the count. The trial, the acceptance script and the
// guide's test read them from here. Pure: no file access and no process. The caller hands in the application's functions
// as `app`: indexCatalog (src/validator/catalog.ts), resolveSegment and releaseModel (timeline.ts), indexSchema and
// visibleIn (presentation-state.ts), and followView (presentation-walk.ts).
import { countTrial, requestProblems, REQUEST_TEMPLATE } from '../../krate-demo-phase8/evidence/lane-common.mjs';

// ---- the request and the fixed texts (plan section 3.9.1) -----------------------------------------------------------

/** The two placeholders of REQUEST_LINES. */
export const MANUAL_URL = '<manual URL>';
export const MANUAL_SHA256 = '<manual SHA-256>';

const PHASE8_LINES = REQUEST_TEMPLATE.split('\n');   // eleven, the last one empty

export const REQUEST_LINES = Object.freeze([
  ...PHASE8_LINES,
  'The file must also have all of this:',
  '',
  '- At least one page or control shown with a presentation or select_page action.',
  '- At least two different parameters changed with set_parameter or sweep_parameter.',
  '- For at least two of the parameters that change, one change that a viewer can see: the page with the parameter\'s '
    + 'control is on screen from at least 0.1 seconds before the change starts until at least 0.6 seconds after it has '
    + 'ended, in the same segment, with no popup open, no other change of the same parameter, no preset load and no set of '
    + 'a parameter that is not automatable in that time.',
  '- That change leaves the parameter with a clearly visible change from the value it had. After a preset load, a preset in '
    + 'the segment\'s entry included, or after a set of a parameter that is not automatable, the value of every other '
    + 'parameter is unknown: set the parameter once before you show its change.',
  '- A MIDI phrase.',
  '- demoType, with the video type given above.',
  `- provenance, with manualUrl ${MANUAL_URL}, manualSha256 ${MANUAL_SHA256} and your own model name as model.`,
]);

/** request.md as `start` writes it: both placeholders filled in. The user fills in the fields. */
export function requestText({ manualUrl, manualSha256 }) {
  const text = `${REQUEST_LINES.join('\n')}\n`;
  return text.replaceAll(MANUAL_URL, () => manualUrl).replaceAll(MANUAL_SHA256, () => manualSha256);
}

/** Why the request does not keep to the template; [] when it does. Phase 8 judges the first eleven lines. */
export function requestProblems16(text, catalog, { manualUrl, manualSha256 }) {
  const linesOf = (t) => t.replaceAll('\r\n', '\n').split('\n');
  const own = PHASE8_LINES.length;
  const lines = linesOf(text);
  const problems = requestProblems(lines.slice(0, own).join('\n'), catalog);
  const wanted = linesOf(requestText({ manualUrl, manualSha256 }));
  if (lines.length !== wanted.length) {
    problems.push(`${lines.length} lines, the request has ${wanted.length}: a line was added or removed`);
  }
  for (let i = own; i < Math.min(lines.length, wanted.length); i++) {
    if (lines[i] !== wanted[i]) problems.push(`line ${i + 1} "${lines[i]}" differs from the request's "${wanted[i]}"`);
  }
  return problems;
}

export const PASTE_SENTENCE = 'Fix the findings in this report and return the whole corrected file.';

/** One text per point of FR-014. */
export const ITEMS = Object.freeze({
  1: 'a page or a control shown with a presentation or select_page action',
  2: 'a change of at least two different parameters',
  3: 'for at least two of the changed parameters, one change that a viewer can see (the control on screen from 0.1 seconds '
    + 'before the change until 0.6 seconds after it, in the same segment, with no popup open, no other change of the same '
    + 'parameter, no preset load and no set of a parameter that is not automatable in that time, and a clearly visible '
    + 'change from the value it had, which is unknown after a preset load or such a set until the file sets the parameter '
    + 'again)',
  4: 'a MIDI phrase',
  5: 'demoType',
  6: 'provenance with the manual\'s SHA-256 from the request and the name of the model',
});

/** The message of a valid round that lacks these points. */
export function incompleteSentence(points) {
  const items = points.map((p) => ITEMS[p]).join('; ');
  return `The file is valid, but the request asks for more. Missing: ${items}. Return the whole corrected file.`;
}

// ---- a change that can be seen (plan section 3.9.2) -----------------------------------------------------------------

/** The smallest change of a continuous parameter, as a part of its normalised range. */
export const MIN_CHANGE = 0.10;
/** The control shows this long before the change; the frame before the change needs it. */
export const LEAD_MS = 100;
/** The frame after the change is the first one at least this long after its end. */
export const AFTER_MS = 500;
/** That frame, and the alignment of picture and sound, can each be one frame late. */
export const TAIL_MS = 100;

/** The SDK's step of a normalised value (extern/vst3sdk/pluginterfaces/base/futils.h:92-97). */
const stepOf = (value, stepCount) => Math.min(stepCount, Math.floor(value * (stepCount + 1)));

function largeEnough(parameter, before, after) {
  const { stepCount } = parameter;
  if (stepCount !== undefined && stepCount !== 0) return stepOf(before, stepCount) !== stepOf(after, stepCount);
  // In millionths, because 0.6 - 0.5 is less than 0.1 in binary.
  return Math.round(Math.abs(before - after) * 1e6) >= Math.round(MIN_CHANGE * 1e6);
}

/** The value each transition starts from, by path; undefined when the file does not say. The rule is resolveSegment's. */
function valuesBefore(resolved, parameters) {
  const known = new Map([...parameters].map(([id, p]) => [id, p.defaultNormalizedValue]));
  if (resolved.entry.presetId !== undefined) known.clear();
  for (const { parameterId, value } of resolved.entry.parameters) {
    if (!parameters.get(parameterId).isAutomatable) known.clear();
    known.set(parameterId, value);
  }
  const clears = new Set(resolved.clears.map((c) => c.path));
  const transitions = new Map(resolved.transitions.map((t) => [t.path, t]));
  const before = new Map();
  for (const { path } of resolved.actions) {
    const transition = transitions.get(path);
    if (transition !== undefined) before.set(path, known.get(transition.parameterId));
    if (clears.has(path)) known.clear();
    if (transition !== undefined) known.set(transition.parameterId, transition.restsAt);
  }
  return before;
}

/** What the editor shows and from when until when: [{ view, from, to }], the last one until the segment's end. */
function viewSpans(segment, resolved, index, presentation, pages, app) {
  const actions = segment.actions
    .map((action, k) => ({ index: k, atMs: resolved.actions[k].atMs, action }))
    .filter(({ action }) => action.type === 'select_page' || action.type === 'presentation');
  // followView gives the view before each action, so a harmless last one gives the view after the real ones.
  actions.push({ index: segment.actions.length, atMs: resolved.durationMs,
    action: { type: 'presentation', action: 'clear_all_highlights' } });
  const views = app.followView({
    index, tables: { catalog: { pages } }, segment: { actions },
    entry: {
      ...(segment.entry?.pageId === undefined ? {} : { pageId: segment.entry.pageId }),
      panels: (segment.entry?.panels ?? []).map((p, k) => ({ index: k, ...p })),
    },
    capabilities: presentation.capabilities.capabilities,
    maxHighlights: presentation.capabilities.maxHighlights,
  });
  return views.map((view, k) => ({ view, from: k === 0 ? 0 : actions[k - 1].atMs, to: actions[k].atMs }));
}

/** When a popup that the file opened is open: from `open` to its `close`, a reset or the segment's end. */
function popupSpans(segment, resolved, index) {
  const spans = [];
  const open = new Map();
  const close = (id, to) => {
    if (open.has(id)) spans.push({ from: open.get(id), to });
    open.delete(id);
  };
  const closeAll = (to) => [...open.keys()].forEach((id) => close(id, to));
  segment.actions.forEach((a, k) => {
    if (a.type !== 'presentation') return;
    const { atMs } = resolved.actions[k];
    if (a.action === 'reset_presentation_state') closeAll(atMs);
    else if (a.action === 'close') close(a.elementId, atMs);
    else if (a.action === 'open' && index.byId.get(a.elementId)?.type === 'popup' && !open.has(a.elementId)) {
      open.set(a.elementId, atMs);
    }
  });
  closeAll(resolved.durationMs);
  return spans;
}

/**
 * The parameter changes of a valid file that a viewer can see (FR-014 point 3), in file order:
 * [{ segmentId, parameterId, actionPath, elementId, before, after, startMs, endMs }].
 */
export function visibleChanges(demo, snapshot, app) {
  const { presentation } = snapshot;
  if (presentation === undefined) return [];
  const catalog = app.indexCatalog(snapshot);
  const index = app.indexSchema(presentation.schema, snapshot.authoring.coveredElements);
  const release = app.releaseModel({}, undefined);   // the default: it moves notes only, and no note is read here
  const pages = [...catalog.pages];

  return demo.segments.flatMap((segment, s) => {
    const resolved = app.resolveSegment(segment, s, catalog, release);
    const before = valuesBefore(resolved, catalog.parameters);
    const views = viewSpans(segment, resolved, index, presentation, pages, app);
    const popups = popupSpans(segment, resolved, index);

    return resolved.transitions.flatMap((t) => {
      const from = t.startMs - LEAD_MS;
      const to = t.endMs + AFTER_MS + TAIL_MS;
      // What starts exactly at the window's end or ends exactly at its start is outside it.
      const inWindow = (start, end) => start < to && end > from;
      const valueBefore = before.get(t.path);
      if (valueBefore === undefined || !largeEnough(catalog.parameters.get(t.parameterId), valueBefore, t.restsAt)) return [];
      if (from < 0 || to > resolved.durationMs) return [];
      if (resolved.transitions.some((o) => o !== t && o.parameterId === t.parameterId && inWindow(o.startMs, o.endMs))) return [];
      if (resolved.clears.some((c) => c.path !== t.path && inWindow(c.atMs, c.atMs))) return [];
      if (popups.some((p) => inWindow(p.from, p.to))) return [];

      const shown = views.filter((v) => inWindow(v.from, v.to));
      const control = presentation.schema.elements.find((e) => e.relatedParameters?.includes(t.parameterId)
        && shown.every(({ view }) => app.visibleIn(index, view, e.id).ok));
      if (control === undefined) return [];
      return [{ segmentId: segment.id, parameterId: t.parameterId, actionPath: t.path, elementId: control.id,
        before: valueBefore, after: t.restsAt, startMs: t.startMs, endMs: t.endMs }];
    });
  });
}

/** The points of FR-014 that a valid file lacks, ascending. */
export function missingItems(demo, snapshot, { manualSha256 }, app) {
  const actions = demo.segments.flatMap((s) => s.actions);
  const has = (...types) => actions.some((a) => types.includes(a.type));
  const changed = new Set(actions.filter((a) => a.type === 'set_parameter' || a.type === 'sweep_parameter')
    .map((a) => a.parameterId));
  const seen = new Set(visibleChanges(demo, snapshot, app).map((c) => c.parameterId));
  const { provenance } = demo;
  const present = {
    1: has('presentation', 'select_page'),
    2: changed.size >= 2,
    3: seen.size >= 2,
    4: has('midi'),
    5: demo.demoType !== undefined,
    6: provenance?.manualSha256 === manualSha256 && (provenance?.model ?? '').trim() !== '',
  };
  return Object.keys(ITEMS).map(Number).filter((point) => !present[point]);
}

// ---- the count (plan section 3.9.3; FR-013) --------------------------------------------------------------------------

/**
 * rounds: [{ round, errors, missing: [points] }] in order. A valid round counts its missing points as Phase 8 counts
 * errors, so the first complete round is the bar round. The limit of six rounds is countTrial's.
 */
export function countRounds(rounds) {
  const verdict = countTrial(rounds.map((r) => ({ round: r.round, errors: r.errors > 0 ? r.errors : r.missing.length })));
  const last = rounds.at(-1);
  return {
    barRound: verdict.firstValidRound,
    pasteBacks: verdict.pasteBacks,
    polishRounds: verdict.polishRounds,
    lastComplete: last !== undefined && last.errors === 0 && last.missing.length === 0,
    meetsBar: verdict.meetsBar,
  };
}
