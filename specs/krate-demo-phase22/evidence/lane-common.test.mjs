// Tests for lane-common.mjs (specs/krate-demo-phase22 tasks.md T040; plan 6 and 10).
// Run: node --test specs/krate-demo-phase22/evidence/lane-common.test.mjs
// Starts tiny Node children only: no application command, plugin, host or FFmpeg.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import * as phase16 from '../../krate-demo-phase16/evidence/lane-common.mjs';
import * as common from './lane-common.mjs';

const {
  abs, laneConfiguration, laneRecords, laneScratch, makeLaneProject, phaseBase, RECORDS_DIR, runApp, runChild, SCRATCH_DIR,
} = common;

const COMMITTED = 'specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json';
const CONFIGURATION_FILE = 'run-configuration.json';

// Plan 10: what is passed on from Phase 16's helpers, and what is this phase's own.
const PASSED_ON = [
  'busyMachine', 'requireTool', 'sha256File', 'writeJson', 'headCommit', 'listing', 'compareListings', 'checkInstallsOff', 'PHASE_TREE',
  'bundleOf', 'loadApp', 'checkList', 'errText', 'abs', 'APP_DIR', 'MAIN_TS', 'TRIALS_DIR', 'readVersioned', 'seedProblem', 'redactor',
  'hostProcesses',
];
const OWN = [
  'RECORDS_DIR', 'SCRATCH_DIR', 'laneRecords', 'laneScratch', 'phaseBase', 'runChild', 'runApp', 'laneConfiguration', 'makeLaneProject',
];

function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p22-common-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  return dir;
}

function write(dir, name, value) {
  const file = path.join(dir, name);
  fs.writeFileSync(file, typeof value === 'string' ? value : JSON.stringify(value));
  return file;
}

// ---- the exports and the paths ----------------------------------------------------------------------------------------

test('the exports are the names of plan 10, passed on by name', () => {
  assert.deepEqual(Object.keys(common).sort(), [...PASSED_ON, ...OWN].sort());
  for (const name of PASSED_ON) assert.equal(common[name], phase16[name], name);
  for (const name of OWN) assert.notEqual(common[name], phase16[name], name);

  const source = fs.readFileSync(path.join(import.meta.dirname, 'lane-common.mjs'), 'utf8');
  const EXPORT_ALL = /^\s*export\s*\*/m;
  assert.doesNotMatch(source, EXPORT_ALL);
  assert.match("import a from 'a';\nexport * from 'b';\n", EXPORT_ALL); // positive control
});

test('the records and the scratch folder are this phase\'s', () => {
  assert.equal(RECORDS_DIR, 'specs/krate-demo-phase22/evidence/records');
  assert.equal(SCRATCH_DIR, 'F:/tmp/krate-demo-phase22');
  assert.equal(laneRecords('b22'), 'specs/krate-demo-phase22/evidence/records/lane-b22');
  assert.equal(laneRecords('b22', 'Q:/work'), 'Q:/work/lane-b22');
  assert.equal(laneScratch('e22'), 'F:/tmp/krate-demo-phase22/lane-e22');
});

test('phaseBase: the hash of the one line, and nothing else', (t) => {
  const dir = tempDir(t);
  const hash = 'a1'.repeat(20);
  const read = (text) => phaseBase(write(dir, 'start.md', text));
  assert.equal(read(`# Start\n\n## Phase base: ${hash}\n\nMore about the base.\n`), hash);
  assert.equal(read(`# Start\r\n\r\n## Phase base: ${hash}\r\n`), hash);
  for (const text of ['# Start\n', `## Phase base: ${hash}\n\n## Phase base: ${'b2'.repeat(20)}\n`, `## Phase base: ${hash.slice(0, 9)}\n`]) {
    assert.throws(() => read(text), /Phase base/, text);
  }
});

test('phaseBase: without an argument, this phase\'s start record', () => {
  const start = fs.readFileSync(path.join(import.meta.dirname, 'records', 'start.md'), 'utf8');
  assert.match(phaseBase(), /^[0-9a-f]{40}$/);
  assert.ok(start.includes(`\n## Phase base: ${phaseBase()}`));
});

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

test('runChild: TEMP and TMP are in this phase\'s scratch folder, whatever env says', async (t) => {
  restoreScratch(t);
  const dir = tempDir(t);
  const code = 'console.log(JSON.stringify([process.env.TEMP, process.env.TMP, process.env.KRATE_P22_TEST ?? null]))';
  const read = async (options) => {
    const end = await runChild('env', process.execPath, ['-e', code], { cwd: dir, guardMs: 30_000, ...options });
    assert.equal(end.exitCode, 0, end.stderr);
    return JSON.parse(end.stdout);
  };
  assert.deepEqual(await read({}), [TEMP, TEMP, null]);
  assert.ok(fs.statSync(TEMP).isDirectory());
  assert.deepEqual(await read({ env: { KRATE_P22_TEST: 'kept' } }), [TEMP, TEMP, 'kept']);
  assert.deepEqual(await read({ env: { TEMP: dir, TMP: dir } }), [TEMP, TEMP, null]);
  assert.deepEqual(await read({ env: { TEMP: dir, temp: dir, Tmp: dir } }), [TEMP, TEMP, null]);
});

test('runChild: the other options and the result are those of Phase 16\'s', async (t) => {
  restoreScratch(t);
  const dir = tempDir(t);
  const log = path.join(dir, 'child.log');
  const code = "console.log('secret ' + process.cwd()); process.exitCode = 3;";
  const end = await runChild('child', process.execPath, ['-e', code],
    { cwd: dir, log, guardMs: 30_000, clean: (s) => s.replace('secret', '<word>') });
  assert.deepEqual([end.label, end.exitCode, end.timedOut, end.stderr], ['child', 3, false, '']);
  assert.match(end.stdout, /^<word> /);
  assert.ok(end.stdout.includes(path.basename(dir)), end.stdout);
  assert.equal(fs.readFileSync(log, 'utf8'), end.stdout);
});

test('runApp: the application\'s command line, with this phase\'s TEMP and TMP', async (t) => {
  restoreScratch(t);
  const dir = tempDir(t);
  // Loaded before the application's entry; it prints the two variables of the child to stderr.
  const preload = write(dir, 'preload.cjs', "process.stderr.write(JSON.stringify([process.env.TEMP, process.env.TMP]) + '\\n');\n");
  const { version } = JSON.parse(fs.readFileSync(abs('apps/krate-demo/package.json'), 'utf8'));
  const env = { NODE_OPTIONS: `--require "${preload.replaceAll('\\', '/')}"`, TEMP: dir, TMP: dir };
  const end = await runApp('version', ['--version'], { env });
  assert.equal(end.exitCode, 0, end.stderr);
  assert.ok(end.stdout.includes(version), end.stdout);
  assert.deepEqual(JSON.parse(end.stderr.split('\n')[0]), [TEMP, TEMP]);
});

// ---- the run configuration --------------------------------------------------------------------------------------------

const sha256 = (bytes) => createHash('sha256').update(bytes).digest('hex');
const committed = () => JSON.parse(fs.readFileSync(abs(COMMITTED), 'utf8'));

test('laneConfiguration: the bytes of the committed run configuration, or of the one in a project', async (t) => {
  const bytes = await laneConfiguration();
  assert.ok(Buffer.isBuffer(bytes));
  assert.equal(sha256(bytes), sha256(fs.readFileSync(abs(COMMITTED))));

  const dir = tempDir(t);
  const text = `${JSON.stringify(committed())}\r\n`;
  write(dir, CONFIGURATION_FILE, text);
  assert.equal((await laneConfiguration(dir)).toString('utf8'), text);
});

// What to plant, and what the problem must name.
const REFUSED = {
  'no file': [null, /run-configuration\.json.*does not exist/],
  'no JSON': ['{', /not UTF-8 JSON/],
  'another version': [{ ...committed(), schemaVersion: 2 }, /schemaVersion 2/],
  'a value out of range': [{ ...committed(), retries: 9 }, /\/retries/],
  'no seeds': [{ ...committed(), seeds: undefined }, /no seeds.*network/],
  'a seed without sessionStartKeys': [
    { ...committed(), seeds: committed().seeds.map((seed) => ({ ...seed, sessionStartKeys: undefined })) }, /sessionStartKeys.*network/],
};
for (const [name, [planted, pattern]] of Object.entries(REFUSED)) {
  test(`laneConfiguration: ${name} is the exit-2 problem, and nothing starts`, async (t) => {
    const dir = tempDir(t);
    if (planted !== null) write(dir, CONFIGURATION_FILE, planted);
    const started = [];
    const lane = async () => makeLaneProject(path.join(dir, 'project'),
      { module: 'a.vst3', host: 'host.exe', sidecar: 'metadata.json', configuration: await laneConfiguration(dir) },
      async (label) => { started.push(label); return { exitCode: 0 }; });
    await assert.rejects(lane(), (err) => {
      assert.match(err.message, pattern);
      assert.equal(err.exitCode, 2);
      return true;
    });
    assert.deepEqual(started, []);
  });
}

// ---- a lane's project -------------------------------------------------------------------------------------------------

const PARTS = { module: 'build/x/Alpha.vst3', host: 'build/x/host.exe', sidecar: 'specs/x/metadata.json' };

/** A runner in place of runApp: `init` makes the folder; notes what the project's run configuration is at each call. */
function plantedRunner(project, ends = {}) {
  const calls = [];
  const file = path.join(project, CONFIGURATION_FILE);
  const run = async (label, args) => {
    calls.push({ args, configuration: fs.existsSync(file) ? fs.readFileSync(file, 'utf8') : null });
    if (args[0] === 'init') fs.mkdirSync(project);
    return { label, exitCode: 0, timedOut: false, wallMs: 1, stdout: '', stderr: '', ...ends[args[0]] };
  };
  return { calls, run };
}

test('makeLaneProject: init, the configuration\'s bytes, then metadata', async (t) => {
  const project = path.join(tempDir(t), 'project');
  const { calls, run } = plantedRunner(project);
  await makeLaneProject(project, { ...PARTS, configuration: Buffer.from('the bytes\r\n') }, run);
  assert.deepEqual(calls, [
    { args: ['init', project, '--module', abs(PARTS.module)], configuration: null },
    { args: ['metadata', project, '--host', abs(PARTS.host), '--sidecar', abs(PARTS.sidecar)], configuration: 'the bytes\r\n' },
  ]);
});

test('makeLaneProject: a command that fails ends it, with the command\'s own words', async (t) => {
  const dir = tempDir(t);
  const make = async (name, ends) => {
    const project = path.join(dir, name);
    const { calls, run } = plantedRunner(project, ends);
    let error;
    await assert.rejects(makeLaneProject(project, { ...PARTS, configuration: Buffer.from('{}') }, run), (err) => { error = err; return true; });
    assert.notEqual(error.exitCode, 2); // something was started
    return { message: error.message, commands: calls.map(({ args }) => args[0]) };
  };
  const init = await make('init-fails', { init: { exitCode: 1, stderr: 'no such module\n' } });
  assert.deepEqual(init.commands, ['init']);
  assert.match(init.message, /init.*exit code 1.*no such module/);
  assert.ok(!fs.existsSync(path.join(dir, 'init-fails', CONFIGURATION_FILE)));

  const metadata = await make('metadata-hangs', { metadata: { exitCode: 1, timedOut: true } });
  assert.deepEqual(metadata.commands, ['init', 'metadata']);
  assert.match(metadata.message, /metadata.*time limit/);
});
