// Tests for lane-b22.mjs (specs/krate-demo-phase22 tasks.md T057; plan sections 6 and 10; spec SC-031).
// Run: node --test specs/krate-demo-phase22/evidence/lane-b22.test.mjs
// Nothing is built and no application command, host or plugin is started: every case gives main() a planted repository in a
// temporary folder and seams that write down what the lane asked for and plant what the command would have written.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { DEMO_TYPES } from '../../../apps/krate-demo/src/validator/demo-types.ts';
import { main } from './lane-b22.mjs';
import { abs, laneConfiguration, PHASE_TREE, phaseBase, sha256File } from './lane-common.mjs';
import { changedCopy } from './trial-rules.mjs';

const TREE = 'build/krate-demo-probes';
const OUT = 'specs/krate-demo-phase22/evidence/records/lane-b22';
const HEAD = 'a'.repeat(40);
const SWITCHES = { VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF', KRATE_PRESENTATION_API: 'ON' };
const HOST = `${TREE}/bin/Release/krate_demo_host.exe`;
const BUNDLE = `${TREE}/VST3/Release/Profundum.vst3`;
const BINARY = `${BUNDLE}/Contents/x86_64-win/Profundum.vst3`;
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const EXAMPLES = ['product_overview', 'full_feature_walkthrough', 'feature_deep_dive', 'preset_showcase', 'sound_design_tutorial',
  'promotional_clip', 'feature_update'].map((type) => `apps/krate-demo/authoring/examples/profundum/type-${type}.json`);
const COMMITTED_CONFIGURATION = 'specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json';
const SNAPSHOT = JSON.parse(fs.readFileSync(
  abs('apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json'), 'utf8'));

const FOUR_LINES = [
  { entity: 'plugin', change: 'version', from: '1.1.3.0', to: '1.1.3.1' },
  { entity: 'plugin', change: 'bundle', from: '0'.repeat(64), to: '1'.repeat(64) },
  { entity: 'parameter', change: 'added', id: 'a.parameter' },
  { entity: 'preset', change: 'added', id: 'a-preset' },
];
const CHANGES = { schemaVersion: 1, pluginId: 'profundum', from: {}, to: {}, changes: FOUR_LINES };

// A planted repository: the phase tree's cache and binaries, the lane's inputs and an earlier record; and a scratch folder.
function plant(t, switches = {}) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-b22-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  const repo = path.join(root, 'repo');
  const scratch = path.join(root, 'scratch');
  const write = (name, content) => {
    fs.mkdirSync(path.dirname(path.join(repo, name)), { recursive: true });
    fs.writeFileSync(path.join(repo, name), content);
  };
  write(`${TREE}/CMakeCache.txt`, Object.entries({ ...SWITCHES, ...switches }).filter(([, value]) => value !== null)
    .map(([name, value]) => `${name}:BOOL=${value}\n`).join(''));
  for (const file of [HOST, BINARY, SIDECAR, ...EXAMPLES]) write(file, `planted ${file}`);
  write(`${OUT}/earlier.log`, 'earlier');
  fs.mkdirSync(path.join(scratch, 'project'), { recursive: true });
  fs.writeFileSync(path.join(scratch, 'project', 'earlier.txt'), 'earlier');
  return { root, repo, scratch };
}

const listTree = (dir) => fs.readdirSync(dir, { recursive: true, withFileTypes: true }).map((e) => {
  const file = path.join(e.parentPath, e.name);
  return e.isDirectory() ? file : `${file} ${fs.statSync(file).mtimeMs} ${sha256File(file)}`;
}).sort();

const ended = (exitCode, log = 'planted.log') => ({ command: 'planted', exitCode, error: null, log });

// main() on the planted repository; { code, lines, steps }. `ends` gives an application command another end, by the name of
// its log; `changes` is what the pack made with --changes-from gets as changes.json, null for none; `changesAlways` puts
// it into the other pack too; `snapshot` is what `metadata` writes.
async function lane({ repo, scratch }, {
  argv = [], ends = {}, changes = CHANGES, changesAlways = false, snapshot = SNAPSHOT, ...seams
} = {}) {
  const lines = [];
  const steps = [];
  const project = path.join(scratch, 'project');
  const writeIn = (dir, name, value) => {
    fs.mkdirSync(dir, { recursive: true });
    fs.writeFileSync(path.join(dir, name), JSON.stringify(value));
  };
  const app = async (label, args, { log, clean }) => {
    assert.equal(clean(path.join(os.homedir(), 'x')), `<home>${path.sep}x`);
    const configuration = path.join(project, 'run-configuration.json');
    steps.push([args, fs.existsSync(configuration) ? sha256File(configuration) : null]);
    let stdout = '';
    if (args[0] === 'init') {
      assert.ok(!fs.existsSync(project), 'nothing of the earlier run stays');
      fs.mkdirSync(project, { recursive: true });
    } else if (args[0] === 'metadata') {
      const again = fs.existsSync(path.join(project, 'metadata'));
      stdout = `the report\n${again ? 'no change\n' : ''}work directory: x\n`;
      writeIn(path.join(project, 'metadata'), 'plugin-metadata.json', snapshot);
    } else if (args[0] === 'export-pack') {
      const pack = path.join(args[args.indexOf('--out') + 1], 'profundum-authoring-pack');
      writeIn(pack, 'catalog.json', {});
      if (changes !== null && (changesAlways || args.includes('--changes-from'))) writeIn(pack, 'changes.json', changes);
    }
    return { label, exitCode: 0, timedOut: false, wallMs: 1, stdout, stderr: '', ...ends[path.basename(log, '.log')] };
  };
  const code = await main(argv, {
    repo,
    scratch,
    say: (line) => lines.push(line),
    busy: () => null,
    hosts: () => [],
    tool: () => {},
    head: () => HEAD,
    build: (tree, targets, log) => {
      steps.push(['build', tree, targets]);
      return ended(0, log);
    },
    warnings: (log) => {
      steps.push(['warnings', log]);
      return ended(0);
    },
    app,
    ...seams,
  });
  return { code, lines, steps };
}

const readRecord = (repo) => JSON.parse(fs.readFileSync(path.join(repo, OUT, 'result.json'), 'utf8'));

// ---- the steps --------------------------------------------------------------------------------------------------------

test('a good run: the steps of plan 10, in order, with their exact arguments', async (t) => {
  const planted = plant(t);
  const { repo, scratch } = planted;
  const { code, lines, steps } = await lane(planted);
  assert.equal(code, 0, lines.join('\n'));

  const inRepo = (p) => path.resolve(repo, p);
  const project = path.join(scratch, 'project');
  const old = path.join(scratch, 'old-snapshot.json');
  const metadata = ['metadata', project, '--host', inRepo(HOST), '--sidecar', inRepo(SIDECAR)];
  const seeded = sha256File(COMMITTED_CONFIGURATION);
  const [build, warnings, ...commands] = steps;
  assert.deepEqual([build[0], path.resolve(build[1]), build[2]], ['build', inRepo(TREE), ['krate_demo_host', 'Profundum']]);
  assert.deepEqual([warnings[0], path.resolve(warnings[1])], ['warnings', inRepo(`${OUT}/build.log`)]);
  // The second member is the hash of the project's run configuration when the command starts.
  assert.deepEqual(commands, [
    [['init', project, '--module', inRepo(BUNDLE)], null],
    [metadata, seeded],
    [metadata, seeded],
    [['export-pack', project, '--out', path.join(scratch, 'pack')], seeded],
    [['export-pack', project, '--out', path.join(scratch, 'pack-with-changes'), '--changes-from', old], seeded],
    [['catalog-diff', old, path.join(project, 'metadata', 'plugin-metadata.json'),
      ...EXAMPLES.flatMap((file) => ['--demo', inRepo(file)])], seeded],
  ]);
  assert.deepEqual(JSON.parse(fs.readFileSync(old, 'utf8')), changedCopy(SNAPSHOT));
});

test('a passed lane: the last line and the record, and nothing of the earlier run', async (t) => {
  const planted = plant(t);
  const { repo, scratch } = planted;
  const { code, lines } = await lane(planted);
  assert.equal(code, 0, lines.join('\n'));
  assert.match(lines.at(-1), /^lane-b22: PASS (\d+)\/\1 checks$/);

  const record = readRecord(repo);
  assert.deepEqual([record.schemaVersion, record.lane, record.head, record.phaseBase, record.passed, record.lastLine],
    [1, 'b22', HEAD, phaseBase(), true, lines.at(-1)]);
  assert.ok(record.checks.length > 0 && record.checks.every((c) => c.pass));
  assert.deepEqual(record.binaries, {
    host: { path: HOST, sha256: sha256File(path.join(repo, HOST)) },
    plugin: { path: BINARY, sha256: sha256File(path.join(repo, BINARY)) },
  });
  assert.deepEqual(record.oldSnapshot, { origin: 'changed copy', sha256: sha256File(path.join(scratch, 'old-snapshot.json')) });
  assert.deepEqual(record.changes, FOUR_LINES);
  assert.deepEqual(record.commands.map((c) => c.log),
    ['init', 'metadata', 'metadata-again', 'export-pack', 'export-pack-changes', 'catalog-diff'].map((name) => `${name}.log`));
  assert.ok(!fs.existsSync(path.join(repo, OUT, 'earlier.log')));
});

test('in the real repository the bundle is the one of the phase tree, by its full path', () => {
  assert.equal(PHASE_TREE, TREE);
  const root = fileURLToPath(new URL('../../../', import.meta.url));
  assert.equal(abs(BUNDLE), path.join(root, 'build', 'krate-demo-probes', 'VST3', 'Release', 'Profundum.vst3'));
});

test('the seven examples are the types of the application without the one that walkthrough.json shows', () => {
  assert.deepEqual(EXAMPLES.map((file) => path.basename(file, '.json').slice('type-'.length)),
    DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough'));
});

// ---- refusals ---------------------------------------------------------------------------------------------------------

// Exit 2, nothing started, nothing changed on disk, and the reason in the last line.
async function assertRefused(planted, seams, pattern) {
  const before = listTree(planted.root);
  const { code, lines, steps } = await lane(planted, seams);
  assert.equal(code, 2, lines.join('\n'));
  assert.match(lines.at(-1), /^lane-b22: refused: /);
  assert.match(lines.at(-1), pattern);
  assert.deepEqual(steps, []);
  assert.deepEqual(listTree(planted.root), before);
}

const throwing = (message) => () => { throw new Error(message); };

test('a busy machine, a host that runs, an unreadable process list and a missing CMake: refused', async (t) => {
  const planted = plant(t);
  await assertRefused(planted, { busy: () => 'planted.exe runs' }, /busy: planted\.exe runs/);
  await assertRefused(planted, { hosts: () => ['4711@then'] }, /krate_demo_host.*4711@then/);
  await assertRefused(planted, { hosts: throwing('process list unreadable') }, /process list unreadable/);
  await assertRefused(planted, { tool: throwing('cmake missing') }, /cmake missing/);
});

test('no tree, an install switch that is not OFF, KRATE_PRESENTATION_API that is not ON: refused', async (t) => {
  for (const name of ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS']) {
    for (const value of ['ON', null]) await assertRefused(plant(t, { [name]: value }), {}, new RegExp(name));
  }
  for (const value of ['OFF', null]) await assertRefused(plant(t, { KRATE_PRESENTATION_API: value }), {}, /KRATE_PRESENTATION_API/);
  const planted = plant(t);
  fs.rmSync(path.join(planted.repo, TREE), { recursive: true });
  await assertRefused(planted, {}, /CMakeCache\.txt missing/);
});

test('a run configuration without a seed: refused', async (t) => {
  const planted = plant(t);
  const dir = path.join(planted.root, 'configuration');
  fs.mkdirSync(dir);
  const good = JSON.parse(fs.readFileSync(abs(COMMITTED_CONFIGURATION), 'utf8'));
  for (const [seeds, pattern] of [
    [undefined, /no seeds/],
    [good.seeds.map((seed) => ({ ...seed, sessionStartKeys: undefined })), /sessionStartKeys/],
  ]) {
    fs.writeFileSync(path.join(dir, 'run-configuration.json'), JSON.stringify({ ...good, seeds }));
    await assertRefused(planted, { configuration: () => laneConfiguration(dir) }, pattern);
  }
});

test('a missing sidecar or type example: refused before the build', async (t) => {
  for (const file of [SIDECAR, EXAMPLES[6]]) {
    const planted = plant(t);
    fs.rmSync(path.join(planted.repo, file));
    await assertRefused(planted, {}, new RegExp(`${path.basename(file)} is missing`));
  }
});

test('an argument: usage, exit 2, nothing started', async (t) => {
  await assertRefused(plant(t), { argv: ['--unexpected'] }, /usage: .*lane-b22\.mjs/);
  const script = fileURLToPath(new URL('lane-b22.mjs', import.meta.url));
  const run = spawnSync(process.execPath, [script, '--unexpected'], { encoding: 'utf8' });
  assert.equal(run.status, 2);
  assert.match(run.stdout, /usage: /);
});

// ---- judging ----------------------------------------------------------------------------------------------------------

// Exit 1, a record that did not pass, and exactly these checks named as failed.
async function assertFailed(planted, seams, ids) {
  const result = await lane(planted, seams);
  assert.equal(result.code, 1, result.lines.join('\n'));
  assert.ok(result.lines.at(-1).startsWith(`lane-b22: FAIL ${ids.join(', ')} (`), result.lines.at(-1));
  assert.equal(readRecord(planted.repo).passed, false);
  return result;
}

const AFTER_BUILD = ['project', 'metadata.again', 'pack', 'pack.changes', 'pack.lines', 'catalogDiff'];

test('a build warning is red', async (t) => {
  await assertFailed(plant(t), { warnings: () => ended(1) }, ['build.warnings']);
});

test('a failed build or a missing binary: nothing of an earlier build is used', async (t) => {
  const failed = await assertFailed(plant(t), { build: () => ended(1) }, ['build', 'build.warnings', 'build.binaries', ...AFTER_BUILD]);
  assert.deepEqual(failed.steps, []);
  for (const file of [HOST, BINARY]) {
    const planted = plant(t);
    fs.rmSync(path.join(planted.repo, file));
    const { steps } = await assertFailed(planted, {}, ['build.binaries', ...AFTER_BUILD]);
    assert.deepEqual(steps.map(([what]) => what), ['build', 'warnings']);
  }
});

test('a project that cannot be made ends the lane', async (t) => {
  await assertFailed(plant(t), { ends: { init: { exitCode: 1, stderr: 'no such module' } } }, AFTER_BUILD);
  await assertFailed(plant(t), { ends: { metadata: { exitCode: 1 } } }, AFTER_BUILD);
});

test('a second metadata with a difference is red, and so is one that fails', async (t) => {
  for (const end of [
    { stdout: 'the report\nparameter changed: a.parameter: default 0 -> 1\nwork directory: x\n' },
    { stdout: 'the report\nparameter changed: a.parameter: description "x" -> "no change"\n' },
    { exitCode: 1 },
  ]) await assertFailed(plant(t), { ends: { 'metadata-again': end } }, ['metadata.again']);
});

test('the pack made without the option must have no changes.json', async (t) => {
  await assertFailed(plant(t), { ends: { 'export-pack': { exitCode: 1 } } }, ['pack']);
  await assertFailed(plant(t), { changesAlways: true }, ['pack']);
});

test('a pack without changes.json is red', async (t) => {
  await assertFailed(plant(t), { changes: null }, ['pack.changes', 'pack.lines']);
  await assertFailed(plant(t), { ends: { 'export-pack-changes': { exitCode: 1 } } }, ['pack.changes', 'pack.lines']);
});

test('a changes.json with other than the four lines, or of version 2, is red', async (t) => {
  for (const changes of [
    { ...CHANGES, changes: FOUR_LINES.slice(1) },
    { ...CHANGES, changes: [...FOUR_LINES, { entity: 'page', change: 'changed', id: 'a.page' }] },
    { ...CHANGES, changes: [...FOUR_LINES.slice(0, 3), { entity: 'preset', change: 'removed', id: 'a-preset' }] },
    { ...CHANGES, schemaVersion: 2 },
  ]) await assertFailed(plant(t), { changes }, ['pack.lines']);
});

test('an example that catalog-diff does not call valid is red, and so is a run into the time limit', async (t) => {
  await assertFailed(plant(t), { ends: { 'catalog-diff': { exitCode: 1 } } }, ['catalogDiff']);
  await assertFailed(plant(t), { ends: { 'catalog-diff': { timedOut: true } } }, ['catalogDiff']);
});

test('a snapshot without a presentation schema ends the lane, with a record', async (t) => {
  const { presentation, ...snapshot } = SNAPSHOT;
  assert.ok(presentation);
  await assertFailed(plant(t), { snapshot }, ['pack.changes', 'pack.lines', 'catalogDiff']);
});
