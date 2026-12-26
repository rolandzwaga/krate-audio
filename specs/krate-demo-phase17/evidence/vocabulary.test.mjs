// The tests of vocabulary.mjs (specs/krate-demo-phase17 tasks.md T044): SC-012's script.
// Run: node --test specs/krate-demo-phase17/evidence/vocabulary.test.mjs
//
// Every gate output, log folder and record is planted in an fs.mkdtemp folder; no log of a real run is read.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { headCommit } from './lane-common.mjs';
import { contractWords, DEFAULT_RECORD, run } from './vocabulary.mjs';

const HEAD = '0123456789abcdef0123456789abcdef01234567';
const TYPES = ['tab', 'popup', 'panel', 'section', 'control', 'tooltip', 'scroll_container', 'region'];
const ACTIONS = ['select', 'open', 'close', 'expand', 'collapse', 'highlight', 'clear_highlight', 'show_tooltip',
  'hide_tooltip', 'scroll_to'];

const counts = (names) => Object.fromEntries(names.map((name, i) => [name, i + 1]));
const without = (names, name) => counts(names.filter((other) => other !== name));
const report = (plugin, changes = {}) => ({
  plugin, groups: ['interface'], checks: { 'schema.valid': 3 }, types: counts(TYPES), actions: counts(ACTIONS), findings: 0, ...changes,
});
const lineOf = (value) => `PRESENTATION-CONFORMANCE ${JSON.stringify(value)}`;
const logOf = (...lines) => ['Filters: [presentation]', ...lines, '='.repeat(79), 'All tests passed (7 assertions in 1 test case)', '']
  .join('\n');

const PROFUNDUM = report('profundum', { types: counts(['tab', 'control']), actions: counts(['select', 'highlight']) });
const SERAPHIS = report('seraphis', { types: counts(['tab', 'panel']), actions: counts(['open', 'close']) });
const FIXTURE = report('fixture');

const cleanLogs = () => [
  {
    'profundum_tests-0.log': logOf(),
    'profundum_tests-1.log': logOf(lineOf(PROFUNDUM)),
    'seraphis_tests-0.log': logOf(lineOf(SERAPHIS)),
    'shared_tests-0.log': logOf(),
  },
  { 'krate_demo_fixture_tests-0.log': logOf(lineOf(FIXTURE)) },
];

// Plants the two log folders and gate outputs, in a path with a space. `lastLines` and `after` change the outputs.
// judge() runs the script -> { code, output, record }, the record null when none was written.
function planted(t, logs = cleanLogs(), { lastLines = [], after = '\n' } = {}) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate demo vocabulary-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const outputs = logs.map((files, i) => {
    const folder = path.join(root, `gate-${i}`);
    fs.mkdirSync(folder);
    for (const [name, content] of Object.entries(files)) fs.writeFileSync(path.join(folder, name), content);
    const file = path.join(root, `gate-${i}.txt`);
    const last = lastLines[i] ?? `GATE GREEN planted_tests cases=3 assertions=7 wall=1.0s workers=8 logs=${folder}`;
    fs.writeFileSync(file, `scope: planted\nplanted_tests: cases=3\n${last}${after}`);
    return file;
  });
  const out = path.join(root, 'records', 'vocabulary.json');
  const judge = (argv = [...outputs, '--out', out], options = {}) => {
    let output = '';
    const code = run(argv, { head: () => HEAD, write: (part) => { output += part; }, ...options });
    return { code, output, record: fs.existsSync(out) ? JSON.parse(fs.readFileSync(out, 'utf8')) : null };
  };
  return { root, outputs, out, judge };
}

function assertRed({ code, output, record }, reason) {
  assert.equal(code, 1, output);
  assert.match(output, reason);
  assert.match(output, /VOCABULARY FAILED: \d+ problem\(s\), no record written\n$/);
  assert.equal(record, null);
}

test('a clean pair writes HEAD and the types and actions of each of the three implementations', (t) => {
  const { outputs, judge, root } = planted(t);
  const { code, output, record } = judge();
  assert.equal(code, 0, output);
  assert.match(output, /VOCABULARY PASSED: .*\n$/);
  assert.equal(record.head, HEAD);
  assert.deepEqual(record.implementations, {
    profundum: { types: PROFUNDUM.types, actions: PROFUNDUM.actions },
    seraphis: { types: SERAPHIS.types, actions: SERAPHIS.actions },
    fixture: { types: FIXTURE.types, actions: FIXTURE.actions },
  });
  assert.deepEqual(record.gates.map((gate) => [gate.output, gate.logs]),
    outputs.map((file, i) => [file, path.join(root, `gate-${i}`)]));
  const reversed = judge([...outputs].reverse().concat('--out', path.join(root, 'other.json')));
  assert.equal(reversed.code, 0, 'the order of the outputs is free');
});

test('CRLF outputs and logs, and blank lines after the last line, are read alike', (t) => {
  const logs = cleanLogs().map((files) => Object.fromEntries(
    Object.entries(files).map(([name, content]) => [name, content.replaceAll('\n', '\r\n')])));
  const { code, output } = planted(t, logs, { after: '\r\n\r\n' }).judge();
  assert.equal(code, 0, output);
});

test('a last line that is not GATE GREEN fails, for either gate', (t) => {
  for (const i of [0, 1]) {
    for (const last of ['GATE RED 1 problem line(s) above | x cases=1 wall=1.0s workers=8 logs=F:/none', 'heartbeat 5:00: 1/8 shards done']) {
      const lastLines = [];
      lastLines[i] = last;
      assertRed(planted(t, cleanLogs(), { lastLines }).judge(), new RegExp(`gate-${i}\\.txt: the last line is not GATE GREEN: `));
    }
  }
  // The profile wrapper's own verdict comes after the gate's.
  assertRed(planted(t, cleanLogs(), { after: '\nGATE RED settings: the seeded update_state.json of Seraphis changed\n' }).judge(),
    /not GATE GREEN: GATE RED settings/);
  assertRed(planted(t, cleanLogs(), { after: '\nGATE GREENISH\n' }).judge(), /not GATE GREEN/);
});

test('a green gate that names no log folder, or one that is gone, fails', (t) => {
  assertRed(planted(t, cleanLogs(), { lastLines: ['GATE GREEN nothing to run: no case is affected'] }).judge(), /names no log folder/);
  assertRed(planted(t, cleanLogs(), { lastLines: ['GATE GREEN x cases=1 wall=1.0s workers=8 logs=F:/no/such/folder'] }).judge(),
    /cannot read the log folder/);
});

test('a missing line fails, for each implementation', (t) => {
  for (const [i, name, plugin] of [[0, 'profundum_tests-1.log', 'profundum'], [0, 'seraphis_tests-0.log', 'seraphis'],
    [1, 'krate_demo_fixture_tests-0.log', 'fixture']]) {
    const logs = cleanLogs();
    logs[i][name] = logOf();
    assertRed(planted(t, logs).judge(), new RegExp(`${plugin}: no PRESENTATION-CONFORMANCE line`));
  }
});

test('a line that is there twice fails: in one log, in two shards, and with one gate output given twice', (t) => {
  const inOneLog = cleanLogs();
  inOneLog[1]['krate_demo_fixture_tests-0.log'] = logOf(lineOf(FIXTURE), lineOf(FIXTURE));
  assertRed(planted(t, inOneLog).judge(), /fixture: 2 PRESENTATION-CONFORMANCE lines/);

  const inTwoShards = cleanLogs();
  inTwoShards[0]['profundum_tests-wallclock-0.log'] = logOf(lineOf(PROFUNDUM));
  assertRed(planted(t, inTwoShards).judge(), /profundum: 2 PRESENTATION-CONFORMANCE lines/);

  const { outputs, out, judge } = planted(t);
  assertRed(judge([outputs[0], outputs[0], '--out', out]), /seraphis: 2 PRESENTATION-CONFORMANCE lines/);
});

test('the fixture lacking any one type or action fails; a count of 0 is lacking', (t) => {
  for (const [key, names] of [['types', TYPES], ['actions', ACTIONS]]) {
    for (const name of names) {
      for (const used of [without(names, name), { ...counts(names), [name]: 0 }]) {
        const logs = cleanLogs();
        logs[1]['krate_demo_fixture_tests-0.log'] = logOf(lineOf(report('fixture', { [key]: used })));
        assertRed(planted(t, logs).judge(), new RegExp(`fixture: ${key} without ${name}\\n`));
      }
    }
  }
});

test('findings that are not 0 fail, for each implementation', (t) => {
  for (const [i, name, value] of [[0, 'profundum_tests-1.log', PROFUNDUM], [0, 'seraphis_tests-0.log', SERAPHIS],
    [1, 'krate_demo_fixture_tests-0.log', FIXTURE]]) {
    for (const findings of [1, '0', null, undefined]) {
      const logs = cleanLogs();
      logs[i][name] = logOf(lineOf({ ...value, findings }));
      assertRed(planted(t, logs).judge(), new RegExp(`${value.plugin}: findings is .*, required is 0`));
    }
  }
});

test('a line that cannot be read, another implementation and a word outside the contract fail', (t) => {
  for (const [line, reason] of [
    ['PRESENTATION-CONFORMANCE {"plugin":"seraphis",', /seraphis_tests-0\.log: .*not a JSON object/],
    ['PRESENTATION-CONFORMANCE null', /not a JSON object/],
    [lineOf({ ...SERAPHIS, plugin: 'fixture_probe' }), /unknown implementation "fixture_probe"/],
    [lineOf({ ...SERAPHIS, types: { tab: 1, knob: 2 } }), /seraphis: types names "knob", which the contract does not have/],
    [lineOf({ ...SERAPHIS, types: { tab: '1' } }), /seraphis: types is no list of counts/],
    [lineOf({ ...SERAPHIS, actions: ['open'] }), /seraphis: actions is no list of counts/],
    [lineOf({ ...SERAPHIS, actions: undefined }), /seraphis: actions is no list of counts/],
  ]) {
    const logs = cleanLogs();
    logs[0]['seraphis_tests-0.log'] = logOf(line);
    assertRed(planted(t, logs).judge(), reason);
  }
});

test('the words come from the contract header', (t) => {
  assert.deepEqual(contractWords(), { types: TYPES, actions: ACTIONS });
  const header = (types) => `template <> struct WireNameTable<ElementType> {\n    static constexpr std::array<std::string_view, 2> kNames{${types}};\n};\n`
    + 'template <> struct WireNameTable<ActionType> {\n    static constexpr std::array<std::string_view, 1> kNames{"press"};\n};\n';
  assert.deepEqual(contractWords(header('"tab",\n        "dial"')), { types: ['tab', 'dial'], actions: ['press'] });
  assert.throws(() => contractWords(header('"tab"')), /ElementType/);
  assert.throws(() => contractWords('#pragma once\n'), /ElementType/);

  // A ninth type in the contract is one the fixture has to use.
  const words = { types: [...TYPES, 'dial'], actions: ACTIONS };
  assertRed(planted(t).judge(undefined, { words: () => words }), /fixture: types without dial\n/);
});

test('exit 2, and no record, when nothing can be judged', (t) => {
  const { outputs, out, judge, root } = planted(t);
  for (const argv of [[], [outputs[0]], [...outputs, outputs[0]], [...outputs, '--ouput', out],
    [outputs[0], path.join(root, 'missing.txt'), '--out', out]]) {
    const { code, output, record } = judge(argv);
    assert.equal(code, 2, output);
    assert.match(output, /^VOCABULARY NOT STARTED: /);
    assert.equal(record, null);
  }
});

test('the command line: the exit code and the real HEAD; the default record is the one of SC-012', (t) => {
  assert.equal(DEFAULT_RECORD, 'specs/krate-demo-phase17/evidence/records/vocabulary.json');
  const { outputs, out } = planted(t);
  const cli = (...argv) => spawnSync(process.execPath, [path.join(import.meta.dirname, 'vocabulary.mjs'), ...argv], { encoding: 'utf8' });
  const passed = cli(...outputs, '--out', out);
  assert.equal(passed.status, 0, passed.stdout + passed.stderr);
  assert.equal(JSON.parse(fs.readFileSync(out, 'utf8')).head, headCommit());
  assert.equal(cli(outputs[0]).status, 2);
});
