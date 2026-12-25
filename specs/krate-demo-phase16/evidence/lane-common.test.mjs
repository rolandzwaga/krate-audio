// Tests for lane-common.mjs (specs/krate-demo-phase16 tasks.md T015; plan §3.8, §4.1, §7.7).
// Run: node --test specs/krate-demo-phase16/evidence/lane-common.test.mjs
// Starts node and pwsh only: no plugin, host, recorder or FFmpeg.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { setTimeout as sleep } from 'node:timers/promises';

import {
  abs, buildProblems, hostProcesses, laneRecords, laneScratch, phaseBase, readAcceptanceData, readVersioned, redactor,
  runApp, runChild, SCRATCH_DIR, seedProblem, sha256File,
} from './lane-common.mjs';

const EVIDENCE = import.meta.dirname;
const TRIAL_MEMBERS = ['demoFile', 'trialRecord', 'segmentEdit', 'narrationEdit'];

function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-common-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  return dir;
}

function write(dir, name, value) {
  const file = path.join(dir, name);
  fs.writeFileSync(file, typeof value === 'string' ? value : JSON.stringify(value));
  return file;
}

// The settings and temporary folders of a child, all inside the test's folder.
const envIn = (dir) => Object.fromEntries(['TEMP', 'TMP', 'APPDATA', 'LOCALAPPDATA', 'ProgramData'].map((name) => [name, dir]));

const committedDataFiles = () => fs.readdirSync(EVIDENCE).filter((n) => /^acceptance-[a-z0-9]+\.json$/.test(n))
  .map((n) => path.join(EVIDENCE, n));

// The committed data file with the four trial members empty, whether or not the trial has been finished since.
const dataBeforeTrial = () => ({ ...JSON.parse(fs.readFileSync(committedDataFiles()[0], 'utf8')),
  ...Object.fromEntries(TRIAL_MEMBERS.map((name) => [name, null])) });

const FILLED = {
  demoFile: 'specs/krate-demo/trials/a/demo.json', trialRecord: 'specs/krate-demo/trials/a',
  segmentEdit: { segmentId: 's1', actionIndex: 2, member: 'to', value: 0.25 },
  narrationEdit: { narrationId: 'n1', text: 'Another sentence.' },
};

// ---- reading ----------------------------------------------------------------------------------------------------------

test('readVersioned: version 1 is returned, everything else is refused by name', (t) => {
  const dir = tempDir(t);
  const good = write(dir, 'good.json', { schemaVersion: 1, a: 2 });
  assert.deepEqual(readVersioned(good, { what: 'record' }), { schemaVersion: 1, a: 2 });

  const refused = (file, found) => assert.throws(() => readVersioned(file, { what: 'record' }), (err) => {
    assert.equal(err.message, `record ${file}: schemaVersion ${found}, this script reads 1`);
    return true;
  });
  refused(write(dir, 'two.json', { schemaVersion: 2 }), '2');
  refused(write(dir, 'text.json', { schemaVersion: '1' }), '"1"');
  refused(write(dir, 'none.json', { a: 2 }), '(none)');
  refused(write(dir, 'null.json', 'null'), '(none)');

  const noJson = write(dir, 'broken.json', '{ "schemaVersion": 1');
  assert.throws(() => readVersioned(noJson, { what: 'record' }), (err) => err.message.includes(noJson) && /not JSON/.test(err.message));
  const missing = path.join(dir, 'missing.json');
  assert.throws(() => readVersioned(missing, { what: 'record' }), (err) => err.message.includes(missing));
});

test('readAcceptanceData: the committed data files', (t) => {
  const files = committedDataFiles();
  assert.ok(files.length > 0);
  for (const file of files) {
    assert.deepEqual(readAcceptanceData(file, { needsTrial: false }), JSON.parse(fs.readFileSync(file, 'utf8')));
  }
  const dir = tempDir(t);
  const open = write(dir, 'open.json', dataBeforeTrial());
  assert.deepEqual(readAcceptanceData(open, { needsTrial: false }), dataBeforeTrial());
  assert.throws(() => readAcceptanceData(open, { needsTrial: true }), (err) => {
    for (const name of [open, ...TRIAL_MEMBERS]) assert.ok(err.message.includes(name), `${name} in: ${err.message}`);
    return true;
  });
  const filled = write(dir, 'filled.json', { ...dataBeforeTrial(), ...FILLED });
  assert.equal(readAcceptanceData(filled, { needsTrial: true }).segmentEdit.value, 0.25);
});

test('readAcceptanceData: what it refuses', (t) => {
  const dir = tempDir(t);
  const base = { ...dataBeforeTrial(), ...FILLED };
  const refused = (change, pattern) => {
    const file = write(dir, 'data.json', { ...base, ...change });
    assert.throws(() => readAcceptanceData(file, { needsTrial: false }), (err) => {
      assert.ok(err.message.includes(file), err.message);
      assert.match(err.message, pattern);
      return true;
    }, JSON.stringify(change));
  };
  refused({ schemaVersion: 2, extra: 1 }, /schemaVersion 2, this script reads 1$/);
  refused({ extra: 1 }, /unknown member extra/);
  refused({ bundle: undefined }, /member bundle is missing/); // JSON.stringify drops an undefined member
  refused({ narrationEdit: undefined }, /member narrationEdit is missing/);
  refused({ host: null }, /host /);
  refused({ bundle: 'C:/a/Alpha.vst3' }, /bundle /);
  refused({ bundle: 'C:Alpha.vst3' }, /bundle /);
  refused({ bundle: '/a/Alpha.vst3' }, /bundle /);
  refused({ sidecar: 'plugins/../../metadata.json' }, /sidecar /);
  refused({ host: 'build\\bin\\host.exe' }, /host /);
  refused({ demoFile: '../demo.json' }, /demoFile /);
  refused({ trialRecord: '' }, /trialRecord /);
  refused({ manual: { ...base.manual, file: '/manual.html' } }, /manual\.file /);
  refused({ manual: { file: base.manual.file } }, /member manual\.url is missing/);
  refused({ manual: { ...base.manual, url: 'manual.html' } }, /manual\.url /);
  refused({ manual: null }, /manual /);
  refused({ plugin: 'Alpha' }, /plugin /);
  refused({ plugin: 'alpha/..' }, /plugin /);
  refused({ runConfiguration: 'specs/alpha/configuration.json' }, /runConfiguration /);
  refused({ runConfiguration: 'specs/alpha/other-run-configuration.json' }, /runConfiguration /);
  const edit = (change) => ({ segmentEdit: { ...FILLED.segmentEdit, ...change } });
  refused(edit({ member: 'from' }), /segmentEdit\.member /);
  refused(edit({ value: 1.01 }), /segmentEdit\.value /);
  refused(edit({ value: -0.01 }), /segmentEdit\.value /);
  refused(edit({ value: '0.5' }), /segmentEdit\.value /);
  refused(edit({ actionIndex: -1 }), /segmentEdit\.actionIndex /);
  refused(edit({ actionIndex: 0.5 }), /segmentEdit\.actionIndex /);
  refused(edit({ segmentId: '' }), /segmentEdit\.segmentId /);
  refused(edit({ note: 'x' }), /unknown member segmentEdit\.note/);
  refused({ narrationEdit: { narrationId: 'n1', text: '' } }, /narrationEdit\.text /);
});

test('phaseBase: the commit in this phase\'s start record', () => {
  const start = fs.readFileSync(path.join(EVIDENCE, 'records', 'start.md'), 'utf8');
  assert.match(phaseBase(), /^[0-9a-f]{40}$/);
  assert.ok(start.includes(`Phase base: ${phaseBase()}`));
});

test('seedProblem', () => {
  for (const file of committedDataFiles()) {
    const { runConfiguration } = readAcceptanceData(file, { needsTrial: false });
    assert.equal(seedProblem(JSON.parse(fs.readFileSync(abs(runConfiguration), 'utf8'))), null);
  }
  const seed = { relativePath: 'a.json', content: '{}' };
  for (const configuration of [{}, { seeds: [] }, { seeds: [seed] }, { seeds: [{ ...seed, sessionStartKeys: [] }] }]) {
    const problem = seedProblem(configuration);
    assert.ok(typeof problem === 'string' && problem !== '', JSON.stringify(configuration));
  }
  assert.equal(seedProblem({ seeds: [seed, { ...seed, sessionStartKeys: ['last'] }] }), null);
});

// ---- the build record -------------------------------------------------------------------------------------------------

test('buildProblems', (t) => {
  const dir = tempDir(t);
  const binary = (name) => {
    const file = write(dir, name, name);
    return { path: file, bytes: name.length, sha256: sha256File(file) };
  };
  const record = { schemaVersion: 1, lane: 'b16', plugin: 'alpha', head: 'a'.repeat(40), pass: true,
    binaries: { host: binary('host.exe'), plugin: binary('alpha.bin') } };
  const asked = [];
  const same = (commit) => { asked.push(commit); return 0; };
  const one = (changed, seams, pattern) => {
    const problems = buildProblems(changed, seams);
    assert.equal(problems.length, 1, problems.join(' | '));
    assert.match(problems[0], pattern);
  };

  assert.deepEqual(buildProblems(record, { gitDiffQuiet: same }), []);
  assert.deepEqual(asked, [record.head]);

  one({ ...record, pass: false }, { gitDiffQuiet: same }, /did not pass/);
  one(record, { gitDiffQuiet: () => 1 }, /changed since/);
  one(record, { gitDiffQuiet: () => 128 }, /commit a{40} /);
  one({ ...record, head: '--output=x' }, { gitDiffQuiet: () => assert.fail('git was asked') }, /no commit/);
  one({ ...record, binaries: { host: record.binaries.host } }, { gitDiffQuiet: same }, /plugin/);
  one(record, { gitDiffQuiet: same, sha256: (file) => (file.includes('host.exe') ? 'f'.repeat(64) : sha256File(file)) }, /host\.exe.*changed/);
  fs.writeFileSync(record.binaries.plugin.path, 'other');
  one(record, { gitDiffQuiet: same }, /alpha\.bin.*changed/);
  fs.rmSync(record.binaries.plugin.path);
  one(record, { gitDiffQuiet: same }, /alpha\.bin.*missing/);
});

test('buildProblems: git says that an unknown commit is unknown', (t) => {
  const file = write(tempDir(t), 'a.bin', 'a');
  const binary = { path: file, bytes: 1, sha256: sha256File(file) };
  const problems = buildProblems({ head: '0'.repeat(40), pass: true, binaries: { host: binary, plugin: binary } });
  assert.equal(problems.length, 1, problems.join(' | '));
  assert.match(problems[0], /commit 0{40} /);
});

// ---- redaction --------------------------------------------------------------------------------------------------------

test('redactor', () => {
  const folder = 'Q:\\My Recordings\\voices (new)';
  const clean = redactor(folder, '<voices>');
  assert.equal(clean(`read ${folder}\\a.wav`), 'read <voices>\\a.wav');
  assert.equal(clean('read Q:/My Recordings/voices (new)/a.wav'), 'read <voices>/a.wav');
  assert.equal(clean(JSON.stringify({ file: `${folder}\\a.wav` })), '{"file":"<voices>\\\\a.wav"}');
  assert.equal(clean('q:\\MY recordings/VOICES (NEW) twice Q:/my recordings\\voices (new)'), '<voices> twice <voices>');
  assert.equal(redactor(`${folder}\\`, '<voices>')(`${folder}\\a.wav`), '<voices>\\a.wav');
  assert.equal(redactor(folder, '$&')(folder), '$&');

  const other = { text: 'Q:\\My Recordings', list: [1, null, true], deep: { a: 'voices (new)' } };
  assert.deepEqual(clean(other), other);
  assert.deepEqual(clean({ a: [{ b: `${folder}\\x`, n: 3 }], [folder]: null }), { a: [{ b: '<voices>\\x', n: 3 }], '<voices>': null });
});

test('redactor: the real path behind a junction is replaced too', (t) => {
  const dir = tempDir(t);
  const real = path.join(dir, 'real');
  const link = path.join(dir, 'link');
  fs.mkdirSync(real);
  fs.symlinkSync(real, link, 'junction');
  assert.equal(redactor(link, '<keep>')(`${link} | ${fs.realpathSync.native(real)}`), '<keep> | <keep>');
});

// ---- children ---------------------------------------------------------------------------------------------------------

test('runApp: the log on disk holds only the replaced text', async (t) => {
  const dir = tempDir(t);
  const log = path.join(dir, 'logs', 'version.log');
  const { version } = JSON.parse(fs.readFileSync(abs('apps/krate-demo/package.json'), 'utf8'));
  const result = await runApp('version', ['--version'], { env: envIn(dir), log, clean: (s) => s.replaceAll(version, '<version>') });
  assert.equal(result.exitCode, 0, result.stderr);
  assert.equal(result.timedOut, false);
  assert.equal(result.label, 'version');
  assert.ok(result.wallMs > 0);
  const text = fs.readFileSync(log, 'utf8');
  assert.ok(text.includes('<version>'), text);
  assert.ok(!text.includes(version), text);
  assert.ok(result.stdout.includes('<version>') && !result.stdout.includes(version), result.stdout);
});

function alive(pid) {
  try {
    process.kill(pid, 0);
    return true;
  } catch {
    return false;
  }
}

test('runChild: a child over its guard is ended with its process tree', async (t) => {
  const dir = tempDir(t);
  const code = `const wait = 'setInterval(() => {}, 1000)';
    const child = require('node:child_process').spawn(process.execPath, ['-e', wait], { stdio: 'ignore' });
    console.log(process.pid + ' ' + child.pid);
    eval(wait);`;
  const result = await runChild('tree', process.execPath, ['-e', code], { cwd: dir, env: envIn(dir), log: path.join(dir, 'tree.log'), guardMs: 4000 });
  assert.equal(result.timedOut, true);
  const pids = result.stdout.trim().split(' ').map(Number);
  assert.equal(pids.length, 2, result.stdout);
  assert.ok(pids.every((pid) => pid > 0), result.stdout);
  for (let i = 0; i < 50 && pids.some(alive); ++i) await sleep(100);
  assert.deepEqual(pids.filter(alive), []);
});

test('runChild: stdin has ended, the exit code and both outputs come back', async (t) => {
  const dir = tempDir(t);
  const log = path.join(dir, 'stdin.log');
  const code = "process.stdin.resume().on('end', () => { console.log('end'); console.error('err'); process.exitCode = 3; });";
  const result = await runChild('stdin', process.execPath, ['-e', code], { cwd: dir, env: envIn(dir), log, guardMs: 30_000 });
  assert.deepEqual({ ...result, wallMs: 0 },
    { label: 'stdin', exitCode: 3, timedOut: false, wallMs: 0, stdout: 'end\n', stderr: 'err\n' });
  assert.equal(fs.readFileSync(log, 'utf8'), 'end\nerr\n');
});

test('runChild: a program that does not exist has no exit code and says why', async (t) => {
  const dir = tempDir(t);
  const result = await runChild('none', path.join(dir, 'none.exe'), [], { cwd: dir, env: envIn(dir), log: path.join(dir, 'none.log'), guardMs: 30_000 });
  assert.equal(result.exitCode, null);
  assert.match(result.stderr, /ENOENT/);
});

test('runChild: TEMP and TMP are in the scratch folder, and env wins in any letter case', async (t) => {
  const dir = tempDir(t);
  const code = "console.log(JSON.stringify([process.env.TEMP, process.env.TMP, process.env.PROGRAMDATA]))";
  const read = async (env) => JSON.parse((await runChild('env', process.execPath, ['-e', code], { cwd: dir, env, guardMs: 30_000 })).stdout);
  assert.deepEqual(await read(envIn(dir)), [dir, dir, dir]);
  assert.deepEqual(await read({ temp: dir, Tmp: dir, programdata: dir }), [dir, dir, dir]);

  // The default writes nothing but the folder itself; what was not there before goes again.
  const temp = path.resolve(SCRATCH_DIR, 'tmp');
  const made = [temp, path.dirname(temp)].filter((d) => !fs.existsSync(d));
  t.after(() => { for (const d of made) if (fs.readdirSync(d).length === 0) fs.rmdirSync(d); });
  assert.deepEqual((await read({ ProgramData: dir })), [temp, temp, dir]);
  assert.ok(fs.statSync(temp).isDirectory());
});

test('hostProcesses: lists a running child, not an ended one, and throws when it cannot look', async (t) => {
  const child = spawn(process.execPath, ['-e', 'setInterval(() => {}, 1000)'], { stdio: 'ignore', windowsHide: true });
  t.after(() => child.kill());
  await once(child, 'spawn');
  const entry = hostProcesses('node.exe').find((p) => p.startsWith(`${child.pid}@`));
  assert.match(entry ?? '', /^\d+@\d{4}-\d\d-\d\dT/);
  child.kill();
  await once(child, 'exit');
  assert.ok(!hostProcesses('node.exe').includes(entry));
  assert.deepEqual(hostProcesses('no-such-program-of-krate-demo.exe'), []);
  assert.throws(() => hostProcesses('node.exe', 'no-such-shell-of-krate-demo'), /process list/);
});

// ---- paths and names --------------------------------------------------------------------------------------------------

test('paths: every folder carries the plugin\'s name', () => {
  assert.equal(laneRecords('alpha', 'v16'), 'specs/krate-demo-phase16/evidence/records/lane-v16-alpha');
  assert.equal(laneRecords('beta', 'a16', 'X:/records'), 'X:/records/lane-a16-beta');
  assert.equal(laneScratch('alpha', 'a16'), 'F:/tmp/krate-demo-phase16/alpha/lane-a16');
});

// The rule of tools/lint-demo-plugin-names.js: the folders of plugins/ but `shared`, in any letter case.
const pluginNames = () => fs.readdirSync(abs('plugins'), { withFileTypes: true })
  .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
const nameHits = (dir) => fs.readdirSync(dir).filter((n) => n.endsWith('.mjs')).flatMap((n) => {
  const text = fs.readFileSync(path.join(dir, n), 'utf8').toLowerCase();
  return pluginNames().filter((name) => text.includes(name)).map((name) => `${n}: ${name}`);
});

test('no plugin name in any script of this folder', (t) => {
  assert.ok(fs.existsSync(path.join(EVIDENCE, 'lane-common.mjs')));
  assert.deepEqual(nameHits(EVIDENCE), []);
  const dir = tempDir(t); // positive control
  const [name] = pluginNames();
  write(dir, 'planted.mjs', `// ${name.toUpperCase()}\n`);
  assert.deepEqual(nameHits(dir), [`planted.mjs: ${name}`]);
});
