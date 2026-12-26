// Tests for lane-a17-asan.mjs, lane A17 (specs/krate-demo-phase17 tasks.md T046; plan §10 "A17", §11; SC-016).
// Run: node --test specs/krate-demo-phase17/evidence/lane-a17-asan.test.mjs
// Nothing here configures, builds or runs a test executable, and no record is written: every step of main() is planted.
import assert from 'node:assert/strict';
import test from 'node:test';

import {
  asanEnv, CONFIGURE_ARGS, FILTERS, gateArgs, judgeAsan, main, releaseHasDebugInfo, REQUIRED_CASES, treeProblems,
} from './lane-a17-asan.mjs';

const HEAD = '0123456789abcdef0123456789abcdef01234567';
const BASE = 'f'.repeat(40);
const TARGETS = ['profundum_tests', 'seraphis_tests', 'krate_demo_fixture_tests'];
const EXCLUDED = '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]';
const REPORT = '==1234==ERROR: AddressSanitizer: heap-use-after-free on address 0x12';

const CACHE = ['ENABLE_ASAN:BOOL=ON', 'KRATE_PRESENTATION_API:BOOL=ON', 'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF',
  'VSTWORK_INSTALL_PRESETS:BOOL=OFF', 'VSTWORK_BUILD_TESTS:BOOL=ON'];
const cacheWith = (name, value) => CACHE.map((l) => (l.startsWith(`${name}:`) ? `${name}:BOOL=${value}` : l)).join('\r\n');
const RELEASE_ZI = `<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'">
  <ClCompile><DebugInformationFormat>ProgramDatabase</DebugInformationFormat></ClCompile></ItemDefinitionGroup>`;

const greenLine = (counts) => `GATE GREEN ${TARGETS.map((t) => `${t} cases=${counts[t]} assertions=9`).join(' | ')} wall=50.0s`;
const COUNTS = Object.fromEntries(TARGETS.map((t) => [t, REQUIRED_CASES[t].length]));
const CASES = Object.values(COUNTS).reduce((a, b) => a + b, 0);

// A run that passes; each test changes one thing.
const cleanRun = (changes = {}) => ({
  listed: { ...REQUIRED_CASES },
  gate: { exitCode: 0, lastLine: greenLine(COUNTS) },
  logs: [{ name: 'profundum_tests-0.log', text: 'All tests passed (9 assertions in 1 test case)\n' }],
  seedUnchanged: true,
  ...changes,
});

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
    cache: () => CACHE.join('\r\n'),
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

// ---- the filters ------------------------------------------------------------------------------------------------------

test('the filters are SC-016\'s, each term with the timing exclusions', () => {
  const plugin = `[presentation][lifecycle]${EXCLUDED},[presentation][conformance]${EXCLUDED}`;
  assert.deepEqual(FILTERS, {
    profundum_tests: plugin,
    seraphis_tests: plugin,
    krate_demo_fixture_tests: `[krate-demo][lifecycle]${EXCLUDED},"KrateDemoFixture_PresentationConformance"${EXCLUDED}`,
  });
  // In a name without quotes Catch2 takes the "~" that follows as part of the name, and the term then selects nothing.
  for (const filter of Object.values(FILTERS)) assert.doesNotMatch(filter, /\w~/);
});

test('the gate takes every term of the three filters once, the phase base, a share and the ASan tree', () => {
  const args = gateArgs(BASE);
  const valueOf = (option) => args[args.indexOf(option) + 1];
  assert.equal(args[0], 'tools/run-gate.js');
  assert.equal(valueOf('--share'), '4');
  assert.equal(valueOf('--base'), BASE);
  assert.equal(valueOf('--bin'), 'build-asan/bin/Release');
  assert.deepEqual(args.slice(-3), TARGETS);
  const terms = valueOf('--filter').split(',');
  assert.equal(new Set(terms).size, terms.length);
  assert.deepEqual(new Set(terms), new Set(Object.values(FILTERS).flatMap((f) => f.split(','))));
});

test('the seeded negatives of the fixture are not selected: no tag that carries them, and red when one is listed', () => {
  assert.ok(!FILTERS.krate_demo_fixture_tests.includes('[conformance]'));
  const listed = {
    ...REQUIRED_CASES,
    krate_demo_fixture_tests: [...REQUIRED_CASES.krate_demo_fixture_tests, 'KrateDemoFixture_ConformanceNegatives_Schema'],
  };
  const counts = { ...COUNTS, krate_demo_fixture_tests: COUNTS.krate_demo_fixture_tests + 1 };
  assertFails({ listed, gate: { exitCode: 0, lastLine: greenLine(counts) } }, /seeded negative.*ConformanceNegatives_Schema/);
});

// ---- the verdict ------------------------------------------------------------------------------------------------------

test('judgeAsan: a green gate with every listed case, no report and unchanged seeds passes', () => {
  assert.deepEqual(judgeAsan(cleanRun()), { failures: [], cases: CASES, reports: [] });
});

test('judgeAsan: one AddressSanitizer line is red, also under a green gate, and is located', () => {
  const logs = [...cleanRun().logs, { name: 'seraphis_tests-1.log', text: `first\r\n${REPORT}\r\n` }];
  assertFails({ logs }, /1 "ERROR: AddressSanitizer" line.*seraphis_tests-1\.log:2/);
  assert.deepEqual(judgeAsan(cleanRun({ logs })).reports, [{ log: 'seraphis_tests-1.log', line: 2, text: REPORT }]);
});

test('judgeAsan: fewer or more cases than the executable lists is red, for each executable', () => {
  for (const target of TARGETS) {
    for (const by of [-1, 1]) {
      const lastLine = greenLine({ ...COUNTS, [target]: COUNTS[target] + by });
      assertFails({ gate: { exitCode: 0, lastLine } },
        new RegExp(`${target}: the gate ran ${COUNTS[target] + by} case\\(s\\), .* lists ${COUNTS[target]}`));
    }
    const lastLine = greenLine(COUNTS).replace(target, 'other_tests');
    assertFails({ gate: { exitCode: 0, lastLine } }, new RegExp(`${target}: the gate ran no case`));
  }
});

test('judgeAsan: each required case is required, and only its full name counts', () => {
  for (const target of TARGETS) {
    for (const name of REQUIRED_CASES[target]) {
      const listed = { ...REQUIRED_CASES, [target]: REQUIRED_CASES[target].map((c) => (c === name ? `${c}Status` : c)) };
      assertFails({ listed }, new RegExp(`${target}: the filter selects no ${name}$`));
    }
  }
});

test('judgeAsan: a red gate is red by its last line or its exit code', () => {
  assertFails({ gate: { exitCode: 0, lastLine: 'GATE RED 1 problem line(s) above' } }, /GATE RED 1 problem/);
  for (const exitCode of [1, null]) {
    assertFails({ gate: { exitCode, lastLine: greenLine(COUNTS) } }, new RegExp(`exit ${exitCode}`));
  }
});

test('judgeAsan: a changed seed is red, and so is a run without a shard log', () => {
  assertFails({ seedUnchanged: false }, /settings: .*update_state\.json/);
  assertFails({ logs: [] }, /no shard log/);
});

// ---- the tree ---------------------------------------------------------------------------------------------------------

test('treeProblems: each switch must hold the configured value; a missing one is a problem', () => {
  assert.deepEqual(treeProblems(CACHE.join('\n')), []);
  for (const line of CACHE) {
    const [, name, value] = /^(\w+):BOOL=(\w+)$/.exec(line);
    const problems = treeProblems(cacheWith(name, value === 'ON' ? 'OFF' : 'ON'));
    assert.equal(problems.length, 1);
    assert.match(problems[0], new RegExp(`${name} .*required is ${value}`));
  }
  assert.equal(treeProblems('').length, CACHE.length);
});

test('the configure command sets the five switches in build-asan', () => {
  assert.equal(CONFIGURE_ARGS[CONFIGURE_ARGS.indexOf('-B') + 1], 'build-asan');
  assert.deepEqual(CONFIGURE_ARGS.filter((a) => a.startsWith('-D')), CACHE.map((l) => `-D${l.replace(':BOOL', '')}`));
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
  assert.match(run.lastLine, new RegExp(`^lane-a17: PASS ${CASES} cases, 0 reports`));
  assert.deepEqual([run.record.head, run.record.phaseBase, run.record.passed], [HEAD, BASE, true]);
  assert.equal(run.record.lastLine, run.lastLine);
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
    assert.match(run.lastLine, /^lane-a17: refused: /);
    assert.equal(run.record, null);
    assert.ok(!run.calls.includes('clearRecord') && !run.calls.includes('configure'), name);
  }
  assert.match(runMain({ busy: refusals.busy }).lastLine, /busy: cl\.exe \(pid 7\)/);
  const usage = runMain({}, ['--fast']);
  assert.deepEqual([usage.code, usage.calls], [2, []]);
});

test('main: an install switch not OFF, or the option not ON, is exit 2 and nothing is built', () => {
  for (const [name, value] of [['VSTWORK_COPY_TO_VST3_FOLDER', 'ON'], ['VSTWORK_INSTALL_PRESETS', 'ON'],
    ['KRATE_PRESENTATION_API', 'OFF']]) {
    const run = runMain({ cache: () => cacheWith(name, value) });
    assert.equal(run.code, 2, name);
    assert.match(run.lastLine, new RegExp(`^lane-a17: refused: .*${name} is ${value}`));
    assert.ok(!run.calls.includes('build'), name);
    assert.equal(run.record.passed, false); // lane B17 must not take an older record
  }
});

test('main: a switch that the build changed is exit 2, also after a failed build, and no case runs', () => {
  for (const exitCode of [0, 1]) {
    let reads = 0;
    const run = runMain({
      cache: () => (reads++ === 0 ? CACHE.join('\n') : cacheWith('VSTWORK_INSTALL_PRESETS', 'ON')),
      build: () => ({ exitCode }),
    });
    assert.equal(run.code, 2);
    assert.match(run.lastLine, /refused: after the build.*VSTWORK_INSTALL_PRESETS is ON/);
    assert.ok(!run.calls.includes('runCases'));
    assert.equal(run.record.passed, false);
  }
});

test('main: a failed step or a red verdict is exit 1 with a record that did not pass', () => {
  const reds = {
    configure: [() => ({ exitCode: 1 }), /configure/],
    project: [() => '', /no \/Zi/],
    runtimeDir: [() => { throw new Error('clang_rt missing'); }, /clang_rt missing/],
    build: [() => ({ exitCode: null }), /build/],
    runCases: [() => cleanRun({ logs: [{ name: 'a.log', text: REPORT }] }), /ERROR: AddressSanitizer/],
  };
  for (const [name, [step, pattern]] of Object.entries(reds)) {
    const run = runMain({ [name]: step });
    assert.equal(run.code, 1, name);
    assert.match(run.lastLine, /^lane-a17: FAIL /);
    assert.match(run.lastLine, pattern);
    assert.equal(run.record.passed, false);
  }
});

test('main: the build gets the ASan runtime on PATH and a bounded /MP; the cases get the same PATH and the base', () => {
  let buildEnv;
  let caseArgs;
  runMain({
    build: (env) => { buildEnv = env; return { exitCode: 0 }; },
    runCases: (...args) => { caseArgs = args; return cleanRun(); },
  });
  const pathOf = (env) => Object.entries(env).find(([key]) => key.toUpperCase() === 'PATH')[1];
  assert.equal(buildEnv._CL_, '/MP6');
  assert.ok(pathOf(buildEnv).startsWith('C:\\cl;'));
  assert.ok(pathOf(caseArgs[0]).startsWith('C:\\cl;'));
  assert.equal(caseArgs[1], BASE);
});
