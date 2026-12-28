// Tests for lane-common.mjs (specs/krate-demo-phase18 tasks.md T012; plan 3.9, 4.3, 7.4).
// Run: node --test specs/krate-demo-phase18/evidence/lane-common.test.mjs
// Everything is planted for an invented plugin. Starts git only: no plugin, host, recorder or FFmpeg.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import {
  abs, git, isPipeline, isTestFile, laneRecords, PHASE_TREE, phaseBase18, readLaneData, readVersioned, recordsFolder, requireReady,
  SCRATCH_18,
} from './lane-common.mjs';

function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p18-common-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  return dir;
}

function write(dir, name, value) {
  const file = path.join(dir, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof value === 'string' ? value : JSON.stringify(value));
  return file;
}

const sha256 = (text) => createHash('sha256').update(text).digest('hex');

// ---- the start record and the paths -----------------------------------------------------------------------------------

test('phaseBase18: the hash of the one line, and nothing else', (t) => {
  const dir = tempDir(t);
  const hash = 'a1'.repeat(20);
  const read = (text) => phaseBase18(write(dir, 'start.md', text));
  assert.equal(read(`# Start\n\n## Phase base: ${hash}\n\nMore about the Phase base: ${'b'.repeat(40)}\n`), hash);
  assert.equal(read(`# Start\r\n\r\n## Phase base: ${hash}\r\n`), hash);

  const file = path.join(dir, 'start.md');
  const refused = (text) => assert.throws(() => read(text), (err) => err.message.includes(file) && /Phase base/.test(err.message), text);
  refused('# Start\n');
  refused(`Phase base: ${hash}\n`);
  refused(`## Phase base: ${hash}\n\n## Phase base: ${hash}\n`);
  refused(`## Phase base: ${hash}\n\n## Phase base: \n`);
  refused(`## Phase base: ${hash.slice(0, 9)}\n`);
  refused(`## Phase base: ${hash}0\n`);
  refused('## Phase base:\n');
});

test('phaseBase18: without an argument, this phase\'s start record', () => {
  const start = fs.readFileSync(path.join(import.meta.dirname, 'records', 'start.md'), 'utf8');
  assert.match(phaseBase18(), /^[0-9a-f]{40}$/);
  assert.ok(start.includes(`\n## Phase base: ${phaseBase18()}`));
});

test('recordsFolder: beside the data file', () => {
  assert.equal(recordsFolder('specs/later-phase/evidence/acceptance-alpha.json'), 'specs/later-phase/evidence/records');
  assert.equal(recordsFolder('Q:\\work\\acceptance-alpha.json'), 'Q:/work/records');
});

test('the scratch folder is this phase\'s, and Phase 16\'s helpers are passed on', () => {
  assert.equal(SCRATCH_18, 'F:/tmp/krate-demo-phase18');
  assert.equal(typeof readVersioned, 'function');
});

// ---- lane data --------------------------------------------------------------------------------------------------------

const LANE_DATA = {
  schemaVersion: 1,
  generationTest: 'tests/host-real/metadata-alpha.test.ts',
  snapshotFolder: 'apps/krate-demo/tests/fixtures/demo-files/alpha',
  demonstration: 'apps/krate-demo/authoring/examples/alpha/walkthrough.json',
  coveredHighlight: { segmentId: 'first', clearsWithoutVisibleChange: 2 },
};

test('readLaneData: the file beside the run configuration; what it names need not exist', (t) => {
  const dir = tempDir(t);
  const data = { runConfiguration: path.join(dir, 'run-configuration.json') };
  write(dir, 'lane-data.json', LANE_DATA);
  assert.deepEqual(readLaneData(data), LANE_DATA);
  write(dir, 'lane-data.json', { ...LANE_DATA, coveredHighlight: null });
  assert.equal(readLaneData(data).coveredHighlight, null);
});

test('readLaneData: what it refuses', (t) => {
  const dir = tempDir(t);
  const data = { runConfiguration: path.join(dir, 'run-configuration.json') };
  assert.throws(() => readLaneData(data), /lane-data\.json/);
  const refused = (change, pattern) => {
    write(dir, 'lane-data.json', { ...LANE_DATA, ...change });
    assert.throws(() => readLaneData(data), (err) => {
      assert.match(err.message, /lane-data\.json/);
      assert.match(err.message, pattern);
      return true;
    }, JSON.stringify(change));
  };
  refused({ schemaVersion: 2 }, /schemaVersion 2, this script reads 1$/);
  refused({ extra: 1 }, /unknown member extra/);
  for (const name of ['generationTest', 'snapshotFolder', 'demonstration']) {
    refused({ [name]: undefined }, new RegExp(`member ${name} is missing`)); // JSON.stringify drops an undefined member
    for (const value of ['C:/a/b', 'C:a', '/a/b', '../a', 'a/../../b', 'a\\b', '', null, 3]) refused({ [name]: value }, new RegExp(`${name} is no path`));
  }
  refused({ coveredHighlight: undefined }, /member coveredHighlight is missing/);
  refused({ coveredHighlight: 'first' }, /coveredHighlight is no object/);
  const covered = (change) => ({ coveredHighlight: { ...LANE_DATA.coveredHighlight, ...change } });
  refused(covered({ extra: 1 }), /unknown member coveredHighlight\.extra/);
  refused(covered({ segmentId: '' }), /coveredHighlight\.segmentId /);
  refused(covered({ segmentId: undefined }), /member coveredHighlight\.segmentId is missing/);
  refused(covered({ clearsWithoutVisibleChange: -1 }), /coveredHighlight\.clearsWithoutVisibleChange /);
  refused(covered({ clearsWithoutVisibleChange: 0.5 }), /coveredHighlight\.clearsWithoutVisibleChange /);
});

// ---- requireReady -----------------------------------------------------------------------------------------------------

const HEAD = 'c'.repeat(40);
const HOST = `${PHASE_TREE}/bin/Release/demo_host.exe`;
const BUNDLE = `${PHASE_TREE}/VST3/Release/Alpha.vst3`;
const PLUGIN = `${BUNDLE}/Contents/x86_64-win/Alpha.vst3`;
const SEED = { relativePath: 'Vendor/Alpha/update_state.json', content: '{"last": 0}\n', sessionStartKeys: ['last'] };
const CONFIGURATION = {
  schemaVersion: 1, process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
  capture: { videoSize: { width: 800, height: 600 } }, seeds: [SEED], retries: 1,
};
const RECORD_FILE = `${laneRecords('alpha', 'b16')}/result.json`;
const CACHE = 'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF\nVSTWORK_INSTALL_PRESETS:BOOL=OFF\n';

/** A repository folder in which everything requireReady asks holds. */
function readyRepo(t) {
  const repo = tempDir(t);
  const data = { plugin: 'alpha', host: HOST, bundle: BUNDLE, runConfiguration: 'evidence/projects/alpha/run-configuration.json' };
  const record = {
    schemaVersion: 1, lane: 'b16', plugin: 'alpha', head: HEAD, pass: true,
    binaries: { host: { path: HOST, bytes: 4, sha256: sha256('host') }, plugin: { path: PLUGIN, bytes: 6, sha256: sha256('plugin') } },
  };
  write(repo, HOST, 'host');
  write(repo, PLUGIN, 'plugin');
  write(repo, `${PHASE_TREE}/CMakeCache.txt`, CACHE);
  write(repo, data.runConfiguration, CONFIGURATION);
  write(repo, RECORD_FILE, record);
  const seams = { repo, gitDiffQuiet: () => 0, hosts: () => [], busy: () => null };
  return { repo, data, record, seams };
}

test('requireReady: with everything in place, the configuration and the build record', async (t) => {
  const { data, record, seams } = readyRepo(t);
  const asked = [];
  const ready = await requireReady(data, { ...seams, gitDiffQuiet: (commit) => { asked.push(commit); return 0; } });
  assert.deepEqual(Object.keys(ready).sort(), ['build', 'configuration']);
  assert.deepEqual(ready.configuration.seeds, [SEED]);
  assert.deepEqual(ready.configuration.process, CONFIGURATION.process);
  assert.deepEqual(ready.build, record);
  assert.deepEqual(asked, [HEAD]);
});

// One planted defect each: what to break, and what the message must name.
const DEFECTS = {
  'no run configuration': [({ repo, data }) => fs.rmSync(path.join(repo, data.runConfiguration)), /run-configuration\.json/],
  'a run configuration the application refuses': [
    ({ repo, data }) => { write(repo, data.runConfiguration, { ...CONFIGURATION, retries: 9 }); }, /run-configuration\.json.*\/retries/],
  'a configuration without a session-start seed': [
    ({ repo, data }) => { write(repo, data.runConfiguration, { ...CONFIGURATION, seeds: [{ ...SEED, sessionStartKeys: undefined }] }); }, /sessionStartKeys/],
  'no build record for the plugin': [({ data }) => { data.plugin = 'beta'; }, /lane B18.*lane-b16-beta\/result\.json is missing/],
  'a build record of another plugin': [({ repo, record }) => { write(repo, RECORD_FILE, { ...record, plugin: 'beta' }); }, /about beta.*alpha/],
  'a build record of another version': [({ repo, record }) => { write(repo, RECORD_FILE, { ...record, schemaVersion: 2 }); }, /schemaVersion 2/],
  'a build that did not pass': [({ repo, record }) => { write(repo, RECORD_FILE, { ...record, pass: false }); }, /lane B18.*did not pass/],
  'a build record without binaries': [
    ({ repo, record }) => { write(repo, RECORD_FILE, { ...record, binaries: { host: null, plugin: null } }); }, /no host binary.*no plugin binary/],
  'a changed host': [({ repo }) => { write(repo, HOST, 'other'); }, /demo_host\.exe \(host\) changed/],
  'a changed plugin': [({ repo }) => { write(repo, PLUGIN, 'other'); }, /Alpha\.vst3 \(plugin\) changed/],
  'a missing binary': [({ repo }) => fs.rmSync(path.join(repo, PLUGIN)), /Alpha\.vst3 \(plugin\) is missing/],
  'changed build inputs': [({ seams }) => { seams.gitDiffQuiet = () => 1; }, /plugins.*changed since the build/],
  'a build commit outside the history': [({ seams }) => { seams.gitDiffQuiet = () => 128; }, new RegExp(`${HEAD}.*history`)],
  'a record of another host': [({ data }) => { data.host = `${PHASE_TREE}/bin/Release/other_host.exe`; }, /demo_host\.exe.*other_host\.exe/],
  'a record of another plugin binary': [({ data }) => { data.bundle = `${PHASE_TREE}/VST3/Release/Alph`; }, /Alpha\.vst3.*Release\/Alph\b/],
  'the bundle switch ON': [
    ({ repo }) => { write(repo, `${PHASE_TREE}/CMakeCache.txt`, CACHE.replace('FOLDER:BOOL=OFF', 'FOLDER:BOOL=ON')); }, /VSTWORK_COPY_TO_VST3_FOLDER/],
  'the preset switch ON': [
    ({ repo }) => { write(repo, `${PHASE_TREE}/CMakeCache.txt`, CACHE.replace('PRESETS:BOOL=OFF', 'PRESETS:BOOL=ON')); }, /VSTWORK_INSTALL_PRESETS/],
  'another host process': [({ seams }) => { seams.hosts = () => ['4711@2026-01-01T00:00:00']; }, /host process.*4711@/],
  'a process list that cannot be read': [({ seams }) => { seams.hosts = () => { throw new Error('process list unreadable'); }; }, /unreadable/],
  'a busy machine': [({ seams }) => { seams.busy = () => 'cl.exe (pid 12)'; }, /busy: cl\.exe \(pid 12\)/],
};
for (const [name, [plant, pattern]] of Object.entries(DEFECTS)) {
  test(`requireReady refuses ${name}`, async (t) => {
    const ready = readyRepo(t);
    plant(ready);
    await assert.rejects(requireReady(ready.data, ready.seams), pattern);
  });
}

// ---- git --------------------------------------------------------------------------------------------------------------

const withoutGit = () => Object.fromEntries(Object.entries(process.env).filter(([name]) => !name.toUpperCase().startsWith('GIT_')));

test('git: the variables of a calling hook do not redirect it', (t) => {
  const dir = fs.realpathSync.native(tempDir(t));
  const [mine, other] = ['mine', 'other'].map((name) => path.join(dir, name));
  for (const repo of [mine, other]) execFileSync('git', ['init', '-q', repo], { windowsHide: true, env: withoutGit() });
  const top = (options) => {
    const { status, stdout } = git(['-C', mine, 'rev-parse', '--show-toplevel'], options);
    assert.equal(status, 0);
    return path.resolve(stdout.trim());
  };
  const hook = { GIT_DIR: path.join(other, '.git'), GIT_WORK_TREE: other, GIT_INDEX_FILE: path.join(other, 'index'), git_prefix: 'x/' };
  assert.equal(top({ env: { ...process.env, ...hook } }), mine);

  const before = process.env.GIT_DIR;
  t.after(() => { if (before === undefined) delete process.env.GIT_DIR; else process.env.GIT_DIR = before; });
  process.env.GIT_DIR = hook.GIT_DIR;
  assert.equal(top(), mine);
  assert.equal(process.env.GIT_DIR, hook.GIT_DIR); // the caller's own environment stays
});

test('git: starts in the repository, passes the input on and gives the exit code', () => {
  assert.equal(path.resolve(git(['rev-parse', '--show-toplevel']).stdout.trim()).toLowerCase(), abs('.').toLowerCase());
  assert.deepEqual(git(['hash-object', '--stdin'], { input: 'abc' }), { status: 0, stdout: 'f2ba8f84ab5c1bce84a7b441cb1959cfc7093b7f' + '\n' });
  // No shell: "&" is a part of the name.
  assert.deepEqual(git(['rev-parse', '--verify', '--quiet', 'refs/heads/no such & branch']), { status: 1, stdout: '' });
});

// ---- the classes of files ---------------------------------------------------------------------------------------------

test('isPipeline and isTestFile follow the spec\'s "Terms"', () => {
  const source = [
    'apps/krate-demo/host/CMakeLists.txt', 'apps/krate-demo/host/src/test_seams.h', 'apps/krate-demo/eslint.config.mjs',
    'apps/krate-demo/package-lock.json', 'apps/krate-demo/contracts/package-lock.json', 'apps/krate-demo/authoring/FORMAT.md',
    'apps/krate-demo/contracts/catalog/catalog.schema.json', 'apps/krate-demo/src/validator/rules.ts',
    'tools/lint-demo-no-ai.js', 'tools/lint-demo-plugin-names.js', 'tools/lint-plugin-presentation.js',
    'tools/lint-plugin-presentation-baseline.json', 'tools/lint-presentation-api-guard.js', 'tools/check-presentation-absent.js',
    'plugins/shared/src/presentation/presentation_contract.h', 'plugins/shared/src/presentation/helper/any.cpp',
    '.github/workflows/demo-ci.yml',
  ];
  const tests = [
    'apps/krate-demo/tests/unit/interfaces.test.ts', 'apps/krate-demo/tests/helpers/demo-files.ts', 'apps/krate-demo/host/tests/CMakeLists.txt',
    'apps/krate-demo/contracts/catalog/fixtures/valid/a.json', 'apps/krate-demo/contracts/catalog/catalog-contract.test.mjs',
    'apps/krate-demo/authoring/examples/alpha/walkthrough.json', 'apps/krate-demo/fixture-plugin/src/fixture_ids.h',
    'apps/krate-demo/probes/a/main.cpp',
  ];
  const neither = [
    'plugins/alpha/src/controller/controller.cpp', 'plugins/alpha/src/presentation/elements.cpp', 'plugins/alpha/tests/unit/a_test.cpp',
    'plugins/alpha/demo/metadata.json', 'plugins/shared/src/ui/any.h', 'plugins/shared/tests/a.test.cpp', 'dsp/tests/a.cpp',
    'apps/krate-manager/package.json', 'apps/krate-demo-other/src/a.ts', 'tools/run-gate.js', 'tools/sub/lint-demo-a.js',
    'tools/lint-presentation-api-guard.js.bak', '.github/workflows/ci.yml', 'specs/krate-demo-phase16/evidence/trial-rules.mjs',
    'specs/krate-demo-phase16/evidence/trial-rules.test.mjs',
  ];
  const classOf = (file) => [isPipeline(file), isTestFile(file)];
  for (const file of source) assert.deepEqual(classOf(file), [true, false], file);
  for (const file of tests) assert.deepEqual(classOf(file), [false, true], file);
  for (const file of neither) assert.deepEqual(classOf(file), [false, false], file);
});

// ---- names ------------------------------------------------------------------------------------------------------------

test('lane-common.mjs names no plugin', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders of plugins/ but `shared`, in any letter case.
  const names = fs.readdirSync(abs('plugins'), { withFileTypes: true }).filter((d) => d.isDirectory()).map((d) => d.name.toLowerCase())
    .filter((name) => name !== 'shared');
  assert.ok(names.length > 0);
  const hits = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(hits(fs.readFileSync(path.join(import.meta.dirname, 'lane-common.mjs'), 'utf8')), []);
  assert.deepEqual(hits(`// ${names[0].toUpperCase()}`), [names[0]]); // positive control
});
