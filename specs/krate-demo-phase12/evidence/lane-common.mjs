// Shared helpers of the Krate Demo Phase 12 lane scripts (specs/krate-demo-phase12 tasks.md T025; plan §10). Exports
// only, no CLI. Re-exports Phase 11's helpers (specs/krate-demo-phase11/evidence/lane-common.mjs) except the two that read
// Phase 11's own records, and defines this phase's RECORDS_DIR, phaseBase() and requireLaneB12ForHead(). Node built-ins
// only otherwise. Reads no stdin, asks nothing, opens no socket.
//
// Lane B12 (lane-b12-build.mjs) writes records/lane-b12/result.json with at least
//   { "head": "<40 hex>", "phaseBase": "<hex>", "passed": true | false, "lastLine": "...",
//     "binaries": { "<key>": { "path": "<repo-relative path>", "sha256": "<64 hex>" }, ... } }
//   with the keys of LANE_B12_BINARIES.
import fs from 'node:fs';
import path from 'node:path';

import { headCommit, REPO_ROOT, sha256File } from '../../krate-demo-phase11/evidence/lane-common.mjs';

export {
  busyMachine, requireTool, sha256File, writeJson, headCommit,
  listing, compareListings, checkInstallsOff, PHASE_TREE, REPO_ROOT,
  makeProfile, removeProfile, runWithProfile, seedUnchanged,
} from '../../krate-demo-phase11/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase12/evidence/records';

// The binaries of lane B12's record: the four it builds and the ON bundle of Profundum, which it only reads.
export const LANE_B12_BINARIES = Object.freeze([
  'krateDemoHost', 'krateDemoHostTests', 'fixture', 'krateDemoFixtureTests', 'profundum',
]);

const START_RECORD = `${RECORDS_DIR}/start.md`;
const LANE_B12_RESULT = `${RECORDS_DIR}/lane-b12/result.json`;

const readRepoJson = (file) => JSON.parse(fs.readFileSync(path.resolve(REPO_ROOT, file), 'utf8'));

// The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent. Same regex as
// Phase 11's phaseBase.
export function phaseBase() {
  const text = fs.readFileSync(path.resolve(REPO_ROOT, START_RECORD), 'utf8');
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(text);
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}

// Lane B12's record when it passed for the commit `head`, with every binary of LANE_B12_BINARIES recorded and its SHA-256
// equal to the file on disk now. Returns the record (callers read `binaries.<key>.path`); throws naming the first
// mismatch. `readJson` takes the repo-relative path and returns the parsed file.
export function requireLaneB12ForHead(readJson = readRepoJson, head = headCommit()) {
  let record;
  try {
    record = readJson(LANE_B12_RESULT);
  } catch (err) {
    throw new Error(`run lane B12 first (${LANE_B12_RESULT}: ${err.message})`);
  }
  if (record?.head !== head) {
    throw new Error(`run lane B12 first (${LANE_B12_RESULT} names HEAD ${record?.head ?? '(none)'}, required is HEAD ${head})`);
  }
  if (record.passed !== true) throw new Error(`lane B12 did not pass for HEAD ${head}: ${record.lastLine ?? 'no last line'}`);
  for (const key of LANE_B12_BINARIES) {
    const b = record.binaries?.[key];
    if (typeof b?.path !== 'string' || !/^[0-9a-f]{64}$/.test(b.sha256 ?? '')) {
      throw new Error(`lane B12's record: binary "${key}" not recorded with a path and a SHA-256`);
    }
    if (!fs.existsSync(path.resolve(REPO_ROOT, b.path))) throw new Error(`${b.path} (lane B12 "${key}") is missing on disk`);
    const sha = sha256File(b.path);
    if (sha !== b.sha256) {
      throw new Error(`${b.path} (lane B12 "${key}"): recorded SHA-256 ${b.sha256}, the file on disk is ${sha}`);
    }
  }
  return record;
}
