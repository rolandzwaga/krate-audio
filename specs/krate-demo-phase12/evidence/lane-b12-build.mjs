// lane-b12-build.mjs -- lane B12: a clean build of the demo host, the fixture and their tests, and the timed case of the
// Presentation API (specs/krate-demo-phase12 tasks.md T025; plan §10 "B12, in order"; SC-029 and the timed case of SC-006).
// Run by the main loop after the phase is committed, nothing else running; never by an agent. Builds in the phase tree
// only, whose two install switches are OFF, so it installs nothing. It never builds Profundum: it reads Phase 11's record
// of lane B11 instead. Reads no stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase12/evidence/lane-b12-build.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; both install switches of the
//     phase tree OFF; HEAD and the phase base (records/start.md) readable; no uncommitted source; Phase 11's lanes W11
//     (with every frame judged "yes") and U11 passed;
//   1. the record of Phase 11's lane B11: passed, bundle check exit 1, pluginval exit 0, the bundle's SHA-256 equal to the
//      file, nothing changed under B11_SOURCES since its HEAD. Else exit 2: lane B11 runs again first;
//   2. the listing of the system folders;
//   3. the object folders of the four targets deleted, so that the log holds every compile line and every warning; one
//      capped build; tools/check-build-warnings.js on its log; a compile line for every C++ file the phase changed
//      outside B11_SOURCES;
//   4. the listing again, equal to the first; the bundle hashed again; the install switches read again;
//   5. alone, after 20 s: KrateDemoHost_PresentationRealtimeBound by name.
// Record: records/lane-b12/result.json (HEAD, phase base, the binaries of LANE_B12_BINARIES as { path, sha256 }, every
// step, passed) and the logs. Lane C12 reads it through requireLaneB12ForHead(). The two listing-*.json hold real paths
// of this machine and stay local (.gitignore).
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage or a failed precondition (nothing launched,
// nothing written).

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

import {
  abs, cacheValue, cappedBuild, caseCount, CMAKE, exitFailures, hashBinaries, readCache, requireCommittedSources, runLogged,
  warningCheck,
} from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import { RECORDS_DIR as PHASE11_RECORDS } from '../../krate-demo-phase11/evidence/lane-common.mjs';
import { FRAMES, ZOOMS } from '../../krate-demo-phase11/evidence/lane-w11-window.mjs';
import {
  busyMachine, checkInstallsOff, compareListings, headCommit, listing, PHASE_TREE, phaseBase, RECORDS_DIR, REPO_ROOT,
  requireTool, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase12/evidence/lane-b12-build.mjs';
const TARGETS = ['krate_demo_host', 'krate_demo_host_tests', 'KrateDemoFixture', 'krate_demo_fixture_tests'];
const CASE = 'KrateDemoHost_PresentationRealtimeBound';
const SETTLE_MS = 20_000;
const INSTALL_SWITCHES = ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];
const B11_SOURCES = ['plugins', 'dsp', 'cmake', 'extern', 'CMakeLists.txt']; // SC-029
const OUT = `${RECORDS_DIR}/lane-b12`;

// The object folders of the four targets. Most of their sources are compiled in the two core libraries they link.
const APP_TREE = `${PHASE_TREE}/apps/krate-demo`;
const OBJECT_DIRS = [
  `${APP_TREE}/host/krate_demo_host.dir/Release`,
  `${APP_TREE}/host/krate_demo_host_core.dir/Release`,
  `${APP_TREE}/host/tests/krate_demo_host_tests.dir/Release`,
  `${APP_TREE}/fixture-plugin/KrateDemoFixture.dir/Release`,
  `${APP_TREE}/fixture-plugin/krate_demo_fixture_core.dir/Release`,
  `${APP_TREE}/fixture-plugin/tests/krate_demo_fixture_tests.dir/Release`,
];

// The binaries of the record, by the keys of LANE_B12_BINARIES (lane-common.mjs).
const bundleBinary = (name) => `${PHASE_TREE}/VST3/Release/${name}.vst3/Contents/x86_64-win/${name}.vst3`;
export const BINARIES = {
  krateDemoHost: `${PHASE_TREE}/bin/Release/krate_demo_host.exe`,
  krateDemoHostTests: `${PHASE_TREE}/bin/Release/krate_demo_host_tests.exe`,
  fixture: bundleBinary('KrateDemoFixture'),
  krateDemoFixtureTests: `${PHASE_TREE}/bin/Release/krate_demo_fixture_tests.exe`,
  profundum: bundleBinary('Profundum'), // read, never built
};

// ---- pure checks (lane-b12.test.mjs) ----------------------------------------------------------------------------------

/**
 * Why Phase 11's record of lane B11 does not cover the bundle now; empty when it does. `bundleSha256` is the hash of the
 * file on disk (null: no file), `changedPaths` the files under B11_SOURCES that changed since the record's HEAD.
 */
export function b11Problems(record, bundleSha256, changedPaths) {
  const problems = [];
  if (record.passed !== true) problems.push('its record has not passed');
  // 1: the interface is present. 0 (absent) and 2 (no bundle) are failures.
  if (record.bundleCheck?.exitCode !== 1) problems.push(`its bundle check: exit ${record.bundleCheck?.exitCode}, required is 1`);
  if (record.pluginval?.exitCode !== 0) problems.push(`its pluginval: exit ${record.pluginval?.exitCode}, required is 0`);
  const recorded = record.binaries?.profundum?.sha256;
  if (!recorded) problems.push('its record holds no SHA-256 of the Profundum bundle');
  else if (bundleSha256 === null) problems.push(`${BINARIES.profundum} is missing`);
  else if (bundleSha256 !== recorded) problems.push(`the bundle's recorded SHA-256 is ${recorded}, the file on disk is ${bundleSha256}`);
  if (changedPaths.length > 0) problems.push(`${changedPaths.length} source file(s) changed since: ${changedPaths.slice(0, 10).join(', ')}`);
  return problems;
}

/**
 * Which of Phase 11's lanes W11 and U11 have not passed; empty when both have. A record that does not exist is null.
 * W11 holds only when its judgement.md answers "yes" for every frame (specs/krate-demo-phase11/evidence/lanes.md).
 */
export function openLanes(w11, judgement, u11) {
  const open = [];
  if (w11?.passed !== true) {
    open.push("Phase 11's lane W11 has not passed");
  } else {
    const wanted = ZOOMS.length * FRAMES.length;
    const yes = judgement.split(/\r?\n/).filter((l) => l.startsWith('| `zoom-') && l.split('|')[4]?.trim() === 'yes').length;
    if (yes !== wanted) open.push(`Phase 11's lane W11 is not judged: ${yes} of ${wanted} frames are answered "yes"`);
  }
  if (u11?.passed !== true) open.push("Phase 11's lane U11 has not passed");
  return open;
}

/** The files without a compile line in an MSBuild log. cl prints each file it compiles by name, on a line of its own. */
export function missingCompileLines(log, files) {
  const compiled = new Set(log.split(/\r?\n/).map((line) => line.trim()));
  return files.filter((file) => !compiled.has(path.posix.basename(file)));
}

/** The verdict on the steps of the lane's record; a step that did not run is null. -> { passed, failures } */
export function judgeB12(r) {
  const failures = [];
  for (const name of INSTALL_SWITCHES) {
    if (r.installs[name] !== 'OFF') failures.push(`${name} is ${r.installs[name] ?? 'not set'} in ${PHASE_TREE}, required is OFF`);
  }
  if (!r.listings?.identical) {
    failures.push(`the system folders changed or were not listed: ${(r.listings?.lines ?? []).slice(0, 5).join(', ')}`);
  }
  if (r.bundle.after !== r.bundle.before) {
    failures.push(`the Profundum bundle changed: SHA-256 ${r.bundle.before} before, ${r.bundle.after ?? 'no file'} after`);
  }
  if (r.build.exitCode !== 0) {
    failures.push(`build of ${TARGETS.join(', ')}: exit ${r.build.exitCode}`);
  } else {
    failures.push(
      ...exitFailures('compiler warning check', r.warnings),
      ...r.missingCompileLines.map((file) => `no compile line in the build log for ${file}`),
      ...r.missingBinaries.map((file) => `${file} missing after the build`),
      ...exitFailures(CASE, r.timedCase),
    );
    if (r.changedSources.length === 0) failures.push('no C++ file changed since the phase base: the compile lines prove nothing');
    if (r.timedCase && r.timedCase.cases !== 1) {
      failures.push(`${CASE}: ${r.timedCase.cases} ran, required is exactly 1 test case`);
    }
  }
  return { passed: failures.length === 0, failures };
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

/** The files git names as changed between two commits; `filter` is a --diff-filter, `paths` are pathspecs. */
function changedFiles(from, to, filter, paths) {
  const r = spawnSync('git', ['diff', '--name-only', ...filter, from, to, '--', ...paths], {
    cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20,
  });
  if (r.error || r.status !== 0) throw new Error(`git diff ${from} ${to} failed: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout.split('\n').filter((line) => line !== '');
}

const readIfPresent = (file) => (fs.existsSync(abs(file)) ? fs.readFileSync(abs(file), 'utf8') : null);
const phase11Record = (lane) => JSON.parse(readIfPresent(`${PHASE11_RECORDS}/${lane}/result.json`) ?? 'null');
const bundleSha = () => (fs.existsSync(abs(BINARIES.profundum)) ? sha256File(BINARIES.profundum) : null);

async function main(argv) {
  if (argv.length !== 0) {
    console.error(`lane-b12: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  // ---- preconditions and step 1: nothing is launched or written before these hold -----------------------------------
  let head;
  let base;
  let changedSources;
  let laneB11;
  let shaBefore;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    checkInstallsOff(`${PHASE_TREE}/CMakeCache.txt`);
    head = headCommit();
    base = phaseBase();
    requireCommittedSources();
    // Without the trees that this lane never builds: a change there is Phase 11's, and step 1 asks for a lane B11 after it.
    changedSources = changedFiles(base, head, ['--diff-filter=d'], ['*.cpp', ...B11_SOURCES.map((p) => `:(exclude)${p}`)]);

    const open = openLanes(phase11Record('lane-w11'), readIfPresent(`${PHASE11_RECORDS}/lane-w11/judgement.md`) ?? '',
      phase11Record('lane-u11'));
    if (open.length > 0) throw new Error(open.join('; '));

    laneB11 = phase11Record('lane-b11');
    if (!laneB11?.head) throw new Error("run Phase 11's lane B11 first: it has no record that names a HEAD");
    shaBefore = bundleSha();
    const problems = b11Problems(laneB11, shaBefore, changedFiles(laneB11.head, head, [], B11_SOURCES));
    if (problems.length > 0) throw new Error(`run Phase 11's lane B11 again first: ${problems.join('; ')}`);
  } catch (err) {
    console.log(`lane-b12: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base,
    laneB11: { head: laneB11.head, finishedAt: laneB11.finishedAt, lastLine: laneB11.lastLine },
    changedSources, build: null, warnings: null, missingCompileLines: [], binaries: {}, missingBinaries: [],
    listings: null, bundle: { before: shaBefore, after: null }, installs: null, timedCase: null,
  };

  // ---- 2. the system folders before ---------------------------------------------------------------------------------
  const [before, after] = [`${OUT}/listing-before.json`, `${OUT}/listing-after.json`];
  listing(before);

  // ---- 3. one capped build from no object files ---------------------------------------------------------------------
  for (const dir of OBJECT_DIRS) fs.rmSync(abs(dir), { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
  record.build = cappedBuild(PHASE_TREE, TARGETS, `${OUT}/build.log`);
  if (record.build.exitCode === 0) {
    record.warnings = warningCheck(record.build.log, `${OUT}/warnings.log`);
    record.missingCompileLines = missingCompileLines(fs.readFileSync(abs(record.build.log), 'utf8'), changedSources);
    const { binaries, missing } = hashBinaries(BINARIES);
    record.binaries = binaries;
    record.missingBinaries = missing;
  }

  // ---- 4. the system folders, the bundle and the switches after -----------------------------------------------------
  listing(after);
  record.listings = compareListings(before, after); // a listing that was not written is not identical
  record.bundle.after = bundleSha();
  const cache = readCache(PHASE_TREE);
  record.installs = Object.fromEntries(INSTALL_SWITCHES.map((name) => [name, cacheValue(cache, name)]));

  // ---- 5. the timed case, alone -------------------------------------------------------------------------------------
  if (record.binaries.krateDemoHostTests) {
    await delay(SETTLE_MS);
    const run = runLogged(abs(BINARIES.krateDemoHostTests), [CASE], `${OUT}/timed-case.log`);
    record.timedCase = { ...run, cases: caseCount(fs.readFileSync(abs(run.log), 'utf8')) };
  }

  // ---- record -------------------------------------------------------------------------------------------------------
  Object.assign(record, judgeB12(record), { finishedAt: new Date().toISOString() });
  record.lastLine = record.passed
    ? `lane-b12: PASS ${changedSources.length} changed C++ files compiled, 0 warnings, system folders and Profundum bundle identical, ${CASE} passed`
    : `lane-b12: FAIL ${record.failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
