// Shared helpers of the Krate Demo Phase 22 lane scripts (specs/krate-demo-phase22 tasks.md T040, plan 10). Exports only,
// no CLI. Passes on, by name, what holds no folder of a phase of Phase 16's helpers, and adds this phase's folders, its
// base, the child runners with this phase's TEMP and TMP, the one run configuration of the lanes and the making of a
// lane's project. Reads no stdin, asks nothing, opens no socket.
//
// A path is relative to the repository or absolute, as in Phase 16's helpers.
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, loadApp, runApp as runApp16, runChild as runChild16, seedProblem,
} from '../../krate-demo-phase16/evidence/lane-common.mjs';
import { phaseBase18 } from '../../krate-demo-phase18/evidence/lane-common.mjs';

export {
  abs, APP_DIR, bundleOf, busyMachine, checkInstallsOff, checkList, compareListings, errText, headCommit, hostProcesses, listing,
  loadApp, MAIN_TS, PHASE_TREE, readVersioned, redactor, requireTool, seedProblem, sha256File, TRIALS_DIR, writeJson,
} from '../../krate-demo-phase16/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase22/evidence/records';
// Projects, media and full logs; never the repository.
export const SCRATCH_DIR = 'F:/tmp/krate-demo-phase22';

const START_RECORD = `${RECORDS_DIR}/start.md`; // written by T001
const CONFIGURATION_FILE = 'run-configuration.json';
// The folder of the run configuration of lanes B22, T22 and L22 (plan 10, "The run configuration").
const CONFIGURATION_FOLDER = 'specs/krate-demo-phase16/evidence/projects/profundum';

// ---- paths ------------------------------------------------------------------------------------------------------------

/** The record folder of a lane: laneRecords('b22'). */
export const laneRecords = (lane, root = RECORDS_DIR) => `${root}/lane-${lane}`;

export const laneScratch = (lane) => `${SCRATCH_DIR}/lane-${lane}`;

/** The commit of the one line `## Phase base: <40 hex>` of records/start.md; throws for none, for two and for a short one. */
export const phaseBase = (file = START_RECORD) => phaseBase18(file);

// ---- children ---------------------------------------------------------------------------------------------------------

// Phase 16's runners put TEMP and TMP into Phase 16's folder unless `env` names others, so `env` always names this phase's.
function withOwnTemp(options) {
  const temp = path.resolve(SCRATCH_DIR, 'tmp');
  fs.mkdirSync(temp, { recursive: true });
  const env = Object.entries(options.env ?? {}).filter(([name]) => !/^te?mp$/i.test(name));
  return { ...options, env: { ...Object.fromEntries(env), TEMP: temp, TMP: temp } };
}

/** Phase 16's runChild (options `cwd`, `env`, `log`, `guardMs`, `clean`); TEMP and TMP are this phase's, whatever `env` says. */
export const runChild = (label, exe, args, options = {}) => runChild16(label, exe, args, withOwnTemp(options));

/** The application's command line: Phase 16's runApp; TEMP and TMP are this phase's, whatever `env` says. */
export const runApp = (label, args, options = {}) => runApp16(label, args, withOwnTemp(options));

// ---- a lane's project -------------------------------------------------------------------------------------------------

/**
 * The bytes of the run configuration in `folder`: the lanes' committed one, or that of a project, to check it again before
 * a run. Starts nothing. When the application refuses the file, or the editor would look for an update on the network, it
 * throws an error with `exitCode` 2, the exit code of the lane that asked.
 */
export async function laneConfiguration(folder = CONFIGURATION_FOLDER) {
  const { readRunConfiguration } = await loadApp({ 'src/engine/run-configuration.ts': ['readRunConfiguration'] });
  const file = `${folder}/${CONFIGURATION_FILE}`;
  const refuse = (message) => { throw Object.assign(new Error(message), { exitCode: 2 }); };
  const read = await readRunConfiguration(abs(folder));
  if (!read.ok) refuse(`the run configuration ${file} is ${read.reason}: ${[read.pointer, read.message].filter(Boolean).join(' ')}`);
  const problem = seedProblem(read.configuration);
  if (problem !== null) refuse(`${problem}, so the editor would look for an update on the network (${file})`);
  return fs.readFileSync(read.path);
}

/**
 * Makes a lane's project: `init`, the bytes of laneConfiguration() as run-configuration.json, then `metadata`, so that the
 * first host start already has the seed. Throws with the command's own words when one fails. `run` is runApp or a function
 * around it that adds a log.
 */
export async function makeLaneProject(project, { module, host, sidecar, configuration }, run = runApp) {
  const step = async (...args) => {
    const end = await run(`krate-demo ${args[0]}`, args);
    if (end.exitCode === 0) return;
    const how = end.timedOut ? 'ran into its time limit' : `ended with exit code ${end.exitCode}`;
    throw new Error(`${end.label} ${how}: ${end.stderr.trim()}`);
  };
  const folder = abs(project);
  await step('init', folder, '--module', abs(module));
  fs.writeFileSync(path.join(folder, CONFIGURATION_FILE), configuration);
  await step('metadata', folder, '--host', abs(host), '--sidecar', abs(sidecar));
}
