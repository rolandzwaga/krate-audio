// Tests for lane-common.mjs (specs/krate-demo-phase17 tasks.md T002).
// Run: node --test specs/krate-demo-phase17/evidence/lane-common.test.mjs
// Works on planted text and on folders of its own below the phase's scratch root. Builds nothing, reads no system folder.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import * as common from './lane-common.mjs';

const SHA = '0123456789abcdef0123456789abcdef01234567';
const OTHER = 'f'.repeat(40);

// A new folder of this test, deleted by its full name afterwards.
function tempFolder(t) {
  fs.mkdirSync(common.SCRATCH_DIR, { recursive: true });
  const dir = fs.mkdtempSync(path.join(common.SCRATCH_DIR, 'lane-common-test-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
}

test('nothing is imported from another phase\'s evidence folder', () => {
  const file = fileURLToPath(new URL('./lane-common.mjs', import.meta.url));
  const specifiers = [...fs.readFileSync(file, 'utf8').matchAll(/(?:\bfrom|\bimport)\s*\(?\s*'([^']+)'/g)].map((m) => m[1]);
  assert.ok(specifiers.length > 0);
  for (const s of specifiers) {
    assert.ok(s.startsWith('node:') || s === '../../../apps/krate-demo/probes/driver/launch-env.mjs', s);
  }
});

test('the paths are this phase\'s', () => {
  assert.equal(common.RECORDS_DIR, 'specs/krate-demo-phase17/evidence/records');
  assert.equal(common.SCRATCH_DIR, 'F:/tmp/krate-demo-phase17');
  assert.equal(common.PHASE_TREE, 'build/krate-demo-probes');
  assert.equal(common.abs('specs/krate-demo-phase17/evidence/lane-common.test.mjs'), fileURLToPath(import.meta.url));
});

// ---- the phase base ---------------------------------------------------------------------------------------------------

test('phaseBase: the hash of the one heading line', () => {
  assert.equal(common.phaseBase(`# Start record\n\n## Phase base: ${SHA}\n\nText.\n`), SHA);
  assert.equal(common.phaseBase(`# Start record\r\n\r\n## Phase base: ${SHA}\r\n`), SHA);
});

test('phaseBase: none, two, a short or a long hash throws', () => {
  const refused = (text, reason) => assert.throws(() => common.phaseBase(text), reason);
  refused('', /no "## Phase base:" line/);
  refused(`The phase base is ${SHA}.\n`, /no "## Phase base:" line/);
  refused(`## Phase base: ${SHA}\n## Phase base: ${OTHER}\n`, /2 "## Phase base:" lines/);
  refused(`## Phase base: ${SHA}\n## Phase base: ${SHA}\n`, /2 "## Phase base:" lines/);
  refused(`## Phase base: ${SHA}\n## Phase base: ${SHA.slice(0, 7)}\n`, /2 "## Phase base:" lines/);
  refused(`## Phase base: ${SHA.slice(0, 39)}\n`, /40/);
  refused(`## Phase base: ${SHA}0\n`, /40/);
  refused('## Phase base:\n', /40/);
});

test('phaseBase: reads this phase\'s start record by default', () => {
  const file = common.abs(`${common.RECORDS_DIR}/start.md`);
  if (fs.existsSync(file)) {
    assert.equal(common.phaseBase(), common.phaseBase(fs.readFileSync(file, 'utf8')));
  } else { // before the start gate (T011) the main loop has not written it
    assert.throws(() => common.phaseBase(), /krate-demo-phase17.evidence.records.start\.md/);
  }
});

// ---- the record of another lane ---------------------------------------------------------------------------------------

test('requireLaneRecord: a passed record of this HEAD is returned', () => {
  const record = { head: SHA, passed: true, lastLine: 'lane-a17: PASS' };
  const read = [];
  assert.equal(common.requireLaneRecord('A17', SHA, (file) => { read.push(file); return record; }), record);
  assert.deepEqual(read, ['specs/krate-demo-phase17/evidence/records/lane-a17/result.json']);
});

test('requireLaneRecord: a missing, a failed and another HEAD\'s record throw and name the lane to run first', () => {
  const refused = (readJson, reason, head = SHA) => assert.throws(() => common.requireLaneRecord('A17', head, readJson), (err) => {
    assert.match(err.message, /run lane A17 first/);
    assert.match(err.message, reason);
    return true;
  });
  refused(() => { throw new Error('ENOENT: no such file'); }, /ENOENT/);
  refused(() => null, /no record/);
  refused(() => ({ head: SHA, passed: false, lastLine: 'lane-a17: FAIL 1 report' }), /did not pass.*FAIL 1 report/);
  refused(() => ({ head: SHA }), /did not pass/);
  refused(() => ({ head: SHA, passed: 'true' }), /did not pass/);
  refused(() => ({ head: OTHER, passed: true }), new RegExp(`${OTHER}.*${SHA}`));
  refused(() => ({ passed: true }), /\(none\)/);
  refused(() => ({ passed: true }), /required is HEAD \(none\)/, null);
});

// ---- the CMake cache --------------------------------------------------------------------------------------------------

test('cacheValue: reads a value and throws when it is absent', () => {
  const cache = '//A comment about X:BOOL=OFF\r\nKRATE_PRESENTATION_API:BOOL=on\r\nCMAKE_BUILD_TYPE:STRING=Release\r\n'
    + 'EMPTY:STRING=\r\nTOOL:FILEPATH=C:/Program Files/a=b.exe\r\nTOOL-ADVANCED:INTERNAL=1\r\n';
  assert.equal(common.cacheValue(cache, 'KRATE_PRESENTATION_API'), 'ON');
  assert.equal(common.cacheValue(cache, 'CMAKE_BUILD_TYPE'), 'Release');
  assert.equal(common.cacheValue(cache, 'EMPTY'), '');
  assert.equal(common.cacheValue(cache, 'TOOL'), 'C:/Program Files/a=b.exe');
  for (const name of ['X', 'KRATE_PRESENTATION', 'PRESENTATION_API']) {
    assert.throws(() => common.cacheValue(cache, name), new RegExp(`${name} is not set`));
  }
});

test('checkInstallsOff: both switches OFF pass; another value, or none, is refused by name', (t) => {
  const file = path.join(tempFolder(t), 'CMakeCache.txt');
  const check = (switches) => {
    fs.writeFileSync(file, Object.entries(switches).map(([name, value]) => `${name}:BOOL=${value}\r\n`).join(''));
    return common.checkInstallsOff(file);
  };
  const off = { VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF' };
  assert.deepEqual(check(off), off);
  for (const name of Object.keys(off)) {
    for (const value of ['ON', '', '0']) assert.throws(() => check({ ...off, [name]: value }), new RegExp(`${name} is .*OFF`));
    const { [name]: _dropped, ...rest } = off;
    assert.throws(() => check(rest), new RegExp(`${name} is not set`));
  }
  fs.rmSync(file);
  assert.throws(() => common.checkInstallsOff(file), /CMakeCache\.txt/);
});

// ---- builds and runs --------------------------------------------------------------------------------------------------

test('cappedBuild: exactly the given targets with -m:2 /nr:false', () => {
  const calls = [];
  const run = (command, args, log, options) => { calls.push({ command, args, log, options }); return { exitCode: 0 }; };
  const env = { _CL_: '/MP6' };
  assert.deepEqual(common.cappedBuild('build/x', ['a_tests', 'b_tests'], 'x.log', { env, run }), { exitCode: 0 });
  assert.equal(calls.length, 1);
  assert.equal(calls[0].command, 'C:/Program Files/CMake/bin/cmake.exe');
  assert.deepEqual(calls[0].args,
    ['--build', 'build/x', '--config', 'Release', '--target', 'a_tests', 'b_tests', '--', '-m:2', '/nr:false']);
  assert.equal(calls[0].log, 'x.log');
  assert.equal(calls[0].options.env, env);
});

test('cappedBuild: whatever would build more than named targets is refused and starts nothing', () => {
  const run = () => assert.fail('started');
  const refused = (targets) => assert.throws(() => common.cappedBuild('build/x', targets, 'x.log', { run }), /target/);
  refused([]); // CMake builds everything without a target
  refused(undefined);
  refused('a_tests');
  for (const all of ['ALL_BUILD', 'all', 'INSTALL', 'install', 'PACKAGE', 'RUN_TESTS']) refused(['a_tests', all]);
  for (const option of ['--', '-m:32', '/m', 'a_tests b_tests', '']) refused(['a_tests', option]);
});

test('runLogged: output in the log, exit code, last line; a program that cannot start has no exit code', (t) => {
  t.mock.method(console, 'log', () => {});
  const dir = tempFolder(t);
  const log = path.join(dir, 'new', 'run.log');
  const run = common.runLogged(process.execPath,
    ['-e', 'console.log("one"); console.error(process.env.PLANTED); process.exitCode = 3'], log, { env: { ...process.env, PLANTED: 'two' } });
  assert.equal(run.exitCode, 3);
  assert.equal(run.error, null);
  assert.equal(run.log, log);
  assert.equal(run.lastLine, 'two');
  assert.equal(typeof run.wallS, 'number');
  assert.deepEqual(fs.readFileSync(log, 'utf8').split(/\r?\n/), ['one', 'two', '']);

  const missing = common.runLogged(path.join(dir, 'no-such-program.exe'), [], log);
  assert.equal(missing.exitCode, null);
  assert.match(missing.error, /ENOENT/);
});

test('warningCheck and bundleCheck give the tools\' own verdicts', (t) => {
  t.mock.method(console, 'log', () => {});
  const dir = tempFolder(t);
  const build = path.join(dir, 'build.log');
  const verdict = (text) => {
    fs.writeFileSync(build, text);
    return common.warningCheck(build, path.join(dir, 'warnings.log')).exitCode;
  };
  assert.equal(verdict('  controller.cpp\n'), 0);
  assert.equal(verdict("F:\\x\\a.cpp(1,2): warning C4100: 'x': unreferenced parameter [F:\\x\\a.vcxproj]\n"), 1);
  assert.equal(common.bundleCheck(path.join(dir, 'None.vst3'), path.join(dir, 'bundle.log')).exitCode, 2);
});

test('exitFailures: a wrong exit code and a step that did not run', () => {
  assert.deepEqual(common.exitFailures('step', { exitCode: 0 }), []);
  assert.deepEqual(common.exitFailures('step', { exitCode: 1 }, 1), []);
  assert.match(common.exitFailures('step', { exitCode: null })[0], /step: exit null, required is 0/);
  assert.match(common.exitFailures('step', null)[0], /step: did not run/);
});

test('hashBinaries: path and SHA-256 of what is there, the rest is missing', (t) => {
  const dir = tempFolder(t);
  const [there, gone] = [path.join(dir, 'a.exe'), path.join(dir, 'b.exe')];
  fs.writeFileSync(there, 'abc');
  assert.deepEqual(common.hashBinaries({ a: there, b: gone }), {
    binaries: { a: { path: there, sha256: 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad' } },
    missing: [gone],
  });
});

test('requireCommittedSources: an uncommitted source file is refused by name', () => {
  assert.doesNotThrow(() => common.requireCommittedSources(() => ''));
  assert.throws(() => common.requireCommittedSources(() => ' M plugins/a.cpp\n?? dsp/b.h\n'),
    /2 uncommitted source file\(s\).*plugins\/a\.cpp, dsp\/b\.h/);
});

// ---- listings ---------------------------------------------------------------------------------------------------------

test('listing and compareListings: identical, then an added, a removed and a changed entry are named', (t) => {
  const dir = tempFolder(t);
  const root = path.join(dir, 'root');
  const put = (name, text) => {
    fs.mkdirSync(path.dirname(path.join(root, name)), { recursive: true });
    fs.writeFileSync(path.join(root, name), text);
  };
  put('A.vst3/kept.txt', 'kept');
  put('A.vst3/removed.txt', 'x');
  put('A.vst3/size.txt', 'x');
  put('A.vst3/time.txt', 'x');
  const roots = [root, path.join(dir, 'absent')];
  const take = (name) => {
    const { file, error } = common.listing(path.join(dir, name), { roots });
    assert.equal(error, null);
    return file;
  };
  const before = take('before.json');
  assert.deepEqual(common.compareListings(before, take('same.json')), { identical: true, lines: ['identical'] });

  fs.rmSync(path.join(root, 'A.vst3/removed.txt'));
  put('A.vst3/size.txt', 'xy');
  fs.utimesSync(path.join(root, 'A.vst3/time.txt'), 1, 1);
  put('B.vst3/added.txt', 'x');
  fs.mkdirSync(roots[1]);
  const { identical, lines } = common.compareListings(before, take('after.json'));
  assert.equal(identical, false);
  const at = (name) => `${root}/${name}`;
  assert.deepEqual([...lines].sort(), [
    `added: ${roots[1]}`, `added: ${at('B.vst3')}`, `added: ${at('B.vst3/added.txt')}`,
    `changed: ${at('A.vst3/size.txt')}`, `changed: ${at('A.vst3/time.txt')}`, `removed: ${at('A.vst3/removed.txt')}`,
  ].sort());
});

test('compareListings: a listing that is missing, of another version or of other folders is never identical', (t) => {
  const dir = tempFolder(t);
  const [a, b] = ['a', 'b'].map((name) => {
    fs.mkdirSync(path.join(dir, name));
    return common.listing(path.join(dir, `${name}.json`), { roots: [path.join(dir, name)] }).file;
  });
  const differs = (x, y, reason) => {
    const { identical, lines } = common.compareListings(x, y);
    assert.equal(identical, false);
    assert.match(lines.join('\n'), reason);
  };
  differs(a, path.join(dir, 'none.json'), /none\.json/);
  differs(a, b, /same folders/);
  const old = path.join(dir, 'old.json');
  fs.writeFileSync(old, JSON.stringify({ ...JSON.parse(fs.readFileSync(a, 'utf8')), schemaVersion: 2 }));
  differs(a, old, /schemaVersion 2/);
});

test('listing: a folder that cannot be listed leaves no file and gives the reason', (t) => {
  const dir = tempFolder(t);
  const [notAFolder, out] = [path.join(dir, 'file.txt'), path.join(dir, 'out.json')];
  fs.writeFileSync(notAFolder, 'x');
  fs.writeFileSync(out, 'of an earlier run');
  assert.match(common.listing(out, { roots: [notAFolder] }).error, /ENOTDIR|ENOENT/);
  assert.equal(fs.existsSync(out), false);
});

test('systemFolders: the system VST3 folders and ProgramData\\Krate Audio, nothing else', () => {
  const env = {
    LOCALAPPDATA: 'L:\\local', CommonProgramFiles: 'P:\\common', 'CommonProgramFiles(x86)': 'P:\\common86',
    ProgramData: 'D:\\data', APPDATA: 'R:\\roaming', USERPROFILE: 'U:\\user',
  };
  assert.deepEqual(common.systemFolders(env),
    ['L:\\local\\Programs\\Common\\VST3', 'P:\\common\\VST3', 'P:\\common86\\VST3', 'D:\\data\\Krate Audio']);
});

// ---- a busy machine ---------------------------------------------------------------------------------------------------

test('busyMachine: names a running build, clang-tidy, test executable and gate', () => {
  const idle = [
    { pid: 4, image: 'System', commandLine: null },
    { pid: 10, image: 'node.exe', commandLine: 'node server.js' },
    { pid: 11, image: 'explorer.exe', commandLine: 'explorer.exe' },
    { pid: 12, image: 'notepad.exe', commandLine: 'notepad.exe tools/run-gate.js' },
    // this script itself
    { pid: process.pid, image: 'node.exe', commandLine: 'node tools/run-gate.js' },
  ];
  const busy = (image, commandLine = image) => common.busyMachine(() => [...idle, { pid: 77, image, commandLine }]);
  assert.equal(common.busyMachine(() => idle), null);
  for (const image of ['cmake.exe', 'MSBuild.exe', 'cl.exe', 'clang-tidy.exe', 'profundum_tests.exe', 'Shared_Tests.exe',
    'krate_demo_host_spike.exe']) {
    assert.equal(busy(image), `${image} (pid 77)`);
  }
  assert.equal(busy('node.exe', 'node F:\\x\\tools\\run-gate.js --share 4 a_tests'),
    'node.exe (pid 77): node F:\\x\\tools\\run-gate.js --share 4 a_tests');
  assert.equal(busy('latest_tests_viewer.exe'), null);
});

test('busyMachine: an unreadable or empty process list never counts as idle', () => {
  assert.throws(() => common.busyMachine(() => { throw new Error('process list unreadable'); }), /unreadable/);
  assert.throws(() => common.busyMachine(() => []), /unreadable/);
});

test('runningProcesses: lists this process with its command line', () => {
  const self = common.runningProcesses().find((p) => p.pid === process.pid);
  assert.equal(self.image.toLowerCase(), 'node.exe');
  assert.match(self.commandLine, /lane-common\.test\.mjs/);
});

test('runningProcesses: an arrow in the command line of another process does not break the list', async () => {
  const child = spawn(process.execPath, ['-e', 'setTimeout(() => {}, 60000)', 'a \u2192 b'], { stdio: 'ignore', windowsHide: true });
  try {
    await once(child, 'spawn');
    assert.match(common.runningProcesses().find((p) => p.pid === child.pid).commandLine, /a \u2192 b/);
  } finally {
    child.kill();
  }
});

// ---- small helpers ----------------------------------------------------------------------------------------------------

test('requireTool: the printed line is the test, not the exit code alone', () => {
  const node = (code) => [process.execPath, '-e', code];
  assert.match(common.requireTool('tool', node('console.log("x"); console.log("tool version 1")'), 'tool version'), /tool version 1/);
  assert.throws(() => common.requireTool('tool', node('console.log("unknown option")'), 'tool version'), /tool missing/);
  assert.throws(() => common.requireTool('tool', node('console.log("tool version 1"); process.exitCode = 1'), 'tool version'), /tool missing/);
  assert.throws(() => common.requireTool('tool', ['no-such-program-krate'], 'tool version'), /tool missing/);
});

test('headCommit is a full hash; writeJson creates the folder', (t) => {
  assert.match(common.headCommit(), /^[0-9a-f]{40}$/);
  const file = path.join(tempFolder(t), 'new', 'x.json');
  common.writeJson(file, { a: 1 });
  assert.equal(fs.readFileSync(file, 'utf8'), '{\n  "a": 1\n}\n');
});
