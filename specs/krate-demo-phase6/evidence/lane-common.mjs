// Shared helpers of the Krate Demo Phase 6 lane scripts (specs/krate-demo-phase6 tasks.md T018, plan §10 "lane-common").
// Exports only, no CLI. Re-exports Phase 5's helpers (specs/krate-demo-phase5/evidence/lane-common.mjs: busyMachine,
// requireTool, REPO_ROOT, PHASE_TREE at :13-16; sha256File, writeJson, headCommit at :28-40; listing, compareListings,
// checkInstallsOff at :64-79) and defines this phase's own RECORDS_DIR and phaseBase(): Phase 5's read Phase 5's records
// (:17, :48-53). Node built-ins only otherwise. Reads no stdin, asks nothing, opens no socket.
import fs from 'node:fs';
import path from 'node:path';

import { REPO_ROOT } from '../../krate-demo-phase5/evidence/lane-common.mjs';

export {
  busyMachine, requireTool, REPO_ROOT, PHASE_TREE,
  sha256File, writeJson, headCommit,
  listing, compareListings, checkInstallsOff,
} from '../../krate-demo-phase5/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase6/evidence/records';

const START_RECORD = `${RECORDS_DIR}/start.md`;

// The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent. Same regex as
// Phase 5's phaseBase (specs/krate-demo-phase5/evidence/lane-common.mjs:50).
export function phaseBase() {
  const text = fs.readFileSync(path.resolve(REPO_ROOT, START_RECORD), 'utf8');
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(text);
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}
