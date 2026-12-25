// asan-lifecycle.mjs -- lane A11: the [presentation][lifecycle] cases of profundum_tests under MSVC AddressSanitizer
// (specs/krate-demo-phase11 tasks.md T046; plan §7.3 row SC-018, PD10; SC-018). Model: Phase 3's
// specs/krate-demo-phase3/evidence/asan-lifecycle.mjs. Run by the main loop after lane O11, nothing else running. Reads
// no stdin, asks nothing. Installs nothing: both install switches of build-asan are set OFF and checked.
//
// CLI: node specs/krate-demo-phase11/evidence/asan-lifecycle.mjs        (no arguments)
//
// Steps, in order; the first failing one ends the run:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; HEAD and the phase base
//     (records/start.md) readable;
//   1. configure build-asan (every time: it updates an existing cache) and check the cache lines that were set;
//   2. the generated profundum_tests project has debug info in Release: a Visual Studio tree of this repo has no
//      RelWithDebInfo, so the root CMakeLists.txt gives Release /Zi under ENABLE_ASAN;
//   3. the directory of the tree's cl.exe, which holds the ASan runtime, goes first on PATH for the build
//      (catch_discover_tests starts the executable) and for the runs;
//   4. one capped build of profundum_tests: -m:2, and _CL_=/MP6 because the SDK adds an unbounded /MP;
//   5. behind one test profile: the executable's own list of the cases the filter selects, then the same filter through
//      tools/run-gate.js. --base is the phase base, because the default scope starts at HEAD, which holds the phase;
//   6. the verdict (judgeAsan).
// Record: records/lane-a11/result.json, with configure.log, build.log and gate.log beside it. Shard logs: SHARD_LOGS.
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage, a busy machine or a missing input
// (nothing launched, nothing written).

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import {
  busyMachine, headCommit, makeProfile, phaseBase, RECORDS_DIR, removeProfile, REPO_ROOT, requireTool, seedUnchanged,
  sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase11/evidence/asan-lifecycle.mjs';
const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const TREE = 'build-asan';
const TARGET = 'profundum_tests';
const BIN = `${TREE}/bin/Release`;
const BINARY = `${BIN}/${TARGET}.exe`;
const PROJECT = `${TREE}/plugins/profundum/tests/${TARGET}.vcxproj`;
const ASAN_DLL = 'clang_rt.asan_dynamic-x86_64.dll';
const ASAN_REPORT = 'ERROR: AddressSanitizer';
const SHARD_LOGS = 'F:/tmp/gate/krate-demo-phase11-asan';
const OUT = `${RECORDS_DIR}/lane-a11`;
// Hang guards, not timing bars.
const BUILD_GUARD_MS = 180 * 60_000;
const GATE_GUARD_MS = 90 * 60_000;
const LISTING_GUARD_MS = 2 * 60_000;

// The switches this lane sets; the cache must hold each of them after the configure.
const SWITCHES = [
  ['ENABLE_ASAN', 'ON'],
  ['KRATE_PRESENTATION_API', 'ON'],
  ['VSTWORK_COPY_TO_VST3_FOLDER', 'OFF'],
  ['VSTWORK_INSTALL_PRESETS', 'OFF'],
  ['VSTWORK_BUILD_TESTS', 'ON'],
];
// The cases of SC-015, SC-016 and SC-017. Prefixes: a case may be split into several with a suffix.
const REQUIRED_CASES = [
  'Profundum_PresentationLifecycle',
  'Profundum_PresentationMenuOpenAtClose',
  'Profundum_PresentationDestroyDuringRequests',
];

export const FILTER = '[presentation][lifecycle]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]';
export const CONFIGURE_ARGS = ['-S', '.', '-B', TREE, '-G', 'Visual Studio 17 2022', '-A', 'x64',
  ...SWITCHES.map(([name, value]) => `-D${name}=${value}`)];
export const BUILD_ARGS = ['--build', TREE, '--config', 'Release', '--target', TARGET, '--', '-m:2', '/nr:false'];
export const gateArgs = (base) => ['tools/run-gate.js', '--share', '4', '--base', base, '--bin', BIN, '--filter', FILTER,
  '--out', SHARD_LOGS, TARGET];

const abs = (p) => path.resolve(REPO_ROOT, p);

/** The lines the configure must have left in CMakeCache.txt and that `cacheText` does not hold. */
export function missingCacheLines(cacheText) {
  const lines = new Set(cacheText.split(/\r?\n/).map((l) => l.trim()));
  return SWITCHES.map(([name, value]) => `${name}:BOOL=${value}`).filter((want) => !lines.has(want));
}

/** True when the project's Release|x64 compile settings write a program database (/Zi). */
export function releaseHasDebugInfo(vcxprojText) {
  const block = /<ItemDefinitionGroup Condition="'\$\(Configuration\)\|\$\(Platform\)'=='Release\|x64'">([\s\S]*?)<\/ItemDefinitionGroup>/
    .exec(vcxprojText);
  return block !== null && block[1].includes('<DebugInformationFormat>ProgramDatabase<');
}

/**
 * The verdict on the run. listed: the case names the executable lists for the filter; gateExit and gateLine: exit code
 * and last line of run-gate.js; logs: [{ name, text }], the shard logs; seedUnchanged: of the test profile.
 * -> { passed, failures, cases, reports: [{ log, line, text }] }, cases null when the gate line names no count.
 */
export function judgeAsan({ listed, gateExit, gateLine, logs, seedUnchanged: seedKept }) {
  const failures = [];
  for (const name of REQUIRED_CASES) {
    if (!listed.some((c) => c.startsWith(name))) failures.push(`the filter selects no ${name} case`);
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

// Runs a command with stdout and stderr in records/lane-a11/<name>.log.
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

// The environment of the build and the runs: the ASan runtime first on PATH, and no inherited ASAN_OPTIONS, which could
// send the reports to a file this lane does not read.
function asanEnv(runtimeDir) {
  const env = { ...process.env };
  const pathKey = Object.keys(env).find((k) => k.toUpperCase() === 'PATH') ?? 'PATH';
  env[pathKey] = `${runtimeDir}${path.delimiter}${env[pathKey] ?? ''}`;
  delete env.ASAN_OPTIONS;
  return env;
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
    record.gate = runLogged('gate', process.execPath, gateArgs(base), profile.env, GATE_GUARD_MS);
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
  record.configure = runLogged('configure', CMAKE, CONFIGURE_ARGS, process.env, BUILD_GUARD_MS);
  if (record.configure.exitCode !== 0) return [`configure (exit ${record.configure.exitCode}, see ${record.configure.log})`];
  const missing = missingCacheLines(fs.readFileSync(abs(`${TREE}/CMakeCache.txt`), 'utf8'));
  if (missing.length > 0) return [`${TREE}/CMakeCache.txt lacks ${missing.join(', ')}`];
  if (!releaseHasDebugInfo(fs.readFileSync(abs(PROJECT), 'utf8'))) return [`${PROJECT}: Release|x64 has no /Zi`];

  const env = asanEnv(asanRuntimeDir());
  record.build = runLogged('build', CMAKE, BUILD_ARGS, { ...env, _CL_: '/MP6' }, BUILD_GUARD_MS);
  if (record.build.exitCode !== 0) return [`build (exit ${record.build.exitCode}, see ${record.build.log})`];
  record.binary = { path: BINARY, sha256: sha256File(abs(BINARY)) };

  return runCases(record, env, base);
}

function main(argv) {
  if (argv.length !== 0) {
    console.error(`lane-a11: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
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
    console.log(`lane-a11: refused: ${err.message}`);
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
    ? `lane-a11: PASS ${record.cases} cases, 0 AddressSanitizer reports in ${record.shardLogs.count} shard logs`
    : `lane-a11: FAIL ${failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
