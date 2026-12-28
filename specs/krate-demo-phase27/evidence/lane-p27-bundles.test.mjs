// Tests for lane-p27-bundles.mjs (specs/krate-demo-phase27 tasks.md T089; plan 10 "P27"; SC-010).
// Run: node --test specs/krate-demo-phase27/evidence/lane-p27-bundles.test.mjs
// Nothing here configures, builds, loads a plugin, deletes a build tree or reads a system folder: main() gets planted
// steps, and the two listings are of a folder of the test's own.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { listing, OFF_TREE, PHASE_TREE, PLUGINS, REPO_ROOT, requireLaneRecord, SCRATCH_DIR } from './lane-common.mjs';
import { BUNDLES, bundleProblem, main, runPluginval, TARGETS } from './lane-p27-bundles.mjs';

const HEAD = 'a'.repeat(40);
const THREE = ['KRATE_PRESENTATION_API', 'VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];
const FOLDERS = PLUGINS.map((p) => p.folder);

const cacheText = (changed = {}) => Object.entries({ ...Object.fromEntries(THREE.map((name) => [name, 'OFF'])), ENABLE_ASAN: 'OFF', ...changed })
  .map(([name, value]) => `${name}:BOOL=${value}`).join('\r\n');

// A new folder of this test, deleted by its full name afterwards. listing() writes below SCRATCH_DIR only.
function tempFolder(t) {
  fs.mkdirSync(SCRATCH_DIR, { recursive: true });
  const dir = fs.mkdtempSync(path.join(SCRATCH_DIR, 'lane-p27-test-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
}

/**
 * Runs the lane with every step planted as it must be, except those that `change` returns. `system` stands for the system
 * folders. -> { exitCode, steps, said, lastLine, record, scratch, system }: steps are the started ones in order; record is
 * null when none was written.
 */
function runLane(t, change = () => ({})) {
  const dir = tempFolder(t);
  const system = path.join(dir, 'system');
  const out = path.join(dir, 'lane-p27');
  const scratch = path.join(dir, 'listings');
  fs.mkdirSync(system);
  fs.writeFileSync(path.join(system, 'installed.vst3'), 'x');
  const steps = [];
  const said = [];
  const step = (name, result) => { steps.push(name); return { exitCode: 0, ...result }; };
  const seams = {
    out,
    scratch,
    say: (line) => said.push(line),
    busyMachine: () => null,
    requireTools: () => {},
    headCommit: () => HEAD,
    phaseBase: () => 'b'.repeat(40),
    requireCommittedSources: () => {},
    requireLaneRecord: (name, head) => requireLaneRecord(name, head, () => ({ head: HEAD, passed: true })),
    offTreeExists: () => false,
    depsFolders: () => ['catch2-src'],
    listing: (file) => { steps.push('listing'); return listing(file, { roots: [system] }); },
    configure: () => step('configure'),
    readCache: (tree) => { steps.push(`read ${tree}`); return cacheText(); },
    build: (tree, targets, log) => step(`build ${tree} ${targets.join(' ')}`, { log }),
    warningCheck: () => step('warnings'),
    bundles: BUNDLES,
    realPath: (p) => path.resolve(p),
    sha256File: () => 'c'.repeat(64),
    bundleCheck: (bundle) => step(`check ${bundle}`),
    runPluginval: (bundle) => step(`pluginval ${bundle}`, { seedUnchanged: true }),
    removeTree: (tree) => steps.push(`remove ${tree}`),
  };
  const exitCode = main([], { ...seams, ...change({ seams, system, steps, step }) });
  const file = path.join(out, 'result.json');
  const record = fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null;
  return { exitCode, steps, said, lastLine: said.at(-1), record, scratch, system };
}

const started = (run, name) => run.steps.filter((s) => s.startsWith(`${name} `));

// Exit 2, no build, no record; `steps` are those that were started all the same.
function assertRefused(t, change, pattern, steps = []) {
  const run = runLane(t, change);
  assert.equal(run.exitCode, 2, run.lastLine);
  assert.deepEqual(run.steps, steps);
  assert.equal(run.record, null);
  assert.match(run.lastLine, /^lane-p27: refused: /);
  assert.match(run.lastLine, pattern);
  assert.equal(fs.existsSync(run.scratch), false);
}

// Exit 1 with exactly one failure that matches, and the tree still there.
function assertRed(t, change, pattern) {
  const run = runLane(t, change);
  assert.equal(run.exitCode, 1, run.lastLine);
  assert.equal(run.record.passed, false);
  assert.equal(run.record.failures.length, 1, run.record.failures.join(' | '));
  assert.match(run.record.failures[0], pattern);
  assert.match(run.lastLine, /^lane-p27: FAIL /);
  assert.equal(run.record.lastLine, run.lastLine);
  assert.deepEqual(started(run, 'remove'), []);
  assert.equal(run.steps.at(-1), 'listing'); // whatever failed, the system folders are looked at again
  return run;
}

// ---- the whole lane ---------------------------------------------------------------------------------------------------

test('every step as required: exit 0, the steps in order, the record and the last line; the tree stays', (t) => {
  const run = runLane(t);
  assert.equal(run.exitCode, 0, run.lastLine);
  const bundles = FOLDERS.map((folder) => BUNDLES[folder]);
  assert.deepEqual(run.steps, [
    'listing', 'configure', `read ${OFF_TREE}`, `build ${OFF_TREE} ${TARGETS.join(' ')}`, 'warnings',
    ...bundles.map((bundle) => `check ${bundle}`), ...bundles.map((bundle) => `pluginval ${bundle}`), `read ${OFF_TREE}`, 'listing',
  ]);
  assert.match(run.lastLine, /^lane-p27: PASS pluginval exit 0 on 9 bundles/);
  assert.equal(run.record.head, HEAD);
  assert.equal(run.record.phaseBase, 'b'.repeat(40));
  assert.equal(run.record.passed, true);
  assert.equal(run.record.lastLine, run.lastLine);
  assert.deepEqual(run.record.failures, []);
  for (const name of THREE) assert.equal(run.record.switches[name], 'OFF');
  assert.deepEqual(Object.keys(run.record.bundles), FOLDERS);
});

test('the record holds the hashes and the verdict of the listings and names no system folder; the listings are deleted', (t) => {
  for (const change of [
    () => ({}),
    ({ seams, system }) => ({
      build: (...args) => { fs.writeFileSync(path.join(system, 'new.vst3'), ''); return seams.build(...args); },
    }),
  ]) {
    const run = runLane(t, change);
    assert.match(run.record.listings.before, /^[0-9a-f]{64}$/);
    assert.match(run.record.listings.after, /^[0-9a-f]{64}$/);
    const text = JSON.stringify(run.record);
    assert.doesNotMatch(text, /installed\.vst3|new\.vst3/);
    assert.equal(text.includes(JSON.stringify(run.system).slice(1, -1)), false);
    assert.equal(fs.existsSync(run.scratch), false);
  }
});

// ---- refusals ---------------------------------------------------------------------------------------------------------

test('refused before anything is started: a busy machine, a missing tool, uncommitted code, no sources, a tree that is there', (t) => {
  const throws = (message) => () => { throw new Error(message); };
  assertRefused(t, () => ({ busyMachine: () => 'cl.exe (pid 7)' }), /busy: cl\.exe \(pid 7\)/);
  assertRefused(t, () => ({ busyMachine: throws('process list unreadable') }), /process list unreadable/);
  assertRefused(t, () => ({ requireTools: throws('pluginval missing') }), /pluginval missing/);
  assertRefused(t, () => ({ requireCommittedSources: throws('1 uncommitted source file(s)') }), /uncommitted/);
  assertRefused(t, () => ({ depsFolders: throws('ENOENT: _deps') }), /ENOENT: _deps/);
  assertRefused(t, () => ({ offTreeExists: () => true }), /F:\/tmp\/krate-demo-phase27\/off already exists/);
});

test('refused: A27 has no record, did not pass, or passed for another HEAD', (t) => {
  const planted = (read) => () => ({ requireLaneRecord: (name, head) => requireLaneRecord(name, head, read) });
  assertRefused(t, planted(() => { throw new Error('ENOENT'); }), /run lane A27 first.*ENOENT/);
  assertRefused(t, planted(() => ({ head: HEAD, passed: false })), /run lane A27 first.*did not pass/);
  assertRefused(t, planted(() => ({ head: 'd'.repeat(40), passed: true })), /run lane A27 first.*HEAD/);
});

test('refused: the system folders cannot be listed, so nothing could be compared', (t) => {
  assertRefused(t, () => ({ listing: () => ({ sha256: null, error: 'EPERM' }) }), /system folders.*EPERM/);
});

test('refused before any build: a switch that is not OFF, or not in the cache; the tree of this run is deleted', (t) => {
  const steps = ['listing', 'configure', `read ${OFF_TREE}`, `remove ${OFF_TREE}`];
  const planted = (text) => ({ seams }) => ({ readCache: (tree) => { seams.readCache(tree); return text; } });
  for (const name of THREE) {
    for (const value of ['ON', '']) assertRefused(t, planted(cacheText({ [name]: value })), new RegExp(`${name} is `), steps);
    const without = cacheText().split('\r\n').filter((line) => !line.startsWith(name)).join('\r\n');
    assertRefused(t, planted(without), new RegExp(`${name} is not set`), steps);
  }
  assertRefused(t, planted(cacheText({ ENABLE_ASAN: 'ON' })), /ENABLE_ASAN is ON/, steps);
});

test('an argument is a usage error: exit 2, nothing started', (t) => {
  t.mock.method(console, 'error', () => {});
  assert.equal(main(['--force'], { busyMachine: () => assert.fail('started') }), 2);
});

// ---- red results ------------------------------------------------------------------------------------------------------

test('red: one bundle of the nine holds the presentation interface or cannot be checked; the others still run', (t) => {
  for (const [folder, target] of Object.entries(BUNDLES)) {
    for (const exitCode of [1, 2, null]) {
      const run = assertRed(t, ({ seams }) => ({
        bundleCheck: (bundle, log) => ({ ...seams.bundleCheck(bundle, log), ...(bundle === target ? { exitCode } : {}) }),
      }), new RegExp(`^${folder}, bundle check: exit ${exitCode}`));
      assert.equal(started(run, 'pluginval').length, 9);
    }
  }
});

test('red: pluginval does not exit 0 on one bundle of the nine, whatever it printed, or an update check ran', (t) => {
  const planted = (target, result) => ({ seams }) => ({
    runPluginval: (bundle, log) => ({ ...seams.runPluginval(bundle, log), ...(bundle === target ? result : {}) }),
  });
  for (const [folder, bundle] of Object.entries(BUNDLES)) {
    for (const exitCode of [1, 0xC0000005, null]) {
      const run = assertRed(t, planted(bundle, { exitCode, lastLine: 'SUCCESS' }), new RegExp(`^${folder}, pluginval: exit ${exitCode}`));
      assert.equal(started(run, 'pluginval').length, 9);
    }
    assertRed(t, planted(bundle, { seedUnchanged: false }), new RegExp(`^${folder}, pluginval: .*update check`));
  }
});

test('red: a bundle path outside the OFF tree, and that bundle is never loaded', (t) => {
  for (const outside of [
    'C:/Program Files/Common Files/VST3/Vorago.vst3', `${PHASE_TREE}/VST3/Release/Vorago.vst3`,
    `${OFF_TREE}2/VST3/Release/Vorago.vst3`, `${OFF_TREE}/../Vorago.vst3`,
  ]) {
    const run = assertRed(t, () => ({ bundles: { ...BUNDLES, vorago: outside } }), /^vorago: .*not below F:\/tmp\/krate-demo-phase27\/off/);
    assert.equal(started(run, 'check').length, 8);
    assert.equal(started(run, 'pluginval').length, 8);
    assert.equal(run.steps.some((s) => s.includes(outside)), false);
  }
});

test('red: a bundle that is not there after the build, and a plugin that was left out', (t) => {
  const missing = assertRed(t, () => ({
    realPath: (p) => { if (p.includes('Gradus')) throw new Error('ENOENT'); return path.resolve(p); },
  }), /^gradus: .*missing/);
  assert.equal(started(missing, 'pluginval').length, 8);
  const { iterum: _left, ...eight } = BUNDLES;
  assertRed(t, () => ({ bundles: eight }), /^iterum: did not run/);
});

test('red: one entry of the system folders added, changed or removed during the lane; the screen names it', (t) => {
  const duringBuild = (act) => ({ seams, system }) => ({ build: (...args) => { act(system); return seams.build(...args); } });
  for (const [act, counts, line] of [
    [(dir) => fs.writeFileSync(path.join(dir, 'new.vst3'), ''), '1 added, 0 removed, 0 changed', /^added: .*new\.vst3/],
    [(dir) => fs.writeFileSync(path.join(dir, 'installed.vst3'), 'xy'), '0 added, 0 removed, 1 changed', /^changed: .*installed\.vst3/],
    [(dir) => fs.rmSync(path.join(dir, 'installed.vst3')), '0 added, 1 removed, 0 changed', /^removed: .*installed\.vst3/],
  ]) {
    const run = assertRed(t, duringBuild(act), new RegExp(`system folders.*${counts}`));
    assert.ok(run.said.some((said) => line.test(said)), run.said.join('\n'));
  }
});

test('red: the second listing was not written', (t) => {
  let calls = 0;
  const run = assertRed(t, ({ seams }) => ({
    listing: (file) => {
      const result = seams.listing(file);
      calls += 1;
      if (calls === 1) return result;
      fs.rmSync(file);
      return { file, sha256: null, error: 'EPERM: planted' };
    },
  }), /system folders.*not comparable/);
  assert.ok(run.said.some((said) => said.includes('EPERM: planted')));
});

test('red: a switch that reads other than OFF after the build', (t) => {
  for (const name of THREE) {
    assertRed(t, ({ seams, steps }) => ({
      readCache: (tree) => { seams.readCache(tree); return cacheText(steps.includes('warnings') ? { [name]: 'ON' } : {}); },
    }), new RegExp(`after the build.*${name} is ON`));
  }
});

test('red: a compiler warning', (t) => {
  assertRed(t, ({ step }) => ({ warningCheck: () => step('warnings', { exitCode: 1 }) }), /compiler warning check: exit 1/);
});

test('red: a failed configure or build ends the run; the system folders are still compared', (t) => {
  const configure = assertRed(t, ({ step }) => ({ configure: () => step('configure', { exitCode: 1 }) }), /configure.*exit 1/);
  assert.deepEqual(configure.steps, ['listing', 'configure', 'listing']);
  assert.equal(configure.record.listings.verdict, 'identical');
  for (const exitCode of [1, null]) {
    const build = assertRed(t, ({ seams }) => ({ build: (...args) => ({ ...seams.build(...args), exitCode }) }),
      new RegExp(`build.*exit ${exitCode}`));
    assert.deepEqual([...started(build, 'check'), ...started(build, 'pluginval')], []);
  }
});

test('red: a step that throws leaves a record', (t) => {
  assertRed(t, () => ({ runPluginval: () => { throw new Error('planted'); } }), /planted/);
});

// ---- the parts --------------------------------------------------------------------------------------------------------

test('the nine published bundles, by full path in the OFF tree', () => {
  assert.deepEqual(TARGETS, ['Iterum', 'Disrumpo', 'Ruinae', 'Innexus', 'Gradus', 'Membrum', 'Seraphis', 'Vorago', 'Profundum']);
  assert.deepEqual(Object.values(BUNDLES), TARGETS.map((name) => `F:/tmp/krate-demo-phase27/off/VST3/Release/${name}.vst3`));
  assert.deepEqual(Object.keys(BUNDLES), FOLDERS);
});

test('bundleProblem: the real place counts, not the path alone', () => {
  const real = (p) => path.resolve(p);
  assert.equal(bundleProblem(BUNDLES.membrum, real), null);
  assert.match(bundleProblem(OFF_TREE, real), /not below/);
  // a link in the OFF tree that leads to an installed plugin
  const linked = (p) => (p.includes('Membrum') ? 'C:\\installed\\Membrum.vst3' : path.resolve(p));
  const problem = bundleProblem(BUNDLES.membrum, linked);
  assert.match(problem, /not below/);
  assert.doesNotMatch(problem, /installed/); // it goes into the record
  // the whole tree reached through a link is one place
  assert.equal(bundleProblem(BUNDLES.membrum, (p) => path.resolve(p).replace(/^F:\\tmp/i, 'D:\\other')), null);
});

test('runPluginval: strictness 5, the bundle by its full path, behind a seeded profile that is removed', (t) => {
  const root = tempFolder(t);
  const run = (touchSeed) => {
    const calls = [];
    const result = runPluginval(BUNDLES.vorago, 'planted.log', {
      root,
      run: (command, args, log, { env }) => {
        const seed = path.join(env.APPDATA, 'Krate Audio', 'Vorago', 'update_state.json');
        calls.push({ command, args, log, env, seeded: fs.existsSync(seed) });
        if (touchSeed) fs.writeFileSync(seed, '{}');
        return { exitCode: 0 };
      },
    });
    assert.equal(calls.length, 1);
    return { result, call: calls[0] };
  };

  const { result, call } = run(false);
  assert.deepEqual(result, { exitCode: 0, seedUnchanged: true });
  assert.equal(call.command, path.resolve(REPO_ROOT, 'tools/pluginval.exe'));
  assert.deepEqual(call.args, ['--strictness-level', '5', '--validate', path.resolve(BUNDLES.vorago)]);
  assert.equal(call.log, 'planted.log');
  assert.equal(call.seeded, true);
  for (const name of ['APPDATA', 'LOCALAPPDATA', 'USERPROFILE']) {
    assert.ok(call.env[name].startsWith(path.resolve(root) + path.sep), `${name} ${call.env[name]}`);
  }
  assert.equal(run(true).result.seedUnchanged, false);
  assert.deepEqual(fs.readdirSync(root), []);
});
