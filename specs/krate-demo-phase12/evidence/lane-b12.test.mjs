// Tests for lane-b12-build.mjs and lane-common.mjs (specs/krate-demo-phase12 tasks.md T025; plan §10 "B12, in order").
// Run: node --test specs/krate-demo-phase12/evidence/lane-b12.test.mjs
// Nothing here builds, lists a system folder or loads a plugin: the checks get plain values and files in an fs.mkdtemp
// directory.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { FRAMES, judgementMarkdown, ZOOMS } from '../../krate-demo-phase11/evidence/lane-w11-window.mjs';
import { BINARIES, b11Problems, judgeB12, missingCompileLines, openLanes } from './lane-b12-build.mjs';
import {
  checkInstallsOff, LANE_B12_BINARIES, phaseBase, PHASE_TREE, RECORDS_DIR, requireLaneB12ForHead, sha256File,
} from './lane-common.mjs';

const SHA_A = 'a'.repeat(64);
const SHA_B = 'b'.repeat(64);
const HEAD = '1'.repeat(40);

function scratch(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-b12-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
}

// Exactly one problem, and it matches.
function assertOne(problems, pattern) {
  assert.equal(problems.length, 1, problems.join(' | '));
  assert.match(problems[0], pattern);
}

// ---- step 1: the record of lane B11 -----------------------------------------------------------------------------------

const goodB11 = (changed = {}) => ({
  head: HEAD,
  passed: true,
  bundleCheck: { exitCode: 1 },
  pluginval: { exitCode: 0 },
  binaries: { profundum: { path: BINARIES.profundum, sha256: SHA_A } },
  ...changed,
});

test('b11Problems: a good record, the recorded bundle and an empty diff are accepted', () => {
  assert.deepEqual(b11Problems(goodB11(), SHA_A, []), []);
});

test('b11Problems: a record that has not passed is refused', () => {
  for (const passed of [false, undefined, 'true']) assertOne(b11Problems(goodB11({ passed }), SHA_A, []), /not passed/);
});

test('b11Problems: the bundle check must have exited 1; 0, 2 and a missing one are refused', () => {
  for (const exitCode of [0, 2, null]) {
    assertOne(b11Problems(goodB11({ bundleCheck: { exitCode } }), SHA_A, []), /bundle check/);
  }
  assertOne(b11Problems(goodB11({ bundleCheck: null }), SHA_A, []), /bundle check/);
});

test('b11Problems: a red or missing pluginval is refused', () => {
  for (const pluginval of [{ exitCode: 1 }, { exitCode: null }, null]) {
    assertOne(b11Problems(goodB11({ pluginval }), SHA_A, []), /pluginval/);
  }
});

test('b11Problems: another SHA-256, a missing bundle and a record without one are refused', () => {
  assertOne(b11Problems(goodB11(), SHA_B, []), new RegExp(`${SHA_A}.*${SHA_B}`));
  assertOne(b11Problems(goodB11(), null, []), /missing/);
  assertOne(b11Problems(goodB11({ binaries: {} }), SHA_A, []), /SHA-256/);
  assertOne(b11Problems(goodB11({ binaries: {} }), null, []), /SHA-256/);
});

test('b11Problems: a source that changed since lane B11 is refused and named', () => {
  assertOne(b11Problems(goodB11(), SHA_A, ['plugins/shared/src/x.h']), /plugins\/shared\/src\/x\.h/);
});

// ---- lanes W11 and U11 ------------------------------------------------------------------------------------------------

const JUDGED = judgementMarkdown([]).replaceAll('| yes / no |', '| yes |');

test('openLanes: W11 and U11 passed and every frame answered yes', () => {
  assert.deepEqual(openLanes({ passed: true }, JUDGED, { passed: true }), []);
});

test('openLanes: a missing or red record, an open answer, a no and a missing line keep a lane open', () => {
  assertOne(openLanes(null, JUDGED, { passed: true }), /W11/);
  assertOne(openLanes({ passed: false }, JUDGED, { passed: true }), /W11/);
  assertOne(openLanes({ passed: true }, JUDGED, null), /U11/);
  assertOne(openLanes({ passed: true }, JUDGED, { passed: false }), /U11/);
  const total = ZOOMS.length * FRAMES.length;
  const short = new RegExp(`W11.*${total - 1} of ${total}`);
  assertOne(openLanes({ passed: true }, JUDGED.replace('| yes |', '| yes / no |'), { passed: true }), short);
  assertOne(openLanes({ passed: true }, JUDGED.replace('| yes |', '| no |'), { passed: true }), short);
  assertOne(openLanes({ passed: true }, JUDGED.replace(/^\| `zoom-.*\n/m, ''), { passed: true }), short);
  assertOne(openLanes({ passed: true }, '', { passed: true }), /W11.*0 of/);
});

// ---- the install switches ---------------------------------------------------------------------------------------------

test('checkInstallsOff: an install switch that is ON is refused before the build', (t) => {
  const file = path.join(scratch(t), 'CMakeCache.txt');
  const cache = (copy, presets) => {
    fs.writeFileSync(file, `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=${copy}\r\nVSTWORK_INSTALL_PRESETS:BOOL=${presets}\r\n`);
  };
  cache('OFF', 'OFF');
  checkInstallsOff(file);
  cache('ON', 'OFF');
  assert.throws(() => checkInstallsOff(file), /VSTWORK_COPY_TO_VST3_FOLDER/);
  cache('OFF', 'ON');
  assert.throws(() => checkInstallsOff(file), /VSTWORK_INSTALL_PRESETS/);
});

// ---- the compile lines ------------------------------------------------------------------------------------------------

test('missingCompileLines: every changed C++ file needs its own line in the log', () => {
  const log = 'MSBuild version 17\r\n\r\n  protocol.cpp\r\n  presentation_bridge.cpp\r\n  Generating Code...\r\n'
    + '  host.vcxproj -> F:\\x\\host.lib\r\n';
  const files = ['apps/krate-demo/host/src/protocol.cpp', 'apps/krate-demo/host/src/presentation_bridge.cpp'];
  assert.deepEqual(missingCompileLines(log, files), []);
  assert.deepEqual(missingCompileLines(log.replace('  protocol.cpp\r\n', ''), files), [files[0]]);
  // Neither a longer name nor a message about the file is its compile line.
  const near = '  wire_protocol.cpp\n  F:\\x\\protocol.cpp(3,1): warning C4100: x\n  protocol_test.cpp\n';
  assert.deepEqual(missingCompileLines(near, [files[0]]), [files[0]]);
});

// ---- the verdict ------------------------------------------------------------------------------------------------------

const goodB12 = (changed = {}) => ({
  installs: { VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF' },
  listings: { identical: true, lines: ['identical'] },
  bundle: { before: SHA_A, after: SHA_A },
  build: { exitCode: 0 },
  warnings: { exitCode: 0 },
  changedSources: ['apps/krate-demo/host/src/protocol.cpp'],
  missingCompileLines: [],
  missingBinaries: [],
  timedCase: { exitCode: 0, cases: 1 },
  ...changed,
});

test('judgeB12: every result as required passes', () => {
  assert.deepEqual(judgeB12(goodB12()), { passed: true, failures: [] });
});

test('judgeB12: an install switch that is ON, or not in the cache, fails and is named', () => {
  for (const name of ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS']) {
    for (const value of ['ON', null]) {
      assertOne(judgeB12(goodB12({ installs: { ...goodB12().installs, [name]: value } })).failures, new RegExp(name));
    }
  }
});

test('judgeB12: two listings that differ fail, and so does a listing that was not made', () => {
  assertOne(judgeB12(goodB12({ listings: { identical: false, lines: ['C:/x', 'C:/y'] } })).failures, /system folders.*C:\/x/);
  assertOne(judgeB12(goodB12({ listings: null })).failures, /system folders/);
});

test('judgeB12: a changed file without its compile line fails, and so does a phase without a changed file', () => {
  assertOne(judgeB12(goodB12({ missingCompileLines: ['a/b.cpp'] })).failures, /compile line.*a\/b\.cpp/);
  assertOne(judgeB12(goodB12({ changedSources: [] })).failures, /no C\+\+ file/);
});

test('judgeB12: a changed or missing Profundum bundle fails', () => {
  assertOne(judgeB12(goodB12({ bundle: { before: SHA_A, after: SHA_B } })).failures, /Profundum/);
  assertOne(judgeB12(goodB12({ bundle: { before: SHA_A, after: null } })).failures, /Profundum/);
});

test('judgeB12: a compiler warning or a missing binary fails', () => {
  assertOne(judgeB12(goodB12({ warnings: { exitCode: 1 } })).failures, /warning/);
  assertOne(judgeB12(goodB12({ missingBinaries: ['x/y.exe'] })).failures, /x\/y\.exe/);
});

test('judgeB12: the timed case must run exactly once and exit 0', () => {
  assertOne(judgeB12(goodB12({ timedCase: { exitCode: 1, cases: 1 } })).failures, /PresentationRealtimeBound.*exit 1/);
  assertOne(judgeB12(goodB12({ timedCase: { exitCode: 0, cases: 0 } })).failures, /1 test case/);
  assertOne(judgeB12(goodB12({ timedCase: null })).failures, /PresentationRealtimeBound.*did not run/);
});

test('judgeB12: after a red build only the build, the bundle and the system folders are judged', () => {
  const red = { build: { exitCode: 1 }, warnings: null, timedCase: null, missingCompileLines: ['a/b.cpp'] };
  assertOne(judgeB12(goodB12(red)).failures, /build .*exit 1/);
  assert.equal(judgeB12(goodB12({ ...red, listings: { identical: false, lines: ['C:/x'] } })).failures.length, 2);
});

// ---- lane-common.mjs --------------------------------------------------------------------------------------------------

test('lane-common: the records and the phase base are this phase\'s own', () => {
  assert.equal(RECORDS_DIR, 'specs/krate-demo-phase12/evidence/records');
  const start = fs.readFileSync(new URL('records/start.md', import.meta.url), 'utf8');
  assert.match(phaseBase(), /^[0-9a-f]{40}$/);
  assert.ok(start.includes(`Phase base: ${phaseBase()}`));
});

test('lane B12 records the binaries that lane C12 requires', () => {
  assert.deepEqual(Object.keys(BINARIES).sort(), [...LANE_B12_BINARIES].sort());
  for (const file of Object.values(BINARIES)) assert.ok(file.startsWith(`${PHASE_TREE}/`), file);
});

test('requireLaneB12ForHead: only a passed record of HEAD whose binaries are unchanged on disk', (t) => {
  const file = path.join(scratch(t), 'binary.exe');
  fs.writeFileSync(file, 'one');
  const recorded = { path: file, sha256: sha256File(file) };
  const good = { head: HEAD, passed: true, binaries: Object.fromEntries(LANE_B12_BINARIES.map((key) => [key, recorded])) };
  assert.equal(requireLaneB12ForHead(() => good, HEAD), good);

  assert.throws(() => requireLaneB12ForHead(() => { throw new Error('ENOENT'); }, HEAD), /run lane B12 first.*ENOENT/);
  assert.throws(() => requireLaneB12ForHead(() => null, HEAD), /run lane B12 first/);
  assert.throws(() => requireLaneB12ForHead(() => good, '2'.repeat(40)), /run lane B12 first.*HEAD/);
  assert.throws(() => requireLaneB12ForHead(() => ({ ...good, passed: false }), HEAD), /did not pass/);
  const without = { ...good, binaries: { ...good.binaries, profundum: undefined } };
  assert.throws(() => requireLaneB12ForHead(() => without, HEAD), /"profundum" not recorded/);
  fs.writeFileSync(file, 'two');
  assert.throws(() => requireLaneB12ForHead(() => good, HEAD), /recorded SHA-256/);
  fs.rmSync(file);
  assert.throws(() => requireLaneB12ForHead(() => good, HEAD), /missing on disk/);
});

// ---- the command line (nothing is started: usage comes first) ---------------------------------------------------------

test('lane-b12-build.mjs refuses an argument: usage, exit 2, nothing started', () => {
  const script = fileURLToPath(new URL('lane-b12-build.mjs', import.meta.url));
  const run = spawnSync(process.execPath, [script, '--unexpected'], { encoding: 'utf8' });
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, /usage: .*lane-b12-build\.mjs/);
});
