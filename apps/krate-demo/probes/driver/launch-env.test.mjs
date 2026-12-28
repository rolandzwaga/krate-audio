// Tests for launch-env.mjs: the redirected, marker-guarded APPDATA, the update-check seed, the APPDATA snapshot and the
// FR-013 protected-root listings (specs/krate-demo-phase1, task T024; plan §3.4 "driver/launch-env.mjs").
// Every case passes a fake baseEnv whose TEMP / TMP point into an fs.mkdtemp directory: none touches the real APPDATA.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  MARKER,
  makeLaunchEnv,
  seedUpdateState,
  snapshotAppData,
  seedEvidence,
  checkRemoved,
  protectedRoots,
  listRoots,
  kratePluginProcesses,
  compareListings,
  parseTasklistCsv,
} from './launch-env.mjs';
import { launchSpike } from './probe-driver.mjs';

const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex');

function tempDir(t, prefix) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), `${prefix}-`));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
}

function fakeBaseEnv(t) {
  const tmp = tempDir(t, 'krate-demo-launchenv');
  return { TEMP: tmp, TMP: tmp, PATH: 'unchanged' };
}

// A fake environment whose six FR-013 variables all point into one temp directory.
function fakeProtectedEnv(t) {
  const base = tempDir(t, 'krate-demo-protected');
  const env = {};
  for (const name of ['LOCALAPPDATA', 'CommonProgramFiles', 'CommonProgramFiles(x86)', 'ProgramData', 'APPDATA',
    'USERPROFILE']) {
    env[name] = path.join(base, name.replace(/[()]/g, '_'));
  }
  return env;
}

function writeFile(full, text) {
  fs.mkdirSync(path.dirname(full), { recursive: true });
  fs.writeFileSync(full, text);
}

test('fresh empty APPDATA: an empty appdata dir beside the marker, inside a krate-demo-appdata- probe root', (t) => {
  const baseEnv = fakeBaseEnv(t);
  const launch = makeLaunchEnv({ plugin: 'Profundum', seed: false, baseEnv });
  assert.equal(MARKER, '.krate-demo-probe-appdata');
  assert.ok(fs.statSync(launch.appData).isDirectory());
  assert.deepEqual(fs.readdirSync(launch.appData), []);
  assert.deepEqual(fs.readdirSync(launch.probeRoot).sort(), ['.krate-demo-probe-appdata', 'appdata']);
  assert.ok(fs.statSync(path.join(launch.probeRoot, MARKER)).isFile());
  assert.ok(path.basename(launch.probeRoot).startsWith('krate-demo-appdata-'));
  assert.equal(path.dirname(launch.probeRoot), baseEnv.TEMP, 'the probe root is made in baseEnv.TEMP');
  assert.equal(launch.appData, path.join(launch.probeRoot, 'appdata'));
  assert.equal(launch.env.APPDATA, launch.appData);
  assert.equal(launch.env.PATH, 'unchanged', 'the rest of baseEnv is carried over');
  assert.equal(launch.seedPath, null);
  assert.equal(launch.seedSha256, null);
  assert.equal(launch.seedContent, null);
});

test('makeLaunchEnv replaces an APPDATA key of any case and never mutates baseEnv', (t) => {
  const baseEnv = { ...fakeBaseEnv(t), AppData: 'C:\\real\\AppData\\Roaming' };
  const launch = makeLaunchEnv({ plugin: 'Profundum', seed: false, baseEnv });
  const keys = Object.keys(launch.env).filter((k) => k.toUpperCase() === 'APPDATA');
  assert.deepEqual(keys, ['APPDATA']);
  assert.equal(baseEnv.AppData, 'C:\\real\\AppData\\Roaming');
});

test('seed: update_state.json holds exactly {"last_check_epoch":N} with N within 2 s of now', (t) => {
  const nowMs = 1_700_000_000_500;
  const launch = makeLaunchEnv({ plugin: 'Profundum', seed: true, baseEnv: fakeBaseEnv(t), now: () => nowMs });
  const expectedPath = path.join(launch.appData, 'Krate Audio', 'Profundum', 'update_state.json');
  assert.equal(launch.seedPath, expectedPath);
  const text = fs.readFileSync(expectedPath, 'utf8');
  assert.equal(text, '{"last_check_epoch":1700000000}');
  assert.equal(launch.seedContent, text);
  assert.equal(launch.seedSha256, sha256(text));
  const n = JSON.parse(text).last_check_epoch;
  assert.ok(Number.isInteger(n));
  assert.ok(Math.abs(n - nowMs / 1000) <= 2, `N ${n} is within 2 s of the mocked now`);
});

test('seedUpdateState refuses a plugin name that is not a plain directory name', (t) => {
  const appData = tempDir(t, 'krate-demo-seed');
  assert.throws(() => seedUpdateState(appData, '../Profundum', 1), /plugin/);
  assert.deepEqual(fs.readdirSync(appData), []);
});

test('unseeded writes nothing', (t) => {
  const launch = makeLaunchEnv({ plugin: 'Profundum', seed: false, baseEnv: fakeBaseEnv(t) });
  assert.deepEqual(fs.readdirSync(launch.appData), []);
  const snap = snapshotAppData(launch.appData, 'Profundum');
  assert.equal(snap.updateState, 'absent');
  assert.equal(snap.uiState, 'absent');
  assert.deepEqual(snap.files, []);
});

test('snapshot: the seed hash after seeding, then a ui_state.json the plugin wrote', (t) => {
  const launch = makeLaunchEnv({ plugin: 'Profundum', seed: true, baseEnv: fakeBaseEnv(t), now: () => 1_700_000_000_500 });
  const first = snapshotAppData(launch.appData, 'Profundum');
  assert.equal(first.updateState.sha256, launch.seedSha256);
  assert.equal(first.updateState.path, launch.seedPath);
  assert.equal(first.updateState.size, Buffer.byteLength(launch.seedContent));
  assert.equal(first.uiState, 'absent');
  assert.deepEqual(first.files, [
    { relPath: 'Krate Audio/Profundum/update_state.json', size: launch.seedContent.length, sha256: launch.seedSha256 },
  ]);

  const uiText = '{"zoom_percent":150}';
  writeFile(path.join(launch.appData, 'Krate Audio', 'Profundum', 'ui_state.json'), uiText);
  const second = snapshotAppData(launch.appData, 'Profundum');
  assert.equal(second.uiState.size, uiText.length);
  assert.equal(second.uiState.sha256, sha256(uiText));
  assert.equal(second.updateState.sha256, launch.seedSha256);
  assert.deepEqual(second.files.map((f) => f.relPath),
    ['Krate Audio/Profundum/ui_state.json', 'Krate Audio/Profundum/update_state.json']);
});

// FR-046 / SC-034: every seeded window run records the seed's path and content and its SHA-256 before and after.
test('seedEvidence: path, content and the seed hash before and after, from a listing such as the stop reply\'s', () => {
  const seed = { seedPath: 'X:\\a\\appdata\\Krate Audio\\Fixture\\update_state.json', seedContent: '{"last_check_epoch":7}', seedSha256: 'aa' };
  const same = seedEvidence(seed, [{ relPath: 'Krate Audio/Fixture/update_state.json', size: 22, sha256: 'aa' }], 'Fixture');
  assert.deepEqual(same, {
    path: seed.seedPath, content: seed.seedContent, sha256Before: 'aa', sha256After: 'aa', equal: true,
  });
  const rewritten = seedEvidence(seed, [{ relPath: 'Krate Audio\\Fixture\\update_state.json', sha256: 'bb' }], 'Fixture');
  assert.equal(rewritten.sha256After, 'bb');
  assert.equal(rewritten.equal, false);
  assert.equal(seedEvidence(seed, [], 'Fixture').sha256After, 'absent');
  assert.equal(seedEvidence(seed, [], 'Fixture').equal, false);
  assert.equal(seedEvidence(seed, undefined, 'Fixture').sha256After, 'absent: no listing after the run');
  assert.equal(seedEvidence({ seedPath: null, seedContent: null, seedSha256: null }, [], 'Fixture'), null, 'unseeded');
});

// seedFiles (specs/krate-demo-phase11 plan 3.12, task T043): declared files in the redirected APPDATA before the launch.
const UI_STATE = 'Krate Audio/Profundum/ui_state.json';

test('seedFiles: the bytes are written below the new APPDATA, beside the update-check seed', (t) => {
  const content = '{"zoom_percent":150}';
  const launch = makeLaunchEnv({
    plugin: 'Profundum', seed: true, baseEnv: fakeBaseEnv(t), now: () => 0,
    seedFiles: [{ relativePath: UI_STATE, content }, { relativePath: 'a/../raw.bin', content: Buffer.from([0, 255, 13, 10]) }],
  });
  assert.equal(fs.readFileSync(path.join(launch.appData, 'Krate Audio', 'Profundum', 'ui_state.json'), 'utf8'), content);
  assert.deepEqual([...fs.readFileSync(path.join(launch.appData, 'raw.bin'))], [0, 255, 13, 10]);
  const snap = snapshotAppData(launch.appData, 'Profundum');
  assert.equal(snap.uiState.sha256, sha256(content));
  assert.equal(snap.updateState.sha256, launch.seedSha256);
  assert.deepEqual(snap.files.map((f) => f.relPath), [UI_STATE, 'Krate Audio/Profundum/update_state.json', 'raw.bin']);
});

test('without seedFiles, or with an empty list, the listing and the evidence record are what they were', (t) => {
  for (const extra of [{}, { seedFiles: undefined }, { seedFiles: [] }]) {
    const unseeded = makeLaunchEnv({ plugin: 'Profundum', seed: false, baseEnv: fakeBaseEnv(t), ...extra });
    assert.deepEqual(snapshotAppData(unseeded.appData, 'Profundum').files, []);
    assert.equal(seedEvidence(unseeded, [], 'Profundum'), null);
    const seeded = makeLaunchEnv({ plugin: 'Profundum', seed: true, baseEnv: fakeBaseEnv(t), ...extra });
    const { files } = snapshotAppData(seeded.appData, 'Profundum');
    assert.deepEqual(files.map((f) => f.relPath), ['Krate Audio/Profundum/update_state.json']);
    assert.deepEqual(Object.keys(seedEvidence(seeded, files, 'Profundum')),
      ['path', 'content', 'sha256Before', 'sha256After', 'equal']);
  }
});

test('seedFiles refuses by name a path that is absolute, has a drive or leaves the folder; nothing is left behind', (t) => {
  const outer = tempDir(t, 'krate-demo-seedfiles');
  const tmp = path.join(outer, 'tmp');
  fs.mkdirSync(tmp);
  const baseEnv = { TEMP: tmp, TMP: tmp };
  const refused = [
    path.join(outer, 'x.json'), 'C:x.json', '/x.json', '\\x.json', '\\\\server\\share\\x.json',
    '../x.json', '..\\x.json', 'Krate Audio/../../x.json', '..', '.', '', 'Krate Audio/', undefined,
  ];
  for (const relativePath of refused) {
    const seedFiles = [{ relativePath: UI_STATE, content: '{}' }, { relativePath, content: '{}' }];
    assert.throws(() => makeLaunchEnv({ plugin: 'Profundum', seed: true, baseEnv, seedFiles }), (err) => {
      assert.ok(err.message.includes(`seed file ${JSON.stringify(relativePath)}`), `"${err.message}" names the path`);
      return true;
    });
    assert.deepEqual(fs.readdirSync(tmp), [], `nothing is left after ${JSON.stringify(relativePath)}`);
    assert.deepEqual(fs.readdirSync(outer), ['tmp']);
  }
  assert.throws(() => makeLaunchEnv({ plugin: 'Profundum', baseEnv, seedFiles: [{ relativePath: UI_STATE }] }),
    /ui_state\.json.*content/);
  assert.deepEqual(fs.readdirSync(tmp), []);
});

test('seedEvidence: a declared seed file is expected; a changed or missing one is unequal', (t) => {
  const seedFiles = [{ relativePath: UI_STATE, content: '{"zoom_percent":150}' }];
  const launch = makeLaunchEnv({ plugin: 'Profundum', seed: true, baseEnv: fakeBaseEnv(t), seedFiles });
  const listing = () => snapshotAppData(launch.appData, 'Profundum').files;
  const before = sha256('{"zoom_percent":150}');

  const same = seedEvidence(launch, listing(), 'Profundum');
  assert.equal(same.equal, true);
  assert.equal(same.sha256After, launch.seedSha256);
  assert.deepEqual(same.files, [{ relPath: UI_STATE, sha256Before: before, sha256After: before, equal: true }]);

  const uiState = path.join(launch.appData, ...UI_STATE.split('/'));
  fs.writeFileSync(uiState, '{"zoom_percent":100}');
  const changed = seedEvidence(launch, listing(), 'Profundum');
  assert.equal(changed.equal, false);
  assert.equal(changed.sha256After, launch.seedSha256, 'the update-check seed itself is unchanged');
  assert.deepEqual(changed.files,
    [{ relPath: UI_STATE, sha256Before: before, sha256After: sha256('{"zoom_percent":100}'), equal: false }]);

  fs.rmSync(uiState);
  const missing = seedEvidence(launch, listing(), 'Profundum');
  assert.equal(missing.files[0].sha256After, 'absent');
  assert.equal(missing.equal, false);
  assert.equal(seedEvidence(launch, undefined, 'Profundum').equal, false);

  // Seed files without the update-check seed are evidence too.
  const only = makeLaunchEnv({ plugin: 'Profundum', seed: false, baseEnv: fakeBaseEnv(t), seedFiles });
  const onlyEvidence = seedEvidence(only, snapshotAppData(only.appData, 'Profundum').files, 'Profundum');
  assert.equal(onlyEvidence.path, null);
  assert.equal(onlyEvidence.equal, true);
  assert.equal(seedEvidence(only, [], 'Profundum').equal, false);
});

// node itself stands in for the spike: it refuses --module and exits before "ready", leaving the APPDATA it was given.
test('launchSpike writes seedFiles into the APPDATA it starts the spike with', async (t) => {
  const baseEnv = fakeBaseEnv(t);
  const recordDir = path.join(baseEnv.TEMP, 'record');
  const steps = { plugin: 'Profundum', module: 'none.vst3' };
  const seedFiles = [{ relativePath: UI_STATE, content: '{"zoom_percent":100}' }];
  await assert.rejects(launchSpike({ exe: process.execPath, steps, recordDir, baseEnv, seedFiles }), (err) => {
    assert.match(err.message, /before ready/);
    assert.deepEqual(snapshotAppData(err.launch.appData, 'Profundum').files.map((f) => f.relPath), [UI_STATE]);
    return true;
  });
});

test('checkRemoved: false while the probe root exists, true after it is deleted', (t) => {
  const launch = makeLaunchEnv({ plugin: 'Profundum', seed: true, baseEnv: fakeBaseEnv(t), now: () => 0 });
  assert.equal(checkRemoved(launch.probeRoot), false);
  fs.rmSync(launch.probeRoot, { recursive: true, force: true });
  assert.equal(checkRemoved(launch.probeRoot), true);
});

test('protectedRoots gives the six FR-013 roots from the given env', () => {
  const env = {
    LOCALAPPDATA: 'X:\\la', CommonProgramFiles: 'X:\\cpf', 'CommonProgramFiles(x86)': 'X:\\cpf86',
    ProgramData: 'X:\\pd', APPDATA: 'X:\\ad', USERPROFILE: 'X:\\up',
  };
  assert.deepEqual(protectedRoots(env), [
    { kind: 'vst3', root: path.join('X:\\la', 'Programs', 'Common', 'VST3') },
    { kind: 'vst3', root: path.join('X:\\cpf', 'VST3') },
    { kind: 'vst3', root: path.join('X:\\cpf86', 'VST3') },
    { kind: 'programdata', root: path.join('X:\\pd', 'Krate Audio') },
    { kind: 'appdata', root: path.join('X:\\ad', 'Krate Audio') },
    { kind: 'documents', root: path.join('X:\\up', 'Documents', 'Krate Audio') },
  ]);
  // Variable names are matched case-insensitively (a copied process.env is a plain object).
  const lower = Object.fromEntries(Object.entries(env).map(([k, v]) => [k.toLowerCase(), v]));
  assert.deepEqual(protectedRoots(lower), protectedRoots(env));
  const { USERPROFILE: _omitted, ...missing } = env;
  assert.throws(() => protectedRoots(missing), /USERPROFILE/);
});

test('listRoots lists each file with path, size, mtimeMs and sha256; a missing root is absent', (t) => {
  const a = tempDir(t, 'krate-demo-listroots');
  const b = tempDir(t, 'krate-demo-listroots');
  writeFile(path.join(a, 'x.txt'), 'abc');
  writeFile(path.join(a, 'sub', 'y.bin'), 'hello');
  writeFile(path.join(b, 'z.json'), '{}');
  const missing = path.join(b, 'does-not-exist');
  const listing = listRoots([a, b, missing]);
  assert.equal(listing.length, 3);

  assert.equal(listing[0].root, a);
  assert.equal(listing[0].absent, false);
  assert.deepEqual(listing[0].files.map(({ path: p, size, sha256: h }) => ({ p, size, h })), [
    { p: 'sub/y.bin', size: 5, h: sha256('hello') },
    { p: 'x.txt', size: 3, h: sha256('abc') },
  ]);
  for (const f of listing[0].files) {
    assert.equal(f.mtimeMs, fs.statSync(path.join(a, ...f.path.split('/'))).mtimeMs);
  }
  assert.deepEqual(listing[0].dirs, ['sub']);
  assert.deepEqual(listing[1].files.map((f) => f.path), ['z.json']);

  assert.equal(listing[2].root, missing);
  assert.equal(listing[2].absent, true);
  assert.deepEqual(listing[2].files, []);
});

test('compareListings: identical, inconclusive with the plugin module loaded, changed otherwise', (t) => {
  const env = fakeProtectedEnv(t);
  const appDataPlugin = path.join(env.APPDATA, 'Krate Audio', 'Profundum');
  writeFile(path.join(appDataPlugin, 'ui_state.json'), '{"zoom_percent":100}');
  writeFile(path.join(env.ProgramData, 'Krate Audio', 'Profundum', 'Presets', 'a.vstpreset'), 'preset');
  const roots = protectedRoots(env);
  const before = listRoots(roots);
  const host = [{ image: 'PluginBuddy.exe', pid: 4242, plugin: 'profundum', module: 'Profundum.vst3' }];

  assert.equal(compareListings(before, listRoots(roots), host), 'identical');
  assert.equal(compareListings(before, listRoots(roots), []), 'identical');

  writeFile(path.join(appDataPlugin, 'ui_state.json'), '{"zoom_percent":150}');
  const afterUi = listRoots(roots);
  assert.equal(compareListings(before, afterUi, host), 'inconclusive');
  assert.equal(compareListings(before, afterUi, []), 'changed');
  const otherPlugin = [{ image: 'PluginBuddy.exe', pid: 4242, plugin: 'vorago', module: 'Vorago.vst3' }];
  assert.equal(compareListings(before, afterUi, otherPlugin), 'changed', 'only the loaded plugin can explain it');

  // A change under %PROGRAMDATA%\Krate Audio is never explained by a host.
  writeFile(path.join(env.ProgramData, 'Krate Audio', 'Profundum', 'Presets', 'a.vstpreset'), 'preset2');
  assert.equal(compareListings(before, listRoots(roots), host), 'changed');
});

test('compareListings: a created directory or root is a change; a VST3 bundle change can be explained', (t) => {
  const env = fakeProtectedEnv(t);
  const roots = protectedRoots(env);
  const vst3 = roots[0].root;
  writeFile(path.join(vst3, 'Profundum.vst3', 'Contents', 'x64-win', 'Profundum.vst3'), 'module');
  fs.mkdirSync(path.join(env.USERPROFILE, 'Documents', 'Krate Audio'), { recursive: true });
  const before = listRoots(roots);
  const host = [{ image: 'PluginBuddy.exe', pid: 7, module: 'Profundum.vst3' }];

  writeFile(path.join(vst3, 'Profundum.vst3', 'Contents', 'x64-win', 'Profundum.vst3'), 'module2');
  assert.equal(compareListings(before, listRoots(roots), host), 'inconclusive');

  const before2 = listRoots(roots);
  fs.mkdirSync(path.join(env.USERPROFILE, 'Documents', 'Krate Audio', 'Profundum'));
  assert.equal(compareListings(before2, listRoots(roots), host), 'changed', 'an empty new directory is a write');
  fs.rmdirSync(path.join(env.USERPROFILE, 'Documents', 'Krate Audio', 'Profundum'));
  assert.equal(compareListings(before2, listRoots(roots), host), 'identical');

  fs.mkdirSync(roots[4].root, { recursive: true });
  assert.equal(compareListings(before2, listRoots(roots), host), 'changed', 'a created root is a write');
});

test('parseTasklistCsv parses rows into { image, pid } and skips the INFO line', () => {
  const text = '"PluginBuddy.exe","4242","Profundum.vst3"\r\n"Some, Host.exe","17","PROFUNDUM.VST3"\r\n';
  assert.deepEqual(parseTasklistCsv(text), [{ image: 'PluginBuddy.exe', pid: 4242 }, { image: 'Some, Host.exe', pid: 17 }]);
  assert.deepEqual(parseTasklistCsv('INFO: No tasks are running which match the specified criteria.\r\n'), []);
});

test('kratePluginProcesses runs tasklist /m <Plugin>.vst3 /fo csv /nh per plugin directory except shared', (t) => {
  const pluginsDir = tempDir(t, 'krate-demo-plugins');
  for (const d of ['vorago', 'shared', 'profundum']) fs.mkdirSync(path.join(pluginsDir, d));
  fs.writeFileSync(path.join(pluginsDir, 'CLAUDE.md'), 'not a plugin');
  const calls = [];
  const exec = (cmd, args) => {
    calls.push([cmd, ...args]);
    return args[1] === 'Profundum.vst3' ? '"PluginBuddy.exe","4242","Profundum.vst3"\r\n'
      : 'INFO: No tasks are running which match the specified criteria.\r\n';
  };
  const procs = kratePluginProcesses({ pluginsDir, exec });
  assert.deepEqual(calls, [
    ['tasklist', '/m', 'Profundum.vst3', '/fo', 'csv', '/nh'],
    ['tasklist', '/m', 'Vorago.vst3', '/fo', 'csv', '/nh'],
  ]);
  assert.deepEqual(procs, [{ image: 'PluginBuddy.exe', pid: 4242, plugin: 'profundum', module: 'Profundum.vst3' }]);
});
