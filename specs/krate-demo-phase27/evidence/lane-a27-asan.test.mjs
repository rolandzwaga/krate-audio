// Tests for lane-a27-asan.mjs, lane A27 (specs/krate-demo-phase27 tasks.md T088; plan 10 "A27"; SC-009).
// Run: node --test specs/krate-demo-phase27/evidence/lane-a27-asan.test.mjs
// Nothing here configures, builds or runs a test program, and no record is written: every step of main() is planted.
import assert from 'node:assert/strict';
import test from 'node:test';

import {
  asanEnv, CONFIGURE_ARGS, FILTER, gateArgs, judgeAsan, main, projectFile, ranCases, releaseHasDebugInfo, REQUIRED_CASES,
} from './lane-a27-asan.mjs';
import { PLUGINS, PROGRAMS } from './lane-common.mjs';

const HEAD = '0123456789abcdef0123456789abcdef01234567';
const BASE = 'f'.repeat(40);
const REPORT = '==1234==ERROR: AddressSanitizer: heap-use-after-free on address 0x12';

const SWITCHES = {
  ENABLE_ASAN: 'ON', KRATE_PRESENTATION_API: 'OFF', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF',
};
const cacheWith = (changes = {}) => Object.entries({ ...SWITCHES, ...changes })
  .map(([name, value]) => `${name}:BOOL=${value}\r\n`).join('');
const RELEASE_ZI = `<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'">
  <ClCompile><DebugInformationFormat>ProgramDatabase</DebugInformationFormat></ClCompile></ItemDefinitionGroup>`;

// Each program lists its required cases and three of its own: two that the change reaches and one not.
const listedOf = (target) => [...REQUIRED_CASES[target], `${target} one`, `${target} two`, `${target} not reached`];
const LISTED = Object.fromEntries(PROGRAMS.map((t) => [t, listedOf(t)]));
const RAN = Object.fromEntries(PROGRAMS.map((t) => [t, listedOf(t).slice(0, -1)]));
const CASES = Object.values(RAN).flat().length;

const greenLine = (ran) => `GATE GREEN ${PROGRAMS.filter((t) => ran[t].length > 0)
  .map((t) => `${t} cases=${ran[t].length} assertions=9`).join(' | ')} wall=50.0s workers=7`;
const scopeLines = (listed, ran) => PROGRAMS
  .map((t) => `scope: ${t}: ${ran[t].length} of ${listed[t].length} case(s) affected by 9 changed file(s) since ${BASE}\n`).join('');

// A run that passes; each test changes one thing. The gate's texts follow the lists unless they are given.
function cleanRun({ listed = LISTED, ran = RAN, exitCode = 0, lastLine = greenLine(ran), gateLog = scopeLines(listed, ran),
  ...changes } = {}) {
  return {
    listed, ran, gate: { exitCode, lastLine }, gateLog,
    logs: [{ name: 'vorago_tests-0.log', text: 'All tests passed (9 assertions in 1 test case)\n' }],
    seedUnchanged: true,
    ...changes,
  };
}

function assertFails(changes, pattern) {
  const verdict = judgeAsan(cleanRun(changes));
  assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
  assert.match(verdict.failures[0], pattern);
}

// main() with every step planted. -> { code, lastLine, calls, record }; record is null when none was written.
function runMain(changes = {}, argv = []) {
  const calls = [];
  let record = null;
  const planted = {
    busy: () => null,
    committed: () => {},
    cmake: () => {},
    head: () => HEAD,
    base: () => BASE,
    clearRecord: () => {},
    configure: () => ({ exitCode: 0 }),
    cache: () => cacheWith(),
    project: () => RELEASE_ZI,
    runtimeDir: () => 'C:\\cl',
    build: () => ({ exitCode: 0 }),
    binaries: () => ({}),
    runCases: () => cleanRun(),
    save: (value) => { record = value; },
    ...changes,
  };
  const steps = Object.fromEntries(Object.entries(planted).map(([name, step]) => [name, (...args) => {
    calls.push(name);
    return step(...args);
  }]));
  const lines = [];
  const { log, error } = console;
  console.log = (line) => lines.push(line);
  console.error = (line) => lines.push(line);
  try {
    const code = main(argv, steps);
    return { code, lastLine: lines.at(-1), calls, record };
  } finally {
    Object.assign(console, { log, error });
  }
}

// ---- what is selected -------------------------------------------------------------------------------------------------

test('the filter has one term per tag group of SC-009, each with every exclusion', () => {
  const excluded = '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]';
  assert.deepEqual(FILTER.split(','), ['[editor-windows]', '[lifecycle]', '[preset-browser]', '[preset browser]', '[zoom]', '[ui]']
    .map((tag) => tag + excluded));
});

test('the gate: all ten programs of the ASan tree in one run, from the phase base, with a share', () => {
  const args = gateArgs(BASE);
  const valueOf = (option) => args[args.indexOf(option) + 1];
  assert.equal(args[0], 'tools/run-gate.js');
  assert.equal(valueOf('--share'), '4');
  assert.equal(valueOf('--base'), BASE);
  assert.equal(valueOf('--bin'), 'build-asan/bin/Release');
  assert.equal(valueOf('--filter'), FILTER);
  assert.equal(PROGRAMS.length, 10);
  assert.deepEqual(args.slice(-10), PROGRAMS);
});

test('five names are required of each plugin', () => {
  assert.deepEqual(REQUIRED_CASES.plugin_tests, ['Iterum_EditorWindows', 'Iterum_EditorWindowsShort', 'Iterum_TwoInstances',
    'Iterum_PresetBrowserPerEditor', 'Iterum_EditorZoom']);
  for (const { target, prefix } of PLUGINS) {
    assert.equal(REQUIRED_CASES[target].length, 5);
    for (const name of REQUIRED_CASES[target]) assert.ok(name.startsWith(`${prefix}_`), name);
  }
});

// ---- the verdict ------------------------------------------------------------------------------------------------------

test('judgeAsan: a clean run passes; what the change does not reach is named, not hidden', () => {
  assert.deepEqual(judgeAsan(cleanRun()), {
    failures: [], cases: CASES, reports: [], notRun: Object.fromEntries(PROGRAMS.map((t) => [t, [`${t} not reached`]])),
  });
});

test('judgeAsan: a build-wide change has no scope line, and then every listed case must run', () => {
  assert.deepEqual(judgeAsan(cleanRun({ ran: LISTED, gateLog: '' })).failures, []);
  const failures = judgeAsan(cleanRun({ gateLog: '' })).failures;
  assert.equal(failures.length, PROGRAMS.length);
  assert.match(failures[0], /ran 7 case\(s\), 8 of the 8 listed were due/);
});

test('judgeAsan: one AddressSanitizer report in a shard log is red, also under a green gate, and is located', () => {
  const logs = [...cleanRun().logs, { name: 'ruinae_tests-1.log', text: `first\r\n${REPORT}\r\n` }];
  assertFails({ logs }, /1 "ERROR: AddressSanitizer" line.*ruinae_tests-1\.log:2/);
  assert.deepEqual(judgeAsan(cleanRun({ logs })).reports, [{ log: 'ruinae_tests-1.log', line: 2, text: REPORT }]);
});

test('judgeAsan: a program that selects no case is red, and so is one of which no case ran', () => {
  for (const target of PROGRAMS) {
    const none = { ...RAN, [target]: [] };
    const empty = judgeAsan(cleanRun({ listed: { ...LISTED, [target]: [] }, ran: none })).failures;
    assert.ok(empty.includes(`${target}: the filter selects no case`), empty.join(' | '));
    const skipped = judgeAsan(cleanRun({ ran: none })).failures; // run-gate.js skips a program out of reach and stays green
    assert.ok(skipped.some((f) => f.startsWith(`${target}: the gate ran no case`)), skipped.join(' | '));
  }
});

test('judgeAsan: each of the five names of each plugin is required, and only its full name counts', () => {
  for (const { target } of PLUGINS) {
    for (const name of REQUIRED_CASES[target]) {
      const rename = (names) => names.map((c) => (c === name ? `${c}Other` : c));
      const changes = { listed: { ...LISTED, [target]: rename(LISTED[target]) }, ran: { ...RAN, [target]: rename(RAN[target]) } };
      assertFails(changes, new RegExp(`^${target}: the filter selects no ${name}$`));
    }
  }
});

test('judgeAsan: a required case that is listed but did not run is red, also when every count agrees', () => {
  const ran = { ...RAN, vorago_tests: RAN.vorago_tests.filter((name) => name !== 'Vorago_EditorWindows') };
  assertFails({ ran }, /^vorago_tests: Vorago_EditorWindows is in no shard log$/);
});

test('judgeAsan: a count that differs from the listing is red, for each program', () => {
  for (const target of PROGRAMS) {
    const { length } = RAN[target];
    for (const by of [-1, 1]) {
      const lastLine = greenLine(RAN).replace(`${target} cases=${length}`, `${target} cases=${length + by}`);
      assertFails({ lastLine }, new RegExp(`^${target}: the gate ran ${length + by} case\\(s\\), ${length} of the`));
    }
    const lost = { ...RAN, [target]: RAN[target].slice(0, -1) }; // the numbers of the gate stay
    assertFails({ ran: lost, lastLine: greenLine(RAN), gateLog: scopeLines(LISTED, RAN) },
      new RegExp(`^${target}: the shard logs name ${length - 1} case\\(s\\), the gate ran ${length}`));
    const longer = { ...LISTED, [target]: [...LISTED[target], 'one more'] };
    assertFails({ gateLog: scopeLines(longer, RAN) },
      new RegExp(`^${target}: the gate listed ${longer[target].length} case\\(s\\), the program lists ${LISTED[target].length}`));
  }
});

test('judgeAsan: a red gate is red by its last line or its exit code', () => {
  assertFails({ lastLine: 'GATE RED 1 problem line(s) above' }, /GATE RED 1 problem/);
  for (const exitCode of [1, null]) assertFails({ exitCode }, new RegExp(`exit ${exitCode}`));
});

test('judgeAsan: a changed seed is red, and so is a run without a shard log', () => {
  assertFails({ seedUnchanged: false }, /settings: .*update_state\.json/);
  assertFails({ logs: [] }, /no shard log/);
});

test('ranCases: the names per program, once each; no file means that none ran', () => {
  const ran = ranCases('exe\tcase\tseconds\r\nvorago_tests\tVorago_EditorZoom\t2.000\r\nvorago_tests\tVorago_EditorZoom\t1.000\r\n'
    + 'shared_tests\ta case, with a comma\t0.000\r\n');
  assert.deepEqual(ran.vorago_tests, ['Vorago_EditorZoom']);
  assert.deepEqual(ran.shared_tests, ['a case, with a comma']);
  assert.deepEqual(ran.plugin_tests, []);
  assert.deepEqual(ranCases(''), Object.fromEntries(PROGRAMS.map((t) => [t, []])));
});

// ---- the tree ---------------------------------------------------------------------------------------------------------

test('the configure command sets the four switches in build-asan', () => {
  assert.equal(CONFIGURE_ARGS[CONFIGURE_ARGS.indexOf('-B') + 1], 'build-asan');
  assert.deepEqual(CONFIGURE_ARGS.filter((a) => a.startsWith('-D')).sort(),
    Object.entries(SWITCHES).map(([name, value]) => `-D${name}=${value}`).sort());
});

test('projectFile: the generated project of each program', () => {
  assert.equal(projectFile('plugin_tests'), 'build-asan/plugins/iterum/tests/plugin_tests.vcxproj');
  assert.equal(projectFile('shared_tests'), 'build-asan/plugins/shared/tests/shared_tests.vcxproj');
});

test('releaseHasDebugInfo: reads the Release block only', () => {
  assert.equal(releaseHasDebugInfo(RELEASE_ZI), true);
  const debugOnly = RELEASE_ZI.replace('Release|x64', 'Debug|x64');
  const bareRelease = RELEASE_ZI.replace('ProgramDatabase', '');
  assert.equal(releaseHasDebugInfo(debugOnly + bareRelease), false);
});

test('asanEnv: the runtime directory is first on PATH, no ASAN_OPTIONS, and the input is not changed', () => {
  const base = { Path: 'C:\\old', ASAN_OPTIONS: 'log_path=x', OTHER: '1' };
  assert.deepEqual(asanEnv('C:\\cl', base), { Path: 'C:\\cl;C:\\old', OTHER: '1' });
  assert.deepEqual(base, { Path: 'C:\\old', ASAN_OPTIONS: 'log_path=x', OTHER: '1' });
});

// ---- the exit codes ---------------------------------------------------------------------------------------------------

test('main: a clean run is exit 0 with the record of a passed lane', () => {
  const run = runMain();
  assert.equal(run.code, 0);
  assert.equal(run.lastLine, `lane-a27: PASS ${CASES} cases, 0 reports; ${PROGRAMS.length} selected cases not reached by the change`);
  assert.deepEqual([run.record.head, run.record.phaseBase, run.record.passed], [HEAD, BASE, true]);
  assert.equal(run.record.lastLine, run.lastLine);
  assert.deepEqual(run.record.listed, LISTED);
});

test('main: a refusal before the start is exit 2; nothing is launched and no record is touched', () => {
  const refusals = {
    busy: () => 'cl.exe (pid 7)',
    committed: () => { throw new Error('1 uncommitted source file(s)'); },
    cmake: () => { throw new Error('cmake missing'); },
    base: () => { throw new Error('start record: no line'); },
  };
  for (const [name, step] of Object.entries(refusals)) {
    const run = runMain({ [name]: step });
    assert.equal(run.code, 2, name);
    assert.match(run.lastLine, /^lane-a27: refused: /);
    assert.equal(run.record, null);
    assert.ok(!run.calls.includes('clearRecord') && !run.calls.includes('configure'), name);
  }
  assert.match(runMain({ busy: refusals.busy }).lastLine, /busy: cl\.exe \(pid 7\)/);
  const usage = runMain({}, ['--fast']);
  assert.deepEqual([usage.code, usage.calls], [2, []]);
});

test('main: the presentation option or an install switch ON, or ASan OFF, is exit 2 and nothing is built', () => {
  for (const [name, value] of Object.entries(SWITCHES)) {
    const wrong = value === 'ON' ? 'OFF' : 'ON';
    const run = runMain({ cache: () => cacheWith({ [name]: wrong }) });
    assert.equal(run.code, 2, name);
    assert.match(run.lastLine, new RegExp(`^lane-a27: refused: .*${name} is ${wrong}`));
    assert.ok(!run.calls.includes('build'), name);
    assert.equal(run.record.passed, false); // lane P27 must not take an older record
  }
});

test('main: a switch that the build changed is exit 2, also after a failed build, and no case runs', () => {
  for (const exitCode of [0, 1]) {
    let reads = 0;
    const run = runMain({
      cache: () => (reads++ === 0 ? cacheWith() : cacheWith({ VSTWORK_INSTALL_PRESETS: 'ON' })),
      build: () => ({ exitCode }),
    });
    assert.equal(run.code, 2);
    assert.match(run.lastLine, /refused: after the build.*VSTWORK_INSTALL_PRESETS is ON/);
    assert.ok(!run.calls.includes('runCases'));
    assert.equal(run.record.passed, false);
  }
});

test('main: one of the ten projects without /Zi is red and nothing is built', () => {
  for (const target of PROGRAMS) {
    const run = runMain({ project: (t) => (t === target ? '' : RELEASE_ZI) });
    assert.equal(run.code, 1);
    assert.match(run.lastLine, new RegExp(`no /Zi in the project of ${target}$`));
    assert.ok(!run.calls.includes('build'));
  }
});

test('main: a failed step or a red verdict is exit 1 with a record that did not pass', () => {
  const reds = {
    configure: [() => ({ exitCode: 1 }), /configure/],
    runtimeDir: [() => { throw new Error('clang_rt missing'); }, /clang_rt missing/],
    build: [() => ({ exitCode: null }), /build/],
    runCases: [() => cleanRun({ logs: [{ name: 'a.log', text: REPORT }] }), /ERROR: AddressSanitizer/],
  };
  for (const [name, [step, pattern]] of Object.entries(reds)) {
    const run = runMain({ [name]: step });
    assert.equal(run.code, 1, name);
    assert.match(run.lastLine, /^lane-a27: FAIL /);
    assert.match(run.lastLine, pattern);
    assert.equal(run.record.passed, false);
  }
});

test('main: the build and the cases get the ASan runtime first on PATH; the cases get the phase base', () => {
  let buildEnv;
  let caseArgs;
  runMain({
    build: (env) => { buildEnv = env; return { exitCode: 0 }; },
    runCases: (...args) => { caseArgs = args; return cleanRun(); },
  });
  for (const env of [buildEnv, caseArgs[0]]) {
    assert.ok(Object.entries(env).find(([key]) => key.toUpperCase() === 'PATH')[1].startsWith('C:\\cl;'));
  }
  assert.equal(caseArgs[1], BASE);
});
