// lane-c12.mjs -- lane C12 of Krate Demo Phase 12: presentation actions in real recordings (specs/krate-demo-phase12
// tasks.md T066; plan §10 "C12, in order" and its check table; spec SC-003 (window), SC-013, SC-019, SC-021, SC-025 to
// SC-028, "Lanes" row C12). Lane code: never a gate, never shipped. Run by the main loop only, on the user's unlocked
// desktop, after lane B12 passed for HEAD; no agent runs it. Builds nothing, installs nothing, asks nothing, opens no
// socket and generates no input: the process list is a CIM read, the editor is reached only through the orchestrator's
// commands and the host's own tests.
//
// CLI: node specs/krate-demo-phase12/evidence/lane-c12.mjs            the lane; leaves the frames to be looked at
//      node specs/krate-demo-phase12/evidence/lane-c12.mjs --judge    reads judgement.md and sets the verdict
//
// What the user does first: unlocks the desktop, turns notifications off, leaves the machine alone during the lane, and
// has FFmpeg on PATH or in KRATE_DEMO_FFMPEG.
//
// Preconditions (exit 2 naming the cause, before anything is launched or written): lane B12's record passed for HEAD and
// its binaries still have the recorded SHA-256; Windows; apps/krate-demo/node_modules; the demo files of PROJECTS (T080),
// each run configuration with a `seeds` member and every Profundum one with the update-state seed of lane C9 member for
// member; the OFF bundle present and without the Presentation API (sc027.bundle); an unlocked desktop; busyMachine() null;
// FFmpeg found by the capture controller's own rule.
//
// Steps (plan §10):
//   1 the two hidden window cases of the host;
//   2 presentation-fixture.test.ts, and the "spec B-13" case of host-real.test.ts;
//   3 Profundum's project: init, metadata, export-pack; its snapshot against the committed one, its catalog against the
//     schema the CLI prints, its examples, catalog-sizes.json;
//   4 the eight operations of `krate-demo presentation` on the fixture and on Profundum, and one unknown element;
//   5 the recorded runs: each demo file and its plain copy; takes.json; null.mjs;
//   6 the abort run: `abort` is written at the `action_started` event of the fixed-time action after the `open`. The event
//     comes when the loop reaches that action, whose upload follows only a confirmed must-complete action;
//   7 the OFF bundle, by path from its own build tree, never built here: report, catalog, one good run, one refused file;
//   8 the checks of CHECK_IDS, and one frame at each marker;
//   9 the main loop looks at the frames and answers yes or no in judgement.md; --judge reads it. Until then the lane is
//     `pending-judgement` and has not passed.
// A check that could not be made is a failed one. The seed's hash before and after comes from the host session records;
// for `krate-demo presentation`, which removes its record, from watching its marked settings directory while it runs.
//
// Record: records/lane-c12/ (replaced by each run that passes the preconditions): result.json, runs/<name>/ (run record,
// events, execution logs), frames/, judgement.md, takes.json, null.json, catalog-sizes.json. The projects, the WAV copies
// and the command logs stay under WORK.
//
// Exit codes: 0 passed; 1 a check failed, or the judgement is still open; 2 usage or a failed precondition.

import { spawn, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { performance } from 'node:perf_hooks';
import { setTimeout as delay } from 'node:timers/promises';
import { pathToFileURL } from 'node:url';

import { caseCount } from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import {
  busyMachine, headCommit, phaseBase, RECORDS_DIR, REPO_ROOT, requireLaneB12ForHead, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase12/evidence/lane-c12.mjs';
const USAGE = `usage: node ${SCRIPT} [--judge]`;
const OUT = `${RECORDS_DIR}/lane-c12`;
const RESULT = `${OUT}/result.json`;
const JUDGEMENT = `${OUT}/judgement.md`;
const NULL_SCRIPT = 'specs/krate-demo-phase12/evidence/null.mjs';
const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');

// The lane's own scratch, never the repo: projects, packs, WAV copies, logs, and TEMP of every command it starts.
export const WORK = 'F:/tmp/krate-demo-phase12/lane-c12';
const TMP_DIR = `${WORK}/tmp`;

// The demo files (T080): <dir>/demo.json and <dir>/run-configuration.json. `plugin` is a key of PLUGINS.
const project = (name, plugin, group) => ({ dir: `specs/krate-demo-phase12/evidence/projects/${name}`, plugin, group });
export const PROJECTS = Object.freeze({
  profundum: project('profundum', 'profundum', 'presentation'),
  'profundum-plain': project('profundum-plain', 'profundum', 'plain'),
  fixture: project('fixture', 'fixture', 'presentation'),
  'fixture-plain': project('fixture-plain', 'fixture', 'plain'),
  abort: project('abort', 'profundum', 'abort'),
  off: project('off', 'off', 'off'),
  'off-refused': project('off-refused', 'off', 'off'),
});
const RECORDED = ['profundum', 'profundum-plain', 'fixture', 'fixture-plain'];

const OFF_BUNDLE = 'build/windows-x64-release/VST3/Release/Profundum.vst3';
const CHECK_ABSENT = 'tools/check-presentation-absent.js';
const PROFUNDUM_SIDECAR = 'plugins/profundum/demo/metadata.json';
const FIXTURE_SIDECAR = 'apps/krate-demo/tests/fixtures/metadata/fixture-sidecar.json';
const COMMITTED_SNAPSHOT = 'apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json';
const C9_TAKES = 'specs/krate-demo-phase9/evidence/lane-c9-takes.json';
const HOST_CASES = ['KrateDemoHostWindow_PresentationEditorClosed', 'KrateDemoHostWindow_CloseDuringHighlight'];
const PROFUNDUM_ELEMENTS = 275; // SC-013

// What the eight CLI operations name on each plugin (step 4).
const CLI_ELEMENTS = {
  fixture: { tab: 'main.about_tab', popup: 'controls.mode_popup', control: 'controls.gain_control' },
  profundum: { tab: 'page.advanced', popup: 'the_anchor.anchor_waveform', control: 'the_mass.core_depth' },
};
const UNKNOWN_ELEMENT = 'lane_c12.no_such_element';

const TONE_PANEL = 'controls.tone_panel';
const SCROLL_AREA = 'about.scroll_area';
const REACTION_BAR_MS = 300;

/** Every named check of result.json. The lane passes only when each of them was made and passed. */
export const CHECK_IDS = Object.freeze([
  'sc003.hostCases', 'sc019.optIn', 'sc013.snapshot', 'sc013.elements', 'sc013.examples', 'sc013.sizes',
  'sc021.fixture', 'sc021.profundum', 'sc021.unknownElement',
  'sc025.exit', 'sc025.actions', 'sc025.mustComplete', 'sc025.concurrent', 'sc025.blocks', 'sc025.uiThread',
  'sc025.noAudioThreadCall', 'sc025.null', 'sc025.frames',
  'sc026.exit', 'sc026.actions', 'sc026.mustComplete', 'sc026.concurrent', 'sc026.null', 'sc026.frames', 'sc026.expanded',
  'sc026.scroll', 'sc019.restored',
  'sc027.bundle', 'sc027.report', 'sc027.catalog', 'sc027.plainRun', 'sc027.refused',
  'sc028.popupOpen', 'sc028.exit', 'sc028.reset', 'sc028.notes',
  'seeds', 'noHostLeft',
]);
const FRAME_CHECKS = { profundum: 'sc025.frames', fixture: 'sc026.frames' };

const POLL_MS = 10; // run events
const SEED_POLL_MS = 20; // the settings directory of a `krate-demo presentation` session
// Hang guards, never timing bars.
const RUN_GUARD_MS = 30 * 60_000;
const COMMAND_GUARD_MS = 10 * 60_000;
const TOOL_GUARD_MS = 120_000;
const EXIT_CLOSE_GRACE_MS = 2000;
const HOST_GONE_MS = 5000;

const abs = (p) => path.resolve(REPO_ROOT, p);
const slash = (p) => p.replaceAll('\\', '/');
const errText = (err) => (err instanceof Error ? err.message : String(err));
const tailLines = (text, n) => text.split(/\r?\n/).filter((l) => l.trim() !== '').slice(-n);
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));

// JSON with sorted object keys, for a member-for-member comparison.
function canonical(v) {
  if (Array.isArray(v)) return `[${v.map(canonical).join(',')}]`;
  if (typeof v === 'object' && v !== null) {
    return `{${Object.keys(v).sort().map((k) => `${JSON.stringify(k)}:${canonical(v[k])}`).join(',')}}`;
  }
  return JSON.stringify(v);
}

function listDir(dir) {
  try {
    return fs.readdirSync(dir);
  } catch {
    return [];
  }
}

// ---- the checks (pure; lane-c12.test.mjs). Each returns its problems, none when the check holds. -----------------------
// `logs` are execution logs, each with its `segmentId`; `demo` is a parsed demo file.

const NO_LOG = 'no execution log';
const PRESENTATION_TYPES = ['presentation', 'select_page'];

/** [{ segmentId, path, action }] of every action of the file, in order. */
function actionsOf(demo) {
  return demo.segments.flatMap((s, i) => s.actions.map((action, j) => ({
    segmentId: s.id, path: `/segments/${i}/actions/${j}`, action,
  })));
}

const presentationActions = (demo, ...names) =>
  actionsOf(demo).filter((a) => a.action.type === 'presentation' && names.includes(a.action.action));
const loggedAction = (logs, { segmentId, path: at }) =>
  logs.find((l) => l.segmentId === segmentId)?.actions.find((a) => a.path === at);

export function exitProblems(run, code, state) {
  if (!run) return ['the run did not run'];
  const problems = [];
  if (run.timedOut) problems.push(`${run.label}: ended by the hang guard`);
  if (run.exit.code !== code) problems.push(`${run.label}: exit ${run.exit.code}, required is ${code}`);
  if (run.record === null) problems.push(`${run.label}: no run record`);
  else if (run.record.state !== state) problems.push(`${run.label}: the run record is ${run.record.state}, required is ${state}`);
  return problems;
}

export function actionProblems(demo, logs) {
  const wanted = actionsOf(demo).filter((a) => PRESENTATION_TYPES.includes(a.action.type));
  if (wanted.length === 0) return ['the demo file has no presentation action'];
  const segments = [...new Set(wanted.map((a) => a.segmentId))];
  const missing = segments.filter((id) => !logs.some((l) => l.segmentId === id));
  return [
    ...missing.map((id) => `${id}: ${NO_LOG}`),
    ...wanted.filter((a) => !missing.includes(a.segmentId)).flatMap((a) => {
      const status = loggedAction(logs, a)?.status;
      if (status === 'ok') return [];
      return [`${a.path} (${a.action.action ?? a.action.type}): ${status === undefined ? 'not in the log' : `status ${status}`}`];
    }),
  ];
}

// The confirmation of every presentation action of one timing class at most REACTION_BAR_MS after `from(action)`.
function reactionProblems(logs, timingClass, from) {
  let count = 0;
  const problems = logs.flatMap((log) => log.actions
    .filter((a) => PRESENTATION_TYPES.includes(a.type) && a.timingClass === timingClass)
    .flatMap((a) => {
      count += 1;
      const [start, end] = [from(a), a.live?.completionSample];
      if (!Number.isFinite(start) || !Number.isFinite(end)) return [`${a.path}: no completion time`];
      const took = ((end - start) * 1000) / log.take.sampleRate;
      return took <= REACTION_BAR_MS ? [] : [`${a.path}: confirmed after ${took.toFixed(1)} ms, at most ${REACTION_BAR_MS} ms`];
    }));
  return count === 0 ? [`no ${timingClass} presentation action in the logs`] : problems;
}

/** Measured from the action's own time in the file. */
export const mustCompleteProblems = (logs) => reactionProblems(logs, 'must_complete', (a) => a.absoluteSample);
/** Measured from the moment the action was issued. */
export const concurrentProblems = (logs) => reactionProblems(logs, 'concurrent', (a) => a.live?.issueSample);

/** `lines` is one session's host-log.jsonl, parsed; `wavPaths` the WAV of each kept take of that session. */
export function blockProblems(lines, wavPaths) {
  if (wavPaths.length === 0) return ['no take to check'];
  const key = (p) => slash(String(p)).toLowerCase();
  return wavPaths.flatMap((wav) => {
    const run = lines.find((l) => l.event === 'start' && key(l.fields.wavPath) === key(wav))?.fields.run;
    if (run === undefined) return [`${wav}: no start line`];
    const of = (event) => lines.filter((l) => l.event === event && l.fields.run === run);
    const count = of('stop')[0]?.fields.blocks;
    if (!Number.isInteger(count)) return [`run ${run}: no stop line`];
    if (count === 0) return [`run ${run}: the stop line counts 0 blocks`];
    const blocks = of('block').map((l) => l.fields.block);
    const seen = new Set(blocks);
    const missing = Array.from({ length: count }, (_, i) => i).filter((i) => !seen.has(i));
    if (missing.length > 0) return [`run ${run}: ${missing.length} missing of ${count} blocks (first ${missing[0]})`];
    return blocks.length === count ? [] : [`run ${run}: ${blocks.length} block records, the stop line counts ${count}`];
  });
}

export function uiThreadProblems(lines) {
  const calls = lines.filter((l) => l.event === 'presentation_call');
  if (calls.length === 0) return ['no presentation_call line'];
  const wrong = calls.filter((l) => l.thread !== 'ui');
  return wrong.length === 0 ? [] : [`${wrong.length} presentation_call line(s) not on the ui thread (first: ${wrong[0].thread})`];
}

export function audioThreadProblems(lines) {
  if (lines.length === 0) return ['the host log is empty'];
  const hits = lines.filter((l) => l.event === 'handler_call_on_audio_thread').length;
  return hits === 0 ? [] : [`${hits} handler_call_on_audio_thread line(s)`];
}

export function restoredProblems(logs) {
  if (logs.length === 0) return [NO_LOG];
  return logs.flatMap((log) => {
    const { capturedState, restoredState } = log.presentation ?? {};
    const absent = Object.entries({ capturedState, restoredState }).filter(([, v]) => v === undefined).map(([k]) => k);
    const name = `${log.run ?? ''} ${log.segmentId}`.trim();
    if (absent.length > 0) return [`${name}: no ${absent.join(' and ')}`];
    return canonical(capturedState) === canonical(restoredState) ? [] : [`${name}: capturedState and restoredState differ`];
  });
}

const checkedState = (logs, action, elementId) => loggedAction(logs, action)?.live?.presentation?.checkedState?.[elementId];

export function expandedProblems(demo, logs) {
  return [['expand', true], ['collapse', false]].flatMap(([name, want]) => {
    const actions = presentationActions(demo, name).filter((a) => a.action.elementId === TONE_PANEL);
    if (actions.length === 0) return [`no ${name} of ${TONE_PANEL} in the file`];
    return actions.flatMap((a) => {
      const got = checkedState(logs, a, TONE_PANEL)?.expanded;
      return got === want ? [] : [`${a.path}: after ${name} expanded is ${got}`];
    });
  });
}

export function scrollProblems(demo, logs) {
  const actions = presentationActions(demo, 'scroll_to');
  if (actions.length === 0) return ['no scroll_to in the file'];
  return actions.flatMap((a) => {
    const vertical = checkedState(logs, a, SCROLL_AREA)?.scrollFraction?.vertical;
    return vertical > 0 ? [] : [`${a.path}: after scroll_to the vertical scrollFraction of ${SCROLL_AREA} is ${vertical}`];
  });
}

/** The path of the first fixed-time action after the first `open` and before the next `close`; null without one. */
export function abortSignalPath(demo) {
  const [open] = presentationActions(demo, 'open');
  if (!open) return null;
  const rest = actionsOf(demo).filter((a) => a.segmentId === open.segmentId);
  const next = rest.slice(rest.findIndex((a) => a.path === open.path) + 1).find(({ action }) =>
    ['set_parameter', 'sweep_parameter', 'midi'].includes(action.type) || action.action === 'close');
  return next === undefined || next.action.type === 'presentation' ? null : next.path;
}

export function popupOpenProblems(demo, logs) {
  if (logs.length === 0) return [NO_LOG];
  const [open] = presentationActions(demo, 'open');
  if (!open) return ['no open in the file'];
  const problems = [];
  const status = loggedAction(logs, open)?.status;
  const state = checkedState(logs, open, open.action.elementId)?.open;
  if (status !== 'ok') problems.push(`${open.path}: the open has status ${status}`);
  else if (state !== true) problems.push(`${open.path}: checkedState.open ${state}`);
  for (const close of presentationActions(demo, 'close')) {
    const entry = loggedAction(logs, close);
    if (entry !== undefined && (entry.status !== 'not_run' || entry.live?.issueSample !== undefined)) {
      problems.push(`${close.path}: the close was issued`);
    }
  }
  return problems;
}

export function resetProblems(logs) {
  if (logs.length === 0) return [NO_LOG];
  return logs.flatMap(({ segmentId, cleanup: { presentationReset } }) => (presentationReset?.result === 'ok' ? []
    : [`${segmentId}: presentationReset is ${JSON.stringify(presentationReset)}`]));
}

/** `lines` is protocol.jsonl, parsed ({ dir, line }: "in" to the host, "out" from it); `notes` the note numbers of the file. */
export function noteProblems(lines, notes) {
  const methods = new Map();
  const answers = [];
  for (const { dir, line } of lines) {
    const message = JSON.parse(line);
    if (dir === 'in') methods.set(message.id, message.method);
    else if (methods.has(message.id)) answers.push({ method: methods.get(message.id), result: message.result });
  }
  const panic = answers.findIndex((a) => a.method === 'transport.panic' && a.result?.released?.length > 0);
  if (panic < 0) return ['no transport.panic released a note'];
  const problems = [];
  const released = answers[panic].result.released.map((n) => n.note);
  if (!released.some((n) => notes.includes(n))) {
    problems.push(`the panic released note ${released.join(', ')}, none of the file's notes (${notes.join(', ')})`);
  }
  const stop = answers.slice(panic + 1).find((a) => a.method === 'process.stop');
  if (stop === undefined) problems.push('no process.stop after the panic');
  else if (!Array.isArray(stop.result?.releasedNotes)) problems.push('the process.stop after the panic has no releasedNotes');
  else if (stop.result.releasedNotes.length > 0) {
    problems.push(`releasedNotes of the process.stop after the panic: ${stop.result.releasedNotes.map((n) => n.note).join(', ')}`);
  }
  return problems;
}

/** `output` is the document `krate-demo presentation get_presentation_capabilities` printed, null when it printed none. */
export function reportProblems(code, output) {
  if (output === null) return ['no JSON document on stdout'];
  const problems = code === 0 ? [] : [`exit ${code}, required is 0`];
  const answer = output.answer ?? {};
  if (answer.supported !== false) problems.push(`supported is ${answer.supported}`);
  else {
    const extra = Object.keys(answer).filter((k) => !['supported', 'reason'].includes(k));
    if (extra.length > 0) problems.push(`the empty report also has ${extra.join(', ')}`);
  }
  return problems;
}

/** Without the API only the editor is opened. */
export function initialStepsProblems(logs) {
  if (logs.length === 0) return [NO_LOG];
  return logs.flatMap(({ segmentId, presentation }) => {
    const steps = presentation?.steps ?? [];
    if (steps.length !== 8) return [`${segmentId}: ${steps.length} steps in the log, required are 8`];
    return steps.filter((s, i) => s.result !== (i === 0 ? 'ok' : 'not_supported')).map((s) => `${segmentId}: ${s.name} is ${s.result}`);
  });
}

export function refusedProblems(run) {
  const problems = [];
  if (run.exit.code !== 1) problems.push(`${run.label}: exit ${run.exit.code}, required is 1`);
  const takes = run.events.filter((e) => e.type === 'take_started').length;
  if (takes > 0) problems.push(`${run.label}: ${takes} take_started event(s)`);
  if (!run.output.includes('presentation_unavailable')) problems.push(`${run.label}: the output does not name presentation_unavailable`);
  return problems;
}

/** The exported catalog's elements against those of the schema the plugin answers with. */
export function elementProblems(catalogElements, schemaElements, required) {
  if (!Array.isArray(catalogElements) || !Array.isArray(schemaElements)) return ['no elements to compare'];
  const problems = catalogElements.length === required ? []
    : [`the catalog lists ${catalogElements.length} elements, required are ${required}`];
  if (catalogElements.length !== schemaElements.length) {
    problems.push(`the catalog lists ${catalogElements.length} elements, the schema ${schemaElements.length}`);
  }
  const facts = (e, name) => canonical([e.type, name, [...e.actions].sort()]);
  const byId = new Map(catalogElements.map((e) => [e.id, facts(e, e.name)]));
  for (const e of schemaElements) {
    if (!byId.has(e.id)) problems.push(`${e.id}: not in the catalog`);
    else if (byId.get(e.id) !== facts(e, e.label)) problems.push(`${e.id}: differs`);
  }
  return problems;
}

/** `rows` holds every host session that opened Profundum with seeds: { session, seeds: [{ relativePath, sha256Before, sha256After }] }. */
export function seedProblems(rows) {
  if (rows.length === 0) return ['no session to check'];
  return rows.flatMap(({ session, seeds }) => {
    if (!Array.isArray(seeds) || seeds.length === 0) return [`${session}: not seeded, or its seeds were not observed`];
    return seeds.flatMap((s) => {
      if (!s.sha256Before || !s.sha256After) return [`${session}: ${s.relativePath} has no hash before and after`];
      return s.sha256Before === s.sha256After ? [] : [`${session}: ${s.relativePath} changed`];
    });
  });
}

/** [{ path, segmentId, marker }] of every capture_marker of the file. */
export function markersOf(demo) {
  return actionsOf(demo).filter((a) => a.action.type === 'capture_marker')
    .map(({ path: at, segmentId, action }) => ({ path: at, segmentId, marker: action.marker }));
}

/** `frames`: [{ run, path, segmentId, marker, frame (relative to the record folder), sha256 }], one per marker. */
export function judgementMarkdown(frames) {
  return [
    '# Lane C12: frame judgement (SC-025, SC-026)',
    '',
    'One line per marker. Look at the frame and compare it with the actions before that marker in the demo file under',
    '`evidence/projects/`: the view the marker is named after must be visible. Replace the open answer with yes or no. Then',
    `run \`node ${SCRIPT} --judge\`; the lane passes only when every answer is yes.`,
    '',
    '| Run | Action | Segment | Marker | Frame | SHA-256 | Answer | Note |',
    '|---|---|---|---|---|---|---|---|',
    ...frames.map((f) => `| ${f.run} | ${f.path} | ${f.segmentId} | ${f.marker} | ${f.frame ?? '(none)'} | ${f.sha256 ?? '-'} | yes / no | |`),
    '',
  ].join('\n');
}

/** The lines of judgement.md: [{ run, path, sha256, answer }]. */
export function parseJudgement(text) {
  return text.split(/\r?\n/).map((l) => l.split('|').map((c) => c.trim()))
    .filter((c) => c.length >= 9 && c[2].startsWith('/segments/'))
    .map((c) => ({ run: c[1], path: c[2], sha256: c[6], answer: c[7].toLowerCase() }));
}

export function framesProblems(frames, rows) {
  if (frames.length === 0) return ['the demo file has no marker'];
  return frames.flatMap((f) => {
    const name = `${f.run} ${f.path} (${f.marker})`;
    if (f.frame === null) return [`${name}: no frame`];
    const own = rows.filter((r) => r.run === f.run && r.path === f.path);
    if (own.length === 0) return [`${name}: no line in judgement.md`];
    if (own.length > 1) return [`${name}: ${own.length} lines in judgement.md`];
    if (own[0].sha256 !== f.sha256) return [`${name}: the line names another SHA-256 than the frame's`];
    return own[0].answer === 'yes' ? [] : [`${name}: the answer is "${own[0].answer}"`];
  });
}

/** `checks`: [{ id, pass, pending? }]. A check of CHECK_IDS that is not there was not made, so it failed. */
export function verdictOf(checks) {
  const of = (id) => checks.find((c) => c.id === id);
  const pending = CHECK_IDS.filter((id) => of(id)?.pending === true);
  const failed = CHECK_IDS.filter((id) => of(id)?.pass !== true && !pending.includes(id));
  const verdict = failed.length > 0 ? 'failed' : pending.length > 0 ? 'pending-judgement' : 'passed';
  return { verdict, passed: verdict === 'passed', failed, pending };
}

function lastLineOf({ verdict, failed }, checks) {
  const count = `${checks.filter((c) => c.pass).length}/${CHECK_IDS.length} checks`;
  if (verdict === 'passed') return `lane-c12: PASS ${count}`;
  if (verdict === 'failed') return `lane-c12: FAIL ${failed.join(', ')} (${count} passed)`;
  return `lane-c12: pending-judgement: answer every line of ${JUDGEMENT}, then run node ${SCRIPT} --judge`;
}

// ---- processes --------------------------------------------------------------------------------------------------------

const killTree = (pid) =>
  spawnSync('taskkill', ['/F', '/T', '/PID', String(pid)], { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });

// Starts a program with its output kept and written to a log; TEMP is the lane's own. Its stdin ends at once unless
// `keepStdin`.
function start(label, exe, args, { cwd = APP_DIR, env = {}, keepStdin = false } = {}) {
  const log = `${WORK}/logs/${label}.log`;
  const child = spawn(exe, args, {
    cwd, env: { ...process.env, TEMP: path.resolve(TMP_DIR), TMP: path.resolve(TMP_DIR), ...env },
    windowsHide: true, stdio: ['pipe', 'pipe', 'pipe'],
  });
  const out = { stdout: [], stderr: [] };
  child.stdin.on('error', () => {}); // a write after the child ended
  if (!keepStdin) child.stdin.end();
  for (const name of ['stdout', 'stderr']) child[name].on('data', (d) => out[name].push(d));
  const exited = new Promise((resolve) => {
    let done = false;
    const finish = (code, error) => {
      if (done) return;
      done = true;
      const [stdout, stderr] = ['stdout', 'stderr'].map((name) => Buffer.concat(out[name]).toString('utf8'));
      fs.writeFileSync(log, `${stdout}${stderr}`);
      resolve({ label, command: `${path.basename(exe)} ${args.join(' ')}`, code, error, stdout, stderr, log });
    };
    child.once('error', (err) => finish(null, err.message));
    child.once('close', (code) => finish(code, null));
    // A grandchild that inherited a pipe must not hold the lane.
    child.once('exit', (code) => setTimeout(() => finish(code, null), EXIT_CLOSE_GRACE_MS).unref());
  });
  return { child, exited };
}

async function guarded({ child, exited }, guardMs) {
  let timedOut = false;
  const guard = setTimeout(() => {
    timedOut = true;
    killTree(child.pid);
  }, guardMs);
  const result = await exited;
  clearTimeout(guard);
  return { ...result, timedOut };
}

// What the record keeps of a command.
const brief = ({ stdout, stderr, ...r }) => ({ ...r, tail: tailLines(`${stdout}${stderr}`, 12).map((l) => l.slice(0, 400)) });

// The krate_demo_host.exe processes alive now, as `pid@created`. Throws when the list cannot be read: an unreadable list
// never counts as "none left".
function hostProcesses() {
  const script = "$ErrorActionPreference = 'Stop'; @(Get-CimInstance Win32_Process -Filter \"Name='krate_demo_host.exe'\" | "
    + "ForEach-Object { \"$($_.ProcessId)@$($_.CreationDate.ToString('o'))\" }) | ConvertTo-Json -Compress -AsArray";
  const r = spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-EncodedCommand', Buffer.from(script, 'utf16le').toString('base64')],
    { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });
  if (r.error || r.status !== 0) throw new Error(`process list unreadable: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout.trim() === '' ? [] : JSON.parse(r.stdout);
}

/**
 * Hashes the seeds in every session settings directory that appears under TMP_DIR until stop(). `krate-demo presentation`
 * removes its session record, so this is the hash before (the first one read) and after (the last one before the
 * directory went). stop() -> rows for seedProblems.
 */
function watchSeeds(label, relativePaths) {
  const known = new Set(listDir(TMP_DIR));
  const seen = new Map();
  const look = () => {
    for (const name of listDir(TMP_DIR).filter((n) => n.startsWith('krate-demo-session-') && !known.has(n))) {
      for (const relativePath of relativePaths) {
        let bytes;
        try {
          bytes = fs.readFileSync(path.join(TMP_DIR, name, relativePath));
        } catch {
          continue; // not written yet, or the directory is being removed
        }
        const session = `${label} ${name}`;
        const seeds = seen.get(session) ?? new Map();
        if (bytes.length === 0 && !seeds.has(relativePath)) continue; // caught between its creation and its content
        const sha = createHash('sha256').update(bytes).digest('hex');
        const first = seeds.get(relativePath) ?? { relativePath, sha256Before: sha, samples: 0 };
        seeds.set(relativePath, { ...first, sha256After: sha, samples: first.samples + 1 });
        seen.set(session, seeds);
      }
    }
  };
  const timer = setInterval(look, SEED_POLL_MS);
  return () => {
    clearInterval(timer);
    if (seen.size === 0) return [{ session: label, seeds: null }];
    return [...seen].map(([session, seeds]) => ({ session, seeds: [...seeds.values()] }));
  };
}

// ---- reading what a run wrote -----------------------------------------------------------------------------------------

const readLines = (file) => fs.readFileSync(file, 'utf8').split('\n').filter((l) => l.trim() !== '').map((l) => JSON.parse(l));

function copyInto(from, toRel) {
  fs.mkdirSync(path.dirname(abs(toRel)), { recursive: true });
  fs.copyFileSync(from, abs(toRel));
  return toRel;
}

/** The orchestrator's commands and what they leave, for one host executable. `app` holds the app's own readers. */
class Orchestrator {
  constructor(app, hostExe) {
    this.app = app;
    this.hostExe = hostExe;
  }

  cli(label, args) {
    return guarded(start(label, process.execPath, ['src/cli/main.ts', ...args]), COMMAND_GUARD_MS);
  }

  /** `krate-demo run`; `onEvent(event, write)` gets each run event in order, `write` sends one line to its stdin. */
  async run(name, projectDir, onEvent) {
    const runsDir = path.join(projectDir, 'execution', 'runs');
    const known = new Set(listDir(runsDir));
    const started = start(`run-${name}`, process.execPath, ['src/cli/main.ts', 'run', projectDir, '--host', this.hostExe],
      { keepStdin: onEvent !== undefined });
    const { child } = started;
    const events = [];
    const refusals = [];
    let runDir = null;
    const look = () => {
      runDir ??= listDir(runsDir).filter((n) => !known.has(n)).map((n) => path.join(runsDir, n))
        .find((d) => fs.existsSync(path.join(d, 'run-events.jsonl'))) ?? null;
      if (runDir === null) return;
      const complete = fs.readFileSync(path.join(runDir, 'run-events.jsonl'), 'utf8').split('\n').slice(0, -1);
      for (const line of complete.slice(events.length + refusals.length)) {
        let event;
        try {
          event = this.app.parseRunEvent(line);
        } catch (err) {
          refusals.push(errText(err));
          continue;
        }
        events.push(event);
        onEvent?.(event, (text) => child.stdin.write(`${text}\n`));
        if (event.type === 'run_ended') child.stdin.end();
      }
    };
    const timer = setInterval(look, POLL_MS);
    const exit = await guarded(started, RUN_GUARD_MS);
    clearInterval(timer);
    look();
    if (refusals.length > 0) throw new Error(`${name}: run-events.jsonl refused: ${refusals[0]}`);
    const run = { label: name, exit: brief(exit), timedOut: exit.timedOut, output: `${exit.stdout}${exit.stderr}`, events,
      runDir, projectDir, record: null, logs: [], sessions: [] };
    console.log(`run ${name}: exit ${exit.code}, ${runDir === null ? 'no run directory' : path.basename(runDir)}`);
    if (runDir !== null && fs.existsSync(path.join(runDir, 'run-record.json'))) this.#collect(run);
    return run;
  }

  // The run record, and per segment that ran the kept (else the last) attempt's log, WAV and process run.
  #collect(run) {
    const out = `${OUT}/runs/${run.label}`;
    const recordFile = path.join(run.runDir, 'run-record.json');
    run.record = this.app.readRunRecord(fs.readFileSync(recordFile, 'utf8'));
    copyInto(recordFile, `${out}/run-record.json`);
    copyInto(path.join(run.runDir, 'run-events.jsonl'), `${out}/run-events.jsonl`);
    run.sessions = run.record.hostSessions.map(({ number, record }) => ({ number, seeds: record?.seeds ?? null,
      hostLog: record?.hostLog ?? null, protocolLog: record?.protocolLog ?? null }));
    for (const segment of run.record.segments) {
      const attempt = segment.attempts.find((a) => a.outcome === 'completed') ?? segment.attempts.at(-1);
      if (!attempt?.logPath) continue;
      const file = path.resolve(run.projectDir, attempt.logPath);
      const log = this.app.readExecutionLog(fs.readFileSync(file, 'utf8'));
      const artifact = (kind) => {
        const found = log.artifacts.find((a) => a.kind === kind);
        return found === undefined ? null : path.resolve(run.projectDir, found.path);
      };
      run.logs.push({ ...log, segmentId: segment.id, run: run.label, kept: attempt.outcome === 'completed',
        logCopy: copyInto(file, `${out}/segments/${segment.id}/execution-log.json`),
        takeWav: path.resolve(run.projectDir, attempt.dir, 'plugin-audio.wav'), hostSessionNumber: attempt.hostSessionNumber,
        wav: artifact('plugin-audio'), video: artifact('screen-recording') });
    }
  }
}

// The entry of one run in takes.json; the WAVs are copied out, because the next run of the project replaces them.
function takesEntry(run, { plugin, group }) {
  return { label: run.label, project: plugin, group, segments: run.logs.filter((l) => l.kept && l.wav !== null).map((l) => {
    const wav = path.resolve(WORK, 'media', run.label, `${l.segmentId}.wav`);
    fs.mkdirSync(path.dirname(wav), { recursive: true });
    fs.copyFileSync(l.wav, wav);
    return { segmentId: l.segmentId, log: l.logCopy, wav: slash(wav), wavSha256: sha256File(wav) };
  }) };
}

// One PNG at the video time of each marker of the file; `frame` is null for a marker without one.
function extractFrames(ffmpeg, run, demo) {
  return markersOf(demo).map((m, i) => {
    const log = run.logs.find((l) => l.kept && l.segmentId === m.segmentId);
    const mark = log?.capture?.markers?.find((c) => c.path === m.path);
    const row = { run: run.label, ...m, videoMs: mark?.videoMs ?? null, frame: null, sha256: null };
    if (mark === undefined || log.video === null) return row;
    const frame = `frames/${run.label}-${String(i + 1).padStart(2, '0')}-${m.marker}.png`;
    fs.mkdirSync(abs(`${OUT}/frames`), { recursive: true });
    const r = spawnSync(ffmpeg, ['-hide_banner', '-loglevel', 'error', '-nostdin', '-y', '-ss', (mark.videoMs / 1000).toFixed(3),
      '-i', log.video, '-frames:v', '1', abs(`${OUT}/${frame}`)], { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });
    if (r.status !== 0 || !fs.existsSync(abs(`${OUT}/${frame}`))) return { ...row, error: (r.stderr ?? '').trim() };
    return { ...row, frame, sha256: sha256File(`${OUT}/${frame}`) };
  });
}

// ---- the preconditions ------------------------------------------------------------------------------------------------

async function appModules() {
  if (!fs.existsSync(path.join(APP_DIR, 'node_modules', 'ajv', 'package.json'))) {
    throw new Error('apps/krate-demo/node_modules is not installed (run npm ci there first)');
  }
  const app = (file) => import(pathToFileURL(path.join(APP_DIR, 'src', file)).href);
  const { notificationState } = await app('capture/win32-query.ts');
  const { productionSeams } = await app('capture/seams.ts');
  const { locateTools } = await app('capture/ffmpeg-recorder.ts');
  const { readExecutionLog } = await app('engine/execution-log.ts');
  const { readRunRecord, parseRunEvent } = await app('engine/jobs.ts');
  const { readRunConfiguration } = await app('engine/run-configuration.ts');
  const { loadValidationInputs } = await app('cli/validation-inputs.ts');
  const { validateDemo } = await app('validator/gate.ts');
  const { readSnapshot } = await app('metadata/snapshot.ts');
  const { canonicalJson } = await app('project/canonical.ts');
  return { notificationState, productionSeams, locateTools, readExecutionLog, readRunRecord, parseRunEvent,
    readRunConfiguration, loadValidationInputs, validateDemo, readSnapshot, canonicalJson };
}

// The bundle folder of a module inside it: .../X.vst3/Contents/x86_64-win/X.vst3 -> .../X.vst3
const bundleOf = (module) => path.resolve(abs(module), '..', '..', '..');

async function preconditions(requireB12) {
  const b12 = requireB12();
  if (process.platform !== 'win32') throw new Error('lane C12 runs on the Windows desktop only');
  const app = await appModules();

  const c9Seeds = readJson(abs(C9_TAKES)).plugins.find((p) => p.key === 'profundum').seeds;
  const demos = {};
  for (const [name, { dir, plugin }] of Object.entries(PROJECTS)) {
    demos[name] = readJson(abs(`${dir}/demo.json`));
    const read = await app.readRunConfiguration(abs(dir));
    if (!read.ok) throw new Error(`${dir}/run-configuration.json: ${read.reason}: ${read.message}`);
    const { seeds } = read.configuration;
    if (seeds === undefined) throw new Error(`${dir}/run-configuration.json has no "seeds" member`);
    const held = seeds.map(canonical);
    if (plugin !== 'fixture' && !c9Seeds.every((s) => held.includes(canonical(s)))) {
      throw new Error(`${dir}/run-configuration.json lacks the update-state seed of ${C9_TAKES}`);
    }
  }
  const signal = abortSignalPath(demos.abort);
  if (signal === null) throw new Error(`${PROJECTS.abort.dir}/demo.json has no fixed-time action between its open and its close`);

  for (const file of [PROFUNDUM_SIDECAR, FIXTURE_SIDECAR, COMMITTED_SNAPSHOT, NULL_SCRIPT, `${OFF_BUNDLE}/Contents/x86_64-win/Profundum.vst3`]) {
    if (!fs.existsSync(abs(file))) throw new Error(`${file} is missing`);
  }
  const absent = spawnSync(process.execPath, [CHECK_ABSENT, OFF_BUNDLE], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  if (absent.status !== 0) {
    throw new Error(`${CHECK_ABSENT} ${OFF_BUNDLE}: exit ${absent.status}, required is 0: ${tailLines(`${absent.stdout}${absent.stderr}`, 1).join('')}`);
  }

  const desktop = await app.notificationState(app.productionSeams.runTool, { ...process.env });
  if (['QUNS_NOT_PRESENT', 'unknown'].includes(desktop)) throw new Error(`the desktop is not known to be unlocked (${desktop})`);
  const busy = busyMachine();
  if (busy) throw new Error(`the machine is busy: ${busy}`);
  const tools = app.locateTools({ ...process.env }, fs.existsSync);
  if ('missing' in tools) throw new Error(`FFmpeg missing: ${tools.missing}`);

  const module = `${OFF_BUNDLE}/Contents/x86_64-win/Profundum.vst3`;
  const { size, mtime } = fs.statSync(abs(module));
  return { b12, app, demos, signal, tools, seedPaths: c9Seeds.map((s) => s.relativePath), hostsBefore: hostProcesses(),
    offBundle: { path: OFF_BUNDLE, module, size, time: mtime.toISOString(), sha256: sha256File(module) } };
}

// ---- the steps --------------------------------------------------------------------------------------------------------

const eightOperations = ({ tab, popup, control }) => [
  ['get_presentation_schema'],
  ['get_presentation_state'],
  ['get_presentation_capabilities'],
  ['perform_presentation_action', '--element', popup, '--action', 'open'],
  ['set_presentation_state', '--change', `${tab}:selected=true`],
  ['wait_for_presentation_operation', '--before', `perform_presentation_action:${tab}:select`],
  ['clear_all_highlights', '--before', `perform_presentation_action:${control}:highlight`],
  ['reset_presentation_state', '--before', `perform_presentation_action:${tab}:select`],
];
const WITHOUT_EDITOR = ['get_presentation_schema', 'get_presentation_capabilities']; // no editor opens, so nothing is seeded

function printedDocument({ stdout }) {
  try {
    return JSON.parse(stdout);
  } catch {
    return null;
  }
}

/** Runs the steps and fills `got`, which the checks read. A step that throws is recorded and the next one still runs. */
async function runSteps(pre, record) {
  const { app, b12, demos } = pre;
  const hostExe = abs(b12.binaries.krateDemoHost.path);
  const bundles = { profundum: bundleOf(b12.binaries.profundum.path), fixture: bundleOf(b12.binaries.fixture.path), off: abs(OFF_BUNDLE) };
  const dirs = Object.fromEntries(Object.keys(bundles).map((k) => [k, path.resolve(WORK, 'projects', k)]));
  const orchestrator = new Orchestrator(app, hostExe);
  const got = { cli: {}, runs: {}, frames: [], seedRows: [], errors: record.errors };

  const step = async (name, work) => {
    console.log(`step ${name}`);
    try {
      return await work();
    } catch (err) {
      record.errors.push(`${name}: ${errText(err)}`);
      console.log(`step ${name} failed: ${errText(err)}`);
      return undefined;
    }
  };
  const command = async (label, args, want = 0) => {
    const r = await orchestrator.cli(label, args);
    record.commands.push(brief(r));
    if (want !== null && r.code !== want) throw new Error(`${label}: exit ${r.code}, required is ${want}`);
    return r;
  };
  const place = (name) => {
    for (const file of ['demo.json', 'run-configuration.json']) {
      fs.copyFileSync(abs(`${PROJECTS[name].dir}/${file}`), path.join(dirs[PROJECTS[name].plugin], file));
    }
  };
  // init, the inputs of the project `name`, metadata; the sessions of metadata are seeded, so the inputs come first.
  const setUp = async (plugin, name, sidecar) => {
    await command(`${plugin}-init`, ['init', dirs[plugin], '--module', bundles[plugin]]);
    place(name);
    const { stdout } = await command(`${plugin}-metadata`, ['metadata', dirs[plugin], '--host', hostExe, '--sidecar', abs(sidecar)]);
    if (plugin === 'fixture') return;
    const work = /^work directory: (.+)$/m.exec(stdout)?.[1].trim();
    if (work === undefined) throw new Error(`${plugin}-metadata printed no work directory`);
    const sessions = listDir(work).filter((n) => fs.existsSync(path.join(work, n, 'host-session.json')));
    if (sessions.length === 0) got.seedRows.push({ session: `${plugin} metadata`, seeds: null });
    for (const n of sessions) {
      got.seedRows.push({ session: `${plugin} metadata ${n}`, seeds: readJson(path.join(work, n, 'host-session.json')).seeds });
    }
  };
  const exportCatalog = async (plugin) => {
    const parent = path.resolve(WORK, 'packs', plugin);
    fs.mkdirSync(parent, { recursive: true });
    await command(`${plugin}-export-pack`, ['export-pack', dirs[plugin], '--out', parent]);
    const pack = path.join(parent, 'profundum-authoring-pack');
    return { pack, catalog: readJson(path.join(pack, 'catalog.json')) };
  };
  const operation = async (plugin, args, seeded = plugin !== 'fixture' && !WITHOUT_EDITOR.includes(args[0])) => {
    const label = `cli-${plugin}-${args[0]}${args.includes(UNKNOWN_ELEMENT) ? '-unknown' : ''}`;
    const stop = seeded ? watchSeeds(label, pre.seedPaths) : null;
    const r = await command(label, ['presentation', args[0], dirs[plugin], '--host', hostExe, ...args.slice(1)], null);
    if (stop !== null) got.seedRows.push(...stop());
    return { operation: args[0], code: r.code, output: printedDocument(r), text: `${r.stdout}${r.stderr}` };
  };
  const recordedRun = async (name, onEvent) => {
    const { plugin } = PROJECTS[name];
    place(name);
    const run = await orchestrator.run(name, dirs[plugin], onEvent);
    if (plugin !== 'fixture') got.seedRows.push(...run.sessions.map((s) => ({ session: `run ${name} session ${s.number}`, seeds: s.seeds })));
    got.runs[name] = run;
    return run;
  };

  await step('1 hidden host cases', async () => {
    got.hostCases = [];
    for (const name of HOST_CASES) {
      const r = await guarded(start(name, abs(b12.binaries.krateDemoHostTests.path), [name], { cwd: REPO_ROOT }), COMMAND_GUARD_MS);
      got.hostCases.push({ ...brief(r), name, cases: caseCount(r.stdout) });
    }
  });

  await step('2 opt-in host tests', async () => {
    got.optIn = [];
    for (const [file, ...filter] of [['presentation-fixture.test.ts'], ['host-real.test.ts', '-t', 'spec B-13']]) {
      const report = path.resolve(WORK, 'logs', `${file}.json`);
      const r = await guarded(start(file, process.execPath, ['node_modules/vitest/vitest.mjs', 'run', '--config', 'vitest.host.config.ts',
        `tests/host-real/${file}`, ...filter, '--reporter=default', '--reporter=json', `--outputFile.json=${report}`],
      { env: { KRATE_DEMO_HOST_EXE: hostExe, KRATE_DEMO_FIXTURE_VST3: bundles.fixture, KRATE_DEMO_PRESENTATION_EDITOR: '1' } }), COMMAND_GUARD_MS);
      const { numPassedTests, numFailedTests } = readJson(report);
      got.optIn.push({ ...brief(r), name: file, numPassedTests, numFailedTests });
    }
  });

  await step('3 Profundum project', () => setUp('profundum', 'profundum', PROFUNDUM_SIDECAR));
  await step('3 Profundum pack', async () => {
    const { pack, catalog } = await exportCatalog('profundum');
    got.catalog = catalog;
    got.snapshot = app.readSnapshot(path.join(dirs.profundum, 'metadata', 'plugin-metadata.json'));

    const text = fs.readFileSync(path.join(pack, 'catalog.json'), 'utf8');
    const { elements, ...rest } = catalog;
    const without = app.canonicalJson(rest);
    const size = (t) => ({ bytes: Buffer.byteLength(t), characters: t.length });
    got.sizes = { elements: elements?.length ?? 0, withElements: size(text), withoutElements: size(without) };
    writeJson(`${OUT}/catalog-sizes.json`, got.sizes);

    const { context } = await app.loadValidationInputs(dirs.profundum, { cwd: APP_DIR, env: process.env, stdout: () => {}, stderr: () => {} });
    got.examples = listDir(path.join(pack, 'examples')).filter((n) => n.endsWith('.json')).map((name) => {
      const { report } = app.validateDemo(new Uint8Array(fs.readFileSync(path.join(pack, 'examples', name))), context);
      return { name, valid: report.valid, omitted: report.omittedFindings, findings: report.findings.map((f) => `${f.ruleId} ${f.path}`) };
    });
  });

  await step('4 fixture project', () => setUp('fixture', 'fixture', FIXTURE_SIDECAR));
  await step('4 CLI operations', async () => {
    for (const plugin of ['fixture', 'profundum']) {
      got.cli[plugin] = [];
      for (const args of eightOperations(CLI_ELEMENTS[plugin])) got.cli[plugin].push(await operation(plugin, args));
    }
    got.unknown = await operation('fixture', ['perform_presentation_action', '--element', UNKNOWN_ELEMENT, '--action', 'highlight']);
  });

  await step('5 recorded runs', async () => {
    const takes = [];
    for (const name of RECORDED) {
      const run = await recordedRun(name);
      takes.push(takesEntry(run, PROJECTS[name]));
      if (PROJECTS[name].group === 'presentation') got.frames.push(...extractFrames(pre.tools.ffmpeg, run, demos[name]));
    }
    writeJson(`${OUT}/takes.json`, { format: 'krate-demo-phase12-lane-c12-takes', version: 1, runs: takes });
  });
  await step('5 null', async () => {
    const r = await guarded(start('null', process.execPath, [NULL_SCRIPT], { cwd: REPO_ROOT }), COMMAND_GUARD_MS);
    record.commands.push(brief(r));
    got.null = readJson(abs(`${OUT}/null.json`)).summary;
  });

  await step('6 abort run', () => recordedRun('abort', (event, write) => {
    if (event.type === 'action_started' && event.path === pre.signal) write('abort');
  }));

  await step('7 OFF project', () => setUp('off', 'off', PROFUNDUM_SIDECAR));
  await step('7 OFF report', async () => { got.offReport = await operation('off', ['get_presentation_capabilities']); });
  await step('7 OFF pack', async () => { got.offCatalog = (await exportCatalog('off')).catalog; });
  await step('7 OFF run', () => recordedRun('off'));
  await step('7 OFF refused file', () => recordedRun('off-refused'));

  await step('8 processes', async () => {
    const deadline = performance.now() + HOST_GONE_MS;
    do {
      got.hostsLeft = hostProcesses().filter((p) => !pre.hostsBefore.includes(p));
      if (got.hostsLeft.length === 0) break;
      await delay(500);
    } while (performance.now() < deadline);
  });
  return got;
}

// ---- the checks over what the steps left ------------------------------------------------------------------------------

const cliProblems = (rows) => [
  ...(rows.length === 8 ? [] : [`${rows.length} operations ran, required are 8`]),
  ...rows.filter((r) => r.code !== 0 || r.output?.operation !== r.operation)
    .map((r) => `${r.operation}: exit ${r.code}${r.output === null ? ', no JSON document' : ''}`),
];

/** Every check but the frames': the id and the function that returns its problems; one that throws was not made. */
export function laneChecks(pre, got) {
  const { demos } = pre;
  const need = (value, what) => {
    if (value === undefined) throw new Error(`not made: ${what} is missing`);
    return value;
  };
  const run = (name) => need(got.runs[name], `run ${name}`);
  const logs = (name) => run(name).logs.filter((l) => l.kept);
  // The parsed host log of every session of the Profundum run.
  const hostLines = () => run('profundum').sessions.flatMap((s) => readLines(s.hostLog));
  const nullOf = (key) => {
    const summary = need(need(got.null, 'null.json')[key], key);
    return summary.pass === true ? [] : [`${summary.passed}/${summary.comparisons} comparisons passed`, ...(summary.problems ?? []).map(String)];
  };
  const both = (sc, name) => ({
    [`${sc}.exit`]: () => [name, `${name}-plain`].flatMap((n) => exitProblems(got.runs[n], 0, 'completed')),
    [`${sc}.actions`]: () => actionProblems(demos[name], logs(name)),
    [`${sc}.mustComplete`]: () => mustCompleteProblems(logs(name)),
    [`${sc}.concurrent`]: () => concurrentProblems(logs(name)),
  });
  return {
    'sc003.hostCases': () => HOST_CASES.flatMap((name) => {
      const c = need(got.hostCases?.find((x) => x.name === name), name);
      return c.code === 0 && c.cases === 1 ? [] : [`${name}: exit ${c.code}, ${c.cases} cases ran`];
    }),
    'sc019.optIn': () => {
      const files = need(got.optIn, 'the opt-in tests');
      if (files.length !== 2) return [`${files.length} of 2 test files ran`];
      return files.filter((f) => f.code !== 0 || !(f.numPassedTests > 0) || f.numFailedTests !== 0)
        .map((f) => `${f.name}: exit ${f.code}, ${f.numPassedTests} passed, ${f.numFailedTests} failed`);
    },
    'sc013.snapshot': () => {
      const [mine, committed] = [need(got.snapshot, 'the snapshot'), pre.app.readSnapshot(abs(COMMITTED_SNAPSHOT))];
      return [['author\'s view', (s) => s.authoring], ['presentation schema', (s) => s.presentation?.schema]]
        .filter(([, of]) => of(mine) === undefined || canonical(of(mine)) !== canonical(of(committed)))
        .map(([name]) => `the ${name} differs from ${COMMITTED_SNAPSHOT}`);
    },
    'sc013.elements': () => elementProblems(need(got.catalog, 'the catalog').elements,
      got.cli.profundum?.find((r) => r.operation === 'get_presentation_schema')?.output?.answer?.elements, PROFUNDUM_ELEMENTS),
    'sc013.examples': () => {
      const examples = need(got.examples, 'the examples');
      if (examples.length === 0) return ['the pack has no example'];
      return examples.filter((e) => !e.valid || e.findings.length > 0 || e.omitted > 0)
        .map((e) => `${e.name}: ${e.findings.join('; ') || 'not valid'}`);
    },
    'sc013.sizes': () => {
      const { withElements, withoutElements } = need(got.sizes, 'the catalog sizes');
      return withElements.bytes > withoutElements.bytes && withoutElements.bytes > 0 ? [] : ['the elements add nothing to the catalog'];
    },
    'sc021.fixture': () => cliProblems(need(got.cli.fixture, 'the operations')),
    'sc021.profundum': () => cliProblems(need(got.cli.profundum, 'the operations')),
    'sc021.unknownElement': () => {
      const { code, text } = need(got.unknown, 'the operation');
      return code === 1 && text.includes('unknown_element') ? [] : [`exit ${code}, unknown_element ${text.includes('unknown_element') ? '' : 'not '}printed`];
    },
    ...both('sc025', 'profundum'),
    'sc025.blocks': () => {
      const takes = logs('profundum');
      if (takes.length === 0) return blockProblems([], []);
      // Session by session: the host numbers its process runs from 1 in each of them.
      return [...new Set(takes.map((l) => l.hostSessionNumber))].flatMap((number) => blockProblems(
        readLines(need(run('profundum').sessions.find((s) => s.number === number), `host session ${number}`).hostLog),
        takes.filter((l) => l.hostSessionNumber === number).map((l) => l.takeWav)));
    },
    'sc025.uiThread': () => uiThreadProblems(hostLines()),
    'sc025.noAudioThreadCall': () => audioThreadProblems(hostLines()),
    'sc025.null': () => nullOf('SC-025 profundum'),
    ...both('sc026', 'fixture'),
    'sc026.null': () => nullOf('SC-026 fixture'),
    'sc026.expanded': () => expandedProblems(demos.fixture, logs('fixture')),
    'sc026.scroll': () => scrollProblems(demos.fixture, logs('fixture')),
    'sc019.restored': () => RECORDED.flatMap((name) => restoredProblems(logs(name)).map((p) => `${name}: ${p}`)),
    'sc027.bundle': () => [], // a precondition: the lane did not start without it
    'sc027.report': () => {
      const { code, output } = need(got.offReport, 'the report');
      return reportProblems(code, output);
    },
    'sc027.catalog': () => {
      const { elements } = need(got.offCatalog, 'the catalog');
      return Array.isArray(elements) && elements.length === 0 ? [] : [`elements is ${JSON.stringify(elements)?.slice(0, 200)}`];
    },
    'sc027.plainRun': () => [...exitProblems(got.runs.off, 0, 'completed'), ...initialStepsProblems(logs('off'))],
    'sc027.refused': () => refusedProblems(run('off-refused')),
    'sc028.popupOpen': () => popupOpenProblems(demos.abort, run('abort').logs),
    'sc028.exit': () => exitProblems(got.runs.abort, 5, 'aborted'),
    'sc028.reset': () => resetProblems(run('abort').logs),
    'sc028.notes': () => {
      const { logs: [log], sessions } = run('abort');
      const notes = need(log, 'the execution log').actions.flatMap((a) => a.midi ?? []).map((m) => m.note);
      return noteProblems(readLines(need(sessions.at(-1), 'the host session').protocolLog), [...new Set(notes)]);
    },
    seeds: () => seedProblems(got.seedRows),
    noHostLeft: () => {
      const left = need(got.hostsLeft, 'the process list');
      return left.length === 0 ? [] : [`krate_demo_host.exe left: ${left.join(', ')}`];
    },
  };
}

export function makeCheck(id, find) {
  let problems;
  try {
    problems = find();
  } catch (err) {
    problems = [errText(err)];
  }
  const pass = problems.length === 0;
  console.log(`${pass ? 'PASS' : 'FAIL'} ${id}${pass ? '' : `: ${problems.slice(0, 5).join('; ')}`}`);
  return { id, pass, problems };
}

// ---- main -------------------------------------------------------------------------------------------------------------

function finish(record, say) {
  Object.assign(record, verdictOf(record.checks), { finishedAt: new Date().toISOString() });
  record.lastLine = lastLineOf(record, record.checks);
  writeJson(RESULT, record);
  say(`record ${RESULT}`);
  say(record.lastLine);
  return record.passed ? 0 : 1;
}

async function lane(pre, say) {
  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.rmSync(WORK, { recursive: true, force: true, maxRetries: 5 });
  for (const dir of [abs(OUT), TMP_DIR, `${WORK}/logs`, `${WORK}/projects`]) fs.mkdirSync(dir, { recursive: true });

  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head: headCommit(), phaseBase: phaseBase(),
    binaries: pre.b12.binaries, offBundle: pre.offBundle, abortSignal: pre.signal, commands: [], errors: [], checks: [],
  };
  const got = await runSteps(pre, record);
  record.checks = Object.entries(laneChecks(pre, got)).map(([id, find]) => makeCheck(id, find));

  // The frames wait for the main loop; one that could not be taken has failed already.
  for (const [run, id] of Object.entries(FRAME_CHECKS)) {
    const frames = got.frames.filter((f) => f.run === run);
    const problems = frames.length === 0 ? ['not made: no frame was taken'] : frames.filter((f) => f.frame === null)
      .map((f) => `${f.path} (${f.marker}): no frame`);
    record.checks.push({ id, pass: false, pending: problems.length === 0, problems });
  }
  Object.assign(record, {
    hostCases: got.hostCases, optIn: got.optIn, examples: got.examples, catalogSizes: got.sizes, null: got.null,
    cli: Object.fromEntries(Object.entries(got.cli).map(([k, rows]) => [k, rows.map(({ operation, code }) => ({ operation, code }))])),
    runs: Object.values(got.runs).map((r) => ({ label: r.label, exit: r.exit, state: r.record?.state ?? null,
      runDir: r.runDir && slash(r.runDir), sessions: r.sessions, segments: r.logs.map((l) => ({ id: l.segmentId, kept: l.kept, log: l.logCopy })) })),
    seedRows: got.seedRows, hostsLeft: got.hostsLeft, frames: got.frames,
  });
  fs.writeFileSync(abs(JUDGEMENT), judgementMarkdown(got.frames));
  return finish(record, say);
}

function judge(say) {
  const record = readJson(abs(RESULT));
  const rows = parseJudgement(fs.readFileSync(abs(JUDGEMENT), 'utf8'));
  for (const f of record.frames.filter((x) => x.frame !== null)) {
    if (sha256File(`${OUT}/${f.frame}`) !== f.sha256) throw new Error(`${OUT}/${f.frame} is not the frame the lane took`);
  }
  for (const [run, id] of Object.entries(FRAME_CHECKS)) {
    const at = record.checks.findIndex((c) => c.id === id);
    record.checks[at] = makeCheck(id, () => framesProblems(record.frames.filter((f) => f.run === run), rows));
  }
  record.judgedAt = new Date().toISOString();
  return finish(record, say);
}

/** The command line; returns the exit code. `requireB12` and `say` are the tests' seams. */
export async function main(argv, { requireB12 = requireLaneB12ForHead, say = console.log } = {}) {
  if (argv.length > 1 || (argv.length === 1 && argv[0] !== '--judge')) {
    console.error(`unexpected argument "${argv.find((a) => a !== '--judge') ?? argv[1]}"\n${USAGE}`);
    return 2;
  }
  const refuse = (err) => {
    say(`lane-c12: refused: ${errText(err)}`);
    return 2;
  };
  if (argv[0] === '--judge') {
    try {
      return judge(say);
    } catch (err) {
      return refuse(err);
    }
  }
  let pre;
  try {
    pre = await preconditions(requireB12);
  } catch (err) {
    return refuse(err);
  }
  try {
    return await lane(pre, say);
  } catch (err) {
    say(`lane-c12: FAIL the lane did not end: ${errText(err)}`);
    return 1;
  }
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
