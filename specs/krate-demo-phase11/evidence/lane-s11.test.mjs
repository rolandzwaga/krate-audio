// Tests for lane-common.mjs and lane-s11-base-shots.mjs (specs/krate-demo-phase11 tasks.md T003; plan §10).
// Run: node --test specs/krate-demo-phase11/evidence/lane-s11.test.mjs
// Nothing here builds, renders or loads a plugin: records come from a fake reader, files from an fs.mkdtemp directory.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import {
  headCommit, LANE_B11_BINARIES, phaseBase, RECORDS_DIR, requireLaneB11ForHead, requireLaneRecord, sha256File,
} from './lane-common.mjs';
import { judgeBase } from './lane-s11-base-shots.mjs';

const HASH_A = 'a'.repeat(64);
const HASH_B = 'b'.repeat(64);
const HEAD = '1'.repeat(40);
const OTHER_HEAD = '2'.repeat(40);

test('judgeBase: no image fails', () => {
  const verdict = judgeBase([]);
  assert.equal(verdict.passed, false);
  assert.deepEqual(verdict.failures, ['no image rendered']);
});

test('judgeBase: an image without a SHA-256 fails and is named', () => {
  for (const sha256 of [undefined, null, '', 'abc']) {
    const verdict = judgeBase([
      { file: 'hero.png', sha256: HASH_A, committedSha256: HASH_A },
      { file: 'card.png', sha256, committedSha256: HASH_A },
    ]);
    assert.equal(verdict.passed, false);
    assert.equal(verdict.failures.length, 1);
    assert.match(verdict.failures[0], /card\.png/);
  }
});

test('judgeBase: a hash per image passes, and equality with the committed image is only reported', () => {
  const verdict = judgeBase([
    { file: 'hero.png', sha256: HASH_A, committedSha256: HASH_A },
    { file: 'card.png', sha256: HASH_A, committedSha256: HASH_B },
    { file: 'new.png', sha256: HASH_B, committedSha256: null },
  ]);
  assert.equal(verdict.passed, true);
  assert.deepEqual(verdict.failures, []);
  assert.deepEqual(verdict.images, [
    { file: 'hero.png', sha256: HASH_A, equalsCommitted: true },
    { file: 'card.png', sha256: HASH_A, equalsCommitted: false },
    { file: 'new.png', sha256: HASH_B, equalsCommitted: false },
  ]);
});

test('requireLaneRecord: returns a passed record for the HEAD, read from the records folder of this phase', () => {
  const record = { head: HEAD, passed: true };
  let asked;
  const got = requireLaneRecord('B11', HEAD, (file) => { asked = file; return record; });
  assert.equal(got, record);
  assert.equal(RECORDS_DIR, 'specs/krate-demo-phase11/evidence/records');
  assert.equal(asked, `${RECORDS_DIR}/lane-b11/result.json`);
});

test('requireLaneRecord: refuses a missing record', () => {
  const missing = () => { throw new Error('ENOENT: no such file'); };
  assert.throws(() => requireLaneRecord('B11', HEAD, missing), /run lane B11 first .*ENOENT/);
  assert.throws(() => requireLaneRecord('B11', HEAD, () => null), /run lane B11 first/);
  // The default reader, on a lane that does not exist.
  assert.throws(() => requireLaneRecord('NO-SUCH-LANE', HEAD), /run lane NO-SUCH-LANE first/);
});

test('requireLaneRecord: refuses a record that did not pass', () => {
  for (const passed of [false, undefined, 'true']) {
    assert.throws(() => requireLaneRecord('B11', HEAD, () => ({ head: HEAD, passed })), /lane B11 did not pass/);
  }
});

test('requireLaneRecord: refuses a record for another HEAD, and a record or a caller without one', () => {
  assert.throws(() => requireLaneRecord('B11', HEAD, () => ({ head: OTHER_HEAD, passed: true })),
    new RegExp(`${OTHER_HEAD}.*${HEAD}`));
  assert.throws(() => requireLaneRecord('B11', HEAD, () => ({ passed: true })), /HEAD/);
  assert.throws(() => requireLaneRecord('B11', undefined, () => ({ passed: true })), /HEAD/);
});

test('requireLaneB11ForHead: every binary recorded, on disk and unchanged', (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-s11-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const binaries = {};
  for (const key of LANE_B11_BINARIES) {
    const file = path.join(dir, `${key}.bin`);
    fs.writeFileSync(file, key);
    binaries[key] = { path: file, sha256: sha256File(file) };
  }
  const read = (changed = {}) => () => ({ head: headCommit(), passed: true, binaries: { ...binaries, ...changed } });

  assert.deepEqual(requireLaneB11ForHead(read()).binaries, binaries);
  const [key] = LANE_B11_BINARIES;
  const { path: file } = binaries[key];
  assert.throws(() => requireLaneB11ForHead(read({ [key]: undefined })), new RegExp(`"${key}" not recorded`));
  assert.throws(() => requireLaneB11ForHead(read({ [key]: { path: file } })), new RegExp(`"${key}" not recorded`));
  assert.throws(() => requireLaneB11ForHead(read({ [key]: { path: file, sha256: HASH_A } })), /the file on disk is/);
  fs.rmSync(file);
  assert.throws(() => requireLaneB11ForHead(read()), /missing on disk/);
});

test('phaseBase reads the start record of this phase', () => {
  const start = fs.readFileSync(new URL('./records/start.md', import.meta.url), 'utf8');
  assert.match(phaseBase(), /^[0-9a-f]{40}$/);
  assert.ok(start.includes(`## Phase base: ${phaseBase()}`));
});

test('the lane script refuses an argument: usage, exit 2, nothing started', () => {
  const script = fileURLToPath(new URL('./lane-s11-base-shots.mjs', import.meta.url));
  const run = spawnSync(process.execPath, [script, '--unexpected'], { encoding: 'utf8' });
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, /usage: .*lane-s11-base-shots\.mjs/);
});
