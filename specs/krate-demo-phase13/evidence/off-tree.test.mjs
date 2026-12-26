// Tests for off-tree.mjs, lane O13 (specs/krate-demo-phase13 tasks.md T049; plan §7.3; SC-032, SC-033, SC-035).
// Run: node --test specs/krate-demo-phase13/evidence/off-tree.test.mjs
// Nothing here builds, deletes or runs a test executable: every input of the checked functions is made up.
import assert from 'node:assert/strict';
import path from 'node:path';
import test from 'node:test';

import { REPO_ROOT } from './lane-common.mjs';
import {
  buildArgs, FILTER, fingerprintArgs, gateArgs, judgeO13, main, OBJECT_FOLDERS, objectFolderPath, shardCaseFiles,
  switchProblems, TREES,
} from './off-tree.mjs';

const CASES = ['Seraphis_PresetStatePaths', 'Seraphis_ProcessAllocatesNothing', 'Seraphis_DrawerTab_ClickOpensACollapsedDrawer'];
const GREEN = 'GATE GREEN seraphis_tests cases=3 assertions=900 wall=90.0s workers=7 logs=F:/tmp/x';

const goodTree = (changed = {}) => ({
  build: { exitCode: 0 },
  buildLog: '  controller.cpp\r\n  unity_0_cxx.cxx\r\n',
  warnings: { exitCode: 0, lastLine: 'check-build-warnings: OK (no warnings in build.log)' },
  switchProblems: [],
  gate: { exitCode: 0, lastLine: GREEN },
  gateCases: CASES,
  fingerprint: { exitCode: 0, lastLine: 'All tests passed (900 assertions in 1 test case)' },
  ...changed,
});
const good = (changed = {}) => ({
  trees: { off: goodTree(), on: goodTree() },
  compare: { exitCode: 0, lastLine: 'compare-block-rate-fingerprints: OK - 80 scenarios within the B2 tolerances' },
  ...changed,
});

// The change fails in either tree, with exactly one failure that names the tree and matches.
function assertTreeFails(changed, pattern) {
  for (const key of ['off', 'on']) {
    const run = good();
    run.trees[key] = goodTree(changed);
    const verdict = judgeO13(run);
    assert.equal(verdict.passed, false);
    assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
    assert.match(verdict.failures[0], new RegExp(`^${key.toUpperCase()} tree: `));
    assert.match(verdict.failures[0], pattern);
  }
}

test('judgeO13: every result as required passes', () => {
  assert.deepEqual(judgeO13(good()), { passed: true, failures: [] });
});

test('judgeO13: a build log without controller.cpp fails, because it proves no absence of warnings', () => {
  assertTreeFails({ buildLog: '  seraphis_core.vcxproj -> F:\\x\\seraphis_core.lib\r\n' }, /controller\.cpp/);
  assertTreeFails({ buildLog: '  edit_sub_controller.cpp\r\n' }, /controller\.cpp/);
});

test('judgeO13: a compiler warning, or a check that did not end, fails', () => {
  assertTreeFails({ warnings: { exitCode: 1, lastLine: 'FAILED, 2 distinct warning(s).' } }, /exit 1.*2 distinct warning/);
  assertTreeFails({ warnings: { exitCode: null, lastLine: '' } }, /warnings.*exit null/);
});

test('judgeO13: a red gate fails, by its last line or by its exit code', () => {
  assertTreeFails({ gate: { exitCode: 1, lastLine: 'GATE RED 1 problem line(s) above' } }, /GATE RED 1 problem/);
  assertTreeFails({ gate: { exitCode: 1, lastLine: GREEN } }, /gate \(exit 1\)/);
  assertTreeFails({ gate: { exitCode: null, lastLine: '' } }, /gate \(exit null\)/);
  assertTreeFails({ gate: { exitCode: 1, lastLine: 'GATE RED settings: the seeded update_state.json changed' } }, /settings/);
});

test('judgeO13: a green gate with 0 cases fails', () => {
  assertTreeFails({ gate: { exitCode: 0, lastLine: 'GATE GREEN seraphis_tests cases=0 assertions=0 wall=1.0s' } }, /ran no case/);
  assertTreeFails({ gate: { exitCode: 0, lastLine: 'GATE GREEN nothing to run: no case is affected (seraphis_tests skipped)' } },
    /ran no case/);
});

test('judgeO13: each of the two named cases must be in the shards of each tree', () => {
  for (const name of CASES.slice(0, 2)) {
    assertTreeFails({ gateCases: CASES.filter((c) => c !== name) }, new RegExp(`did not run ${name}`));
    assertTreeFails({ gateCases: CASES.map((c) => (c === name ? `${c}_Other` : c)) }, new RegExp(`did not run ${name}`));
  }
});

test('judgeO13: a switch changed by the build fails', () => {
  assertTreeFails({ switchProblems: ['VSTWORK_INSTALL_PRESETS is ON'] }, /VSTWORK_INSTALL_PRESETS is ON/);
});

test('judgeO13: a failed fingerprint case fails once, without a second failure for the compare that did not run', () => {
  const red = { exitCode: 4, lastLine: 'No tests ran' };
  const run = good({ compare: null });
  run.trees.on = goodTree({ fingerprint: red });
  assert.deepEqual(judgeO13(run).failures,
    ['ON tree: Seraphis_BlockRate_ReferenceFingerprint (exit 4): No tests ran']);
});

test('judgeO13: a compare exit other than 0 fails, and so does a compare that did not run', () => {
  for (const exitCode of [1, 2, null]) {
    const { failures } = judgeO13(good({ compare: { exitCode, lastLine: '3 row(s) beyond the B2 tolerances' } }));
    assert.equal(failures.length, 1);
    assert.match(failures[0], new RegExp(`fingerprints OFF against ON \\(exit ${exitCode}\\): 3 row`));
  }
  assert.match(judgeO13(good({ compare: null })).failures.join(), /fingerprints OFF against ON: did not run/);
});

test('judgeO13: after a red build only the build of that tree is reported, and the other tree is still judged', () => {
  const run = good({ compare: null });
  run.trees.off = { build: { exitCode: 1 }, switchProblems: [] };
  assert.deepEqual(judgeO13(run).failures, ['OFF tree: build (exit 1)']);
  run.trees.on = goodTree({ gateCases: [] });
  assert.equal(judgeO13(run).failures.length, 3);
});

test('switchProblems: the OFF tree must say OFF, the ON tree ON with both installs OFF; anything else is refused', () => {
  const required = {
    off: { KRATE_PRESENTATION_API: 'OFF' },
    on: { KRATE_PRESENTATION_API: 'ON', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF' },
  };
  const cache = (values) => Object.entries(values).filter(([, v]) => v !== null).map(([n, v]) => `${n}:BOOL=${v}`).join('\r\n');
  for (const [key, switches] of Object.entries(required)) {
    assert.deepEqual(switchProblems(key, cache(switches)), []);
    for (const [name, wanted] of Object.entries(switches)) {
      for (const value of [wanted === 'ON' ? 'OFF' : 'ON', null]) {
        const problems = switchProblems(key, cache({ ...switches, [name]: value }));
        assert.equal(problems.length, 1);
        assert.match(problems[0], new RegExp(`^${name} is ${value ?? 'not set'} in ${TREES[key].dir}, required is ${wanted}$`));
      }
    }
  }
  // The install switches of the OFF tree are ON on this machine; no bundle target is built there.
  assert.deepEqual(switchProblems('off', cache({ ...required.off, VSTWORK_INSTALL_PRESETS: 'ON' })), []);
});

test('objectFolderPath: only the two object folders of the two trees', () => {
  assert.deepEqual(OBJECT_FOLDERS, [
    'plugins/seraphis/seraphis_core.dir/Release', 'plugins/seraphis/tests/seraphis_tests.dir/Release',
  ]);
  for (const { dir } of Object.values(TREES)) {
    for (const folder of OBJECT_FOLDERS) {
      assert.equal(objectFolderPath(dir, folder), path.resolve(REPO_ROOT, dir, folder));
    }
    for (const folder of [
      '', '.', '..', '../..', 'plugins/seraphis', 'plugins/seraphis/tests', 'plugins/seraphis/Seraphis.dir/Release',
      'plugins/profundum/profundum_core.dir/Release', `${OBJECT_FOLDERS[0]}/..`, `${OBJECT_FOLDERS[0]}/../../../..`,
      `${OBJECT_FOLDERS[0]}2`, '../../plugins/seraphis/src', 'C:/Windows',
    ]) {
      assert.throws(() => objectFolderPath(dir, folder), /not an object folder/, folder);
    }
  }
  for (const tree of ['', '.', 'build', 'build-asan', 'build/windows-ninja', `${TREES.off.dir}/..`]) {
    assert.throws(() => objectFolderPath(tree, OBJECT_FOLDERS[0]), /not an object folder/, tree);
  }
});

test('shardCaseFiles: the lists the shards were given, not the list of the whole pass', () => {
  assert.deepEqual(shardCaseFiles([
    'seraphis_tests-0.cases', 'seraphis_tests-0.log', 'seraphis_tests-12.cases', 'seraphis_tests-all.cases',
    'seraphis_tests-wallclock-0.cases', 'seraphis_tests-wallclock-all.cases', 'shard-times.tsv',
  ]), ['seraphis_tests-0.cases', 'seraphis_tests-12.cases', 'seraphis_tests-wallclock-0.cases']);
});

test('the commands: the test target only and capped; the filter of SC-032 and the fingerprint case behind the profile', () => {
  assert.deepEqual(Object.values(TREES).map((t) => t.dir), ['build/windows-x64-release', 'build/krate-demo-probes']);
  assert.equal(FILTER, '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]');
  for (const [key, { dir }] of Object.entries(TREES)) {
    assert.equal(buildArgs(key).join(' '), `--build ${dir} --config Release --target seraphis_tests -- -m:2 /nr:false`);
    assert.ok(!buildArgs(key).includes('Seraphis'));

    const [wrapper, command, ...gate] = gateArgs(key, 'abc1234');
    assert.equal(wrapper, 'specs/krate-demo-phase13/evidence/test-profile.mjs');
    assert.equal(command, process.execPath);
    assert.deepEqual(gate, ['tools/run-gate.js', '--share', '4', '--base', 'abc1234', '--bin', `${dir}/bin/Release`,
      '--filter', FILTER, '--out', TREES[key].shardLogs, 'seraphis_tests']);

    assert.deepEqual(fingerprintArgs(key), ['specs/krate-demo-phase13/evidence/test-profile.mjs',
      path.resolve(REPO_ROOT, dir, 'bin/Release/seraphis_tests.exe'), 'Seraphis_BlockRate_ReferenceFingerprint']);
  }
  assert.notEqual(TREES.off.shardLogs, TREES.on.shardLogs);
  assert.notEqual(TREES.off.fingerprintDir, TREES.on.fingerprintDir);
});

test('an argument is a usage error: exit 2, nothing started', (t) => {
  t.mock.method(console, 'error', () => {});
  assert.equal(main(['--force']), 2);
});
