// Tests for lane-b11-build.mjs and lane-u11-off.mjs (specs/krate-demo-phase11 tasks.md T044; plan §10).
// Run: node --test specs/krate-demo-phase11/evidence/lane-b11-u11.test.mjs
// Nothing here builds, renders or loads a plugin: the verdicts get plain values, the pixel compare gets small PNGs in an
// fs.mkdtemp directory (decoded with the installed FFmpeg, as the lane does).
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { encodePng } from '../../../apps/krate-demo/probes/analysis/png.mjs';
import { BINARIES as B11_BINARIES, cacheValue, caseCount, judgeB11 } from './lane-b11-build.mjs';
import { LANE_B11_BINARIES } from './lane-common.mjs';
import {
  baseChanges, compareFolders, diffPixels, judgeU11, requireBaseRecord, usageError,
} from './lane-u11-off.mjs';

const HASH_A = 'a'.repeat(64);
const HASH_B = 'b'.repeat(64);
const BASE = '1'.repeat(40);

// Exactly one failure, and it matches.
function assertFails(verdict, pattern) {
  assert.equal(verdict.passed, false);
  assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
  assert.match(verdict.failures[0], pattern);
}

function scratch(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-u11-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
}

// ---- lane B11 ---------------------------------------------------------------------------------------------------------

const goodB11 = (changed = {}) => ({
  build: { exitCode: 0 },
  warnings: { exitCode: 0 },
  missingBinaries: [],
  installs: { VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF' },
  bundleCheck: { exitCode: 1 },
  bundleCase: { exitCode: 0, cases: 1, seedUnchanged: true },
  pluginval: { exitCode: 0, seedUnchanged: true },
  listings: { identical: true, lines: ['identical'] },
  ...changed,
});

test('judgeB11: every result as required passes', () => {
  assert.deepEqual(judgeB11(goodB11()), { passed: true, failures: [] });
});

test('judgeB11: an install switch that is ON, or not in the cache, fails and is named', () => {
  for (const name of ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS']) {
    for (const value of ['ON', null]) {
      assertFails(judgeB11(goodB11({ installs: { ...goodB11().installs, [name]: value } })), new RegExp(name));
    }
  }
});

test('judgeB11: the bundle check must exit 1: 0 (no interface), 2 (no bundle) and no exit code fail', () => {
  for (const exitCode of [0, 2, null]) assertFails(judgeB11(goodB11({ bundleCheck: { exitCode } })), /bundle check/);
});

test('judgeB11: the bundle case must run exactly once and exit 0', () => {
  for (const cases of [0, 2, null]) {
    assertFails(judgeB11(goodB11({ bundleCase: { exitCode: 0, cases, seedUnchanged: true } })), /1 test case/);
  }
  assertFails(judgeB11(goodB11({ bundleCase: { exitCode: 1, cases: 1, seedUnchanged: true } })), /bundle case.*exit 1/);
});

test('judgeB11: pluginval\'s exit code is the verdict', () => {
  for (const exitCode of [1, 0xC0000005, null]) {
    assertFails(judgeB11(goodB11({ pluginval: { exitCode, seedUnchanged: true } })), new RegExp(`pluginval.*exit ${exitCode}`));
  }
});

test('judgeB11: a changed seed fails, for each run that loads the bundle', () => {
  assertFails(judgeB11(goodB11({ bundleCase: { exitCode: 0, cases: 1, seedUnchanged: false } })), /bundle case.*seed/);
  assertFails(judgeB11(goodB11({ pluginval: { exitCode: 0, seedUnchanged: false } })), /pluginval.*seed/);
});

test('judgeB11: a compiler warning, a missing binary and a changed system folder fail', () => {
  assertFails(judgeB11(goodB11({ warnings: { exitCode: 1 } })), /warning/);
  assertFails(judgeB11(goodB11({ missingBinaries: ['x/y.exe'] })), /x\/y\.exe/);
  assertFails(judgeB11(goodB11({ listings: { identical: false, lines: ['C:/x', 'C:/y'] } })), /system folders.*C:\/x/);
});

test('judgeB11: a step that did not run fails; after a red build only the build and the system folders are judged', () => {
  for (const [step, name] of [['bundleCheck', /bundle check/], ['bundleCase', /bundle case/], ['pluginval', /pluginval/],
    ['warnings', /warning/], ['listings', /system folders/]]) {
    assertFails(judgeB11(goodB11({ [step]: null })), name);
  }
  const redBuild = { build: { exitCode: 1 }, warnings: null, bundleCheck: null, bundleCase: null, pluginval: null };
  assertFails(judgeB11(goodB11(redBuild)), /build .*exit 1/);
  assert.equal(judgeB11(goodB11({ ...redBuild, listings: { identical: false, lines: ['C:/x'] } })).failures.length, 2);
});

test('lane B11 records the binaries that lane W11 requires', () => {
  assert.deepEqual(Object.keys(B11_BINARIES).sort(), [...LANE_B11_BINARIES].sort());
  for (const file of Object.values(B11_BINARIES)) assert.ok(file.startsWith('build/krate-demo-probes/'), file);
});

test('caseCount reads Catch2\'s summary', () => {
  assert.equal(caseCount('Filters: x\r\n====\r\nAll tests passed (23 assertions in 1 test case)\r\n'), 1);
  assert.equal(caseCount('All tests passed (1 assertion in 2 test cases)'), 2);
  assert.equal(caseCount('test cases: 1 | 1 failed\nassertions: 4 | 3 passed | 1 failed'), 1);
  assert.equal(caseCount('No test cases matched \'x\'\n=====\nNo tests ran\n'), 0);
  assert.equal(caseCount(''), 0);
});

test('cacheValue reads one BOOL entry of a CMake cache', () => {
  const cache = '//doc\r\nVSTWORK_INSTALL_PRESETS:BOOL=OFF\r\nOTHER_VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF\r\nA:BOOL=on\n';
  assert.equal(cacheValue(cache, 'VSTWORK_INSTALL_PRESETS'), 'OFF');
  assert.equal(cacheValue(cache, 'VSTWORK_COPY_TO_VST3_FOLDER'), null);
  assert.equal(cacheValue(cache, 'A'), 'ON');
});

// ---- lane U11 ---------------------------------------------------------------------------------------------------------

const row = (changed = {}) => ({ file: 'hero.png', inBase: true, inRender: true, diff: 0, error: null, ...changed });
const goodU11 = (changed = {}) => ({
  builds: { off: { exitCode: 0 }, on: { exitCode: 0 } },
  warnings: { off: { exitCode: 0 }, on: { exitCode: 0 } },
  missingBinaries: [],
  bundleCheck: { exitCode: 0 },
  pluginval: { exitCode: 0, seedUnchanged: true },
  renders: { off: { exitCode: 0, seedUnchanged: true }, on: { exitCode: 0, seedUnchanged: true } },
  baseChanges: [],
  comparisons: { off: [row()], on: [row()] },
  ...changed,
});

test('judgeU11: every result as required passes', () => {
  assert.deepEqual(judgeU11(goodU11()), { passed: true, failures: [] });
});

test('judgeU11: the bundle check must exit 0: 1 (the interface is there), 2 and no exit code fail', () => {
  for (const exitCode of [1, 2, null]) assertFails(judgeU11(goodU11({ bundleCheck: { exitCode } })), /bundle check/);
  assertFails(judgeU11(goodU11({ bundleCheck: null })), /bundle check/);
});

test('judgeU11: one different pixel fails, in either comparison', () => {
  for (const side of ['off', 'on']) {
    const comparisons = { ...goodU11().comparisons, [side]: [row(), row({ file: 'card.png', diff: 1 })] };
    assertFails(judgeU11(goodU11({ comparisons })), new RegExp(`${side}.*card\\.png.*1 pixel`, 'i'));
  }
});

test('judgeU11: an image missing on one side, or not comparable, fails; so does a comparison without an image', () => {
  for (const side of ['off', 'on']) {
    const judge = (rows) => judgeU11(goodU11({ comparisons: { ...goodU11().comparisons, [side]: rows } }));
    assertFails(judge([row({ inRender: false, diff: null })]), new RegExp(`${side}.*hero\\.png.*not rendered`, 'i'));
    assertFails(judge([row({ inBase: false, diff: null })]), new RegExp(`${side}.*hero\\.png.*not in the base`, 'i'));
    assertFails(judge([row({ diff: null, error: 'size 1 x 1 vs 2 x 2' })]), /hero\.png.*size 1 x 1 vs 2 x 2/);
    assertFails(judge([row({ diff: null })]), /hero\.png/);
    assertFails(judge([]), new RegExp(`${side}.*no image`, 'i'));
    assertFails(judge(null), new RegExp(`${side}.*no image`, 'i'));
  }
});

test('judgeU11: a changed base fails', () => {
  assertFails(judgeU11(goodU11({ baseChanges: ['hero.png changed'] })), /base.*hero\.png changed/);
});

test('judgeU11: pluginval and both renders must exit 0 with their seed unchanged', () => {
  assertFails(judgeU11(goodU11({ pluginval: { exitCode: 1, seedUnchanged: true } })), /pluginval.*exit 1/);
  assertFails(judgeU11(goodU11({ pluginval: { exitCode: 0, seedUnchanged: false } })), /pluginval.*seed/);
  for (const side of ['off', 'on']) {
    const judge = (run) => judgeU11(goodU11({ renders: { ...goodU11().renders, [side]: run } }));
    assertFails(judge({ exitCode: 1, seedUnchanged: true }), new RegExp(`${side}.*exit 1`, 'i'));
    assertFails(judge({ exitCode: 0, seedUnchanged: false }), new RegExp(`${side}.*seed`, 'i'));
    assertFails(judge(null), new RegExp(`${side}.*did not run`, 'i'));
  }
});

test('judgeU11: a compiler warning or a missing binary fails; a red build is the only failure reported', () => {
  assertFails(judgeU11(goodU11({ warnings: { off: { exitCode: 1 }, on: { exitCode: 0 } } })), /OFF.*warning/);
  assertFails(judgeU11(goodU11({ missingBinaries: ['x/y.exe'] })), /x\/y\.exe/);
  const notRun = { warnings: { off: null, on: null }, bundleCheck: null, pluginval: null,
    renders: { off: null, on: null }, baseChanges: null, comparisons: { off: null, on: null } };
  assertFails(judgeU11(goodU11({ ...notRun, builds: { off: { exitCode: 1 }, on: null } })), /OFF build .*exit 1/);
  assertFails(judgeU11(goodU11({ ...notRun, builds: { off: { exitCode: 0 }, on: { exitCode: 1 } } })), /ON build .*exit 1/);
});

test('baseChanges: a changed, a missing and an unrecorded image are named; equal hashes are no change', () => {
  const recorded = [{ file: 'hero.png', sha256: HASH_A }, { file: 'card.png', sha256: HASH_B }];
  assert.deepEqual(baseChanges(recorded, recorded), []);
  assert.deepEqual(baseChanges(recorded, [{ file: 'hero.png', sha256: HASH_B }, { file: 'new.png', sha256: HASH_A }]),
    ['hero.png changed', 'card.png missing', 'new.png not recorded']);
});

test('requireBaseRecord: only a passed record of this phase base with images', () => {
  const good = { passed: true, phaseBase: BASE, images: [{ file: 'hero.png', sha256: HASH_A }] };
  assert.equal(requireBaseRecord(BASE, () => good), good);
  assert.throws(() => requireBaseRecord(BASE, () => { throw new Error('ENOENT'); }), /lane S11.*ENOENT/);
  for (const bad of [{ passed: false }, { phaseBase: '2'.repeat(40) }, { images: [] }, { images: undefined }]) {
    assert.throws(() => requireBaseRecord(BASE, () => ({ ...good, ...bad })), /lane S11/);
  }
});

test('diffPixels: decoded with FFmpeg, tolerance 0, alpha included; another size throws', (t) => {
  const dir = scratch(t);
  const png = (name, rgba, w, h) => {
    const file = path.join(dir, name);
    fs.writeFileSync(file, encodePng(Uint8Array.from(rgba), w, h));
    return file;
  };
  const pixels = [10, 20, 30, 255, 40, 50, 60, 128];
  const a = png('a.png', pixels, 2, 1);
  assert.equal(diffPixels(a, png('same.png', pixels, 2, 1)), 0);
  assert.equal(diffPixels(a, png('blue.png', [10, 20, 31, 255, 40, 50, 60, 128], 2, 1)), 1);
  assert.equal(diffPixels(a, png('alpha.png', [10, 20, 30, 254, 40, 50, 60, 127], 2, 1)), 2);
  assert.throws(() => diffPixels(a, png('tall.png', pixels, 1, 2)), /size/);
  const broken = path.join(dir, 'broken.png');
  fs.writeFileSync(broken, 'not a PNG');
  assert.throws(() => diffPixels(a, broken), /broken\.png/);
});

test('compareFolders: one row per image name of either folder, compared where both have it', (t) => {
  const dir = scratch(t);
  const base = path.join(dir, 'base');
  const render = path.join(dir, 'render');
  for (const [folder, files] of [[base, ['a.png', 'b.png', 'c.png']], [render, ['b.png', 'c.png', 'd.png', 'log.txt']]]) {
    fs.mkdirSync(folder);
    for (const f of files) fs.writeFileSync(path.join(folder, f), '');
  }
  const diff = (x, y) => {
    assert.equal(x, path.join(base, path.basename(y)));
    if (y.endsWith('c.png')) throw new Error('unreadable');
    return 7;
  };
  assert.deepEqual(compareFolders(base, render, diff), [
    { file: 'a.png', inBase: true, inRender: false, diff: null, error: null },
    { file: 'b.png', inBase: true, inRender: true, diff: 7, error: null },
    { file: 'c.png', inBase: true, inRender: true, diff: null, error: 'unreadable' },
    { file: 'd.png', inBase: false, inRender: true, diff: null, error: null },
  ]);
});

// ---- the command lines (nothing is started: usage comes first) --------------------------------------------------------

test('usageError: lane U11 needs exactly --plugin-unloaded', () => {
  assert.equal(usageError(['--plugin-unloaded']), null);
  assert.match(usageError([]), /unloaded Profundum from every host/);
  assert.match(usageError(['--plugin-unloaded', '--extra']), /--extra/);
  assert.match(usageError(['--extra']), /--extra/);
});

test('the lane scripts refuse a wrong command line: usage, exit 2, nothing started', () => {
  for (const [name, args] of [['lane-b11-build.mjs', ['--unexpected']], ['lane-u11-off.mjs', []]]) {
    const run = spawnSync(process.execPath, [fileURLToPath(new URL(name, import.meta.url)), ...args], { encoding: 'utf8' });
    assert.equal(run.status, 2, name);
    assert.equal(run.stdout, '', name);
    assert.ok(run.stderr.includes('usage: ') && run.stderr.includes(name), run.stderr);
  }
});
