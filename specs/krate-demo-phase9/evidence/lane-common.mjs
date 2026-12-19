// Shared helpers of the Krate Demo Phase 9 lane scripts (specs/krate-demo-phase9 tasks.md T019, plan §10 first
// paragraph). Exports only, no CLI. Re-exports Phase 5's helpers (specs/krate-demo-phase5/evidence/lane-common.mjs:
// busyMachine, requireTool at :13; PHASE_TREE at :16; sha256File, writeJson, headCommit at :28-45; listing,
// compareListings, checkInstallsOff at :64-90; runCaseByName at :339) and defines this phase's REPO_ROOT, RECORDS_DIR,
// phaseBase() and requireLaneB9ForHead(). phaseBase() is this phase's own (tasks.md correction 10): Phase 5's reads
// Phase 5's records/start.md (:20, :48-53). Node built-ins only otherwise. Reads no stdin, asks nothing, opens no socket.
//
// The lane B9 record requireLaneB9ForHead() reads (lane-b9-build.mjs writes it), records/lane-b9/result.json:
//   { "head": "<40 hex>", "phaseBase": "<hex>", "pass": true | false, "lastLine": "...",
//     "binaries": { "<key>": { "path": "<repo-relative path>" | null, "present": true | false, "size", "mtime",
//                              "sha256": "<64 hex>" }, ... } }
//   with the four keys of LANE_B9_BINARIES: krateDemoHost, krateDemoHostTests, fixture, profundum.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { headCommit, sha256File } from '../../krate-demo-phase5/evidence/lane-common.mjs';

export {
  busyMachine, requireTool, sha256File, writeJson, headCommit,
  listing, compareListings, checkInstallsOff, runCaseByName, PHASE_TREE,
} from '../../krate-demo-phase5/evidence/lane-common.mjs';

export const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
export const RECORDS_DIR = 'specs/krate-demo-phase9/evidence/records';

// The binaries lane B9 records (spec "Lanes" row B9; plan §10 row B9), by record key.
export const LANE_B9_BINARIES = Object.freeze(['krateDemoHost', 'krateDemoHostTests', 'fixture', 'profundum']);

const START_RECORD = `${RECORDS_DIR}/start.md`;
const LANE_B9_RESULT = `${RECORDS_DIR}/lane-b9/result.json`;

// The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent. Same regex as
// Phase 5's phaseBase (specs/krate-demo-phase5/evidence/lane-common.mjs:50).
export function phaseBase() {
  const text = fs.readFileSync(path.resolve(REPO_ROOT, START_RECORD), 'utf8');
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(text);
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}

// Lane B9's record for the current HEAD: records/lane-b9/result.json exists, says pass: true, names HEAD, and holds the
// four binaries of LANE_B9_BINARIES, each present with a SHA-256 equal to the file on disk now. Returns the parsed record
// (callers read `binaries.<key>.path`); throws naming the first mismatch otherwise ("run lane B9 first").
export function requireLaneB9ForHead() {
  const file = path.resolve(REPO_ROOT, LANE_B9_RESULT);
  if (!fs.existsSync(file)) throw new Error(`run lane B9 first (${LANE_B9_RESULT} missing)`);
  let record;
  try {
    record = JSON.parse(fs.readFileSync(file, 'utf8'));
  } catch (err) {
    throw new Error(`${LANE_B9_RESULT} is not JSON (${err.message})`);
  }
  if (typeof record !== 'object' || record === null) throw new Error(`${LANE_B9_RESULT} is not an object`);
  const head = headCommit();
  if (record.head !== head) {
    throw new Error(`run lane B9 first (${LANE_B9_RESULT} names HEAD ${record.head ?? '(none)'}, the current HEAD is ${head})`);
  }
  if (record.pass !== true) throw new Error(`lane B9 did not pass for HEAD ${head}: ${record.lastLine ?? 'no last line'}`);
  const binaries = record.binaries ?? {};
  for (const key of LANE_B9_BINARIES) {
    const b = binaries[key];
    if (!b || b.present !== true || typeof b.path !== 'string' || !/^[0-9a-f]{64}$/.test(b.sha256 ?? '')) {
      throw new Error(`${LANE_B9_RESULT}: binary "${key}" not recorded with a path and a SHA-256`);
    }
    const onDisk = path.resolve(REPO_ROOT, b.path);
    if (!fs.existsSync(onDisk)) throw new Error(`${b.path} (lane B9 "${key}") is missing on disk`);
    const sha = sha256File(onDisk);
    if (sha !== b.sha256) {
      throw new Error(`${b.path} (lane B9 "${key}"): recorded SHA-256 ${b.sha256}, the file on disk is ${sha}`);
    }
  }
  return record;
}
