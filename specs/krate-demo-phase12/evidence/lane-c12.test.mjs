// Tests for lane-c12.mjs (specs/krate-demo-phase12 tasks.md T066; plan §10 "C12, in order" and its check table).
// Run: node --test specs/krate-demo-phase12/evidence/lane-c12.test.mjs
// Nothing here starts a host, a recorder or a plugin: each named check gets a small hand-made record.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import {
  abortSignalPath, actionProblems, audioThreadProblems, blockProblems, CHECK_IDS, concurrentProblems, elementProblems,
  exitProblems, expandedProblems, framesProblems, initialStepsProblems, judgementMarkdown, laneChecks, main, makeCheck, markersOf,
  mustCompleteProblems, noteProblems, parseJudgement, popupOpenProblems, PROJECTS, refusedProblems, reportProblems, resetProblems,
  restoredProblems, scrollProblems, seedProblems, uiThreadProblems, verdictOf, WORK,
} from './lane-c12.mjs';
import { LANE_B12_BINARIES, REPO_ROOT, requireLaneB12ForHead } from './lane-common.mjs';

const RATE = 48_000;
const HEAD = '1'.repeat(40);
const at = (i) => `/segments/0/actions/${i}`;

// Exactly one problem, and it matches.
function assertOne(problems, pattern) {
  assert.equal(problems.length, 1, problems.join(' | '));
  assert.match(problems[0], pattern);
}

// ---- hand-made records ------------------------------------------------------------------------------------------------

const DEMO = {
  segments: [{
    id: 'tour',
    actions: [
      { type: 'select_page', pageId: 'main.about_tab' },
      { type: 'presentation', action: 'open', elementId: 'controls.mode_popup' },
      { type: 'set_parameter', parameterId: 'gain', value: 0.5 },
      { type: 'presentation', action: 'highlight', elementId: 'controls.gain_control' },
      { type: 'capture_marker', marker: 'gain_lit' },
      { type: 'presentation', action: 'close', elementId: 'controls.mode_popup' },
    ],
  }],
};

// One action of an execution log; its own time is 1 s of the segment clock, 4 s of the process clock.
const logged = (i, timingClass, live = {}, more = {}) => ({
  path: at(i), type: 'presentation', timingClass, sample: RATE, absoluteSample: 4 * RATE, status: 'ok', live, ...more,
});
const ms = (n) => (n * RATE) / 1000;

const goodActions = () => [
  logged(0, 'must_complete', { issueSample: 4 * RATE, completionSample: 4 * RATE + ms(300) }, { type: 'select_page' }),
  logged(1, 'must_complete', {
    issueSample: 4 * RATE, completionSample: 4 * RATE + ms(20),
    presentation: { elementId: 'controls.mode_popup', status: 'completed', checkedState: { 'controls.mode_popup': { open: true } } },
  }),
  { path: at(2), type: 'set_parameter', timingClass: 'fixed', sample: RATE, absoluteSample: 4 * RATE, status: 'ok' },
  logged(3, 'concurrent', { issueSample: 5 * RATE, completionSample: 5 * RATE + ms(300) }),
  { path: at(4), type: 'capture_marker', timingClass: 'delayable', sample: RATE, absoluteSample: 4 * RATE, status: 'ok' },
  logged(5, 'must_complete', { issueSample: 4 * RATE, completionSample: 4 * RATE + ms(20) }),
];
const view = (selected, expanded = {}) => ({ selected, expanded });
const makeLog = (actions = goodActions(), more = {}) => ({
  segmentId: 'tour', take: { sampleRate: RATE, contentStartSample: 3 * RATE }, actions,
  presentation: { steps: [], capturedState: view(['a'], { p: false }), restoredState: view(['a'], { p: false }) },
  cleanup: { presentationReset: { result: 'ok', at: null } }, ...more,
});
const withAction = (i, changed) => makeLog(goodActions().map((a) => (a.path === at(i) ? { ...a, ...changed } : a)));

// ---- sc025 / sc026: the exits and the actions -------------------------------------------------------------------------

test('exitProblems: the exit code, the record state and the hang guard', () => {
  const run = (code, state, timedOut = false) => ({ label: 'r', exit: { code }, timedOut, record: { state } });
  assert.deepEqual(exitProblems(run(0, 'completed'), 0, 'completed'), []);
  assert.deepEqual(exitProblems(run(5, 'aborted'), 5, 'aborted'), []);
  assertOne(exitProblems(run(1, 'completed'), 0, 'completed'), /exit 1, required is 0/);
  assertOne(exitProblems(run(0, 'completed_with_failures'), 0, 'completed'), /completed_with_failures/);
  assertOne(exitProblems(run(0, 'completed', true), 0, 'completed'), /hang guard/);
  assertOne(exitProblems({ label: 'r', exit: { code: 0 }, timedOut: false, record: null }, 0, 'completed'), /no run record/);
  assertOne(exitProblems(undefined, 0, 'completed'), /did not run/);
});

test('actionProblems: every presentation action of the file is in the log with status ok', () => {
  assert.deepEqual(actionProblems(DEMO, [makeLog()]), []);
});

test('actionProblems: a highlight without ok, a missing action, a missing log and a file without one', () => {
  for (const status of ['failed', 'not_run']) {
    assertOne(actionProblems(DEMO, [withAction(3, { status })]), new RegExp(`actions/3.*${status}`));
  }
  assertOne(actionProblems(DEMO, [makeLog(goodActions().filter((a) => a.path !== at(3)))]), /actions\/3.*not in the log/);
  assertOne(actionProblems(DEMO, []), /tour.*no execution log/);
  assertOne(actionProblems({ segments: [{ id: 'tour', actions: [{ type: 'wait', durationMs: 5 }] }] }, [makeLog()]),
    /no presentation action/);
});

test('mustCompleteProblems: 300 ms passes, 301 ms fails, and so do a missing sample and no such action', () => {
  assert.deepEqual(mustCompleteProblems([makeLog()]), []);
  assertOne(mustCompleteProblems([withAction(1, { live: { completionSample: 4 * RATE + ms(301) } })]), /actions\/1.*301/);
  assertOne(mustCompleteProblems([withAction(1, { live: {} })]), /actions\/1.*no completion/);
  assertOne(mustCompleteProblems([withAction(1, { absoluteSample: null })]), /actions\/1.*no completion/);
  assertOne(mustCompleteProblems([makeLog([])]), /no must_complete/);
  assertOne(mustCompleteProblems([]), /no must_complete/);
});

test('mustCompleteProblems: a preset load is not a presentation action', () => {
  const load = { path: at(6), type: 'load_preset', timingClass: 'must_complete', absoluteSample: 0, status: 'ok',
    live: { completionSample: ms(900) } };
  assert.deepEqual(mustCompleteProblems([makeLog([...goodActions(), load])]), []);
});

test('concurrentProblems: measured from the issue, not from the action\'s own time', () => {
  assert.deepEqual(concurrentProblems([makeLog()]), []);
  assertOne(concurrentProblems([withAction(3, { live: { issueSample: 5 * RATE, completionSample: 5 * RATE + ms(301) } })]),
    /actions\/3.*301/);
  assertOne(concurrentProblems([withAction(3, { live: { completionSample: 5 * RATE } })]), /actions\/3.*no completion/);
  assertOne(concurrentProblems([makeLog([])]), /no concurrent/);
});

// ---- sc025: the host log ----------------------------------------------------------------------------------------------

const WAV = 'F:\\x\\plugin-audio.wav';
const hostLog = (blocks = [0, 1, 2], count = 3) => [
  { event: 'start', fields: { run: 1, wavPath: WAV }, thread: 'ui' },
  ...blocks.map((block) => ({ event: 'block', fields: { run: 1, block }, thread: 'audio' })),
  { event: 'presentation_call', fields: { operation: 'performAction' }, thread: 'ui' },
  { event: 'stop', fields: { run: 1, blocks: count }, thread: 'ui' },
];

test('blockProblems: every block index of the take, as many as the stop line counts', () => {
  assert.deepEqual(blockProblems(hostLog(), [WAV]), []);
  assert.deepEqual(blockProblems(hostLog([1, 0, 2]), ['F:/x/plugin-audio.wav']), []);
});

test('blockProblems: a missing index, one too many, a repeated one, no stop line, no start line', () => {
  assertOne(blockProblems(hostLog([0, 2]), [WAV]), /1 missing.*first 1/);
  assertOne(blockProblems(hostLog([0, 1, 2, 3]), [WAV]), /4 block records.*counts 3/);
  assertOne(blockProblems(hostLog([0, 1, 1, 2]), [WAV]), /4 block records.*counts 3/);
  assertOne(blockProblems(hostLog().slice(0, -1), [WAV]), /no stop line/);
  assertOne(blockProblems(hostLog([], 0), [WAV]), /0 blocks/);
  assertOne(blockProblems([], [WAV]), /no start line/);
  assertOne(blockProblems(hostLog(), []), /no take/);
});

test('uiThreadProblems: at least one presentation_call line, every one on the ui thread', () => {
  assert.deepEqual(uiThreadProblems(hostLog()), []);
  assertOne(uiThreadProblems(hostLog().filter((l) => l.event !== 'presentation_call')), /no presentation_call/);
  for (const thread of ['audio', 'ipc', undefined]) {
    assertOne(uiThreadProblems([...hostLog(), { event: 'presentation_call', fields: { operation: 'getState' }, thread }]),
      /1 presentation_call/);
  }
});

test('audioThreadProblems: one handler_call_on_audio_thread line fails, and so does an empty log', () => {
  assert.deepEqual(audioThreadProblems(hostLog()), []);
  assertOne(audioThreadProblems([...hostLog(), { event: 'handler_call_on_audio_thread', fields: {}, thread: 'audio' }]), /1 handler/);
  assertOne(audioThreadProblems([]), /empty/);
});

// ---- sc019, sc026 -----------------------------------------------------------------------------------------------------

test('restoredProblems: both states present and equal in every log', () => {
  const log = (capturedState, restoredState) => ({ segmentId: 's', presentation: { capturedState, restoredState } });
  assert.deepEqual(restoredProblems([log(view(['a'], { p: true, q: false }), view(['a'], { q: false, p: true }))]), []);
  assertOne(restoredProblems([log(view(['a']), view(['b']))]), /differ/);
  assertOne(restoredProblems([log(view(['a'], { p: true }), view(['a'], { p: false }))]), /differ/);
  assertOne(restoredProblems([log(view(['a']), undefined)]), /restoredState/);
  assertOne(restoredProblems([log(undefined, view(['a']))]), /capturedState/);
  assertOne(restoredProblems([{ segmentId: 's' }]), /capturedState and restoredState/);
  assertOne(restoredProblems([]), /no execution log/);
});

const PANEL = 'controls.tone_panel';
const panelDemo = (...actions) => ({ segments: [{ id: 'tour', actions: actions.map((action) => ({ type: 'presentation', action, elementId: PANEL })) }] });
const panelLog = (...values) => makeLog(values.map((expanded, i) => logged(i, 'must_complete', {
  presentation: { elementId: PANEL, checkedState: expanded === undefined ? {} : { [PANEL]: { expanded } } },
})));

test('expandedProblems: true after expand and false after collapse', () => {
  assert.deepEqual(expandedProblems(panelDemo('expand', 'collapse'), [panelLog(true, false)]), []);
  assertOne(expandedProblems(panelDemo('expand', 'collapse'), [panelLog(false, false)]), /expand.*false/);
  assertOne(expandedProblems(panelDemo('expand', 'collapse'), [panelLog(true, true)]), /collapse.*true/);
  assertOne(expandedProblems(panelDemo('expand', 'collapse'), [panelLog(true, undefined)]), /collapse.*undefined/);
  assertOne(expandedProblems(panelDemo('expand'), [panelLog(true)]), /no collapse/);
});

test('scrollProblems: the vertical fraction left its start value 0', () => {
  const demo = { segments: [{ id: 'tour', actions: [{ type: 'presentation', action: 'scroll_to', elementId: 'about.notes_region' }] }] };
  const log = (scrollFraction) => makeLog([logged(0, 'must_complete', {
    presentation: { elementId: 'about.notes_region', checkedState: { 'about.scroll_area': { scrollFraction } } },
  })]);
  assert.deepEqual(scrollProblems(demo, [log({ vertical: 0.7, horizontal: 0 })]), []);
  assertOne(scrollProblems(demo, [log({ vertical: 0, horizontal: 0.4 })]), /scroll_to.*0/);
  assertOne(scrollProblems(demo, [log(undefined)]), /scroll_to/);
  assertOne(scrollProblems(DEMO, [makeLog()]), /no scroll_to/);
});

// ---- sc028: the abort -------------------------------------------------------------------------------------------------

test('abortSignalPath: the first fixed-time action after the open', () => {
  assert.equal(abortSignalPath(DEMO), at(2));
  const swap = (...actions) => ({ segments: [{ id: 's', actions }] });
  const [open, close] = ['open', 'close'].map((action) => ({ type: 'presentation', action, elementId: 'e' }));
  const note = { type: 'midi', action: 'play_note' };
  assert.equal(abortSignalPath(swap(note, open, { type: 'wait' }, { type: 'capture_marker' }, note, close)), at(4));
  assert.equal(abortSignalPath(swap(note, open, close, note)), null); // the signal lies before the close
  assert.equal(abortSignalPath(swap(note)), null);
});

const notRun = { status: 'not_run', live: undefined };
const aborted = (open = {}, close = notRun) =>
  makeLog(goodActions().map((a) => ({ ...a, ...(a.path === at(1) ? open : a.path === at(5) ? close : {}) })));

test('popupOpenProblems: the popup was confirmed open and no close was issued', () => {
  assert.deepEqual(popupOpenProblems(DEMO, [aborted()]), []);
});

test('popupOpenProblems: an abort before the popup was confirmed fails', () => {
  assertOne(popupOpenProblems(DEMO, [aborted({ status: 'not_run', live: { issueSample: 1 } })]), /open.*not_run/);
  assertOne(popupOpenProblems(DEMO, [aborted({ live: { presentation: { checkedState: {} } } })]), /checkedState\.open undefined/);
  assertOne(popupOpenProblems(DEMO, [aborted({}, { status: 'failed', live: { issueSample: 9 } })]), /close.*issued/);
  assertOne(popupOpenProblems(DEMO, []), /no execution log/);
});

test('resetProblems: presentationReset must be ok', () => {
  assert.deepEqual(resetProblems([makeLog()]), []);
  for (const presentationReset of ['not_applicable', { result: 'failed', at: null }, { result: 'skipped', at: null }]) {
    assertOne(resetProblems([makeLog([], { cleanup: { presentationReset } })]), /presentationReset/);
  }
  assertOne(resetProblems([]), /no execution log/);
});

const rpc = (id, method, result) => [
  { dir: 'in', line: JSON.stringify({ id, method, params: {} }) },
  { dir: 'out', line: JSON.stringify({ id, result }) },
];
const HELD = { channel: 0, note: 36 };

test('noteProblems: the panic released the held note and the stop after it released none', () => {
  const good = [...rpc(1, 'transport.panic', { released: [] }), ...rpc(2, 'transport.panic', { released: [HELD] }),
    ...rpc(3, 'process.stop', { releasedNotes: [] })];
  assert.deepEqual(noteProblems(good, [36]), []);
  assertOne(noteProblems(good, [40]), /none of the file's notes/);
  assertOne(noteProblems([...rpc(1, 'transport.panic', { released: [HELD] }), ...rpc(2, 'process.stop', { releasedNotes: [HELD] })], [36]),
    /releasedNotes.*36/);
  assertOne(noteProblems([...rpc(1, 'transport.panic', { released: [] }), ...rpc(2, 'process.stop', { releasedNotes: [] })], [36]),
    /no transport\.panic released/);
  assertOne(noteProblems(rpc(1, 'transport.panic', { released: [HELD] }), [36]), /no process\.stop/);
  assertOne(noteProblems([...rpc(1, 'transport.panic', { released: [HELD] }), ...rpc(2, 'process.stop', undefined)], [36]), /releasedNotes/);
});

// ---- sc027: the bundle without the API --------------------------------------------------------------------------------

test('reportProblems: supported false and nothing else', () => {
  const out = (answer) => ({ schemaVersion: 1, operation: 'get_presentation_capabilities', before: [], answer });
  assert.deepEqual(reportProblems(0, out({ supported: false, reason: 'no_interface' })), []);
  assertOne(reportProblems(1, out({ supported: false, reason: 'no_interface' })), /exit 1/);
  assertOne(reportProblems(0, out({ supported: true, capabilities: {} })), /supported/);
  assertOne(reportProblems(0, out({ supported: false, reason: 'no_interface', highlightStyles: ['demo_focus'] })), /highlightStyles/);
  assertOne(reportProblems(0, null), /no JSON/);
});

const STEPS = ['open_editor', 'discover_schema', 'query_state', 'clear_highlights', 'close_popups', 'select_page', 'set_panels', 'verify'];
const steps = (changed = {}) => STEPS.map((name, i) => ({ name, result: changed[name] ?? (i === 0 ? 'ok' : 'not_supported'), at: null }));

test('initialStepsProblems: step 1 ok, steps 2 to 8 not_supported', () => {
  const log = (list) => ({ segmentId: 's', presentation: { steps: list } });
  assert.deepEqual(initialStepsProblems([log(steps())]), []);
  assertOne(initialStepsProblems([log(steps({ verify: 'ok' }))]), /verify is ok/);
  assertOne(initialStepsProblems([log(steps({ open_editor: 'failed' }))]), /open_editor is failed/);
  assertOne(initialStepsProblems([log(steps().slice(0, 5))]), /5 steps/);
  assertOne(initialStepsProblems([]), /no execution log/);
});

test('refusedProblems: exit 1, named rule, no take started', () => {
  const run = (code, types, text) => ({ label: 'off-refused', exit: { code }, events: types.map((type) => ({ type })), output: text });
  assert.deepEqual(refusedProblems(run(1, [], 'error presentation_unavailable /segments/0')), []);
  assertOne(refusedProblems(run(0, [], 'presentation_unavailable')), /exit 0/);
  assertOne(refusedProblems(run(1, ['run_started', 'take_started'], 'presentation_unavailable')), /1 take_started/);
  assertOne(refusedProblems(run(1, [], 'another reason')), /presentation_unavailable/);
});

// ---- sc013, the seeds -------------------------------------------------------------------------------------------------

test('elementProblems: the catalog lists every element of the schema with its actions', () => {
  const schema = [{ id: 'a', type: 'tab', label: 'A', actions: ['select', 'highlight'] }, { id: 'b', type: 'popup', label: 'B', actions: ['open'] }];
  const catalog = [{ id: 'b', type: 'popup', name: 'B', actions: ['open'] }, { id: 'a', type: 'tab', name: 'A', actions: ['highlight', 'select'] }];
  assert.deepEqual(elementProblems(catalog, schema, 2), []);
  assertOne(elementProblems(catalog, schema, 275), /2 elements, required are 275/);
  assertOne(elementProblems([{ ...catalog[0], actions: ['open', 'close'] }, catalog[1]], schema, 2), /b: differs/);
  assertOne(elementProblems([{ ...catalog[0], id: 'c' }, catalog[1]], schema, 2), /b: not in the catalog/);
  assertOne(elementProblems(undefined, schema, 2), /no elements/);
});

test('seedProblems: every session was seeded and no seed changed', () => {
  const row = (sha256Before, sha256After) => ({ session: 's', seeds: [{ relativePath: 'u.json', sha256Before, sha256After }] });
  assert.deepEqual(seedProblems([row('a', 'a')]), []);
  assertOne(seedProblems([row('a', 'b')]), /u\.json changed/);
  assertOne(seedProblems([row(null, null)]), /u\.json.*no hash/);
  assertOne(seedProblems([{ session: 's', seeds: [] }]), /not seeded/);
  assertOne(seedProblems([{ session: 's', seeds: null }]), /not seeded/);
  assertOne(seedProblems([]), /no session/);
});

// ---- the frames and judgement.md --------------------------------------------------------------------------------------

const FRAMES = [
  { run: 'fixture', path: at(4), segmentId: 'tour', marker: 'gain_lit', frame: 'frames/a.png', sha256: 'a'.repeat(64) },
  { run: 'fixture', path: at(9), segmentId: 'tour', marker: 'panel_open', frame: 'frames/b.png', sha256: 'b'.repeat(64) },
];
const answered = (answer = 'yes') => judgementMarkdown(FRAMES).replaceAll('| yes / no |', `| ${answer} |`);

test('markersOf: the capture markers of a demo file by path', () => {
  assert.deepEqual(markersOf(DEMO), [{ path: at(4), segmentId: 'tour', marker: 'gain_lit' }]);
});

test('framesProblems: a yes for every marker passes', () => {
  assert.deepEqual(framesProblems(FRAMES, parseJudgement(answered())), []);
});

test('framesProblems: a missing line, a no, an unanswered line and another frame fail', () => {
  const missing = answered().split('\n').filter((l) => !l.includes('panel_open')).join('\n');
  assertOne(framesProblems(FRAMES, parseJudgement(missing)), /panel_open.*no line/);
  assertOne(framesProblems(FRAMES, parseJudgement(answered().replace(/\| yes \|/, '| no |'))), /gain_lit.*"no"/);
  assert.equal(framesProblems(FRAMES, parseJudgement(judgementMarkdown(FRAMES))).length, 2);
  assertOne(framesProblems(FRAMES, parseJudgement(answered().replace('b'.repeat(64), 'c'.repeat(64)))), /panel_open.*SHA-256/);
  assertOne(framesProblems(FRAMES, parseJudgement(`${answered()}\n${answered().split('\n').find((l) => l.includes('gain_lit'))}`)), /gain_lit.*2 lines/);
  assertOne(framesProblems([{ ...FRAMES[0], frame: null, sha256: null }, FRAMES[1]], parseJudgement(answered())), /gain_lit.*no frame/);
  assertOne(framesProblems([], []), /no marker/);
});

// ---- the verdict ------------------------------------------------------------------------------------------------------

const allPassed = () => CHECK_IDS.map((id) => ({ id, pass: true }));

test('CHECK_IDS holds every named check of the plan\'s table once', () => {
  const named = ['sc025.exit', 'sc025.actions', 'sc025.mustComplete', 'sc025.concurrent', 'sc025.blocks', 'sc025.uiThread',
    'sc025.noAudioThreadCall', 'sc025.null', 'sc025.frames', 'sc026.exit', 'sc026.actions', 'sc026.mustComplete',
    'sc026.concurrent', 'sc026.null', 'sc026.frames', 'sc026.expanded', 'sc026.scroll', 'sc019.restored', 'sc027.bundle',
    'sc027.report', 'sc027.catalog', 'sc027.plainRun', 'sc027.refused', 'sc028.popupOpen', 'sc028.exit', 'sc028.reset',
    'sc028.notes', 'noHostLeft'];
  assert.deepEqual(named.filter((id) => !CHECK_IDS.includes(id)), []);
  assert.equal(new Set(CHECK_IDS).size, CHECK_IDS.length);
});

test('verdictOf: passed only with every check made and passed', () => {
  assert.deepEqual(verdictOf(allPassed()), { verdict: 'passed', passed: true, failed: [], pending: [] });
});

test('verdictOf: a check that could not be made is a failed one', () => {
  const v = verdictOf(allPassed().filter((c) => c.id !== 'sc025.null'));
  assert.equal(v.verdict, 'failed');
  assert.deepEqual(v.failed, ['sc025.null']);
});

test('laneChecks: with nothing left by the steps every check fails, but for the precondition', () => {
  const demos = Object.fromEntries(Object.keys(PROJECTS).map((name) => [name, DEMO]));
  const checks = Object.entries(laneChecks({ demos, app: {} }, { cli: {}, runs: {}, seedRows: [] })).map(([id, find]) => makeCheck(id, find));
  assert.deepEqual(checks.filter((c) => c.pass).map((c) => c.id), ['sc027.bundle']);
  const frames = ['sc025.frames', 'sc026.frames'];
  assert.deepEqual([...checks.map((c) => c.id), ...frames].sort(), [...CHECK_IDS].sort());
});

test('verdictOf: open frames are pending-judgement and never passed; another failure wins', () => {
  const open = allPassed().map((c) => (c.id.endsWith('.frames') ? { ...c, pass: false, pending: true } : c));
  assert.deepEqual(verdictOf(open), { verdict: 'pending-judgement', passed: false, failed: [], pending: ['sc025.frames', 'sc026.frames'] });
  const red = open.map((c) => (c.id === 'sc028.notes' ? { ...c, pass: false } : c));
  assert.equal(verdictOf(red).verdict, 'failed');
  assert.deepEqual(verdictOf(red).failed, ['sc028.notes']);
});

// ---- the projects and the command line --------------------------------------------------------------------------------

test('PROJECTS: seven demo files under evidence/projects, media outside the repo', () => {
  assert.deepEqual(Object.keys(PROJECTS), ['profundum', 'profundum-plain', 'fixture', 'fixture-plain', 'abort', 'off', 'off-refused']);
  for (const [name, p] of Object.entries(PROJECTS)) {
    assert.equal(p.dir, `specs/krate-demo-phase12/evidence/projects/${name}`);
  }
  assert.ok(WORK.startsWith('F:/tmp/krate-demo-phase12/'));
});

// A lane B12 record for HEAD whose five binaries are one small file with the given hash.
function b12(t, changed) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-c12-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const file = path.join(dir, 'binary');
  fs.writeFileSync(file, 'x');
  const binaries = Object.fromEntries(LANE_B12_BINARIES.map((k) => [k, { path: file, sha256: 'f'.repeat(64) }]));
  return { head: HEAD, passed: true, binaries, ...changed };
}

async function refusal(requireB12) {
  const said = [];
  const code = await main([], { requireB12, say: (text) => said.push(text) });
  return { code, said };
}

test('main: without a B12 record of HEAD, or with other binaries, exit 2 and nothing else said', async (t) => {
  const cases = [
    [() => { throw new Error('ENOENT'); }, /run lane B12 first/],
    [() => b12(t, { head: '2'.repeat(40) }), /run lane B12 first/],
    [() => b12(t, { passed: false }), /did not pass/],
    [() => b12(t), /recorded SHA-256/],
  ];
  for (const [readJson, pattern] of cases) {
    const { code, said } = await refusal(() => requireLaneB12ForHead(readJson, HEAD));
    assert.equal(code, 2);
    assert.equal(said.length, 1);
    assert.match(said[0], /^lane-c12: refused: /);
    assert.match(said[0], pattern);
  }
});

test('an unexpected argument is a usage error: exit 2, stdout empty', () => {
  const script = fileURLToPath(new URL('lane-c12.mjs', import.meta.url));
  for (const args of [['now'], ['--judge', 'now']]) {
    const r = spawnSync(process.execPath, [script, ...args], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
    assert.equal(r.status, 2);
    assert.match(r.stderr, /usage: node specs\/krate-demo-phase12\/evidence\/lane-c12\.mjs/);
    assert.equal(r.stdout, '');
  }
});
