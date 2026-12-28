// lane-a13-asan.mjs -- lane A13: the [presentation][lifecycle] cases of seraphis_tests under MSVC AddressSanitizer
// (specs/krate-demo-phase13 tasks.md T045; plan §10 row A13, PD10; SC-028's second half). Model: Phase 11's
// specs/krate-demo-phase11/evidence/asan-lifecycle.mjs, whose configure arguments, filter and tree checks are imported.
// Run by the main loop, nothing else running; never by an agent. Reads no stdin, asks nothing. Installs nothing: both
// install switches of build-asan are set OFF and checked before the build.
//
// CLI: node specs/krate-demo-phase13/evidence/lane-a13-asan.mjs        (no arguments)
//
// Steps, in order; the first failing one ends the run:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; HEAD and the phase base
//     (records/start.md) readable;
//   1. configure build-asan (every time: it updates an existing cache) and check the cache lines that were set;
//   2. the generated seraphis_tests project has debug info in Release: a Visual Studio tree of this repo has no
//      RelWithDebInfo, so the root CMakeLists.txt gives Release /Zi under ENABLE_ASAN;
//   3. the directory of the tree's cl.exe, which holds the ASan runtime, goes first on PATH for the build
//      (catch_discover_tests starts the executable) and for the runs;
//   4. one capped build of seraphis_tests: -m:2, and _CL_=/MP6 because the SDK adds an unbounded /MP;
//   5. behind one test profile: the executable's own list of the cases the filter selects, then the same filter through
//      tools/run-gate.js. --base is the phase base, because the default scope starts at HEAD, which holds the phase;
//   6. the verdict (judgeAsan).
// Record: records/lane-a13/result.json, with configure.log, build.log and gate.log beside it. Shard logs: SHARD_LOGS.
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage, a busy machine or a missing input
// (nothing launched, nothing written).

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import {
  CONFIGURE_ARGS, FILTER, missingCacheLines, releaseHasDebugInfo,
} from '../../krate-demo-phase11/evidence/asan-lifecycle.mjs';
import { abs, CMAKE, readCache, runLogged } from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import {
  busyMachine, headCommit, phaseBase, RECORDS_DIR, REPO_ROOT, requireTool, sha256File, writeJson,
} from './lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from './test-profile.mjs';

export { CONFIGURE_ARGS, FILTER, missingCacheLines, releaseHasDebugInfo };

const SCRIPT = 'specs/krate-demo-phase13/evidence/lane-a13-asan.mjs';
const TREE = 'build-asan'; // the tree of CONFIGURE_ARGS
const TARGET = 'seraphis_tests';
const BIN = `${TREE}/bin/Release`;
const BINARY = `${BIN}/${TARGET}.exe`;
const PROJECT = `${TREE}/plugins/seraphis/tests/${TARGET}.vcxproj`;
const ASAN_DLL = 'clang_rt.asan_dynamic-x86_64.dll';
const ASAN_REPORT = 'ERROR: AddressSanitizer';
const SHARD_LOGS = 'F:/tmp/gate/krate-demo-phase13-asan';
const OUT = `${RECORDS_DIR}/lane-a13`;
// Hang guards, not timing bars.
const BUILD_GUARD_MS = 180 * 60_000;
const GATE_GUARD_MS = 90 * 60_000;
const LISTING_GUARD_MS = 2 * 60_000;

// The cases of SC-026, SC-028 and SC-027, and the nested case of SC-018. A case may be split into <name>_<suffix>.
const REQUIRED_CASES = [
  'Seraphis_PresentationLifecycle',
  'Seraphis_PresentationDestroyDuringRequests',
  'Seraphis_PresentationTwoEditors',
  'Seraphis_PresentationPresetBrowserNested',
];

export const BUILD_ARGS = ['--build', TREE, '--config', 'Release', '--target', TARGET, '--', '-m:2', '/nr:false'];
export const gateArgs = (base) => ['tools/run-gate.js', '--share', '4', '--base', base, '--bin', BIN, '--filter', FILTER,
  '--out', SHARD_LOGS, TARGET];

/**
 * The verdict on the run. listed: the case names the executable lists for the filter; gateExit and gateLine: exit code
 * and last line of run-gate.js; logs: [{ name, text }], the shard logs; seedUnchanged: of the test profile.
 * -> { passed, failures, cases, reports: [{ log, line, text }] }, cases null when the gate line names no count.
 * Not Phase 11's function: that one holds Profundum's target and cases as constants.
 */
export function judgeAsan({ listed, gateExit, gateLine, logs, seedUnchanged: seedKept }) {
  const failures = [];
  for (const name of REQUIRED_CASES) {
    if (!listed.some((c) => c === name || c.startsWith(`${name}_`))) failures.push(`the filter selects no ${name} case`);
  }

  const count = new RegExp(`\\b${TARGET} cases=(\\d+)`).exec(gateLine);
  const cases = count ? Number(count[1]) : null;
  if (gateExit !== 0 || !gateLine.startsWith('GATE GREEN')) {
    failures.push(`gate (exit ${gateExit}): ${gateLine}`);
  } else if (cases === null) {
    failures.push(`the gate ran no case: ${gateLine}`);
  } else if (cases !== listed.length) {
    failures.push(`the gate ran ${cases} case(s), the executable lists ${listed.length}`);
  }

  const reports = logs.flatMap(({ name, text }) => text.split(/\r?\n/)
    .map((line, i) => ({ log: name, line: i + 1, text: line.trim() }))
    .filter((l) => l.text.includes(ASAN_REPORT)));
  if (logs.length === 0) failures.push('no shard log to search');
  if (reports.length > 0) {
    failures.push(`${reports.length} "${ASAN_REPORT}" line(s), the first at ${reports[0].log}:${reports[0].line}`);
  }

  if (!seedKept) failures.push('settings: the seeded update_state.json changed (an update check ran)');
  return { passed: failures.length === 0, failures, cases, reports };
}

/**
 * The environment of the build and the runs, from a copy of baseEnv: the ASan runtime first on PATH, and no inherited
 * ASAN_OPTIONS, which could send the reports to a file this lane does not read.
 */
export function asanEnv(runtimeDir, baseEnv = process.env) {
  const env = { ...baseEnv };
  const pathKey = Object.keys(env).find((k) => k.toUpperCase() === 'PATH') ?? 'PATH';
  env[pathKey] = `${runtimeDir}${path.delimiter}${env[pathKey] ?? ''}`;
  delete env.ASAN_OPTIONS;
  return env;
}

// Runs a command with its output in records/lane-a13/<name>.log -> runLogged's result, with wallS and lastLine.
function runStep(name, command, args, env, guardMs) {
  const started = Date.now();
  const run = runLogged(command, args, `${OUT}/${name}.log`, { env, guardMs });
  const lines = fs.readFileSync(abs(run.log), 'utf8').split(/\r?\n/).filter((l) => l.trim() !== '');
  return { ...run, wallS: (Date.now() - started) / 1000, lastLine: lines.at(-1)?.trim() ?? '' };
}

// The directory of the cl.exe the tree was configured with; throws when the ASan runtime is not in it.
function asanRuntimeDir() {
  const root = abs(`${TREE}/CMakeFiles`);
  const file = fs.readdirSync(root).map((d) => path.join(root, d, 'CMakeCXXCompiler.cmake')).find((f) => fs.existsSync(f));
  const compiler = file && /^set\(CMAKE_CXX_COMPILER "([^"]+)"\)/m.exec(fs.readFileSync(file, 'utf8'))?.[1];
  if (!compiler) throw new Error(`no CMAKE_CXX_COMPILER under ${TREE}/CMakeFiles`);
  const dir = path.dirname(path.resolve(compiler));
  if (!fs.existsSync(path.join(dir, ASAN_DLL))) throw new Error(`${path.join(dir, ASAN_DLL)} missing`);
  return dir;
}

// Steps 5 and 6, behind one profile; fills the record and returns the failures.
function runCases(record, env, base) {
  const profile = makeProfile({ baseEnv: env });
  try {
    const listing = spawnSync(abs(BINARY), [FILTER, '--list-tests', '--verbosity', 'quiet', '--order', 'decl'],
      { cwd: REPO_ROOT, env: profile.env, encoding: 'utf8', windowsHide: true, timeout: LISTING_GUARD_MS });
    if (listing.status !== 0) {
      return [`listing (exit ${listing.status}): ${listing.error?.message ?? listing.stderr.trim()}`];
    }
    record.listed = listing.stdout.split(/\r?\n/).map((l) => l.trim()).filter((l) => l !== '');

    fs.rmSync(SHARD_LOGS, { recursive: true, force: true }); // no shard log of an earlier run is searched
    record.gate = runStep('gate', process.execPath, gateArgs(base), profile.env, GATE_GUARD_MS);
    record.seedUnchanged = seedUnchanged(profile);

    const logs = (fs.existsSync(SHARD_LOGS) ? fs.readdirSync(SHARD_LOGS) : []).filter((f) => f.endsWith('.log')).sort()
      .map((name) => ({ name, text: fs.readFileSync(path.join(SHARD_LOGS, name), 'utf8') }));
    const verdict = judgeAsan({
      listed: record.listed,
      gateExit: record.gate.exitCode,
      gateLine: record.gate.lastLine,
      logs,
      seedUnchanged: record.seedUnchanged,
    });
    record.shardLogs = { dir: SHARD_LOGS, count: logs.length };
    record.cases = verdict.cases;
    record.reports = verdict.reports;
    return verdict.failures;
  } finally {
    removeProfile(profile);
  }
}

// Steps 1 to 6; fills the record and returns the failures, empty when the lane passed.
function runLane(record, base) {
  record.configure = runStep('configure', CMAKE, CONFIGURE_ARGS, process.env, BUILD_GUARD_MS);
  if (record.configure.exitCode !== 0) return [`configure (exit ${record.configure.exitCode}, see ${record.configure.log})`];
  const missing = missingCacheLines(readCache(TREE));
  if (missing.length > 0) return [`${TREE}/CMakeCache.txt lacks ${missing.join(', ')}`];
  if (!releaseHasDebugInfo(fs.readFileSync(abs(PROJECT), 'utf8'))) return [`${PROJECT}: Release|x64 has no /Zi`];

  const env = asanEnv(asanRuntimeDir());
  record.build = runStep('build', CMAKE, BUILD_ARGS, { ...env, _CL_: '/MP6' }, BUILD_GUARD_MS);
  if (record.build.exitCode !== 0) return [`build (exit ${record.build.exitCode}, see ${record.build.log})`];
  record.binary = { path: BINARY, sha256: sha256File(abs(BINARY)) };

  return runCases(record, env, base);
}

function main(argv) {
  if (argv.length !== 0) {
    console.error(`lane-a13: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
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
  } catch (err) {
    console.log(`lane-a13: refused: ${err.message}`);
    return 2;
  }

  // Before the old record is deleted: it is a tracked file, so deleting it is a tracked change.
  const status = spawnSync('git', ['status', '--porcelain', '--untracked-files=no'],
    { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const record = {
    script: SCRIPT,
    startedAt: new Date().toISOString(),
    head,
    phaseBase: base,
    trackedChanges: status.status === 0 ? status.stdout !== '' : null, // true: the build is not of HEAD alone
    filter: FILTER,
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
    ? `lane-a13: PASS ${record.cases} cases, 0 AddressSanitizer reports in ${record.shardLogs.count} shard logs`
    : `lane-a13: FAIL ${failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
