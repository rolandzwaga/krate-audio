// Tests for lane-w25.mjs (specs/krate-demo-phase25 tasks.md T023; plan 10.2; spec SC-018).
// Run: node --test specs/krate-demo-phase25/evidence/lane-w25.test.mjs
// No host, plugin, recorder or window is started: the records are planted, and the abort is tried on a small node script.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import {
  abortSignalPath, B25_BINARIES, judgeAbort, judgeFiveActions, leftoverProblems, main, newWorkFolder, PROJECTS, recordedRun,
  requireLaneB25, RUN_CONFIGURATION, SCRATCH_DIR, windowCaseProblems, windowCases,
} from './lane-w25.mjs';

const SCRIPT = fileURLToPath(new URL('lane-w25.mjs', import.meta.url));
const REPO_ROOT = path.resolve(import.meta.dirname, '..', '..', '..');
const HEAD = '1'.repeat(40);
const SHA = 'a'.repeat(64);
const at = (i) => `/segments/0/actions/${i}`;

function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-w25-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  return dir;
}

// Exactly one problem, and it matches.
function assertOne(problems, pattern) {
  assert.equal(problems.length, 1, problems.join(' | '));
  assert.match(problems[0], pattern);
}

// The one check of a judgement that is red.
function assertRed(judged, id, pattern) {
  assert.deepEqual(Object.keys(judged).filter((k) => judged[k].length > 0), [id]);
  assertOne(judged[id], pattern);
}

// ---- lane B25's record ------------------------------------------------------------------------------------------------

const b25 = (changed = {}) => ({
  head: HEAD, passed: true, lastLine: 'lane-b25-build: PASS 9/9 checks',
  binaries: Object.fromEntries(Object.entries(B25_BINARIES).map(([key, file]) => [key, { path: file, sha256: SHA }])), ...changed,
});
const b25Seams = (readJson, sha256 = () => SHA) => ({ readJson, head: HEAD, sha256 });
const withoutBinary = (key) => Object.fromEntries(Object.entries(b25().binaries).filter(([k]) => k !== key));

test('requireLaneB25: a passed record of this HEAD with the same three binaries is returned', () => {
  assert.deepEqual(requireLaneB25(b25Seams(() => b25())), b25());
  assert.deepEqual(Object.keys(B25_BINARIES), ['krateDemoHost', 'fixture', 'profundum']);
  for (const file of Object.values(B25_BINARIES)) assert.ok(file.startsWith('build/krate-demo-probes/'), file);
});

async function refusal(seams) {
  const said = [];
  const code = await main([], { say: (text) => said.push(text), ...seams });
  return { code, said };
}

test('main: exit 2 without a passed B25 record for this HEAD and the same binaries, and nothing is started', async () => {
  const cases = [
    [b25Seams(() => { throw new Error('ENOENT'); }), /run lane B25 first.*ENOENT/],
    [b25Seams(() => null), /run lane B25 first/],
    [b25Seams(() => b25({ head: '2'.repeat(40) })), /run lane B25 first.*2{40}.*1{40}/],
    [b25Seams(() => b25({ passed: false, lastLine: 'lane-b25-build: FAIL pacing' })), /did not pass.*FAIL pacing/],
    [b25Seams(() => b25({ passed: undefined })), /did not pass/],
    ...Object.keys(B25_BINARIES).map((key) => [b25Seams(() => b25({ binaries: withoutBinary(key) })), /no SHA-256 of/]),
    [b25Seams(() => b25(), () => 'b'.repeat(64)), /changed since lane B25/],
    [b25Seams(() => b25(), () => { throw new Error('no such file'); }), /no such file/],
  ];
  for (const [seams, pattern] of cases) {
    const { code, said } = await refusal({ requireB25: () => requireLaneB25(seams) });
    assert.equal(code, 2);
    assert.equal(said.length, 1);
    assert.match(said[0], /^lane-w25: refused: /);
    assert.match(said[0], pattern);
  }
});

test('main: exit 2 without a demo file, and for an abort file without its action at 2000 ms', async (t) => {
  const dir = tempDir(t);
  const file = (name, value) => {
    const target = path.join(dir, name);
    fs.writeFileSync(target, JSON.stringify(value));
    return target;
  };
  const requireB25 = () => b25();
  const abort = file('abort.json', ABORT);
  const five = file('five.json', FIVE);
  const missing = path.join(dir, 'missing.json');
  for (const projects of [{ fiveActions: missing, abort }, { fiveActions: five, abort: missing }]) {
    const { code, said } = await refusal({ requireB25, projects });
    assert.equal(code, 2);
    assert.match(said.join('\n'), /^lane-w25: refused: .*missing\.json/);
  }
  const { code, said } = await refusal({ requireB25, projects: { fiveActions: five, abort: five } });
  assert.equal(code, 2);
  assert.match(said.join('\n'), /^lane-w25: refused: .*2000 ms/);
});

test('an argument is a usage error: exit 2, stdout empty', () => {
  const r = spawnSync(process.execPath, [SCRIPT, 'now'], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  assert.equal(r.status, 2);
  assert.match(r.stderr, /usage: node specs\/krate-demo-phase25\/evidence\/lane-w25\.mjs/);
  assert.equal(r.stdout, '');
});

// ---- the two window cases ---------------------------------------------------------------------------------------------

test('windowCases: the two files with an editor window, each with KRATE_DEMO_PRESENTATION_EDITOR=1', () => {
  const env = { KRATE_DEMO_HOST_EXE: 'H.exe', KRATE_DEMO_FIXTURE_VST3: 'F.vst3', KRATE_DEMO_PRESENTATION_EDITOR: '1' };
  const vitest = (file, ...filter) => ['node_modules/vitest/vitest.mjs', 'run', '--config', 'vitest.host.config.ts',
    `tests/host-real/${file}`, ...filter, '--reporter=default', '--reporter=json', `--outputFile.json=W/${file}.json`];
  assert.deepEqual(windowCases({ hostExe: 'H.exe', fixture: 'F.vst3', reportDir: 'W' }), [
    { id: 'window.presentation', args: vitest('presentation-fixture.test.ts'), env, report: 'W/presentation-fixture.test.ts.json' },
    { id: 'window.b13', args: vitest('host-real.test.ts', '-t', 'spec B-13'), env, report: 'W/host-real.test.ts.json' },
  ]);
});

test('windowCaseProblems: green only with exit 0, a case that passed and none that failed', () => {
  const good = { exitCode: 0, timedOut: false, numPassedTests: 1, numFailedTests: 0 };
  assert.deepEqual(windowCaseProblems(good), []);
  for (const changed of [{ exitCode: 1 }, { exitCode: null }, { timedOut: true }, { numPassedTests: 0 }, { numFailedTests: 1 },
    { numPassedTests: undefined }]) {
    assert.equal(windowCaseProblems({ ...good, ...changed }).length, 1, JSON.stringify(changed));
  }
});

// ---- the projects -----------------------------------------------------------------------------------------------------

test('newWorkFolder: a new folder below F:/tmp/krate-demo-phase25/ for each run', (t) => {
  assert.equal(SCRATCH_DIR, 'F:/tmp/krate-demo-phase25');
  const root = path.join(tempDir(t), 'scratch');
  const [a, b] = [newWorkFolder(root), newWorkFolder(root)];
  assert.notEqual(a, b);
  for (const dir of [a, b]) {
    assert.equal(path.dirname(dir), root);
    assert.deepEqual(fs.readdirSync(dir), []);
  }
});

test('the demo files are this phase\'s, the run configuration is that of the Phase 12 Profundum projects', () => {
  assert.deepEqual(PROJECTS, {
    fiveActions: 'specs/krate-demo-phase25/evidence/w25-five-actions.json',
    abort: 'specs/krate-demo-phase25/evidence/w25-abort.json',
  });
  const bytes = (file) => fs.readFileSync(path.join(REPO_ROOT, file), 'utf8');
  assert.equal(bytes(RUN_CONFIGURATION), bytes('specs/krate-demo-phase12/evidence/projects/abort/run-configuration.json'));
  const { process: audio, seeds } = JSON.parse(bytes(RUN_CONFIGURATION));
  assert.deepEqual([audio.sampleRate, audio.blockSize, seeds.length], [48000, 256, 1]);
});

// ---- the abort --------------------------------------------------------------------------------------------------------

const midi = (action, more = {}) => ({ type: 'midi', action, ...more });
const wait = (durationMs) => ({ type: 'wait', durationMs });
const file = (...actions) => ({ segments: [{ id: 'play', actions }] });
const ABORT = file(
  midi('play_note', { note: 36, velocity: 100, durationMs: 1500 }), wait(1000),
  midi('sustain_pedal', { value: 127 }), midi('mod_wheel', { value: 100 }), wait(1000),
  { type: 'set_parameter', parameterId: 'macro.mass', value: 0.7 }, wait(4000),
  midi('sustain_pedal', { value: 0 }), midi('mod_wheel', { value: 0 }), wait(2000),
);
const SIGNAL = at(5);

test('abortSignalPath: the set_parameter at 2000 ms; only a wait advances the time', () => {
  assert.equal(abortSignalPath(ABORT), SIGNAL);
  assert.equal(abortSignalPath(file(wait(1999), { type: 'set_parameter' })), null);
  assert.equal(abortSignalPath(file(wait(2000), midi('mod_wheel', { value: 0 }))), null);
});

// Stands in for `krate-demo run`: writes the run's events, and ends with 5 after an `abort` line, else with 0 after 2 s.
const FAKE_RUN = `
import fs from 'node:fs';
import path from 'node:path';
const dir = path.join(process.argv[2], 'execution', 'runs', 'r1');
fs.mkdirSync(dir, { recursive: true });
const emit = (event) => fs.appendFileSync(path.join(dir, 'run-events.jsonl'), JSON.stringify(event) + '\\n');
let last = null;
const end = (code) => {
  emit({ type: 'run_ended' });
  fs.writeFileSync(path.join(dir, 'aborted-after.json'), JSON.stringify(last));
  process.exitCode = code;
};
const timer = setTimeout(() => end(0), 2000);
process.stdin.on('data', (d) => { if (String(d) === 'abort\\n') { clearTimeout(timer); end(5); } });
for (const event of JSON.parse(process.argv[3])) {
  emit(event);
  last = event;
  await new Promise((r) => setTimeout(r, 200));
}
`;

function fakeRun(t, events, signal) {
  const projectDir = tempDir(t);
  const script = path.join(projectDir, 'fake.mjs');
  fs.writeFileSync(script, FAKE_RUN);
  return recordedRun('fake', { args: [script, projectDir, JSON.stringify(events)], projectDir, log: path.join(projectDir, 'run.log'),
    signal, parseEvent: JSON.parse });
}

test('recordedRun: abort goes out at the action_started of the signal, and at no other event', async (t) => {
  const events = [{ type: 'take_started' }, { type: 'action_started', path: at(2) }, { type: 'action_ended', path: SIGNAL },
    { type: 'action_started', path: SIGNAL }];
  const aborted = await fakeRun(t, events, SIGNAL);
  assert.equal(aborted.exit.code, 5);
  assert.equal(aborted.timedOut, false);
  assert.deepEqual(JSON.parse(fs.readFileSync(path.join(aborted.runDir, 'aborted-after.json'), 'utf8')), events[3]);

  assert.equal((await fakeRun(t, events.slice(0, 3), SIGNAL)).exit.code, 0);
  assert.equal((await fakeRun(t, events, null)).exit.code, 0);
});

test('recordedRun: an event the application refuses ends in an error', async (t) => {
  const projectDir = tempDir(t);
  const script = path.join(projectDir, 'fake.mjs');
  fs.writeFileSync(script, FAKE_RUN);
  await assert.rejects(recordedRun('fake', { args: [script, projectDir, '[{"type":"x"}]'], projectDir,
    log: path.join(projectDir, 'run.log'), signal: null, parseEvent: () => { throw new Error('unknown version'); } }), /unknown version/);
});

// ---- run 1 ------------------------------------------------------------------------------------------------------------

const FIVE = file(
  midi('play_note', { note: 36, velocity: 100, durationMs: 3000 }),
  midi('pitch_bend', { value: 12288 }), midi('mod_wheel', { value: 100 }), midi('sustain_pedal', { value: 127 }),
  midi('aftertouch', { value: 90 }), midi('control_change', { controller: 1, value: 20 }), wait(1000),
);
const entry = (type, more = {}) => ({ type, value: 1, channel: 0, sample: 0, absoluteSample: 0, ...more });
const ENTRIES = [
  { type: 'noteOn', note: 36, velocity: 100, channel: 0, sample: 0, absoluteSample: 0 }, entry('pitchBend'),
  entry('controlChange', { controller: 1 }), entry('controlChange', { controller: 64 }), entry('channelPressure'),
  entry('controlChange', { controller: 1 }),
];
const fiveLog = (change = (a) => a) => ({
  segmentId: 'play',
  actions: FIVE.segments[0].actions.map((a, i) => change({ path: at(i), type: a.type, status: 'ok',
    ...(ENTRIES[i] === undefined ? {} : { midi: [ENTRIES[i]] }) }, i)),
});
const RETURN = { event: 'return_controller', id: 6, value: 0, sample: 96000 };
const START = { event: 'start', fields: { run: 1 } };
const run = (code, state, logs, hostLines, more = {}) =>
  ({ label: 'r', exit: { code }, timedOut: false, record: { state }, logs, hostLines, ...more });
const fiveRun = (logs = [fiveLog()], hostLines = [START], more = {}) => run(0, 'completed', logs, hostLines, more);
const judgeFive = (r) => judgeFiveActions(FIVE, r);

test('run 1: green with every action ok, the five kinds in the log and no return_controller line', () => {
  assert.deepEqual(judgeFive(fiveRun()), { 'run1.completed': [], 'run1.actions': [], 'run1.kinds': [], 'run1.noReturn': [] });
});

test('run 1: red when it did not complete', () => {
  assertRed(judgeFive(fiveRun([fiveLog()], [START], { exit: { code: 1 } })), 'run1.completed', /exit 1/);
  assertRed(judgeFive(fiveRun([fiveLog()], [START], { record: { state: 'failed' } })), 'run1.completed', /failed/);
});

test('run 1: red with a failed action or one that did not run', () => {
  for (const status of ['failed', 'not_run']) {
    const log = fiveLog((a, i) => (i === 2 ? { ...a, status } : a));
    assertRed(judgeFive(fiveRun([log])), 'run1.actions', new RegExp(`actions/2.*${status}`));
  }
});

test('run 1: red with a missing kind, in the log or in the file', () => {
  for (const [i, name] of ['pitch_bend', 'mod_wheel', 'sustain_pedal', 'aftertouch', 'control_change'].entries()) {
    const index = i + 1;
    const none = fiveLog((a, j) => (j === index ? { ...a, midi: [] } : a));
    assertRed(judgeFive(fiveRun([none])), 'run1.kinds', new RegExp(name));
    const other = fiveLog((a, j) => (j === index ? { ...a, midi: [entry('controlChange', { controller: 99 })] } : a));
    assertRed(judgeFive(fiveRun([other])), 'run1.kinds', new RegExp(name));
    const demo = { segments: [{ id: 'play', actions: FIVE.segments[0].actions.filter((_, j) => j !== index) }] };
    assert.match(judgeFiveActions(demo, fiveRun())['run1.kinds'].join('\n'), new RegExp(`no ${name} in the file`));
  }
});

test('run 1: red with one return_controller line, and without a host log', () => {
  assertRed(judgeFive(fiveRun([fiveLog()], [START, RETURN])), 'run1.noReturn', /1 return_controller line/);
  assertRed(judgeFive(fiveRun([fiveLog()], [])), 'run1.noReturn', /host log is empty/);
});

test('run 1: red without an execution log', () => {
  const judged = judgeFive(fiveRun([]));
  assertOne(judged['run1.actions'], /no execution log/);
  assertOne(judged['run1.kinds'], /no execution log/);
});

// ---- run 2 ------------------------------------------------------------------------------------------------------------

const STEPS = ['scheduleCleared', 'notesReleased', 'captureStopped', 'processStopped', 'editorClosed', 'stateReset', 'presentationReset'];
const DETAIL = 'released 0 notes and 2 controllers';
function abortRun({ steps = {}, hostLines = [START, RETURN, { ...RETURN, id: 4 }], ...more } = {}) {
  const cleanup = Object.fromEntries(STEPS.map((name) => [name, { result: 'ok', at: null,
    ...(name === 'notesReleased' ? { detail: `${DETAIL} (12 ms)` } : {}) }]));
  return run(5, 'aborted', [{ segmentId: 'play', actions: [], cleanup: { ...cleanup, ...steps } }], hostLines, more);
}

test('run 2: green when aborted, cleaned up, and with two controllers returned', () => {
  assert.deepEqual(judgeAbort(abortRun()), { 'run2.aborted': [], 'run2.cleanup': [], 'run2.detail': [], 'run2.returns': [] });
});

test('run 2: red when it was not aborted', () => {
  assertRed(judgeAbort(abortRun({ exit: { code: 0 } })), 'run2.aborted', /exit 0, required is 5/);
  assertRed(judgeAbort(abortRun({ record: { state: 'completed' } })), 'run2.aborted', /completed/);
});

test('run 2: red with any cleanup step that is not ok', () => {
  for (const name of STEPS) {
    for (const step of [{ result: 'failed', at: null }, { result: 'skipped', at: null }]) {
      const detail = name === 'notesReleased' ? { detail: DETAIL } : {};
      assertRed(judgeAbort(abortRun({ steps: { [name]: { ...step, ...detail } } })), 'run2.cleanup', new RegExp(name));
    }
  }
  assertRed(judgeAbort(abortRun({ steps: { presentationReset: 'not_applicable' } })), 'run2.cleanup', /presentationReset/);
});

test('run 2: red with another detail', () => {
  for (const detail of ['released 1 notes and 2 controllers (3 ms)', 'released 0 notes and 1 controllers (3 ms)',
    'released 0 notes (3 ms)', 'released 0 notes and 22 controllers', undefined]) {
    assertRed(judgeAbort(abortRun({ steps: { notesReleased: { result: 'ok', at: null, detail } } })), 'run2.detail', /required is/);
  }
});

test('run 2: red with another number than two return_controller lines', () => {
  for (const n of [0, 1, 3]) {
    assertRed(judgeAbort(abortRun({ hostLines: [START, ...Array(n).fill(RETURN)] })), 'run2.returns',
      new RegExp(`${n} return_controller line.*required are 2`));
  }
});

test('run 2: red without an execution log', () => {
  const judged = judgeAbort({ ...abortRun(), logs: [] });
  assertOne(judged['run2.cleanup'], /no execution log/);
  assertOne(judged['run2.detail'], /no execution log/);
});

// ---- the processes ----------------------------------------------------------------------------------------------------

test('a leftover host process is red', async () => {
  assert.deepEqual(await leftoverProblems(() => [], 0), []);
  assertOne(await leftoverProblems(() => ['4711@2026'], 0), /4711@2026/);
  const lists = [['4711@2026'], []];
  assert.deepEqual(await leftoverProblems(() => lists.shift(), 5000), []);
});
