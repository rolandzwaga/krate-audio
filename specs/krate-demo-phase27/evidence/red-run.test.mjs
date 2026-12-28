// Tests for red-run.mjs and defects.json (specs/krate-demo-phase27 tasks.md T087; SC-002).
// Run: node --test specs/krate-demo-phase27/evidence/red-run.test.mjs
// The output of the test programs is planted and the process is a double: no plugin code is started, and every file is
// written below an fs.mkdtemp directory.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { PLUGINS } from './lane-common.mjs';
import { fits, formatDefects, judge, main, parseFinding, sourceProblems } from './red-run.mjs';

const DEFECTS_TEXT = fs.readFileSync(new URL('./defects.json', import.meta.url), 'utf8');
const DEFECTS = JSON.parse(DEFECTS_TEXT);
const HEAD = '0123456789abcdef0123456789abcdef01234567';
const BASE = 'fedcba9876543210fedcba9876543210fedcba98';

// The rules are tested on planted ids: defects.json changes with the red runs (outcomes, corrected needs, new X- ids).
const lanes = ['ArpLaneEditor', 'ArpChordLane'];
const BOTH_OPEN = { kind: 'differs', phase: 'both-open', window: 'first' };
const PLANTED = [
  { id: 'GR-1', plugin: 'gradus', needs: [{ ...BOTH_OPEN, path: lanes }] },
  { id: 'GR-2', plugin: 'gradus', needs: [{ kind: 'differs', order: 'first-closes', phase: 'after-close', window: 'second', path: lanes }] },
  { id: 'GR-3', plugin: 'gradus', needs: [{ kind: 'action_wrong_window', window: 'first', event: 'action lane copy and paste' }] },
  { id: 'X-GR-1', plugin: 'gradus', needs: [{ case: 'Gradus_SourceDimmingAtOpen' }] },
  { id: 'RU-1', plugin: 'ruinae', needs: [{ ...BOTH_OPEN, path: 'StepPatternEditor' },
    { kind: 'differs', order: 'second-closes', phase: 'after-close', window: 'first', path: 'StepPatternEditor' }] },
  { id: 'IN-4', plugin: 'innexus', needs: [], reason: 'a headless editor cannot reach the faulty code' },
];
const PLANTED_TEXT = formatDefects(PLANTED);
const planted = (id) => PLANTED.find((entry) => entry.id === id);

const LANE = '0:CViewContainer/3:ArpLaneEditor';
// One line as EditorWindowsReport::text() writes it; none of these values needs an escape.
function line(finding = {}) {
  const f = { kind: 'differs', order: 'first-closes', phase: 'both-open', window: 'first', event: 'delivery playhead',
    restored: 'no', path: LANE, field: 'describe', expected: 'step 3', found: 'step 0', ...finding };
  return `finding kind=${f.kind} order=${f.order} phase=${f.phase} window=${f.window} event="${f.event}" `
    + `restored=${f.restored} path="${f.path}" field=${f.field} expected="${f.expected}" found="${f.found}"`;
}
const GR1 = line();
const GR2 = line({ phase: 'after-close', window: 'second' });
const GR3 = line({ kind: 'action_wrong_window', order: 'none', phase: 'action', event: 'action lane copy and paste',
  path: '', field: 'effect' });

const passed = { state: 'passed' };
const failed = (name) => ({ state: 'failed', line: `case ${name} failed: x.cpp(12): CHECK( a == b )` });
const judgeLines = (entries, lines, cases = {}) =>
  judge(entries, new Map(Object.entries(cases)), lines.map(parseFinding));

// ---- the lines -------------------------------------------------------------------------------------------------------

test('parseFinding: the line of Shared_EditorWindowsProbe_ReportFormat', () => {
  // The same text as in plugins/shared/tests/test_editor_windows_probe.cpp.
  const text = String.raw`finding kind=differs order=second-closes phase=after-close window=first event="state 2" restored=yes `
    + String.raw`path="0:CViewContainer/12:ArcKnob#410" field=text expected="a \"quoted\" name" `
    + String.raw`found="back\\slash\nsecond line"`;
  assert.deepEqual(parseFinding(text), {
    line: text, kind: 'differs', order: 'second-closes', phase: 'after-close', window: 'first', event: 'state 2',
    restored: 'yes', path: '0:CViewContainer/12:ArcKnob#410', field: 'text', expected: 'a "quoted" name',
    found: 'back\\slash\nsecond line',
  });
  const short = 'finding kind=view_never_moved order=none phase=both-open window=reference event="" restored=no '
    + 'path="0:CView" field=- expected="" found=""';
  assert.equal(parseFinding(short).field, '');
  assert.equal(parseFinding(short).event, '');
});

test('parseFinding: a line that is cut, wrapped or has a word too much is not a finding', () => {
  for (const bad of [GR1.slice(0, -1), GR1.slice(0, 80), `${GR1} more`, `  ${GR1}`, GR1.replace(' restored=no', ''), '']) {
    assert.equal(parseFinding(bad), null);
  }
});

test('fits: every value of the need must be there', () => {
  const [need] = planted('GR-2').needs;
  assert.ok(fits(need, parseFinding(GR2)));
  for (const other of [{ kind: 'view_missing' }, { order: 'second-closes' }, { phase: 'reopened' }, { window: 'first' },
    { path: '0:CViewContainer/3:RingDisplay' }]) {
    assert.ok(!fits(need, parseFinding(line({ phase: 'after-close', window: 'second', ...other }))), JSON.stringify(other));
  }
  assert.throws(() => fits({ windows: 'first' }, parseFinding(GR1)), /windows/);
});

test('fits: a view by its class, by class and tag, or by its whole path', () => {
  const at = (path) => parseFinding(line({ path }));
  const knob = '0:CViewContainer/2:UIViewSwitchContainer[1]/12:ArcKnob#104';
  assert.ok(fits({ path: 'ArcKnob' }, at(knob)));
  assert.ok(fits({ path: 'ArcKnob#104' }, at(knob)));
  assert.ok(fits({ path: ['CTextLabel', knob] }, at(knob)));
  for (const wrong of ['Knob', 'ArcKnob#10', 'CViewContainer', '12:ArcKnob', '2:UIViewSwitchContainer[1]/12:ArcKnob#104']) {
    assert.ok(!fits({ path: wrong }, at(knob)), wrong);
  }
});

test('fits: an event by its whole words, so that one name covers several numbered actions', () => {
  const event = (name) => parseFinding(line({ event: name }));
  assert.ok(fits({ event: 'action expand envelope' }, event('action expand envelope')));
  assert.ok(fits({ event: 'action expand envelope' }, event('action expand envelope filter')));
  assert.ok(!fits({ event: 'param 40' }, event('param 403')));
  assert.ok(!fits({ event: 'action expand envelope filter' }, event('action expand envelope')));
});

// ---- the five rules of plan 3.10, and IN-4 -----------------------------------------------------------------------------

const GRADUS = ['GR-1', 'GR-2', 'GR-3'].map(planted);

test('every id has its line: no problem', () => {
  const { ids, problems } = judgeLines(GRADUS, [GR1, GR2, GR3]);
  assert.deepEqual(problems, []);
  assert.deepEqual(ids.map(({ id, result, lines }) => [id, result, lines]),
    [['GR-1', 'red', [GR1]], ['GR-2', 'red', [GR2]], ['GR-3', 'red', [GR3]]]);
});

test('the findings of GR-1 alone leave GR-2 without its red line', () => {
  const { ids, problems } = judgeLines(GRADUS, [GR1, line({ path: '0:CViewContainer/4:ArpChordLane' }), GR3]);
  assert.equal(problems.length, 1);
  assert.match(problems[0], /^GR-2: no line fits .*"after-close"/);
  assert.equal(ids[1].result, 'not red');
});

test('one of two needed lines is not enough', () => {
  const ru1 = planted('RU-1');
  const both = line({ path: '0:CView/8:StepPatternEditor' });
  const close = line({ path: '0:CView/8:StepPatternEditor', order: 'second-closes', phase: 'after-close' });
  assert.deepEqual(judgeLines([ru1], [both, close]).problems, []);
  assert.match(judgeLines([ru1], [both]).problems.join(), /^RU-1: no line fits .*"second-closes"/);
  assert.match(judgeLines([ru1], [close]).problems.join(), /^RU-1: no line fits .*"both-open"/);
});

test('one line that fits two ids is a problem, although each id has its line', () => {
  const two = [
    { id: 'AA-1', plugin: 'x', needs: [{ kind: 'differs', window: 'first' }] },
    { id: 'AA-2', plugin: 'x', needs: [{ kind: 'differs', path: 'ArpLaneEditor' }] },
  ];
  assert.deepEqual(judgeLines(two, [GR1]).problems, [`one line for AA-1 and AA-2: ${GR1}`]);
  // It stays one when each id has a line of its own too.
  assert.equal(judgeLines(two, [GR1, line({ path: '0:CView' }), GR2]).problems.length, 1);
  const sameCase = ['AA-1', 'X-AA-1'].map((id) => ({ id, plugin: 'x', needs: [{ case: 'A' }] }));
  assert.match(judgeLines(sameCase, [], { A: failed('A') }).problems.join(), /^one line for AA-1 and X-AA-1: case A failed/);
});

test('a needed case that passed, or that did not finish, is a problem', () => {
  const entry = { id: 'IT-4', plugin: 'iterum', needs: [{ case: 'A' }] };
  assert.deepEqual(judgeLines([entry], [], { A: failed('A') }), {
    ids: [{ id: 'IT-4', result: 'red', lines: [failed('A').line] }], problems: [],
  });
  assert.deepEqual(judgeLines([entry], [], { A: passed }).problems, ['IT-4: its case A passed']);
  assert.deepEqual(judgeLines([entry], [], { A: { state: 'did not finish: exit 2' } }).problems,
    ['IT-4: its case A did not finish: exit 2']);
});

test('an X- id: a green case is "not a bug", a red one "red", and one that did not finish is no answer', () => {
  const entry = { id: 'X-IT-1', plugin: 'iterum', needs: [{ case: 'A' }] };
  const answer = (state) => {
    const { ids, problems } = judgeLines([entry], [], { A: state });
    return [ids[0].result, problems];
  };
  assert.deepEqual(answer(passed), ['not a bug', []]);
  assert.deepEqual(answer(failed('A')), ['red', []]);
  assert.deepEqual(answer({ state: 'did not finish: exit 3' }), ['no answer', ['X-IT-1: its case A did not finish: exit 3']]);
});

test('an id without a need is a problem unless its entry has a reason', () => {
  const in4 = planted('IN-4');
  assert.deepEqual(judgeLines([in4], []).problems, []);
  const { reason: _dropped, ...without } = in4;
  assert.deepEqual(judgeLines([without], []).problems, ['IN-4: no need and no reason']);
});

// ---- the source of the plugin -------------------------------------------------------------------------------------------

const diffOf = (...body) => ['diff --git a/plugins/gradus/src/a.h b/plugins/gradus/src/a.h', 'index 1..2 100644',
  '--- a/plugins/gradus/src/a.h', '+++ b/plugins/gradus/src/a.h', ...body, ''].join('\n');

test('sourceProblems: one-line ...ForTest functions are allowed', () => {
  assert.deepEqual(sourceProblems('', []), []);
  assert.deepEqual(sourceProblems(diffOf(
    '@@ -80,0 +81 @@ class Controller {',
    '+    void syncViewsForTest() { syncViewsFromParams(); }',
    '@@ -90,0 +92,3 @@',
    '+    [[nodiscard]] int playheadForTest() const noexcept { return playheadStep_; }  // read only',
    '+    [[nodiscard]] const std::function<void()>& copyForTest() const { return copy_; }\r',
    '+    [[nodiscard]] Curve curveForTest(int i) const { return Curve{i}; }',
  ), []), []);
});

test('sourceProblems: added empty lines and lines with only a comment are allowed', () => {
  assert.deepEqual(sourceProblems(diffOf(
    '@@ -80,0 +81,4 @@ class Controller {',
    '+',
    '+    \r',
    '+    /// Test seam: one tick of the view sync timer (no timer runs in a headless test).\r',
    '+    //',
  ), []), []);
});

test('sourceProblems: every other change is a problem that names the file', () => {
  const file = 'plugins/gradus/src/a.h';
  for (const changed of [
    '+    int x_ = 0;',
    '+    void sync() { syncViewsFromParams(); }',
    '+    void syncForTest() {',
    '+    void syncForTest();',
    '+    void syncForTest() { sync(); } int x_ = 0;',
    '+    int x_ = 0; void syncForTest() { sync(); }',
    '+    if (ready_) { syncForTest(); }',
    '-    int y_ = 0;',
    '-    // a comment that was there',
    '-',
    '+    // takes the next line with it \\',
    '+    /* open',
    '+    int z_ = 0;  // a comment behind code',
    '--- a/not/a/header',
  ]) {
    const problems = sourceProblems(diffOf('@@ -80,0 +81 @@', changed), []);
    assert.equal(problems.length, 1, changed);
    assert.ok(problems[0].includes(file) && problems[0].includes(changed), problems[0]);
  }
  // Two files; the second has no text to look at.
  const binary = `diff --git a/${file} b/plugins/gradus/src/b.bin\nBinary files a/x and b/x differ\n`;
  assert.match(sourceProblems(diffOf('@@ -1,0 +2 @@', '+ void aForTest() { b(); }') + binary, []).join(), /b\.bin/);
  assert.match(sourceProblems('', ['plugins/gradus/src/new.h']).join(), /new\.h/);
});

// ---- the whole run -------------------------------------------------------------------------------------------------------

const PROBE = ['Gradus_EditorWindows', 'Gradus_EditorWindowsShort', 'Gradus_TwoInstances'];
const X_CASE = 'Gradus_SourceDimmingAtOpen';
const OTHER = 'Gradus_NewWindowStartsAnew';
const GREEN = { status: 0, stdout: 'Filters: "x"\r\nAll tests passed (16 assertions in 1 test case)\r\n\r\n' };
const red = (...lines) => ({ status: 42, stdout: [...lines, '-----', 'F:\\repo\\plugins\\gradus\\x_test.cpp(33): FAILED:',
  '  CHECK( alpha == 0.5 )', 'with expansion:', '  1.0 == 0.5', '', 'test cases: 1 | 1 failed', ''].join('\r\n') });

// A run of main() on planted results: `cases` by name; `changed` for the source and the settings.
function plan(t, { cases = {}, listed, diff = '', settings = [], argv = ['--plugin', 'gradus', '--write'] } = {}) {
  const evidence = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-red-run-'));
  t.after(() => fs.rmSync(evidence, { recursive: true, force: true }));
  fs.writeFileSync(path.join(evidence, 'defects.json'), PLANTED_TEXT);
  const results = {
    Gradus_EditorWindows: red(GR1, GR2, GR3, 'checked "0:CView"'), Gradus_EditorWindowsShort: red(GR1),
    Gradus_TwoInstances: GREEN, [X_CASE]: GREEN, [OTHER]: red(), ...cases,
  };
  const started = [];
  const run = (program, args, options) => {
    assert.ok(path.isAbsolute(program));
    assert.equal(path.basename(program), 'gradus_tests.exe');
    assert.equal(options.stdio, 'pipe');
    started.push(args);
    const changed = settings.includes(args[0]) ? ['Gradus'] : [];
    const listing = { status: 0, stdout: `${(listed ?? Object.keys(results)).join('\r\n')}\r\n` };
    const { status, stdout = '', error } = args.includes('--list-tests') ? listing : results[args[0]] ?? { status: 2 };
    return { status, error, signal: null, stdout: Buffer.from(stdout), stderr: Buffer.from(''),
      seedUnchanged: changed.length === 0, changedPlugins: changed };
  };
  const tree = (plugin) => {
    assert.equal(plugin, 'gradus');
    return { head: HEAD, base: BASE, diff, untracked: [], testFiles: [{ path: 'plugins/gradus/tests/x_test.cpp', sha256: 'ab12' }] };
  };
  const printed = [];
  const exit = main(argv, { run, tree, evidence, print: (text) => printed.push(text) });
  const read = (file) => (fs.existsSync(path.join(evidence, file)) ? fs.readFileSync(path.join(evidence, file), 'utf8') : null);
  return { exit, started, printed: printed.join('\n'), report: read('red/gradus.txt'), defects: read('defects.json'),
    records: read('records/gates/5.jsonl') };
}
const lastLine = (text) => text.trimEnd().split('\n').at(-1);

test('main --write: the report, the outcome and the record of a run that passes', (t) => {
  const r = plan(t);
  assert.equal(r.exit, 0);
  assert.deepEqual(r.started[0], ['[editor-windows]', '--list-tests', '--verbosity', 'quiet']);
  assert.deepEqual(r.started.slice(1).map(([name, ...rest]) => [name, rest]).sort(),
    [...PROBE, X_CASE, OTHER].sort().map((name) => [name, []]));

  assert.equal(lastLine(r.report), 'RED RUN PASS');
  assert.equal(lastLine(r.printed), 'RED RUN PASS');
  const command = 'node specs/krate-demo-phase27/evidence/red-run.mjs --plugin gradus --write';
  for (const part of [command, HEAD, BASE, 'ab12  plugins/gradus/tests/x_test.cpp', 'GR-1: red', 'GR-2: red', GR1, GR2, GR3,
    'X-GR-1: not a bug', `${X_CASE}: passed`, `${OTHER}: failed`]) {
    assert.ok(r.report.includes(part), part);
  }
  assert.ok(!r.report.includes('\r'));
  assert.equal(r.report.split(GR1).length, 2, 'a line that two cases print is there once');

  assert.equal(JSON.parse(r.defects).find(({ id }) => id === 'X-GR-1').outcome, 'not a bug');
  assert.equal(r.defects.split('\n').filter((l, i) => l !== PLANTED_TEXT.split('\n')[i]).length, 1);
  assert.deepEqual(r.records.split('\n').filter(Boolean).map((l) => JSON.parse(l)),
    [{ step: '5', head: HEAD, command, exit: 0, lastLine: 'RED RUN PASS' }]);
});

test('main: a red X- case gives the outcome "red" and shows its assertion', (t) => {
  const r = plan(t, { cases: { [X_CASE]: red() } });
  assert.equal(r.exit, 0);
  assert.equal(JSON.parse(r.defects).find(({ id }) => id === 'X-GR-1').outcome, 'red');
  assert.match(r.report, /X-GR-1: red\n +case Gradus_SourceDimmingAtOpen failed: x_test\.cpp\(33\): CHECK\( alpha == 0\.5 \) with expansion: 1\.0 == 0\.5\n/);
  assert.ok(!r.report.includes('F:\\repo'));
});

test('main without --write: the same verdict and the record, but no report and no outcome', (t) => {
  const r = plan(t, { argv: ['--plugin', 'gradus'] });
  assert.equal(r.exit, 0);
  assert.equal(lastLine(r.printed), 'RED RUN PASS');
  assert.equal(r.report, null);
  assert.equal(r.defects, PLANTED_TEXT);
  assert.equal(JSON.parse(r.records).command, 'node specs/krate-demo-phase27/evidence/red-run.mjs --plugin gradus');
});

test('main: each of these fails, with the reason in the last line and no outcome', (t) => {
  const failures = [
    [{ cases: { Gradus_EditorWindows: red(GR1, GR3) } }, /GR-2: no line fits/],
    [{ cases: Object.fromEntries(PROBE.map((name) => [name, GREEN])) }, /GR-1.*and 3 more/],
    [{ diff: diffOf('@@ -1,0 +2 @@', '+int x_;') }, /plugins\/gradus\/src\/a\.h/],
    [{ settings: ['Gradus_TwoInstances'] }, /settings.*Gradus/],
    [{ listed: PROBE.slice(0, 2) }, /Gradus_TwoInstances/],
    [{ listed: PROBE.slice(1) }, /Gradus_EditorWindows\b/],
    [{ cases: { [X_CASE]: { status: 2, stdout: 'No tests ran' } } }, /X-GR-1.*exit 2/],
    // The report went through INFO, which wraps it at 80 columns.
    [{ cases: { Gradus_EditorWindows: red(GR1, GR2, GR3, `  ${GR1.slice(0, 70)}`, `  ${GR1.slice(70)}`) } }, /cannot be read/],
  ];
  for (const [options, reason] of failures) {
    const r = plan(t, options);
    assert.equal(r.exit, 1, String(reason));
    assert.match(lastLine(r.report), /^RED RUN FAIL /);
    assert.match(lastLine(r.report), reason);
    assert.equal(lastLine(r.printed), lastLine(r.report));
    assert.equal(r.defects, PLANTED_TEXT, String(reason));
    const record = JSON.parse(r.records);
    assert.deepEqual([record.exit, record.lastLine], [1, lastLine(r.report)]);
  }
});

test('main: a crash is no failed case, and a green case without an assertion is no passed one', (t) => {
  for (const result of [{ status: 0xC0000005, stdout: GR1 }, { status: null }, { status: 0, stdout: 'No tests ran' },
    { status: 0, stdout: 'test cases: 1 | 1 passed\r\nassertions: - none -' }]) {
    const r = plan(t, { cases: { [X_CASE]: result } });
    assert.equal(r.exit, 1);
    assert.match(lastLine(r.report), /^RED RUN FAIL X-GR-1: its case Gradus_SourceDimmingAtOpen did not finish/);
  }
  // What a probe case printed before a crash still counts: an unfixed plugin may crash. The report says so.
  const r = plan(t, { cases: { Gradus_EditorWindows: { status: 0xC0000005, stdout: [GR1, GR2, GR3, ''].join('\r\n') } } });
  assert.equal(r.exit, 0);
  assert.match(r.report, /Gradus_EditorWindows: did not finish: exit 0xC0000005/);
});

test('main: exit 2 and no record when nothing was started', (t) => {
  for (const argv of [[], ['--plugin'], ['--plugin', 'nope'], ['--plugin', 'seraphis'], ['--plugin', 'gradus', '--force'], ['--write']]) {
    const r = plan(t, { argv });
    assert.equal(r.exit, 2, argv.join(' '));
    assert.deepEqual([r.started, r.report, r.records], [[], null, null]);
  }
});

test('main: exit 2 when the program does not start', (t) => {
  const evidence = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-red-run-'));
  t.after(() => fs.rmSync(evidence, { recursive: true, force: true }));
  fs.writeFileSync(path.join(evidence, 'defects.json'), PLANTED_TEXT);
  const run = () => ({ status: null, error: new Error('ENOENT'), stdout: null, stderr: null, seedUnchanged: true, changedPlugins: [] });
  const tree = () => ({ head: HEAD, base: BASE, diff: '', untracked: [], testFiles: [] });
  assert.equal(main(['--plugin', 'gradus', '--write'], { run, tree, evidence, print: () => {} }), 2);
  assert.deepEqual(fs.readdirSync(evidence), ['defects.json']);
});

// ---- defects.json --------------------------------------------------------------------------------------------------------

test('defects.json: one entry per defect id of the spec and per candidate of plan 4.11, in the form that --write keeps', () => {
  const spec = fs.readFileSync(new URL('../spec.md', import.meta.url), 'utf8');
  const plan411 = fs.readFileSync(new URL('../plan.md', import.meta.url), 'utf8');
  const wanted = [
    ...[...spec.matchAll(/^ +- \*\*([A-Z]{2}-\d+)\*\* \[/gm)].map((m) => m[1]),
    ...[...plan411.matchAll(/^\| (X-[A-Z]{2}-\d+) \|/gm)].map((m) => m[1]),
  ];
  assert.ok(wanted.length >= 31, `${wanted.length} ids found`);
  const ids = DEFECTS.map(({ id }) => id);
  assert.equal(new Set(ids).size, ids.length);
  for (const id of wanted) assert.ok(ids.includes(id), id);
  for (const id of ids) assert.ok(id.startsWith('X-') || wanted.includes(id), id);
  assert.equal(formatDefects(DEFECTS), DEFECTS_TEXT);
});

test('defects.json: each need is a matcher or a case, and only IN-4 has none', () => {
  const finding = parseFinding(GR1);
  for (const { id, plugin, needs, reason } of DEFECTS) {
    const { prefix } = PLUGINS.find(({ folder }) => folder === plugin);
    assert.equal(needs.length === 0, id === 'IN-4', id);
    assert.equal(reason !== undefined, id === 'IN-4', id);
    for (const need of needs) {
      if (need.case !== undefined) {
        assert.deepEqual(Object.keys(need), ['case'], id);
        assert.ok(need.case.startsWith(`${prefix}_`), id);
      } else {
        assert.ok(need.kind && need.phase && need.window, id);
        assert.doesNotThrow(() => fits(need, finding), id);
      }
    }
  }
});

test('defects.json: no line can fit two ids, because two needs always differ in a value', () => {
  const values = (value) => [value].flat();
  // The first words of an event cover the longer ones.
  const meet = (key, a, b) => (key === 'event' ? `${a} `.startsWith(`${b} `) || `${b} `.startsWith(`${a} `) : a === b);
  const apart = (a, b) => Object.keys(a).some((key) => b[key] !== undefined
    && !values(a[key]).some((x) => values(b[key]).some((y) => meet(key, x, y))));
  const needs = DEFECTS.flatMap(({ id, plugin, needs: list }) => list.map((need) => ({ id, plugin, need })));
  for (const a of needs) {
    for (const b of needs) {
      if (a.plugin !== b.plugin || a.id === b.id || (a.need.case === undefined) !== (b.need.case === undefined)) continue;
      assert.ok(apart(a.need, b.need), `${a.id} and ${b.id}`);
    }
  }
});
