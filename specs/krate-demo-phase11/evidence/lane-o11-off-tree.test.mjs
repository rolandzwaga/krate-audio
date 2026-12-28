// Tests for lane-o11-off-tree.mjs, lane O11 (specs/krate-demo-phase11 tasks.md T047; plan §7.3 rows SC-022, SC-023, SC-025).
// Run: node --test specs/krate-demo-phase11/evidence/lane-o11-off-tree.test.mjs
// Nothing here builds or runs a test executable: every input of the checked functions is made up.
import assert from 'node:assert/strict';
import test from 'node:test';

import { BUILD_ARGS, caseNames, FILTER, gateArgs, judgeOffTree } from './lane-o11-off-tree.mjs';

const CASES = [
  'Profundum_PresetStatePaths',
  'Profundum_ProcessAllocatesNothing',
  'Profundum_CommittedPresetTreeMatches',
  'Profundum_Editor_PageSwitch',
];
const GREEN = 'GATE GREEN profundum_tests cases=4 assertions=900 wall=90.0s workers=7 logs=F:/tmp/x';

// A run that passes; each test changes one thing.
const run = (changes = {}) => ({
  buildLog: '  controller.cpp\r\n  unity_0_cxx.cxx\r\n',
  warningsExit: 0,
  warningsLine: 'check-build-warnings: OK (no warnings in build.log)',
  offCache: 'A:BOOL=ON\r\nKRATE_PRESENTATION_API:BOOL=OFF\r\nZ:BOOL=ON\r\n',
  gateExit: 0,
  gateLine: GREEN,
  gateCases: CASES,
  fingerprintExits: { off: 0, on: 0 },
  compareExit: 0,
  compareLine: 'compare-block-rate-fingerprints: OK - 91 scenarios within the B2 tolerances',
  seedUnchanged: true,
  ...changes,
});

function assertFails(changes, pattern) {
  const verdict = judgeOffTree(run(changes));
  assert.equal(verdict.passed, false);
  assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
  assert.match(verdict.failures[0], pattern);
}

test('judgeOffTree: a run without a finding passes', () => {
  assert.deepEqual(judgeOffTree(run()), { passed: true, failures: [] });
});

test('judgeOffTree: a red gate fails, by its last line or by its exit code', () => {
  assertFails({ gateExit: 1, gateLine: 'GATE RED 1 problem line(s) above | profundum_tests cases=4' }, /GATE RED 1 problem/);
  assertFails({ gateExit: 1 }, /exit 1/);
  assertFails({ gateExit: null }, /exit null/);
});

test('judgeOffTree: a compiler warning fails', () => {
  assertFails({ warningsExit: 1, warningsLine: 'check-build-warnings: FAILED, 2 distinct warning(s).' }, /2 distinct warning/);
  assertFails({ warningsExit: null }, /exit null/);
});

test('judgeOffTree: a build that did not compile the changed controller fails, because its log proves nothing', () => {
  assertFails({ buildLog: '  profundum_core.vcxproj -> F:\\x\\profundum_core.lib\r\n' }, /controller\.cpp/);
  assertFails({ buildLog: '  my_controller.cpp\r\n' }, /controller\.cpp/);
});

test('judgeOffTree: an OFF tree configured ON fails, and so does one that does not hold the option', () => {
  assertFails({ offCache: 'KRATE_PRESENTATION_API:BOOL=ON\r\n' }, /KRATE_PRESENTATION_API:BOOL=OFF/);
  assertFails({ offCache: '' }, /KRATE_PRESENTATION_API:BOOL=OFF/);
});

test('judgeOffTree: each of the three required cases must have run', () => {
  for (const name of CASES.slice(0, 3)) {
    assertFails({ gateCases: CASES.filter((c) => c !== name) }, new RegExp(name));
  }
  assert.equal(judgeOffTree(run({ gateCases: [] })).failures.length, 3);
});

test('judgeOffTree: a compare exit other than 0 fails', () => {
  assertFails({ compareExit: 1, compareLine: '3 row(s) beyond the B2 tolerances' }, /exit 1.*3 row\(s\) beyond/);
  assertFails({ compareExit: 2 }, /exit 2/);
  assertFails({ compareExit: null }, /exit null/);
});

test('judgeOffTree: a failed fingerprint case fails and names its tree, also when the compare passes', () => {
  assertFails({ fingerprintExits: { off: 1, on: 0 } }, /OFF tree \(exit 1\)/);
  assertFails({ fingerprintExits: { off: 0, on: null } }, /ON tree \(exit null\)/);
});

test('judgeOffTree: a changed seed fails', () => {
  assertFails({ seedUnchanged: false }, /settings: .*update_state\.json/);
});

test('caseNames: reads the quoted, escaped names of a run-gate case file', () => {
  assert.deepEqual(caseNames('"Profundum_PresetStatePaths"\n"a\\, b \\"c\\" \\\\d"\n'), ['Profundum_PresetStatePaths', 'a, b "c" \\d']);
  assert.deepEqual(caseNames(''), []);
});

test('the commands: the test target only and capped, the filter of SC-022 from the phase base', () => {
  assert.equal(BUILD_ARGS.join(' '),
    '--build build/windows-x64-release --config Release --target profundum_tests -- -m:2 /nr:false');
  assert.equal(FILTER, '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]');
  const gate = gateArgs('abc1234').join(' ');
  assert.match(gate, /^tools\/run-gate\.js --share 4 --base abc1234 --bin build\/windows-x64-release\/bin\/Release /);
  assert.ok(gate.includes(`--filter ${FILTER} `));
  assert.ok(gate.endsWith(' profundum_tests'));
});
