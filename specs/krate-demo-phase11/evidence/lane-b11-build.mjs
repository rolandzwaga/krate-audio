// lane-b11-build.mjs -- lane B11: Profundum's bundle with the Presentation API ON (specs/krate-demo-phase11 tasks.md
// T044; plan §10 row B11; SC-026). Run by the main loop after the phase is committed, nothing else running; never by an
// agent. Builds in the phase tree only, whose two install switches are OFF, so it installs nothing. Reads no stdin, asks
// nothing.
//
// CLI: node specs/krate-demo-phase11/evidence/lane-b11-build.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; pluginval present; both
//     install switches of the phase tree OFF and KRATE_PRESENTATION_API ON; HEAD and the phase base (records/start.md)
//     readable; no uncommitted change under SOURCE_PATHS;
//   1. the listing of the system folders;
//   2. one capped build of Profundum, krate_demo_fixture_tests and krate_demo_host_spike in build/krate-demo-probes, in
//      the normal environment; tools/check-build-warnings.js on its log;
//   3. tools/check-presentation-absent.js on the bundle must exit 1: the positive control of lane U11's exit 0;
//   4. the hidden case KrateDemoFixture_ProfundumThroughBundle by name, and pluginval at strictness 5 on the bundle by
//      path, each behind a test profile of its own;
//   5. the listing again, equal to the first; the install switches read again.
// Record: records/lane-b11/result.json (HEAD, phase base, the binaries of LANE_B11_BINARIES as { path, sha256 }, every
// step, passed) and the logs. Lane W11 reads it through requireLaneB11ForHead(). The two listing-*.json hold real paths
// of this machine and stay local (.gitignore).
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage, a busy machine, uncommitted sources, an
// install switch that is not OFF or a missing input (nothing launched, nothing written).
//
// The exported helpers are shared with lane-u11-off.mjs.

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import {
  busyMachine, checkInstallsOff, compareListings, headCommit, listing, makeProfile, PHASE_TREE, phaseBase, RECORDS_DIR,
  removeProfile, REPO_ROOT, requireTool, seedUnchanged, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase11/evidence/lane-b11-build.mjs';
export const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
export const PLUGINVAL = 'tools/pluginval.exe';
const CHECK_WARNINGS = 'tools/check-build-warnings.js';
const CHECK_ABSENT = 'tools/check-presentation-absent.js';
const TARGETS = ['Profundum', 'krate_demo_fixture_tests', 'krate_demo_host_spike'];
const BUNDLE = `${PHASE_TREE}/VST3/Release/Profundum.vst3`; // by explicit path, never a system folder
const CASE = 'KrateDemoFixture_ProfundumThroughBundle';
const INSTALL_SWITCHES = ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];
const OUT = `${RECORDS_DIR}/lane-b11`;

// The binaries of the record, by the keys of LANE_B11_BINARIES (lane-common.mjs).
export const BINARIES = {
  profundum: `${BUNDLE}/Contents/x86_64-win/Profundum.vst3`,
  krateDemoFixtureTests: `${PHASE_TREE}/bin/Release/krate_demo_fixture_tests.exe`,
  krateDemoHostSpike: `${PHASE_TREE}/bin/Release/krate_demo_host_spike.exe`,
};

// Everything the lanes compile: the record's HEAD must describe it.
const SOURCE_PATHS = ['plugins', 'dsp', 'cmake', 'extern', 'tests', 'apps/krate-demo', 'CMakeLists.txt'];

const BUILD_GUARD_MS = 180 * 60_000; // hang guards, not timing bars
export const RUN_GUARD_MS = 30 * 60_000;

export const abs = (p) => path.resolve(REPO_ROOT, p);

// ---- helpers shared with lane U11 -------------------------------------------------------------------------------------

/** The value of a BOOL entry of a CMakeCache.txt text, in upper case; null when it has no such entry. */
export function cacheValue(cacheText, name) {
  return new RegExp(`^${name}:BOOL=(\\S+)\\s*$`, 'm').exec(cacheText)?.[1].toUpperCase() ?? null;
}

export const readCache = (tree) => fs.readFileSync(abs(`${tree}/CMakeCache.txt`), 'utf8');

/** Throws when a file under SOURCE_PATHS differs from HEAD or is untracked. */
export function requireCommittedSources() {
  const r = spawnSync('git', ['status', '--porcelain=v1', '--untracked-files=all', '--', ...SOURCE_PATHS], {
    cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20,
  });
  if (r.error || r.status !== 0) throw new Error(`git status failed: ${r.error?.message ?? r.stderr.trim()}`);
  const changed = r.stdout.split('\n').filter((l) => l !== '').map((l) => l.slice(3));
  if (changed.length > 0) {
    throw new Error(`${changed.length} uncommitted source file(s), commit first: ${changed.slice(0, 10).join(', ')}`);
  }
}

/** Runs a command to its end, its output in the file `log`. -> { command, exitCode, error, log } */
export function runLogged(command, args, log, { env = process.env, guardMs = RUN_GUARD_MS } = {}) {
  const shown = `"${command}" ${args.join(' ')}`;
  console.log(`run: ${shown} (log ${log})`);
  const fd = fs.openSync(abs(log), 'w');
  try {
    const r = spawnSync(command, args, {
      cwd: REPO_ROOT, env, stdio: ['ignore', fd, fd], windowsHide: true, timeout: guardMs,
    });
    return { command: shown, exitCode: r.status, error: r.error?.message ?? null, log };
  } finally {
    fs.closeSync(fd);
  }
}

/** runLogged behind a test profile of its own (test-profile.mjs), with `seedUnchanged` added. */
export function runProfiled(command, args, log) {
  const profile = makeProfile();
  try {
    return { ...runLogged(command, args, log, { env: profile.env }), seedUnchanged: seedUnchanged(profile) };
  } finally {
    removeProfile(profile);
  }
}

/** One capped Release build in the normal environment. */
export function cappedBuild(tree, targets, log) {
  return runLogged(CMAKE, ['--build', tree, '--config', 'Release', '--target', ...targets, '--', '-m:2', '/nr:false'], log,
    { guardMs: BUILD_GUARD_MS });
}

export const warningCheck = (buildLog, log) => runLogged(process.execPath, [CHECK_WARNINGS, buildLog], log);
export const bundleCheck = (bundle, log) => runLogged(process.execPath, [CHECK_ABSENT, bundle], log);
export const pluginvalRun = (bundle, log) => runProfiled(abs(PLUGINVAL), ['--strictness-level', '5', '--validate', abs(bundle)], log);

/** { key: path } -> { binaries: { key: { path, sha256 } }, missing: [path] } */
export function hashBinaries(files) {
  const present = Object.entries(files).filter(([, file]) => fs.existsSync(abs(file)));
  return {
    binaries: Object.fromEntries(present.map(([key, file]) => [key, { path: file, sha256: sha256File(file) }])),
    missing: Object.values(files).filter((file) => !fs.existsSync(abs(file))),
  };
}

/** The failures of one step that must end with the exit code `want`; a step that did not run (null) is one. */
export function exitFailures(name, run, want = 0) {
  if (!run) return [`${name}: did not run`];
  return run.exitCode === want ? [] : [`${name}: exit ${run.exitCode}, required is ${want}`];
}

/** The failures of one run behind a test profile: its exit code and its seed. */
export function profiledFailures(name, run) {
  const failures = exitFailures(name, run);
  if (run && run.seedUnchanged !== true) failures.push(`${name}: the seeded update_state.json changed (an update check ran)`);
  return failures;
}

// ---- the verdict ------------------------------------------------------------------------------------------------------

/** The number of test cases in Catch2's summary; 0 when it has none. */
export function caseCount(output) {
  const m = /^All tests passed \(\d+ assertions? in (\d+) test cases?\)/m.exec(output) ?? /^test cases:\s*(\d+)/m.exec(output);
  return m ? Number(m[1]) : 0;
}

/** The verdict on the steps of the lane's record; a step that did not run is null. -> { passed, failures } */
export function judgeB11(r) {
  const failures = [];
  for (const name of INSTALL_SWITCHES) {
    if (r.installs[name] !== 'OFF') failures.push(`${name} is ${r.installs[name] ?? 'not set'} in ${PHASE_TREE}, required is OFF`);
  }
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
      ...profiledFailures('bundle case', r.bundleCase),
      ...profiledFailures('pluginval', r.pluginval),
    );
    if (r.bundleCase && r.bundleCase.cases !== 1) {
      failures.push(`bundle case: ${r.bundleCase.cases} ran, required is exactly 1 test case`);
    }
  }
  return { passed: failures.length === 0, failures };
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

function main(argv) {
  if (argv.length !== 0) {
    console.error(`lane-b11: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let head;
  let base;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    if (!fs.existsSync(abs(PLUGINVAL))) throw new Error(`${PLUGINVAL} missing`);
    checkInstallsOff(`${PHASE_TREE}/CMakeCache.txt`);
    if (cacheValue(readCache(PHASE_TREE), 'KRATE_PRESENTATION_API') !== 'ON') {
      throw new Error(`${PHASE_TREE} is not configured with KRATE_PRESENTATION_API=ON`);
    }
    head = headCommit();
    base = phaseBase();
    requireCommittedSources();
  } catch (err) {
    console.log(`lane-b11: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base,
    build: null, warnings: null, binaries: {}, missingBinaries: [], installs: null,
    bundleCheck: null, bundleCase: null, pluginval: null, listings: null,
  };

  // ---- 1. the system folders before ---------------------------------------------------------------------------------
  const [before, after] = [`${OUT}/listing-before.json`, `${OUT}/listing-after.json`];
  listing(before);

  // ---- 2. one capped build, normal environment ----------------------------------------------------------------------
  record.build = cappedBuild(PHASE_TREE, TARGETS, `${OUT}/build.log`);
  if (record.build.exitCode === 0) {
    record.warnings = warningCheck(record.build.log, `${OUT}/warnings.log`);
    const { binaries, missing } = hashBinaries(BINARIES);
    record.binaries = binaries;
    record.missingBinaries = missing;

    // ---- 3. the positive control --------------------------------------------------------------------------------------
    record.bundleCheck = bundleCheck(BUNDLE, `${OUT}/bundle-check.log`);

    // ---- 4. the runs that load the bundle, each behind a test profile ------------------------------------------------
    if (missing.length === 0) {
      const run = runProfiled(abs(BINARIES.krateDemoFixtureTests), [CASE], `${OUT}/bundle-case.log`);
      record.bundleCase = { ...run, cases: caseCount(fs.readFileSync(abs(run.log), 'utf8')) };
      record.pluginval = pluginvalRun(BUNDLE, `${OUT}/pluginval.log`);
    }
  }

  // ---- 5. the system folders after, and the switches the build left ---------------------------------------------------
  listing(after);
  record.listings = compareListings(before, after); // a listing that was not written is not identical
  const cache = readCache(PHASE_TREE);
  record.installs = Object.fromEntries(INSTALL_SWITCHES.map((name) => [name, cacheValue(cache, name)]));

  // ---- record -------------------------------------------------------------------------------------------------------
  Object.assign(record, judgeB11(record), { finishedAt: new Date().toISOString() });
  record.lastLine = record.passed
    ? `lane-b11: PASS bundle check exit 1, ${CASE} passed, pluginval exit 0, system folders identical`
    : `lane-b11: FAIL ${record.failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
