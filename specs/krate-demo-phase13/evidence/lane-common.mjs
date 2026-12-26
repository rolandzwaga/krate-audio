// Shared helpers of the Krate Demo Phase 13 lane scripts (specs/krate-demo-phase13 tasks.md T003; plan §10). Exports
// only, no CLI. Re-exports Phase 11's helpers (specs/krate-demo-phase11/evidence/lane-common.mjs) except those that read
// Phase 11's own records or start with Profundum's profile, and defines this phase's RECORDS_DIR, phaseBase() and
// requireLaneRecord(). Node built-ins only otherwise. Reads no stdin, asks nothing, opens no socket.
//
// Every lane of this phase writes records/lane-<id>/result.json with at least
//   { "head": "<40 hex>", "phaseBase": "<40 hex>", "passed": true | false, "lastLine": "..." }
import fs from 'node:fs';
import path from 'node:path';

import { REPO_ROOT } from '../../krate-demo-phase11/evidence/lane-common.mjs';

export {
  busyMachine, requireTool, sha256File, writeJson, headCommit,
  listing, compareListings, checkInstallsOff, PHASE_TREE, REPO_ROOT,
} from '../../krate-demo-phase11/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase13/evidence/records';

const readRepoText = (file) => fs.readFileSync(path.resolve(REPO_ROOT, file), 'utf8');
const readRepoJson = (file) => JSON.parse(readRepoText(file));

// The phase base T001 wrote into records/start.md, the default `text`: the SHA of its one `## Phase base: <40-hex>`
// line. Throws when that line is missing, there twice, or holds anything but a full SHA.
export function phaseBase(text = readRepoText(`${RECORDS_DIR}/start.md`)) {
  const lines = text.split(/\r?\n/).filter((line) => line.startsWith('## Phase base:'));
  if (lines.length === 0) throw new Error('start record: no "## Phase base:" line');
  if (lines.length > 1) throw new Error(`start record: ${lines.length} "## Phase base:" lines, exactly one is allowed`);
  const m = /^## Phase base: ([0-9a-f]{40})\s*$/.exec(lines[0]);
  if (!m) throw new Error(`start record: "${lines[0]}" does not hold a SHA of 40 hex digits`);
  return m[1];
}

// The record of lane `name` ("B13" -> records/lane-b13/result.json) when it passed for the commit `head`; otherwise
// throws the reason, naming the lane to run first. `readJson` takes the repo-relative path and returns the parsed file.
export function requireLaneRecord(name, head, readJson = readRepoJson) {
  const file = `${RECORDS_DIR}/lane-${name.toLowerCase()}/result.json`;
  const refusal = (reason) => new Error(`run lane ${name} first (${file}: ${reason})`);
  let record;
  try {
    record = readJson(file);
  } catch (err) {
    throw refusal(err.message);
  }
  if (typeof record !== 'object' || record === null) throw refusal('no record');
  if (!head || record.head !== head) {
    throw refusal(`names HEAD ${record.head ?? '(none)'}, required is HEAD ${head ?? '(none)'}`);
  }
  if (record.passed !== true) throw refusal(`did not pass for HEAD ${head}: ${record.lastLine ?? 'no last line'}`);
  return record;
}
