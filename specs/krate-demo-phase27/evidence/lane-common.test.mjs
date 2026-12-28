// Tests for lane-common.mjs (specs/krate-demo-phase27 tasks.md T011).
// Run: node --test specs/krate-demo-phase27/evidence/lane-common.test.mjs
// Works on planted text and on folders of its own below the phase's scratch root. Builds nothing, reads no system folder,
// deletes neither of the two trees of the lanes.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import * as common from './lane-common.mjs';

const SHA = '0123456789abcdef0123456789abcdef01234567';
const OTHER = 'f'.repeat(40);
const REPO = common.REPO_ROOT.replaceAll('\\', '/');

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
  assert.equal(common.RECORDS_DIR, 'specs/krate-demo-phase27/evidence/records');
  assert.equal(common.SCRATCH_DIR, 'F:/tmp/krate-demo-phase27');
  assert.equal(common.OFF_TREE, 'F:/tmp/krate-demo-phase27/off');
  assert.equal(common.BASE_TREE, 'F:/tmp/krate-demo-phase27/base');
  assert.equal(common.PHASE_TREE, 'build/krate-demo-probes');
  assert.equal(common.abs('specs/krate-demo-phase27/evidence/lane-common.test.mjs'), fileURLToPath(import.meta.url));
});

// ---- the plugins ------------------------------------------------------------------------------------------------------

test('PLUGINS: nine rows, and each name is the one the repo uses', () => {
  assert.deepEqual(common.PLUGINS.map((p) => p.folder).sort(),
    ['disrumpo', 'gradus', 'innexus', 'iterum', 'membrum', 'profundum', 'ruinae', 'seraphis', 'vorago']);
  for (const { folder, bundle, target, prefix } of common.PLUGINS) {
    const read = (file) => fs.readFileSync(common.abs(`plugins/${folder}/${file}`), 'utf8');
    assert.equal(JSON.parse(read('version.json')).name, bundle);
    assert.match(read('tests/CMakeLists.txt'), new RegExp(`add_executable\\(${target}\\s`));
    const sources = fs.readdirSync(common.abs(`plugins/${folder}/tests`), { recursive: true }).filter((f) => f.endsWith('.cpp'));
    assert.ok(sources.some((f) => read(`tests/${f}`).includes(`TEST_CASE("${prefix}_EditorZoom"`)), `${prefix}_EditorZoom`);
  }
});

test('PROGRAMS: the test programs of the nine plugins and shared_tests', () => {
  assert.deepEqual([...common.PROGRAMS].sort(), [
    'disrumpo_tests', 'gradus_tests', 'innexus_tests', 'membrum_tests', 'plugin_tests', 'profundum_tests', 'ruinae_tests',
    'seraphis_tests', 'shared_tests', 'vorago_tests',
  ]);
});

// ---- the two bases ----------------------------------------------------------------------------------------------------

for (const [name, heading] of [['phaseBase', 'Phase base'], ['comparisonBase', 'Comparison base']]) {
  const base = common[name];

  test(`${name}: the hash of the one heading line`, () => {
    assert.equal(base(`# Start record\n\n## ${heading}: ${SHA}\n\nText.\n`), SHA);
    assert.equal(base(`# Start record\r\n\r\n## ${heading}: ${SHA}\r\n`), SHA);
  });

  test(`${name}: none, two, a short or a long hash throws`, () => {
    const refused = (text, reason) => assert.throws(() => base(text), reason);
    const none = new RegExp(`no "## ${heading}:" line`);
    const two = new RegExp(`2 "## ${heading}:" lines`);
    refused('', none);
    refused(`The ${heading} is ${SHA}.\n`, none);
    refused(`## ${heading}: ${SHA}\n## ${heading}: ${OTHER}\n`, two);
    refused(`## ${heading}: ${SHA}\n## ${heading}: ${SHA}\n`, two);
    refused(`## ${heading}: ${SHA}\n## ${heading}: ${SHA.slice(0, 7)}\n`, two);
    refused(`## ${heading}: ${SHA.slice(0, 39)}\n`, /40/);
    refused(`## ${heading}: ${SHA}0\n`, /40/);
    refused(`## ${heading}:\n`, /40/);
  });
}

test('phaseBase and comparisonBase: each reads its own line of one record', () => {
  const record = `## Phase base: ${SHA}\n\n## Comparison base: ${OTHER}\n`;
  assert.equal(common.phaseBase(record), SHA);
  assert.equal(common.comparisonBase(record), OTHER);
  assert.throws(() => common.comparisonBase(`## Phase base: ${SHA}\n`), /no "## Comparison base:" line/);
  assert.throws(() => common.phaseBase(`## Comparison base: ${SHA}\n`), /no "## Phase base:" line/);
});

test('phaseBase: reads this phase\'s start record by default', () => {
  const file = common.abs(`${common.RECORDS_DIR}/start.md`);
  if (fs.existsSync(file)) {
    assert.equal(common.phaseBase(), common.phaseBase(fs.readFileSync(file, 'utf8')));
  } else {
    assert.throws(() => common.phaseBase(), /krate-demo-phase27.evidence.records.start\.md/);
  }
});

// ---- the record of another lane ---------------------------------------------------------------------------------------

test('requireLaneRecord: a passed record of this HEAD is returned', () => {
  const record = { head: SHA, passed: true, lastLine: 'lane-a27: PASS' };
  const read = [];
  assert.equal(common.requireLaneRecord('A27', SHA, (file) => { read.push(file); return record; }), record);
  assert.deepEqual(read, ['specs/krate-demo-phase27/evidence/records/lane-a27/result.json']);
});

test('requireLaneRecord: a missing, a failed and another HEAD\'s record throw and name the lane to run first', () => {
  const refused = (readJson, reason, head = SHA) => assert.throws(() => common.requireLaneRecord('A27', head, readJson), (err) => {
    assert.match(err.message, /run lane A27 first/);
    assert.match(err.message, reason);
    return true;
  });
  refused(() => { throw new Error('ENOENT: no such file'); }, /ENOENT/);
  refused(() => null, /no record/);
  refused(() => ({ head: SHA, passed: false, lastLine: 'lane-a27: FAIL 1 report' }), /did not pass.*FAIL 1 report/);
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

const ALL_OFF = {
  KRATE_PRESENTATION_API: 'OFF', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF', ENABLE_ASAN: 'OFF',
};
const cacheText = (switches) => Object.entries(switches).map(([name, value]) => `${name}:BOOL=${value}\r\n`).join('');

test('checkSwitches: the wanted values pass and are returned', () => {
  assert.deepEqual(common.checkSwitches(cacheText(ALL_OFF), ALL_OFF), ALL_OFF);
  const asan = { ...ALL_OFF, ENABLE_ASAN: 'ON' };
  assert.deepEqual(common.checkSwitches(cacheText(asan), asan), asan);
});

test('checkSwitches: another value, or none, is refused by name, for each of the four', () => {
  for (const wanted of [ALL_OFF, { ...ALL_OFF, ENABLE_ASAN: 'ON' }]) {
    for (const name of Object.keys(ALL_OFF)) {
      const check = (switches) => () => common.checkSwitches(cacheText(switches), wanted);
      for (const value of [wanted[name] === 'ON' ? 'OFF' : 'ON', '', '0', '1']) {
        assert.throws(check({ ...wanted, [name]: value }), new RegExp(`${name} is .*required is ${wanted[name]}`));
      }
      const { [name]: _dropped, ...rest } = wanted;
      assert.throws(check(rest), new RegExp(`${name} is not set`));
    }
  }
});

test('checkSwitches: a switch the caller does not name must be OFF, so none goes unchecked', () => {
  assert.deepEqual(common.checkSwitches(cacheText(ALL_OFF)), ALL_OFF);
  for (const name of Object.keys(ALL_OFF)) {
    assert.throws(() => common.checkSwitches(cacheText({ ...ALL_OFF, [name]: 'ON' }), {}), new RegExp(`${name} is ON`));
  }
});

test('checkSwitches: every wrong switch is named, and a further option of the caller is checked too', () => {
  const wrong = { ...ALL_OFF, KRATE_PRESENTATION_API: 'ON', VSTWORK_INSTALL_PRESETS: 'ON' };
  assert.throws(() => common.checkSwitches(cacheText(wrong)), /KRATE_PRESENTATION_API is ON.*VSTWORK_INSTALL_PRESETS is ON/);
  const wanted = { VSTWORK_BUILD_TWO_WINDOW_CHECK: 'ON' };
  assert.throws(() => common.checkSwitches(cacheText(ALL_OFF), wanted), /VSTWORK_BUILD_TWO_WINDOW_CHECK is not set/);
  assert.deepEqual(common.checkSwitches(cacheText({ ...ALL_OFF, ...wanted }), wanted), { ...ALL_OFF, ...wanted });
});

test('offConfigureArgs: the OFF tree, three switches OFF, the dependencies by path and no download', () => {
  const args = common.offConfigureArgs(['catch2-build', 'catch2-src', 'catch2-subbuild', 'nlohmann_json-src']);
  assert.equal(args[args.indexOf('-S') + 1], REPO);
  assert.equal(args[args.indexOf('-B') + 1], common.OFF_TREE);
  for (const name of ['KRATE_PRESENTATION_API', 'VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS']) {
    assert.deepEqual(args.filter((arg) => arg.startsWith(`-D${name}`)), [`-D${name}=OFF`]);
  }
  assert.ok(args.includes('-DFETCHCONTENT_FULLY_DISCONNECTED=ON'));
  assert.deepEqual(args.filter((arg) => arg.startsWith('-DFETCHCONTENT_SOURCE_DIR_')), [
    `-DFETCHCONTENT_SOURCE_DIR_CATCH2=${REPO}/build/krate-demo-probes/_deps/catch2-src`,
    `-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${REPO}/build/krate-demo-probes/_deps/nlohmann_json-src`,
  ]);
});

test('offConfigureArgs: another checkout differs in its two folders only', () => {
  const folders = { source: common.BASE_TREE, tree: `${common.BASE_TREE}/build` };
  const [off, base] = [common.offConfigureArgs(['catch2-src']), common.offConfigureArgs(['catch2-src'], folders)];
  assert.equal(base[base.indexOf('-S') + 1], folders.source);
  assert.equal(base[base.indexOf('-B') + 1], folders.tree);
  assert.deepEqual(base.map((arg, i) => (arg === off[i] ? null : off[i])).filter((arg) => arg !== null), [REPO, common.OFF_TREE]);
});

// ---- builds and runs --------------------------------------------------------------------------------------------------

test('cappedBuild: exactly the given targets with -m:2 /nr:false', () => {
  const calls = [];
  const run = (command, args, log, options) => { calls.push({ command, args, log, options }); return { exitCode: 0 }; };
  assert.deepEqual(common.cappedBuild('build/x', ['a_tests', 'b_tests'], 'x.log', { run }), { exitCode: 0 });
  assert.equal(calls.length, 1);
  assert.equal(calls[0].command, 'C:/Program Files/CMake/bin/cmake.exe');
  assert.deepEqual(calls[0].args,
    ['--build', 'build/x', '--config', 'Release', '--target', 'a_tests', 'b_tests', '--', '-m:2', '/nr:false']);
  assert.equal(calls[0].log, 'x.log');
  assert.deepEqual(calls[0].options.env, { ...process.env, _CL_: '/MP6' }); // or the SDK's /MP takes every core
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

// ---- deleting a tree --------------------------------------------------------------------------------------------------

test('removeTree: the two trees of the lanes, each by its full name', () => {
  const calls = [];
  for (const tree of [common.OFF_TREE, common.BASE_TREE]) common.removeTree(tree, (target) => calls.push(target));
  assert.deepEqual(calls, ['F:/tmp/krate-demo-phase27/off', 'F:/tmp/krate-demo-phase27/base']);
});

test('removeTree: every other path is refused and nothing is deleted', () => {
  const remove = () => assert.fail('deleted');
  for (const other of [
    'F:/tmp/krate-demo-phase27', 'F:/tmp/krate-demo-phase27/', 'F:/tmp', 'F:/', '', '.', 'off', 'base', '/off', '/base', undefined, null,
    'F:/tmp/krate-demo-phase27/*', 'F:/tmp/krate-demo-phase27/off/*', 'F:/tmp/krate-demo-phase27/off/..',
    'F:/tmp/krate-demo-phase27/off/VST3', 'F:/tmp/krate-demo-phase27/off2', 'F:/tmp/krate-demo-phase17/off',
    'build/windows-x64-release', common.REPO_ROOT, [common.OFF_TREE],
  ]) {
    assert.throws(() => common.removeTree(other, remove), /nothing deleted/, String(other));
  }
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
    const result = common.listing(path.join(dir, name), { roots });
    assert.equal(result.error, null);
    assert.equal(result.sha256, common.sha256File(result.file));
    return result;
  };
  const before = take('before.json');
  const same = take('same.json');
  assert.equal(same.sha256, before.sha256);
  assert.deepEqual(common.compareListings(before.file, same.file), { identical: true, verdict: 'identical', lines: ['identical'] });

  fs.rmSync(path.join(root, 'A.vst3/removed.txt'));
  put('A.vst3/size.txt', 'xy');
  fs.utimesSync(path.join(root, 'A.vst3/time.txt'), 1, 1);
  put('B.vst3/added.txt', 'x');
  fs.mkdirSync(roots[1]);
  const after = take('after.json');
  assert.notEqual(after.sha256, before.sha256);
  const { identical, verdict, lines } = common.compareListings(before.file, after.file);
  assert.equal(identical, false);
  assert.equal(verdict, 'different: 3 added, 1 removed, 2 changed');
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
    const { identical, verdict, lines } = common.compareListings(x, y);
    assert.equal(identical, false);
    assert.equal(verdict, 'not comparable');
    assert.match(lines.join('\n'), reason);
  };
  differs(a, path.join(dir, 'none.json'), /none\.json/);
  differs(a, b, /same folders/);
  const old = path.join(dir, 'old.json');
  fs.writeFileSync(old, JSON.stringify({ ...JSON.parse(fs.readFileSync(a, 'utf8')), schemaVersion: 2 }));
  differs(a, old, /schemaVersion 2/);
});

test('listing: a folder that cannot be listed leaves no file and no hash, and gives the reason', (t) => {
  const dir = tempFolder(t);
  const [notAFolder, out] = [path.join(dir, 'file.txt'), path.join(dir, 'out.json')];
  fs.writeFileSync(notAFolder, 'x');
  fs.writeFileSync(out, 'of an earlier run');
  const { error, sha256 } = common.listing(out, { roots: [notAFolder] });
  assert.match(error, /ENOTDIR|ENOENT/);
  assert.equal(sha256, null);
  assert.equal(fs.existsSync(out), false);
});

test('listing: a file outside the scratch folder is refused, because it names folders of the user', () => {
  for (const file of [
    `${common.RECORDS_DIR}/lane-p27/listing-before.json`, path.join(os.tmpdir(), 'listing.json'), common.SCRATCH_DIR,
    `${common.SCRATCH_DIR}/../listing.json`, `${common.SCRATCH_DIR}2/listing.json`,
  ]) {
    assert.throws(() => common.listing(file, { roots: [] }), /scratch folder/, file);
  }
  assert.equal(fs.existsSync(common.abs(`${common.RECORDS_DIR}/lane-p27/listing-before.json`)), false);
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

test('busyMachine: names a running build, clang-tidy, test executable, pluginval, demo host and gate', () => {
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
  for (const image of ['cmake.exe', 'MSBuild.exe', 'cl.exe', 'clang-tidy.exe', 'pluginval.exe', 'krate_demo_host.exe',
    'profundum_tests.exe', 'Shared_Tests.exe']) {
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
