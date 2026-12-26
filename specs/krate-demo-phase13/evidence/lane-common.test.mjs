// Tests for lane-common.mjs (specs/krate-demo-phase13 tasks.md T003).
// Run: node --test specs/krate-demo-phase13/evidence/lane-common.test.mjs
// Starts nothing and writes nothing.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import * as phase11 from '../../krate-demo-phase11/evidence/lane-common.mjs';
import * as common from './lane-common.mjs';

const { phaseBase, RECORDS_DIR, requireLaneRecord } = common;

const SHA = '0123456789abcdef0123456789abcdef01234567';
const OTHER = 'f'.repeat(40);

test('phaseBase: the SHA of the one heading line', () => {
  assert.equal(phaseBase(`# Start record\n\n## Phase base: ${SHA}\n\nText.\n`), SHA);
  assert.equal(phaseBase(`# Start record\r\n\r\n## Phase base: ${SHA}\r\n`), SHA);
});

test('phaseBase: short, long, missing or second one throws', () => {
  const refused = (text, reason) => assert.throws(() => phaseBase(text), reason);
  refused(`## Phase base: ${SHA.slice(0, 39)}\n`, /40/);
  refused(`## Phase base: ${SHA}0\n`, /40/);
  refused('## Phase base:\n', /40/);
  refused('', /no "## Phase base:" line/);
  refused(`The phase base is ${SHA}.\n`, /no "## Phase base:" line/);
  refused(`## Phase base: ${SHA}\n## Phase base: ${OTHER}\n`, /2 "## Phase base:" lines/);
  refused(`## Phase base: ${SHA}\n## Phase base: ${SHA}\n`, /2 "## Phase base:" lines/);
  refused(`## Phase base: ${SHA}\n## Phase base: ${OTHER.slice(0, 7)}\n`, /2 "## Phase base:" lines/);
});

test('phaseBase: reads this phase\'s start record by default', () => {
  const text = fs.readFileSync(path.resolve(common.REPO_ROOT, RECORDS_DIR, 'start.md'), 'utf8');
  assert.match(phaseBase(), /^[0-9a-f]{40}$/);
  assert.equal(phaseBase(), phaseBase(text));
});

test('requireLaneRecord: a passed record of this HEAD is returned', () => {
  const record = { head: SHA, passed: true, lastLine: 'LANE B13 GREEN' };
  const read = [];
  assert.equal(requireLaneRecord('B13', SHA, (file) => { read.push(file); return record; }), record);
  assert.deepEqual(read, ['specs/krate-demo-phase13/evidence/records/lane-b13/result.json']);
});

test('requireLaneRecord: anything else throws and names the lane to run first', () => {
  const refused = (readJson, reason, head = SHA) => assert.throws(() => requireLaneRecord('B13', head, readJson), (err) => {
    assert.match(err.message, /run lane B13 first/);
    assert.match(err.message, reason);
    return true;
  });
  refused(() => { throw new Error('ENOENT: no such file'); }, /ENOENT/);
  refused(() => null, /no record/);
  refused(() => ({ head: SHA, passed: false, lastLine: 'LANE B13 RED pluginval' }), /did not pass.*LANE B13 RED pluginval/);
  refused(() => ({ head: SHA }), /did not pass/);
  refused(() => ({ head: SHA, passed: 'true' }), /did not pass/);
  refused(() => ({ head: OTHER, passed: true }), new RegExp(`${OTHER}.*${SHA}`));
  refused(() => ({ passed: true }), /\(none\)/);
  refused(() => ({ passed: true }), /required is HEAD \(none\)/, null);
});

test('the shared helpers are Phase 11\'s own', () => {
  for (const name of ['busyMachine', 'requireTool', 'sha256File', 'writeJson', 'headCommit', 'listing', 'compareListings',
    'checkInstallsOff', 'PHASE_TREE', 'REPO_ROOT']) {
    assert.notEqual(common[name], undefined, name);
    assert.equal(common[name], phase11[name], name);
  }
  assert.equal(RECORDS_DIR, 'specs/krate-demo-phase13/evidence/records');
});
