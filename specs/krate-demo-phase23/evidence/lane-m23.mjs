// lane-m23.mjs -- lane M23 of Krate Demo Phase 23: the first real measuring of where elements are (specs/krate-demo-phase23
// tasks.md T052; plan 10 row M23 and 3.6; spec SC-037). Run by the main loop only, on the user's unlocked desktop, in the
// same session as lane S23; never by an agent, never in a gate. Builds nothing, installs nothing, asks nothing, opens no
// socket and generates no input.
//
// CLI: node specs/krate-demo-phase23/evidence/lane-m23.mjs        (no arguments)
//
// What the user does first: unlocks the desktop, turns notifications off, leaves mouse and keyboard alone until the last line.
//
// Preconditions (exit 2 naming the cause, before anything is started or written): lane B23's first record passed, and host and
// plugins still have its SHA-256; the fixture bundle and profundum_tests.exe are built; Windows with an unlocked desktop;
// FFmpeg found by the application's own rule; no other host process and no build or test running.
//
// Steps; the first that fails ends the lane:
// 1. measure-fixture.test.ts with the fixture plugin and its window.
// 2. Profundum_ReferenceRects, behind the test profile, writes the rectangles from the live views.
// 3. pickElements() chooses the elements and the four layout actions from the plugin's schema and those rectangles.
// 4. At 100 % and at 150 %: a project of its own, the generated version 1 file through `krate-demo validate`, and one run of
//    the production engine. Only its seam `neededAreas` is given: the file has no shot (plan PD19).
// 5. What the takes left, against SC-037.
//
// Record: records/lane-m23/result.json with the measured and the expected rectangles. The console names no place. Projects,
// recordings and logs stay in F:/tmp/krate-demo-phase23/lane-m23/ until the next run.
//
// Exit codes: 0 passed; 1 a check failed; 2 usage or a failed precondition. A failed M23 ends the phase here.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { abs, APP_DIR, errText, hostProcesses } from '../../krate-demo-phase16/evidence/lane-common.mjs';
import {
  BINARIES, busyMachine, checkList, headCommit, loadApp, readVersioned, RECORDS_DIR, redactor, requireSameBinaries,
  runApp, runChild, SCRATCH_DIR, seedProject, TREE, writeJson,
} from './lane-common.mjs';

const app = await loadApp({
  'src/assembly/schemas.ts': ['elementAreasProblem'],
  'src/capture/ffmpeg-recorder.ts': ['locateTools'],
  'src/capture/seams.ts': ['productionSeams'],
  'src/capture/win32-query.ts': ['notificationState'],
  'src/engine/execution-log.ts': ['readExecutionLog'],
  'src/engine/index.ts': ['createExecutionEngine'],
  'src/metadata/snapshot.ts': ['parseSnapshot'],
  'src/validator/presentation-state.ts': ['applyToView', 'defaultView', 'indexSchema', 'visibleIn'],
});

const LANE = 'lane-m23';
const SCRIPT = 'specs/krate-demo-phase23/evidence/lane-m23.mjs';
const BUNDLE = `${TREE}/VST3/Release/Profundum.vst3`; // by explicit path, never a system folder
const FIXTURE = `${TREE}/VST3/Release/KrateDemoFixture.vst3`;
const TESTS = `${TREE}/bin/Release/profundum_tests.exe`;
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const PROFILE = 'specs/krate-demo-phase17/evidence/test-profile.mjs';

const ZOOMS = [100, 150]; // percent
// The bars of SC-037.
const MIN_ELEMENTS = 5;
const MAX_FIXED_MS = 1000;
const MAX_AREA_MS = 500;
const SIDE_TOLERANCE_PX = { 100: 0, 150: 1 };

const LAYOUT_ACTIONS = 4;
const SMALL_UNITS = 40;
const MIN_SIDE_PX = 8; // FR-027: a smaller area is refused
const STEP_MS = 700; // between two layout actions; the validator asks for 300 after each

// Hang guards, never timing bars.
const FIXTURE_GUARD_MS = 10 * 60_000;
const REFERENCE_GUARD_MS = 5 * 60_000;

const SEGMENT = 'measured';

const PLANNED = {
  fixture: 'measure-fixture.test.ts passed with the fixture plugin and its window',
  references: 'Profundum_ReferenceRects wrote the reference rectangles',
  elements: `the rule finds ${MIN_ELEMENTS} elements and ${LAYOUT_ACTIONS} layout actions before the last`,
  ...Object.fromEntries(ZOOMS.flatMap((zoom) => [
    [`${zoom}.take`, `at ${zoom} % the take completed at the first attempt`],
    [`${zoom}.places`, `at ${zoom} % every element is where its reference rectangle says`],
    [`${zoom}.times`, `at ${zoom} % the fixed part took at most ${MAX_FIXED_MS} ms and each element at most ${MAX_AREA_MS} ms`],
  ])),
  cleanup: 'no host process is left',
};

// ---- the elements -----------------------------------------------------------------------------------------------------

/**
 * What Profundum_ReferenceRects wrote: { editor: { width, height }, rects: Map of element ID to { x, y, width, height } },
 * in design units.
 */
export function readReferences(file) {
  const { editor, elements } = readVersioned(file, { what: 'reference rectangles' });
  const rects = new Map(elements.map(({ id, x, y, width, height }) => [id, { x, y, width, height }]));
  if (![editor.width, editor.height, ...[...rects.values()].flatMap(Object.values)].every(Number.isFinite)) {
    throw new Error(`${file}: a size or a rectangle is no number`);
  }
  return { editor: { width: editor.width, height: editor.height }, rects };
}

/** The index in the file's actions of the layout action `step` (1 to 4); null for 0, the entry state. See demoFile(). */
const actionIndexOf = (step) => (step === 0 ? null : 2 * step - 1);

// Four tabs to select, one after another: each shows and is not selected yet. Of several, the one that has been selected for
// the longest time or never; then the deeper one, which hides less of what was there. Gives them with the views from the
// entry state on.
function layoutActions(index) {
  const tabs = [...index.byId.values()].filter((e) => e.type === 'tab' && e.actions.includes('select')).map((e) => e.id);
  const views = [app.defaultView(index)];
  const last = new Map(tabs.map((id) => [id, index.defaultTabs.has(id) ? 0 : -1]));
  const selected = [];
  while (selected.length < LAYOUT_ACTIONS) {
    const view = views.at(-1);
    const [next] = tabs.filter((id) => !view.selected.has(id) && app.visibleIn(index, view, id).ok)
      .sort((a, b) => last.get(a) - last.get(b) || index.ancestors(b).length - index.ancestors(a).length);
    if (next === undefined) throw new Error(`the schema offers ${selected.length} layout actions, required are ${LAYOUT_ACTIONS}`);
    selected.push(next);
    last.set(next, selected.length);
    views.push(app.applyToView(index, view, { kind: 'select', tab: next }));
  }
  return { selected, views };
}

/**
 * The elements to measure and the tabs whose selection are the layout actions, by rule from a snapshot and
 * readReferences()'s rectangles: { tabs, picks: [{ role, elementId, afterAction, rect }] } in the order of their moments.
 * An element counts when it can be highlighted, is no tab, popup or tooltip, and all its edges lie on whole units inside the
 * editor. Throws naming the first role that no element fills.
 */
export function pickElements(snapshot, { editor, rects }) {
  if (snapshot.presentation === undefined) throw new Error('the snapshot has no presentation schema');
  const index = app.indexSchema(snapshot.presentation.schema, snapshot.authoring.coveredElements);
  const { selected: tabs, views } = layoutActions(index);
  const shows = (step, id) => app.visibleIn(index, views[step], id).ok;

  const usable = [...index.byId.values()]
    .filter((e) => e.actions.includes('highlight') && !['tab', 'popup', 'tooltip'].includes(e.type) && rects.has(e.id))
    .map((e) => ({ id: e.id, type: e.type, rect: rects.get(e.id) }))
    .filter(({ rect: { x, y, width, height } }) => [x, y, width, height].every(Number.isInteger)
      && x >= 0 && y >= 0 && width >= MIN_SIDE_PX && height >= MIN_SIDE_PX && x + width <= editor.width && y + height <= editor.height);
  const picks = [];
  const pick = (role, what, steps, fits) => {
    for (const step of steps) {
      const found = usable.find((e) => !picks.some((p) => p.elementId === e.id) && shows(step, e.id) && fits(e, step));
      if (found === undefined) continue;
      picks.push({ role, elementId: found.id, afterAction: actionIndexOf(step), rect: found.rect });
      return;
    }
    throw new Error(`no ${what} with whole edges`);
  };
  const all = views.map((_, step) => step);
  const between = all.slice(1, -1).reverse();
  const atEdge = ({ rect: { x, y, width, height } }) => x === 0 || y === 0 || x + width === editor.width || y + height === editor.height;
  const small = ({ type, rect }) => type === 'control' && rect.width < SMALL_UNITS && rect.height < SMALL_UNITS;
  pick('edge', 'element at the edge of the editor', all, atEdge);
  pick('small', `control under ${SMALL_UNITS} units`, all, small);
  pick('section', 'section', all, ({ type }) => type === 'section');
  pick('last', `control that shows only after layout action ${LAYOUT_ACTIONS}`, [LAYOUT_ACTIONS],
    ({ id, type }, step) => type === 'control' && !shows(step - 1, id));
  pick('moved to', 'control that shows only after a layout action', between, ({ id, type }) => type === 'control' && !shows(0, id));
  return { tabs, picks: picks.sort((a, b) => (a.afterAction ?? -1) - (b.afterAction ?? -1)) };
}

/** The version 1 file with the four layout actions; actionIndexOf() says where they are. It has no shot. */
export function demoFile(snapshot, tabs) {
  const wait = { type: 'wait', durationMs: STEP_MS };
  const actions = [wait, ...tabs.flatMap((elementId) => [{ type: 'presentation', action: 'select', elementId }, wait])];
  return {
    schemaVersion: 1,
    pluginId: snapshot.plugin.id,
    pluginVersion: snapshot.plugin.version,
    title: 'Lane M23: where elements are',
    targetDurationMs: STEP_MS * (tabs.length + 1),
    segments: [{
      id: SEGMENT,
      title: 'Four layout actions',
      purpose: 'Select one tab after another, so that the engine measures elements in several states of the editor.',
      documentationReferences: [],
      startTimeMs: 0,
      actions,
      narrationSegmentId: `${SEGMENT}_voice`,
    }],
    narration: [{ id: `${SEGMENT}_voice`, demoSegmentId: SEGMENT, text: 'One tab after another.', estimatedDurationMs: 1500 }],
  };
}

// ---- the checks -------------------------------------------------------------------------------------------------------
// Each gives its problems, none when it holds. They name elements and sides, never a number of a place (FR-033).

/** Of the engine's result: the one take completed, and no attempt before it failed. */
export function takeProblems(result) {
  if (result.kind !== 'ran') return [`the run ended as ${result.kind}${result.message === undefined ? '' : `: ${result.message}`}`];
  const { exitCode, record } = result;
  const why = ({ category, reason }) => [category, reason].filter((word) => word !== null).join(': ');
  const attempts = record.segments.flatMap((s) => s.attempts).filter((a) => a.outcome !== 'completed');
  const problems = [
    ...(exitCode === 0 && record.state === 'completed' ? [] : [`exit ${exitCode}, ${record.state} (${why(record)})`]),
    ...attempts.map((a) => `attempt ${a.attempt} ${a.outcome} (${why(a)})`),
  ];
  return problems.length === 0 ? [] : [...problems, ...record.findings.map((f) => f.message)];
}

const sides = ({ x, y, width, height }) => ({ left: x, top: y, right: x + width, bottom: y + height });
const scaled = ({ x, y, width, height }, factor) => ({ x: x * factor, y: y * factor, width: width * factor, height: height * factor });
const nameOf = ({ elementId, afterAction }) => `${elementId} ${afterAction === null ? 'at the entry' : `after action ${afterAction}`}`;
const same = (a) => (b) => a.elementId === b.elementId && a.afterAction === b.afterAction;

/** Of an element-areas.json: each picked element at its reference rectangle times the zoom, and nothing else. */
export function placeProblems(picks, editor, zoom, { recording, areas }) {
  const factor = zoom / 100;
  const problems = [];
  if (new Set(picks.map((p) => p.elementId)).size < MIN_ELEMENTS) problems.push(`under ${MIN_ELEMENTS} elements were asked for`);
  if (areas.length !== picks.length) problems.push(`${areas.length} areas for ${picks.length} elements`);
  if (recording.width !== editor.width * factor || recording.height !== editor.height * factor) {
    problems.push(`the recording is not the editor at ${zoom} %`);
  }
  for (const pick of picks) {
    const area = areas.find(same(pick));
    if (area === undefined) {
      problems.push(`${nameOf(pick)}: no area`);
      continue;
    }
    const measured = sides(area);
    const off = Object.entries(sides(scaled(pick.rect, factor)))
      .filter(([side, at]) => Math.abs(measured[side] - at) > SIDE_TOLERANCE_PX[zoom]).map(([side]) => side);
    if (off.length > 0) problems.push(`${nameOf(pick)}: ${off.join(', ')} not where it must be`);
  }
  return problems;
}

/** Of the execution log's `measuring`: the bars of SC-037, for every picked element. */
export function timeProblems(picks, measuring) {
  if (measuring === undefined) return ['the execution log has no times of the measuring'];
  const { fixedMs, areas } = measuring;
  return [
    ...(fixedMs <= MAX_FIXED_MS ? [] : [`the fixed part took ${fixedMs} ms`]),
    ...picks.filter((pick) => !areas.some(same(pick))).map((pick) => `${nameOf(pick)}: no time`),
    ...areas.filter(({ ms }) => !(ms <= MAX_AREA_MS)).map((area) => `${nameOf(area)}: ${area.ms} ms`),
  ];
}

// ---- the children -----------------------------------------------------------------------------------------------------

/** The arguments of Node, from the application's folder, for measure-fixture.test.ts with its JSON report. */
export const fixtureTestArgs = (report) => ['node_modules/vitest/vitest.mjs', 'run', '--config', 'vitest.host.config.ts',
  'tests/host-real/measure-fixture.test.ts', '--reporter=default', '--reporter=json', `--outputFile.json=${report}`];

/** Runs `work` with this process's temp folder at `dir`: the host accepts a session's profile only there. */
async function withTemp(dir, work) {
  const before = ['TEMP', 'TMP'].map((name) => [name, process.env[name]]);
  fs.mkdirSync(dir, { recursive: true });
  Object.assign(process.env, { TEMP: dir, TMP: dir });
  try {
    return await work();
  } finally {
    for (const [name, value] of before) {
      if (value === undefined) delete process.env[name];
      else process.env[name] = value;
    }
  }
}

/** null, or why nothing can be recorded on this desktop. */
async function recorderProblem() {
  if (process.platform !== 'win32') return 'this lane runs on the Windows desktop only';
  const desktop = await app.notificationState(app.productionSeams.runTool, { ...process.env });
  if (['QUNS_NOT_PRESENT', 'unknown'].includes(desktop)) return `the desktop is not known to be unlocked (${desktop})`;
  const tools = app.locateTools({ ...process.env }, fs.existsSync);
  return 'missing' in tools ? `FFmpeg missing: ${tools.missing}` : null;
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

const SEAMS = {
  repo: abs('.'), scratch: `${SCRATCH_DIR}/${LANE}`, say: console.log, busy: busyMachine, hosts: hostProcesses, head: headCommit,
  recorder: recorderProblem, runApp, runChild, createEngine: app.createExecutionEngine,
};

async function preconditions(argv, { repo, busy, hosts, recorder }) {
  if (argv.length > 0) throw new Error(`unexpected argument "${argv[0]}"; usage: node ${SCRIPT} (no arguments)`);
  const at = (file) => path.resolve(repo, file);
  const file = `${RECORDS_DIR}/lane-b23-first/result.json`;
  if (!fs.existsSync(at(file))) throw new Error(`run lane B23 first (${file} is missing)`);
  const record = readVersioned(at(file), { what: 'lane B23\'s record' });
  if (record.passed !== true) throw new Error(`run lane B23 first (${file} did not pass)`);
  const binaries = requireSameBinaries(record, { repo });
  for (const built of [FIXTURE, TESTS]) if (!fs.existsSync(at(built))) throw new Error(`${built} is missing: build it first`);
  const running = hosts();
  if (running.length > 0) throw new Error(`another host process runs: ${running.join(', ')}`);
  const why = busy();
  if (why) throw new Error(`the machine is busy: ${why}`);
  const problem = await recorder();
  if (problem !== null) throw new Error(problem);
  return binaries;
}

async function lane(binaries, { repo, scratch, say, hosts, head, runApp: run, runChild: child, createEngine }) {
  const at = (file) => path.resolve(repo, file);
  const inScratch = (...parts) => path.resolve(scratch, ...parts);
  const out = at(`${RECORDS_DIR}/${LANE}`);
  for (const dir of [out, path.resolve(scratch)]) fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  const references = inScratch('references');
  fs.mkdirSync(references, { recursive: true });

  const host = at(BINARIES.host);
  const { check, finish } = checkList(LANE, PLANNED, say);
  const record = { schemaVersion: 1, lane: 'm23', script: SCRIPT, head: head(), startedAt: new Date().toISOString(), passed: false,
    binaries, editor: null, layoutActions: [], takes: [] };

  const command = async (label, args) => {
    const log = inScratch('logs', `${label}.log`);
    const end = await run(label, args, { log });
    if (end.exitCode !== 0) {
      throw new Error(`krate-demo ${args[0]} ${end.timedOut ? 'ran into its time limit' : `ended with exit code ${end.exitCode}`} (${log})`);
    }
  };
  const makeProject = async (zoom) => {
    const project = inScratch(`project-${zoom}`);
    await command(`${zoom}-init`, ['init', project, '--module', at(BUNDLE)]);
    seedProject(project, { zoomPercent: zoom });
    await command(`${zoom}-metadata`, ['metadata', project, '--host', host, '--sidecar', at(SIDECAR)]);
    return project;
  };

  const steps = async () => {
    const report = inScratch('fixture.json');
    const fixture = await child('fixture', process.execPath, fixtureTestArgs(report.replaceAll('\\', '/')), {
      cwd: APP_DIR, log: inScratch('logs', 'fixture.log'), guardMs: FIXTURE_GUARD_MS,
      env: { KRATE_DEMO_HOST_EXE: host, KRATE_DEMO_FIXTURE_VST3: at(FIXTURE), KRATE_DEMO_PRESENTATION_EDITOR: '1' },
    });
    const { numPassedTests = 0, numFailedTests = 0 } = fs.existsSync(report) ? JSON.parse(fs.readFileSync(report, 'utf8')) : {};
    if (!check('fixture', fixture.exitCode === 0 && !fixture.timedOut && numPassedTests > 0 && numFailedTests === 0,
      { exitCode: fixture.exitCode, timedOut: fixture.timedOut, numPassedTests, numFailedTests })) return;

    const wrote = await child('references', process.execPath, [abs(PROFILE), at(TESTS), 'Profundum_ReferenceRects'], {
      cwd: abs('.'), log: inScratch('logs', 'references.log'), guardMs: REFERENCE_GUARD_MS,
      env: { KRATE_DEMO_REFERENCE_RECTS_DIR: references },
    });
    const file = path.join(references, 'reference-rects.json');
    if (!check('references', wrote.exitCode === 0 && !wrote.timedOut && fs.existsSync(file),
      { exitCode: wrote.exitCode, timedOut: wrote.timedOut, written: fs.existsSync(file) })) return;
    const reference = readReferences(file);
    record.editor = reference.editor;

    let demo;
    let picks;
    for (const zoom of ZOOMS) {
      const project = await makeProject(zoom);
      if (demo === undefined) {
        const snapshot = app.parseSnapshot(fs.readFileSync(path.join(project, 'metadata', 'plugin-metadata.json')), 'of the new project');
        let tabs;
        try {
          ({ tabs, picks } = pickElements(snapshot, reference));
        } catch (err) {
          check('elements', false, [errText(err)]);
          return;
        }
        check('elements', true);
        record.layoutActions = tabs;
        demo = `${JSON.stringify(demoFile(snapshot, tabs), null, 2)}\n`;
      }
      fs.writeFileSync(path.join(project, 'demo.json'), demo);
      await command(`${zoom}-validate`, ['validate', project]);

      const areas = picks.map(({ elementId, afterAction }) => ({ elementId, afterAction, shotIndexes: [] }));
      const result = await withTemp(inScratch('tmp'), () => createEngine({ neededAreas: () => areas }).run({
        projectDir: project, hostExe: host, mode: 'full', dryRun: false, env: { ...process.env }, commandLine: ['node', SCRIPT],
      }));
      const take = { zoomPercent: zoom, problems: takeProblems(result), warnings: result.record?.warnings ?? [], fixedMs: null, elements: [] };
      record.takes.push(take);
      if (!check(`${zoom}.take`, take.problems.length === 0, take.problems)) return;

      const segment = path.join(project, 'execution', 'segments', SEGMENT);
      const measured = JSON.parse(fs.readFileSync(path.join(segment, 'element-areas.json'), 'utf8'));
      const invalid = app.elementAreasProblem(measured);
      if (invalid !== null) throw new Error(`element-areas.json ${invalid.pointer}: ${invalid.message}`);
      const { measuring } = app.readExecutionLog(fs.readFileSync(path.join(segment, 'execution-log.json'), 'utf8'));
      take.fixedMs = measuring?.fixedMs ?? null;
      take.recording = measured.recording;
      take.elements = picks.map((pick) => {
        const { x, y, width, height } = measured.areas.find(same(pick)) ?? {};
        return { role: pick.role, elementId: pick.elementId, afterAction: pick.afterAction, expected: scaled(pick.rect, zoom / 100),
          measured: x === undefined ? null : { x, y, width, height }, ms: measuring?.areas.find(same(pick))?.ms ?? null };
      });
      const places = placeProblems(picks, reference.editor, zoom, measured);
      const times = timeProblems(picks, measuring);
      const good = check(`${zoom}.places`, places.length === 0, places);
      if (!check(`${zoom}.times`, times.length === 0, times) || !good) return;
    }
  };

  let stopped = null;
  try {
    await steps();
  } catch (err) {
    stopped = errText(err);
    say(`stopped: ${stopped}`);
  }
  try {
    const left = hosts();
    check('cleanup', left.length === 0, left);
  } catch (err) {
    check('cleanup', false, [errText(err)]); // an unreadable list never counts as "none left"
  }

  const { checks, pass, lastLine } = finish(stopped);
  const clean = redactor(os.homedir(), '<home>');
  writeJson(path.join(out, 'result.json'),
    clean({ ...record, passed: pass, stopped, checks, lastLine, finishedAt: new Date().toISOString() }));
  say(`record ${RECORDS_DIR}/${LANE}/result.json`);
  say(lastLine);
  return pass ? 0 : 1;
}

/** Resolves the exit code. The seams are for the tests; a repository-relative path of a lane's file starts at `repo`. */
export async function main(argv, seams = {}) {
  const all = { ...SEAMS, ...seams };
  let binaries;
  try {
    binaries = await preconditions(argv, all);
  } catch (err) {
    all.say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }
  return lane(binaries, all);
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
