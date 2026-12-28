// lane-p27-bundles.mjs -- lane P27: the nine published bundles and pluginval (specs/krate-demo-phase27 tasks.md T089; plan
// 10 "P27"; SC-010). Run by the main loop after all plugins are committed and lane A27 has passed, nothing else running;
// never by an agent. The tree it builds in has both install switches OFF, so it installs nothing and no plugin need be
// unloaded. Reads no stdin, asks nothing, downloads nothing.
//
// CLI: node specs/krate-demo-phase27/evidence/lane-p27-bundles.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched: busyMachine() null; CMake answers; pluginval present; no uncommitted
//     source; lane A27 passed for HEAD; the ON tree's _deps readable; OFF_TREE does not exist;
//   1. the listing of the system folders (names, sizes and times only);
//   2. OFF_TREE configured with the three switches OFF; they are read back before anything is built. One that is not OFF
//      is a refusal, and the tree just configured is deleted;
//   3. one capped build of the nine bundles; tools/check-build-warnings.js on its log;
//   4. per bundle: it really lies below OFF_TREE (one that does not is never loaded), and its SHA-256; then
//      tools/check-presentation-absent.js on each; then pluginval at strictness 5 on each by full path, behind this
//      phase's test profile. The exit code is the verdict;
//   5. the switches read again; the listing again, equal to the first.
// A failed configure or build skips the rest of 3 and 4. OFF_TREE stays, also after a red run: lanes W27 and S27 use it, S27
// deletes it. To run this lane again, delete that folder first.
// Record: records/lane-p27/result.json (HEAD, phase base, every step, passed) and the logs. The listings hold real paths of
// this machine: they are in scratch and deleted at the end; the record has their hashes and the verdict, the screen the
// entries that differ.
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage or a refusal (nothing built, no result.json).
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, bundleCheck, busyMachine, cappedBuild, checkSwitches, CMAKE, compareListings, exitFailures, headCommit, listing,
  OFF_TREE, offConfigureArgs, PHASE_TREE, phaseBase, PLUGINS, PLUGINVAL, readCache, RECORDS_DIR, removeTree,
  requireCommittedSources, requireLaneRecord, requireTool, runLogged, SCRATCH_DIR, sha256File, warningCheck, writeJson,
} from './lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = 'specs/krate-demo-phase27/evidence/lane-p27-bundles.mjs';

export const TARGETS = PLUGINS.map((p) => p.bundle);
/** { folder: full path of the bundle }, by explicit path in the lane's tree, never a system folder. */
export const BUNDLES = Object.fromEntries(PLUGINS.map((p) => [p.folder, `${OFF_TREE}/VST3/Release/${p.bundle}.vst3`]));
const binaryOf = (bundle) => `${bundle}/Contents/x86_64-win/${path.basename(bundle)}`;

// ---- pure rules -------------------------------------------------------------------------------------------------------

const isBelow = (root, file) => {
  const rel = path.relative(root, file);
  return rel !== '' && rel.split(path.sep)[0] !== '..' && !path.isAbsolute(rel);
};

/** Why `bundle` must not be loaded, or null: its path and the real place of its binary must lie below OFF_TREE. */
export function bundleProblem(bundle, realPath = fs.realpathSync.native) {
  const outside = `${bundle} is not below ${OFF_TREE}`;
  if (!isBelow(abs(OFF_TREE), abs(bundle))) return outside;
  let real;
  try {
    real = realPath(binaryOf(bundle));
  } catch {
    return `${binaryOf(bundle)} missing after the build`;
  }
  return isBelow(realPath(OFF_TREE), real) ? null : outside;
}

function bundleFailures(folder, result) {
  if (!result) return [`${folder}: did not run`];
  if (result.problem) return [`${folder}: ${result.problem}`];
  const failures = [
    ...exitFailures(`${folder}, bundle check`, result.bundleCheck), ...exitFailures(`${folder}, pluginval`, result.pluginval),
  ];
  if (result.pluginval && result.pluginval.seedUnchanged !== true) {
    failures.push(`${folder}, pluginval: a seeded update_state.json changed (an update check ran)`);
  }
  return failures;
}

// The failures of the lane's record; a step that did not run is missing in it.
function failuresOf(r) {
  const failures = r.stopped ? [r.stopped] : [
    ...exitFailures('compiler warning check', r.warnings),
    ...PLUGINS.flatMap(({ folder }) => bundleFailures(folder, r.bundles[folder])),
  ];
  if (r.switchProblem) failures.push(r.switchProblem);
  if (r.listings.verdict !== 'identical') failures.push(`the listings of the system folders: ${r.listings.verdict}`);
  return failures;
}

// ---- the steps --------------------------------------------------------------------------------------------------------

/** pluginval on one bundle behind a profile of its own. `run` and `root`, the folder of the profile, are for the tests. */
export function runPluginval(bundle, log, { run = runLogged, root } = {}) {
  const profile = makeProfile({ root });
  try {
    const result = run(abs(PLUGINVAL), ['--strictness-level', '5', '--validate', abs(bundle)], log, { env: profile.env });
    return { ...result, seedUnchanged: seedUnchanged(profile) };
  } finally {
    removeProfile(profile);
  }
}

// The real steps; a test replaces those that start, read or delete something.
const STEPS = {
  out: `${RECORDS_DIR}/lane-p27`,
  scratch: `${SCRATCH_DIR}/lane-p27-listings`,
  say: console.log,
  busyMachine,
  requireTools: () => {
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    if (!fs.existsSync(abs(PLUGINVAL))) throw new Error(`${PLUGINVAL} missing`);
  },
  headCommit,
  phaseBase,
  requireCommittedSources,
  requireLaneRecord,
  offTreeExists: () => fs.existsSync(OFF_TREE),
  depsFolders: () => fs.readdirSync(abs(`${PHASE_TREE}/_deps`)),
  listing,
  configure: (depsFolders, log) => runLogged(CMAKE, offConfigureArgs(depsFolders), log),
  readCache,
  build: cappedBuild,
  warningCheck,
  bundles: BUNDLES,
  realPath: fs.realpathSync.native,
  sha256File,
  bundleCheck,
  runPluginval,
  removeTree,
};

// Steps 3 and 4; fills the record and throws the reason when the run cannot go on.
function buildAndCheck(steps, record) {
  const { out } = steps;
  record.build = steps.build(OFF_TREE, TARGETS, `${out}/build.log`);
  if (record.build.exitCode !== 0) {
    throw new Error(`build of the nine bundles in ${OFF_TREE}: exit ${record.build.exitCode} (see ${out}/build.log)`);
  }
  record.warnings = steps.warningCheck(`${out}/build.log`, `${out}/warnings.log`);

  for (const [folder, bundle] of Object.entries(steps.bundles)) {
    const problem = bundleProblem(bundle, steps.realPath);
    record.bundles[folder] = { bundle, problem, sha256: problem ? null : steps.sha256File(binaryOf(bundle)) };
  }
  const good = Object.entries(record.bundles).filter(([, result]) => !result.problem);
  for (const [folder, result] of good) result.bundleCheck = steps.bundleCheck(result.bundle, `${out}/bundle-check-${folder}.log`);
  for (const [folder, result] of good) result.pluginval = steps.runPluginval(result.bundle, `${out}/pluginval-${folder}.log`);
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

/** The command line; returns the exit code. `seams` replaces entries of STEPS and is for the tests. */
export function main(argv, seams = {}) {
  const steps = { ...STEPS, ...seams };
  const { out, scratch, say } = steps;
  if (argv.length !== 0) {
    console.error(`lane-p27: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }
  const refuse = (reason) => {
    say(`lane-p27: refused: ${reason}`);
    return 2;
  };

  // ---- preconditions: nothing is launched before these hold ---------------------------------------------------------
  let head;
  let base;
  let depsFolders;
  try {
    const busy = steps.busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    steps.requireTools();
    head = steps.headCommit();
    base = steps.phaseBase();
    steps.requireCommittedSources();
    steps.requireLaneRecord('A27', head);
    depsFolders = steps.depsFolders();
    if (steps.offTreeExists()) {
      throw new Error(`${OFF_TREE} already exists (an earlier run of this lane left it): to run the lane again, delete that folder first`);
    }
  } catch (err) {
    return refuse(err.message);
  }

  try {
    // ---- 1. the system folders before -------------------------------------------------------------------------------
    const [beforeFile, afterFile] = [`${scratch}/before.json`, `${scratch}/after.json`];
    const before = steps.listing(beforeFile);
    if (before.error) return refuse(`the system folders cannot be listed: ${before.error}`);

    fs.rmSync(abs(out), { recursive: true, force: true });
    fs.mkdirSync(abs(out), { recursive: true });
    const record = {
      script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base, stopped: null, configure: null,
      switches: null, build: null, warnings: null, bundles: {}, switchProblem: null, listings: null,
    };

    // ---- 2. the tree, and its switches before anything is built -----------------------------------------------------
    record.configure = steps.configure(depsFolders, `${out}/configure.log`);
    if (record.configure.exitCode !== 0) {
      record.stopped = `configure of ${OFF_TREE}: exit ${record.configure.exitCode} (see ${out}/configure.log)`;
    } else {
      try {
        record.switches = checkSwitches(steps.readCache(OFF_TREE));
      } catch (err) {
        steps.removeTree(OFF_TREE); // made by this run, and nothing was built in it
        return refuse(`${OFF_TREE}: ${err.message}`);
      }

      // ---- 3. to 5. -------------------------------------------------------------------------------------------------
      try {
        buildAndCheck(steps, record);
      } catch (err) {
        record.stopped = err.message;
      }
      try {
        checkSwitches(steps.readCache(OFF_TREE));
      } catch (err) {
        record.switchProblem = `${OFF_TREE} after the build: ${err.message}`;
      }
    }
    const after = steps.listing(afterFile);
    const { identical, verdict, lines } = compareListings(beforeFile, afterFile); // one that was not written is not identical
    record.listings = { before: before.sha256, after: after.sha256, verdict };
    if (after.error) say(`the system folders cannot be listed: ${after.error}`);
    if (!identical) lines.slice(0, 20).forEach((line) => say(line));

    // ---- record -----------------------------------------------------------------------------------------------------
    record.failures = failuresOf(record);
    record.passed = record.failures.length === 0;
    record.finishedAt = new Date().toISOString();
    record.lastLine = record.passed
      ? 'lane-p27: PASS pluginval exit 0 on 9 bundles, no presentation interface in 9 bundles, 0 warnings, system folders identical, three switches OFF'
      : `lane-p27: FAIL ${record.failures.join('; ')}`;
    writeJson(`${out}/result.json`, record);
    say(`record ${out}/result.json`);
    say(record.lastLine);
    return record.passed ? 0 : 1;
  } finally {
    fs.rmSync(abs(scratch), { recursive: true, force: true });
  }
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
