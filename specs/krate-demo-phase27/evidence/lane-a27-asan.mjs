// lane-a27-asan.mjs -- lane A27: the editor cases of the nine plugins and of shared_tests under MSVC AddressSanitizer
// (specs/krate-demo-phase27 tasks.md T088; plan 10 "A27"; SC-009). Model: Phase 17's lane-a17-asan.mjs.
// Run by the main loop after all plugins are committed, nothing else running; never by an agent. Reads no stdin, asks
// nothing. Installs nothing: both install switches of build-asan are set OFF, and read back before and after the build.
// It can take more than two hours: start it detached and watch the last line of its output.
//
// CLI: node specs/krate-demo-phase27/evidence/lane-a27-asan.mjs        (no arguments)
//
// Steps, in order; the first failing one ends the run:
//   preconditions, before anything is launched or written: the machine is idle; no uncommitted source file (lane P27
//     needs this record to be of HEAD); CMake answers; HEAD and the phase base (records/start.md) readable;
//   1. configure build-asan (every time: it updates an existing cache) with ENABLE_ASAN ON and the three switches OFF, as
//      in the published code, and read the four back;
//   2. the ten generated test projects have debug info in Release: a Visual Studio tree of this repo has no
//      RelWithDebInfo, so the root CMakeLists.txt gives Release /Zi under ENABLE_ASAN;
//   3. the directory of the tree's cl.exe, which holds the ASan runtime, goes first on PATH for the build and the runs;
//   4. one capped build of the ten test programs; then the switches again;
//   5. behind one test profile: each program's own list of the cases the filter selects, then all ten through one run of
//      tools/run-gate.js. It measures the change from the phase base (its default, HEAD, holds the phase) and leaves out
//      the selected cases that the change does not reach; the record names those under notRun;
//   6. the verdict (judgeAsan).
// Record: records/lane-a27/result.json, with configure.log, build.log, gate.log and cases.tsv (the cases that ran, by the
// shard logs) beside it. Shard logs: SHARD_LOGS.
//
// Exit codes: 0 passed; 1 a check failed; 2 refused: usage, a busy machine, uncommitted code or a missing input (nothing
// launched, nothing written), or a switch of the tree with another value than configured, before or after the build (the
// record then says "passed": false). The last line names the reason.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, busyMachine, cappedBuild, checkSwitches, CMAKE, hashBinaries, headCommit, phaseBase, PLUGINS, PROGRAMS, readCache,
  RECORDS_DIR, REPO_ROOT, requireCommittedSources, requireTool, runLogged, SCRATCH_DIR, writeJson,
} from './lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = 'specs/krate-demo-phase27/evidence/lane-a27-asan.mjs';
const TREE = 'build-asan';
const BIN = `${TREE}/bin/Release`;
const ASAN_DLL = 'clang_rt.asan_dynamic-x86_64.dll';
const ASAN_REPORT = 'ERROR: AddressSanitizer';
const SHARD_LOGS = `${SCRATCH_DIR}/lane-a27-shards`;
const OUT = `${RECORDS_DIR}/lane-a27`;
const CASE_LIST = `${OUT}/cases.tsv`;
// Hang guards, not timing bars.
const LISTING_GUARD_MS = 2 * 60_000;
const GATE_GUARD_MS = 180 * 60_000;

const SWITCHES = {
  ENABLE_ASAN: 'ON', KRATE_PRESENTATION_API: 'OFF', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF',
};
export const CONFIGURE_ARGS = ['-S', '.', '-B', TREE, '-G', 'Visual Studio 17 2022', '-A', 'x64',
  ...Object.entries(SWITCHES).map(([name, value]) => `-D${name}=${value}`)];

/** The generated project of one of PROGRAMS. */
export const projectFile = (target) =>
  `${TREE}/plugins/${PLUGINS.find((p) => p.target === target)?.folder ?? 'shared'}/tests/${target}.vcxproj`;

// The six tag groups of SC-009 (both spellings of the preset browser are real tags). The exclusions are per term: Catch2
// applies a tag only within its own comma (OR) term.
export const FILTER = ['[editor-windows]', '[lifecycle]', '[preset-browser]', '[preset browser]', '[zoom]', '[ui]']
  .map((tag) => `${tag}~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]`).join(',');

// What must run at least: a case that was renamed, lost its tag or kept the hidden one is red.
export const REQUIRED_CASES = {
  ...Object.fromEntries(PLUGINS.map(({ target, prefix }) => [target,
    ['EditorWindows', 'EditorWindowsShort', 'TwoInstances', 'PresetBrowserPerEditor', 'EditorZoom'].map((n) => `${prefix}_${n}`)])),
  shared_tests: [],
};

export const gateArgs = (base) => ['tools/run-gate.js', '--share', '4', '--base', base, '--bin', BIN, '--filter', FILTER,
  '--out', SHARD_LOGS, '--case-times', CASE_LIST, ...PROGRAMS];

/** A precondition of the tree does not hold: exit 2, not a failed check. */
class Refusal extends Error {}

function requireTree(when, cacheText) {
  try {
    checkSwitches(cacheText, SWITCHES);
  } catch (err) {
    throw new Refusal(`after the ${when}, ${TREE}/CMakeCache.txt: ${err.message}`);
  }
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

/** { program: [case name] }, each name once, from the text of run-gate.js's --case-times file ('' when there is none). */
export function ranCases(tsv) {
  const rows = tsv.split(/\r?\n/).map((line) => line.split('\t'));
  return Object.fromEntries(PROGRAMS.map((target) => [target,
    [...new Set(rows.filter(([program]) => program === target).map(([, name]) => name))]]));
}

/**
 * The verdict on the run. listed: { program: [case name] } as each program lists the filter; ran: the same of the cases
 * that ran to their end; gate: { exitCode, lastLine } of run-gate.js and gateLog its output; logs: [{ name, text }], the
 * shard logs; seedUnchanged: of the test profile.
 * -> { failures, cases, reports: [{ log, line, text }], notRun: { program: [case name] } }; cases is the number the gate
 * ran, notRun what is listed and did not run: under a green gate, the cases that the change does not reach.
 */
export function judgeAsan({ listed, ran, gate, gateLog, logs, seedUnchanged: seedsKept }) {
  const failures = [];
  const green = gate.exitCode === 0 && gate.lastLine.startsWith('GATE GREEN');
  if (!green) failures.push(`gate (exit ${gate.exitCode}): ${gate.lastLine}`);

  let cases = 0;
  const notRun = {};
  for (const target of PROGRAMS) {
    const fail = (reason) => failures.push(`${target}: ${reason}`);
    const names = listed[target];
    notRun[target] = names.filter((name) => !ran[target].includes(name));
    if (names.length === 0) fail('the filter selects no case');
    for (const name of REQUIRED_CASES[target]) {
      if (!names.includes(name)) fail(`the filter selects no ${name}`);
      else if (green && notRun[target].includes(name)) fail(`${name} is in no shard log`);
    }
    if (!green || names.length === 0) continue;

    const count = Number(new RegExp(`\\b${target} cases=(\\d+)`).exec(gate.lastLine)?.[1] ?? 0);
    cases += count;
    // "scope: <program>: <due> of <all> case(s) affected ..."; without that line every case of the filter runs.
    const scope = new RegExp(`^scope: ${target}: (\\d+) of (\\d+) case`, 'm').exec(gateLog);
    const [due, all] = scope ? [Number(scope[1]), Number(scope[2])] : [names.length, names.length];
    const named = names.length - notRun[target].length;
    if (count === 0) fail(`the gate ran no case, ${names.length} listed`);
    else if (all !== names.length) fail(`the gate listed ${all} case(s), the program lists ${names.length}`);
    else if (count !== due) fail(`the gate ran ${count} case(s), ${due} of the ${all} listed were due`);
    else if (named !== count) fail(`the shard logs name ${named} case(s), the gate ran ${count}`);
  }

  const reports = logs.flatMap(({ name, text }) => text.split(/\r?\n/)
    .map((line, i) => ({ log: name, line: i + 1, text: line.trim() }))
    .filter((l) => l.text.includes(ASAN_REPORT)));
  if (logs.length === 0) failures.push('no shard log to search');
  if (reports.length > 0) {
    failures.push(`${reports.length} "${ASAN_REPORT}" line(s), the first at ${reports[0].log}:${reports[0].line}`);
  }

  if (!seedsKept) failures.push('settings: a seeded update_state.json changed (an update check ran)');
  return { failures, cases, reports, notRun };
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

// cappedBuild takes no environment: its runner is given one, and keeps the bound that cappedBuild sets on /MP.
const build = (env) => cappedBuild(TREE, PROGRAMS, `${OUT}/build.log`, {
  run: (command, args, log, options) => runLogged(command, args, log, { ...options, env: { ...env, _CL_: options.env._CL_ } }),
});

function listCases(target, env) {
  const r = spawnSync(abs(`${BIN}/${target}.exe`), [FILTER, '--list-tests', '--verbosity', 'quiet', '--order', 'decl'],
    { cwd: REPO_ROOT, env, encoding: 'utf8', windowsHide: true, timeout: LISTING_GUARD_MS });
  if (r.status !== 0) throw new Error(`${target}: listing (exit ${r.status}): ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout.split(/\r?\n/).map((l) => l.trim()).filter((l) => l !== '');
}

// Step 5, behind one profile. -> judgeAsan's argument.
function runCases(env, base) {
  const profile = makeProfile({ baseEnv: env });
  try {
    const listed = Object.fromEntries(PROGRAMS.map((target) => [target, listCases(target, profile.env)]));
    fs.rmSync(SHARD_LOGS, { recursive: true, force: true }); // no shard log of an earlier run is searched
    const gate = runLogged(process.execPath, gateArgs(base), `${OUT}/gate.log`, { env: profile.env, guardMs: GATE_GUARD_MS });
    const gateLog = fs.readFileSync(abs(gate.log), 'utf8');
    const ran = ranCases(fs.existsSync(abs(CASE_LIST)) ? fs.readFileSync(abs(CASE_LIST), 'utf8') : '');
    const logs = (fs.existsSync(SHARD_LOGS) ? fs.readdirSync(SHARD_LOGS) : []).filter((f) => f.endsWith('.log')).sort()
      .map((name) => ({ name, text: fs.readFileSync(path.join(SHARD_LOGS, name), 'utf8') }));
    return { listed, ran, gate, gateLog, logs, seedUnchanged: seedUnchanged(profile) };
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
  project: (target) => fs.readFileSync(abs(projectFile(target)), 'utf8'),
  runtimeDir: asanRuntimeDir,
  build,
  binaries: () => hashBinaries(Object.fromEntries(PROGRAMS.map((target) => [target, `${BIN}/${target}.exe`]))).binaries,
  runCases,
  save: (record) => writeJson(`${OUT}/result.json`, record),
};

// Steps 1 to 6; fills the record and returns the failures, empty when the lane passed. Throws a Refusal for the tree.
function runLane(record, base, steps) {
  record.configure = steps.configure();
  if (record.configure.exitCode !== 0) return [`configure (exit ${record.configure.exitCode}, see ${OUT}/configure.log)`];
  requireTree('configure', steps.cache());
  const bare = PROGRAMS.filter((target) => !releaseHasDebugInfo(steps.project(target)));
  if (bare.length > 0) return [`Release|x64 has no /Zi in the project of ${bare.join(', ')}`];

  const env = asanEnv(steps.runtimeDir());
  record.build = steps.build(env);
  requireTree('build', steps.cache());
  if (record.build.exitCode !== 0) return [`build (exit ${record.build.exitCode}, see ${OUT}/build.log)`];
  record.binaries = steps.binaries();

  const run = steps.runCases(env, base);
  const { failures, ...verdict } = judgeAsan(run);
  Object.assign(record, {
    listed: run.listed,
    gate: run.gate,
    seedUnchanged: run.seedUnchanged,
    shardLogs: { dir: SHARD_LOGS, count: run.logs.length },
    ...verdict,
  });
  return failures;
}

/** The command line; returns the exit code. */
export function main(argv, steps = STEPS) {
  if (argv.length !== 0) {
    console.error(`lane-a27: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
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
    console.log(`lane-a27: refused: ${err.message}`);
    return 2;
  }

  steps.clearRecord();
  const record = { script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base, filter: FILTER };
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
    ? `lane-a27: PASS ${record.cases} cases, 0 reports; ${Object.values(record.notRun).flat().length} selected cases not reached by the change`
    : `lane-a27: ${refused ? 'refused:' : 'FAIL'} ${record.failures.join('; ')}`;
  steps.save(record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  if (refused) return 2;
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
