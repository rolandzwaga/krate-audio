// off-tree.mjs -- lane O13: with KRATE_PRESENTATION_API OFF and ON, Seraphis' tests build without a warning, pass, and
// render alike (specs/krate-demo-phase13 tasks.md T049; plan §7.3; SC-032, SC-033, SC-035's warnings). Model: Phase 11's
// specs/krate-demo-phase11/evidence/lane-o11-off-tree.mjs. Run by the main loop at close, first of the lanes, on the
// committed phase, nothing else running; never by an agent. Builds a test executable only, no plugin bundle, so it
// installs nothing although the OFF tree's install switches are ON. Reads no stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase13/evidence/off-tree.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched, deleted or written: busyMachine() null; CMake answers; the caches of both
//     trees as TREES says; HEAD and the phase base (records/start.md) readable; no uncommitted source;
//   for the OFF tree, then for the ON tree:
//     1. remove the object folders of seraphis_core and seraphis_tests: MSBuild prints a warning only in the run that
//        compiles the file, so an incremental log would prove nothing;
//     2. one capped build of seraphis_tests, never an explicit configure (_CL_=/MP6 because the SDK adds an unbounded
//        /MP); tools/check-build-warnings.js on its log; the switches read again;
//     3. behind a test profile: SC-032's gate. --base is the phase base, because the default scope starts at HEAD, which
//        holds the phase;
//     4. behind a test profile: the hidden fingerprint case by name, into a scratch folder of the tree;
//   5. tools/compare-block-rate-fingerprints.js <off.csv> <on.csv>; it compares with tolerances.
// A failed build ends its tree only, so that one run names every red.
// Record: records/lane-o13/result.json, with one log per step beside it. Shard logs: TREES.<key>.shardLogs.
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage or a failed precondition (nothing built,
// nothing deleted, nothing written).

import fs from 'node:fs';
import path from 'node:path';

import {
  abs, cacheValue, CMAKE, hashBinaries, readCache, requireCommittedSources, runLogged,
} from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import { caseNames } from '../../krate-demo-phase11/evidence/lane-o11-off-tree.mjs';
import {
  busyMachine, headCommit, PHASE_TREE, phaseBase, RECORDS_DIR, requireTool, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase13/evidence/off-tree.mjs';
const PROFILE_WRAPPER = 'specs/krate-demo-phase13/evidence/test-profile.mjs';
const OUT = `${RECORDS_DIR}/lane-o13`;
const TARGET = 'seraphis_tests';
const FINGERPRINT_CASE = 'Seraphis_BlockRate_ReferenceFingerprint';
const FINGERPRINT_CSV = 'seraphis-fingerprint.csv'; // <plugin>-fingerprint.csv, tests/test_helpers/block_rate_probe.h
// Hang guards, not timing bars.
const BUILD_GUARD_MS = 180 * 60_000;
const RUN_GUARD_MS = 90 * 60_000;

// The two trees, and what the CMake cache of each must hold before the build and after it.
export const TREES = {
  off: {
    dir: 'build/windows-x64-release',
    switches: { KRATE_PRESENTATION_API: 'OFF' },
    shardLogs: 'F:/tmp/gate/krate-demo-phase13-off',
    fingerprintDir: 'F:/tmp/krate-demo-phase13/fingerprint-off',
  },
  on: {
    dir: PHASE_TREE,
    switches: { KRATE_PRESENTATION_API: 'ON', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF' },
    shardLogs: 'F:/tmp/gate/krate-demo-phase13-on',
    fingerprintDir: 'F:/tmp/krate-demo-phase13/fingerprint-on',
  },
};

// Relative to a tree; nothing else is ever removed from one.
export const OBJECT_FOLDERS = ['plugins/seraphis/seraphis_core.dir/Release', 'plugins/seraphis/tests/seraphis_tests.dir/Release'];

// The cases SC-032 names.
const REQUIRED_CASES = ['Seraphis_PresetStatePaths', 'Seraphis_ProcessAllocatesNothing'];

export const FILTER = '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]';

// ---- pure rules (off-tree.test.mjs) -----------------------------------------------------------------------------------

const binary = (key) => `${TREES[key].dir}/bin/Release/${TARGET}.exe`;

export const buildArgs = (key) => ['--build', TREES[key].dir, '--config', 'Release', '--target', TARGET, '--', '-m:2', '/nr:false'];

// Node's arguments: the profile wrapper, then the command it runs. The wrapper turns a changed seed into exit 1.
export const gateArgs = (key, base) => [PROFILE_WRAPPER, process.execPath, 'tools/run-gate.js', '--share', '4', '--base', base,
  '--bin', `${TREES[key].dir}/bin/Release`, '--filter', FILTER, '--out', TREES[key].shardLogs, TARGET];
export const fingerprintArgs = (key) => [PROFILE_WRAPPER, abs(binary(key)), FINGERPRINT_CASE];

/** The switches of tree `key` that a CMakeCache.txt text does not hold as required; empty when it holds all. */
export function switchProblems(key, cacheText) {
  const { dir, switches } = TREES[key];
  return Object.entries(switches)
    .map(([name, wanted]) => ({ name, wanted, value: cacheValue(cacheText, name) }))
    .filter(({ wanted, value }) => value !== wanted)
    .map(({ name, wanted, value }) => `${name} is ${value ?? 'not set'} in ${dir}, required is ${wanted}`);
}

/** The full path of an object folder this lane may remove; throws for every other path. */
export function objectFolderPath(treeDir, folder) {
  const full = path.resolve(abs(treeDir), folder);
  const allowed = Object.values(TREES).flatMap(({ dir }) => OBJECT_FOLDERS.map((f) => path.resolve(abs(dir), f)));
  if (!allowed.includes(full)) throw new Error(`${full} is not an object folder of this lane; nothing deleted`);
  return full;
}

/** Of the files in run-gate.js's --out folder, the case lists its shards were given (<exe>-[wallclock-]<k>.cases). */
export const shardCaseFiles = (files) => files.filter((f) => /-\d+\.cases$/.test(f));

function treeFailures(t) {
  const failures = [...t.switchProblems];
  if (t.build.exitCode !== 0) return [...failures, `build (exit ${t.build.exitCode})`];

  if (!/^\s*controller\.cpp\s*$/m.test(t.buildLog)) {
    failures.push('the build did not compile controller.cpp, so its log proves no absence of warnings');
  }
  if (t.warnings.exitCode !== 0) failures.push(`warnings (exit ${t.warnings.exitCode}): ${t.warnings.lastLine}`);

  if (t.gate.exitCode !== 0 || !t.gate.lastLine.startsWith('GATE GREEN')) {
    failures.push(`gate (exit ${t.gate.exitCode}): ${t.gate.lastLine}`);
  } else if (!new RegExp(`\\b${TARGET} cases=[1-9]`).test(t.gate.lastLine)) {
    failures.push(`the gate ran no case: ${t.gate.lastLine}`);
  }
  for (const name of REQUIRED_CASES) {
    if (!t.gateCases.includes(name)) failures.push(`the gate did not run ${name}`);
  }

  if (t.fingerprint.exitCode !== 0) {
    failures.push(`${FINGERPRINT_CASE} (exit ${t.fingerprint.exitCode}): ${t.fingerprint.lastLine}`);
  }
  return failures;
}

/**
 * The verdict. trees.off and trees.on: { switchProblems, build } and, after a green build, { buildLog, warnings, gate,
 * gateCases, fingerprint }: buildLog the text of the log, gateCases the case names the shards were given, the steps as
 * { exitCode, lastLine }, exitCode null when killed. compare: such a step, null when a fingerprint is missing.
 * -> { passed, failures }
 */
export function judgeO13({ trees, compare }) {
  const failures = Object.entries(trees)
    .flatMap(([key, t]) => treeFailures(t).map((failure) => `${key.toUpperCase()} tree: ${failure}`));
  if (compare) {
    if (compare.exitCode !== 0) failures.push(`fingerprints OFF against ON (exit ${compare.exitCode}): ${compare.lastLine}`);
  } else if (Object.values(trees).every((t) => t.fingerprint?.exitCode === 0)) {
    failures.push('fingerprints OFF against ON: did not run');
  }
  return { passed: failures.length === 0, failures };
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

// Runs a command with its output in records/lane-o13/<name>.log -> runLogged's result, with wallS and lastLine.
function runStep(name, command, args, { env, guardMs = RUN_GUARD_MS } = {}) {
  const started = Date.now();
  const run = runLogged(command, args, `${OUT}/${name}.log`, { env, guardMs });
  const lines = fs.readFileSync(abs(run.log), 'utf8').split(/\r?\n/).filter((l) => l.trim() !== '');
  return { ...run, wallS: (Date.now() - started) / 1000, lastLine: lines.at(-1)?.trim() ?? '' };
}

// Steps 1 to 4 for one tree; fills its part of the record. The build log's text stays out of the record.
function runTree(key, t, base) {
  const { dir, shardLogs, fingerprintDir } = TREES[key];
  for (const folder of OBJECT_FOLDERS) {
    fs.rmSync(objectFolderPath(dir, folder), { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
  }
  t.build = runStep(`build-${key}`, CMAKE, buildArgs(key), { env: { ...process.env, _CL_: '/MP6' }, guardMs: BUILD_GUARD_MS });
  t.switchProblems = switchProblems(key, readCache(dir));
  if (t.build.exitCode !== 0) return;
  t.binaries = hashBinaries({ seraphisTests: binary(key) }).binaries;
  t.warnings = runStep(`warnings-${key}`, process.execPath, ['tools/check-build-warnings.js', t.build.log]);

  fs.rmSync(shardLogs, { recursive: true, force: true }); // no case list of an earlier run is read
  t.gate = runStep(`gate-${key}`, process.execPath, gateArgs(key, base));
  t.gateCases = shardCaseFiles(fs.existsSync(shardLogs) ? fs.readdirSync(shardLogs) : [])
    .flatMap((f) => caseNames(fs.readFileSync(path.join(shardLogs, f), 'utf8')));

  fs.rmSync(fingerprintDir, { recursive: true, force: true }); // no fingerprint of an earlier run is compared
  fs.mkdirSync(fingerprintDir, { recursive: true });
  t.fingerprint = runStep(`fingerprint-${key}`, process.execPath, fingerprintArgs(key),
    { env: { ...process.env, BLOCK_RATE_FINGERPRINT_DIR: fingerprintDir } });
}

// Steps 1 to 5; fills the record and returns the failures, empty when the lane passed.
function runLane(record, base) {
  for (const key of Object.keys(TREES)) {
    record.trees[key] = {};
    runTree(key, record.trees[key], base);
  }
  const { off, on } = record.trees;
  if (off.fingerprint?.exitCode === 0 && on.fingerprint?.exitCode === 0) {
    record.compare = runStep('compare', process.execPath, ['tools/compare-block-rate-fingerprints.js',
      `${TREES.off.fingerprintDir}/${FINGERPRINT_CSV}`, `${TREES.on.fingerprintDir}/${FINGERPRINT_CSV}`]);
  }
  const trees = Object.fromEntries(Object.entries(record.trees)
    .map(([key, t]) => [key, { ...t, buildLog: fs.readFileSync(abs(t.build.log), 'utf8') }]));
  return judgeO13({ trees, compare: record.compare }).failures;
}

/** The command line; returns the exit code. */
export function main(argv) {
  if (argv.length !== 0) {
    console.error(`lane-o13: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  let head;
  let base;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    const problems = Object.entries(TREES).flatMap(([key, { dir }]) => switchProblems(key, readCache(dir)));
    if (problems.length > 0) throw new Error(problems.join('; '));
    head = headCommit();
    base = phaseBase();
    requireCommittedSources();
  } catch (err) {
    console.log(`lane-o13: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base, filter: FILTER, trees: {}, compare: null,
  };
  let failures;
  try {
    failures = runLane(record, base);
  } catch (err) {
    failures = [err.message];
  }

  record.finishedAt = new Date().toISOString();
  record.failures = failures;
  record.passed = failures.length === 0;
  record.lastLine = record.passed
    ? `lane-o13: PASS OFF ${record.trees.off.gate.lastLine} | ON ${record.trees.on.gate.lastLine} | ${record.compare.lastLine}`
    : `lane-o13: FAIL ${failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
