// lane-a23-asan.mjs -- lane A23: the presentation lifecycle, conformance and highlight-look cases of Profundum, Seraphis
// and the Krate Demo fixture under MSVC AddressSanitizer (specs/krate-demo-phase23 tasks.md T053; plan 10 row A23; SC-038).
// Model: specs/krate-demo-phase17/evidence/lane-a17-asan.mjs, whose rules for the tree and whose cases it takes over.
// Run by the main loop after the second stop, nothing else running; never by an agent. Reads no stdin, asks nothing, opens
// no socket. Installs nothing: both install switches of build-asan are read before the configure, after it and after the
// build.
//
// CLI: node specs/krate-demo-phase23/evidence/lane-a23-asan.mjs        (no arguments)
//
// Preconditions, before anything is launched or written: an existing build-asan has both install switches OFF; the machine
// is idle; no uncommitted source file; CMake answers; HEAD and the phase base (records/start.md) readable.
//
// Steps; the first failing one ends the run:
//   1. configure build-asan (every time: it updates an existing cache) and read the switches back;
//   2. the three generated test projects have debug info in Release. The repository's rule is RelWithDebInfo, optimised with
//      symbols, but a Visual Studio tree of this repo has no such configuration, so the root CMakeLists.txt gives Release
//      /Zi under ENABLE_ASAN;
//   3. the directory of the tree's cl.exe, which holds the ASan runtime, goes first on PATH for the build
//      (catch_discover_tests starts the executables) and for the runs;
//   4. one capped build of the three test executables: -m:2, and _CL_=/MP6 because the SDK adds an unbounded /MP;
//      then the switches again;
//   5. behind one test profile: each executable's own list of the cases its filter selects, then all of them through one
//      run of tools/run-gate.js. --base is the phase base, because the default scope starts at HEAD, which holds the
//      phase; --case-times lists the cases that ran;
//   6. the verdict (judgeAsan).
// Record: records/lane-a23/result.json, with configure.log, build.log, gate.log and cases.tsv beside it. Shard logs:
// SHARD_LOGS.
//
// Exit codes: 0 passed; 1 a check failed (the last line names it); 2 refused: usage or a failed precondition (nothing
// launched, nothing written), or a switch of the tree with another value than configured, after the configure or after the
// build (the record then says "passed": false).

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  asanEnv, CONFIGURE_ARGS, FILTERS as A17_FILTERS, releaseHasDebugInfo, REQUIRED_CASES as A17_CASES, treeProblems,
} from '../../krate-demo-phase17/evidence/lane-a17-asan.mjs';
import {
  abs, cappedBuild, CMAKE, hashBinaries, readCache, REPO_ROOT, requireCommittedSources, runLogged,
} from '../../krate-demo-phase17/evidence/lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from '../../krate-demo-phase17/evidence/test-profile.mjs';
import {
  busyMachine, checkList, headCommit, installSwitches, phaseBase, RECORDS_DIR, redactor, requireTool, SCRATCH_DIR, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase23/evidence/lane-a23-asan.mjs';
const LANE = 'lane-a23';
const TREE = 'build-asan'; // the one CONFIGURE_ARGS names
const BIN = `${TREE}/bin/Release`;
const PROJECT_FOLDERS = {
  profundum_tests: 'plugins/profundum/tests',
  seraphis_tests: 'plugins/seraphis/tests',
  krate_demo_fixture_tests: 'apps/krate-demo/fixture-plugin/tests',
};
const TARGETS = Object.keys(PROJECT_FOLDERS);
const ASAN_DLL = 'clang_rt.asan_dynamic-x86_64.dll';
const ASAN_REPORT = 'ERROR: AddressSanitizer';
const SHARD_LOGS = `${SCRATCH_DIR}/lane-a23-shards`;
const OUT = `${RECORDS_DIR}/${LANE}`;
const CASE_LIST = `${OUT}/cases.tsv`;
const LISTING_GUARD_MS = 2 * 60_000; // a hang guard, not a timing bar

const PLANNED = {
  configure: `${TREE} configured with AddressSanitizer`,
  debugInfo: 'debug info in the Release configuration of the three test projects',
  build: 'the three test programs built',
  selected: 'the filters select every required case',
  gate: 'the gate is green',
  ran: 'every selected case ran',
  reports: 'no AddressSanitizer report in a shard log',
  settings: 'no update check ran',
};

// The exclusions are per term: Catch2 applies a tag only within its own comma (OR) term. A name is quoted, because in a
// bare one Catch2 takes the "~" that follows as part of the name.
const withTerms = (filter, ...selections) => [filter,
  ...selections.map((s) => `${s}~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]`)].join(',');
export const FILTERS = {
  profundum_tests: withTerms(A17_FILTERS.profundum_tests, '[highlight-look]', '"Profundum_PresentationSchemaRevision"'),
  seraphis_tests: withTerms(A17_FILTERS.seraphis_tests, '[highlight-look]', '"Seraphis_PresentationSchemaRevision"'),
  krate_demo_fixture_tests: withTerms(A17_FILTERS.krate_demo_fixture_tests,
    '"KrateDemoFixture_ConformanceNegatives_Behaviour"', '"KrateDemoFixture_MeasureStyles"'),
};

// What the filters must select at least; a case that was renamed or lost its tag is red.
export const REQUIRED_CASES = {
  profundum_tests: [
    ...A17_CASES.profundum_tests,
    'Profundum_HighlightLook',
    'Profundum_HighlightMeasureStyles',
    'Profundum_PresentationSchemaRevision',
    'Profundum_HighlightLookSeveral',
    'Profundum_HighlightLookPartialRedraw',
    'Profundum_HighlightLookCleanEnd',
  ],
  seraphis_tests: [
    ...A17_CASES.seraphis_tests,
    'Seraphis_HighlightLook',
    'Seraphis_HighlightMeasureStyles',
    'Seraphis_PresentationSchemaRevision',
    'Seraphis_HighlightLookSeveral',
    'Seraphis_HighlightLookPartialRedraw',
    'Seraphis_HighlightLookCleanEnd',
  ],
  krate_demo_fixture_tests: [
    ...A17_CASES.krate_demo_fixture_tests,
    'KrateDemoFixture_ConformanceNegatives_Behaviour',
    'KrateDemoFixture_MeasureStyles',
  ],
};

// One gate over the three executables, so that they share the worker pool: its filter is every term of FILTERS once.
export const gateArgs = (base) => ['tools/run-gate.js', '--share', '4', '--base', base, '--bin', BIN,
  '--filter', [...new Set(Object.values(FILTERS).flatMap((f) => f.split(',')))].join(','), '--out', SHARD_LOGS,
  '--case-times', CASE_LIST, ...TARGETS];

/** run-gate.js's --case-times file, "<exe>\t<case>\t<seconds>" per case that ran to its end, as { target: [case name] }. */
export function ranCases(tsv) {
  const rows = tsv.split(/\r?\n/).map((line) => line.split('\t'));
  return Object.fromEntries(TARGETS.map((target) => [target, rows.filter(([exe]) => exe === target).map(([, name]) => name)]));
}

/**
 * The verdict on the run. listed: { target: [case name] } as each executable lists its filter; ran: the same of the cases
 * that ran to their end; gate: { exitCode, lastLine } of run-gate.js; logs: [{ name, text }], the shard logs;
 * seedUnchanged: of the test profile. -> { <id of PLANNED>: [problem] }, each list empty when the lane passed.
 */
export function judgeAsan({ listed, ran, gate, logs, seedUnchanged: seedsKept }) {
  const reports = logs.flatMap(({ name, text }) => text.split(/\r?\n/)
    .flatMap((line, i) => (line.includes(ASAN_REPORT) ? [`${name}:${i + 1}: ${line.trim()}`] : [])));
  return {
    selected: TARGETS.flatMap((target) => REQUIRED_CASES[target].filter((name) => !listed[target].includes(name))
      .map((name) => `${target}: the filter selects no ${name}`)),
    gate: gate.exitCode === 0 && gate.lastLine.startsWith('GATE GREEN') ? [] : [`exit ${gate.exitCode}: ${gate.lastLine}`],
    ran: TARGETS.flatMap((target) => listed[target].filter((name) => !ran[target].includes(name))
      .map((name) => `${target}: the gate did not run ${name}`)),
    reports: logs.length === 0 ? ['no shard log to search'] : reports,
    settings: seedsKept ? [] : ['a seeded update_state.json changed (an update check ran)'],
  };
}

/** A switch of the tree does not hold: exit 2, not a failed check. */
class Refusal extends Error {}

function requireTree(when, cacheText) {
  const problems = treeProblems(cacheText);
  if (problems.length > 0) throw new Refusal(`after the ${when}, ${TREE}/CMakeCache.txt: ${problems.join(', ')}`);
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
  const profile = makeProfile({ root: SCRATCH_DIR, baseEnv: env });
  try {
    const listed = Object.fromEntries(TARGETS.map((target) => [target, listCases(target, profile.env)]));
    fs.rmSync(SHARD_LOGS, { recursive: true, force: true }); // no shard log of an earlier run is searched
    const gate = runLogged(process.execPath, gateArgs(base), `${OUT}/gate.log`, { env: profile.env });
    const ran = ranCases(fs.existsSync(abs(CASE_LIST)) ? fs.readFileSync(abs(CASE_LIST), 'utf8') : '');
    const logs = (fs.existsSync(SHARD_LOGS) ? fs.readdirSync(SHARD_LOGS) : []).filter((f) => f.endsWith('.log')).sort()
      .map((name) => ({ name, text: fs.readFileSync(path.join(SHARD_LOGS, name), 'utf8') }));
    return { listed, ran, gate, logs, seedUnchanged: seedUnchanged(profile) };
  } finally {
    removeProfile(profile);
  }
}

// Everything main() does outside this process or on disk; the tests plant their own.
const SEAMS = {
  say: console.log,
  busy: () => busyMachine(),
  committed: () => requireCommittedSources(),
  cmake: () => requireTool('cmake', [CMAKE, '--version'], 'cmake version'),
  head: headCommit,
  base: () => phaseBase(),
  cache: () => (fs.existsSync(abs(`${TREE}/CMakeCache.txt`)) ? readCache(TREE) : null), // null: not configured yet
  clearRecord: () => fs.rmSync(abs(OUT), { recursive: true, force: true }),
  configure: () => runLogged(CMAKE, CONFIGURE_ARGS, `${OUT}/configure.log`),
  project: (target) => fs.readFileSync(abs(`${TREE}/${PROJECT_FOLDERS[target]}/${target}.vcxproj`), 'utf8'),
  runtimeDir: asanRuntimeDir,
  build: (env) => cappedBuild(TREE, TARGETS, `${OUT}/build.log`, { env }),
  binaries: () => hashBinaries(Object.fromEntries(TARGETS.map((target) => [target, `${BIN}/${target}.exe`]))).binaries,
  runCases,
  save: (record) => writeJson(`${OUT}/result.json`, redactor(os.homedir(), '<home>')(record)),
};

// Steps 1 to 6; fills the record. Throws a Refusal for the tree.
function runLane(record, check, seams) {
  record.configure = seams.configure();
  if (!check('configure', record.configure.exitCode === 0, record.configure)) return;
  requireTree('configure', seams.cache() ?? '');
  const bare = TARGETS.filter((target) => !releaseHasDebugInfo(seams.project(target)));
  if (!check('debugInfo', bare.length === 0, { withoutZi: bare })) return;

  const env = asanEnv(seams.runtimeDir());
  record.build = seams.build({ ...env, _CL_: '/MP6' });
  requireTree('build', seams.cache() ?? '');
  if (!check('build', record.build.exitCode === 0, record.build)) return;
  record.binaries = seams.binaries();

  const { logs, ...run } = seams.runCases(env, record.phaseBase);
  Object.assign(record, run, { shardLogs: { dir: SHARD_LOGS, count: logs.length } });
  for (const [id, problems] of Object.entries(judgeAsan({ ...run, logs }))) check(id, problems.length === 0, problems);
}

/** The command line; returns the exit code. */
export function main(argv, changes = {}) {
  const seams = { ...SEAMS, ...changes };
  const { say } = seams;
  if (argv.length !== 0) {
    say(`${LANE}: refused: unexpected argument "${argv[0]}"; usage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  let record;
  try {
    const cache = seams.cache();
    if (cache !== null) installSwitches(cache);
    const busy = seams.busy();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    seams.committed();
    seams.cmake();
    record = {
      schemaVersion: 1, lane: 'a23', script: SCRIPT, startedAt: new Date().toISOString(), head: seams.head(),
      phaseBase: seams.base(), passed: false, filters: FILTERS,
    };
  } catch (err) {
    say(`${LANE}: refused: ${err.message}`);
    return 2;
  }

  seams.clearRecord();
  const { check, finish } = checkList(LANE, PLANNED, say);
  let stopped = null;
  let refused = false;
  try {
    runLane(record, check, seams);
  } catch (err) {
    refused = err instanceof Refusal;
    stopped = err.message;
  }

  const { checks, pass, lastLine } = finish(stopped);
  Object.assign(record, {
    checks, passed: pass, lastLine: refused ? `${LANE}: refused: ${stopped}` : lastLine, finishedAt: new Date().toISOString(),
  });
  seams.save(record);
  say(`record ${OUT}/result.json`);
  say(record.lastLine);
  if (refused) return 2;
  return pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
