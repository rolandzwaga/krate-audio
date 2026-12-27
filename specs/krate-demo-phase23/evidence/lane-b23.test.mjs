// Tests for lane-b23.mjs (specs/krate-demo-phase23 tasks.md T050; plan 10 rows B23 first and B23 final; spec SC-023, SC-032).
// Run: node --test specs/krate-demo-phase23/evidence/lane-b23.test.mjs
// Nothing is configured or built and no plugin, host, test program or application command is started: every case gives main()
// a planted repository in a temporary folder and two seams, for the programs and for the application's command line, which
// write down what the lane asked for and plant what the command would have left. The one real child is the script that
// compares two listings, here of a temporary folder.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { laneConfiguration } from '../../krate-demo-phase22/evidence/lane-common.mjs';
import { main, OFF_TREE } from './lane-b23.mjs';
import { BINARIES, phaseBase, RECORDS_DIR, requireSameBinaries, sha256File, TREE } from './lane-common.mjs';

const REPO = path.resolve(import.meta.dirname, '..', '..', '..');
const HEAD = 'a'.repeat(40);
const API = 'KRATE_PRESENTATION_API';
const INSTALLS = ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];
const ON_SWITCHES = { [API]: 'ON', [INSTALLS[0]]: 'OFF', [INSTALLS[1]]: 'OFF' };
const PROFILE = 'specs/krate-demo-phase17/evidence/test-profile.mjs';
const PLUGINS = { profundum: 'Profundum', seraphis: 'Seraphis' };
const IDS = Object.keys(PLUGINS);
const FIXTURES = {
  profundum: 'apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json',
  seraphis: 'apps/krate-demo/tests/fixtures/demo-files/seraphis/plugin-metadata.json',
};
const CONFIGURATIONS = {
  profundum: 'specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json',
  seraphis: 'specs/krate-demo-phase18/evidence/projects/seraphis/run-configuration.json',
};
const STYLES = ['demo_focus', 'spotlight', 'measure_dark', 'measure_light'];
const ON_TARGETS = ['krate_demo_host', 'KrateDemoFixture', 'Profundum', 'Seraphis'];
const OFF_TARGETS = ['Profundum', 'Seraphis', 'profundum_tests', 'seraphis_tests', 'shared_tests'];
const ALLOCATION_CASES = ['Profundum_ProcessAllocatesNothing', 'Seraphis_ProcessAllocatesNothing'];
const HIT = 'x.vst3: presentation interface IID (COM order) at offset 4720008\r\n';
const LANES = { first: 'lane-b23-first', final: 'lane-b23' };
const outOf = (mode) => `${RECORDS_DIR}/${LANES[mode]}`;

const cacheText = (switches) => Object.entries(switches).filter(([, value]) => value !== null)
  .map(([name, value]) => `${name}:BOOL=${value}\r\n`).join('');

function write(root, name, content) {
  const file = path.join(root, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof content === 'string' ? content : JSON.stringify(content));
  return file;
}

/** A plugin's committed snapshot with this revision and these styles, in the schema and in the capabilities. */
function snapshotOf(id, { revision = 2, styles = STYLES, capabilities = styles } = {}) {
  const snapshot = JSON.parse(fs.readFileSync(path.join(REPO, FIXTURES[id]), 'utf8'));
  Object.assign(snapshot.presentation.schema, { schemaRevision: revision, highlightStyles: styles });
  snapshot.presentation.capabilities.highlightStyles = capabilities;
  return snapshot;
}

// A planted repository: the ON tree with an earlier build, the lane's inputs and an earlier record of each mode; a scratch
// folder with something of another lane; and a folder that stands for the system folders.
function plant(t, switches = {}) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-b23-')).replaceAll('\\', '/');
  t.after(() => fs.rmSync(root, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  const [repo, scratch, system] = ['repo', 'scratch', 'system'].map((name) => `${root}/${name}`);
  write(repo, `${TREE}/CMakeCache.txt`, cacheText({ ...ON_SWITCHES, ...switches }));
  for (const dep of ['catch2-src', 'catch2-build', 'nlohmann_json-src']) fs.mkdirSync(`${repo}/${TREE}/_deps/${dep}`, { recursive: true });
  for (const file of Object.values(BINARIES)) write(repo, file, 'an earlier build');
  for (const id of IDS) {
    // The library is older than the test program that was linked with it.
    fs.utimesSync(write(repo, `${TREE}/lib/Release/${id}_core.lib`, 'lib'), 1000, 1000);
    fs.utimesSync(write(repo, `${TREE}/bin/Release/${id}_tests.exe`, 'exe'), 2000, 2000);
    write(repo, `plugins/${id}/demo/metadata.json`, 'sidecar');
    write(repo, FIXTURES[id], snapshotOf(id));
  }
  write(repo, 'tools/pluginval.exe', 'pluginval');
  for (const mode of Object.keys(LANES)) write(repo, `${outOf(mode)}/earlier.log`, 'earlier');
  write(scratch, 'lane-s23/keep.txt', 'of another lane');
  write(system, 'installed.vst3', 'x');
  return { root, repo, scratch, system, offTree: `${scratch}/off-tree` };
}

/**
 * main() on the planted repository; { code, lines, runs, commands, record }. Every step is as it must be, but for
 * `ends[<name of its log>]`: { exitCode, lastLine, text } of a program or a command. `ran` is the list of the gate's cases,
 * `offSwitches` what the configure of the OFF tree leaves in its cache, `snapshots` what `metadata` writes per plugin, and
 * `during(<name of the log>)` runs inside that step.
 */
async function lane(planted, mode, {
  argv = [mode], ends = {}, ran = ALLOCATION_CASES, offSwitches = {}, snapshots = {}, during = () => {}, ...seams
} = {}) {
  const { repo, scratch, system, offTree } = planted;
  const lines = [];
  const runs = [];
  const commands = [];

  const run = (command, args, log, { env } = {}) => {
    const name = path.basename(log, '.log');
    runs.push({ name, command, args, log, env, offTree: fs.existsSync(offTree) });
    const end = { exitCode: 0, lastLine: 'planted', text: '', ...(name.startsWith('bundle-on') ? { exitCode: 1, text: HIT } : {}),
      ...(name === 'gate-off' ? { lastLine: 'GATE GREEN planted' } : {}), ...ends[name] };
    fs.writeFileSync(log, `${path.join(os.homedir(), 'x')}\n${end.text}`);
    if (name === 'build-on' && end.exitCode === 0) for (const [key, file] of Object.entries(BINARIES)) write(repo, file, `new ${key}`);
    if (name === 'configure-off') write(offTree, 'CMakeCache.txt', cacheText({ ...ON_SWITCHES, [API]: 'OFF', ...offSwitches }));
    if (name === 'gate-off') {
      fs.writeFileSync(args[args.indexOf('--case-times') + 1], `exe\tcase\tseconds\n${ran.map((c) => `x_tests\t${c}\t1.000\n`).join('')}`);
    }
    during(name);
    return { command: 'planted', exitCode: end.exitCode, error: null, log, wallS: 1, lastLine: end.lastLine };
  };

  const app = async (label, args, { log, clean }) => {
    const name = path.basename(log, '.log');
    const project = args[1];
    const configuration = path.join(project, 'run-configuration.json');
    commands.push({ name, args, configuration: fs.existsSync(configuration) ? sha256File(configuration) : null });
    assert.equal(clean(path.join(os.homedir(), 'x')), `<home>${path.sep}x`);
    if (args[0] === 'init') {
      assert.ok(!fs.existsSync(project), 'nothing of the earlier run stays');
      fs.mkdirSync(project, { recursive: true });
    } else if (args[0] === 'metadata') {
      const id = path.basename(project);
      write(project, 'metadata/plugin-metadata.json', snapshots[id] ?? snapshotOf(id));
    }
    during(name);
    return { label, exitCode: 0, timedOut: false, wallMs: 1, stdout: '', stderr: '', ...ends[name] };
  };

  const code = await main(argv, {
    repo,
    scratch,
    say: (line) => lines.push(line),
    busy: () => null,
    hosts: () => [],
    tool: () => {},
    head: () => HEAD,
    committed: () => {},
    // The form of specs/krate-demo-phase3/evidence/system-listing.mjs, which compares the two.
    list: (file) => write(path.dirname(file), path.basename(file), {
      format: 'krate-demo-phase3-system-listing',
      version: 1,
      roots: [{ root: system, absent: false, dirs: [], files: fs.readdirSync(system).map((name) => (
        { path: name, size: fs.statSync(`${system}/${name}`).size, mtimeMs: 1, sha256: sha256File(`${system}/${name}`) })) }],
    }),
    run,
    app,
    ...seams,
  });
  const file = path.join(repo, outOf(mode), 'result.json');
  return { code, lines, runs, commands, record: fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null };
}

const failedOf = (record) => record.checks.filter((c) => !c.pass).map((c) => c.id);

// Exit 1 and exactly these checks named as failed. In `final` the OFF tree is gone and the rest of the scratch folder is not.
async function assertRed(planted, mode, seams, ids) {
  const result = await lane(planted, mode, seams);
  assert.equal(result.code, 1, result.lines.join('\n'));
  assert.equal(result.record.passed, false);
  assert.deepEqual(failedOf(result.record), ids);
  assert.ok(result.lines.at(-1).startsWith(`${LANES[mode]}: FAIL ${ids[0]}`), result.lines.at(-1));
  assert.ok(!fs.existsSync(planted.offTree));
  assert.ok(fs.existsSync(`${planted.scratch}/lane-s23/keep.txt`));
  return result;
}

const listTree = (dir) => fs.readdirSync(dir, { recursive: true, withFileTypes: true }).map((entry) => {
  const file = path.join(entry.parentPath, entry.name);
  return entry.isDirectory() ? file : `${file} ${sha256File(file)}`;
}).sort();

// Exit 2, nothing started, nothing changed on disk, and the reason in the last line.
async function assertRefused(planted, mode, seams, pattern) {
  const before = listTree(planted.root);
  const { code, lines, runs, commands } = await lane(planted, mode, seams);
  assert.equal(code, 2, lines.join('\n'));
  assert.match(lines.at(-1), /^lane-b23[a-z-]*: refused: /);
  assert.match(lines.at(-1), pattern);
  assert.deepEqual([...runs, ...commands], []);
  assert.deepEqual(listTree(planted.root), before);
}

const throwing = (message) => () => { throw new Error(message); };
const valueAfter = (args, option) => args[args.indexOf(option) + 1];
const same = (a, b) => assert.equal(path.resolve(REPO, a), path.resolve(REPO, b));

// ---- the good runs ----------------------------------------------------------------------------------------------------

const PROJECT_LOGS = (commands) => IDS.flatMap((id) => commands.map((name) => `${name}-${id}`));

test('first: one capped build of the four targets, then the metadata of both plugins', async (t) => {
  const planted = plant(t);
  const { repo } = planted;
  const { code, lines, runs, commands, record } = await lane(planted, 'first');
  assert.equal(code, 0, lines.join('\n'));
  assert.match(lines.at(-1), /^lane-b23-first: PASS (\d+)\/\1 checks$/);
  assert.deepEqual(runs.map((r) => r.name), ['build-on', 'warnings-on']);
  assert.match(runs[0].command, /cmake\.exe$/);
  assert.deepEqual(runs[0].args,
    ['--build', `${repo}/${TREE}`, '--config', 'Release', '--target', ...ON_TARGETS, '--', '-m:2', '/nr:false']);
  assert.deepEqual(runs[1].args, ['tools/check-build-warnings.js', runs[0].log]);
  assert.deepEqual(commands.map((c) => c.name), PROJECT_LOGS(['init', 'metadata']));
  for (const id of IDS) {
    const project = path.resolve(planted.scratch, LANES.first, id);
    const [init, metadata] = commands.filter((c) => c.name.endsWith(id));
    assert.deepEqual(init.args, ['init', project, '--module', path.resolve(repo, TREE, `VST3/Release/${PLUGINS[id]}.vst3`)]);
    assert.deepEqual(metadata.args, ['metadata', project, '--host', path.resolve(repo, BINARIES.host),
      '--sidecar', path.resolve(repo, `plugins/${id}/demo/metadata.json`)]);
    // The plugin's own configuration is there before the first host starts, so its editor looks for no update.
    assert.equal(metadata.configuration, sha256File(CONFIGURATIONS[id]));
  }
  assert.deepEqual([record.schemaVersion, record.lane, record.head, record.phaseBase, record.passed, record.lastLine],
    [1, 'b23-first', HEAD, phaseBase(), true, lines.at(-1)]);
});

test('first: the record has both snapshots, the hashes the later lanes ask for, and nothing of an earlier run', async (t) => {
  const planted = plant(t);
  const { repo } = planted;
  const { record } = await lane(planted, 'first');
  assert.deepEqual(requireSameBinaries(record, { repo }), record.binaries);
  assert.deepEqual(Object.keys(record.binaries), Object.keys(BINARIES));
  const out = path.join(repo, outOf('first'));
  for (const id of IDS) {
    assert.deepEqual(JSON.parse(fs.readFileSync(path.join(out, `plugin-metadata-${id}.json`), 'utf8')), snapshotOf(id));
  }
  assert.ok(!fs.existsSync(path.join(out, 'earlier.log')));
  // The other mode's record stays.
  assert.ok(fs.existsSync(path.join(repo, outOf('final'), 'earlier.log')));
});

test('final: every proof of SC-023 and SC-032 in both trees, and the OFF tree is gone', async (t) => {
  const planted = plant(t);
  const { repo, scratch, offTree } = planted;
  const { code, lines, runs, commands, record } = await lane(planted, 'final');
  assert.equal(code, 0, lines.join('\n'));
  assert.match(lines.at(-1), /^lane-b23: PASS (\d+)\/\1 checks$/);
  assert.equal(record.lane, 'b23');
  assert.deepEqual(requireSameBinaries(record, { repo }), record.binaries);
  assert.deepEqual(commands.map((c) => c.name), PROJECT_LOGS(['init', 'metadata', 'export-pack']));

  const named = Object.fromEntries(runs.map((r) => [r.name, r]));
  assert.equal(Object.keys(named).length, runs.length);
  assert.deepEqual(Object.keys(named).sort(), [
    'build-on', 'warnings-on', 'configure-off', 'build-off', 'warnings-off', 'gate-off',
    ...IDS.flatMap((id) => ['bundle-on', 'bundle-off', 'pluginval', 'fingerprint-on', 'fingerprint-off', 'compare'].map((n) => `${n}-${id}`)),
  ].sort());

  // Only the four targets in the ON tree and the five in the OFF tree, both capped.
  for (const [name, tree, targets] of [['build-on', `${repo}/${TREE}`, ON_TARGETS], ['build-off', offTree, OFF_TARGETS]]) {
    assert.deepEqual(named[name].args,
      ['--build', tree, '--config', 'Release', '--target', ...targets, '--', '-m:2', '/nr:false']);
  }
  const { args } = named['configure-off'];
  same(valueAfter(args, '-S'), repo);
  same(valueAfter(args, '-B'), offTree);
  for (const name of [API, ...INSTALLS]) assert.ok(args.includes(`-D${name}=OFF`), name);
  for (const arg of ['-DVSTWORK_BUILD_TESTS=ON', '-DFETCHCONTENT_FULLY_DISCONNECTED=ON']) assert.ok(args.includes(arg), arg);
  assert.deepEqual(args.filter((arg) => arg.startsWith('-DFETCHCONTENT_SOURCE_DIR_')).map((arg) => arg.split('=')[0]),
    ['-DFETCHCONTENT_SOURCE_DIR_CATCH2', '-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON']);

  // The gate of SC-023, behind the profile.
  const gate = named['gate-off'].args;
  assert.deepEqual(gate.slice(0, 3), [PROFILE, process.execPath, 'tools/run-gate.js']);
  assert.equal(valueAfter(gate, '--base'), phaseBase());
  assert.equal(valueAfter(gate, '--share'), '4');
  assert.equal(valueAfter(gate, '--filter'), '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]');
  same(valueAfter(gate, '--bin'), `${offTree}/bin/Release`);
  assert.deepEqual(gate.slice(-3), ['profundum_tests', 'seraphis_tests', 'shared_tests']);

  for (const [id, name] of Object.entries(PLUGINS)) {
    const csv = {};
    for (const [side, tree] of [['on', `${repo}/${TREE}`], ['off', offTree]]) {
      const check = named[`bundle-${side}-${id}`].args;
      assert.equal(check[0], 'tools/check-presentation-absent.js');
      same(check[1], `${tree}/VST3/Release/${name}.vst3`);
      const { args: fingerprint, env } = named[`fingerprint-${side}-${id}`];
      assert.deepEqual([fingerprint[0], fingerprint.length], [PROFILE, 3]);
      same(fingerprint[1], `${tree}/bin/Release/${id}_tests.exe`);
      assert.equal(fingerprint[2], `${name}_BlockRate_ReferenceFingerprint`);
      csv[side] = `${env.BLOCK_RATE_FINGERPRINT_DIR}/${id}-fingerprint.csv`;
    }
    assert.notEqual(csv.on, csv.off);
    const compare = named[`compare-${id}`].args;
    assert.equal(compare[0], 'tools/compare-block-rate-fingerprints.js');
    same(compare[1], csv.off);
    same(compare[2], csv.on);

    // By path, at strictness 5, behind a profile that is removed again.
    const pluginval = named[`pluginval-${id}`];
    same(pluginval.command, 'tools/pluginval.exe');
    assert.deepEqual(pluginval.args.slice(0, 3), ['--strictness-level', '5', '--validate']);
    same(pluginval.args[3], `${repo}/${TREE}/VST3/Release/${name}.vst3`);
    for (const folder of ['APPDATA', 'LOCALAPPDATA', 'USERPROFILE']) {
      assert.ok(path.resolve(pluginval.env[folder]).startsWith(path.resolve(scratch) + path.sep), pluginval.env[folder]);
      assert.ok(!fs.existsSync(pluginval.env[folder]));
    }
  }
  assert.ok(!fs.existsSync(offTree));
  assert.ok(fs.existsSync(`${scratch}/lane-s23/keep.txt`));
});

test('the OFF tree has the full name of the plan', () => {
  assert.equal(OFF_TREE, 'F:/tmp/krate-demo-phase23/off-tree');
});

test('no log and no record holds the home folder', async (t) => {
  const planted = plant(t);
  await lane(planted, 'final', { ends: { 'gate-off': { exitCode: 1, lastLine: `GATE RED ${path.join(os.homedir(), 'x')}` } } });
  const out = path.join(planted.repo, outOf('final'));
  const holdsHome = (text) => text.toLowerCase().replaceAll(/[\\/]+/g, '/').includes(os.homedir().toLowerCase().replaceAll('\\', '/'));
  const files = fs.readdirSync(out).filter((name) => !name.startsWith('listing-')); // those stay local (.gitignore)
  assert.ok(files.includes('gate-off.log') && files.includes('result.json'));
  for (const name of files) assert.ok(!holdsHome(fs.readFileSync(path.join(out, name), 'utf8')), name);
  assert.match(fs.readFileSync(path.join(out, 'gate-off.log'), 'utf8'), /^<home>/);
});

// ---- refusals ---------------------------------------------------------------------------------------------------------

test('no mode, another word or a further argument: usage, exit 2', async (t) => {
  const planted = plant(t);
  for (const argv of [[], ['last'], ['first', 'final'], ['constructor']]) {
    await assertRefused(planted, 'first', { argv }, /usage: node .*lane-b23\.mjs first\|final/);
  }
  const script = fileURLToPath(new URL('lane-b23.mjs', import.meta.url));
  assert.equal(spawnSync(process.execPath, [script], { encoding: 'utf8' }).status, 2);
});

test('both modes refuse a switch of the ON tree that is not as it must be, before the build', async (t) => {
  for (const mode of Object.keys(LANES)) {
    for (const name of INSTALLS) {
      for (const value of ['ON', null]) await assertRefused(plant(t, { [name]: value }), mode, {}, new RegExp(name));
    }
    for (const value of ['OFF', null]) await assertRefused(plant(t, { [API]: value }), mode, {}, new RegExp(API));
  }
});

test('both modes refuse a busy machine, a running host, uncommitted code, a missing CMake, sidecar or seed', async (t) => {
  const planted = plant(t);
  for (const mode of Object.keys(LANES)) {
    await assertRefused(planted, mode, { busy: () => 'cl.exe (pid 7)' }, /busy: cl\.exe \(pid 7\)/);
    await assertRefused(planted, mode, { busy: throwing('process list unreadable') }, /process list unreadable/);
    await assertRefused(planted, mode, { hosts: () => ['4711@then'] }, /krate_demo_host.*4711@then/);
    await assertRefused(planted, mode, { committed: throwing('1 uncommitted source file(s)') }, /uncommitted/);
    await assertRefused(planted, mode, { tool: throwing('cmake missing') }, /cmake missing/);
    await assertRefused(planted, mode, { configuration: throwing('has no seeds') }, /has no seeds/);
    const without = plant(t);
    fs.rmSync(`${without.repo}/plugins/seraphis/demo/metadata.json`);
    await assertRefused(without, mode, {}, /plugins\/seraphis\/demo\/metadata\.json is missing/);
  }
  // The default asks the application itself.
  for (const file of Object.values(CONFIGURATIONS)) assert.ok((await laneConfiguration(path.posix.dirname(file))).length > 0);
});

test('final refuses a missing pluginval or fixture and an OFF tree that an interrupted run left', async (t) => {
  for (const file of ['tools/pluginval.exe', FIXTURES.seraphis]) {
    const planted = plant(t);
    fs.rmSync(`${planted.repo}/${file}`);
    await assertRefused(planted, 'final', {}, new RegExp(path.basename(file)));
  }
  const left = plant(t);
  write(left.offTree, 'CMakeCache.txt', 'left');
  await assertRefused(left, 'final', {}, /off-tree already exists/);
});

// ---- red in both modes ------------------------------------------------------------------------------------------------

test('red: a warning in the log of the ON build', async (t) => {
  for (const mode of Object.keys(LANES)) await assertRed(plant(t), mode, { ends: { 'warnings-on': { exitCode: 1 } } }, ['on.warnings']);
});

test('red: a failed ON build or a missing binary ends the run, and nothing of an earlier build is used', async (t) => {
  for (const mode of Object.keys(LANES)) {
    const failed = await lane(plant(t), mode, { ends: { 'build-on': { exitCode: 1 } } });
    assert.equal(failed.code, 1);
    assert.deepEqual([failed.runs.map((r) => r.name), failed.commands, failed.record.binaries], [['build-on'], [], {}]);
    assert.equal(failedOf(failed.record)[0], 'on.build');

    const planted = plant(t);
    const missing = await lane(planted, mode, {
      during: (name) => { if (name === 'build-on') fs.rmSync(`${planted.repo}/${BINARIES.seraphis}`); },
    });
    assert.equal(missing.code, 1);
    assert.deepEqual([missing.runs.map((r) => r.name), missing.commands], [['build-on', 'warnings-on'], []]);
    assert.equal(failedOf(missing.record)[0], 'on.binaries');
    // What a red run left is still looked at.
    for (const { record } of [failed, missing]) assert.ok(['on.switches', 'listing'].every((id) => !failedOf(record).includes(id)));
  }
});

test('red: a switch of the ON tree that is not as it must be after the build', async (t) => {
  for (const mode of Object.keys(LANES)) {
    for (const [name, value] of [[INSTALLS[0], 'ON'], [INSTALLS[1], 'ON'], [API, 'OFF']]) {
      const planted = plant(t);
      await assertRed(planted, mode, {
        during: (step) => { if (step === 'build-on') write(planted.repo, `${TREE}/CMakeCache.txt`, cacheText({ ...ON_SWITCHES, [name]: value })); },
      }, ['on.switches']);
    }
  }
});

test('red: an entry of the system folders added, changed or removed', async (t) => {
  for (const mode of Object.keys(LANES)) {
    for (const act of [
      (dir) => fs.writeFileSync(`${dir}/new.vst3`, ''),
      (dir) => fs.writeFileSync(`${dir}/installed.vst3`, 'y'),
      (dir) => fs.rmSync(`${dir}/installed.vst3`),
    ]) {
      const planted = plant(t);
      await assertRed(planted, mode, { during: (name) => { if (name === 'build-on') act(planted.system); } }, ['listing']);
    }
    // A listing that was not written never counts as unchanged.
    await assertRed(plant(t), mode, { list: () => {} }, ['listing']);
  }
});

test('red: a snapshot with revision 1 or 3, without a measuring style, or without a presentation schema', async (t) => {
  for (const id of IDS) {
    for (const wrong of [
      { revision: 1 }, { revision: 3 }, { styles: STYLES.filter((s) => s !== 'measure_dark') },
      { styles: STYLES.filter((s) => s !== 'measure_light') }, { capabilities: ['demo_focus'] },
    ]) {
      const snapshots = { [id]: snapshotOf(id, wrong) };
      await assertRed(plant(t), 'first', { snapshots }, [`declares.${id}`]);
      await assertRed(plant(t), 'final', { snapshots }, [`declares.${id}`, `fixture.${id}`]);
    }
    const none = snapshotOf(id);
    delete none.presentation;
    await assertRed(plant(t), 'first', { snapshots: { [id]: none } }, [`declares.${id}`]);
  }
});

test('red: a metadata or an init that fails, and the other plugin is still looked at', async (t) => {
  for (const command of ['init', 'metadata']) {
    const { commands } = await assertRed(plant(t), 'first', { ends: { [`${command}-profundum`]: { exitCode: 1, stderr: 'no such module' } } },
      ['metadata.profundum', 'declares.profundum']);
    assert.ok(commands.some((c) => c.name === 'metadata-seraphis'));
  }
});

// ---- red in final -----------------------------------------------------------------------------------------------------

test('red: the styles or the revision differ from the committed fixture', async (t) => {
  for (const id of IDS) {
    for (const other of [{ styles: [...STYLES, 'glow'] }, { styles: STYLES.toReversed() }, { revision: 1 }]) {
      const planted = plant(t);
      write(planted.repo, FIXTURES[id], snapshotOf(id, other));
      await assertRed(planted, 'final', {}, [`fixture.${id}`]);
    }
  }
});

test('red: export-pack failed', async (t) => {
  for (const id of IDS) await assertRed(plant(t), 'final', { ends: { [`export-pack-${id}`]: { exitCode: 1 } } }, [`pack.${id}`]);
});

test('red: the bundle check finds the interface in an OFF bundle, or does not find it in an ON one', async (t) => {
  for (const id of IDS) {
    for (const exitCode of [1, 2, null]) {
      await assertRed(plant(t), 'final', { ends: { [`bundle-off-${id}`]: { exitCode, text: HIT } } }, [`off.bundle.${id}`]);
    }
    for (const end of [{ exitCode: 0, text: '' }, { exitCode: 2, text: '' }, { exitCode: 1, text: 'Error: Cannot find module\n' }]) {
      await assertRed(plant(t), 'final', { ends: { [`bundle-on-${id}`]: end } }, [`on.bundle.${id}`]);
    }
  }
});

test('red: pluginval ends with anything but 0, or an update check ran', async (t) => {
  for (const id of IDS) {
    for (const exitCode of [1, 0xC0000005, null]) {
      await assertRed(plant(t), 'final', { ends: { [`pluginval-${id}`]: { exitCode } } }, [`pluginval.${id}`]);
    }
    const planted = plant(t);
    await assertRed(planted, 'final', {
      during: (name) => {
        if (name !== `pluginval-${id}`) return;
        const seed = fs.readdirSync(planted.scratch, { recursive: true }).find((file) => file.endsWith(path.join(PLUGINS[id], 'update_state.json')));
        fs.writeFileSync(path.join(planted.scratch, seed), '{}');
      },
    }, [`pluginval.${id}`]);
  }
});

const AFTER_OFF_BUILD = ['off.warnings', 'off.gate', 'off.allocationCases', ...IDS.map((id) => `off.bundle.${id}`), ...IDS.map((id) => `fingerprint.${id}`)];

test('red: a switch of the OFF tree that is not OFF, and nothing is built there', async (t) => {
  for (const name of [API, ...INSTALLS]) {
    const { runs } = await assertRed(plant(t), 'final', { offSwitches: { [name]: 'ON' } },
      ['off.configure', 'off.build', 'off.switches', ...AFTER_OFF_BUILD]);
    assert.ok(!runs.some((r) => r.name === 'build-off'));
  }
  const planted = plant(t);
  await assertRed(planted, 'final', {
    during: (step) => { if (step === 'build-off') write(planted.offTree, 'CMakeCache.txt', cacheText({ ...ON_SWITCHES, [API]: 'OFF', [INSTALLS[1]]: 'ON' })); },
  }, ['off.switches']);
});

test('red: the configure or the build of the OFF tree fails', async (t) => {
  await assertRed(plant(t), 'final', { ends: { 'configure-off': { exitCode: 1 } } },
    ['off.configure', 'off.build', 'off.switches', ...AFTER_OFF_BUILD]);
  await assertRed(plant(t), 'final', { ends: { 'build-off': { exitCode: 1 } } }, ['off.build', ...AFTER_OFF_BUILD]);
  await assertRed(plant(t), 'final', { ends: { 'warnings-off': { exitCode: 1 } } }, ['off.warnings']);
});

test('red: a red gate, and a green one that did not run both allocation cases', async (t) => {
  await assertRed(plant(t), 'final', { ends: { 'gate-off': { exitCode: 1, lastLine: 'GATE RED 1 problem line(s) above' } } }, ['off.gate']);
  await assertRed(plant(t), 'final', { ends: { 'gate-off': { lastLine: 'something else' } } }, ['off.gate']);
  for (const missing of ALLOCATION_CASES) {
    const ran = ALLOCATION_CASES.map((name) => (name === missing ? `${name}_Other` : name));
    await assertRed(plant(t), 'final', { ran }, ['off.allocationCases']);
  }
});

test('red: a pair of fingerprints differs, or a fingerprint case fails', async (t) => {
  for (const id of IDS) {
    await assertRed(plant(t), 'final', { ends: { [`compare-${id}`]: { exitCode: 1 } } }, [`fingerprint.${id}`]);
    for (const side of ['on', 'off']) {
      const { runs } = await assertRed(plant(t), 'final', { ends: { [`fingerprint-${side}-${id}`]: { exitCode: 4 } } }, [`fingerprint.${id}`]);
      assert.ok(!runs.some((r) => r.name === `compare-${id}`));
    }
  }
});

test('red: a test program of the ON tree is missing or older than the plugin library, before the OFF tree is made', async (t) => {
  for (const act of [(exe) => fs.rmSync(exe), (exe) => fs.utimesSync(exe, 500, 500)]) {
    const planted = plant(t);
    act(`${planted.repo}/${TREE}/bin/Release/seraphis_tests.exe`);
    const { code, record, runs } = await lane(planted, 'final');
    assert.equal(code, 1);
    assert.equal(failedOf(record)[0], 'on.tests');
    assert.deepEqual(runs.map((r) => r.name), ['build-on', 'warnings-on']);
  }
});

test('red: a step that throws still deletes the OFF tree and leaves a record', async (t) => {
  const planted = plant(t);
  const { code, record, runs } = await lane(planted, 'final', { during: (name) => { if (name === 'gate-off') throw new Error('planted'); } });
  assert.equal(code, 1);
  assert.equal(runs.at(-1).offTree, true); // it was there
  assert.ok(!fs.existsSync(planted.offTree));
  assert.ok(record.checks.some((c) => !c.pass && c.detail.notRun === 'planted'));
});

test('the OFF tree is deleted by its full name and nothing else; one that stays is red', async (t) => {
  const planted = plant(t);
  const removed = [];
  const { code, record } = await lane(planted, 'final', { removeTree: (dir) => { removed.push(dir); throw new Error('EBUSY'); } });
  assert.deepEqual(removed, [planted.offTree]);
  assert.equal(code, 1);
  assert.deepEqual(failedOf(record), ['off.removed']);
  // `first` makes no such tree and deletes none.
  await lane(plant(t), 'first', { removeTree: () => assert.fail('deleted') });
});
