// Tests for lane-a23-asan.mjs, lane A23 (specs/krate-demo-phase23 tasks.md T053; plan 10 row A23; SC-038).
// Run: node --test specs/krate-demo-phase23/evidence/lane-a23-asan.test.mjs
// Nothing here configures, builds or runs a test executable, and no record is written: every seam of main() is planted.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { REQUIRED_CASES as A17_CASES } from '../../krate-demo-phase17/evidence/lane-a17-asan.mjs';
import { FILTERS, gateArgs, judgeAsan, main, ranCases, REQUIRED_CASES } from './lane-a23-asan.mjs';

const REPO = path.resolve(import.meta.dirname, '..', '..', '..');
const HEAD = '0123456789abcdef0123456789abcdef01234567';
const BASE = 'f'.repeat(40);
const TARGETS = ['profundum_tests', 'seraphis_tests', 'krate_demo_fixture_tests'];
const TEST_FOLDERS = {
  profundum_tests: 'plugins/profundum/tests',
  seraphis_tests: 'plugins/seraphis/tests',
  krate_demo_fixture_tests: 'apps/krate-demo/fixture-plugin/tests',
};
const EXCLUDED = '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]';
const REPORT = '==1234==ERROR: AddressSanitizer: heap-use-after-free on address 0x12';
const GREEN = 'GATE GREEN profundum_tests cases=1 assertions=9 wall=50.0s';

const CACHE = ['ENABLE_ASAN:BOOL=ON', 'KRATE_PRESENTATION_API:BOOL=ON', 'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF',
  'VSTWORK_INSTALL_PRESETS:BOOL=OFF', 'VSTWORK_BUILD_TESTS:BOOL=ON'];
const INSTALLS = ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];
const cacheWith = (name, value) => CACHE.map((l) => (l.startsWith(`${name}:`) ? `${name}:BOOL=${value}` : l)).join('\r\n');
const RELEASE_ZI = `<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'">
  <ClCompile><DebugInformationFormat>ProgramDatabase</DebugInformationFormat></ClCompile></ItemDefinitionGroup>`;

// A run that passes; each test changes one thing.
const cleanRun = (changes = {}) => ({
  listed: { ...REQUIRED_CASES },
  ran: { ...REQUIRED_CASES },
  gate: { exitCode: 0, lastLine: GREEN },
  logs: [{ name: 'profundum_tests-0.log', text: 'All tests passed (9 assertions in 1 test case)\n' }],
  seedUnchanged: true,
  ...changes,
});

// Exactly the one named part of the verdict is red, with one problem that matches.
function assertRed(changes, id, pattern) {
  const red = Object.entries(judgeAsan(cleanRun(changes))).filter(([, problems]) => problems.length > 0);
  assert.deepEqual(red.map(([name]) => name), [id]);
  assert.equal(red[0][1].length, 1, red[0][1].join(' | '));
  assert.match(red[0][1][0], pattern);
}

// main() with every seam planted. -> { code, lastLine, calls, record }; record is null when none was written.
function runMain(changes = {}, argv = []) {
  const calls = [];
  const lines = [];
  let record = null;
  const planted = {
    busy: () => null,
    committed: () => {},
    cmake: () => {},
    head: () => HEAD,
    base: () => BASE,
    cache: () => CACHE.join('\r\n'),
    clearRecord: () => {},
    configure: () => ({ exitCode: 0 }),
    project: () => RELEASE_ZI,
    runtimeDir: () => 'C:\\cl',
    build: () => ({ exitCode: 0 }),
    binaries: () => ({}),
    runCases: () => cleanRun(),
    save: (value) => { record = value; },
    ...changes,
  };
  const seams = Object.fromEntries(Object.entries(planted).map(([name, seam]) => [name, (...args) => {
    calls.push(name);
    return seam(...args);
  }]));
  const code = main(argv, { ...seams, say: (line) => lines.push(line) });
  return { code, lastLine: lines.at(-1), calls, record };
}

// ---- the cases and the filters ----------------------------------------------------------------------------------------

test('the required cases are those of lane A17 and the ones of plan 10, by name', () => {
  const added = ['HighlightLook', 'HighlightMeasureStyles', 'PresentationSchemaRevision', 'HighlightLookSeveral',
    'HighlightLookPartialRedraw', 'HighlightLookCleanEnd'];
  assert.deepEqual(REQUIRED_CASES, {
    profundum_tests: [...A17_CASES.profundum_tests, ...added.map((name) => `Profundum_${name}`)],
    seraphis_tests: [...A17_CASES.seraphis_tests, ...added.map((name) => `Seraphis_${name}`)],
    krate_demo_fixture_tests: [...A17_CASES.krate_demo_fixture_tests, 'KrateDemoFixture_ConformanceNegatives_Behaviour',
      'KrateDemoFixture_MeasureStyles'],
  });
  for (const [target, name] of [['profundum_tests', 'Profundum_PresentationConformance'],
    ['seraphis_tests', 'Seraphis_PresentationConformance'],
    ['krate_demo_fixture_tests', 'KrateDemoFixture_PresentationConformance']]) {
    assert.ok(REQUIRED_CASES[target].includes(name), name);
  }
});

test('each required case exists in a source file of its test program', () => {
  for (const target of TARGETS) {
    const folder = path.join(REPO, TEST_FOLDERS[target]);
    const sources = fs.readdirSync(folder, { recursive: true }).filter((file) => file.endsWith('.cpp'))
      .map((file) => fs.readFileSync(path.join(folder, file), 'utf8'));
    const missing = REQUIRED_CASES[target]
      .filter((name) => !sources.some((text) => new RegExp(`^\\s*TEST_CASE\\(\\s*"${name}"`, 'm').test(text)));
    assert.deepEqual(missing, [], target);
  }
});

test('the filters are those of plan 10, each term with the exclusions', () => {
  const plugin = (name) => ['[presentation][lifecycle]', '[presentation][conformance]', '[highlight-look]',
    `"${name}_PresentationSchemaRevision"`].map((term) => `${term}${EXCLUDED}`).join(',');
  assert.deepEqual(FILTERS, {
    profundum_tests: plugin('Profundum'),
    seraphis_tests: plugin('Seraphis'),
    krate_demo_fixture_tests: ['[krate-demo][lifecycle]', '"KrateDemoFixture_PresentationConformance"',
      '"KrateDemoFixture_ConformanceNegatives_Behaviour"', '"KrateDemoFixture_MeasureStyles"']
      .map((term) => `${term}${EXCLUDED}`).join(','),
  });
  // In a name without quotes Catch2 takes the "~" that follows as part of the name, and the term then selects nothing.
  for (const filter of Object.values(FILTERS)) assert.doesNotMatch(filter, /\w~/);
});

test('the gate takes every term once, the phase base, a share, the ASan tree and a list of the cases that ran', () => {
  const args = gateArgs(BASE);
  const valueOf = (option) => args[args.indexOf(option) + 1];
  assert.equal(args[0], 'tools/run-gate.js');
  assert.equal(valueOf('--share'), '4');
  assert.equal(valueOf('--base'), BASE);
  assert.equal(valueOf('--bin'), 'build-asan/bin/Release');
  assert.match(valueOf('--case-times'), /^specs\/krate-demo-phase23\/evidence\/records\/lane-a23\//);
  assert.match(valueOf('--out'), /^F:\/tmp\/krate-demo-phase23\//);
  assert.deepEqual(args.slice(-3), TARGETS);
  const terms = valueOf('--filter').split(',');
  assert.equal(new Set(terms).size, terms.length);
  assert.deepEqual(new Set(terms), new Set(Object.values(FILTERS).flatMap((f) => f.split(','))));
});

test('ranCases: the names of the gate\'s list by program, also when one has none', () => {
  const tsv = 'exe\tcase\tseconds\nseraphis_tests\tSeraphis_A\t2.000\nprofundum_tests\tProfundum_B\t1.000\n'
    + 'seraphis_tests\tSeraphis_C\t0.100\n';
  assert.deepEqual(ranCases(tsv),
    { profundum_tests: ['Profundum_B'], seraphis_tests: ['Seraphis_A', 'Seraphis_C'], krate_demo_fixture_tests: [] });
});

// ---- the verdict ------------------------------------------------------------------------------------------------------

test('judgeAsan: a green gate that ran every listed case, without a report, passes', () => {
  assert.deepEqual(judgeAsan(cleanRun()), { selected: [], gate: [], ran: [], reports: [], settings: [] });
});

test('judgeAsan: a required case that the filter does not select is red, and only its full name counts', () => {
  for (const target of TARGETS) {
    for (const name of REQUIRED_CASES[target]) {
      const other = { ...REQUIRED_CASES, [target]: REQUIRED_CASES[target].map((c) => (c === name ? `${c}Status` : c)) };
      assertRed({ listed: other, ran: other }, 'selected', new RegExp(`^${target}: .* ${name}$`));
    }
  }
});

test('judgeAsan: a run without one of the listed cases is red, also under a green gate', () => {
  for (const target of TARGETS) {
    for (const name of REQUIRED_CASES[target]) {
      const ran = { ...REQUIRED_CASES, [target]: REQUIRED_CASES[target].filter((c) => c !== name) };
      assertRed({ ran }, 'ran', new RegExp(`^${target}: .* ${name}$`));
    }
  }
});

test('judgeAsan: one AddressSanitizer line is red, also under a green gate, and is located', () => {
  const logs = [...cleanRun().logs, { name: 'seraphis_tests-1.log', text: `first\r\n${REPORT}\r\n` }];
  assertRed({ logs }, 'reports', /^seraphis_tests-1\.log:2: ==1234==ERROR: AddressSanitizer: heap-use-after-free/);
  assertRed({ logs: [] }, 'reports', /no shard log/);
});

test('judgeAsan: a red shard is red by the gate\'s last line or its exit code', () => {
  assertRed({ gate: { exitCode: 0, lastLine: 'GATE RED 1 problem line(s) above' } }, 'gate', /GATE RED 1 problem/);
  for (const exitCode of [1, null]) assertRed({ gate: { exitCode, lastLine: GREEN } }, 'gate', new RegExp(`exit ${exitCode}`));
});

test('judgeAsan: a changed update seed is red', () => {
  assertRed({ seedUnchanged: false }, 'settings', /update_state\.json/);
});

// ---- the exit codes ---------------------------------------------------------------------------------------------------

test('main: a clean run is exit 0 with the record of a passed lane', () => {
  const run = runMain();
  assert.equal(run.code, 0);
  assert.match(run.lastLine, /^lane-a23: PASS (\d+)\/\1 checks$/);
  assert.deepEqual([run.record.head, run.record.phaseBase, run.record.passed], [HEAD, BASE, true]);
  assert.equal(run.record.lastLine, run.lastLine);
  assert.deepEqual(run.record.ran, REQUIRED_CASES);
});

test('main: a tree that is not configured yet is configured and read afterwards', () => {
  let configured = false;
  const run = runMain({
    cache: () => (configured ? CACHE.join('\n') : null),
    configure: () => { configured = true; return { exitCode: 0 }; },
  });
  assert.equal(run.code, 0);
});

test('main: a refusal before the start is exit 2; nothing is launched and no record is touched', () => {
  const refusals = {
    busy: () => 'cl.exe (pid 7)',
    committed: () => { throw new Error('1 uncommitted source file(s)'); },
    cmake: () => { throw new Error('cmake missing'); },
    base: () => { throw new Error('start record: no line'); },
  };
  for (const [name, seam] of Object.entries(refusals)) {
    const run = runMain({ [name]: seam });
    assert.equal(run.code, 2, name);
    assert.match(run.lastLine, /^lane-a23: refused: /);
    assert.equal(run.record, null);
    assert.ok(!run.calls.includes('clearRecord') && !run.calls.includes('configure'), name);
  }
  assert.match(runMain({ busy: refusals.busy }).lastLine, /busy: cl\.exe \(pid 7\)/);
  const usage = runMain({}, ['--fast']);
  assert.deepEqual([usage.code, usage.calls], [2, []]);
});

test('main: an install switch that is ON is exit 2 before anything is launched or written', () => {
  for (const name of INSTALLS) {
    const run = runMain({ cache: () => cacheWith(name, 'ON') });
    assert.equal(run.code, 2, name);
    assert.match(run.lastLine, new RegExp(`^lane-a23: refused: .*${name} is "ON"`));
    assert.equal(run.record, null);
    assert.ok(!run.calls.includes('clearRecord') && !run.calls.includes('configure'), name);
  }
});

test('main: a wrong switch after the configure is exit 2 and nothing is built', () => {
  for (const [name, value] of [...INSTALLS.map((n) => [n, 'ON']), ['KRATE_PRESENTATION_API', 'OFF'], ['ENABLE_ASAN', 'OFF']]) {
    let reads = 0;
    const run = runMain({ cache: () => (reads++ === 0 ? CACHE.join('\n') : cacheWith(name, value)) });
    assert.equal(run.code, 2, name);
    assert.match(run.lastLine, new RegExp(`^lane-a23: refused: after the configure.*${name} is ${value}`));
    assert.ok(!run.calls.includes('build'), name);
    assert.equal(run.record.passed, false);
  }
});

test('main: a switch that is ON after the build is exit 2, also after a failed build, and no case runs', () => {
  for (const exitCode of [0, 1]) {
    let built = false;
    const run = runMain({
      cache: () => (built ? cacheWith('VSTWORK_INSTALL_PRESETS', 'ON') : CACHE.join('\n')),
      build: () => { built = true; return { exitCode }; },
    });
    assert.equal(run.code, 2);
    assert.match(run.lastLine, /refused: after the build.*VSTWORK_INSTALL_PRESETS is ON/);
    assert.ok(!run.calls.includes('runCases'));
    assert.equal(run.record.passed, false);
  }
});

test('main: a failed step or a red verdict is exit 1, and the last line names the check', () => {
  const reds = {
    configure: [() => ({ exitCode: 1 }), 'configure'],
    project: [() => '', 'debugInfo'],
    runtimeDir: [() => { throw new Error('clang_rt missing'); }, 'build'],
    build: [() => ({ exitCode: null }), 'build'],
    runCases: [() => cleanRun({ logs: [{ name: 'a.log', text: REPORT }] }), 'reports'],
  };
  for (const [name, [seam, id]] of Object.entries(reds)) {
    const run = runMain({ [name]: seam });
    assert.equal(run.code, 1, name);
    assert.match(run.lastLine, new RegExp(`^lane-a23: FAIL ${id}\\b`), name);
    assert.equal(run.record.passed, false);
    assert.equal(run.record.checks.find((c) => !c.pass).id, id);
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
