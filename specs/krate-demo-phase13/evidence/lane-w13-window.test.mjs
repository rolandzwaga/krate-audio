// Tests for lane-w13-window.mjs (specs/krate-demo-phase13 tasks.md T047; plan §10 "W13"; SC-029).
// Run: node --test specs/krate-demo-phase13/evidence/lane-w13-window.test.mjs
// Nothing here starts a host, FFmpeg or a window: the frames are played against a model of the editor.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { REPO_ROOT } from './lane-common.mjs';
import {
  binaryProblems, capturedStates, CLASS_ID, discoveryProblems, FRAMES, judge, judgeLane, judgementMarkdown,
  judgementProblems, main, moveEventProblems, PAGES, parseJudgement, playFrames, regionOf, seedsFor, stateProblems,
  windowFailure, ZOOMS,
} from './lane-w13-window.mjs';

const RESET = 'reset';
const BROWSER = 'header.preset_browser';
const COVERED = ['macros.macro_gravity', 'macros.macro_dissolve', 'macros.macro_entropy', 'cloud_view.edit_mode',
  'cloud_view.blend', 'cloud_view.tilt']; // spec FR-037
const stepName = ({ action, elementId }) => (elementId ? `${action} ${elementId}` : action);

// ---- a model of the editor ------------------------------------------------------------------------------------------

const newEditor = () => ({ expanded: false, page: 'page.cloud', popup: null, tooltip: null, highlights: [] });

function isShown(editor, elementId) {
  const page = `page.${elementId.split('.')[0]}`;
  return PAGES.includes(page) ? editor.expanded && editor.page === page : !(editor.expanded && COVERED.includes(elementId));
}

// Applies one step; throws when the plugin would refuse it, or when it would change nothing.
function apply(editor, { action, elementId }) {
  if (action === RESET) {
    assert.ok(editor.expanded && editor.page !== 'page.cloud' && editor.popup && editor.tooltip && editor.highlights.length > 0,
      'the reset has something of every kind to undo');
    Object.assign(editor, newEditor());
    return;
  }
  if (action === 'expand' || action === 'collapse') {
    assert.equal(elementId, 'drawer');
    assert.equal(editor.expanded, action === 'collapse', `${action} moves the drawer`);
    assert.deepEqual([editor.popup, editor.tooltip, editor.highlights], [null, null, []]);
    editor.expanded = action === 'expand';
    return;
  }
  if (action === 'select') {
    assert.ok(PAGES.includes(elementId) && editor.page !== elementId, `${elementId} is another page`);
    assert.deepEqual([editor.popup, editor.tooltip, editor.highlights], [null, null, []]);
    editor.page = elementId;
    return;
  }
  const owner = elementId.replace(/\.tooltip$/, '');
  assert.ok(isShown(editor, owner), `${elementId} shows when ${action} comes`);
  if (action === 'open') {
    assert.equal(editor.popup, null);
    editor.popup = elementId;
  } else if (action === 'close') {
    assert.equal(editor.popup, elementId);
    editor.popup = null;
  } else if (action === 'show_tooltip') {
    assert.notEqual(owner, elementId, 'a tooltip element is named');
    assert.equal(editor.tooltip, null);
    editor.tooltip = elementId;
  } else if (action === 'hide_tooltip') {
    assert.equal(editor.tooltip, elementId);
    editor.tooltip = null;
  } else if (action === 'highlight') {
    editor.highlights.push(elementId);
  } else if (action === 'clear_highlight') {
    assert.ok(editor.highlights.includes(elementId));
    editor.highlights = editor.highlights.filter((id) => id !== elementId);
  } else {
    assert.fail(`unexpected action ${action}`);
  }
}

// ---- the frames -----------------------------------------------------------------------------------------------------

test("the frames are SC-029's 19, in its order, each showing its subject and nothing else", () => {
  const editor = newEditor();
  const shown = FRAMES.map((frame) => {
    for (const step of frame.steps) apply(editor, step);
    const now = structuredClone(editor);
    for (const step of frame.cleanup) apply(editor, step);
    return now;
  });
  const collapsed = { ...newEditor(), page: 'page.life_env' };
  const open = (page, more = {}) => ({ ...newEditor(), expanded: true, page, ...more });
  assert.deepEqual(shown, [
    newEditor(),
    ...PAGES.map((page) => open(page)),
    collapsed,
    { ...collapsed, highlights: ['drawer.handle'] },
    ...['page.body', 'body.body_drive', 'macros.macro_dream', 'cloud_view.constellation']
      .map((id) => open('page.body', { highlights: [id] })),
    open('page.body', { popup: 'body.body_material' }),
    open('page.body', { popup: 'header.global_polyphony' }),
    open('page.fx', { tooltip: 'fx.fx_delay_feedback.tooltip' }),
    open('page.fx', { popup: BROWSER }),
    newEditor(),
  ]);
});

test('19 unique slugs; frame 1 follows nothing, 2 the expand, 9 the explicit collapse, 19 the reset', () => {
  assert.equal(FRAMES.length, 19);
  assert.equal(new Set(FRAMES.map((f) => f.slug)).size, 19);
  for (const { slug, shows } of FRAMES) {
    assert.match(slug, /^[a-z0-9-]+$/);
    assert.ok(shows.length > 0 && !/[|\r\n]/.test(shows), `${slug}: its question fits one table cell`);
  }
  assert.deepEqual(FRAMES[0].steps, []);
  assert.deepEqual(FRAMES[1].steps.map(stepName), ['expand drawer']);
  assert.deepEqual(FRAMES[8].steps.map(stepName), ['collapse drawer']);
  assert.equal(stepName(FRAMES[18].steps.at(-1)), RESET);
});

test('the drawer moves by three operations and a reset; a clean-up neither moves it nor selects a page', () => {
  const steps = FRAMES.flatMap((f) => f.steps.map(stepName)).filter((s) => / drawer$|^reset$/.test(s));
  assert.deepEqual(steps, ['expand drawer', 'collapse drawer', 'expand drawer', RESET]);
  for (const { action } of FRAMES.flatMap((f) => f.cleanup)) assert.ok(['close', 'clear_highlight', 'hide_tooltip'].includes(action));
});

// ---- the order of requests and captures -----------------------------------------------------------------------------

// The host's presentation interface over the model. `log` holds every request, pause and capture in order.
function fakeSession({ change = () => {} } = {}) {
  const editor = newEditor();
  const log = [];
  const events = [];
  const run = { frames: [], operations: [], states: [], problems: [] };
  let nextId = 1;
  const start = async (step) => {
    log.push(`request ${stepName(step)}`);
    const before = editor.expanded;
    apply(editor, step);
    const operationId = nextId++;
    if (editor.expanded !== before) {
      events.push({ type: 'presentation_state_changed', elementId: 'drawer', state: { expanded: editor.expanded }, operationId });
    }
    events.push({ type: 'action_completed', operationId, status: 'completed' });
    const answer = { ok: true, value: { operationId, status: 'accepted' } };
    change({ step, answer, events });
    return answer;
  };
  const api = {
    performAction: (request) => start(request),
    resetState: () => start({ action: RESET }),
    waitForOperation: async (operationId) => {
      log.push('wait');
      return { outcome: 'ended', record: { operationId, status: 'completed' } };
    },
    getState: async (elementIds) => {
      log.push('state');
      const all = { drawer: { expanded: editor.expanded }, ...Object.fromEntries(PAGES.map((p) => [p, { selected: p === editor.page }])) };
      return { ok: true, value: { state: { elements: Object.fromEntries(elementIds.map((id) => [id, all[id]])) } } };
    },
  };
  const seams = {
    settle: async () => { log.push('settle'); },
    capture: async (slug) => { log.push(`capture ${slug}`); return { sha256: 'a'.repeat(64), width: 1000, height: 700 }; },
  };
  return { api, events, run, seams, log, play: () => playFrames(api, events, run, seams) };
}

test('after the last step of a frame: the pause, the capture, and only then a query or the next request', async () => {
  const session = fakeSession();
  await session.play();
  assert.deepEqual(session.run.problems, []);
  assert.deepEqual(session.run.frames.map((f) => f.slug), FRAMES.map((f) => f.slug));

  const queried = (step) => ['expand', 'collapse', 'select', RESET].includes(step.action);
  const expected = [];
  for (const { slug, steps, cleanup } of FRAMES) {
    for (const [i, step] of steps.entries()) {
      expected.push(`request ${stepName(step)}`, 'wait');
      if (i < steps.length - 1 && queried(step)) expected.push('state');
    }
    expected.push('settle', `capture ${slug}`);
    if (steps.length > 0 && queried(steps.at(-1))) expected.push('state');
    for (const step of cleanup) expected.push(`request ${stepName(step)}`, 'wait');
  }
  assert.deepEqual(session.log, expected);
  assert.equal(session.run.states.length, 3 + 6 + 2 + 1, 'the drawer 3 times, 8 selects, the reset');
});

test('a refused or failed operation, and one that ends in an action_failed event, stop the run', async () => {
  const onOpen = (act) => ({ change: (all) => { if (stepName(all.step) === 'open body.body_material') act(all); } });
  const refused = fakeSession(onOpen(({ answer }) => Object.assign(answer, { ok: false, error: { code: 'element_unavailable' } })));
  await assert.rejects(refused.play(), /open body\.body_material: refused.*element_unavailable/);
  assert.equal(refused.log.at(-1), 'request open body.body_material');

  const failed = fakeSession(onOpen(({ answer }) => Object.assign(answer.value, { status: 'failed', error: { code: 'action_execution_failed' } })));
  await assert.rejects(failed.play(), /open body\.body_material: failed.*action_execution_failed/);

  const failedEvent = fakeSession(onOpen(({ events }) => Object.assign(events.at(-1), { type: 'action_failed', status: 'failed' })));
  await assert.rejects(failedEvent.play(), /open body\.body_material: the event says failed/);
});

test('an operation that does not end completed stops the run', async () => {
  for (const [answer, reason] of [
    [{ outcome: 'timed_out', record: { status: 'pending' } }, /timed_out/],
    [{ outcome: 'ended', record: { status: 'failed', error: { code: 'panel' } } }, /failed/],
    [{ outcome: 'refused', error: { code: 'invalid_action_arguments' } }, /refused/],
  ]) {
    const session = fakeSession();
    session.api.waitForOperation = async () => answer;
    await assert.rejects(session.play(), reason);
  }
});

test('a refused state query stops the run; a wrong state and a wrong event order are kept as problems', async () => {
  const refused = fakeSession();
  refused.api.getState = async () => ({ ok: false, error: { code: 'editor_unavailable' } });
  await assert.rejects(refused.play(), /editor_unavailable/);

  const wrong = fakeSession();
  const { getState } = wrong.api;
  wrong.api.getState = async (ids) => {
    const answer = await getState(ids);
    if (answer.value.state.elements['page.cloud']) answer.value.state.elements['page.cloud'].selected = true;
    return answer;
  };
  await wrong.play();
  assert.equal(wrong.run.problems.length, 8); // the 8 selects; the reset does select page.cloud
  assert.match(wrong.run.problems[0], /select page\.morph: page\.cloud/);

  const swapped = fakeSession({
    change: ({ step, events }) => { if (step.action === 'collapse') events.push(events.splice(-2, 1)[0]); },
  });
  await swapped.play();
  assert.ok(swapped.run.problems.length > 0);
  for (const problem of swapped.run.problems) assert.match(problem, /^collapse drawer: /);
});

// ---- the event rule -------------------------------------------------------------------------------------------------

const stateEvent = (operationId, expanded = true) => ({ type: 'presentation_state_changed', elementId: 'drawer', state: { expanded },
  ...(operationId === undefined ? {} : { operationId }) });
const doneEvent = (operationId) => ({ type: 'action_completed', operationId, status: 'completed' });
const problemsOf = (events, more = {}) =>
  moveEventProblems({ operationId: 7, expanded: true, from: 0, to: events.length, ...more }, events);

test('the event rule: the state event, then the terminal event, both of the operation', () => {
  assert.deepEqual(problemsOf([stateEvent(7), doneEvent(7)]), []);
  assert.deepEqual(problemsOf([stateEvent(undefined), stateEvent(3), doneEvent(3), stateEvent(7), doneEvent(7)], { from: 3 }), [],
    'events from before the request do not count');
});

test('the event rule fails on a state event after the terminal event, also when it comes during a later operation', () => {
  assert.match(problemsOf([doneEvent(7), stateEvent(7)]).join(), /after its terminal event/);
  assert.match(problemsOf([stateEvent(7), doneEvent(7), stateEvent(7)]).join(), /after its terminal event/);
  assert.match(problemsOf([stateEvent(7), doneEvent(7), doneEvent(8), stateEvent(7)], { to: 2 }).join(), /after its terminal event/);
});

test('the event rule fails on a state event of another operation, and on one without any', () => {
  assert.match(problemsOf([stateEvent(6), stateEvent(7), doneEvent(7)]).join(), /operation 6/);
  assert.match(problemsOf([stateEvent(undefined), stateEvent(7), doneEvent(7)]).join(), /without an operationId/);
  assert.match(problemsOf([stateEvent(7), doneEvent(7), { ...stateEvent(undefined), type: 'element_visibility_changed' }]).join(),
    /without an operationId/);
});

test('the event rule fails without the state event, with the other value, and with another element only', () => {
  const missing = /no state event with expanded true/;
  assert.match(problemsOf([doneEvent(7)]).join(), missing);
  assert.match(problemsOf([stateEvent(7, false), doneEvent(7)]).join(), missing);
  assert.match(problemsOf([{ ...stateEvent(7), elementId: 'page.fx' }, doneEvent(7)]).join(), missing);
});

// ---- the state rule, discovery, the window --------------------------------------------------------------------------

const pages = (...selected) => Object.fromEntries(PAGES.map((p) => [p, { selected: selected.includes(p) }]));

test('the state rule: the drawer, and exactly one selected page', () => {
  assert.deepEqual(stateProblems({ expanded: true }, { drawer: { expanded: true } }), []);
  assert.equal(stateProblems({ expanded: true }, { drawer: { expanded: false } }).length, 1);
  assert.equal(stateProblems({ expanded: false }, {}).length, 1);
  assert.deepEqual(stateProblems({ page: 'page.fx' }, pages('page.fx')), []);
  assert.match(stateProblems({ page: 'page.fx' }, pages('page.fx', 'page.body')).join(), /^page\.body reports selected true/);
  assert.match(stateProblems({ page: 'page.fx' }, pages()).join(), /^page\.fx reports selected false/);
  const { 'page.morph': gone, ...six } = pages('page.fx');
  assert.equal(gone.selected, false);
  assert.match(stateProblems({ page: 'page.fx' }, six).join(), /^page\.morph reports selected undefined/);
  assert.equal(stateProblems({ expanded: false, page: 'page.cloud' }, { drawer: { expanded: true }, ...pages('page.fx') }).length, 3);
});

test('discovery: version 1.0, panel_expansion, 245 elements', () => {
  const capabilities = (more = {}) => ({ supported: true,
    capabilities: { apiVersion: { major: 1, minor: 0 }, capabilities: ['tab_selection', 'panel_expansion'], ...more } });
  const schema = (n) => ({ ok: true, value: { elements: Array.from({ length: n }, () => ({})) } });
  assert.deepEqual(discoveryProblems(capabilities(), schema(245)), []);
  assert.match(discoveryProblems(capabilities({ apiVersion: { major: 1, minor: 1 } }), schema(245)).join(), /version 1\.1/);
  assert.match(discoveryProblems(capabilities({ capabilities: ['tab_selection'] }), schema(245)).join(), /panel_expansion/);
  assert.match(discoveryProblems(capabilities(), schema(244)).join(), /244 elements/);
  assert.match(discoveryProblems({ supported: false, reason: 'no_interface' }, schema(245)).join(), /no_interface/);
  assert.match(discoveryProblems(capabilities(), { ok: false, error: { code: 'x' } }).join(), /schema.*x/);
});

test('the client area is 1000 x 700 times the zoom', () => {
  assert.deepEqual(ZOOMS, [100, 150]);
  assert.equal(windowFailure(100, { w: 1000, h: 700 }), null);
  assert.equal(windowFailure(150, { w: 1500, h: 1050 }), null);
  assert.match(windowFailure(150, { w: 1000, h: 700 }), /1000 x 700.*1500 x 1050/);
  assert.match(windowFailure(100, { w: 1000, h: 701 }), /1000 x 701/);
  assert.match(windowFailure(100, null), /not measured/);
});

test('the capture region is the client area on the primary monitor, or a refusal', () => {
  const measured = (more = {}) => ({ found: true, matches: 1, onPrimary: true, dxgiPrimaryOutput: 0, dpi: 96,
    client: { x: 108, y: 131, w: 1000, h: 700 }, primary: { left: 0, top: 0, right: 2560, bottom: 1440 }, ...more });
  assert.deepEqual(regionOf(measured()), { x: 108, y: 131, w: 1000, h: 700 });
  for (const more of [{ found: false }, { matches: 2 }, { onPrimary: false }, { dxgiPrimaryOutput: 1 }, { dxgiPrimaryOutput: null }]) {
    assert.throws(() => regionOf(measured(more)), /window/);
  }
});

test('the session loads the processor class of plugin_ids.h, with both seeds in the Seraphis settings folder', () => {
  const ids = fs.readFileSync(path.join(REPO_ROOT, 'plugins/seraphis/src/plugin_ids.h'), 'utf8');
  const words = /kProcessorUID\(([^)]*)\)/.exec(ids)[1].split(',').map((w) => w.trim().slice(2));
  assert.equal(CLASS_ID, words.join('').toUpperCase());
  const [update, ui] = seedsFor(150);
  assert.equal(update.relativePath, 'Krate Audio/Seraphis/update_state.json');
  assert.deepEqual(update.sessionStartKeys, ['last_check_epoch']);
  assert.ok('last_check_epoch' in JSON.parse(update.content));
  assert.equal(ui.relativePath, 'Krate Audio/Seraphis/ui_state.json');
  assert.deepEqual(JSON.parse(ui.content), { zoom_percent: 150 });
});

test('the binaries must be the ones lane B13 recorded', () => {
  const file = path.join(REPO_ROOT, 'specs/krate-demo-phase13/spec.md');
  const sha256 = createHash('sha256').update(fs.readFileSync(file)).digest('hex');
  const good = { path: 'specs/krate-demo-phase13/spec.md', sha256 };
  assert.deepEqual(binaryProblems({ seraphis: good, krateDemoHost: good }), []);
  assert.match(binaryProblems({ seraphis: { ...good, sha256: 'b'.repeat(64) }, krateDemoHost: good }).join(), /seraphis/);
  assert.match(binaryProblems({ seraphis: good, krateDemoHost: { ...good, path: 'no/such/file' } }).join(), /krateDemoHost/);
  assert.equal(binaryProblems(undefined).length, 2);
});

// ---- the verdict ----------------------------------------------------------------------------------------------------

const hashOf = (text) => createHash('sha256').update(text).digest('hex');
const frameFile = (zoom, slug) => `zoom-${zoom}/${slug}.png`;
const blob = (component, controller = '') => ({ component: { base64: component, sha256: hashOf(component), bytes: component.length },
  controller: { base64: controller, sha256: hashOf(controller), bytes: controller.length } });

function goodRun(zoom) {
  const client = { w: 10 * zoom, h: 7 * zoom };
  return {
    zoom, client, error: null, problems: [], droppedEvents: 0, outcome: 'stopped',
    capturedState: capturedStates(blob('AAAA'), blob('AAAA')),
    seeds: seedsFor(zoom).map(({ relativePath }) => ({ relativePath, sha256Before: 'c', sha256After: 'c' })),
    frames: FRAMES.map(({ slug }) => ({ slug, sha256: hashOf(frameFile(zoom, slug)), width: client.w, height: client.h })),
  };
}
const goodRuns = () => ZOOMS.map(goodRun);

function assertFails(change, pattern) {
  const runs = goodRuns();
  change(runs[1], runs);
  const failures = judgeLane(runs);
  assert.equal(failures.length, 1, failures.join('; '));
  assert.match(failures[0], pattern);
}

test('judgeLane: two sessions of 19 frames pass; a missing or resized frame and a wrong window fail', () => {
  assert.deepEqual(judgeLane(goodRuns()), []);
  assert.equal(judgeLane([]).length, 2);
  assertFails((run, runs) => runs.pop(), /zoom 150: did not run/);
  for (const { slug } of FRAMES) {
    assertFails((run) => { run.frames = run.frames.filter((f) => f.slug !== slug); }, new RegExp(`zoom 150: missing frames: ${slug}$`));
  }
  assertFails((run) => { run.frames[3].sha256 = null; }, new RegExp(`missing frames: ${FRAMES[3].slug}$`));
  assertFails((run) => { run.frames[2].width = 1498; }, /1498 x 1050/);
  assertFails((run) => Object.assign(run, goodRun(100), { zoom: 150 }), /1000 x 700.*1500 x 1050/);
});

test('judgeLane: an error, a problem, lost events, a changed state or seed and an unclean end fail', () => {
  assertFails((run) => { run.error = 'no terminal event'; }, /zoom 150: no terminal event/);
  assertFails((run) => { run.problems = ['page.fx reports selected true']; }, /page\.fx/);
  assertFails((run) => { run.droppedEvents = 2; }, /2 events lost/);
  assertFails((run) => { run.capturedState = capturedStates(blob('AAAA'), blob('AAAB')); }, /component state/);
  assertFails((run) => { run.capturedState = null; }, /state/);
  assertFails((run) => { run.seeds[1].sha256After = 'd'; }, /ui_state\.json/);
  assertFails((run) => { run.seeds = []; }, /seed/);
  for (const outcome of ['killed', 'hung', null]) assertFails((run) => { run.outcome = outcome; }, new RegExp(`ended ${outcome}`));
});

// ---- judgement.md ---------------------------------------------------------------------------------------------------

const answered = (answer = 'yes') => judgementMarkdown(goodRuns()).replaceAll('| yes / no |', `| ${answer} |`);
const judged = (text) => judgementProblems(parseJudgement(text), goodRuns());

test('judgement.md has one open line per frame of both sessions, captured or not', () => {
  const rows = parseJudgement(judgementMarkdown(goodRuns()));
  assert.deepEqual(rows.map((r) => r.file), ZOOMS.flatMap((zoom) => FRAMES.map((f) => frameFile(zoom, f.slug))));
  assert.equal(rows.length, 38);
  assert.ok(rows.every((r) => r.answer === 'yes / no'));
  assert.equal(parseJudgement(judgementMarkdown([])).length, 38);
  for (const { shows } of FRAMES) assert.ok(judgementMarkdown([]).includes(shows));
});

test('only 38 times yes passes; a missing, a double, an unanswered and a "no" row fail', () => {
  assert.deepEqual(judged(answered()), []);
  assert.deepEqual(judged(answered('Yes')), []);
  assert.equal(judged(judgementMarkdown(goodRuns())).length, 38);
  const line = answered().split('\n').find((l) => l.includes(frameFile(150, FRAMES[8].slug)));
  const oneRow = (replacement) => judged(answered().replace(line, replacement));
  for (const [replacement, reason] of [
    ['', /no line/],
    [`${line}\n${line}`, /2 lines/],
    [line.replace('| yes |', '| yes / no |'), /"yes \/ no"/],
    [line.replace('| yes |', '| no |'), /"no"/],
    [line.replace('| yes |', '|  |'), /""/],
    [line.replace(/[0-9a-f]{64}/, 'e'.repeat(64)), /SHA-256/],
  ]) {
    const problems = oneRow(replacement);
    assert.equal(problems.length, 1, problems.join('; '));
    assert.match(problems[0], reason);
    assert.ok(problems[0].startsWith(frameFile(150, FRAMES[8].slug)));
  }
});

test('--judge: passes a complete record, keeps a failed run failed, and refuses a changed frame', (t) => {
  t.mock.method(console, 'log', () => {});
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-w13-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const write = (runs, text) => {
    for (const { zoom, frames } of runs) {
      fs.mkdirSync(path.join(dir, `zoom-${zoom}`), { recursive: true });
      for (const { slug } of frames) fs.writeFileSync(path.join(dir, frameFile(zoom, slug)), frameFile(zoom, slug));
    }
    fs.writeFileSync(path.join(dir, 'result.json'), JSON.stringify({ head: 'h', runs, passed: false }));
    fs.writeFileSync(path.join(dir, 'judgement.md'), text);
  };
  const record = () => JSON.parse(fs.readFileSync(path.join(dir, 'result.json'), 'utf8'));

  assert.throws(() => judge(dir), /ENOENT/);

  write(goodRuns(), answered());
  assert.equal(judge(dir), 0);
  assert.equal(record().passed, true);
  assert.match(record().lastLine, /PASS/);
  assert.equal(record().head, 'h');

  write(goodRuns(), judgementMarkdown(goodRuns()));
  assert.equal(judge(dir), 1);
  assert.equal(record().passed, false);

  const broken = goodRuns();
  broken[0].outcome = 'killed';
  write(broken, answered());
  assert.equal(judge(dir), 1);
  assert.match(record().lastLine, /zoom 100: .*killed/);

  write(goodRuns(), answered());
  fs.writeFileSync(path.join(dir, frameFile(100, FRAMES[0].slug)), 'another picture');
  assert.throws(() => judge(dir), new RegExp(FRAMES[0].slug));
});

test('any other argument is a usage error: exit 2, nothing started', async (t) => {
  const error = t.mock.method(console, 'error', () => {});
  for (const argv of [['--unexpected'], ['--judge', 'now'], ['100']]) assert.equal(await main(argv), 2);
  assert.equal(error.mock.callCount(), 3);
  assert.match(error.mock.calls[0].arguments[0], /usage: .*lane-w13-window\.mjs/);
});
