// lane-a17-asan.mjs -- lane A17: the presentation lifecycle and conformance cases of Profundum, Seraphis and the Krate
// Demo fixture under MSVC AddressSanitizer (specs/krate-demo-phase17 tasks.md T046; plan §10 "A17", §11; SC-016).
// Models: specs/krate-demo-phase13/evidence/lane-a13-asan.mjs and Phase 11's asan-lifecycle.mjs.
// Run by the main loop, nothing else running; never by an agent. Reads no stdin, asks nothing. Installs nothing: both
// install switches of build-asan are set OFF, read back before the build and read again after it.
//
// CLI: node specs/krate-demo-phase17/evidence/lane-a17-asan.mjs        (no arguments)
//
// Steps, in order; the first failing one ends the run:
//   preconditions, before anything is launched or written: the machine is idle; no uncommitted source file (lane B17
//     needs this record to be of HEAD); CMake answers; HEAD and the phase base (records/start.md) readable;
//   1. configure build-asan (every time: it updates an existing cache) and read the switches back;
//   2. the three generated test projects have debug info in Release: a Visual Studio tree of this repo has no
//      RelWithDebInfo, so the root CMakeLists.txt gives Release /Zi under ENABLE_ASAN;
//   3. the directory of the tree's cl.exe, which holds the ASan runtime, goes first on PATH for the build
//      (catch_discover_tests starts the executables) and for the runs;
//   4. one capped build of the three test executables: -m:2, and _CL_=/MP6 because the SDK adds an unbounded /MP;
//      then the switches again;
//   5. behind one test profile: each executable's own list of the cases its filter selects, then all of them through one
//      run of tools/run-gate.js. --base is the phase base, because the default scope starts at HEAD, which holds the
//      phase;
//   6. the verdict (judgeAsan).
// Record: records/lane-a17/result.json, with configure.log, build.log and gate.log beside it. Shard logs: SHARD_LOGS.
//
// Exit codes: 0 passed; 1 a check failed; 2 refused: usage, a busy machine, uncommitted code or a missing input (nothing
// launched, nothing written), or a switch of the tree with another value than configured, before or after the build (the
// record then says "passed": false). The last line names the reason.

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, busyMachine, cacheValue, cappedBuild, CMAKE, hashBinaries, headCommit, phaseBase, readCache, RECORDS_DIR,
  REPO_ROOT, requireCommittedSources, requireTool, runLogged, SCRATCH_DIR, writeJson,
} from './lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = 'specs/krate-demo-phase17/evidence/lane-a17-asan.mjs';
const TREE = 'build-asan';
const BIN = `${TREE}/bin/Release`;
const PROJECT_FOLDERS = {
  profundum_tests: 'plugins/profundum/tests',
  seraphis_tests: 'plugins/seraphis/tests',
  krate_demo_fixture_tests: 'apps/krate-demo/fixture-plugin/tests',
};
const TARGETS = Object.keys(PROJECT_FOLDERS);
const ASAN_DLL = 'clang_rt.asan_dynamic-x86_64.dll';
const ASAN_REPORT = 'ERROR: AddressSanitizer';
const SHARD_LOGS = `${SCRATCH_DIR}/lane-a17-shards`;
const OUT = `${RECORDS_DIR}/lane-a17`;
const LISTING_GUARD_MS = 2 * 60_000; // a hang guard, not a timing bar

// The switches this lane sets; the cache must hold each of them after the configure and after the build.
const SWITCHES = [
  ['ENABLE_ASAN', 'ON'],
  ['KRATE_PRESENTATION_API', 'ON'],
  ['VSTWORK_COPY_TO_VST3_FOLDER', 'OFF'],
  ['VSTWORK_INSTALL_PRESETS', 'OFF'],
  ['VSTWORK_BUILD_TESTS', 'ON'],
];
export const CONFIGURE_ARGS = ['-S', '.', '-B', TREE, '-G', 'Visual Studio 17 2022', '-A', 'x64',
  ...SWITCHES.map(([name, value]) => `-D${name}=${value}`)];

// The exclusions are per term: Catch2 applies a tag only within its own comma (OR) term.
const terms = (...selections) => selections
  .map((s) => `${s}~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]`).join(',');
const PLUGIN_FILTER = terms('[presentation][lifecycle]', '[presentation][conformance]');
// The fixture's conformance case goes by name: its seeded negatives carry the same tags. The name is quoted, because in a
// bare one Catch2 takes the "~" that follows as part of the name (catch_test_spec_parser.cpp, processNameChar).
export const FILTERS = {
  profundum_tests: PLUGIN_FILTER,
  seraphis_tests: PLUGIN_FILTER,
  krate_demo_fixture_tests: terms('[krate-demo][lifecycle]', '"KrateDemoFixture_PresentationConformance"'),
};
const SEEDED_NEGATIVE = 'KrateDemoFixture_ConformanceNegatives_';

// What the filters must select at least; a case that was renamed or lost its tag is red.
export const REQUIRED_CASES = {
  profundum_tests: [
    'Profundum_PresentationLifecycle',
    'Profundum_PresentationMenuOpenAtClose',
    'Profundum_PresentationDestroyDuringRequests',
    'Profundum_PresentationQueuedAfterClose',
    'Profundum_PresentationTwoEditors',
    'Profundum_PresentationConformance',
  ],
  seraphis_tests: [
    'Seraphis_PresentationLifecycle',
    'Seraphis_PresentationDestroyDuringRequests',
    'Seraphis_PresentationTwoEditors',
    'Seraphis_PresentationPresetBrowserNested',
    'Seraphis_PresentationConformance',
  ],
  krate_demo_fixture_tests: [
    'KrateDemoFixture_EditorUnavailable',
    'KrateDemoFixture_EditorDestructionCancels',
    'KrateDemoFixture_OperationIdsAcrossEditors',
    'KrateDemoFixture_ShutdownResolves',
    'KrateDemoFixture_StateRestorationRoundTrip',
    'KrateDemoFixture_DestroyDuringRequests',
    'KrateDemoFixture_PresentationConformance',
  ],
};

// One gate over the three executables, so that they share the worker pool: its filter is every term of FILTERS once. A
// case that a term of another executable selected would make the count differ from the listing.
export const gateArgs = (base) => ['tools/run-gate.js', '--share', '4', '--base', base, '--bin', BIN,
  '--filter', [...new Set(Object.values(FILTERS).flatMap((f) => f.split(',')))].join(','), '--out', SHARD_LOGS, ...TARGETS];

/** A precondition of the tree does not hold: exit 2, not a failed check. */
class Refusal extends Error {}

/** The switches of the CMakeCache.txt text that do not hold what the configure set, one line each. */
export function treeProblems(cacheText) {
  return SWITCHES.flatMap(([name, want]) => {
    try {
      const value = cacheValue(cacheText, name);
      return value === want ? [] : [`${name} is ${value === '' ? 'empty' : value}, required is ${want}`];
    } catch (err) {
      return [`${err.message}, required is ${want}`];
    }
  });
}

function requireTree(when, cacheText) {
  const problems = treeProblems(cacheText);
  if (problems.length > 0) throw new Refusal(`after the ${when}, ${TREE}/CMakeCache.txt: ${problems.join(', ')}`);
}

/** True when the project's Release|x64 compile settings write a program database (/Zi). */
export function releaseHasDebugInfo(vcxprojText) {
  const block = /<ItemDefinitionGroup Condition="'\$\(Configuration\)\|\$\(Platform\)'=='Release\|x64'">([\s\S]*?)<\/ItemDefinitionGroup>/
    .exec(vcxprojText);
  return block !== null && block[1].includes('<DebugInformationFormat>ProgramDatabase<');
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

/**
 * The verdict on the run. listed: { target: [case name] } as each executable lists its filter; gate: { exitCode,
 * lastLine } of run-gate.js; logs: [{ name, text }], the shard logs; seedUnchanged: of the test profile.
 * -> { failures, cases, reports: [{ log, line, text }] }; cases is the number the gate ran.
 */
export function judgeAsan({ listed, gate, logs, seedUnchanged: seedsKept }) {
  const failures = [];
  for (const target of TARGETS) {
    for (const name of REQUIRED_CASES[target]) {
      if (!listed[target].includes(name)) failures.push(`${target}: the filter selects no ${name}`);
    }
    const negatives = listed[target].filter((name) => name.startsWith(SEEDED_NEGATIVE));
    if (negatives.length > 0) failures.push(`${target}: the filter selects a seeded negative: ${negatives.join(', ')}`);
  }

  let cases = 0;
  if (gate.exitCode !== 0 || !gate.lastLine.startsWith('GATE GREEN')) {
    failures.push(`gate (exit ${gate.exitCode}): ${gate.lastLine}`);
  } else {
    for (const target of TARGETS) {
      const count = new RegExp(`\\b${target} cases=(\\d+)`).exec(gate.lastLine);
      if (!count) {
        failures.push(`${target}: the gate ran no case: ${gate.lastLine}`);
        continue;
      }
      cases += Number(count[1]);
      if (Number(count[1]) !== listed[target].length) {
        failures.push(`${target}: the gate ran ${count[1]} case(s), the executable lists ${listed[target].length}`);
      }
    }
  }

  const reports = logs.flatMap(({ name, text }) => text.split(/\r?\n/)
    .map((line, i) => ({ log: name, line: i + 1, text: line.trim() }))
    .filter((l) => l.text.includes(ASAN_REPORT)));
  if (logs.length === 0) failures.push('no shard log to search');
  if (reports.length > 0) {
    failures.push(`${reports.length} "${ASAN_REPORT}" line(s), the first at ${reports[0].log}:${reports[0].line}`);
  }

  if (!seedsKept) failures.push('settings: a seeded update_state.json changed (an update check ran)');
  return { failures, cases, reports };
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

function listCases(target, env) {
  const r = spawnSync(abs(`${BIN}/${target}.exe`), [FILTERS[target], '--list-tests', '--verbosity', 'quiet', '--order', 'decl'],
    { cwd: REPO_ROOT, env, encoding: 'utf8', windowsHide: true, timeout: LISTING_GUARD_MS });
  if (r.status !== 0) throw new Error(`${target}: listing (exit ${r.status}): ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout.split(/\r?\n/).map((l) => l.trim()).filter((l) => l !== '');
}

// Step 5, behind one profile. -> judgeAsan's argument.
function runCases(env, base) {
  const profile = makeProfile({ baseEnv: env });
  try {
    const listed = Object.fromEntries(TARGETS.map((target) => [target, listCases(target, profile.env)]));
    fs.rmSync(SHARD_LOGS, { recursive: true, force: true }); // no shard log of an earlier run is searched
    const gate = runLogged(process.execPath, gateArgs(base), `${OUT}/gate.log`, { env: profile.env });
    const logs = (fs.existsSync(SHARD_LOGS) ? fs.readdirSync(SHARD_LOGS) : []).filter((f) => f.endsWith('.log')).sort()
      .map((name) => ({ name, text: fs.readFileSync(path.join(SHARD_LOGS, name), 'utf8') }));
    return { listed, gate, logs, seedUnchanged: seedUnchanged(profile) };
  } finally {
    removeProfile(profile);
  }
}

// Everything main() does outside this process or on disk; the tests plant their own.
const STEPS = {
  busy: () => busyMachine(),
  committed: () => requireCommittedSources(),
  cmake: () => requireTool('cmake', [CMAKE, '--version'], 'cmake version'),
  head: headCommit,
  base: () => phaseBase(),
  clearRecord: () => fs.rmSync(abs(OUT), { recursive: true, force: true }),
  configure: () => runLogged(CMAKE, CONFIGURE_ARGS, `${OUT}/configure.log`),
  cache: () => readCache(TREE),
  project: (target) => fs.readFileSync(abs(`${TREE}/${PROJECT_FOLDERS[target]}/${target}.vcxproj`), 'utf8'),
  runtimeDir: asanRuntimeDir,
  build: (env) => cappedBuild(TREE, TARGETS, `${OUT}/build.log`, { env }),
  binaries: () => hashBinaries(Object.fromEntries(TARGETS.map((target) => [target, `${BIN}/${target}.exe`]))).binaries,
  runCases,
  save: (record) => writeJson(`${OUT}/result.json`, record),
};

// Steps 1 to 6; fills the record and returns the failures, empty when the lane passed. Throws a Refusal for the tree.
function runLane(record, base, steps) {
  record.configure = steps.configure();
  if (record.configure.exitCode !== 0) return [`configure (exit ${record.configure.exitCode}, see ${OUT}/configure.log)`];
  requireTree('configure', steps.cache());
  const bare = TARGETS.filter((target) => !releaseHasDebugInfo(steps.project(target)));
  if (bare.length > 0) return [`Release|x64 has no /Zi in the project of ${bare.join(', ')}`];

  const env = asanEnv(steps.runtimeDir());
  record.build = steps.build({ ...env, _CL_: '/MP6' });
  requireTree('build', steps.cache());
  if (record.build.exitCode !== 0) return [`build (exit ${record.build.exitCode}, see ${OUT}/build.log)`];
  record.binaries = steps.binaries();

  const run = steps.runCases(env, base);
  const verdict = judgeAsan(run);
  Object.assign(record, {
    listed: run.listed,
    gate: run.gate,
    seedUnchanged: run.seedUnchanged,
    shardLogs: { dir: SHARD_LOGS, count: run.logs.length },
    cases: verdict.cases,
    reports: verdict.reports,
  });
  return verdict.failures;
}

/** The command line; returns the exit code. */
export function main(argv, steps = STEPS) {
  if (argv.length !== 0) {
    console.error(`lane-a17: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  let head;
  let base;
  try {
    const busy = steps.busy();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    steps.committed();
    steps.cmake();
    head = steps.head();
    base = steps.base();
  } catch (err) {
    console.log(`lane-a17: refused: ${err.message}`);
    return 2;
  }

  steps.clearRecord();
  const record = { script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base, filters: FILTERS };
  let refused = false;
  try {
    record.failures = runLane(record, base, steps);
  } catch (err) {
    refused = err instanceof Refusal;
    record.failures = [err.message];
  }

  record.finishedAt = new Date().toISOString();
  record.passed = record.failures.length === 0;
  record.lastLine = record.passed
    ? `lane-a17: PASS ${record.cases} cases, 0 reports`
    : `lane-a17: ${refused ? 'refused:' : 'FAIL'} ${record.failures.join('; ')}`;
  steps.save(record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  if (refused) return 2;
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
