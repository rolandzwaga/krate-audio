// Shared helpers of the Krate Demo Phase 25 lane scripts (specs/krate-demo-phase25 tasks.md T021; plan §10). Exports only,
// no CLI. Re-exports what lane B25 needs of Phase 12's and Phase 16's helpers and defines what reads this phase's own
// records. Reads no stdin, asks nothing, opens no socket.
import fs from 'node:fs';

import { abs } from '../../krate-demo-phase16/evidence/lane-common.mjs';

export {
  busyMachine, checkInstallsOff, compareListings, headCommit, listing, PHASE_TREE, requireTool, sha256File, writeJson,
} from '../../krate-demo-phase12/evidence/lane-common.mjs';
export { abs, checkList, errText } from '../../krate-demo-phase16/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase25/evidence/records';

const START_RECORD = `${RECORDS_DIR}/start.md`; // written by T001

function fromStartRecord(pattern, what) {
  const m = pattern.exec(fs.readFileSync(abs(START_RECORD), 'utf8'));
  if (!m) throw new Error(`${START_RECORD}: no ${what}`);
  return m[1];
}

/** The commit the phase started from (`## Phase base: <hash>`); throws when absent. */
export const phaseBase = () => fromStartRecord(/Phase base:\s*`?([0-9a-f]{7,40})`?/, '"Phase base:" line');

/** The SHA-256 of the Profundum bundle's binary that the phase works with (plan §11, R9); throws when absent. */
export const referenceBundleSha = () => fromStartRecord(/^\| `Profundum\.vst3\/[^|]*\| `([0-9a-f]{64})` \|/m,
  'SHA-256 of the Profundum bundle');
