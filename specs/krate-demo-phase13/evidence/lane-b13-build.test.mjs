// Tests for lane-b13-build.mjs (specs/krate-demo-phase13 tasks.md T046; plan §10 row B13; SC-036).
// Run: node --test specs/krate-demo-phase13/evidence/lane-b13-build.test.mjs
// Nothing here builds, loads a plugin or reads a system folder: the verdict gets planted step results, and the pluginval
// step gets a planted runner and a profile root in a temporary folder.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import {
  BINARIES, BUNDLE, foundInterface, judgeB13, main, runPluginval, switchProblems, SWITCHES, TARGETS,
} from './lane-b13-build.mjs';
import { PHASE_TREE, REPO_ROOT } from './lane-common.mjs';

const cache = (changed = {}) => Object.entries({ ...SWITCHES, ...changed })
  .filter(([, value]) => value !== null)
  .map(([name, value]) => `${name}:BOOL=${value}`).join('\r\n');

const good = (changed = {}) => ({
  listings: { identical: true, lines: ['identical'] },
  switchProblems: [],
  build: { exitCode: 0 },
  warnings: { exitCode: 0 },
  missingBinaries: [],
  bundleCheck: { exitCode: 1, foundInterface: true },
  pluginval: { exitCode: 0, seedUnchanged: true },
  ...changed,
});

// Exactly one failure, and it matches.
function assertFails(changed, pattern) {
  const verdict = judgeB13(good(changed));
  assert.equal(verdict.passed, false);
  assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
  assert.match(verdict.failures[0], pattern);
}

test('judgeB13: every result as required passes', () => {
  assert.deepEqual(judgeB13(good()), { passed: true, failures: [] });
});

test('judgeB13: the bundle check must exit 1: 0 (no interface), 2 (no bundle) and no exit code fail', () => {
  for (const exitCode of [0, 2, null]) {
    assertFails({ bundleCheck: { exitCode, foundInterface: false } }, new RegExp(`bundle check.*exit ${exitCode}`));
  }
});

test('judgeB13: exit 1 without a reported hit fails: Node ends with 1 as well when the check cannot start', () => {
  assertFails({ bundleCheck: { exitCode: 1, foundInterface: false } }, /bundle check.*no hit/);
  assert.equal(foundInterface('build\\x\\Seraphis.vst3: presentation interface IID (COM order) at offset 4720008\r\n'), true);
  assert.equal(foundInterface('Error: Cannot find module \'check-presentation-absent.js\'\n'), false);
  assert.equal(foundInterface('check-presentation-absent: no presentation interface IID in 1 bundle(s)\n'), false);
});

test('judgeB13: pluginval\'s exit code is the verdict', () => {
  for (const exitCode of [1, 0xC0000005, null]) {
    assertFails({ pluginval: { exitCode, seedUnchanged: true } }, new RegExp(`pluginval.*exit ${exitCode}`));
  }
});

test('judgeB13: an update check during pluginval fails', () => {
  assertFails({ pluginval: { exitCode: 0, seedUnchanged: false } }, /pluginval.*seed/);
});

test('judgeB13: a changed system folder fails and is named', () => {
  assertFails({ listings: { identical: false, lines: ['C:/x', 'C:/y'] } }, /system folders.*C:\/x/);
});

test('judgeB13: a compiler warning, a missing binary and a switch changed by the build fail', () => {
  assertFails({ warnings: { exitCode: 1 } }, /warning/);
  assertFails({ missingBinaries: ['x/y.exe'] }, /x\/y\.exe/);
  assertFails({ switchProblems: ['VSTWORK_INSTALL_PRESETS is ON'] }, /VSTWORK_INSTALL_PRESETS is ON/);
});

test('judgeB13: a step that did not run fails; after a red build only the build and the system folders are judged', () => {
  for (const [step, name] of [['warnings', /warning/], ['bundleCheck', /bundle check/], ['pluginval', /pluginval/],
    ['listings', /system folders/]]) {
    assertFails({ [step]: null }, name);
  }
  const redBuild = { build: { exitCode: 1 }, warnings: null, bundleCheck: null, pluginval: null };
  assertFails(redBuild, /build of Seraphis, krate_demo_host: exit 1/);
  assert.equal(judgeB13(good({ ...redBuild, listings: { identical: false, lines: ['C:/x'] } })).failures.length, 2);
});

test('switchProblems: the option ON and both installs OFF; any other value, or none, is named', () => {
  assert.deepEqual(SWITCHES, {
    KRATE_PRESENTATION_API: 'ON', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF',
  });
  assert.deepEqual(switchProblems(cache()), []);
  for (const [name, wanted] of Object.entries(SWITCHES)) {
    for (const value of [wanted === 'ON' ? 'OFF' : 'ON', null]) {
      const problems = switchProblems(cache({ [name]: value }));
      assert.equal(problems.length, 1);
      assert.match(problems[0], new RegExp(`^${name} is ${value ?? 'not set'} `));
    }
  }
});

test('the lane builds the two targets and hashes the bundle and the host, all in the phase tree', () => {
  assert.deepEqual(TARGETS, ['Seraphis', 'krate_demo_host']);
  assert.deepEqual(BINARIES, {
    seraphis: `${BUNDLE}/Contents/x86_64-win/Seraphis.vst3`,
    krateDemoHost: `${PHASE_TREE}/bin/Release/krate_demo_host.exe`,
  });
  assert.equal(BUNDLE, 'build/krate-demo-probes/VST3/Release/Seraphis.vst3');
});

test('runPluginval: strictness 5, the bundle by its full path, behind a seeded Seraphis profile that is removed', (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-b13-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const run = (touchSeed) => {
    const calls = [];
    const result = runPluginval('planted.log', {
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
  assert.deepEqual(call.args, ['--strictness-level', '5', '--validate', path.resolve(REPO_ROOT, BUNDLE)]);
  assert.equal(call.log, 'planted.log');
  assert.equal(call.seeded, true);
  for (const name of ['APPDATA', 'LOCALAPPDATA', 'USERPROFILE']) {
    assert.ok(call.env[name].startsWith(path.resolve(root) + path.sep), `${name} ${call.env[name]}`);
  }
  assert.equal(run(true).result.seedUnchanged, false);
  assert.deepEqual(fs.readdirSync(root), []);
});

test('an argument is a usage error: exit 2, nothing started', (t) => {
  t.mock.method(console, 'error', () => {});
  assert.equal(main(['--force']), 2);
});
