// Tests for asan-lifecycle.mjs, lane A11 (specs/krate-demo-phase11 tasks.md T046; plan §7.3 row SC-018, PD10).
// Run: node --test specs/krate-demo-phase11/evidence/asan-lifecycle.test.mjs
// Nothing here configures, builds or runs a test executable: every input of the checked functions is made up.
import assert from 'node:assert/strict';
import test from 'node:test';

import {
  BUILD_ARGS, CONFIGURE_ARGS, FILTER, gateArgs, judgeAsan, missingCacheLines, releaseHasDebugInfo,
} from './asan-lifecycle.mjs';

const CASES = [
  'Profundum_PresentationLifecycle',
  'Profundum_PresentationMenuOpenAtClose_RightClick',
  'Profundum_PresentationDestroyDuringRequests',
];
const green = (cases) => `GATE GREEN profundum_tests cases=${cases} assertions=900 wall=50.0s workers=7 logs=F:/tmp/x`;

// A run that passes; each test changes one thing.
const run = (changes = {}) => ({
  listed: CASES,
  gateExit: 0,
  gateLine: green(CASES.length),
  logs: [{ name: 'profundum_tests-0.log', text: 'All tests passed (900 assertions in 3 test cases)\n' }],
  seedUnchanged: true,
  ...changes,
});

function assertFails(changes, pattern) {
  const verdict = judgeAsan(run(changes));
  assert.equal(verdict.passed, false);
  assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
  assert.match(verdict.failures[0], pattern);
}

test('judgeAsan: a green gate with every listed case, no report and an unchanged seed passes', () => {
  assert.deepEqual(judgeAsan(run()), { passed: true, failures: [], cases: 3, reports: [] });
});

test('judgeAsan: one AddressSanitizer line fails, also under a green gate, and is located', () => {
  const report = '==1234==ERROR: AddressSanitizer: heap-use-after-free on address 0x12';
  const logs = [...run().logs, { name: 'profundum_tests-1.log', text: `first\r\n${report}\r\n` }];
  assertFails({ logs }, /1 "ERROR: AddressSanitizer" line.*profundum_tests-1\.log:2/);
  assert.deepEqual(judgeAsan(run({ logs })).reports, [{ log: 'profundum_tests-1.log', line: 2, text: report }]);
});

test('judgeAsan: a case count other than the listed one fails', () => {
  assertFails({ gateLine: green(2) }, /ran 2 case\(s\), .* lists 3/);
  assertFails({ gateLine: green(4) }, /ran 4 case\(s\), .* lists 3/);
  assertFails({ gateLine: 'GATE GREEN nothing to run: no case is affected' }, /ran no case/);
});

test('judgeAsan: a listing without the cases of SC-015 to SC-017 fails', () => {
  assertFails({ listed: CASES.slice(0, 2), gateLine: green(2) }, /Profundum_PresentationDestroyDuringRequests/);
  assert.equal(judgeAsan(run({ listed: [], gateLine: green(0) })).passed, false);
});

test('judgeAsan: a red gate fails, by its last line or by its exit code', () => {
  assertFails({ gateExit: 1, gateLine: 'GATE RED 1 problem line(s) above | profundum_tests cases=3 assertions=9' },
    /GATE RED 1 problem/);
  assertFails({ gateExit: 1 }, /exit 1/);
  assertFails({ gateExit: null }, /exit null/);
});

test('judgeAsan: a changed seed fails', () => {
  assertFails({ seedUnchanged: false }, /settings: .*update_state\.json/);
});

test('judgeAsan: no shard log fails, because nothing was searched', () => {
  assertFails({ logs: [] }, /no shard log/);
});

test('missingCacheLines: names each required line the cache does not hold exactly', () => {
  const cache = ['ENABLE_ASAN:BOOL=ON', 'KRATE_PRESENTATION_API:BOOL=ON', 'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF',
    'VSTWORK_INSTALL_PRESETS:BOOL=OFF', 'VSTWORK_BUILD_TESTS:BOOL=ON'];
  assert.deepEqual(missingCacheLines(cache.join('\r\n')), []);
  const installs = cache.join('\n').replace('VSTWORK_INSTALL_PRESETS:BOOL=OFF', 'VSTWORK_INSTALL_PRESETS:BOOL=ON');
  assert.deepEqual(missingCacheLines(installs), ['VSTWORK_INSTALL_PRESETS:BOOL=OFF']);
  assert.equal(missingCacheLines('').length, cache.length);
});

test('releaseHasDebugInfo: reads the Release block only', () => {
  const block = (config, format) => `<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='${config}|x64'">
    <ClCompile>${format ? `<DebugInformationFormat>${format}</DebugInformationFormat>` : ''}</ClCompile>
  </ItemDefinitionGroup>\n`;
  assert.equal(releaseHasDebugInfo(block('Debug', 'ProgramDatabase') + block('Release', 'ProgramDatabase')), true);
  assert.equal(releaseHasDebugInfo(block('Debug', 'ProgramDatabase') + block('Release', '')), false);
  assert.equal(releaseHasDebugInfo(block('Debug', 'ProgramDatabase')), false);
});

test('the commands: installs OFF, a capped Release build, a scoped and shared gate', () => {
  for (const arg of ['-DENABLE_ASAN=ON', '-DKRATE_PRESENTATION_API=ON', '-DVSTWORK_COPY_TO_VST3_FOLDER=OFF',
    '-DVSTWORK_INSTALL_PRESETS=OFF']) {
    assert.ok(CONFIGURE_ARGS.includes(arg), arg);
  }
  assert.equal(BUILD_ARGS.join(' '), '--build build-asan --config Release --target profundum_tests -- -m:2 /nr:false');
  assert.equal(FILTER, '[presentation][lifecycle]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]');
  const gate = gateArgs('abc1234').join(' ');
  assert.match(gate, /^tools\/run-gate\.js --share 4 --base abc1234 --bin build-asan\/bin\/Release /);
  assert.ok(gate.includes(`--filter ${FILTER} `));
  assert.ok(gate.endsWith(' profundum_tests'));
});
