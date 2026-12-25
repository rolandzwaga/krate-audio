// Shared helpers of the Krate Demo Phase 11 lane scripts (specs/krate-demo-phase11 tasks.md T003; plan §10). Exports
// only, no CLI. Re-exports Phase 10's helpers (specs/krate-demo-phase10/evidence/lane-common.mjs) and the functions of
// test-profile.mjs, and defines this phase's RECORDS_DIR, phaseBase(), requireLaneRecord() and requireLaneB11ForHead().
// Node built-ins only otherwise. Reads no stdin, asks nothing, opens no socket.
//
// Every lane of this phase writes records/lane-<id>/result.json with at least
//   { "head": "<40 hex>", "phaseBase": "<hex>", "passed": true | false, "lastLine": "..." }
// and lane B11 (lane-b11-build.mjs) also
//   "binaries": { "<key>": { "path": "<repo-relative path>", "sha256": "<64 hex>" }, ... }
//   with the keys of LANE_B11_BINARIES.
import fs from 'node:fs';
import path from 'node:path';

import { headCommit, REPO_ROOT, sha256File } from '../../krate-demo-phase10/evidence/lane-common.mjs';

export {
  busyMachine, requireTool, sha256File, writeJson, headCommit,
  listing, compareListings, checkInstallsOff, PHASE_TREE, REPO_ROOT,
} from '../../krate-demo-phase10/evidence/lane-common.mjs';
export { makeProfile, removeProfile, runWithProfile, seedUnchanged } from './test-profile.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase11/evidence/records';

// The binaries lane B11 builds (tasks.md T044) and records: the bundle's binary, krate_demo_fixture_tests.exe and
// krate_demo_host_spike.exe.
export const LANE_B11_BINARIES = Object.freeze(['profundum', 'krateDemoFixtureTests', 'krateDemoHostSpike']);

const START_RECORD = `${RECORDS_DIR}/start.md`;

const readRepoJson = (file) => JSON.parse(fs.readFileSync(path.resolve(REPO_ROOT, file), 'utf8'));

// The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent. Same regex as
// Phase 10's phaseBase.
export function phaseBase() {
  const text = fs.readFileSync(path.resolve(REPO_ROOT, START_RECORD), 'utf8');
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(text);
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}

// The record of lane `name` ("B11" -> records/lane-b11/result.json) when it passed for the commit `head`; throws the
// reason otherwise. `readJson` takes the repo-relative path and returns the parsed file. Not for the base render of lane
// S11: that one belongs to the phase base, and is read at later commits.
export function requireLaneRecord(name, head, readJson = readRepoJson) {
  const file = `${RECORDS_DIR}/lane-${name.toLowerCase()}/result.json`;
  let record;
  try {
    record = readJson(file);
  } catch (err) {
    throw new Error(`run lane ${name} first (${file}: ${err.message})`);
  }
  if (typeof record !== 'object' || record === null) throw new Error(`run lane ${name} first (${file} holds no record)`);
  if (!head || record.head !== head) {
    throw new Error(`run lane ${name} first (${file} names HEAD ${record.head ?? '(none)'}, required is HEAD ${head ?? '(none)'})`);
  }
  if (record.passed !== true) throw new Error(`lane ${name} did not pass for HEAD ${head}: ${record.lastLine ?? 'no last line'}`);
  return record;
}

// Lane B11's record for the current HEAD, with every binary of LANE_B11_BINARIES recorded and its SHA-256 equal to the
// file on disk now. Returns the record (callers read `binaries.<key>.path`); throws naming the first mismatch.
export function requireLaneB11ForHead(readJson = readRepoJson) {
  const record = requireLaneRecord('B11', headCommit(), readJson);
  for (const key of LANE_B11_BINARIES) {
    const b = record.binaries?.[key];
    if (typeof b?.path !== 'string' || !/^[0-9a-f]{64}$/.test(b.sha256 ?? '')) {
      throw new Error(`lane B11's record: binary "${key}" not recorded with a path and a SHA-256`);
    }
    const onDisk = path.resolve(REPO_ROOT, b.path);
    if (!fs.existsSync(onDisk)) throw new Error(`${b.path} (lane B11 "${key}") is missing on disk`);
    const sha = sha256File(onDisk);
    if (sha !== b.sha256) {
      throw new Error(`${b.path} (lane B11 "${key}"): recorded SHA-256 ${b.sha256}, the file on disk is ${sha}`);
    }
  }
  return record;
}
