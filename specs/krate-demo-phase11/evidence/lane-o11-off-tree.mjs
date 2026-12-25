// lane-o11-off-tree.mjs -- lane O11: with KRATE_PRESENTATION_API OFF, Profundum builds without a warning, passes its suite
// and sounds like the ON build (specs/krate-demo-phase11 tasks.md T047; plan §7.3; SC-022 OFF half, SC-023, SC-025 OFF
// log). Run by the main loop at close, first of the lanes, on the committed phase, nothing else running. Builds a test
// executable only, no plugin bundle, so it installs nothing although the OFF tree's install switches are ON. Reads no
// stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase11/evidence/lane-o11-off-tree.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; HEAD and the phase base
//     (records/start.md) readable; SOURCE_PATHS committed; the OFF tree's cache does not say ON, the ON tree's does; the ON
//     tree's profundum_tests (built by the closing gate) is not older than a C++ file the phase changed;
//   1. one capped build of profundum_tests in build/windows-x64-release, never an explicit configure (MSBuild's own
//      regeneration adds the option, OFF). Profundum's object folders are removed first: MSBuild prints a warning only in
//      the run that compiles the file, so an incremental log would prove nothing. _CL_=/MP6 because the SDK adds an
//      unbounded /MP;
//   2. tools/check-build-warnings.js on the build log;
//   3. behind one test profile: SC-022's gate over the OFF tree. --base is the phase base, because the default scope starts
//      at HEAD, which holds the phase;
//   4. behind the same profile: the hidden fingerprint case by name in the OFF tree, then in the ON tree, each into a
//      scratch folder of its own;
//   5. tools/compare-block-rate-fingerprints.js <off.csv> <on.csv>; it compares with tolerances;
//   6. the verdict (judgeOffTree). A failed build ends the run; after that every step runs, so one run names every red.
// Record: records/lane-o11/result.json, with one log per step beside it. Shard logs: SHARD_LOGS.
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage, a busy machine, uncommitted sources or a
// missing or stale input (nothing launched, nothing written).

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import {
  busyMachine, headCommit, makeProfile, PHASE_TREE, phaseBase, RECORDS_DIR, removeProfile, REPO_ROOT, requireTool,
  seedUnchanged, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase11/evidence/lane-o11-off-tree.mjs';
const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const TARGET = 'profundum_tests';
const OFF_TREE = 'build/windows-x64-release';
const ON_TREE = PHASE_TREE;
const OBJECT_DIRS = ['plugins/profundum/profundum_core.dir/Release', 'plugins/profundum/tests/profundum_tests.dir/Release'];
const SOURCE_PATHS = ['plugins', 'dsp', 'cmake', 'tests', 'tools', 'CMakeLists.txt'];
const FINGERPRINT_CASE = 'Profundum_BlockRate_ReferenceFingerprint';
const FINGERPRINT_DIRS = { off: 'F:/tmp/krate-demo-phase11/fingerprint-off', on: 'F:/tmp/krate-demo-phase11/fingerprint-on' };
const FINGERPRINT_CSV = 'profundum-fingerprint.csv'; // <plugin>-fingerprint.csv, tests/test_helpers/block_rate_probe.h
const SHARD_LOGS = 'F:/tmp/gate/krate-demo-phase11-off';
const OUT = `${RECORDS_DIR}/lane-o11`;
// Hang guards, not timing bars.
const BUILD_GUARD_MS = 180 * 60_000;
const RUN_GUARD_MS = 90 * 60_000;

// The cases SC-022 names. Profundum_PresetStatePaths is the one that calls checkPresetStatePaths
// (plugins/profundum/tests/integration/preset_state_paths_test.cpp).
const REQUIRED_CASES = [
  'Profundum_PresetStatePaths',
  'Profundum_ProcessAllocatesNothing',
  'Profundum_CommittedPresetTreeMatches',
];

export const FILTER = '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]';
export const BUILD_ARGS = ['--build', OFF_TREE, '--config', 'Release', '--target', TARGET, '--', '-m:2', '/nr:false'];
export const gateArgs = (base) => ['tools/run-gate.js', '--share', '4', '--base', base, '--bin', `${OFF_TREE}/bin/Release`,
  '--filter', FILTER, '--out', SHARD_LOGS, TARGET];

const abs = (p) => path.resolve(REPO_ROOT, p);
const binary = (tree) => `${tree}/bin/Release/${TARGET}.exe`;
const readCache = (tree) => fs.readFileSync(abs(`${tree}/CMakeCache.txt`), 'utf8');
const optionIs = (cacheText, value) => new RegExp(`^KRATE_PRESENTATION_API:BOOL=${value}\\s*$`, 'm').test(cacheText);

/** The case names in one of run-gate.js's case files: one name per line, quoted, with \ before each of \ " and comma. */
export function caseNames(text) {
  return text.split(/\r?\n/).filter((l) => l !== '').map((l) => l.slice(1, -1).replace(/\\(.)/g, '$1'));
}

/**
 * The verdict on a run whose build succeeded. buildLog and offCache: the texts of the build log and of the OFF tree's
 * CMakeCache.txt after the build; *Exit and *Line: exit code and last line of a step, exit null when it was killed or did
 * not run; gateCases: the case names the gate dealt to its shards; seedUnchanged: of the test profile.
 * -> { passed, failures }
 */
export function judgeOffTree({
  buildLog, warningsExit, warningsLine, offCache, gateExit, gateLine, gateCases, fingerprintExits, compareExit, compareLine,
  seedUnchanged: seedKept,
}) {
  const failures = [];
  if (!/^\s*controller\.cpp\s*$/m.test(buildLog)) {
    failures.push('the build did not compile controller.cpp, so its log proves no absence of warnings');
  }
  if (warningsExit !== 0) failures.push(`warnings (exit ${warningsExit}): ${warningsLine}`);
  if (!optionIs(offCache, 'OFF')) failures.push(`${OFF_TREE}/CMakeCache.txt lacks KRATE_PRESENTATION_API:BOOL=OFF`);

  if (gateExit !== 0 || !gateLine.startsWith('GATE GREEN')) failures.push(`gate (exit ${gateExit}): ${gateLine}`);
  for (const name of REQUIRED_CASES) {
    if (!gateCases.includes(name)) failures.push(`the gate did not run ${name}`);
  }

  for (const [tree, exit] of Object.entries(fingerprintExits)) {
    if (exit !== 0) failures.push(`${FINGERPRINT_CASE} in the ${tree.toUpperCase()} tree (exit ${exit})`);
  }
  if (compareExit !== 0) failures.push(`fingerprints OFF against ON (exit ${compareExit}): ${compareLine}`);

  if (!seedKept) failures.push('settings: the seeded update_state.json changed (an update check ran)');
  return { passed: failures.length === 0, failures };
}

function gitLines(args) {
  const r = spawnSync('git', args, { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
  if (r.error || r.status !== 0) throw new Error(`git ${args[0]} failed: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout.split('\n').filter((l) => l !== '');
}

// Throws unless both trees and the sources are what the lane compares: the committed phase, OFF and ON.
function checkInputs(base) {
  const dirty = gitLines(['status', '--porcelain', '--', ...SOURCE_PATHS]);
  if (dirty.length > 0) throw new Error(`commit first, ${dirty.length} uncommitted path(s): ${dirty.slice(0, 10).join(', ')}`);
  if (optionIs(readCache(OFF_TREE), 'ON')) throw new Error(`${OFF_TREE} is configured with KRATE_PRESENTATION_API=ON`);
  if (!optionIs(readCache(ON_TREE), 'ON')) throw new Error(`${ON_TREE} is not configured with KRATE_PRESENTATION_API=ON`);

  const built = fs.statSync(abs(binary(ON_TREE))).mtimeMs;
  const newer = gitLines(['diff', '--name-only', '--diff-filter=d', base, '--', 'plugins', 'dsp', 'tests'])
    .filter((f) => /\.(cpp|h)$/.test(f) && fs.statSync(abs(f)).mtimeMs > built);
  if (newer.length > 0) {
    throw new Error(`${binary(ON_TREE)} is older than ${newer.slice(0, 10).join(', ')}: build ${TARGET} in ${ON_TREE} first`);
  }
}

// Runs a command with stdout and stderr in records/lane-o11/<name>.log.
// -> { command, exitCode, error, wallS, log, lastLine }
function runLogged(name, command, args, env, timeout) {
  const log = `${OUT}/${name}.log`;
  console.log(`${name}: ${log}`);
  const started = Date.now();
  const fd = fs.openSync(abs(log), 'w');
  const r = spawnSync(command, args, { cwd: REPO_ROOT, env, stdio: ['ignore', fd, fd], windowsHide: true, timeout });
  fs.closeSync(fd);
  const lines = fs.readFileSync(abs(log), 'utf8').split(/\r?\n/).filter((l) => l.trim() !== '');
  return {
    command: [command, ...args].join(' '),
    exitCode: r.status,
    error: r.error?.message ?? null,
    wallS: (Date.now() - started) / 1000,
    log,
    lastLine: lines.at(-1)?.trim() ?? '',
  };
}

// The fingerprint case of one tree, into a folder of its own.
function runFingerprint(key, tree, env) {
  const dir = FINGERPRINT_DIRS[key];
  fs.rmSync(dir, { recursive: true, force: true });
  fs.mkdirSync(dir, { recursive: true });
  return runLogged(`fingerprint-${key}`, abs(binary(tree)), [FINGERPRINT_CASE],
    { ...env, BLOCK_RATE_FINGERPRINT_DIR: dir }, RUN_GUARD_MS);
}

// Steps 3 and 4, behind one profile; fills the record.
function runCases(record, base) {
  const profile = makeProfile();
  try {
    fs.rmSync(SHARD_LOGS, { recursive: true, force: true }); // no case file of an earlier run is read
    record.gate = runLogged('gate', process.execPath, gateArgs(base), profile.env, RUN_GUARD_MS);
    record.fingerprints = {
      off: runFingerprint('off', OFF_TREE, profile.env),
      on: runFingerprint('on', ON_TREE, profile.env),
    };
    record.seedUnchanged = seedUnchanged(profile);
  } finally {
    removeProfile(profile);
  }
}

// Steps 1 to 6; fills the record and returns the failures, empty when the lane passed.
function runLane(record, base) {
  for (const dir of OBJECT_DIRS) {
    fs.rmSync(abs(`${OFF_TREE}/${dir}`), { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
  }
  record.build = runLogged('build', CMAKE, BUILD_ARGS, { ...process.env, _CL_: '/MP6' }, BUILD_GUARD_MS);
  if (record.build.exitCode !== 0) return [`build (exit ${record.build.exitCode}, see ${record.build.log})`];
  record.binaries = Object.fromEntries([['off', OFF_TREE], ['on', ON_TREE]]
    .map(([key, tree]) => [key, { path: binary(tree), sha256: sha256File(abs(binary(tree))) }]));
  record.warnings = runLogged('warnings', process.execPath, ['tools/check-build-warnings.js', record.build.log],
    process.env, RUN_GUARD_MS);

  runCases(record, base);
  record.compare = runLogged('compare', process.execPath, ['tools/compare-block-rate-fingerprints.js',
    `${FINGERPRINT_DIRS.off}/${FINGERPRINT_CSV}`, `${FINGERPRINT_DIRS.on}/${FINGERPRINT_CSV}`], process.env, RUN_GUARD_MS);

  // One list per pass of the gate: <exe>-all.cases and <exe>-wallclock-all.cases.
  const lists = (fs.existsSync(SHARD_LOGS) ? fs.readdirSync(SHARD_LOGS) : []).filter((f) => f.endsWith('-all.cases'));
  return judgeOffTree({
    buildLog: fs.readFileSync(abs(record.build.log), 'utf8'),
    warningsExit: record.warnings.exitCode,
    warningsLine: record.warnings.lastLine,
    offCache: readCache(OFF_TREE),
    gateExit: record.gate.exitCode,
    gateLine: record.gate.lastLine,
    gateCases: lists.flatMap((f) => caseNames(fs.readFileSync(path.join(SHARD_LOGS, f), 'utf8'))),
    fingerprintExits: { off: record.fingerprints.off.exitCode, on: record.fingerprints.on.exitCode },
    compareExit: record.compare.exitCode,
    compareLine: record.compare.lastLine,
    seedUnchanged: record.seedUnchanged,
  }).failures;
}

function main(argv) {
  if (argv.length !== 0) {
    console.error(`lane-o11: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  let head;
  let base;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    head = headCommit();
    base = phaseBase();
    checkInputs(base);
  } catch (err) {
    console.log(`lane-o11: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const record = { script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base, filter: FILTER };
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
    ? `lane-o11: PASS ${record.gate.lastLine} | ${record.compare.lastLine}`
    : `lane-o11: FAIL ${failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
