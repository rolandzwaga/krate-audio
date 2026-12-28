// Tests for lane-common.mjs (specs/krate-demo-phase23 tasks.md T034; plan 10).
// Run: node --test specs/krate-demo-phase23/evidence/lane-common.test.mjs
// Starts tiny Node children only: no plugin, host, build or FFmpeg.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import * as phase16 from '../../krate-demo-phase16/evidence/lane-common.mjs';
import * as common from './lane-common.mjs';

const {
  BINARIES, installSwitches, loadApp, phaseBase, RECORDS_DIR, requireSameBinaries, runApp, runChild, SCRATCH_DIR, seedProject, TREE,
} = common;

const REPO = path.resolve(import.meta.dirname, '..', '..', '..');
const COMMITTED = path.join(REPO, 'specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json');
const CONFIGURATION_FILE = 'run-configuration.json';

// Plan 10: what is passed on from Phase 16's helpers, and what is this phase's own.
const PASSED_ON = [
  'busyMachine', 'requireTool', 'sha256File', 'writeJson', 'headCommit', 'listing', 'compareListings', 'checkInstallsOff', 'bundleOf',
  'loadApp', 'checkList', 'readVersioned', 'redactor',
];
const OWN = [
  'RECORDS_DIR', 'SCRATCH_DIR', 'TREE', 'BINARIES', 'phaseBase', 'installSwitches', 'runChild', 'runApp', 'requireSameBinaries',
  'seedProject',
];

function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p23-common-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  return dir;
}

function write(dir, name, text) {
  const file = path.join(dir, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, text);
  return file;
}

const sha256 = (bytes) => createHash('sha256').update(bytes).digest('hex');

// ---- the exports and the paths ----------------------------------------------------------------------------------------

test('the exports are the names of plan 10, passed on by name and not copied', () => {
  assert.deepEqual(Object.keys(common).sort(), [...PASSED_ON, ...OWN].sort());
  for (const name of PASSED_ON) assert.equal(common[name], phase16[name], name);
  for (const name of OWN) assert.ok(phase16[name] === undefined || common[name] !== phase16[name], name);
});

test('the records, the scratch folder and the tree are this phase\'s', () => {
  assert.equal(RECORDS_DIR, 'specs/krate-demo-phase23/evidence/records');
  assert.equal(SCRATCH_DIR, 'F:/tmp/krate-demo-phase23');
  assert.equal(TREE, 'build/krate-demo-probes');
  assert.deepEqual(Object.keys(BINARIES), ['host', 'profundum', 'seraphis']);
  for (const file of Object.values(BINARIES)) assert.ok(file.startsWith(`${TREE}/`), file); // never a system folder
});

// ---- the start record -------------------------------------------------------------------------------------------------

test('phaseBase: the hash of the one heading, and nothing else', (t) => {
  const dir = tempDir(t);
  const hash = 'a1'.repeat(20);
  const read = (text) => phaseBase(write(dir, 'start.md', text));
  assert.equal(read(`# Start\n\n## Phase base: ${hash}\n\nMore about the Phase base: ${'b2'.repeat(20)}\n`), hash);
  assert.equal(read(`# Start\r\n\r\n## Phase base: ${hash}\r\n`), hash);
  const refused = {
    none: '# Start\n',
    'no heading': `Phase base: ${hash}\n`,
    two: `## Phase base: ${hash}\n\n## Phase base: ${'b2'.repeat(20)}\n`,
    'two of the same': `## Phase base: ${hash}\n\n## Phase base: ${hash}\n`,
    'a short hash': `## Phase base: ${hash.slice(0, 9)}\n`,
  };
  for (const [name, text] of Object.entries(refused)) assert.throws(() => read(text), /Phase base/, name);
});

test('phaseBase: without an argument, this phase\'s start record', () => {
  const start = fs.readFileSync(path.join(import.meta.dirname, 'records', 'start.md'), 'utf8');
  assert.match(phaseBase(), /^[0-9a-f]{40}$/);
  assert.ok(start.includes(`\n## Phase base: ${phaseBase()}`));
});

// ---- the install switches ---------------------------------------------------------------------------------------------

const COPY = 'VSTWORK_COPY_TO_VST3_FOLDER';
const PRESETS = 'VSTWORK_INSTALL_PRESETS';
const OFF = { [COPY]: 'OFF', [PRESETS]: 'OFF' };
const cacheText = (values) => ['# This is the CMakeCache file.', 'CMAKE_BUILD_TYPE:STRING=Release',
  ...Object.entries(values).map(([name, value]) => `${name}:BOOL=${value}`), ''].join('\r\n');

test('installSwitches: both OFF', () => {
  assert.deepEqual(installSwitches(cacheText(OFF)), OFF);
});

for (const name of [COPY, PRESETS]) {
  test(`installSwitches refuses ${name} when it is ON, empty or missing`, () => {
    const refused = (text) => assert.throws(() => installSwitches(text), new RegExp(name), text);
    for (const value of ['ON', '']) refused(cacheText({ ...OFF, [name]: value }));
    const without = cacheText(Object.fromEntries(Object.entries(OFF).filter(([other]) => other !== name)));
    refused(without);
    // A longer name or a comment does not stand for the switch.
    refused(`${without}${name}_OLD:BOOL=OFF\r\n//${name}:BOOL=OFF\r\n`);
  });
}

// ---- children ---------------------------------------------------------------------------------------------------------

const TEMP = path.resolve(SCRATCH_DIR, 'tmp');

// The folder a child's TEMP names is made by the call; what was not there before the test goes again, when it is empty.
function restoreScratch(t) {
  const made = [TEMP, path.dirname(TEMP)].filter((dir) => !fs.existsSync(dir));
  t.after(() => {
    for (const dir of made) {
      try {
        fs.rmdirSync(dir);
      } catch {
        // Not empty, or gone: another test or lane uses the scratch folder.
      }
    }
  });
}

test('runChild: passes on the exit code and both outputs', async (t) => {
  restoreScratch(t);
  const dir = tempDir(t);
  const log = path.join(dir, 'logs', 'child.log');
  const end = await runChild('child', process.execPath, ['-e', "console.log('out'); console.error('err'); process.exitCode = 3;"],
    { cwd: dir, log, guardMs: 60_000 });
  assert.deepEqual([end.label, end.exitCode, end.timedOut, end.stdout, end.stderr], ['child', 3, false, 'out\n', 'err\n']);
  assert.equal(fs.readFileSync(log, 'utf8'), 'out\nerr\n');
});

test('runChild: TEMP and TMP are in this phase\'s scratch folder, whatever env says', async (t) => {
  restoreScratch(t);
  const dir = tempDir(t);
  const code = 'console.log(JSON.stringify([process.env.TEMP, process.env.TMP, process.env.KRATE_P23_TEST ?? null]))';
  const read = async (env) => {
    const end = await runChild('env', process.execPath, ['-e', code], { cwd: dir, guardMs: 60_000, env });
    assert.equal(end.exitCode, 0, end.stderr);
    return JSON.parse(end.stdout);
  };
  assert.deepEqual(await read(undefined), [TEMP, TEMP, null]);
  assert.deepEqual(await read({ KRATE_P23_TEST: 'kept' }), [TEMP, TEMP, 'kept']);
  assert.deepEqual(await read({ TEMP: dir, temp: dir, Tmp: dir }), [TEMP, TEMP, null]);
});

test('runChild: the user\'s folders are in neither the log nor the outputs', async (t) => {
  restoreScratch(t);
  const dir = tempDir(t);
  const log = path.join(dir, 'child.log');
  const home = os.homedir();
  const voices = path.join(home, 'my voices'); // inside the home folder, and still named by its own word
  const said = [path.join(home, 'a.txt'), home.replaceAll('\\', '/').toUpperCase(), JSON.stringify(path.join(home, 'b.txt')),
    path.join(voices, 'c.wav')];
  const script = write(dir, 'says.cjs', `for (const line of ${JSON.stringify(said)}) { console.log(line); console.error(line); }\n`);
  const run = (options) => runChild('child', process.execPath, [script], { cwd: dir, log, guardMs: 60_000, ...options });
  const plain = (text) => text.toLowerCase().replaceAll(/[\\/]+/g, '/');
  const holdsHome = (text) => plain(text).includes(plain(home));
  assert.ok(said.every(holdsHome)); // positive control

  const end = await run({});
  assert.equal(end.exitCode, 0);
  for (const text of [end.stdout, end.stderr, fs.readFileSync(log, 'utf8')]) {
    assert.match(text, /^<home>[\\/]a\.txt$/m);
    assert.ok(!holdsHome(text), text);
  }
  // A lane's own redaction comes on top.
  await run({ clean: common.redactor(voices, '<voices>') });
  const text = fs.readFileSync(log, 'utf8');
  assert.match(text, /^<voices>[\\/]c\.wav$/m);
  assert.ok(!holdsHome(text) && !text.includes('my voices'), text);
});

test('runChild: ends a child that still runs after its guard time', async (t) => {
  restoreScratch(t);
  // On its own the child would end after a minute, with exit code 0.
  const end = await runChild('hangs', process.execPath, ['-e', 'setTimeout(() => {}, 60_000)'], { cwd: tempDir(t), guardMs: 500 });
  assert.equal(end.timedOut, true);
  assert.notEqual(end.exitCode, 0);
  assert.ok(end.wallMs >= 490 && end.wallMs < 50_000, String(end.wallMs));
});

test('runApp: the application\'s command line, with the same TEMP and redaction', async (t) => {
  restoreScratch(t);
  // Loaded before the application's entry; it prints the child's TEMP and the home folder to stderr.
  const preload = write(tempDir(t), 'preload.cjs',
    `process.stderr.write(JSON.stringify([process.env.TEMP, ${JSON.stringify(os.homedir())}]) + '\\n');\n`);
  const { version } = JSON.parse(fs.readFileSync(path.join(REPO, 'apps/krate-demo/package.json'), 'utf8'));
  const end = await runApp('version', ['--version'], { env: { NODE_OPTIONS: `--require "${preload.replaceAll('\\', '/')}"` } });
  assert.equal(end.exitCode, 0, end.stderr);
  assert.ok(end.stdout.includes(version), end.stdout);
  assert.deepEqual(JSON.parse(end.stderr.split('\n')[0]), [TEMP, '<home>']);
});

// ---- the binaries of lane B23 -----------------------------------------------------------------------------------------

/** A repository folder with the three binaries, and what lane B23 records about them. */
function plantedBuild(t) {
  const repo = tempDir(t);
  for (const [key, file] of Object.entries(BINARIES)) write(repo, file, `the bytes of ${key}`);
  const binaries = Object.fromEntries(Object.entries(BINARIES)
    .map(([key, file]) => [key, { path: file, sha256: sha256(`the bytes of ${key}`) }]));
  return { repo, record: { schemaVersion: 1, binaries } };
}

test('requireSameBinaries: gives the binaries of the record when nothing changed', (t) => {
  const { repo, record } = plantedBuild(t);
  assert.deepEqual(requireSameBinaries(record, { repo }), record.binaries);
});

for (const key of ['host', 'profundum', 'seraphis']) {
  test(`requireSameBinaries refuses another ${key}`, (t) => {
    const refused = (change, pattern) => {
      const planted = plantedBuild(t);
      change(planted);
      assert.throws(() => requireSameBinaries(planted.record, { repo: planted.repo }), pattern);
    };
    const name = path.posix.basename(BINARIES[key]);
    refused(({ repo }) => write(repo, BINARIES[key], 'other bytes'), new RegExp(`B23.*${name} changed`));
    refused(({ record }) => { record.binaries[key].sha256 = sha256('other bytes'); }, new RegExp(`B23.*${name} changed`));
    refused(({ repo }) => fs.rmSync(path.join(repo, BINARIES[key])), new RegExp(`B23.*${name} is missing`));
    for (const entry of [undefined, {}, { path: BINARIES[key], sha256: '' }]) {
      refused(({ record }) => { record.binaries[key] = entry; }, new RegExp(`B23.*no SHA-256 of ${key}`));
    }
  });
}

test('requireSameBinaries refuses a record without binaries', (t) => {
  const { repo } = plantedBuild(t);
  for (const record of [null, {}, { binaries: null }]) assert.throws(() => requireSameBinaries(record, { repo }), /B23.*no SHA-256/);
});

// ---- a lane's project -------------------------------------------------------------------------------------------------

async function readConfiguration(project) {
  const { readRunConfiguration } = await loadApp({ 'src/engine/run-configuration.ts': ['readRunConfiguration'] });
  const read = await readRunConfiguration(project);
  assert.ok(read.ok, JSON.stringify(read));
  return read.configuration;
}

test('seedProject: the bytes of the committed run configuration', async (t) => {
  const project = tempDir(t);
  seedProject(project);
  assert.equal(sha256(fs.readFileSync(path.join(project, CONFIGURATION_FILE))), sha256(fs.readFileSync(COMMITTED)));
  assert.equal(phase16.seedProblem(await readConfiguration(project)), null); // the editor asks no network
});

test('seedProject: with a zoom, everything the application needs to record at it', async (t) => {
  const base = JSON.parse(fs.readFileSync(COMMITTED, 'utf8'));
  const header = fs.readFileSync(path.join(REPO, 'plugins/shared/src/ui/editor_zoom.h'), 'utf8');
  const steps = /kEditorZoomSteps\{([^}]*)\}/.exec(header)[1].split(',').map(Number);
  assert.equal(steps.length, 5);
  for (const [zoomPercent, videoSize] of [[100, { width: 960, height: 600 }], [150, { width: 1440, height: 900 }]]) {
    const project = tempDir(t);
    seedProject(project, { zoomPercent });
    const configuration = await readConfiguration(project);
    assert.deepEqual(configuration.zoomSeed, { relativePath: 'Krate Audio/Profundum/ui_state.json', key: 'zoom_percent', steps });
    // `zoomSeed` only says where the editor keeps its zoom; the editor opens at what the file holds.
    assert.equal(configuration.seeds.length, base.seeds.length + 1);
    assert.deepEqual(configuration.seeds.slice(0, -1), base.seeds); // the update seed stays
    const zoom = configuration.seeds.at(-1);
    assert.equal(zoom.relativePath, configuration.zoomSeed.relativePath);
    assert.deepEqual(JSON.parse(zoom.content), { zoom_percent: zoomPercent });
    // The recorder refuses an editor whose size is not videoSize.
    assert.deepEqual(configuration.capture, { ...base.capture, videoSize });
    assert.deepEqual([configuration.process, configuration.retries, configuration.audibleWindowMs],
      [base.process, base.retries, base.audibleWindowMs]);
  }
});

test('seedProject refuses what is no zoom step of the editor, and writes nothing', (t) => {
  const project = tempDir(t);
  for (const zoomPercent of [1.5, 0, 110, 250, '150', null]) {
    assert.throws(() => seedProject(project, { zoomPercent }), /zoom/, String(zoomPercent));
  }
  assert.deepEqual(fs.readdirSync(project), []);
});
