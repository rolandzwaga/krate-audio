// Shared helpers of the Krate Demo Phase 10 lane scripts (specs/krate-demo-phase10 tasks.md T024, plan §10 "Shared
// rules"). Exports only, no CLI. Re-exports Phase 9's helpers (specs/krate-demo-phase9/evidence/lane-common.mjs:19-22:
// busyMachine, requireTool, sha256File, writeJson, headCommit, listing, compareListings, checkInstallsOff, PHASE_TREE)
// and defines this phase's REPO_ROOT, RECORDS_DIR, phaseBase() and requireLaneB10ForHead(). phaseBase() is this phase's
// own: Phase 9's reads Phase 9's records/start.md (specs/krate-demo-phase9/evidence/lane-common.mjs:30, :35-40). Node
// built-ins only otherwise. Reads no stdin, asks nothing, opens no socket.
//
// The lane B10 record requireLaneB10ForHead() reads (lane-b10-build.mjs writes it), records/lane-b10/result.json:
//   { "head": "<40 hex>", "phaseBase": "<hex>", "pass": true | false, "lastLine": "...",
//     "binaries": { "<key>": { "path": "<repo-relative path>" | null, "present": true | false, "size", "mtime",
//                              "sha256": "<64 hex>" }, ... } }
//   with the four keys of LANE_B10_BINARIES: krateDemoHost, krateDemoHostTests, fixture, profundum.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { headCommit, sha256File } from '../../krate-demo-phase9/evidence/lane-common.mjs';

export {
  busyMachine, requireTool, sha256File, writeJson, headCommit,
  listing, compareListings, checkInstallsOff, PHASE_TREE,
} from '../../krate-demo-phase9/evidence/lane-common.mjs';

export const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
export const RECORDS_DIR = 'specs/krate-demo-phase10/evidence/records';

// The binaries lane B10 records (plan §10.1 "What it runs"), by record key.
export const LANE_B10_BINARIES = Object.freeze(['krateDemoHost', 'krateDemoHostTests', 'fixture', 'profundum']);

const START_RECORD = `${RECORDS_DIR}/start.md`;
const LANE_B10_RESULT = `${RECORDS_DIR}/lane-b10/result.json`;

// The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent. Same regex as
// Phase 9's phaseBase (specs/krate-demo-phase9/evidence/lane-common.mjs:37).
export function phaseBase() {
  const text = fs.readFileSync(path.resolve(REPO_ROOT, START_RECORD), 'utf8');
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(text);
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}

// Lane B10's record for the current HEAD: records/lane-b10/result.json exists, says pass: true, names HEAD, and holds
// the four binaries of LANE_B10_BINARIES, each present with a SHA-256 equal to the file on disk now. Returns the parsed
// record (callers read `binaries.<key>.path`); throws naming the first mismatch otherwise ("run lane B10 first").
export function requireLaneB10ForHead() {
  const file = path.resolve(REPO_ROOT, LANE_B10_RESULT);
  if (!fs.existsSync(file)) throw new Error(`run lane B10 first (${LANE_B10_RESULT} missing)`);
  let record;
  try {
    record = JSON.parse(fs.readFileSync(file, 'utf8'));
  } catch (err) {
    throw new Error(`${LANE_B10_RESULT} is not JSON (${err.message})`);
  }
  if (typeof record !== 'object' || record === null) throw new Error(`${LANE_B10_RESULT} is not an object`);
  const head = headCommit();
  if (record.head !== head) {
    throw new Error(`run lane B10 first (${LANE_B10_RESULT} names HEAD ${record.head ?? '(none)'}, the current HEAD is ${head})`);
  }
  if (record.pass !== true) throw new Error(`lane B10 did not pass for HEAD ${head}: ${record.lastLine ?? 'no last line'}`);
  const binaries = record.binaries ?? {};
  for (const key of LANE_B10_BINARIES) {
    const b = binaries[key];
    if (!b || b.present !== true || typeof b.path !== 'string' || !/^[0-9a-f]{64}$/.test(b.sha256 ?? '')) {
      throw new Error(`${LANE_B10_RESULT}: binary "${key}" not recorded with a path and a SHA-256`);
    }
    const onDisk = path.resolve(REPO_ROOT, b.path);
    if (!fs.existsSync(onDisk)) throw new Error(`${b.path} (lane B10 "${key}") is missing on disk`);
    const sha = sha256File(onDisk);
    if (sha !== b.sha256) {
      throw new Error(`${b.path} (lane B10 "${key}"): recorded SHA-256 ${b.sha256}, the file on disk is ${sha}`);
    }
  }
  return record;
}
