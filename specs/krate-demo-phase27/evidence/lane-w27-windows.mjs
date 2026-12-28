// lane-w27-windows.mjs -- lane W27: two real editor windows of each published plugin (specs/krate-demo-phase27 tasks.md
// T090; plan 3.9 and 10 "W27"; SC-020). It shows windows on the user's screen, so the main loop runs it only after the
// user said yes in that session; never an agent. It installs nothing: tools/two_window_check.cpp loads each bundle by path
// from OFF_TREE, the tree lane P27 made. Reads no stdin, asks nothing, downloads nothing.
//
// CLI: node specs/krate-demo-phase27/evidence/lane-w27-windows.mjs --user-agreed [--only <plugin folder>]
//
// Steps, in order:
//   preconditions, before anything is started: --user-agreed; busyMachine() null; CMake answers; no uncommitted source;
//     lane P27 passed for HEAD; OFF_TREE's switches OFF and its nine bundles there; the listing of the system folders;
//   1. OFF_TREE configured with VSTWORK_BUILD_TWO_WINDOW_CHECK ON, the switches read back, a capped build of the program;
//   2. before the first window: --self-test exits 0, and two calls are refused with exit 2 and the right reason;
//   3. nine plugins x two close orders, one process each, behind a profile of its own, killed after RUN_LIMIT_MS. A red run
//      does not stop the others;
//   4. no bundle holds a file of the program; the listing again, equal to the first.
// A red step 1 or 2 skips 3, so no window opens.
//
// What it wants from the program (T242): bin/Release/two_window_check.exe in the tree; a last line "TWO WINDOWS PASS", or
// "TWO WINDOWS FAIL <reason>", where the reason of a refused path holds the words of refusedCalls() below. runLogged starts
// it hidden, which keeps a console window off the editors; the SDK sample's Window::show() is not affected (SetWindowPos
// with SWP_SHOWWINDOW, platform/win32/window.cpp:255-261), but a ShowWindow as the first call would be.
//
// Record: records/lane-w27/result.json and the logs. The listings and the pictures are in the scratch folder, which is
// deleted after a full pass. --only is for the search after a red run: two runs, logs in the scratch folder, no record.
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage or a failed precondition, nothing started.
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, busyMachine, cappedBuild, checkSwitches, CMAKE, compareListings, hashBinaries, headCommit, listing, OFF_TREE,
  phaseBase, PLUGINS, readCache, RECORDS_DIR, REPO_ROOT, requireCommittedSources, requireLaneRecord, requireTool, runLogged,
  SCRATCH_DIR, writeJson,
} from './lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = 'specs/krate-demo-phase27/evidence/lane-w27-windows.mjs';
const TARGET = 'two_window_check';
const OPTION = 'VSTWORK_BUILD_TWO_WINDOW_CHECK';
export const PROGRAM = `${OFF_TREE}/bin/Release/${TARGET}.exe`;
export const RUN_LIMIT_MS = 90_000;
const PASS_LINE = /^TWO WINDOWS PASS$/;

/** Per plugin a parameter whose control is visible when the editor opens (plan 3.9; base-check.md 4.4). */
export const PARAMS = {
  iterum: 1, disrumpo: 3841, ruinae: 0, innexus: 1, gradus: 4001, membrum: 320, seraphis: 0, vorago: 0, profundum: 200,
};

// ---- pure rules -------------------------------------------------------------------------------------------------------

/** The runs that must pass: both close orders of each of `plugins`. */
export const expectedRuns = (plugins = PLUGINS) => plugins.flatMap(({ folder, bundle }) => ['first', 'second'].map((close) => (
  { plugin: folder, close, param: PARAMS[folder], bundle: `${OFF_TREE}/VST3/Release/${bundle}.vst3` })));

/** CMake's arguments: the cache of the tree holds everything else, as lane P27 left it. */
export const configureArgs = () => ['-S', REPO_ROOT.replaceAll('\\', '/'), '-B', OFF_TREE, `-D${OPTION}=ON`];

/** The two calls the program must refuse. Neither bundle exists: if a check were missing, still nothing would be loaded. */
export const refusedCalls = (systemFolder) => [
  { name: 'a bundle beside --tree', tree: OFF_TREE, bundle: `${OFF_TREE}-beside/Vorago.vst3`,
    lastLine: /^TWO WINDOWS FAIL .*not below/ },
  { name: '--tree and --bundle in the system folder', tree: systemFolder, bundle: `${systemFolder}/${TARGET}.vst3`,
    lastLine: /^TWO WINDOWS FAIL .*system VST3 folder/ },
];

// The failure of one start of the program, as a list of none or one.
function programFailures(name, run, { exit = 0, lastLine = PASS_LINE } = {}) {
  if (!run) return [`${name}: did not run`];
  const reasons = [];
  if (run.exitCode !== exit) reasons.push(`exit ${run.exitCode}, required is ${exit}`);
  if (run.error) reasons.push(run.error); // killed at the limit (ETIMEDOUT), or not started
  if (!lastLine.test(run.lastLine)) reasons.push(`last line "${run.lastLine}"`);
  if (run.seedUnchanged !== true) reasons.push('the seeded update_state.json changed (an update check ran)');
  return reasons.length === 0 ? [] : [`${name}: ${reasons.join(', ')}`];
}

/** Compares the runs that were made with those that must pass. -> { passed, required, failures } */
export function verdict(runs, expected = expectedRuns()) {
  const failures = expected.flatMap(({ plugin, close, bundle }) => programFailures(`${plugin}, ${close} closes first`,
    runs.find((run) => run.plugin === plugin && run.close === close && run.bundle === bundle)));
  return { passed: expected.length - failures.length, required: expected.length, failures };
}

function parseArgs(argv) {
  const args = { agreed: false, only: null };
  for (let i = 0; i < argv.length; i += 1) {
    if (argv[i] === '--user-agreed') {
      args.agreed = true;
    } else if (argv[i] === '--only') {
      i += 1;
      args.only = PLUGINS.find(({ folder }) => folder === argv[i]);
      if (!args.only) throw new Error(`--only wants one of ${PLUGINS.map(({ folder }) => folder).join(', ')}`);
    } else {
      throw new Error(`unexpected argument "${argv[i]}"`);
    }
  }
  if (!args.agreed) throw new Error('nothing started: this lane shows windows on the user\'s screen. Ask the user, then pass --user-agreed');
  return args;
}

// ---- the steps --------------------------------------------------------------------------------------------------------

/** One start of the program behind a profile of its own. `run` and `root`, the folder of the profile, are for the tests. */
export function runProgram(args, log, { run = runLogged, root } = {}) {
  const profile = makeProfile({ root });
  try {
    const result = run(abs(PROGRAM), args, log, { env: profile.env, guardMs: RUN_LIMIT_MS });
    return { ...result, seedUnchanged: seedUnchanged(profile) };
  } finally {
    removeProfile(profile);
  }
}

/** The files of the check program in the bundles; throws for a bundle that is not there. */
export const programFiles = (bundles) => bundles.flatMap((bundle) => fs.readdirSync(abs(bundle), { recursive: true })
  .filter((file) => path.basename(file).toLowerCase().includes(TARGET)).map((file) => `${bundle}/${file.replaceAll('\\', '/')}`));

// The real steps; a test replaces those that start, read or write something.
const STEPS = {
  records: `${RECORDS_DIR}/lane-w27`,
  scratch: `${SCRATCH_DIR}/lane-w27`,
  say: console.log,
  busyMachine,
  requireCMake: () => requireTool('cmake', [CMAKE, '--version'], 'cmake version'),
  headCommit,
  phaseBase,
  requireCommittedSources,
  requireLaneRecord,
  readCache,
  hashBinaries,
  systemFolder: () => path.join(process.env.CommonProgramFiles, 'VST3'), // the one for all users
  listing,
  configure: (log) => runLogged(CMAKE, configureArgs(), log),
  build: (log) => cappedBuild(OFF_TREE, [TARGET], log),
  runProgram,
  programFiles,
};

const programArgs = ({ tree, bundle, param, close }, captures) => [
  '--tree', abs(tree), '--bundle', abs(bundle), '--param', String(param), '--close', close, '--captures', abs(captures),
];

// Steps 1 to 3; fills the record and throws the reason when the lane cannot go on.
function buildAndRun(steps, record, expected, out) {
  const { scratch } = steps;
  const requireOk = (failures) => {
    if (failures.length > 0) throw new Error(failures.join('; '));
  };
  const requireExit0 = (name, run, log) => {
    if (run.exitCode !== 0) throw new Error(`${name}: exit ${run.exitCode} (see ${log})`);
  };
  record.configure = steps.configure(`${out}/configure.log`);
  requireExit0(`configure of ${OFF_TREE}`, record.configure, `${out}/configure.log`);
  checkSwitches(steps.readCache(OFF_TREE), { [OPTION]: 'ON' });
  record.build = steps.build(`${out}/build.log`);
  requireExit0(`build of ${TARGET}`, record.build, `${out}/build.log`);

  record.selfTest = steps.runProgram(['--self-test'], `${out}/self-test.log`);
  requireOk(programFailures('self-test', record.selfTest, { lastLine: /^/ }));
  for (const [i, call] of refusedCalls(steps.systemFolder()).entries()) {
    const args = programArgs({ ...call, param: 0, close: 'first' }, `${scratch}/captures/refused`);
    const run = steps.runProgram(args, `${out}/refused-${i + 1}.log`);
    record.refused.push({ name: call.name, ...run });
    requireOk(programFailures(call.name, run, { exit: 2, lastLine: call.lastLine }));
  }

  for (const wanted of expected) {
    const id = `${wanted.plugin}-${wanted.close}`;
    const captures = `${scratch}/captures/${id}`;
    fs.mkdirSync(abs(captures), { recursive: true });
    record.runs.push({ ...wanted, ...steps.runProgram(programArgs({ tree: OFF_TREE, ...wanted }, captures), `${out}/${id}.log`) });
  }
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

/** The command line; returns the exit code. `seams` replaces entries of STEPS and is for the tests. */
export function main(argv, seams = {}) {
  const steps = { ...STEPS, ...seams };
  const { records, scratch, say } = steps;
  let only;
  try {
    ({ only } = parseArgs(argv));
  } catch (err) {
    console.error(`lane-w27: ${err.message}\nusage: node ${SCRIPT} --user-agreed [--only <plugin folder>]`);
    return 2;
  }
  const userAgreedAt = new Date().toISOString();
  const out = only ? `${scratch}/only-${only.folder}` : records;
  const [before, after] = [`${scratch}/listing-before.json`, `${scratch}/listing-after.json`];
  const bundles = expectedRuns().filter(({ close }) => close === 'first').map(({ bundle }) => bundle);

  // ---- preconditions: nothing is started before these hold ----------------------------------------------------------
  let head;
  let base;
  let binaries;
  let listedBefore;
  try {
    const busy = steps.busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    steps.requireCMake();
    head = steps.headCommit();
    base = steps.phaseBase();
    steps.requireCommittedSources();
    steps.requireLaneRecord('P27', head);
    checkSwitches(steps.readCache(OFF_TREE));
    const hashed = steps.hashBinaries(Object.fromEntries(PLUGINS.map(({ folder, bundle }) =>
      [folder, `${OFF_TREE}/VST3/Release/${bundle}.vst3/Contents/x86_64-win/${bundle}.vst3`])));
    if (hashed.missing.length > 0) throw new Error(`${hashed.missing.join(', ')} missing: run lane P27 again`);
    binaries = hashed.binaries;
    fs.rmSync(abs(scratch), { recursive: true, force: true }); // an earlier red run's
    listedBefore = steps.listing(before);
    if (listedBefore.error) throw new Error(`the system folders were not listed: ${listedBefore.error}`);
  } catch (err) {
    say(`lane-w27: refused: ${err.message}`);
    return 2;
  }

  // ---- 1. to 3. -----------------------------------------------------------------------------------------------------
  fs.rmSync(abs(out), { recursive: true, force: true });
  fs.mkdirSync(abs(out), { recursive: true });
  const expected = expectedRuns(only ? [only] : PLUGINS);
  const record = {
    script: SCRIPT, userAgreedAt, head, phaseBase: base, binaries, stopped: null, configure: null, build: null,
    selfTest: null, refused: [], runs: [], programFilesInBundles: [], listings: null,
  };
  try {
    buildAndRun(steps, record, expected, out);
  } catch (err) {
    record.stopped = err.message;
  }

  // ---- 4. -----------------------------------------------------------------------------------------------------------
  const { passed, required, failures } = verdict(record.runs, expected);
  record.failures = record.stopped ? [record.stopped] : failures;
  try {
    record.programFilesInBundles = steps.programFiles(bundles);
    if (record.programFilesInBundles.length > 0) {
      record.failures.push(`a file of the check program is in a bundle: ${record.programFilesInBundles.join(', ')}`);
    }
  } catch (err) {
    record.failures.push(`the bundles were not searched: ${err.message}`);
  }
  const listedAfter = steps.listing(after);
  const compared = compareListings(before, after); // a listing that was not written is not identical
  record.listings = { before: listedBefore.sha256, after: listedAfter.sha256, verdict: compared.verdict };
  if (!compared.identical) {
    record.failures.push(`the system folders: ${compared.verdict}`);
    say(compared.lines.join('\n')); // real paths: for the screen only
  }

  // ---- the record ---------------------------------------------------------------------------------------------------
  record.passed = record.failures.length === 0;
  const red = `FAIL ${passed} of ${required} runs passed; ${record.failures.join('; ')}`;
  if (!record.passed) say(`logs ${out}, pictures ${scratch}/captures`);
  if (only) {
    say(`lane-w27: ONLY ${only.folder}: ${record.passed ? `${passed} of ${required} runs passed; no record, only a full run of ${expectedRuns().length} counts` : red}`);
    return record.passed ? 0 : 1;
  }
  record.finishedAt = new Date().toISOString();
  record.lastLine = `lane-w27: ${record.passed
    ? `PASS ${passed} of ${required} runs, two wrong calls refused, no file of the program in a bundle, system folders identical`
    : red}`;
  writeJson(`${out}/result.json`, record);
  if (record.passed) fs.rmSync(abs(scratch), { recursive: true, force: true });
  say(`record ${out}/result.json`);
  say(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
