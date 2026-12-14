// Tests for lane-common.js (specs/krate-demo-phase1 task T033; FR-012, FR-013, FR-046, FR-074, plan §3.10).
// Every case works in its own fs.mkdtemp directory: no case reads or writes the user's real folders, and the FR-013
// listing case passes a fake environment and an injected process list (no tasklist run).
'use strict';

const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { PassThrough } = require('node:stream');

const lane = require('./lane-common.js');

const tempDir = (t, prefix) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), prefix));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
};

test('parseLaneArgs reads --dry-run', () => {
  assert.deepEqual(lane.parseLaneArgs(['--dry-run']), { dryRun: true });
  assert.deepEqual(lane.parseLaneArgs([]), { dryRun: false });
  assert.throws(() => lane.parseLaneArgs(['--bogus']), /--bogus/);
});

test('writeRecord writes under either records root', (t) => {
  const root = tempDir(t, 'lane-common-repo-');
  const a = lane.writeRecord('specs/krate-demo-phase1/evidence/records/l1.md', '# L1\n', { repoRoot: root });
  assert.equal(a, path.join(root, 'specs', 'krate-demo-phase1', 'evidence', 'records', 'l1.md'));
  assert.equal(fs.readFileSync(a, 'utf8'), '# L1\n');

  const b = lane.writeRecord('specs/krate-demo/probes/records/P1-04/result.json', { ok: true }, { repoRoot: root });
  assert.deepEqual(JSON.parse(fs.readFileSync(b, 'utf8')), { ok: true });

  const abs = path.join(root, 'specs', 'krate-demo', 'probes', 'records', 'L5', 'P1-20', 'command.txt');
  assert.equal(lane.writeRecord(abs, 'node x\n', { repoRoot: root }), abs);
});

test('writeRecord refuses a path outside the records roots', (t) => {
  const root = tempDir(t, 'lane-common-repo-');
  const outside = [
    'specs/krate-demo-phase1/evidence/lanes.md',
    'specs/krate-demo-phase1/evidence/records/../lanes.md',
    'specs/krate-demo-phase1/evidence/records',
    'specs/krate-demo/probes/results.md',
    'plugins/profundum/demo/metadata.json',
    path.join(os.tmpdir(), 'elsewhere.md'),
  ];
  for (const p of outside) {
    assert.throws(() => lane.writeRecord(p, 'x', { repoRoot: root }), /outside records/, p);
  }
  assert.equal(fs.readdirSync(root).length, 0);
});

test('confirmOrExit exits with 1 on "n" and resolves on "yes"', async () => {
  const exits = [];
  const exit = (code) => exits.push(code);
  await lane.confirmOrExit('Go on?', { ask: async () => 'n', exit });
  assert.deepEqual(exits, [1]);

  assert.equal(await lane.confirmOrExit('Go on?', { ask: async () => 'yes', exit }), true);
  assert.equal(await lane.confirmOrExit('Go on?', { ask: async () => ' Y ', exit }), true);
  assert.deepEqual(exits, [1]);
});

test('ask reads one line from injected streams', async () => {
  const input = new PassThrough();
  const output = new PassThrough();
  const answer = lane.ask('Ready? ', { input, output });
  input.write('yes\n');
  assert.equal(await answer, 'yes');

  const closed = new PassThrough();
  const empty = lane.ask('Ready? ', { input: closed, output: new PassThrough() });
  closed.end();
  assert.equal(await empty, '');
});

test('spikeExe takes KRATE_DEMO_SPIKE_EXE, else the probe build path', () => {
  assert.equal(lane.spikeExe({ env: { KRATE_DEMO_SPIKE_EXE: 'X' } }), 'X');
  assert.equal(lane.spikeExe({ env: {} }),
    path.join(lane.repoRoot, 'build', 'krate-demo-probes', 'bin', 'Release', 'krate_demo_host_spike.exe'));
});

test('repoRoot is the repository root', () => {
  assert.ok(fs.existsSync(path.join(lane.repoRoot, 'specs', 'krate-demo-phase1', 'evidence', 'lane-common.js')));
});

test('withLaunchEnv seeds, reads, runs fn and removes a left-over probe root', async (t) => {
  const temp = tempDir(t, 'lane-common-env-');
  const baseEnv = { TEMP: temp, TMP: temp };
  let seen = null;
  const run = await lane.withLaunchEnv({ plugin: 'Profundum', seed: true, baseEnv }, async (launch) => {
    seen = launch;
    assert.equal(launch.env.APPDATA, launch.appData);
    return 42;
  });
  assert.equal(run.result, 42);
  assert.equal(run.reading1.updateState.sha256, seen.seedSha256);
  assert.equal(run.reading1.uiState, 'absent');
  assert.equal(run.removedBySpike, false);
  assert.equal(run.deletedByLauncher, true);
  assert.equal(fs.existsSync(seen.probeRoot), false);
});

test('withLaunchEnv records a root the spike removed itself, and cleans up when fn throws', async (t) => {
  const temp = tempDir(t, 'lane-common-env-');
  const baseEnv = { TEMP: temp, TMP: temp };
  const run = await lane.withLaunchEnv({ plugin: 'Profundum', seed: false, baseEnv }, async (launch) => {
    fs.rmSync(launch.probeRoot, { recursive: true, force: true });
  });
  assert.equal(run.reading1.updateState, 'absent');
  assert.equal(run.removedBySpike, true);
  assert.equal(run.deletedByLauncher, false);

  await assert.rejects(lane.withLaunchEnv({ plugin: 'Profundum', seed: false, baseEnv }, async () => {
    throw new Error('spike died');
  }), /spike died/);
  assert.deepEqual(fs.readdirSync(temp), []);
});

test('listingsBefore / listingsAfter compare the FR-013 roots of the given environment', async (t) => {
  const temp = tempDir(t, 'lane-common-roots-');
  const env = {};
  for (const name of ['LOCALAPPDATA', 'CommonProgramFiles', 'CommonProgramFiles(x86)', 'ProgramData', 'APPDATA',
    'USERPROFILE']) {
    env[name] = path.join(temp, name.replace(/[()]/g, ''));
    fs.mkdirSync(env[name]);
  }
  const krateAppData = path.join(env.APPDATA, 'Krate Audio', 'Profundum');
  fs.mkdirSync(krateAppData, { recursive: true });
  const noProcs = () => [];

  const before = await lane.listingsBefore({ env, processes: noProcs });
  assert.equal(before.listings.length, 6);
  assert.deepEqual(before.processes, []);
  assert.equal((await lane.listingsAfter(before, { env, processes: noProcs })).outcome, 'identical');

  fs.writeFileSync(path.join(krateAppData, 'ui_state.json'), '{}');
  assert.equal((await lane.listingsAfter(before, { env, processes: noProcs })).outcome, 'changed');
  const hostProcs = () => [{ image: 'host.exe', pid: 1, plugin: 'profundum', module: 'Profundum.vst3' }];
  const after = await lane.listingsAfter(before, { env, processes: hostProcs });
  assert.equal(after.outcome, 'inconclusive');
  assert.equal(after.processes.length, 1);
});
