// lane-w13-window.mjs -- lane W13: Seraphis' drawer, highlights, menus, tooltip and browser in a real window, driven by
// the demo host at zoom 100 % and 150 % (specs/krate-demo-phase13 tasks.md T047; plan §10 "W13", PD14; SC-029). Run by
// the main loop only, alone, on the user's unlocked desktop with notifications off and nobody at the mouse, after lane
// B13 passed for HEAD; never by an agent. Builds nothing, installs nothing, plays no note, reads no stdin, asks nothing
// and generates no input.
//
// CLI: node specs/krate-demo-phase13/evidence/lane-w13-window.mjs            the two sessions; leaves the frames to judge
//      node specs/krate-demo-phase13/evidence/lane-w13-window.mjs --judge    reads judgement.md and sets the verdict
//
// Preconditions, before anything is launched or written: Windows; apps/krate-demo/node_modules; lane B13's record for
// HEAD, and its bundle and host unchanged on disk; busyMachine() null; FFmpeg with ddagrab; an unlocked desktop.
//
// Then one session per zoom step through openHostSession, with the bundle by its build-tree path. The session gives the
// host a settings folder of its own (APPDATA and USERPROFILE), seeded so that no update check starts and the zoom is set:
//   - the state is captured, the editor opened at content scale 1, the client area measured: it proves the zoom;
//   - discovery: version 1.0, panel_expansion, 245 elements;
//   - the 19 frames of FRAMES. After each step the lane waits for the end of the operation and for its terminal event.
//     After the last step of a frame: 300 ms, the capture (ddagrab, cropped to the client area, never the whole monitor),
//     and only then the next request, a state query included;
//   - after each expand, collapse, select and the reset: the reported state. For each expand and collapse: the order and
//     the operationId of the events. The first refused, failed or unanswered operation ends the session;
//   - the state again, equal to the first; the session's own shutdown(), which every path reaches.
//
// The 300 ms make this lane blind to a short delay: a drawer that reaches its place within them gives a correct picture.
// That `completed` never comes before the move is proven by SC-008 alone.
//
// Record: records/lane-w13/ (replaced by each run that passes the preconditions): result.json, zoom-<N>/<slug>.png,
// zoom-<N>/events.json, zoom-<N>/host-session.json (after an error also the protocol log and the host's stderr) and
// judgement.md, where the main loop answers each frame's question. `passed` stays false until --judge has read 38 times
// yes.
//
// Exit codes: 0 passed; 1 a check failed, or the frames are still to be judged; 2 usage or a failed precondition
// (nothing launched, nothing written).

import fs from 'node:fs';
import path from 'node:path';
import { performance } from 'node:perf_hooks';
import { setTimeout as delay } from 'node:timers/promises';

import { captureCommand } from '../../krate-demo-phase11/evidence/lane-w11-window.mjs';
import { BINARIES, BUNDLE } from './lane-b13-build.mjs';
import {
  busyMachine, headCommit, phaseBase, RECORDS_DIR, REPO_ROOT, requireLaneRecord, requireTool, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase13/evidence/lane-w13-window.mjs';
const OUT = `${RECORDS_DIR}/lane-w13`;
const WORK_ROOT = 'F:/tmp/krate-demo-phase13';
const APP_DIR = 'apps/krate-demo';

export const CLASS_ID = 'D13457BF55DC4576A26AF99B8873244D'; // plugins/seraphis/src/plugin_ids.h, kProcessorUID
const DESIGN = Object.freeze({ w: 1000, h: 700 }); // plugins/seraphis/resources/editor.uidesc, template "editor"
const ELEMENT_COUNT = 245;
export const ZOOMS = Object.freeze([100, 150]);

const SETTLE_MS = 300; // after the terminal event, before the capture: the window is painted
const EVENT_POLL_MS = 10;
// Hang guards, not timing bars.
const TERMINAL_GUARD_MS = 5000;
const CAPTURE_GUARD_MS = 20_000;

const abs = (p) => path.resolve(REPO_ROOT, p);

// ---- the frames (SC-029) --------------------------------------------------------------------------------------------

const act = (action, elementId) => ({ elementId, action }); // the request of performAction
const RESET = Object.freeze({ action: 'reset' });           // resetState
const nameOf = ({ action, elementId }) => (elementId ? `${action} ${elementId}` : action);

const BROWSER = 'header.preset_browser';
const DELAY_TOOLTIP = 'fx.fx_delay_feedback.tooltip';

/** The drawer's pages in the order of the strip; the first is the default. */
export const PAGES = Object.freeze([
  'page.cloud', 'page.morph', 'page.body', 'page.atmos', 'page.aether', 'page.fx', 'page.life_env',
]);

const pageShown = (label) => `the drawer at its open position with the controls of the ${label} page; the strip marks `
  + `${label}; the chevron points down`;
const OUTLINE = 'one bright cyan outline, and nowhere else';
const OWN_LOOK = "in the editor's own colours (panel, text, accent) and font, inside the frame, nothing shows through it";

const pageFrame = (slug, page, label) => ({ slug, shows: pageShown(label), steps: [act('select', page)], cleanup: [] });
const highlightFrame = (slug, elementId, shows, before = []) => ({
  slug, shows, steps: [...before, act('highlight', elementId)], cleanup: [act('clear_highlight', elementId)],
});
const menuFrame = (slug, elementId, label) => ({
  slug, shows: `the drawer open; the ${label} menu, open and fully drawn, ${OWN_LOOK}`,
  steps: [act('open', elementId)], cleanup: [act('close', elementId)],
});

/**
 * In the order of the run. `steps` lead to the frame; `cleanup` follows its capture, so that each frame starts with
 * nothing else shown. `shows` is what the main loop must see to answer yes.
 */
export const FRAMES = Object.freeze([
  {
    slug: 'default', steps: [], cleanup: [],
    shows: 'the drawer collapsed: only its strip shows and the chevron points up; the strip marks Cloud; no outline, menu, '
      + 'tooltip or browser',
  },
  // Right after `expand`, so an open position that the window has not drawn shows.
  { slug: 'page-cloud', shows: pageShown('Cloud'), steps: [act('expand', 'drawer')], cleanup: [] },
  pageFrame('page-morph', 'page.morph', 'Morph'),
  pageFrame('page-body', 'page.body', 'Body'),
  pageFrame('page-atmos', 'page.atmos', 'Atmos'),
  pageFrame('page-aether', 'page.aether', 'Aether'),
  pageFrame('page-fx', 'page.fx', 'FX'),
  pageFrame('page-life-env', 'page.life_env', 'Life/Env'),
  {
    slug: 'collapsed', steps: [act('collapse', 'drawer')], cleanup: [],
    shows: 'the drawer collapsed: no page and no remains of one; the macros and the controls beneath it show again; the '
      + 'chevron points up',
  },
  highlightFrame('highlight-handle', 'drawer.handle', `the drawer collapsed; around the DEEP handle ${OUTLINE}`),
  highlightFrame('highlight-page-body', 'page.body',
    `the drawer open on Body; around the Body segment of the strip ${OUTLINE}`,
    [act('expand', 'drawer'), act('select', 'page.body')]),
  highlightFrame('highlight-body-drive', 'body.body_drive', `the drawer open on Body; around the Body Drive control ${OUTLINE}`),
  highlightFrame('highlight-macro-dream', 'macros.macro_dream', `the drawer open; around the Dream macro ${OUTLINE}`),
  highlightFrame('highlight-constellation', 'cloud_view.constellation',
    `the drawer open; around the constellation ${OUTLINE}; it ends at the drawer's top edge and nothing of it lies on the drawer`),
  menuFrame('menu-body-material', 'body.body_material', 'Body Material'),
  menuFrame('menu-polyphony', 'header.global_polyphony', 'Polyphony'),
  {
    slug: 'tooltip-delay-feedback', steps: [act('select', 'page.fx'), act('show_tooltip', DELAY_TOOLTIP)],
    cleanup: [act('hide_tooltip', DELAY_TOOLTIP)],
    shows: `the drawer open on FX; the tooltip of the Delay Feedback control beside it, not covering it, ${OWN_LOOK}`,
  },
  {
    slug: 'preset-browser', shows: 'the preset browser, open, above everything else, with no preset of the user',
    steps: [act('open', BROWSER)], cleanup: [act('close', BROWSER)],
  },
  {
    // One thing of every kind is left for the reset to undo.
    slug: 'after-reset', cleanup: [],
    steps: [act('highlight', 'page.fx'), act('show_tooltip', DELAY_TOOLTIP), act('open', BROWSER), RESET],
    shows: 'the same picture as the frame default: the drawer collapsed, the strip marks Cloud, no outline, menu, tooltip or browser',
  },
]);

/** What the state query after a step must report, or null when the lane asks for none. */
function expectedState({ action, elementId }) {
  switch (action) {
    case 'expand': return { expanded: true };
    case 'collapse': return { expanded: false };
    case 'select': return { page: elementId };
    case 'reset': return { expanded: false, page: PAGES[0] };
    default: return null;
  }
}

// ---- pure rules (lane-w13-window.test.mjs) --------------------------------------------------------------------------

/** `elements` of a state answer against `{ expanded?, page? }`: with `page`, that page is selected and the six others are not. */
export function stateProblems({ expanded, page }, elements) {
  const wanted = [];
  if (expanded !== undefined) wanted.push(['drawer', 'expanded', expanded]);
  if (page !== undefined) wanted.push(...PAGES.map((id) => [id, 'selected', id === page]));
  return wanted.filter(([id, property, value]) => elements[id]?.[property] !== value)
    .map(([id, property, value]) => `${id} reports ${property} ${elements[id]?.[property]}, required is ${value}`);
}

const STATE_EVENTS = new Set(['presentation_state_changed', 'selected_tab_changed', 'element_visibility_changed']);
const TERMINAL_EVENTS = new Set(['action_completed', 'action_failed']);
const isTerminalOf = (operationId) => (e) => e.operationId === operationId && TERMINAL_EVENTS.has(e.type);

/**
 * The events of one expand or collapse. `events` are all events of the session; `from` and `to` are the range that
 * arrived between its request and the next one. The drawer's state event comes before the terminal event, every state
 * event of the range carries the operationId, and none of the operation comes after its end, however late.
 */
export function moveEventProblems({ operationId, expanded, from, to }, events) {
  const terminal = events.findIndex(isTerminalOf(operationId));
  const problems = [];
  let reported = false;
  for (const [i, e] of events.entries()) {
    if (!STATE_EVENTS.has(e.type)) continue;
    const what = `${e.type} of ${e.elementId}`;
    if (e.operationId !== operationId) {
      if (i >= from && i < to) problems.push(`${what} ${e.operationId === undefined ? 'without an operationId' : `with operation ${e.operationId}`}`);
    } else if (terminal < 0 || i > terminal) {
      problems.push(`${what} after its terminal event`);
    } else if (e.type === 'presentation_state_changed' && e.elementId === 'drawer' && e.state.expanded === expanded) {
      reported = true;
    }
  }
  if (!reported) problems.push(`no state event with expanded ${expanded} before the terminal event`);
  return problems;
}

/** getCapabilities' and getSchema's answers against SC-029's discovery line. */
export function discoveryProblems(capabilities, schema) {
  const problems = [];
  if (!capabilities.supported) {
    problems.push(`no Presentation API: ${capabilities.reason}`);
  } else {
    const { apiVersion, capabilities: names } = capabilities.capabilities;
    if (apiVersion.major !== 1 || apiVersion.minor !== 0) problems.push(`API version ${apiVersion.major}.${apiVersion.minor}, required is 1.0`);
    if (!names.includes('panel_expansion')) problems.push('the capability panel_expansion is not declared');
  }
  if (!schema.ok) problems.push(`the schema was refused: ${schema.error.code}`);
  else if (schema.value.elements.length !== ELEMENT_COUNT) problems.push(`${schema.value.elements.length} elements, required are ${ELEMENT_COUNT}`);
  return problems;
}

/** Why the client area ({ w, h } in physical pixels, or null) is not that of the seeded zoom, or null when it is. */
export function windowFailure(zoom, client) {
  const w = (DESIGN.w * zoom) / 100;
  const h = (DESIGN.h * zoom) / 100;
  if (!client) return 'the window was not measured';
  return client.w === w && client.h === h ? null : `the window is ${client.w} x ${client.h}, zoom ${zoom} % is ${w} x ${h}`;
}

/** The client area relative to the primary monitor, which must hold it whole and be ddagrab output 0 (captureCommand). */
export function regionOf({ found, matches, client, primary, onPrimary, dxgiPrimaryOutput }) {
  if (!found) throw new Error('no window with the title of the session was measured');
  if (matches !== 1) throw new Error(`${matches} windows have the title of the session`);
  if (!onPrimary) throw new Error('the client area of the window is not wholly on the primary monitor');
  if (dxgiPrimaryOutput !== 0) throw new Error(`the monitor of the window is output ${dxgiPrimaryOutput}, the capture reads output 0`);
  return { x: client.x - primary.left, y: client.y - primary.top, w: client.w, h: client.h };
}

/** The settings files of a session: no update check is due, and the zoom. */
export function seedsFor(zoom) {
  const folder = 'Krate Audio/Seraphis';
  return [
    { relativePath: `${folder}/update_state.json`, content: '{"last_check_epoch":0}', sessionStartKeys: ['last_check_epoch'] },
    { relativePath: `${folder}/ui_state.json`, content: `{"zoom_percent":${zoom}}` },
  ];
}

/** Why the binaries of lane B13's record are not the ones on disk; empty when they are. */
export function binaryProblems(binaries) {
  return Object.keys(BINARIES).flatMap((key) => {
    const recorded = binaries?.[key];
    if (!recorded?.path || !recorded.sha256) return [`lane B13 recorded no ${key}`];
    if (!fs.existsSync(abs(recorded.path))) return [`${key}: ${recorded.path} is missing`];
    return sha256File(abs(recorded.path)) === recorded.sha256 ? [] : [`${key}: ${recorded.path} is not the file lane B13 recorded`];
  });
}

/** Two captureState() answers, before the first request and after the reset, as the record keeps them. */
export function capturedStates(before, after) {
  return Object.fromEntries(['component', 'controller'].map((part) => [part, {
    before: before[part].sha256, after: after[part].sha256, equal: before[part].base64 === after[part].base64,
  }]));
}

const capturedFrame = (run, slug) => run?.frames.find((f) => f.slug === slug && /^[0-9a-f]{64}$/.test(f.sha256 ?? ''));

/** The failures of the sessions, one expected per zoom step; the frames' content is judgementProblems' part. */
export function judgeLane(runs) {
  return ZOOMS.flatMap((zoom) => {
    const run = runs.find((r) => r.zoom === zoom);
    if (!run) return [`zoom ${zoom}: did not run`];
    const failures = [];
    if (run.error) failures.push(run.error);
    const size = windowFailure(zoom, run.client);
    if (size) failures.push(size);
    failures.push(...run.problems);
    const missing = FRAMES.filter((f) => !capturedFrame(run, f.slug)).map((f) => f.slug);
    if (missing.length > 0) failures.push(`missing frames: ${missing.join(', ')}`);
    for (const f of run.frames) {
      if (run.client && (f.width !== run.client.w || f.height !== run.client.h)) {
        failures.push(`${f.slug} is ${f.width} x ${f.height}, not the client area`);
      }
    }
    if (run.droppedEvents > 0) failures.push(`${run.droppedEvents} events lost`);
    if (!run.capturedState) failures.push('the state was not captured before and after');
    for (const [part, { equal }] of Object.entries(run.capturedState ?? {})) {
      if (!equal) failures.push(`the ${part} state after the reset is not the one before the first request`);
    }
    if (run.outcome !== 'stopped') failures.push(`the session ended ${run.outcome}, required is stopped`);
    if (run.seeds.length !== seedsFor(zoom).length) failures.push(`${run.seeds.length} seeds in the session record`);
    for (const s of run.seeds) if (s.sha256Before !== s.sha256After) failures.push(`the seed ${s.relativePath} changed`);
    return failures.map((failure) => `zoom ${zoom}: ${failure}`);
  });
}

const NOT_CAPTURED = '(not captured)';
const frameRows = (runs) => ZOOMS.flatMap((zoom) => FRAMES.map(({ slug, shows }) => ({
  file: `zoom-${zoom}/${slug}.png`, shows,
  sha256: capturedFrame(runs.find((r) => r.zoom === zoom), slug)?.sha256 ?? NOT_CAPTURED,
})));

/** The form the main loop fills in: one line per frame of both sessions, captured or not. */
export function judgementMarkdown(runs) {
  return [
    '# Lane W13: frame judgement (SC-029)',
    '',
    `Written by \`${SCRIPT}\`. View each PNG and replace \`yes / no\` with the answer: does the frame show what its line`,
    `says? Then run \`node ${SCRIPT} --judge\`; the lane passes only when every answer is yes.`,
    '',
    'The picture is taken 300 ms after the operation ended, so a drawer that arrives a little late looks right here. That',
    '`completed` never comes before the move is proven by SC-008, not by these frames.',
    '',
    '| Frame | Must show | SHA-256 | Answer | Note |',
    '|---|---|---|---|---|',
    ...frameRows(runs).map(({ file, shows, sha256 }) => `| \`${file}\` | ${shows} | ${sha256} | yes / no |  |`),
    '',
  ].join('\n');
}

/** The lines of judgement.md: [{ file, sha256, answer }]. */
export function parseJudgement(text) {
  return text.split(/\r?\n/).map((line) => line.split('|').map((cell) => cell.trim()))
    .filter((cells) => cells.length >= 6 && /^`zoom-\d+\/[^`]+\.png`$/.test(cells[1]))
    .map((cells) => ({ file: cells[1].slice(1, -1), sha256: cells[3], answer: cells[4].toLowerCase() }));
}

/** The frames whose one line does not say yes to the picture that the lane took. */
export function judgementProblems(rows, runs) {
  return frameRows(runs).flatMap(({ file, sha256 }) => {
    const own = rows.filter((r) => r.file === file);
    if (own.length === 0) return [`${file}: no line in judgement.md`];
    if (own.length > 1) return [`${file}: ${own.length} lines in judgement.md`];
    if (own[0].sha256 !== sha256) return [`${file}: the line names another SHA-256 than the frame's`];
    return own[0].answer === 'yes' ? [] : [`${file}: the answer is "${own[0].answer}"`];
  });
}

// ---- one session ----------------------------------------------------------------------------------------------------

// Sends one step and waits until the operation has completed and its terminal event is here. A failure throws.
async function perform(api, events, run, step) {
  const name = nameOf(step);
  const from = events.length;
  const answer = step.action === RESET.action ? await api.resetState() : await api.performAction(step);
  if (!answer.ok) throw new Error(`${name}: refused: ${JSON.stringify(answer.error)}`);
  const { operationId, status, error } = answer.value;
  run.operations.push({ name, operationId, from });
  if (status === 'failed') throw new Error(`${name}: failed: ${JSON.stringify(error)}`);

  const end = await api.waitForOperation(operationId, TERMINAL_GUARD_MS);
  if (end.outcome !== 'ended' || end.record.status !== 'completed') {
    throw new Error(`${name}: ${end.outcome} ${end.record?.status ?? ''}: ${JSON.stringify(end.error ?? end.record.error ?? null)}`);
  }
  const deadline = performance.now() + TERMINAL_GUARD_MS;
  while (!events.some(isTerminalOf(operationId)) && performance.now() < deadline) await delay(EVENT_POLL_MS);
  const terminal = events.find(isTerminalOf(operationId));
  if (!terminal) throw new Error(`${name}: no terminal event within ${TERMINAL_GUARD_MS} ms`);
  if (terminal.type !== 'action_completed') throw new Error(`${name}: the event says ${terminal.status}`);
}

async function checkState(api, run, step) {
  const expected = expectedState(step);
  if (!expected) return;
  const ids = [...(expected.expanded === undefined ? [] : ['drawer']), ...(expected.page === undefined ? [] : PAGES)];
  const answer = await api.getState(ids);
  if (!answer.ok) throw new Error(`state query after ${nameOf(step)}: refused: ${JSON.stringify(answer.error)}`);
  const { elements } = answer.value.state;
  run.states.push({ after: nameOf(step), elements });
  run.problems.push(...stateProblems(expected, elements).map((p) => `${nameOf(step)}: ${p}`));
}

/**
 * Plays FRAMES. `events` is the live list of the session's presentation events; `capture(slug)` takes the picture and
 * `settle()` is the pause before it. Between the last step of a frame and its capture nothing is sent.
 */
export async function playFrames(api, events, run, { capture, settle = () => delay(SETTLE_MS) }) {
  for (const { slug, steps, cleanup } of FRAMES) {
    for (const [i, step] of steps.entries()) {
      if (i > 0) await checkState(api, run, steps[i - 1]);
      await perform(api, events, run, step);
    }
    await settle();
    run.frames.push({ slug, ...await capture(slug) });
    if (steps.length > 0) await checkState(api, run, steps.at(-1));
    for (const step of cleanup) await perform(api, events, run, step);
  }
  for (const [i, { name, operationId, from }] of run.operations.entries()) {
    const expanded = { 'expand drawer': true, 'collapse drawer': false }[name];
    if (expanded === undefined) continue;
    const to = run.operations[i + 1]?.from ?? events.length;
    run.problems.push(...moveEventProblems({ operationId, expanded, from, to }, events).map((p) => `${name}: ${p}`));
  }
}

// Through the app's asynchronous tool runner: a blocked event loop would trip the session's heartbeat watchdog.
async function capturePng(app, title, file, region) {
  const r = await app.runTool('ffmpeg', captureCommand(title, file, region), { env: process.env, timeoutMs: CAPTURE_GUARD_MS });
  if (r.status !== 0 || !fs.existsSync(file)) {
    throw new Error(`ddagrab wrote no frame (exit ${r.status}): ${r.error ?? r.stderr.trim().split(/\r?\n/).at(-1)}`);
  }
  const header = fs.readFileSync(file).subarray(0, 24); // PNG: the IHDR chunk holds the size at bytes 16 and 20
  return { sha256: sha256File(file), width: header.readUInt32BE(16), height: header.readUInt32BE(20) };
}

async function driveSession(app, host, title, events, run, recordDir) {
  const before = await host.captureState();
  const { contentScale } = await host.presentation.openEditor(title);
  if (contentScale !== 1) throw new Error(`the editor opened at content scale ${contentScale}, required is 1`);
  const measured = await app.measureWindow(app.runTool, process.env, title);
  run.client = measured.client ? { w: measured.client.w, h: measured.client.h } : null;
  run.dpi = measured.dpi ?? null;
  if (windowFailure(run.zoom, run.client)) return; // judgeLane names it
  const region = regionOf(measured);

  const api = host.presentationApi;
  run.problems.push(...discoveryProblems(await api.getCapabilities(), await api.getSchema()));
  await playFrames(api, events, run, {
    capture: async (slug) => {
      const png = await capturePng(app, title, path.join(recordDir, `${slug}.png`), region);
      console.log(`zoom ${run.zoom}: ${slug}`);
      return png;
    },
  });
  run.capturedState = capturedStates(before, await host.captureState());
}

async function runZoom(app, zoom, binaries) {
  const run = {
    zoom, client: null, dpi: null, frames: [], operations: [], states: [], problems: [], droppedEvents: 0,
    capturedState: null, outcome: null, seeds: [], error: null,
  };
  const events = [];
  const recordDir = abs(`${OUT}/zoom-${zoom}`);
  fs.mkdirSync(recordDir, { recursive: true });
  const workDir = fs.mkdtempSync(path.join(WORK_ROOT, 'w13-'));
  let host = null;
  try {
    host = await app.openHostSession({
      hostExe: abs(binaries.krateDemoHost.path), modulePath: abs(BUNDLE), classId: CLASS_ID,
      parameterMap: { entries: [{ semanticId: 'global.master_gain', vstId: 0 }] }, presetMap: { entries: [] },
      seeds: seedsFor(zoom), recordDir, workDir,
      onEvent: ({ method, params }) => {
        if (method !== 'presentation.events') return;
        events.push(...params.events);
        run.droppedEvents += params.dropped ?? 0;
      },
    });
    await driveSession(app, host, `krate-demo-w13-${process.pid}-${zoom}`, events, run, recordDir);
  } catch (err) {
    run.error = err.message;
  } finally {
    try {
      const ended = await host?.shutdown(); // a failed open has ended its host itself
      run.outcome = ended?.outcome ?? null;
      run.seeds = ended?.record.seeds ?? [];
    } catch (err) {
      run.error ??= `shutdown: ${err.message}`;
    }
    writeJson(path.join(recordDir, 'events.json'), events);
    for (const name of run.error ? ['protocol.jsonl', 'host-stderr.txt'] : []) {
      if (fs.existsSync(path.join(workDir, name))) fs.copyFileSync(path.join(workDir, name), path.join(recordDir, name));
    }
    fs.rmSync(workDir, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
  }
  return run;
}

// ---- main -----------------------------------------------------------------------------------------------------------

// The orchestrator's own modules. Imported here, so that the tests and --judge need no npm ci.
async function loadApp() {
  if (!fs.existsSync(abs(`${APP_DIR}/node_modules`))) throw new Error(`${APP_DIR}/node_modules is missing: run npm ci there`);
  const { openHostSession } = await import('../../../apps/krate-demo/src/host/index.ts');
  const { measureWindow, notificationState } = await import('../../../apps/krate-demo/src/capture/win32-query.ts');
  const { productionSeams } = await import('../../../apps/krate-demo/src/capture/seams.ts');
  return { openHostSession, measureWindow, notificationState, runTool: productionSeams.runTool };
}

/** Reads the answers in the record folder `dir` and sets the verdict of its result.json; returns the exit code. */
export function judge(dir) {
  const file = path.join(dir, 'result.json');
  const record = JSON.parse(fs.readFileSync(file, 'utf8'));
  const rows = parseJudgement(fs.readFileSync(path.join(dir, 'judgement.md'), 'utf8'));
  for (const { file: png, sha256 } of frameRows(record.runs)) {
    if (sha256 !== NOT_CAPTURED && sha256File(path.join(dir, png)) !== sha256) throw new Error(`${png} is not the frame the lane took`);
  }
  record.failures = [...judgeLane(record.runs), ...judgementProblems(rows, record.runs)];
  record.passed = record.failures.length === 0;
  record.judgedAt = new Date().toISOString();
  record.lastLine = record.passed
    ? `lane-w13: PASS ${ZOOMS.length} sessions of ${FRAMES.length} frames, every answer is yes`
    : `lane-w13: FAIL ${record.failures.join('; ')}`;
  writeJson(file, record);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

/** The command line; returns the exit code. */
export async function main(argv) {
  if (argv.length > 1 || (argv.length === 1 && argv[0] !== '--judge')) {
    console.error(`lane-w13: unexpected argument "${argv.find((a) => a !== '--judge') ?? argv[1]}"\nusage: node ${SCRIPT} [--judge]`);
    return 2;
  }
  if (argv[0] === '--judge') {
    try {
      return judge(abs(OUT));
    } catch (err) {
      console.log(`lane-w13: refused: ${err.message}`);
      return 2;
    }
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let app;
  const record = { script: SCRIPT, startedAt: new Date().toISOString() };
  try {
    if (process.platform !== 'win32') throw new Error('this lane runs on the Windows desktop only');
    app = await loadApp();
    record.head = headCommit();
    record.phaseBase = phaseBase();
    record.binaries = requireLaneRecord('B13', record.head).binaries;
    const stale = binaryProblems(record.binaries);
    if (stale.length > 0) throw new Error(`run lane B13 first (${stale.join('; ')})`);
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('ffmpeg/ddagrab', ['ffmpeg', '-hide_banner', '-h', 'filter=ddagrab'], 'Filter ddagrab');
    [record.ffmpeg] = requireTool('ffmpeg', ['ffmpeg', '-hide_banner', '-version'], 'ffmpeg version').split(/\r?\n/);
    record.notificationState = await app.notificationState(app.runTool, process.env);
    if (['QUNS_NOT_PRESENT', 'unknown'].includes(record.notificationState)) {
      throw new Error(`the desktop is not known to be unlocked (${record.notificationState})`);
    }
  } catch (err) {
    console.log(`lane-w13: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(WORK_ROOT, { recursive: true });
  record.runs = [];
  for (const zoom of ZOOMS) record.runs.push(await runZoom(app, zoom, record.binaries));

  record.finishedAt = new Date().toISOString();
  record.failures = judgeLane(record.runs);
  record.passed = false; // only --judge passes the lane
  record.lastLine = record.failures.length > 0
    ? `lane-w13: FAIL ${record.failures.join('; ')}`
    : `lane-w13: frames taken; answer every line of ${OUT}/judgement.md, then run node ${SCRIPT} --judge`;
  writeJson(abs(`${OUT}/result.json`), record);
  fs.writeFileSync(abs(`${OUT}/judgement.md`), judgementMarkdown(record.runs));
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
