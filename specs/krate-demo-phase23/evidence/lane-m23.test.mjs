// Tests for lane-m23.mjs (specs/krate-demo-phase23 tasks.md T052; plan 10 row M23; spec SC-037).
// Run: node --test specs/krate-demo-phase23/evidence/lane-m23.test.mjs
// Starts no host, plugin, recorder, window or FFmpeg: the rules run on planted schemas, rectangles and records, and main() gets
// a planted repository in a temporary folder and seams that leave what the command would have left.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { BINARIES, loadApp, RECORDS_DIR, sha256File, TREE } from './lane-common.mjs';
import { demoFile, fixtureTestArgs, main, pickElements, placeProblems, readReferences, takeProblems, timeProblems } from './lane-m23.mjs';

const { contextOf, validateDemo } = await loadApp({
  'src/cli/validation-inputs.ts': ['contextOf'],
  'src/validator/gate.ts': ['validateDemo'],
});

const REPO = path.resolve(import.meta.dirname, '..', '..', '..');
const APP = path.join(REPO, 'apps', 'krate-demo');
const OUT = `${RECORDS_DIR}/lane-m23`;
const B23 = `${RECORDS_DIR}/lane-b23-first/result.json`;

const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
const readValid = (name) => readJson(path.join(APP, 'contracts/execution/fixtures/valid', name));

function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-m23-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  return dir;
}

function write(root, name, content) {
  const file = path.join(root, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof content === 'string' || Buffer.isBuffer(content) ? content : JSON.stringify(content));
  return file;
}

// ---- the rule that picks ----------------------------------------------------------------------------------------------

const EDITOR = { width: 800, height: 500 };
const rect = (x, y, width, height) => ({ x, y, width, height });

/** An invented plugin: two pages, the second with three tabs. */
function planted() {
  const element = (id, type, parent, extra = {}) => ({
    id, type, label: id, actions: ['highlight', 'clear_highlight'], ...(parent === undefined ? {} : { parent }), ...extra });
  const tab = (id, selected, parent) => element(id, 'tab', parent, { actions: ['select', 'highlight'], default: { selected } });
  const elements = [
    tab('page.play', true), tab('page.edit', false),
    tab('edit.tone', true, 'page.edit'), tab('edit.motion', false, 'page.edit'), tab('edit.setup', false, 'page.edit'),
    element('top.bar', 'section'), element('top.menu', 'popup', 'top.bar'), element('top.hint', 'tooltip', 'top.bar'),
    element('play.keys', 'section', 'page.play'),
    element('play.display', 'region', 'play.keys'), element('play.level', 'control', 'play.keys'),
    element('tone.cutoff', 'control', 'edit.tone'), element('motion.rate', 'control', 'edit.motion'),
    element('setup.about', 'region', 'edit.setup'),
  ];
  const rects = new Map([
    ['page.play', rect(0, 0, 80, 20)], // a tab at the edge is not taken
    ['top.menu', rect(0, 20, 30, 20)], ['top.hint', rect(0, 40, 30, 20)], // nor a popup or a tooltip
    ['top.bar', rect(0, 0, 800, 40)], ['play.keys', rect(10, 50, 700, 300)], ['play.display', rect(20, 60, 300, 100)],
    ['play.level', rect(20, 200, 39, 39)], ['tone.cutoff', rect(100, 100, 60, 24)], ['motion.rate', rect(100, 140, 60, 24)],
    ['setup.about', rect(50, 50, 200, 100)],
  ]);
  return { snapshot: { plugin: { id: 'alpha', version: '1.0.0' }, authoring: {}, presentation: { schema: { elements } } },
    reference: { editor: EDITOR, rects } };
}

test('pickElements: five elements in three states, and four layout actions before the last', () => {
  const { snapshot, reference } = planted();
  const { tabs, picks } = pickElements(snapshot, reference);
  assert.deepEqual(tabs, ['page.edit', 'edit.motion', 'edit.setup', 'edit.tone']);
  const { rects } = reference;
  assert.deepEqual(picks, [
    { role: 'edge', elementId: 'top.bar', afterAction: null, rect: rects.get('top.bar') },
    { role: 'small', elementId: 'play.level', afterAction: null, rect: rects.get('play.level') },
    { role: 'section', elementId: 'play.keys', afterAction: null, rect: rects.get('play.keys') },
    { role: 'moved to', elementId: 'motion.rate', afterAction: 3, rect: rects.get('motion.rate') },
    { role: 'last', elementId: 'tone.cutoff', afterAction: 7, rect: rects.get('tone.cutoff') },
  ]);
  // The index of each moment is that of the layout action in the file, with all four before the last one.
  const { actions } = demoFile(snapshot, tabs).segments[0];
  const at = actions.flatMap((action, i) => (action.type === 'wait' ? [] : [[i, action]]));
  assert.deepEqual(at, tabs.map((elementId, k) => [2 * k + 1, { type: 'presentation', action: 'select', elementId }]));
  assert.equal(at.at(-1)[0], picks.at(-1).afterAction);
});

test('pickElements: an element whose edges are between two units, too small or outside is never taken', () => {
  for (const bad of [rect(20.5, 200, 30, 30), rect(20, 200, 30, 30.25), rect(20, 200, 7, 30), rect(790, 200, 30, 30), rect(-1, 200, 30, 30)]) {
    const { snapshot, reference } = planted();
    reference.rects.set('play.level', bad);
    assert.throws(() => pickElements(snapshot, reference), /no control under 40 units/, JSON.stringify(bad));
  }
});

test('pickElements refuses a schema or rectangles without one of the roles', () => {
  const refused = (change, pattern) => {
    const { snapshot, reference } = planted();
    const { elements } = snapshot.presentation.schema;
    const without = (...ids) => {
      snapshot.presentation.schema.elements = elements.filter((e) => !ids.includes(e.id));
    };
    change({ snapshot, rects: reference.rects, without });
    assert.throws(() => pickElements(snapshot, reference), pattern);
  };
  refused(({ rects }) => rects.set('top.bar', rect(1, 1, 700, 40)), /edge of the editor/);
  refused(({ rects }) => rects.set('play.level', rect(20, 200, 40, 30)), /under 40 units/); // 40 is not under 40
  refused(({ without }) => without('play.keys', 'play.level', 'play.display'), /under 40 units/);
  refused(({ rects }) => rects.delete('play.keys'), /no section/); // the one at the edge does not count twice
  refused(({ without }) => without('motion.rate'), /only after a layout action/);
  refused(({ rects }) => rects.delete('tone.cutoff'), /only after layout action 4/);
  refused(({ without }) => without('page.edit', 'edit.tone', 'edit.motion', 'edit.setup'), /0 layout actions, required are 4/);
  refused(({ snapshot }) => delete snapshot.presentation, /no presentation schema/);
  refused(({ snapshot }) => snapshot.presentation.schema.elements.forEach((e) => { e.actions = e.actions.filter((a) => a !== 'highlight'); }),
    /edge of the editor/);
});

// ---- Profundum's own schema -------------------------------------------------------------------------------------------

const SNAPSHOT_BYTES = fs.readFileSync(path.join(APP, 'tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json'));
const SNAPSHOT = JSON.parse(SNAPSHOT_BYTES);
const PROFUNDUM = { width: 960, height: 600 };

/** A rectangle for every element of Profundum's schema: the header at the edge, controls of 30 units, larger others. */
const PROFUNDUM_RECTS = SNAPSHOT.presentation.schema.elements.filter((e) => e.type !== 'tooltip').map((e, i) => ({
  id: e.id, ...(e.id === 'section.header' ? rect(0, 0, 960, 56) : e.type === 'control' ? rect(100 + i, 101, 30, 30) : rect(9, 65, 301, 201)),
}));
const asReference = (elements) => ({ schemaVersion: 1, editor: PROFUNDUM, elements });

test('Profundum: the rule finds its elements, and the validator accepts the file', () => {
  const rects = new Map(PROFUNDUM_RECTS.map(({ id, ...place }) => [id, place]));
  const { tabs, picks } = pickElements(SNAPSHOT, { editor: PROFUNDUM, rects });
  assert.equal(new Set(tabs).size, 4);
  assert.equal(new Set(picks.map((p) => p.elementId)).size, 5);
  assert.equal(new Set(picks.map((p) => p.afterAction)).size, 3);
  const demo = demoFile(SNAPSHOT, tabs);
  assert.equal(demo.schemaVersion, 1);
  assert.ok(!('shots' in demo));
  const judge = (file) => validateDemo(Buffer.from(JSON.stringify(file)), contextOf(SNAPSHOT, 'a'.repeat(64), undefined));
  const { report, validated } = judge(demo);
  assert.deepEqual(report.findings, []);
  assert.ok(report.valid && validated !== undefined);
  // The validator does look at the tabs.
  assert.equal(judge(demoFile(SNAPSHOT, ['page.unknown', ...tabs.slice(1)])).report.valid, false);
});

test('readReferences: the rectangles by element, and no other version, shape or number', (t) => {
  const dir = tempDir(t);
  const read = (value) => readReferences(write(dir, 'reference-rects.json', value));
  const good = asReference([{ id: 'top.bar', x: 0, y: 0, width: 960, height: 56.5 }]);
  assert.deepEqual(read(good), { editor: PROFUNDUM, rects: new Map([['top.bar', rect(0, 0, 960, 56.5)]]) });
  assert.throws(() => read({ ...good, schemaVersion: 2 }), /schemaVersion 2/);
  assert.throws(() => read({ ...good, elements: [{ id: 'top.bar', x: 0, y: 0, width: 960 }] }), /no number/);
  assert.throws(() => read({ ...good, editor: { width: '960', height: 600 } }), /no number/);
});

// ---- the checks of SC-037 ---------------------------------------------------------------------------------------------

const PICKS = pickElements(planted().snapshot, planted().reference).picks;

/** An element-areas.json with every picked element exactly in its place. */
const areasAt = (zoom, picks = PICKS, editor = EDITOR) => ({
  schemaVersion: 1, segmentId: 'measured',
  recording: { sha256: 'a'.repeat(64), width: (editor.width * zoom) / 100, height: (editor.height * zoom) / 100 },
  areas: picks.map(({ elementId, afterAction, rect: r }) => ({ elementId, afterAction,
    // Whole pixels, as in a recording: 1.5 times an odd unit is rounded.
    ...Object.fromEntries(Object.entries(r).map(([name, value]) => [name, Math.round((value * zoom) / 100)])) })),
});

/** Moves one side of the area by `px`. */
function moveSide(area, side, px) {
  if (side === 'left') Object.assign(area, { x: area.x + px, width: area.width - px });
  if (side === 'top') Object.assign(area, { y: area.y + px, height: area.height - px });
  if (side === 'right') area.width += px;
  if (side === 'bottom') area.height += px;
}

test('placeProblems: exact at 100 %, within 1 px at 150 %, for each side', () => {
  assert.ok(PICKS.some((p) => Object.values(p.rect).some((v) => v % 2 === 1))); // so 150 % has halves
  for (const zoom of [100, 150]) assert.deepEqual(placeProblems(PICKS, EDITOR, zoom, areasAt(zoom)), []);
  const last = PICKS.findIndex((p) => p.role === 'last'); // even numbers only, so its expected edges are whole at 150 %
  for (const side of ['left', 'top', 'right', 'bottom']) {
    for (const [zoom, px, passes] of [[100, 1, false], [100, -1, false], [150, 1, true], [150, -1, true], [150, 2, false], [150, -2, false]]) {
      const document = areasAt(zoom);
      moveSide(document.areas[last], side, px);
      const problems = placeProblems(PICKS, EDITOR, zoom, document);
      assert.deepEqual(problems, passes ? [] : [`tone.cutoff after action 7: ${side} not where it must be`], `${side} ${px} at ${zoom} %`);
    }
  }
});

test('placeProblems refuses four elements, a missing, a foreign or a second area, and another size', () => {
  const refused = (problems, pattern) => assert.match(problems.join('\n'), pattern);
  const four = PICKS.slice(1);
  refused(placeProblems(four, EDITOR, 100, areasAt(100, four)), /under 5 elements/);
  const twice = [...four, { ...four[0], afterAction: 1 }];
  refused(placeProblems(twice, EDITOR, 100, areasAt(100, twice)), /under 5 elements/);
  refused(placeProblems(PICKS, EDITOR, 100, areasAt(100, four)), /4 areas for 5 elements\ntop\.bar at the entry: no area/);
  const document = areasAt(100);
  document.areas.push({ ...document.areas[0], elementId: 'play.display' });
  refused(placeProblems(PICKS, EDITOR, 100, document), /6 areas for 5 elements/);
  const moment = areasAt(100);
  moment.areas.at(-1).afterAction = 1;
  refused(placeProblems(PICKS, EDITOR, 100, moment), /tone\.cutoff after action 7: no area/);
  refused(placeProblems(PICKS, EDITOR, 150, areasAt(100)), /not the editor at 150 %/); // the zoom was not applied
});

const timesOf = (picks = PICKS, fixedMs = 1000, ms = 500) =>
  ({ fixedMs, areas: picks.map(({ elementId, afterAction }) => ({ elementId, afterAction, ms })) });

test('timeProblems: 1000 ms for the fixed part and 500 ms for an area, and a time for each', () => {
  assert.deepEqual(timeProblems(PICKS, timesOf()), []);
  assert.deepEqual(timeProblems(PICKS, timesOf(PICKS, 1001)), ['the fixed part took 1001 ms']);
  const slow = timesOf();
  slow.areas[0].ms = 501;
  assert.deepEqual(timeProblems(PICKS, slow), ['top.bar at the entry: 501 ms']);
  assert.deepEqual(timeProblems(PICKS, timesOf(PICKS.slice(1))), ['top.bar at the entry: no time']);
  assert.equal(timeProblems(PICKS, undefined).length, 1);
});

const completed = () => {
  const record = readValid('run-record/completed.json');
  for (const s of record.segments) s.attempts = [{ ...s.attempts.at(-1), attempt: 1, outcome: 'completed', category: null, reason: null }];
  return { kind: 'ran', exitCode: 0, record: { ...record, state: 'completed', category: null, reason: null, findings: [], warnings: [] } };
};
/** What the engine gives when an area is refused: the contract's own example, which says so in its finding. */
const refusedArea = () => ({ kind: 'ran', exitCode: 4, record: readValid('run-record/element-not-measured.json') });

test('takeProblems: a failed take, a refused area and a first attempt that failed are each refused', () => {
  assert.deepEqual(takeProblems(completed()), []);
  assert.match(takeProblems(refusedArea()).join('\n'), /capture_failed: element_not_measured/);
  const retried = completed();
  const [segment] = retried.record.segments;
  segment.attempts.unshift({ ...segment.attempts[0], outcome: 'failed', category: 'capture_failed', reason: 'element_not_measured' });
  assert.deepEqual(takeProblems(retried), ['attempt 1 failed (capture_failed: element_not_measured)']);
  assert.deepEqual(takeProblems({ kind: 'usage', exitCode: 2, message: 'unknown segment' }), ['the run ended as usage: unknown segment']);
  assert.deepEqual(takeProblems({ kind: 'stage1_failed', exitCode: 1 }), ['the run ended as stage1_failed']);
});

// ---- the lane ---------------------------------------------------------------------------------------------------------

/** A planted repository with lane B23's first record and an earlier record of this lane, and a scratch folder. */
function plant(t, { passed = true } = {}) {
  const root = tempDir(t);
  const repo = path.join(root, 'repo');
  const scratch = path.join(root, 'scratch');
  for (const [key, file] of Object.entries(BINARIES)) write(repo, file, `the bytes of ${key}`);
  write(repo, `${TREE}/VST3/Release/KrateDemoFixture.vst3/moduleinfo.json`, {});
  write(repo, `${TREE}/bin/Release/profundum_tests.exe`, 'tests');
  const binaries = Object.fromEntries(Object.entries(BINARIES)
    .map(([key, file]) => [key, { path: file, sha256: sha256File(path.join(repo, file)) }]));
  write(repo, B23, { schemaVersion: 1, lane: 'b23-first', passed, binaries });
  write(repo, `${OUT}/earlier.txt`, 'earlier');
  write(scratch, 'earlier.txt', 'earlier');
  return { repo, scratch, binaries };
}

/**
 * main() on the planted folders; { code, lines, calls, record }. `take(zoom, planted)` may change what a take leaves
 * ({ result, areas, log }), `report` is the fixture test's, `references` what the reference case writes.
 */
async function lane({ repo, scratch }, { argv = [], take = () => {}, report = { exitCode: 0, numPassedTests: 1, numFailedTests: 0 },
  references = asReference(PROFUNDUM_RECTS), validate = 0, ...seams } = {}) {
  const lines = [];
  const calls = [];
  const end = (label, exitCode = 0) => ({ label, exitCode, timedOut: false, wallMs: 1, stdout: '', stderr: '' });
  const runApp = async (label, args) => {
    calls.push(args[0]);
    if (args[0] === 'init') {
      assert.equal(args[3], path.join(repo, TREE, 'VST3', 'Release', 'Profundum.vst3'));
      fs.mkdirSync(args[1], { recursive: true });
    }
    if (args[0] === 'metadata') {
      assert.ok(fs.existsSync(path.join(args[1], 'run-configuration.json')), 'the first start of the host has the seeds');
      write(args[1], 'metadata/plugin-metadata.json', SNAPSHOT_BYTES);
    }
    return end(label, args[0] === 'validate' ? validate : 0);
  };
  const runChild = async (label, exe, args, { env }) => {
    calls.push(label);
    assert.equal(exe, process.execPath);
    if (label === 'fixture') {
      assert.deepEqual(env, { KRATE_DEMO_HOST_EXE: path.join(repo, BINARIES.host),
        KRATE_DEMO_FIXTURE_VST3: path.join(repo, TREE, 'VST3', 'Release', 'KrateDemoFixture.vst3'), KRATE_DEMO_PRESENTATION_EDITOR: '1' });
      const file = args.at(-1).split('=')[1];
      assert.deepEqual(args, fixtureTestArgs(file));
      fs.writeFileSync(file, JSON.stringify(report));
      return end(label, report.exitCode);
    }
    // Behind the test profile, by its full name.
    assert.match(args[0], /krate-demo-phase17[\\/]evidence[\\/]test-profile\.mjs$/);
    assert.deepEqual(args.slice(1), [path.join(repo, TREE, 'bin', 'Release', 'profundum_tests.exe'), 'Profundum_ReferenceRects']);
    if (references !== null) write(env.KRATE_DEMO_REFERENCE_RECTS_DIR, 'reference-rects.json', references);
    return end(label, references === null ? 1 : 0);
  };
  const createEngine = (deps) => {
    assert.deepEqual(Object.keys(deps), ['neededAreas']); // validate, compile and the schedule stay the production ones
    return { run: async (request) => {
      calls.push('run');
      const project = request.projectDir;
      const { capture } = readJson(path.join(project, 'run-configuration.json'));
      const zoom = (capture.videoSize.width * 100) / PROFUNDUM.width;
      assert.equal(path.basename(project), `project-${zoom}`);
      assert.deepEqual([request.mode, request.dryRun, request.hostExe], ['full', false, path.join(repo, BINARIES.host)]);
      assert.equal(process.env.TEMP, path.join(scratch, 'tmp')); // the host accepts a session's profile only there
      const [segment] = readJson(path.join(project, 'demo.json')).segments;
      const wanted = deps.neededAreas({ id: segment.id });
      assert.ok(wanted.every((area) => area.shotIndexes.length === 0));
      const rects = new Map(PROFUNDUM_RECTS.map(({ id, ...place }) => [id, place]));
      const picks = wanted.map(({ elementId, afterAction }) => ({ elementId, afterAction, rect: rects.get(elementId) }));
      const log = readValid('execution-log/measuring.json');
      log.measuring = timesOf(picks, 700, 330);
      const left = { result: completed(), areas: areasAt(zoom, picks, PROFUNDUM), log };
      take(zoom, left);
      write(project, `execution/segments/${segment.id}/element-areas.json`, left.areas);
      write(project, `execution/segments/${segment.id}/execution-log.json`, left.log);
      return left.result;
    } };
  };
  const temp = process.env.TEMP;
  const code = await main(argv, { repo, scratch, say: (line) => lines.push(line), busy: () => null, hosts: () => [],
    head: () => 'c'.repeat(40), recorder: async () => null, runApp, runChild, createEngine, ...seams });
  assert.equal(process.env.TEMP, temp);
  const file = path.join(repo, OUT, 'result.json');
  return { code, lines, calls, record: fs.existsSync(file) ? readJson(file) : null };
}

const PROJECT = ['init', 'metadata', 'validate', 'run'];

test('the lane: the fixture first, the rectangles, then both zoom steps; the record has measured and expected places', async (t) => {
  const planted_ = plant(t);
  const { code, lines, calls, record } = await lane(planted_);
  assert.equal(code, 0, lines.join('\n'));
  assert.deepEqual(calls, ['fixture', 'references', ...PROJECT, ...PROJECT]);
  assert.match(lines.at(-1), /^lane-m23: PASS (\d+)\/\1 checks$/);
  assert.equal(record.passed, true);
  assert.deepEqual(record.binaries, planted_.binaries);
  assert.equal(record.layoutActions.length, 4);
  assert.deepEqual(record.takes.map((take) => [take.zoomPercent, take.fixedMs, take.elements.length]), [[100, 700, 5], [150, 700, 5]]);
  const header = record.takes.map((take) => take.elements.find((e) => e.role === 'edge'));
  assert.deepEqual(header.map((e) => [e.elementId, e.expected, e.measured, e.ms]), [
    ['section.header', rect(0, 0, 960, 56), rect(0, 0, 960, 56), 330], ['section.header', rect(0, 0, 1440, 84), rect(0, 0, 1440, 84), 330]]);
  // What an earlier run left is gone.
  assert.ok(!fs.existsSync(path.join(planted_.repo, OUT, 'earlier.txt')) && !fs.existsSync(path.join(planted_.scratch, 'earlier.txt')));
});

test('a red fixture test ends the lane', async (t) => {
  for (const report of [{ exitCode: 1, numPassedTests: 0, numFailedTests: 1 }, { exitCode: 0, numPassedTests: 0, numFailedTests: 0 }]) {
    const { code, lines, calls, record } = await lane(plant(t), { report });
    assert.equal(code, 1);
    assert.deepEqual(calls, ['fixture']);
    assert.match(lines.at(-1), /^lane-m23: FAIL fixture/);
    assert.equal(record.passed, false);
  }
});

test('the lane fails for each thing that SC-037 forbids, and its console names no place', async (t) => {
  const unlikely = 7919; // in no other line
  const cases = [
    ['100.places', (zoom, { areas }) => { if (zoom === 100) areas.areas[0].x += unlikely; }],
    ['150.places', (zoom, { areas }) => { if (zoom === 150) areas.areas[4].height += 2; }],
    ['150.places', (zoom, { areas }) => { if (zoom === 150) areas.areas.pop(); }],
    ['100.times', (zoom, { log }) => { log.measuring.areas[2].ms = 501; }],
    ['150.times', (zoom, { log }) => { if (zoom === 150) log.measuring.fixedMs = 1001; }],
    ['100.take', (zoom, left) => { left.result = refusedArea(); }],
    ['150.take', (zoom, left) => { if (zoom === 150) left.result = { ...refusedArea(), exitCode: 1 }; }],
  ];
  for (const [id, take] of cases) {
    const { code, lines, record } = await lane(plant(t), { take });
    assert.equal(code, 1, id);
    assert.ok(lines.at(-1).startsWith(`lane-m23: FAIL ${id}`), `${id}: ${lines.at(-1)}`);
    assert.equal(record.passed, false);
    assert.ok(!lines.join('\n').includes(String(unlikely)), id);
  }
});

test('the lane fails without rectangles, without the elements, for a refused file and for a host that is left', async (t) => {
  const failed = async (options, id, calls) => {
    const end = await lane(plant(t), options);
    assert.equal(end.code, 1, id);
    assert.ok(end.lines.at(-1).startsWith(`lane-m23: FAIL ${id}`), end.lines.at(-1));
    assert.deepEqual(end.calls, calls);
  };
  await failed({ references: null }, 'references', ['fixture', 'references']);
  const halves = PROFUNDUM_RECTS.map((r) => ({ ...r, x: r.x + 0.5 }));
  await failed({ references: asReference(halves) }, 'elements', ['fixture', 'references', 'init', 'metadata']);
  await failed({ validate: 1 }, '100.take', ['fixture', 'references', 'init', 'metadata', 'validate']);
  let asked = 0;
  await failed({ hosts: () => ((asked += 1) === 1 ? [] : ['123@now']) }, 'cleanup', ['fixture', 'references', ...PROJECT, ...PROJECT]);
});

test('exit 2, with nothing started or changed, for each precondition that does not hold', async (t) => {
  const refused = async (pattern, { change = () => {}, planted: options, ...seams } = {}) => {
    const folders = plant(t, options);
    change(folders.repo);
    const { code, lines, calls } = await lane(folders, seams);
    assert.equal(code, 2, String(pattern));
    assert.match(lines.at(-1), pattern);
    assert.deepEqual(calls, []);
    assert.ok(fs.existsSync(path.join(folders.repo, OUT, 'earlier.txt')) && fs.existsSync(path.join(folders.scratch, 'earlier.txt')));
    assert.ok(!fs.existsSync(path.join(folders.repo, OUT, 'result.json')));
  };
  await refused(/usage/, { argv: ['--fast'] });
  await refused(/B23 first.*missing/, { change: (repo) => fs.rmSync(path.join(repo, B23)) });
  await refused(/B23 first.*did not pass/, { planted: { passed: false } });
  for (const file of Object.values(BINARIES)) await refused(/B23 first.*changed/, { change: (repo) => write(repo, file, 'other bytes') });
  await refused(/KrateDemoFixture\.vst3 is missing/,
    { change: (repo) => fs.rmSync(path.join(repo, TREE, 'VST3/Release/KrateDemoFixture.vst3'), { recursive: true }) });
  await refused(/profundum_tests\.exe is missing/, { change: (repo) => fs.rmSync(path.join(repo, TREE, 'bin/Release/profundum_tests.exe')) });
  await refused(/another host process/, { hosts: () => ['123@now'] });
  await refused(/busy: a build/, { busy: () => 'a build' });
  await refused(/not known to be unlocked/, { recorder: async () => 'the desktop is not known to be unlocked (unknown)' });
});
