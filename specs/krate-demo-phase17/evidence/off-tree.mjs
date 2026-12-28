// off-tree.mjs -- lane O17: with KRATE_PRESENTATION_API OFF and ON, the test executables build without a warning, pass, and
// Profundum and Seraphis render alike (specs/krate-demo-phase17 tasks.md T045; plan §11; SC-024, SC-025, SC-028's warnings,
// the OFF half of SC-010). Model: specs/krate-demo-phase13/evidence/off-tree.mjs. Run by the main loop at close, first of
// the lanes, on the committed phase, nothing else running; never by an agent. Builds test executables and what they need,
// no product bundle, so it installs nothing although the OFF tree's install switches are ON. Reads no stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase17/evidence/off-tree.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched, deleted or written: no uncommitted source; busyMachine() null; CMake
//     answers; the switches of both trees as TREES says; HEAD and the phase base (records/start.md) readable;
//   for the OFF tree, then for the ON tree:
//     1. remove the object folders of the targets this phase changed: MSBuild prints a warning only in the run that
//        compiles the file, so an incremental log would prove nothing;
//     2. one capped build of the tree's targets, never an explicit configure (_CL_=/MP6 because the SDK adds an unbounded
//        /MP); tools/check-build-warnings.js on its log; the switches read again;
//     3. behind the test profile: SC-024's gate. --base is the phase base, because the default scope starts at HEAD, which
//        holds the phase. --case-times lists the cases that ran;
//     4. behind the test profile: each plugin's hidden fingerprint case by name, into a scratch folder of the tree;
//   5. per plugin tools/compare-block-rate-fingerprints.js <off.csv> <on.csv>; it compares with tolerances.
// A failed build ends its tree only, so that one run names every red.
// Record: records/lane-o17/result.json, with one log per step beside it. Shard logs: TREES.<key>.shardLogs.
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage or a failed precondition (nothing built,
// nothing deleted, nothing written).

import fs from 'node:fs';
import path from 'node:path';

import {
  abs, busyMachine, cacheValue, cappedBuild, CMAKE, hashBinaries, headCommit, PHASE_TREE, phaseBase, readCache,
  RECORDS_DIR, requireCommittedSources, requireTool, runLogged, SCRATCH_DIR, warningCheck, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase17/evidence/off-tree.mjs';
const PROFILE_WRAPPER = 'specs/krate-demo-phase17/evidence/test-profile.mjs';
const OUT = `${RECORDS_DIR}/lane-o17`;

// The OFF tree is the user's product tree with both install switches ON: a bundle target here would install into the system.
const OFF_TARGETS = ['profundum_tests', 'seraphis_tests', 'shared_tests'];
const OFF_OBJECT_FOLDERS = [
  'plugins/profundum/profundum_core.dir/Release', 'plugins/seraphis/seraphis_core.dir/Release',
  'plugins/profundum/tests/profundum_tests.dir/Release', 'plugins/seraphis/tests/seraphis_tests.dir/Release',
  'plugins/shared/tests/shared_tests.dir/Release',
];

// The two trees: what is built there, what the CMake cache must hold before the build and after it, and the object folders
// of the changed targets, relative to the tree. Nothing else is ever removed from one.
export const TREES = {
  off: {
    dir: 'build/windows-x64-release',
    targets: OFF_TARGETS,
    switches: { KRATE_PRESENTATION_API: 'OFF' },
    objectFolders: OFF_OBJECT_FOLDERS,
    shardLogs: 'F:/tmp/gate/krate-demo-phase17-off',
    fingerprintDir: `${SCRATCH_DIR}/fingerprint-off`,
  },
  on: {
    dir: PHASE_TREE,
    targets: [...OFF_TARGETS, 'krate_demo_fixture_tests', 'krate_demo_host_tests'],
    switches: { KRATE_PRESENTATION_API: 'ON', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF' },
    objectFolders: [
      ...OFF_OBJECT_FOLDERS, 'plugins/shared/krate_presentation_helper.dir/Release',
      'apps/krate-demo/fixture-plugin/krate_demo_fixture_core.dir/Release',
      'apps/krate-demo/fixture-plugin/KrateDemoFixture.dir/Release',
      'apps/krate-demo/fixture-plugin/tests/krate_demo_fixture_tests.dir/Release',
      'apps/krate-demo/host/tests/krate_demo_host_tests.dir/Release',
    ],
    shardLogs: 'F:/tmp/gate/krate-demo-phase17-on',
    fingerprintDir: `${SCRATCH_DIR}/fingerprint-on`,
  },
};

const SWITCHES = ['KRATE_PRESENTATION_API', 'VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];

// The cases SC-024 names.
const REQUIRED_CASES = [
  'Profundum_PresetStatePaths', 'Seraphis_PresetStatePaths', 'Profundum_ProcessAllocatesNothing',
  'Seraphis_ProcessAllocatesNothing',
];

const FINGERPRINT_CASES = {
  profundum: 'Profundum_BlockRate_ReferenceFingerprint',
  seraphis: 'Seraphis_BlockRate_ReferenceFingerprint',
};

export const FILTER = '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]';

// ---- pure rules (off-tree.test.mjs) -----------------------------------------------------------------------------------

const binary = (key, target) => `${TREES[key].dir}/bin/Release/${target}.exe`;
const caseList = (key) => `${OUT}/cases-${key}.tsv`;
const fingerprintCsv = (key, plugin) => `${TREES[key].fingerprintDir}/${plugin}-fingerprint.csv`; // tests/test_helpers/block_rate_probe.h

/** Step 2's build; `run` is for the tests. */
export const buildTree = (key, run) => cappedBuild(TREES[key].dir, TREES[key].targets, `${OUT}/build-${key}.log`,
  { env: { ...process.env, _CL_: '/MP6' }, run });

// Node's arguments: the profile wrapper, then the command it runs. The wrapper turns a changed seed into exit 1.
export const gateArgs = (key, base) => [PROFILE_WRAPPER, process.execPath, 'tools/run-gate.js', '--base', base, '--share', '4',
  '--filter', FILTER, '--bin', `${TREES[key].dir}/bin/Release`, '--out', TREES[key].shardLogs, '--case-times', caseList(key),
  ...TREES[key].targets];
export const fingerprintArgs = (key, plugin) => [PROFILE_WRAPPER, abs(binary(key, `${plugin}_tests`)), FINGERPRINT_CASES[plugin]];
export const compareArgs = (plugin) => ['tools/compare-block-rate-fingerprints.js', fingerprintCsv('off', plugin),
  fingerprintCsv('on', plugin)];

/** The option and both install switches of a CMakeCache.txt text as { name: value }, null for one that is not set. */
export function readSwitches(cacheText) {
  return Object.fromEntries(SWITCHES.map((name) => {
    try {
      return [name, cacheValue(cacheText, name)];
    } catch {
      return [name, null];
    }
  }));
}

/**
 * What is wrong with the switches `now` of tree `key`: one that is not as TREES requires and, when `before` holds the
 * switches read before the build, one that the build changed.
 */
export function switchProblems(key, now, before) {
  const { dir, switches } = TREES[key];
  return SWITCHES.flatMap((name) => {
    const shown = (value) => value ?? 'not set';
    if (name in switches) {
      return now[name] === switches[name] ? [] : [`${name} is ${shown(now[name])} in ${dir}, required is ${switches[name]}`];
    }
    if (!before || now[name] === before[name]) return [];
    return [`${name} is ${shown(now[name])} in ${dir}, before the build it was ${shown(before[name])}`];
  });
}

/** The full path of an object folder this lane may remove from tree `key`; throws for every other path. */
export function objectFolderPath(key, folder) {
  const { dir, objectFolders } = TREES[key];
  const full = path.resolve(abs(dir), folder);
  if (!objectFolders.some((f) => path.resolve(abs(dir), f) === full)) {
    throw new Error(`${full} is not an object folder of this lane; nothing deleted`);
  }
  return full;
}

/** The names in run-gate.js's --case-times file: a heading, then "<exe>\t<case>\t<seconds>" per case that ran to its end. */
export const ranCases = (tsv) => tsv.split(/\r?\n/).slice(1).filter((line) => line !== '').map((line) => line.split('\t')[1]);

function treeFailures(key, t) {
  const failures = [...t.switchProblems];
  if (t.build.exitCode !== 0) return [...failures, `build (exit ${t.build.exitCode})`];

  // MSBuild prints file names only. Of the targets, just profundum_core and seraphis_core have a controller.cpp, one each.
  const controllers = (t.buildLog.match(/^\s*controller\.cpp\s*$/gm) ?? []).length;
  if (controllers < 2) {
    failures.push(`the build log names controller.cpp ${controllers} time(s), required are both (Profundum's and Seraphis'), `
      + 'so it proves no absence of warnings');
  }
  if (t.missingFolders.length > 0) {
    failures.push(`no target of the build made these object folders, so their files may be old: ${t.missingFolders.join(', ')}`);
  }
  if (t.warnings.exitCode !== 0) failures.push(`warnings (exit ${t.warnings.exitCode}): ${t.warnings.lastLine}`);

  if (t.gate.exitCode !== 0 || !t.gate.lastLine.startsWith('GATE GREEN')) {
    failures.push(`gate (exit ${t.gate.exitCode}): ${t.gate.lastLine}`);
  } else {
    for (const target of TREES[key].targets) {
      if (!new RegExp(`\\b${target} cases=[1-9]`).test(t.gate.lastLine)) {
        failures.push(`the gate ran no case of ${target}: ${t.gate.lastLine}`);
      }
    }
  }
  for (const name of REQUIRED_CASES) {
    if (!t.gateCases.includes(name)) failures.push(`the gate did not run ${name}`);
  }

  for (const [plugin, run] of Object.entries(t.fingerprints)) {
    if (run.exitCode !== 0) failures.push(`${FINGERPRINT_CASES[plugin]} (exit ${run.exitCode}): ${run.lastLine}`);
  }
  return failures;
}

/**
 * The verdict. trees.off and trees.on: { switchProblems, build } and, after a green build, { buildLog, missingFolders,
 * warnings, gate, gateCases, fingerprints: { profundum, seraphis } }: buildLog the text of the log, gateCases the names of
 * the cases that ran, the steps as { exitCode, lastLine }, exitCode null when killed. compare: such a step per plugin, null
 * when a fingerprint is missing.
 * -> { passed, failures }
 */
export function judgeO17({ trees, compare }) {
  const failures = Object.entries(trees)
    .flatMap(([key, t]) => treeFailures(key, t).map((failure) => `${key.toUpperCase()} tree: ${failure}`));
  for (const plugin of Object.keys(FINGERPRINT_CASES)) {
    const run = compare[plugin];
    const label = `${plugin} fingerprints OFF against ON`;
    if (run) {
      if (run.exitCode !== 0) failures.push(`${label} (exit ${run.exitCode}): ${run.lastLine}`);
    } else if (haveFingerprints(trees, plugin)) {
      failures.push(`${label}: did not run`);
    }
  }
  return { passed: failures.length === 0, failures };
}

const haveFingerprints = (trees, plugin) => Object.values(trees).every((t) => t.fingerprints?.[plugin].exitCode === 0);

// ---- the lane ---------------------------------------------------------------------------------------------------------

// Steps 1 to 4 for one tree; fills its part of the record. The build log's text stays out of the record.
function runTree(key, t, base) {
  const { dir, targets, objectFolders, shardLogs, fingerprintDir } = TREES[key];
  t.switchesBefore = readSwitches(readCache(dir));
  for (const folder of objectFolders) {
    fs.rmSync(objectFolderPath(key, folder), { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
  }
  t.build = buildTree(key);
  t.switchesAfter = readSwitches(readCache(dir));
  t.switchProblems = switchProblems(key, t.switchesAfter, t.switchesBefore);
  if (t.build.exitCode !== 0) return;
  t.missingFolders = objectFolders.filter((folder) => !fs.existsSync(objectFolderPath(key, folder)));
  t.binaries = hashBinaries(Object.fromEntries(targets.map((target) => [target, binary(key, target)]))).binaries;
  t.warnings = warningCheck(t.build.log, `${OUT}/warnings-${key}.log`);

  fs.rmSync(shardLogs, { recursive: true, force: true }); // no shard log of an earlier run stays beside this one's
  t.gate = runLogged(process.execPath, gateArgs(key, base), `${OUT}/gate-${key}.log`);
  t.gateCases = fs.existsSync(abs(caseList(key))) ? ranCases(fs.readFileSync(abs(caseList(key)), 'utf8')) : [];

  fs.rmSync(fingerprintDir, { recursive: true, force: true }); // no fingerprint of an earlier run is compared
  fs.mkdirSync(fingerprintDir, { recursive: true });
  t.fingerprints = Object.fromEntries(Object.keys(FINGERPRINT_CASES).map((plugin) => [plugin,
    runLogged(process.execPath, fingerprintArgs(key, plugin), `${OUT}/fingerprint-${plugin}-${key}.log`,
      { env: { ...process.env, BLOCK_RATE_FINGERPRINT_DIR: fingerprintDir } })]));
}

// Steps 1 to 5; fills the record and returns the failures, empty when the lane passed.
function runSteps(record) {
  for (const key of Object.keys(TREES)) {
    record.trees[key] = {};
    runTree(key, record.trees[key], record.phaseBase);
  }
  for (const plugin of Object.keys(FINGERPRINT_CASES)) {
    record.compare[plugin] = haveFingerprints(record.trees, plugin)
      ? runLogged(process.execPath, compareArgs(plugin), `${OUT}/compare-${plugin}.log`) : null;
  }
  const trees = Object.fromEntries(Object.entries(record.trees)
    .map(([key, t]) => [key, { ...t, buildLog: fs.readFileSync(abs(t.build.log), 'utf8') }]));
  return judgeO17({ trees, compare: record.compare }).failures;
}

// Runs the lane and writes its record; returns the exit code.
function runLane(head, base) {
  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base, filter: FILTER, trees: {}, compare: {},
  };
  let failures;
  try {
    failures = runSteps(record);
  } catch (err) {
    failures = [err.message];
  }

  record.finishedAt = new Date().toISOString();
  record.failures = failures;
  record.passed = failures.length === 0;
  record.lastLine = record.passed
    ? `lane-o17: PASS OFF ${record.trees.off.gate.lastLine} | ON ${record.trees.on.gate.lastLine} | `
      + Object.entries(record.compare).map(([plugin, run]) => `${plugin} ${run.lastLine}`).join(' | ')
    : `lane-o17: FAIL ${failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

/** The command line; returns the exit code. `readStatus` (git's porcelain text) and `startLane` are for the tests. */
export function main(argv, { readStatus, startLane = runLane } = {}) {
  if (argv.length !== 0) {
    console.error(`lane-o17: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  let head;
  let base;
  try {
    requireCommittedSources(readStatus);
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    const problems = Object.entries(TREES).flatMap(([key, { dir }]) => switchProblems(key, readSwitches(readCache(dir))));
    if (problems.length > 0) throw new Error(problems.join('; '));
    head = headCommit();
    base = phaseBase();
  } catch (err) {
    console.log(`lane-o17: refused: ${err.message}`);
    return 2;
  }
  return startLane(head, base);
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
