// lane-b17-build.mjs -- lane B17: the bundles of Profundum and Seraphis with the Presentation API ON and OFF
// (specs/krate-demo-phase17 tasks.md T047; plan §10 "B17"; SC-029). Run by the main loop after the code is committed and
// lane A17 has passed, nothing else running; never by an agent. Both trees it builds in have their two install switches
// OFF, so it installs nothing and no plugin need be unloaded. Reads no stdin, asks nothing, downloads nothing.
//
// CLI: node specs/krate-demo-phase17/evidence/lane-b17-build.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; pluginval present; no
//     uncommitted source; lane A17 passed for HEAD; the ON tree's cache as SWITCHES; OFF_TREE does not exist;
//   1. the listing of the system folders (names, sizes and times only);
//   2. OFF_TREE configured with the option and both installs OFF, its dependencies from the ON tree's _deps; its switches
//      read back before anything is built;
//   3. one capped build per tree (TARGETS; lane W17 uses the host and the fixture); tools/check-build-warnings.js on both
//      logs; SHA-256 of the binaries;
//   4. tools/check-presentation-absent.js on the four bundles: exit 1 with a hit on an ON bundle (the positive control),
//      exit 0 on an OFF bundle;
//   5. pluginval at strictness 5 on the two ON bundles by path, behind this phase's test profile;
//   6. the switches of both trees read again; OFF_TREE deleted, in every case; the listing again, equal to the first.
// A failed configure or build skips the rest of 3 to 5.
// Record: records/lane-b17/result.json (HEAD, phase base, every step, passed) and the logs. Lane W17 requires it through
// requireLaneRecord('B17', head). The two listing-*.json hold real paths of this machine and stay local (.gitignore).
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage or a failed precondition (nothing built, no
// result.json written).
import fs from 'node:fs';

import {
  abs, bundleCheck, busyMachine, cacheValue, cappedBuild, CMAKE, compareListings, exitFailures, hashBinaries, headCommit,
  listing, PHASE_TREE, phaseBase, PLUGINVAL, readCache, RECORDS_DIR, REPO_ROOT, requireCommittedSources, requireLaneRecord,
  requireTool, runLogged, SCRATCH_DIR, warningCheck, writeJson,
} from './lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = 'specs/krate-demo-phase17/evidence/lane-b17-build.mjs';
const REPO = REPO_ROOT.replaceAll('\\', '/'); // for CMake

export const OFF_TREE = `${SCRATCH_DIR}/off-bundles`;
const TREES = { on: PHASE_TREE, off: OFF_TREE };
const SIDES = Object.keys(TREES);
export const TARGETS = {
  on: ['Profundum', 'Seraphis', 'krate_demo_host', 'KrateDemoFixture'], off: ['Profundum', 'Seraphis'],
};

// What the CMake cache of each tree must hold, before the build and after it.
const INSTALLS_OFF = { VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF' };
const SWITCHES = {
  on: { KRATE_PRESENTATION_API: 'ON', ...INSTALLS_OFF }, off: { KRATE_PRESENTATION_API: 'OFF', ...INSTALLS_OFF },
};

const bundlePath = (tree, name) => `${tree}/VST3/Release/${name}.vst3`; // by explicit path, never a system folder
const binaryOf = (bundle, name) => `${bundle}/Contents/x86_64-win/${name}.vst3`;
const bundlesOf = (tree) => ({ profundum: bundlePath(tree, 'Profundum'), seraphis: bundlePath(tree, 'Seraphis') });
export const BUNDLES = { on: bundlesOf(PHASE_TREE), off: bundlesOf(OFF_TREE) };
const BINARIES = {
  profundum: binaryOf(BUNDLES.on.profundum, 'Profundum'),
  seraphis: binaryOf(BUNDLES.on.seraphis, 'Seraphis'),
  krateDemoHost: `${PHASE_TREE}/bin/Release/krate_demo_host.exe`,
  krateDemoFixture: binaryOf(bundlePath(PHASE_TREE, 'KrateDemoFixture'), 'KrateDemoFixture'),
  profundumOff: binaryOf(BUNDLES.off.profundum, 'Profundum'),
  seraphisOff: binaryOf(BUNDLES.off.seraphis, 'Seraphis'),
};

// ---- pure rules -------------------------------------------------------------------------------------------------------

/** The entries of SWITCHES that the CMakeCache.txt text of the tree `side` does not hold as required. */
export function treeProblems(side, cacheText) {
  return Object.entries(SWITCHES[side]).flatMap(([name, wanted]) => {
    let value;
    try {
      value = cacheValue(cacheText, name);
    } catch (err) {
      return [`${TREES[side]}: ${err.message}`];
    }
    return value === wanted ? [] : [`${name} is ${value || 'empty'} in ${TREES[side]}, required is ${wanted}`];
  });
}

/** CMake's arguments for OFF_TREE; depsFolders are the folder names of the ON tree's _deps. */
export function configureArgs(depsFolders) {
  return [
    '-S', REPO, '-B', OFF_TREE, '-G', 'Visual Studio 17 2022', '-A', 'x64',
    '-DCMAKE_BUILD_TYPE=Release', '-DSMTG_CXX_STANDARD=20',
    ...Object.entries(SWITCHES.off).map(([name, value]) => `-D${name}=${value}`),
    '-DGIT_EXECUTABLE=C:/Program Files/Git/cmd/git.exe',
    '-DFETCHCONTENT_FULLY_DISCONNECTED=ON', // a dependency that is not listed below fails instead of being downloaded
    ...depsFolders.filter((f) => f.endsWith('-src')).map((f) =>
      `-DFETCHCONTENT_SOURCE_DIR_${f.slice(0, -'-src'.length).toUpperCase()}=${REPO}/${PHASE_TREE}/_deps/${f}`),
  ];
}

/** True when the bundle check's output reports a hit. Its exit code 1 alone is also Node's for a script it cannot start. */
export const foundInterface = (output) => output.includes('presentation interface IID (');

function bundleFailures(side, plugin, check) {
  const name = `${plugin} ${side.toUpperCase()} bundle, bundle check`;
  const failures = exitFailures(name, check, side === 'on' ? 1 : 0);
  if (side === 'on' && failures.length === 0 && !check.foundInterface) failures.push(`${name}: exit 1, but its log reports no hit`);
  return failures;
}

function pluginvalFailures(plugin, run) {
  const name = `${plugin} ON bundle, pluginval`;
  const failures = exitFailures(name, run);
  if (run && run.seedUnchanged !== true) failures.push(`${name}: the seeded update_state.json changed (an update check ran)`);
  return failures;
}

// The failures of the lane's record; a step that did not run is missing in it.
function failuresOf(r) {
  const failures = r.stopped ? [r.stopped] : [
    ...SIDES.flatMap((side) => exitFailures(`${side.toUpperCase()} build, compiler warning check`, r.warnings[side])),
    ...r.missingBinaries.map((file) => `${file} missing after the build`),
    ...SIDES.flatMap((side) => Object.keys(BUNDLES[side]).flatMap((plugin) => bundleFailures(side, plugin, r.bundleChecks[side][plugin]))),
    ...Object.keys(BUNDLES.on).flatMap((plugin) => pluginvalFailures(plugin, r.pluginval[plugin])),
  ];
  failures.push(...r.switchProblems);
  if (!r.listings.identical) failures.push(`the system folders changed or were not listed: ${r.listings.lines.slice(0, 5).join(', ')}`);
  if (r.removeError) failures.push(`${OFF_TREE} not deleted: ${r.removeError}`);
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

/** Deletes the one folder this lane made. The retries cover a file Windows still holds just after a process ended. */
export function removeOffTree(remove = fs.rmSync) {
  remove(OFF_TREE, { recursive: true, force: true, maxRetries: 10, retryDelay: 500 });
}

// The real steps; a test replaces those that start, read or delete something.
const STEPS = {
  out: `${RECORDS_DIR}/lane-b17`,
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
  readCache,
  offTreeExists: () => fs.existsSync(OFF_TREE),
  listing,
  configure: (log) => runLogged(CMAKE, configureArgs(fs.readdirSync(abs(`${PHASE_TREE}/_deps`))), log),
  // _CL_=/MP6 because the SDK adds an unbounded /MP (extern/vst3sdk/cmake/modules/SMTG_PlatformToolset.cmake:87).
  build: (tree, targets, log) => cappedBuild(tree, targets, log, { env: { ...process.env, _CL_: '/MP6' } }),
  warningCheck,
  hashBinaries,
  bundleCheck,
  runPluginval,
  removeOffTree,
};

// Steps 3 to 5; fills the record and throws the reason when the run cannot go on.
function buildAndCheck(steps, record) {
  const { out } = steps;
  for (const side of SIDES) {
    const run = steps.build(TREES[side], TARGETS[side], `${out}/build-${side}.log`);
    record.builds[side] = run;
    if (run.exitCode !== 0) throw new Error(`build of ${TARGETS[side].join(', ')} in ${TREES[side]}: exit ${run.exitCode} (see ${run.log})`);
  }
  for (const side of SIDES) record.warnings[side] = steps.warningCheck(record.builds[side].log, `${out}/warnings-${side}.log`);
  const { binaries, missing } = steps.hashBinaries(BINARIES);
  record.binaries = binaries;
  record.missingBinaries = missing;

  for (const side of SIDES) {
    for (const [plugin, bundle] of Object.entries(BUNDLES[side])) {
      const check = steps.bundleCheck(bundle, `${out}/bundle-check-${plugin}-${side}.log`);
      record.bundleChecks[side][plugin] = { ...check, foundInterface: foundInterface(fs.readFileSync(abs(check.log), 'utf8')) };
    }
  }
  for (const [plugin, bundle] of Object.entries(BUNDLES.on)) {
    record.pluginval[plugin] = steps.runPluginval(bundle, `${out}/pluginval-${plugin}.log`);
  }
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

/** The command line; returns the exit code. `seams` replaces entries of STEPS and is for the tests. */
export function main(argv, seams = {}) {
  const steps = { ...STEPS, ...seams };
  const { out, say } = steps;
  if (argv.length !== 0) {
    console.error(`lane-b17: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }
  const refuse = (reason) => {
    say(`lane-b17: refused: ${reason}`);
    return 2;
  };

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let head;
  let base;
  try {
    const busy = steps.busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    steps.requireTools();
    head = steps.headCommit();
    base = steps.phaseBase();
    steps.requireCommittedSources();
    steps.requireLaneRecord('A17', head);
    const problems = treeProblems('on', steps.readCache(PHASE_TREE));
    if (problems.length > 0) throw new Error(problems.join('; '));
    if (steps.offTreeExists()) throw new Error(`${OFF_TREE} already exists (an interrupted run left it): delete that folder first`);
  } catch (err) {
    return refuse(err.message);
  }

  fs.rmSync(abs(out), { recursive: true, force: true });
  fs.mkdirSync(abs(out), { recursive: true });
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base, stopped: null, configure: null,
    builds: {}, warnings: {}, binaries: {}, missingBinaries: [], bundleChecks: { on: {}, off: {} }, pluginval: {},
    switchProblems: [], removeError: null, listings: null,
  };

  // ---- 1. the system folders before ---------------------------------------------------------------------------------
  const [before, after] = [`${out}/listing-before.json`, `${out}/listing-after.json`];
  steps.listing(before);

  // ---- 2. to 5. -----------------------------------------------------------------------------------------------------
  let refusal = null;
  try {
    record.configure = steps.configure(`${out}/configure-off.log`);
    if (record.configure.exitCode !== 0) {
      throw new Error(`configure of ${OFF_TREE}: exit ${record.configure.exitCode} (see ${out}/configure-off.log)`);
    }
    const problems = treeProblems('off', steps.readCache(OFF_TREE));
    if (problems.length > 0) refusal = problems.join('; ');
    else buildAndCheck(steps, record);
  } catch (err) {
    record.stopped = err.message;
  }

  // ---- 6. the switches the builds left, the lane's own tree, the system folders after -------------------------------
  try {
    record.switchProblems = Object.keys(record.builds).flatMap((side) => treeProblems(side, steps.readCache(TREES[side])));
  } catch (err) {
    record.switchProblems = [`the install switches were not read after the build: ${err.message}`];
  }
  try {
    steps.removeOffTree();
  } catch (err) {
    record.removeError = err.message;
  }
  if (refusal) return refuse(record.removeError ? `${refusal}; ${OFF_TREE} not deleted: ${record.removeError}` : refusal);
  steps.listing(after);
  record.listings = compareListings(before, after); // a listing that was not written is not identical

  // ---- record -------------------------------------------------------------------------------------------------------
  record.failures = failuresOf(record);
  record.passed = record.failures.length === 0;
  record.finishedAt = new Date().toISOString();
  record.lastLine = record.passed
    ? 'lane-b17: PASS bundle check exit 1 on 2 ON and exit 0 on 2 OFF bundles, pluginval exit 0 on 2 ON bundles, 0 warnings, system folders identical, install switches OFF'
    : `lane-b17: FAIL ${record.failures.join('; ')}`;
  writeJson(`${out}/result.json`, record);
  say(`record ${out}/result.json`);
  say(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
