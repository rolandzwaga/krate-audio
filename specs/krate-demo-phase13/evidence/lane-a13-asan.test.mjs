// Tests for lane-a13-asan.mjs, lane A13 (specs/krate-demo-phase13 tasks.md T045; plan §10 row A13; SC-028).
// Run: node --test specs/krate-demo-phase13/evidence/lane-a13-asan.test.mjs
// Nothing here configures, builds or runs a test executable: every input of the checked functions is made up.
import assert from 'node:assert/strict';
import test from 'node:test';

import {
  asanEnv, BUILD_ARGS, CONFIGURE_ARGS, FILTER, gateArgs, judgeAsan, missingCacheLines, releaseHasDebugInfo,
} from './lane-a13-asan.mjs';

const REQUIRED = [
  'Seraphis_PresentationLifecycle',
  'Seraphis_PresentationDestroyDuringRequests',
  'Seraphis_PresentationTwoEditors',
  'Seraphis_PresentationPresetBrowserNested',
];
const green = (cases) => `GATE GREEN seraphis_tests cases=${cases} assertions=900 wall=50.0s workers=7 logs=F:/tmp/x`;

// A run that passes; each test changes one thing.
const run = (changes = {}) => ({
  listed: REQUIRED,
  gateExit: 0,
  gateLine: green(REQUIRED.length),
  logs: [{ name: 'seraphis_tests-0.log', text: 'All tests passed (900 assertions in 4 test cases)\n' }],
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
  assert.deepEqual(judgeAsan(run()), { passed: true, failures: [], cases: 4, reports: [] });
  const more = [...REQUIRED, 'Seraphis_PresentationSomethingElse'];
  assert.equal(judgeAsan(run({ listed: more, gateLine: green(5) })).passed, true);
});

test('judgeAsan: one AddressSanitizer line fails, also under a green gate, and is located', () => {
  const report = '==1234==ERROR: AddressSanitizer: heap-use-after-free on address 0x12';
  const logs = [...run().logs, { name: 'seraphis_tests-1.log', text: `first\r\n${report}\r\n` }];
  assertFails({ logs }, /1 "ERROR: AddressSanitizer" line.*seraphis_tests-1\.log:2/);
  assert.deepEqual(judgeAsan(run({ logs })).reports, [{ log: 'seraphis_tests-1.log', line: 2, text: report }]);
});

test('judgeAsan: a case count other than the listed one fails', () => {
  assertFails({ gateLine: green(3) }, /ran 3 case\(s\), .* lists 4/);
  assertFails({ gateLine: green(5) }, /ran 5 case\(s\), .* lists 4/);
  assertFails({ gateLine: 'GATE GREEN nothing to run: no case is affected' }, /ran no case/);
  assertFails({ gateLine: green(4).replace('seraphis_tests', 'profundum_tests') }, /ran no case/);
});

test('judgeAsan: each required case is required', () => {
  for (const name of REQUIRED) {
    assertFails({ listed: REQUIRED.filter((c) => c !== name), gateLine: green(3) }, new RegExp(`no ${name} case`));
  }
  assert.equal(judgeAsan(run({ listed: [], gateLine: green(0) })).failures.length, REQUIRED.length);
});

test('judgeAsan: a required case may be split with a suffix; a longer word is another case', () => {
  const renamed = (name) => REQUIRED.map((c) => (c === 'Seraphis_PresentationLifecycle' ? name : c));
  assert.equal(judgeAsan(run({ listed: renamed('Seraphis_PresentationLifecycle_ZoomMenu') })).passed, true);
  assertFails({ listed: renamed('Seraphis_PresentationLifecycleStatus') }, /no Seraphis_PresentationLifecycle case/);
});

test('judgeAsan: a red gate fails, by its last line or by its exit code', () => {
  assertFails({ gateExit: 1, gateLine: 'GATE RED 1 problem line(s) above | seraphis_tests cases=4 assertions=9' },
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

test('missingCacheLines: a cache with an install switch ON fails, and so does any other wrong switch', () => {
  const cache = ['ENABLE_ASAN:BOOL=ON', 'KRATE_PRESENTATION_API:BOOL=ON', 'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF',
    'VSTWORK_INSTALL_PRESETS:BOOL=OFF', 'VSTWORK_BUILD_TESTS:BOOL=ON'];
  assert.deepEqual(missingCacheLines(cache.join('\r\n')), []);
  for (const line of cache) {
    const flipped = line.endsWith('=ON') ? line.replace('=ON', '=OFF') : line.replace('=OFF', '=ON');
    assert.deepEqual(missingCacheLines(cache.join('\n').replace(line, flipped)), [line]);
  }
  assert.equal(missingCacheLines('').length, cache.length);
});

test('releaseHasDebugInfo: reads the Release block only', () => {
  const block = (config, format) => `<ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='${config}|x64'">
    <ClCompile>${format ? `<DebugInformationFormat>${format}</DebugInformationFormat>` : ''}</ClCompile>
  </ItemDefinitionGroup>\n`;
  assert.equal(releaseHasDebugInfo(block('Debug', 'ProgramDatabase') + block('Release', 'ProgramDatabase')), true);
  assert.equal(releaseHasDebugInfo(block('Debug', 'ProgramDatabase') + block('Release', '')), false);
});

test('asanEnv: the runtime directory is first on PATH, no ASAN_OPTIONS, and the input is not changed', () => {
  const base = { Path: 'C:\\old', ASAN_OPTIONS: 'log_path=x', OTHER: '1' };
  assert.deepEqual(asanEnv('C:\\cl', base), { Path: 'C:\\cl;C:\\old', OTHER: '1' });
  assert.deepEqual(base, { Path: 'C:\\old', ASAN_OPTIONS: 'log_path=x', OTHER: '1' });
});

test('the commands: installs OFF, a capped Release build, a scoped and shared gate', () => {
  for (const arg of ['Visual Studio 17 2022', '-DENABLE_ASAN=ON', '-DKRATE_PRESENTATION_API=ON',
    '-DVSTWORK_COPY_TO_VST3_FOLDER=OFF', '-DVSTWORK_INSTALL_PRESETS=OFF']) {
    assert.ok(CONFIGURE_ARGS.includes(arg), arg);
  }
  assert.equal(CONFIGURE_ARGS[CONFIGURE_ARGS.indexOf('-B') + 1], 'build-asan');
  assert.equal(BUILD_ARGS.join(' '), '--build build-asan --config Release --target seraphis_tests -- -m:2 /nr:false');
  assert.equal(FILTER, '[presentation][lifecycle]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]');
  const gate = gateArgs('abc1234').join(' ');
  assert.match(gate, /^tools\/run-gate\.js --share 4 --base abc1234 --bin build-asan\/bin\/Release /);
  assert.ok(gate.includes(`--filter ${FILTER} `));
  assert.ok(gate.endsWith(' seraphis_tests'));
});
