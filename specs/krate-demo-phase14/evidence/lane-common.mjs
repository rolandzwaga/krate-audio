// Shared helpers of the Krate Demo Phase 14 lane scripts (specs/krate-demo-phase14 tasks.md T022, plan §10 "Shared
// rules"). Exports only, no CLI. Re-exports Phase 10's helpers (specs/krate-demo-phase10/evidence/lane-common.mjs:19-22:
// busyMachine, requireTool, sha256File, writeJson, headCommit, listing, compareListings, checkInstallsOff, PHASE_TREE)
// and defines this phase's REPO_ROOT, RECORDS_DIR, phaseBase(), requireLaneB14ForHead(), bundleOf() and
// pronunciationHash(), plus the scratch paths lanes U14 and C14 share. phaseBase() is this phase's own: Phase 10's reads
// Phase 10's records/start.md. Node built-ins and the application's own canonical JSON and hash only. Reads no stdin,
// asks nothing, opens no socket.
//
// The lane B14 record requireLaneB14ForHead() reads (lane-b14-build.mjs writes it), records/lane-b14/result.json:
//   { "head": "<40 hex>", "phaseBase": "<hex>", "pass": true | false, "lastLine": "...",
//     "binaries": { "<key>": { "path": "<repo-relative path>" | null, "present": true | false, "size", "mtime",
//                              "sha256": "<64 hex>" }, ... } }
//   with the three keys of LANE_B14_BINARIES: krateDemoHost, fixture, profundum.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { canonicalJson } from '../../../apps/krate-demo/src/project/canonical.ts';
import { sha256Hex } from '../../../apps/krate-demo/src/project/hash.ts';
import { headCommit, sha256File } from '../../krate-demo-phase10/evidence/lane-common.mjs';

export {
  busyMachine, requireTool, sha256File, writeJson, headCommit,
  listing, compareListings, checkInstallsOff, PHASE_TREE,
} from '../../krate-demo-phase10/evidence/lane-common.mjs';

export const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
export const RECORDS_DIR = 'specs/krate-demo-phase14/evidence/records';

// The lanes' scratch (plan §10 "Shared rules"): projects, media and logs; never the repository.
export const SCRATCH_DIR = 'F:/tmp/krate-demo-phase14';
// Lane U14's record (u14-record.mjs writes it, lane C14 reads it; its members are listed in u14-record.mjs).
export const U14_RECORD = `${RECORDS_DIR}/lane-u14/record.json`;
// The local file that names the user's voice folder: { "schemaVersion": 1, "folder": "<absolute path>" }. The folder is
// in no record (plan §10.2).
export const U14_FOLDER_FILE = `${SCRATCH_DIR}/u14-voice-folder.json`;

// The binaries lane B14 records (plan §10.1 "Runs"), by record key.
export const LANE_B14_BINARIES = Object.freeze(['krateDemoHost', 'fixture', 'profundum']);

const START_RECORD = `${RECORDS_DIR}/start.md`;
const LANE_B14_RESULT = `${RECORDS_DIR}/lane-b14/result.json`;

// The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent. Same regex as
// Phase 10's phaseBase (specs/krate-demo-phase10/evidence/lane-common.mjs:37).
export function phaseBase() {
  const text = fs.readFileSync(path.resolve(REPO_ROOT, START_RECORD), 'utf8');
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(text);
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}

// Lane B14's record for the current HEAD: records/lane-b14/result.json exists, says pass: true, names HEAD, and holds
// the three binaries of LANE_B14_BINARIES, each present with a SHA-256 equal to the file on disk now. Returns the parsed
// record (callers read `binaries.<key>.path`); throws naming the first mismatch otherwise ("run lane B14 first").
export function requireLaneB14ForHead() {
  const file = path.resolve(REPO_ROOT, LANE_B14_RESULT);
  if (!fs.existsSync(file)) throw new Error(`run lane B14 first (${LANE_B14_RESULT} missing)`);
  let record;
  try {
    record = JSON.parse(fs.readFileSync(file, 'utf8'));
  } catch (err) {
    throw new Error(`${LANE_B14_RESULT} is not JSON (${err.message})`);
  }
  if (typeof record !== 'object' || record === null) throw new Error(`${LANE_B14_RESULT} is not an object`);
  const head = headCommit();
  if (record.head !== head) {
    throw new Error(`run lane B14 first (${LANE_B14_RESULT} names HEAD ${record.head ?? '(none)'}, the current HEAD is ${head})`);
  }
  if (record.pass !== true) throw new Error(`lane B14 did not pass for HEAD ${head}: ${record.lastLine ?? 'no last line'}`);
  const binaries = record.binaries ?? {};
  for (const key of LANE_B14_BINARIES) {
    const b = binaries[key];
    if (!b || b.present !== true || typeof b.path !== 'string' || !/^[0-9a-f]{64}$/.test(b.sha256 ?? '')) {
      throw new Error(`${LANE_B14_RESULT}: binary "${key}" not recorded with a path and a SHA-256`);
    }
    const onDisk = path.resolve(REPO_ROOT, b.path);
    if (!fs.existsSync(onDisk)) throw new Error(`${b.path} (lane B14 "${key}") is missing on disk`);
    const sha = sha256File(onDisk);
    if (sha !== b.sha256) {
      throw new Error(`${b.path} (lane B14 "${key}"): recorded SHA-256 ${b.sha256}, the file on disk is ${sha}`);
    }
  }
  return record;
}

// The absolute bundle directory of a lane B14 binary path: up to its first component ending in `.vst3` (as
// specs/krate-demo-phase10/evidence/lane-c10.mjs bundleOf).
export function bundleOf(binaryRelPath) {
  const parts = binaryRelPath.split('/');
  const i = parts.findIndex((p) => p.toLowerCase().endsWith('.vst3'));
  if (i < 0) throw new Error(`${binaryRelPath} holds no .vst3 component`);
  return path.resolve(REPO_ROOT, parts.slice(0, i + 1).join('/'));
}

// The hash of a plugin's pronunciation list (plan §10.2): SHA-256 of canonicalJson over the list sorted by `term`, in
// ordinal order, so the order of the entries does not matter. Lanes U14 and C14 both use this one function. Throws when
// there is no list.
export function pronunciationHash(list) {
  if (!Array.isArray(list)) throw new Error('no pronunciation list');
  return sha256Hex(canonicalJson([...list].sort((a, b) => (a.term < b.term ? -1 : a.term > b.term ? 1 : 0))));
}
