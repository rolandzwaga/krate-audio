// Tests for lane-b16-build.mjs (specs/krate-demo-phase16 tasks.md T023; plan §3.13, §3.15).
// Run: node --test specs/krate-demo-phase16/evidence/lane-b16-build.test.mjs
// Nothing is built and git is not asked: every case gives main() a planted repository in a temporary folder.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { main } from './lane-b16-build.mjs';
import { abs, buildProblems, PHASE_TREE, phaseBase, sha256File } from './lane-common.mjs';

const HEAD = 'a'.repeat(40);
const SWITCHES = ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];
const HOST = `${PHASE_TREE}/bin/Release/krate_demo_host.exe`;
const bundleFor = (name) => `${PHASE_TREE}/VST3/Release/${name}.vst3`;
const binaryFor = (name) => `${bundleFor(name)}/Contents/x86_64-win/${name}.vst3`;
const recordDir = (plugin) => `specs/krate-demo-phase16/evidence/records/lane-b16-${plugin}`;

const dataFor = (name, changes = {}) => ({
  schemaVersion: 1, plugin: name.toLowerCase(), bundle: bundleFor(name), host: HOST, sidecar: 'planted/metadata.json',
  runConfiguration: 'planted/run-configuration.json', manual: { file: 'planted/manual.html', url: 'https://example.com/manual.html' },
  demoFile: null, trialRecord: null, segmentEdit: null, narrationEdit: null, ...changes,
});

// A planted repository: the phase tree's cache, the binaries of two plugins, one data file each and an earlier record.
function plant(t, { on } = {}) {
  const repo = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-b16-'));
  t.after(() => fs.rmSync(repo, { recursive: true, force: true }));
  const write = (name, content) => {
    const file = path.join(repo, name);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, typeof content === 'string' ? content : JSON.stringify(content));
    return file;
  };
  write(`${PHASE_TREE}/CMakeCache.txt`, `${SWITCHES.map((s) => `${s}:BOOL=${s === on ? 'ON' : 'OFF'}`).join('\n')}\n`);
  write(HOST, 'the host');
  for (const name of ['Alpha', 'Beta']) write(binaryFor(name), `the plugin ${name}`);
  write(`${recordDir('alpha')}/result.json`, { earlier: true });
  write(`${recordDir('alpha')}/old.log`, 'earlier');
  return { repo, write, alpha: write('alpha.json', dataFor('Alpha')), beta: write('beta.json', dataFor('Beta')) };
}

const listTree = (dir) => fs.readdirSync(dir, { recursive: true, withFileTypes: true }).map((e) => {
  const file = path.join(e.parentPath, e.name);
  return e.isDirectory() ? file : `${file} ${fs.statSync(file).mtimeMs} ${sha256File(file)}`;
}).sort();

const ended = (exitCode) => ({ command: 'planted', exitCode, error: null, log: 'planted.log' });

// main() on the planted repository; { code, lines, builds, warned }.
function lane(repo, argv, seams = {}) {
  const lines = [];
  const builds = [];
  const warned = [];
  const code = main(argv, {
    repo,
    say: (line) => lines.push(line),
    busy: () => null,
    head: () => HEAD,
    problems: () => [],
    build: (tree, targets, log) => {
      builds.push({ tree, targets, log });
      fs.writeFileSync(log, 'planted build'); // its folder is there
      return ended(0);
    },
    warnings: (buildLog, log) => {
      warned.push({ buildLog, log });
      return ended(0);
    },
    ...seams,
  });
  return { code, lines, builds, warned };
}

const readRecord = (repo, plugin) => JSON.parse(fs.readFileSync(path.join(repo, recordDir(plugin), 'result.json'), 'utf8'));

// Exit 2, nothing built, nothing changed on disk, and the reason in the last line.
function assertRefused(repo, argv, seams, pattern) {
  const before = listTree(repo);
  const { code, lines, builds, warned } = lane(repo, argv, seams);
  assert.equal(code, 2, lines.join('\n'));
  assert.match(lines.at(-1), /^lane-b16: refused: /);
  assert.match(lines.at(-1), pattern);
  assert.deepEqual([builds, warned], [[], []]);
  assert.deepEqual(listTree(repo), before);
}

test('the target is the bundle\'s name; another plugin gives another target and leaves the first record alone', (t) => {
  const { repo, alpha, beta } = plant(t);
  const first = lane(repo, [alpha]);
  assert.equal(first.code, 0, first.lines.join('\n'));
  assert.deepEqual(first.builds.map((b) => b.targets), [['Alpha', 'krate_demo_host']]);
  assert.equal(path.resolve(first.builds[0].tree), path.resolve(repo, PHASE_TREE));

  const kept = listTree(path.join(repo, recordDir('alpha')));
  const second = lane(repo, [beta]);
  assert.equal(second.code, 0, second.lines.join('\n'));
  assert.deepEqual(second.builds.map((b) => b.targets), [['Beta', 'krate_demo_host']]);
  assert.equal(readRecord(repo, 'beta').binaries.plugin.path, binaryFor('Beta'));
  assert.deepEqual(listTree(path.join(repo, recordDir('alpha'))), kept);
});

test('installs on: refused before anything is built or written', (t) => {
  for (const on of SWITCHES) {
    const { repo, alpha } = plant(t, { on });
    assertRefused(repo, [alpha], {}, new RegExp(on));
  }
});

test('no configured phase tree: refused', (t) => {
  const { repo, alpha } = plant(t);
  fs.rmSync(path.join(repo, PHASE_TREE, 'CMakeCache.txt'));
  assertRefused(repo, [alpha], {}, /CMakeCache\.txt missing/);
});

test('busy: refused', (t) => {
  const { repo, alpha } = plant(t);
  assertRefused(repo, [alpha], { busy: () => 'planted.exe runs' }, /busy: planted\.exe runs/);
});

test('usage, a data file of version 2 and one whose binaries this build does not make: refused', (t) => {
  const { repo, write, alpha } = plant(t);
  assertRefused(repo, [], {}, /usage: .*<data file>/);
  assertRefused(repo, [alpha, alpha], {}, /usage: /);
  assertRefused(repo, [write('two.json', dataFor('Alpha', { schemaVersion: 2 }))], {}, /schemaVersion 2, this script reads 1/);
  assertRefused(repo, [write('bundle.json', dataFor('Alpha', { bundle: 'build/other/Alpha.vst3' }))], {}, /bundle build\/other\/Alpha\.vst3/);
  assertRefused(repo, [write('ending.json', dataFor('Alpha', { bundle: `${PHASE_TREE}/Alpha` }))], {}, /bundle /);
  assertRefused(repo, [write('host.json', dataFor('Alpha', { host: 'build/other/host.exe' }))], {}, /host build\/other\/host\.exe/);
});

test('a passed build: the frozen shape with both hashes', (t) => {
  const { repo, alpha } = plant(t);
  const { code, lines, warned } = lane(repo, [alpha]);
  assert.equal(code, 0, lines.join('\n'));
  assert.match(lines.at(-1), /^lane-b16: PASS (\d+)\/\1 checks$/);

  const record = readRecord(repo, 'alpha');
  const binary = (name) => ({ path: name, bytes: fs.statSync(path.join(repo, name)).size, sha256: sha256File(path.join(repo, name)) });
  assert.deepEqual(record, {
    schemaVersion: 1, lane: 'b16', plugin: 'alpha', head: HEAD, phaseBase: phaseBase(), pass: true,
    binaries: { host: binary(HOST), plugin: binary(binaryFor('Alpha')) }, build: ended(0), warnings: ended(0),
  });
  assert.deepEqual(Object.keys(record),
    ['schemaVersion', 'lane', 'plugin', 'head', 'phaseBase', 'pass', 'binaries', 'build', 'warnings']);
  assert.equal(warned[0].buildLog, ended(0).log, 'the log the build named is the one that is checked');
  assert.ok(!fs.existsSync(path.join(repo, recordDir('alpha'), 'old.log')), 'nothing of the earlier run stays');

  // The next lanes read it through buildProblems.
  const rooted = Object.fromEntries(Object.entries(record.binaries).map(([k, b]) => [k, { ...b, path: path.join(repo, b.path) }]));
  assert.deepEqual(buildProblems({ ...record, binaries: rooted }, { gitDiffQuiet: () => 0 }), []);
});

// Exit 1, a record with pass false, and exactly these checks named as failed.
function assertFailed(result, repo, ids) {
  assert.equal(result.code, 1, result.lines.join('\n'));
  assert.ok(result.lines.at(-1).startsWith(`lane-b16: FAIL ${ids.join(', ')} (`), result.lines.at(-1));
  const record = readRecord(repo, 'alpha');
  assert.equal(record.pass, false);
  return record;
}

test('a warning: pass false', (t) => {
  const { repo, alpha } = plant(t);
  const record = assertFailed(lane(repo, [alpha], { warnings: () => ended(1) }), repo, ['build.warnings', 'usable']);
  assert.equal(record.warnings.exitCode, 1);
});

test('a failed build: pass false, and the binaries of an earlier build are not recorded', (t) => {
  for (const exitCode of [1, null]) {
    const { repo, alpha } = plant(t);
    const result = lane(repo, [alpha], { build: () => ended(exitCode) });
    const record = assertFailed(result, repo, ['build', 'build.warnings', 'binary.host', 'binary.plugin', 'usable']);
    assert.deepEqual(record.binaries, { host: null, plugin: null });
    assert.deepEqual([record.build.exitCode, record.warnings], [exitCode, null]);
    assert.deepEqual(result.warned, []);
  }
});

test('a missing binary: pass false, the other one recorded', (t) => {
  for (const [key, file, other] of [['host', HOST, 'plugin'], ['plugin', binaryFor('Alpha'), 'host']]) {
    const { repo, alpha } = plant(t);
    fs.rmSync(path.join(repo, file));
    const result = lane(repo, [alpha]);
    const record = assertFailed(result, repo, [`binary.${key}`, 'usable']);
    assert.equal(record.binaries[key], null);
    assert.match(record.binaries[other].sha256, /^[0-9a-f]{64}$/);
    assert.ok(result.lines.some((l) => l.startsWith(`FAIL binary.${key}`) && l.includes(file)), result.lines.join('\n'));
  }
});

test('a record the next lanes would refuse, e.g. a build of uncommitted sources: pass false', (t) => {
  const { repo, alpha } = plant(t);
  const asked = [];
  const problems = (record) => {
    asked.push([record.head, record.pass, record.binaries.host.path]);
    return ['dsp: changed since the build'];
  };
  const result = lane(repo, [alpha], { problems });
  assertFailed(result, repo, ['usable']);
  assert.deepEqual(asked, [[HEAD, true, HOST]]);
  assert.ok(result.lines.some((l) => l.includes('dsp: changed since the build')));
});

test('no plugin name in the script, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(abs('plugins'), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`a build of ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['lane-b16-build.mjs', 'lane-b16-build.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(path.join(import.meta.dirname, file), 'utf8')), [], file);
  }
});
