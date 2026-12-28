// Tests for lane-b17-build.mjs (specs/krate-demo-phase17 tasks.md T047; plan §10 "B17"; SC-029).
// Run: node --test specs/krate-demo-phase17/evidence/lane-b17-build.test.mjs
// Nothing here configures, builds, loads a plugin, deletes a build tree or reads a system folder: main() gets planted
// steps, and the two listings are of a temporary folder.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import {
  BUNDLES, configureArgs, foundInterface, main, OFF_TREE, removeOffTree, runPluginval, TARGETS, treeProblems,
} from './lane-b17-build.mjs';
import { listing, PHASE_TREE, REPO_ROOT, requireLaneRecord } from './lane-common.mjs';

const HEAD = 'a'.repeat(40);
const INSTALLS = ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];
const HIT = 'x.vst3: presentation interface IID (COM order) at offset 4720008\r\n';
const NO_HIT = 'check-presentation-absent: no presentation interface IID in 1 bundle(s)\n';

const cacheOf = (tree) => ({
  KRATE_PRESENTATION_API: tree === PHASE_TREE ? 'ON' : 'OFF', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF',
});
const cacheText = (switches) => Object.entries(switches).map(([name, value]) => `${name}:BOOL=${value}`).join('\r\n');

function tempFolder(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-b17-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
}

/**
 * Runs the lane with every step planted as it must be, except those in `changed`. `system` stands for the system folders.
 * -> { exitCode, steps, lastLine, record }: steps are the names of the started ones; record is null when none was written.
 */
function runLane(t, change = () => ({})) {
  const dir = tempFolder(t);
  const system = path.join(dir, 'system');
  const out = path.join(dir, 'lane-b17');
  fs.mkdirSync(system);
  fs.writeFileSync(path.join(system, 'installed.vst3'), 'x');
  const steps = [];
  const said = [];
  const step = (name, result) => { steps.push(name); return { exitCode: 0, ...result }; };
  const seams = {
    out,
    say: (line) => said.push(line),
    busyMachine: () => null,
    requireTools: () => {},
    headCommit: () => HEAD,
    phaseBase: () => 'b'.repeat(40),
    requireCommittedSources: () => {},
    requireLaneRecord: (name, head) => requireLaneRecord(name, head, () => ({ head: HEAD, passed: true })),
    readCache: (tree) => cacheText(cacheOf(tree)),
    offTreeExists: () => false,
    listing: (file) => listing(file, { roots: [system] }),
    configure: () => step('configure'),
    build: (tree, targets, log) => step(`build ${tree}`, { log }),
    warningCheck: () => step('warnings'),
    hashBinaries: () => ({ binaries: {}, missing: [] }),
    bundleCheck: (bundle, log) => {
      const on = bundle.startsWith(PHASE_TREE);
      fs.writeFileSync(log, on ? HIT : NO_HIT);
      return step(`check ${bundle}`, { exitCode: on ? 1 : 0, log });
    },
    runPluginval: (bundle) => step(`pluginval ${bundle}`, { seedUnchanged: true }),
    removeOffTree: () => steps.push('remove'),
  };
  const exitCode = main([], { ...seams, ...change({ seams, system, steps, step }) });
  const file = path.join(out, 'result.json');
  const record = fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null;
  return { exitCode, steps, lastLine: said.at(-1), record };
}

// Exit 2, no build, no record.
function assertRefused(t, change, pattern, started = []) {
  const run = runLane(t, change);
  assert.equal(run.exitCode, 2);
  assert.deepEqual(run.steps, started);
  assert.equal(run.record, null);
  assert.match(run.lastLine, /^lane-b17: refused: /);
  assert.match(run.lastLine, pattern);
}

// Exit 1 with exactly one failure that matches, and the lane's own tree deleted.
function assertRed(t, change, pattern) {
  const run = runLane(t, change);
  assert.equal(run.exitCode, 1);
  assert.equal(run.record.passed, false);
  assert.equal(run.record.failures.length, 1, run.record.failures.join(' | '));
  assert.match(run.record.failures[0], pattern);
  assert.match(run.lastLine, /^lane-b17: FAIL /);
  assert.equal(run.steps.at(-1), 'remove');
  return run;
}

// ---- the whole lane ---------------------------------------------------------------------------------------------------

test('every step as required: exit 0, the steps in order, the record and the last line', (t) => {
  const run = runLane(t);
  assert.equal(run.exitCode, 0, run.lastLine);
  assert.deepEqual(run.steps, [
    'configure', `build ${PHASE_TREE}`, `build ${OFF_TREE}`, 'warnings', 'warnings',
    `check ${BUNDLES.on.profundum}`, `check ${BUNDLES.on.seraphis}`,
    `check ${BUNDLES.off.profundum}`, `check ${BUNDLES.off.seraphis}`,
    `pluginval ${BUNDLES.on.profundum}`, `pluginval ${BUNDLES.on.seraphis}`, 'remove',
  ]);
  assert.match(run.lastLine, /^lane-b17: PASS .*, system folders identical, install switches OFF$/);
  assert.equal(run.record.head, HEAD);
  assert.equal(run.record.phaseBase, 'b'.repeat(40));
  assert.equal(run.record.passed, true);
  assert.equal(run.record.lastLine, run.lastLine);
  assert.deepEqual(run.record.failures, []);
});

// ---- refusals ---------------------------------------------------------------------------------------------------------

test('refused: a busy machine, a missing tool, uncommitted code, a leftover tree', (t) => {
  const throws = (message) => () => { throw new Error(message); };
  assertRefused(t, () => ({ busyMachine: () => 'cl.exe (pid 7)' }), /busy: cl\.exe \(pid 7\)/);
  assertRefused(t, () => ({ busyMachine: throws('process list unreadable') }), /process list unreadable/);
  assertRefused(t, () => ({ requireTools: throws('pluginval missing') }), /pluginval missing/);
  assertRefused(t, () => ({ requireCommittedSources: throws('1 uncommitted source file(s)') }), /uncommitted/);
  assertRefused(t, () => ({ offTreeExists: () => true }), /F:\/tmp\/krate-demo-phase17\/off-bundles already exists/);
});

test('refused: A17 has no record, did not pass, or passed for another HEAD', (t) => {
  const planted = (read) => () => ({ requireLaneRecord: (name, head) => requireLaneRecord(name, head, read) });
  assertRefused(t, planted(() => { throw new Error('ENOENT'); }), /run lane A17 first.*ENOENT/);
  assertRefused(t, planted(() => ({ head: HEAD, passed: false })), /run lane A17 first.*did not pass/);
  assertRefused(t, planted(() => ({ head: 'c'.repeat(40), passed: true })), /run lane A17 first.*HEAD/);
});

test('refused: an install switch of either tree that is not OFF, or the wrong option, before anything is built', (t) => {
  const planted = (tree, name, value) => () => ({
    readCache: (asked) => cacheText({ ...cacheOf(asked), ...(asked === tree ? { [name]: value } : {}) }),
  });
  for (const name of INSTALLS) {
    for (const value of ['ON', '']) {
      assertRefused(t, planted(PHASE_TREE, name, value), new RegExp(`${name} is .* in ${PHASE_TREE}`));
      // The lane's own tree exists only after its configure; it is deleted again.
      assertRefused(t, planted(OFF_TREE, name, value), new RegExp(`${name} is .* in ${OFF_TREE}`), ['configure', 'remove']);
    }
  }
  assertRefused(t, planted(PHASE_TREE, 'KRATE_PRESENTATION_API', 'OFF'), /KRATE_PRESENTATION_API is OFF/);
  assertRefused(t, planted(OFF_TREE, 'KRATE_PRESENTATION_API', 'ON'), /KRATE_PRESENTATION_API is ON/, ['configure', 'remove']);
});

test('an argument is a usage error: exit 2, nothing started', (t) => {
  t.mock.method(console, 'error', () => {});
  assert.equal(main(['--force'], { busyMachine: () => assert.fail('started') }), 2);
});

// ---- red results ------------------------------------------------------------------------------------------------------

test('red: the bundle check must exit 1 with a hit on each ON bundle and 0 on each OFF bundle', (t) => {
  const planted = (target, exitCode, text) => ({ seams }) => ({
    bundleCheck: (bundle, log) => {
      const check = seams.bundleCheck(bundle, log);
      if (bundle !== target) return check;
      fs.writeFileSync(log, text);
      return { ...check, exitCode };
    },
  });
  for (const [plugin, bundle] of Object.entries(BUNDLES.on)) {
    for (const exitCode of [0, 2, null]) {
      assertRed(t, planted(bundle, exitCode, NO_HIT), new RegExp(`${plugin} ON.*bundle check.*exit ${exitCode}`));
    }
    assertRed(t, planted(bundle, 1, 'Error: Cannot find module\n'), new RegExp(`${plugin} ON.*no hit`));
  }
  for (const [plugin, bundle] of Object.entries(BUNDLES.off)) {
    for (const exitCode of [1, 2, null]) {
      assertRed(t, planted(bundle, exitCode, HIT), new RegExp(`${plugin} OFF.*bundle check.*exit ${exitCode}`));
    }
  }
  assert.equal(foundInterface(HIT), true);
  assert.equal(foundInterface(NO_HIT), false);
});

test('red: pluginval does not exit 0 on one of the two ON bundles, or an update check ran', (t) => {
  const planted = (target, result) => ({ seams }) => ({
    runPluginval: (bundle, log) => ({ ...seams.runPluginval(bundle, log), ...(bundle === target ? result : {}) }),
  });
  for (const [plugin, bundle] of Object.entries(BUNDLES.on)) {
    for (const exitCode of [1, 0xC0000005, null]) {
      assertRed(t, planted(bundle, { exitCode }), new RegExp(`${plugin} ON.*pluginval.*exit ${exitCode}`));
    }
    assertRed(t, planted(bundle, { seedUnchanged: false }), new RegExp(`${plugin} ON.*update check`));
  }
});

test('red: one entry of the system folders added, changed or removed during the lane', (t) => {
  const duringBuild = (act) => ({ seams, system }) => ({
    build: (tree, targets, log) => {
      if (tree === PHASE_TREE) act(system);
      return seams.build(tree, targets, log);
    },
  });
  assertRed(t, duringBuild((dir) => fs.writeFileSync(path.join(dir, 'new.vst3'), '')), /system folders.*added: .*new\.vst3/);
  assertRed(t, duringBuild((dir) => fs.writeFileSync(path.join(dir, 'installed.vst3'), 'xy')), /changed: .*installed\.vst3/);
  assertRed(t, duringBuild((dir) => fs.rmSync(path.join(dir, 'installed.vst3'))), /removed: .*installed\.vst3/);
  // A listing that was not written never counts as identical.
  assertRed(t, () => ({ listing: () => ({ error: 'EPERM' }) }), /system folders/);
});

test('red: a switch that reads other than OFF after the builds', (t) => {
  for (const tree of [PHASE_TREE, OFF_TREE]) {
    for (const name of INSTALLS) {
      assertRed(t, ({ steps }) => ({
        readCache: (asked) => cacheText({
          ...cacheOf(asked), ...(asked === tree && steps.includes(`build ${OFF_TREE}`) ? { [name]: 'ON' } : {}),
        }),
      }), new RegExp(`${name} is ON in ${tree}`));
    }
  }
});

test('red: a compiler warning, a missing binary, a tree that cannot be deleted', (t) => {
  assertRed(t, ({ step }) => {
    let calls = 0;
    return { warningCheck: () => step('warnings', { exitCode: (calls += 1) === 2 ? 1 : 0 }) };
  }, /OFF build, compiler warning check: exit 1/);
  assertRed(t, () => ({ hashBinaries: () => ({ binaries: {}, missing: ['x/y.exe'] }) }), /x\/y\.exe missing/);
  const run = runLane(t, () => ({ removeOffTree: () => { throw new Error('EBUSY'); } }));
  assert.equal(run.exitCode, 1);
  assert.match(run.lastLine, /off-bundles not deleted: EBUSY/);
});

test('red: a failed configure or build ends the run; the listing is still compared and the tree deleted', (t) => {
  const configure = assertRed(t, ({ step }) => ({ configure: () => step('configure', { exitCode: 1 }) }), /configure.*exit 1/);
  assert.deepEqual(configure.steps, ['configure', 'remove']);
  assert.equal(configure.record.listings.identical, true);
  for (const failing of [PHASE_TREE, OFF_TREE]) {
    const run = assertRed(t, ({ seams }) => ({
      build: (tree, targets, log) => ({ ...seams.build(tree, targets, log), exitCode: tree === failing ? 1 : 0 }),
    }), /build of .*exit 1/);
    assert.equal(run.steps.at(-2), `build ${failing}`);
    assert.equal(run.record.listings.identical, true);
  }
});

test('red: a step that throws still deletes the tree and leaves a record', (t) => {
  const run = assertRed(t, () => ({ runPluginval: () => { throw new Error('planted'); } }), /planted/);
  assert.equal(run.record.passed, false);
});

// ---- the parts --------------------------------------------------------------------------------------------------------

test('the targets and the bundles: ON in the phase tree, OFF in the lane\'s own tree', () => {
  assert.equal(PHASE_TREE, 'build/krate-demo-probes');
  assert.equal(OFF_TREE, 'F:/tmp/krate-demo-phase17/off-bundles');
  assert.deepEqual(TARGETS, {
    on: ['Profundum', 'Seraphis', 'krate_demo_host', 'KrateDemoFixture'], off: ['Profundum', 'Seraphis'],
  });
  for (const [side, tree] of [['on', PHASE_TREE], ['off', OFF_TREE]]) {
    assert.deepEqual(BUNDLES[side], {
      profundum: `${tree}/VST3/Release/Profundum.vst3`, seraphis: `${tree}/VST3/Release/Seraphis.vst3`,
    });
  }
});

test('treeProblems: names every switch that differs, and one that is not there', () => {
  assert.deepEqual(treeProblems('on', cacheText(cacheOf(PHASE_TREE))), []);
  assert.deepEqual(treeProblems('off', cacheText(cacheOf(OFF_TREE))), []);
  assert.equal(treeProblems('on', '').length, 3);
  assert.match(treeProblems('off', '')[0], /KRATE_PRESENTATION_API is not set/);
});

test('configureArgs: the lane\'s own tree, three switches OFF, the dependencies by path and no download', () => {
  const args = configureArgs(['catch2-build', 'catch2-src', 'catch2-subbuild', 'nlohmann_json-src']);
  const repo = REPO_ROOT.replaceAll('\\', '/');
  assert.equal(args[args.indexOf('-S') + 1], repo);
  assert.equal(args[args.indexOf('-B') + 1], OFF_TREE);
  for (const name of ['KRATE_PRESENTATION_API', ...INSTALLS]) assert.ok(args.includes(`-D${name}=OFF`), name);
  assert.ok(args.includes('-DFETCHCONTENT_FULLY_DISCONNECTED=ON'));
  assert.deepEqual(args.filter((arg) => arg.startsWith('-DFETCHCONTENT_SOURCE_DIR_')), [
    `-DFETCHCONTENT_SOURCE_DIR_CATCH2=${repo}/${PHASE_TREE}/_deps/catch2-src`,
    `-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${repo}/${PHASE_TREE}/_deps/nlohmann_json-src`,
  ]);
});

test('removeOffTree deletes that one folder, by its full name', () => {
  const calls = [];
  removeOffTree((target) => calls.push(target));
  assert.deepEqual(calls, ['F:/tmp/krate-demo-phase17/off-bundles']);
});

test('runPluginval: strictness 5, the bundle by its full path, behind a seeded profile that is removed', (t) => {
  const root = tempFolder(t);
  const run = (touchSeed) => {
    const calls = [];
    const result = runPluginval(BUNDLES.on.seraphis, 'planted.log', {
      root,
      run: (command, args, log, { env }) => {
        const seed = path.join(env.APPDATA, 'Krate Audio', 'Seraphis', 'update_state.json');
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
  assert.deepEqual(call.args, ['--strictness-level', '5', '--validate', path.resolve(REPO_ROOT, BUNDLES.on.seraphis)]);
  assert.equal(call.log, 'planted.log');
  assert.equal(call.seeded, true);
  for (const name of ['APPDATA', 'LOCALAPPDATA', 'USERPROFILE']) {
    assert.ok(call.env[name].startsWith(path.resolve(root) + path.sep), `${name} ${call.env[name]}`);
  }
  assert.equal(run(true).result.seedUnchanged, false);
  assert.deepEqual(fs.readdirSync(root), []);
});
