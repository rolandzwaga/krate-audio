// Tests for off-tree.mjs, lane O17 (specs/krate-demo-phase17 tasks.md T045; SC-024, SC-025, SC-028's warnings).
// Run: node --test specs/krate-demo-phase17/evidence/off-tree.test.mjs
// Nothing here builds, deletes or runs a test executable: every input of the checked functions is made up.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { abs, REPO_ROOT } from './lane-common.mjs';
import {
  buildTree, compareArgs, FILTER, fingerprintArgs, gateArgs, judgeO17, main, objectFolderPath, ranCases, readSwitches,
  switchProblems, TREES,
} from './off-tree.mjs';

const PROFILE = 'specs/krate-demo-phase17/evidence/test-profile.mjs';
const OFF_TARGETS = ['profundum_tests', 'seraphis_tests', 'shared_tests'];
const ON_TARGETS = [...OFF_TARGETS, 'krate_demo_fixture_tests', 'krate_demo_host_tests'];
const REQUIRED_CASES = [
  'Profundum_PresetStatePaths', 'Seraphis_PresetStatePaths', 'Profundum_ProcessAllocatesNothing',
  'Seraphis_ProcessAllocatesNothing',
];

const green = (key) => `GATE GREEN ${TREES[key].targets.map((t) => `${t} cases=3 assertions=900`).join(' | ')} wall=90.0s `
  + 'workers=7 logs=F:/tmp/x';
const passed = { exitCode: 0, lastLine: 'All tests passed (900 assertions in 1 test case)' };
const equal = { exitCode: 0, lastLine: 'compare-block-rate-fingerprints: OK - 80 scenarios within the B2 tolerances' };

const goodTree = (key, changed = {}) => ({
  switchProblems: [],
  build: { exitCode: 0 },
  buildLog: '  processor.cpp\r\n  controller.cpp\r\n  profundum_core.vcxproj -> F:\\x.lib\r\n  controller.cpp\r\n',
  missingFolders: [],
  warnings: { exitCode: 0, lastLine: 'check-build-warnings: OK (no warnings in build.log)' },
  gate: { exitCode: 0, lastLine: green(key) },
  gateCases: [...REQUIRED_CASES, 'Seraphis_ProcessorBusSetup'],
  fingerprints: { profundum: passed, seraphis: passed },
  ...changed,
});
const good = (changed = {}) => ({
  trees: { off: goodTree('off'), on: goodTree('on') },
  compare: { profundum: equal, seraphis: equal },
  ...changed,
});

// The change fails in either tree, with exactly one failure that names the tree and matches. `changed` is the change, or
// a function that makes it for a tree.
function assertTreeFails(changed, pattern) {
  for (const key of ['off', 'on']) {
    const run = good();
    run.trees[key] = goodTree(key, typeof changed === 'function' ? changed(key) : changed);
    const verdict = judgeO17(run);
    assert.equal(verdict.passed, false);
    assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
    assert.match(verdict.failures[0], new RegExp(`^${key.toUpperCase()} tree: `));
    assert.match(verdict.failures[0], pattern);
  }
}

// ---- (1) the targets --------------------------------------------------------------------------------------------------

test('the targets: three test executables in the OFF tree, two more in the ON tree, and no other word', () => {
  assert.deepEqual(TREES.off.targets, OFF_TARGETS);
  assert.deepEqual(TREES.on.targets, ON_TARGETS);
  // The OFF tree's install switches are ON: a bundle target there would install into the system.
  assert.ok(TREES.off.targets.every((target) => target.endsWith('_tests')));
});

test('the build: those targets only, capped, and nothing configured or set', () => {
  assert.deepEqual(Object.values(TREES).map((t) => t.dir), ['build/windows-x64-release', 'build/krate-demo-probes']);
  for (const [key, targets] of [['off', OFF_TARGETS], ['on', ON_TARGETS]]) {
    const calls = [];
    buildTree(key, (command, args, log, options) => calls.push({ command, args, log, options }));
    assert.equal(calls.length, 1);
    assert.match(calls[0].command, /cmake\.exe$/);
    assert.deepEqual(calls[0].args,
      ['--build', TREES[key].dir, '--config', 'Release', '--target', ...targets, '--', '-m:2', '/nr:false']);
    assert.equal(calls[0].log, `specs/krate-demo-phase17/evidence/records/lane-o17/build-${key}.log`);
    assert.equal(calls[0].options.env._CL_, '/MP6');
  }
});

// ---- (2) the switches -------------------------------------------------------------------------------------------------

const cache = (values) => Object.entries(values).map(([name, value]) => `${name}:BOOL=${value}`).join('\r\n');
const OFF_TREE_SWITCHES = { KRATE_PRESENTATION_API: 'OFF', VSTWORK_COPY_TO_VST3_FOLDER: 'ON', VSTWORK_INSTALL_PRESETS: 'ON' };
const ON_TREE_SWITCHES = { KRATE_PRESENTATION_API: 'ON', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF' };

test('readSwitches: the option and both install switches; null for one that is not set', () => {
  assert.deepEqual(readSwitches(cache(OFF_TREE_SWITCHES)), OFF_TREE_SWITCHES);
  assert.deepEqual(readSwitches('KRATE_PRESENTATION_API:BOOL=off\nOTHER:BOOL=ON\n'),
    { KRATE_PRESENTATION_API: 'OFF', VSTWORK_COPY_TO_VST3_FOLDER: null, VSTWORK_INSTALL_PRESETS: null });
});

test('the OFF tree needs the option OFF; its install switches may have any value, but the build must not change one', () => {
  for (const copy of ['ON', 'OFF']) {
    for (const presets of ['ON', 'OFF']) {
      const found = { ...OFF_TREE_SWITCHES, VSTWORK_COPY_TO_VST3_FOLDER: copy, VSTWORK_INSTALL_PRESETS: presets };
      assert.deepEqual(switchProblems('off', found), []);
      assert.deepEqual(switchProblems('off', found, found), []);
    }
  }
  for (const value of ['ON', null]) {
    assert.deepEqual(switchProblems('off', { ...OFF_TREE_SWITCHES, KRATE_PRESENTATION_API: value }),
      [`KRATE_PRESENTATION_API is ${value ?? 'not set'} in build/windows-x64-release, required is OFF`]);
  }
  for (const name of ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS']) {
    for (const value of ['OFF', null]) {
      assert.deepEqual(switchProblems('off', { ...OFF_TREE_SWITCHES, [name]: value }, OFF_TREE_SWITCHES),
        [`${name} is ${value ?? 'not set'} in build/windows-x64-release, before the build it was ON`]);
    }
  }
});

test('the ON tree needs the option ON and both install switches OFF, before and after the build', () => {
  assert.deepEqual(switchProblems('on', ON_TREE_SWITCHES), []);
  assert.deepEqual(switchProblems('on', ON_TREE_SWITCHES, ON_TREE_SWITCHES), []);
  for (const [name, wanted] of Object.entries(ON_TREE_SWITCHES)) {
    for (const value of [wanted === 'ON' ? 'OFF' : 'ON', null]) {
      const found = { ...ON_TREE_SWITCHES, [name]: value };
      for (const before of [undefined, ON_TREE_SWITCHES, found]) {
        assert.deepEqual(switchProblems('on', found, before),
          [`${name} is ${value ?? 'not set'} in build/krate-demo-probes, required is ${wanted}`]);
      }
    }
  }
});

test('judgeO17: a switch problem after the build fails', () => {
  assertTreeFails({ switchProblems: ['VSTWORK_INSTALL_PRESETS is OFF'] }, /VSTWORK_INSTALL_PRESETS is OFF/);
});

// ---- (3) the object folders -------------------------------------------------------------------------------------------

test('the object folders are those of the changed targets, by full name', () => {
  const both = [
    'plugins/profundum/profundum_core.dir/Release', 'plugins/seraphis/seraphis_core.dir/Release',
    'plugins/profundum/tests/profundum_tests.dir/Release', 'plugins/seraphis/tests/seraphis_tests.dir/Release',
    'plugins/shared/tests/shared_tests.dir/Release',
  ];
  assert.deepEqual(TREES.off.objectFolders, both);
  assert.deepEqual(TREES.on.objectFolders, [
    ...both, 'plugins/shared/krate_presentation_helper.dir/Release',
    'apps/krate-demo/fixture-plugin/krate_demo_fixture_core.dir/Release',
    'apps/krate-demo/fixture-plugin/KrateDemoFixture.dir/Release',
    'apps/krate-demo/fixture-plugin/tests/krate_demo_fixture_tests.dir/Release',
    'apps/krate-demo/host/tests/krate_demo_host_tests.dir/Release',
  ]);
});

test('objectFolderPath: a listed folder below its tree, and never the tree or anything else', () => {
  for (const [key, { dir, objectFolders }] of Object.entries(TREES)) {
    const tree = path.resolve(REPO_ROOT, dir);
    for (const folder of objectFolders) {
      const full = objectFolderPath(key, folder);
      assert.equal(full, path.join(tree, folder));
      assert.ok(full.startsWith(`${tree}${path.sep}`));
    }
    for (const folder of [
      '', '.', '..', '../..', 'plugins/seraphis', 'plugins/seraphis/tests', 'plugins/seraphis/Seraphis.dir/Release',
      'plugins/profundum/Profundum.dir/Release', 'plugins/vorago/vorago_core.dir/Release', `${objectFolders[0]}/..`,
      `${objectFolders[0]}/../../../..`, `${objectFolders[0]}2`, '../../plugins/seraphis/src', 'C:/Windows',
    ]) {
      assert.throws(() => objectFolderPath(key, folder), /not an object folder/, folder);
    }
  }
  assert.throws(() => objectFolderPath('off', 'plugins/shared/krate_presentation_helper.dir/Release'), /not an object folder/);
});

test('judgeO17: an object folder that the build did not make again fails, because its name is no target\'s', () => {
  assertTreeFails({ missingFolders: ['plugins/seraphis/seraphis_core.dir/Release'] }, /seraphis_core\.dir\/Release/);
});

// ---- (4) the gate -----------------------------------------------------------------------------------------------------

test('the gate: SC-024\'s command behind the profile, over every target of the tree', () => {
  assert.equal(FILTER, '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]');
  for (const [key, targets] of [['off', OFF_TARGETS], ['on', ON_TARGETS]]) {
    assert.deepEqual(gateArgs(key, 'abc1234'), [
      PROFILE, process.execPath, 'tools/run-gate.js', '--base', 'abc1234', '--share', '4', '--filter', FILTER,
      '--bin', `${TREES[key].dir}/bin/Release`, '--out', TREES[key].shardLogs,
      '--case-times', `specs/krate-demo-phase17/evidence/records/lane-o17/cases-${key}.tsv`, ...targets,
    ]);
  }
  assert.notEqual(TREES.off.shardLogs, TREES.on.shardLogs);
});

test('ranCases: the case names of the gate\'s list of measured cases, without its heading', () => {
  assert.deepEqual(ranCases('exe\tcase\tseconds\nseraphis_tests\tSeraphis_ProcessorBusSetup\t9.440\n'
    + 'shared_tests\tA name, with a comma\t0.000\n'), ['Seraphis_ProcessorBusSetup', 'A name, with a comma']);
  assert.deepEqual(ranCases('exe\tcase\tseconds\n'), []);
  assert.deepEqual(ranCases(''), []);
});

test('judgeO17: each of the four named cases must have run in each tree', () => {
  for (const name of REQUIRED_CASES) {
    assertTreeFails({ gateCases: REQUIRED_CASES.filter((c) => c !== name) }, new RegExp(`did not run ${name}$`));
    assertTreeFails({ gateCases: REQUIRED_CASES.map((c) => (c === name ? `${c}_Other` : c)) },
      new RegExp(`did not run ${name}$`));
  }
});

test('judgeO17: a red gate fails, by its last line or by its exit code', () => {
  assertTreeFails({ gate: { exitCode: 1, lastLine: 'GATE RED 1 problem line(s) above' } }, /GATE RED 1 problem/);
  assertTreeFails({ gate: { exitCode: 0, lastLine: 'GATE RED 1 problem line(s) above' } }, /GATE RED 1 problem/);
  assertTreeFails((key) => ({ gate: { exitCode: 1, lastLine: green(key) } }), /gate \(exit 1\)/);
  assertTreeFails({ gate: { exitCode: null, lastLine: '' } }, /gate \(exit null\)/);
  assertTreeFails({ gate: { exitCode: 1, lastLine: 'GATE RED settings: the seeded update_state.json changed' } }, /settings/);
});

test('judgeO17: a green gate that ran no case of one target fails', () => {
  for (const target of OFF_TARGETS) {
    assertTreeFails((key) => ({ gate: { exitCode: 0, lastLine: green(key).replace(`${target} cases=3`, `${target} cases=0`) } }),
      new RegExp(`ran no case of ${target}`));
    assertTreeFails((key) => ({ gate: { exitCode: 0, lastLine: green(key).replace(`${target} cases=3 assertions=900`, '') } }),
      new RegExp(`ran no case of ${target}`));
  }
});

// ---- (5) the warnings -------------------------------------------------------------------------------------------------

test('judgeO17: a build log that does not name both controller.cpp files fails', () => {
  const log = (...files) => ({ buildLog: files.map((f) => `  ${f}\r\n`).join('') });
  assertTreeFails(log('seraphis_core.vcxproj -> F:\\x\\seraphis_core.lib'), /controller\.cpp 0 time/);
  assertTreeFails(log('controller.cpp', 'seraphis_core.vcxproj -> F:\\x\\seraphis_core.lib'), /controller\.cpp 1 time/);
  assertTreeFails(log('controller.cpp', 'fixture_controller.cpp', 'edit_sub_controller.cpp'), /controller\.cpp 1 time/);
});

test('judgeO17: a compiler warning, or a check that did not end, fails', () => {
  assertTreeFails({ warnings: { exitCode: 1, lastLine: 'FAILED, 2 distinct warning(s).' } }, /exit 1.*2 distinct warning/);
  assertTreeFails({ warnings: { exitCode: null, lastLine: '' } }, /warnings.*exit null/);
});

test('judgeO17: after a red build only that tree\'s build is reported, and the other tree is still judged', () => {
  const run = good({ compare: { profundum: null, seraphis: null } });
  run.trees.off = { build: { exitCode: 1 }, switchProblems: [] };
  assert.deepEqual(judgeO17(run).failures, ['OFF tree: build (exit 1)']);
  run.trees.on = goodTree('on', { gateCases: [] });
  assert.equal(judgeO17(run).failures.length, 5);
});

// ---- the fingerprints -------------------------------------------------------------------------------------------------

test('the fingerprints: each case by name behind the profile, and each plugin\'s two files compared', () => {
  const cases = { profundum: 'Profundum_BlockRate_ReferenceFingerprint', seraphis: 'Seraphis_BlockRate_ReferenceFingerprint' };
  for (const [plugin, name] of Object.entries(cases)) {
    for (const [key, { dir }] of Object.entries(TREES)) {
      assert.deepEqual(fingerprintArgs(key, plugin),
        [PROFILE, path.resolve(REPO_ROOT, dir, `bin/Release/${plugin}_tests.exe`), name]);
    }
    assert.deepEqual(compareArgs(plugin), ['tools/compare-block-rate-fingerprints.js',
      `${TREES.off.fingerprintDir}/${plugin}-fingerprint.csv`, `${TREES.on.fingerprintDir}/${plugin}-fingerprint.csv`]);
  }
  assert.notEqual(TREES.off.fingerprintDir, TREES.on.fingerprintDir);
});

test('judgeO17: a failed fingerprint case fails once, without a second failure for the compare that did not run', () => {
  const run = good({ compare: { profundum: equal, seraphis: null } });
  run.trees.on = goodTree('on', { fingerprints: { profundum: passed, seraphis: { exitCode: 4, lastLine: 'No tests ran' } } });
  assert.deepEqual(judgeO17(run).failures, ['ON tree: Seraphis_BlockRate_ReferenceFingerprint (exit 4): No tests ran']);
});

test('judgeO17: a compare exit other than 0 fails for either plugin, and so does a compare that did not run', () => {
  for (const plugin of ['profundum', 'seraphis']) {
    for (const exitCode of [1, 2, null]) {
      const { failures } = judgeO17(good({
        compare: { profundum: equal, seraphis: equal, [plugin]: { exitCode, lastLine: '3 row(s) beyond the B2 tolerances' } },
      }));
      assert.equal(failures.length, 1);
      assert.match(failures[0], new RegExp(`^${plugin} fingerprints OFF against ON \\(exit ${exitCode}\\): 3 row`));
    }
    assert.deepEqual(judgeO17(good({ compare: { profundum: equal, seraphis: equal, [plugin]: null } })).failures,
      [`${plugin} fingerprints OFF against ON: did not run`]);
  }
});

test('judgeO17: every result as required passes', () => {
  assert.deepEqual(judgeO17(good()), { passed: true, failures: [] });
});

// ---- (6) refusals: exit 2, nothing started ----------------------------------------------------------------------------

const neverStart = { startLane: () => assert.fail('the lane was started') };

test('an uncommitted file under any compiled path is refused with exit 2', (t) => {
  // The paths git is asked about, which planted output cannot show.
  const helpers = fs.readFileSync(abs('specs/krate-demo-phase17/evidence/lane-common.mjs'), 'utf8');
  assert.deepEqual(/^const SOURCE_PATHS = \[(.*)\];$/m.exec(helpers)[1].split(', ').map((p) => p.slice(1, -1)),
    ['plugins', 'dsp', 'cmake', 'extern', 'tests', 'apps/krate-demo', 'CMakeLists.txt']);

  const log = t.mock.method(console, 'log', () => {});
  for (const file of [
    'plugins/a.cpp', 'dsp/a.h', 'cmake/a.cmake', 'extern/a.c', 'tests/a.h', 'apps/krate-demo/host/src/a.cpp', 'CMakeLists.txt',
  ]) {
    for (const state of [' M', '??']) {
      assert.equal(main([], { ...neverStart, readStatus: () => `${state} ${file}\n` }), 2);
      const said = log.mock.calls.at(-1).arguments[0];
      assert.match(said, /^lane-o17: refused: 1 uncommitted source file/);
      assert.ok(said.endsWith(file), said);
    }
  }
});

test('an argument is a usage error: exit 2, nothing started', (t) => {
  t.mock.method(console, 'error', () => {});
  assert.equal(main(['--force'], neverStart), 2);
});
