// The rules of the Krate Demo Phase 22 trials (specs/krate-demo-phase22 plan.md sections 3.10 and 10; spec FR-009, "Rules of
// T22"): the request, the type check, the fixed sentences and the changed copy of a snapshot. The trial, lane B22 and the
// guide's test read them from here. Pure: no file access and no process.
import { MANUAL_SHA256, MANUAL_URL, PASTE_SENTENCE } from '../../krate-demo-phase16/evidence/trial-rules.mjs';

export { MANUAL_SHA256, MANUAL_URL, PASTE_SENTENCE };

// ---- the request (plan section 3.10) --------------------------------------------------------------------------------

/** The request's line for each of the six fields. */
export const FIELDS = Object.freeze({
  type: 'Video type:',
  duration: 'Approximate duration:',
  audience: 'Audience:',
  tone: 'Tone:',
  depth: 'Depth:',
  musicalStyle: 'Musical style:',
});

export const REQUEST_LINES = Object.freeze([
  '# Request',
  '',
  'Write one demo file for the plugin of the attached authoring pack, from the pack and the attached manual.',
  '',
  ...Object.values(FIELDS),
  '',
  'The file must follow the section of AUTHORING.md for this video type. It must also have both of these:',
  '',
  '- demoType, with the video type given above.',
  `- provenance, with manualUrl ${MANUAL_URL}, manualSha256 ${MANUAL_SHA256} and your own model name as model.`,
]);

/** The request with the manual's two values and the given fields filled in; a field that is not given stays empty. */
export function requestText({ manualUrl, manualSha256, ...fields }) {
  const values = new Map(Object.entries(FIELDS).map(([field, line]) => [line, fields[field]]));
  const lines = REQUEST_LINES.map((line) => (values.get(line)
    ? `${line} ${values.get(line)}`
    : line.replace(MANUAL_URL, () => manualUrl).replace(MANUAL_SHA256, () => manualSha256)));
  return `${lines.join('\n')}\n`;
}

// ---- the type check (spec "Rules of T22") ---------------------------------------------------------------------------

const IN_DEPTH = ['feature_deep_dive', 'sound_design_tutorial'];
const MIN_USED_WAITS = 3;

/** One fixed sentence for each thing that a valid file can lack. */
export const SENTENCES = Object.freeze({
  type: 'The file must have the video type of the request as demoType and follow the section of AUTHORING.md for it.',
  provenance: 'The file must have provenance with the manualUrl and the manualSha256 of the request and your own model name as '
    + 'model.',
  narrationWaits: 'At least three segments must talk first and then let the viewer listen: a wait with untilNarrationEnds true, '
    + 'and after it a note.',
});

/**
 * The sentences for what a valid file lacks, in the order of SENTENCES; [] when it lacks nothing.
 * `app.hasUsedNarrationWait(segment, index)` says whether a note follows a narration wait of this segment of the file. The
 * caller makes it from the application's hasUsedNarrationWait and resolveSegment (src/validator/timeline.ts).
 */
export function typeProblems(demo, { type, manualSha256 }, app) {
  const { provenance } = demo;
  const filled = (text) => (text ?? '').trim() !== '';
  const problems = [];
  if (demo.demoType !== type) problems.push(SENTENCES.type);
  if (!filled(provenance?.manualUrl) || provenance.manualSha256 !== manualSha256 || !filled(provenance.model)) {
    problems.push(SENTENCES.provenance);
  }
  if (IN_DEPTH.includes(type) && demo.segments.filter((s, i) => app.hasUsedNarrationWait(s, i)).length < MIN_USED_WAITS) {
    problems.push(SENTENCES.narrationWaits);
  }
  return problems;
}

/** The next message after a valid round that has these problems. */
export function incompleteMessage(problems) {
  return `The file is valid, but the request asks for more. ${problems.join(' ')} Return the whole corrected file.`;
}

// ---- the changed copy (plan section 10) -----------------------------------------------------------------------------

/** The version with its last part that is not 0 lowered by one. */
function lowerVersion(version) {
  const parts = version.split('.').map(Number);
  const at = parts.findLastIndex((part) => part > 0);
  return parts.with(at, parts[at] - 1).join('.');
}

/**
 * The snapshot as an older version of the plugin might have given it: without one parameter and one plugin preset, with a
 * lower version and another bundle hash. References to the two entries stay. The parameter is the first one of a feature
 * that a file may set and that has a control, so that a demonstration can show it as new.
 */
export function changedCopy(snapshot) {
  const copy = structuredClone(snapshot);
  const { authoring, adapter } = copy;

  const parameters = new Map(authoring.parameters.map((p) => [p.id, p]));
  const shown = new Set(copy.presentation.schema.elements.flatMap((e) => e.relatedParameters ?? []));
  const parameterId = authoring.features.flatMap((f) => f.relatedParameterIds)
    .find((id) => shown.has(id) && parameters.get(id).isAutomatable && !parameters.get(id).isReadOnly);
  authoring.parameters = authoring.parameters.filter((p) => p.id !== parameterId);
  adapter.parameters = adapter.parameters.filter((p) => p.semanticId !== parameterId);

  const presetId = authoring.presets[0].id;
  authoring.presets = authoring.presets.filter((p) => p.id !== presetId);
  adapter.presets = adapter.presets.filter((p) => p.presetId !== presetId);

  const version = lowerVersion(copy.plugin.version);
  copy.plugin.version = version;
  authoring.plugin.version = version;
  copy.build.pluginVersion = version;
  const hash = copy.build.bundleSha256;
  copy.build.bundleSha256 = `${hash.startsWith('0') ? '1' : '0'}${hash.slice(1)}`;
  return copy;
}
