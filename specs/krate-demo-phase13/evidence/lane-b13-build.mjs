// lane-b13-build.mjs -- lane B13: Seraphis' bundle with the Presentation API ON (specs/krate-demo-phase13 tasks.md T046;
// plan §10 row B13; SC-036). Run by the main loop after the phase is committed, nothing else running; never by an agent.
// Builds in the phase tree only, whose two install switches are OFF, so it installs nothing. Reads no stdin, asks
// nothing.
//
// CLI: node specs/krate-demo-phase13/evidence/lane-b13-build.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; pluginval present; the
//     phase tree's cache as SWITCHES; HEAD and the phase base (records/start.md) readable; no uncommitted source;
//   1. the listing of the system folders (read only);
//   2. one capped build of Seraphis and krate_demo_host in build/krate-demo-probes; tools/check-build-warnings.js on its
//      log; SHA-256 of both binaries;
//   3. tools/check-presentation-absent.js on the bundle must exit 1 and report a hit: the positive control of lane U13's
//      exit 0;
//   4. pluginval at strictness 5 on the bundle by path, behind this phase's test profile;
//   5. the listing again, equal to the first; the switches read again.
// Record: records/lane-b13/result.json (HEAD, phase base, the binaries as { path, sha256 }, every step, passed) and the
// logs. Lane W13 requires it through requireLaneRecord('B13', head). The two listing-*.json hold real paths of this
// machine and stay local (.gitignore).
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage or a failed precondition (nothing built,
// nothing written).
import fs from 'node:fs';

import {
  abs, bundleCheck, cacheValue, cappedBuild, CMAKE, exitFailures, hashBinaries, PLUGINVAL, profiledFailures, readCache,
  requireCommittedSources, runLogged, warningCheck,
} from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import {
  busyMachine, compareListings, headCommit, listing, PHASE_TREE, phaseBase, RECORDS_DIR, requireTool, writeJson,
} from './lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = 'specs/krate-demo-phase13/evidence/lane-b13-build.mjs';
const OUT = `${RECORDS_DIR}/lane-b13`;

export const TARGETS = ['Seraphis', 'krate_demo_host'];
export const BUNDLE = `${PHASE_TREE}/VST3/Release/Seraphis.vst3`; // by explicit path, never a system folder
export const BINARIES = {
  seraphis: `${BUNDLE}/Contents/x86_64-win/Seraphis.vst3`,
  krateDemoHost: `${PHASE_TREE}/bin/Release/krate_demo_host.exe`,
};

// What the phase tree's CMake cache must hold, before the build and after it.
export const SWITCHES = {
  KRATE_PRESENTATION_API: 'ON', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF',
};

// ---- pure checks (lane-b13-build.test.mjs) ----------------------------------------------------------------------------

/** The entries of SWITCHES that a CMakeCache.txt text does not hold as required; empty when it holds all. */
export function switchProblems(cacheText) {
  return Object.entries(SWITCHES)
    .map(([name, wanted]) => ({ name, wanted, value: cacheValue(cacheText, name) }))
    .filter(({ wanted, value }) => value !== wanted)
    .map(({ name, wanted, value }) => `${name} is ${value ?? 'not set'} in ${PHASE_TREE}, required is ${wanted}`);
}

/** True when the bundle check's output reports a hit. Its exit code 1 alone is also Node's for a script it cannot start. */
export const foundInterface = (output) => output.includes('presentation interface IID (');

/** The verdict on the steps of the lane's record; a step that did not run is null. -> { passed, failures } */
export function judgeB13(r) {
  const failures = [...r.switchProblems];
  if (!r.listings?.identical) {
    failures.push(`the system folders changed or were not listed: ${(r.listings?.lines ?? []).slice(0, 5).join(', ')}`);
  }
  if (r.build.exitCode !== 0) {
    failures.push(`build of ${TARGETS.join(', ')}: exit ${r.build.exitCode}`);
  } else {
    failures.push(
      ...exitFailures('compiler warning check', r.warnings),
      ...r.missingBinaries.map((file) => `${file} missing after the build`),
      ...exitFailures('bundle check (the ON bundle must hold the interface)', r.bundleCheck, 1),
      ...profiledFailures('pluginval', r.pluginval),
    );
    if (r.bundleCheck?.exitCode === 1 && !r.bundleCheck.foundInterface) {
      failures.push('bundle check: exit 1, but its log reports no hit');
    }
  }
  return { passed: failures.length === 0, failures };
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

/**
 * pluginval on the bundle behind a Seraphis profile of its own (Phase 11's pluginvalRun seeds Profundum's). `run` and
 * `root`, the folder of the profile, are for the tests. -> runLogged's result with `seedUnchanged` added
 */
export function runPluginval(log, { run = runLogged, root } = {}) {
  const profile = makeProfile({ root });
  try {
    const result = run(abs(PLUGINVAL), ['--strictness-level', '5', '--validate', abs(BUNDLE)], log, { env: profile.env });
    return { ...result, seedUnchanged: seedUnchanged(profile) };
  } finally {
    removeProfile(profile);
  }
}

/** The command line; returns the exit code. */
export function main(argv) {
  if (argv.length !== 0) {
    console.error(`lane-b13: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  // ---- preconditions: nothing is built or written before these hold -------------------------------------------------
  let head;
  let base;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    if (!fs.existsSync(abs(PLUGINVAL))) throw new Error(`${PLUGINVAL} missing`);
    const problems = switchProblems(readCache(PHASE_TREE));
    if (problems.length > 0) throw new Error(problems.join('; '));
    head = headCommit();
    base = phaseBase();
    requireCommittedSources();
  } catch (err) {
    console.log(`lane-b13: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base,
    build: null, warnings: null, binaries: {}, missingBinaries: [], bundleCheck: null, pluginval: null,
    listings: null, switchProblems: [],
  };

  // ---- 1. the system folders before ---------------------------------------------------------------------------------
  const [before, after] = [`${OUT}/listing-before.json`, `${OUT}/listing-after.json`];
  listing(before);

  // ---- 2. one capped build ------------------------------------------------------------------------------------------
  record.build = cappedBuild(PHASE_TREE, TARGETS, `${OUT}/build.log`);
  if (record.build.exitCode === 0) {
    record.warnings = warningCheck(record.build.log, `${OUT}/warnings.log`);
    const { binaries, missing } = hashBinaries(BINARIES);
    record.binaries = binaries;
    record.missingBinaries = missing;

    // ---- 3. the positive control ------------------------------------------------------------------------------------
    const check = bundleCheck(BUNDLE, `${OUT}/bundle-check.log`);
    record.bundleCheck = { ...check, foundInterface: foundInterface(fs.readFileSync(abs(check.log), 'utf8')) };

    // ---- 4. pluginval -----------------------------------------------------------------------------------------------
    if (binaries.seraphis) record.pluginval = runPluginval(`${OUT}/pluginval.log`);
  }

  // ---- 5. the system folders after, and the switches the build left ---------------------------------------------------
  listing(after);
  record.listings = compareListings(before, after); // a listing that was not written is not identical
  record.switchProblems = switchProblems(readCache(PHASE_TREE));

  // ---- record -------------------------------------------------------------------------------------------------------
  Object.assign(record, judgeB13(record), { finishedAt: new Date().toISOString() });
  record.lastLine = record.passed
    ? 'lane-b13: PASS bundle check exit 1, pluginval exit 0, 0 warnings, system folders identical'
    : `lane-b13: FAIL ${record.failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
