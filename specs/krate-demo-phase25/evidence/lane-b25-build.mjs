// lane-b25-build.mjs -- lane B25: a clean build of the demo host, the fixture and their tests, the hidden Profundum case and
// the two pacing cases (specs/krate-demo-phase25 tasks.md T021; plan §10.1; SC-017, SC-019 (build part), SC-020).
// Run by the main loop after the code is committed, nothing else running; never by an agent. Builds in the phase tree only,
// whose two install switches are OFF, so it installs nothing. It never builds Profundum. Reads no stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase25/evidence/lane-b25-build.mjs        (no arguments)
//
// Steps, in order:
//   1. preconditions, before anything is started or written: no uncommitted source; both install switches of the phase tree
//      OFF; no build or test running; CMake answers; the Profundum bundle present, with the SHA-256 of records/start.md;
//   2. the listing of the system folders;
//   3. the object folders deleted, each by its full name; one capped build of the four targets; the warning check on its
//      log; a compile line for every C++ file the phase changed, so that "no warning" says something;
//   4. KrateDemoHostProfundum_Controllers by name, with KRATE_DEMO_PROFUNDUM_VST3 naming the bundle of the phase tree;
//   5. the listing again, equal to the first; the bundle hashed again; the install switches read again;
//   6. after 20 s without load, alone and one after the other: the two pacing cases of SC-020.
// Record: records/lane-b25/: result.json (HEAD, phase base, the binaries as { path, sha256 }, every check, the P5-01-RESULT
// lines, passed), build.log, warnings.log, profundum.log, pacing.log. The two listing-*.json hold real paths of this machine
// and stay local (.gitignore).
//
// Exit codes: 0 passed; 1 a check failed (the last line names it); 2 usage or a failed precondition (nothing started,
// nothing written, the earlier record stays). A missed pacing bar is a defect; it is never answered by a wider bar.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

import {
  cappedBuild, caseCount, CMAKE, requireCommittedSources, runLogged, warningCheck,
} from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import { BINARIES, missingCompileLines } from '../../krate-demo-phase12/evidence/lane-b12-build.mjs';
import {
  abs, busyMachine, checkInstallsOff, checkList, compareListings, errText, headCommit, listing, PHASE_TREE, phaseBase,
  RECORDS_DIR, referenceBundleSha, requireTool, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase25/evidence/lane-b25-build.mjs';
const LANE = 'lane-b25-build';
const TARGETS = ['krate_demo_host', 'krate_demo_host_tests', 'KrateDemoFixture', 'krate_demo_fixture_tests'];
const BUNDLE = `${PHASE_TREE}/VST3/Release/Profundum.vst3`; // by explicit path, never a system folder
const PROFUNDUM_CASE = 'KrateDemoHostProfundum_Controllers';
const PACING_CASES = ['KrateDemoHost_RealtimePacingBound', 'KrateDemoHost_RealtimePacingWithControllers'];
const RESULT_PREFIX = 'P5-01-RESULT ';
const SETTLE_MS = 20_000;

const APP_TREE = `${PHASE_TREE}/apps/krate-demo`;
// The object folders of the four targets, in the order of TARGETS.
export const OBJECT_DIRS = [
  `${APP_TREE}/host/krate_demo_host.dir/Release`,
  `${APP_TREE}/host/tests/krate_demo_host_tests.dir/Release`,
  `${APP_TREE}/fixture-plugin/KrateDemoFixture.dir/Release`,
  `${APP_TREE}/fixture-plugin/tests/krate_demo_fixture_tests.dir/Release`,
];
// The two core libraries the four targets link. Nearly every source of the host and the fixture is compiled there, so
// SC-019's "from deleted object files" needs them too.
export const CORE_OBJECT_DIRS = [
  `${APP_TREE}/host/krate_demo_host_core.dir/Release`,
  `${APP_TREE}/fixture-plugin/krate_demo_fixture_core.dir/Release`,
];

const PLANNED = {
  build: 'the four targets built from no object files',
  'build.warnings': 'no compiler warning in the build log',
  'build.compiled': 'a compile line for every C++ file the phase changed',
  'build.binaries': 'the four built binaries and the Profundum bundle present',
  profundum: `${PROFUNDUM_CASE} ran once and passed`,
  listing: 'the system folders unchanged',
  bundle: 'the Profundum bundle unchanged',
  installs: 'both install switches still OFF',
  ...Object.fromEntries(PACING_CASES.map((name) => [`pacing.${name}`, `${name} ran once and kept its bars`])),
};

/** The C++ files of the application that changed from `base` to `head` and still exist. */
function changedSources(base, head) {
  const r = spawnSync('git', ['diff', '--name-only', '--diff-filter=d', base, head, '--', 'apps/krate-demo/*.cpp'], {
    cwd: abs('.'), encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20,
  });
  if (r.error || r.status !== 0) throw new Error(`git diff ${base} ${head} failed: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout.split('\n').filter((line) => line !== '');
}

/** The figures a pacing case printed about itself; null when there is no such line, or no whole one. */
function pacingResult(text, name) {
  for (const line of text.split(/\r?\n/)) {
    if (!line.startsWith(RESULT_PREFIX)) continue;
    try {
      const result = JSON.parse(line.slice(RESULT_PREFIX.length));
      if (result.case === name) return result;
    } catch {
      // A line that was cut off holds no figures.
    }
  }
  return null;
}

/** The lane; gives the exit code. The seams are for the tests; `repo` is where a repository-relative path starts. */
export async function main(argv, {
  repo = '', say = console.log, busy = busyMachine, tool = requireTool, committed = requireCommittedSources,
  head = headCommit, reference = referenceBundleSha, changed = changedSources, list = listing, compare = compareListings,
  build = cappedBuild, warnings = warningCheck, run = runLogged, settle = delay,
} = {}) {
  const at = (p) => path.posix.join(repo, p);
  const bundleSha = () => (fs.existsSync(abs(at(BINARIES.profundum))) ? sha256File(at(BINARIES.profundum)) : null);

  // ---- 1. preconditions ---------------------------------------------------------------------------------------------
  let record;
  let bundleBefore;
  try {
    if (argv.length !== 0) throw new Error(`unexpected argument "${argv[0]}"; usage: node ${SCRIPT} (no arguments)`);
    committed();
    checkInstallsOff(at(`${PHASE_TREE}/CMakeCache.txt`));
    const why = busy();
    if (why) throw new Error(`the machine is busy: ${why}`);
    tool('cmake', [CMAKE, '--version'], 'cmake version');
    bundleBefore = bundleSha();
    if (bundleBefore === null) throw new Error(`${BINARIES.profundum} is missing`);
    const wanted = reference();
    if (bundleBefore !== wanted) {
      throw new Error(`${BINARIES.profundum} has the SHA-256 ${bundleBefore}, this phase works with ${wanted} (records/start.md)`);
    }
    const commit = head();
    const base = phaseBase();
    record = {
      schemaVersion: 1, lane: 'b25', script: SCRIPT, startedAt: new Date().toISOString(), head: commit, phaseBase: base,
      passed: false, changedSources: changed(base, commit), binaries: {}, build: null, warnings: null, profundum: null,
      listings: null, pacing: [],
    };
  } catch (err) {
    say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  const out = at(`${RECORDS_DIR}/lane-b25`);
  fs.rmSync(abs(out), { recursive: true, force: true });
  fs.mkdirSync(abs(out), { recursive: true });
  const { check, finish } = checkList(LANE, PLANNED, say);
  const readLog = (file) => fs.readFileSync(abs(file), 'utf8');

  // ---- 2. the system folders before ---------------------------------------------------------------------------------
  const [before, after] = [`${out}/listing-before.json`, `${out}/listing-after.json`];
  list(before);

  // ---- 3. one capped build from no object files ---------------------------------------------------------------------
  for (const dir of [...OBJECT_DIRS, ...CORE_OBJECT_DIRS]) {
    fs.rmSync(abs(at(dir)), { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
  }
  record.build = build(at(PHASE_TREE), TARGETS, `${out}/build.log`);
  if (check('build', record.build.exitCode === 0, record.build)) {
    record.warnings = warnings(record.build.log, `${out}/warnings.log`);
    check('build.warnings', record.warnings.exitCode === 0, record.warnings);
    const missingLines = missingCompileLines(readLog(record.build.log), record.changedSources);
    check('build.compiled', record.changedSources.length > 0 && missingLines.length === 0,
      { changed: record.changedSources.length, withoutCompileLine: missingLines });

    const missing = [];
    for (const [key, file] of Object.entries(BINARIES)) {
      if (fs.existsSync(abs(at(file)))) record.binaries[key] = { path: file, sha256: sha256File(at(file)) };
      else missing.push(file);
    }
    check('build.binaries', missing.length === 0, { missing });
  }

  // One case by its full name -> { ended, text }.
  const tests = record.binaries.krateDemoHostTests;
  const runCase = (name, log, options) => {
    const child = run(abs(at(tests.path)), [name], log, options);
    const text = readLog(log);
    return { ended: { case: name, ...child, cases: caseCount(text) }, text };
  };
  const passedOnce = ({ exitCode, cases }) => exitCode === 0 && cases === 1;

  // ---- 4. Profundum -------------------------------------------------------------------------------------------------
  if (tests) {
    const env = { ...process.env, KRATE_DEMO_PROFUNDUM_VST3: abs(at(BUNDLE)) };
    record.profundum = runCase(PROFUNDUM_CASE, `${out}/profundum.log`, { env }).ended;
    check('profundum', passedOnce(record.profundum), record.profundum);
  }

  // ---- 5. the system folders, the bundle and the switches after -----------------------------------------------------
  list(after);
  record.listings = compare(before, after); // a listing that was not written is not identical
  check('listing', record.listings.identical, record.listings.lines.slice(0, 5));
  const bundleAfter = bundleSha();
  check('bundle', bundleAfter === bundleBefore, { before: bundleBefore, after: bundleAfter });
  let switches = null;
  try {
    checkInstallsOff(at(`${PHASE_TREE}/CMakeCache.txt`));
  } catch (err) {
    switches = errText(err);
  }
  check('installs', switches === null, switches);

  // ---- 6. the timing cases, alone -----------------------------------------------------------------------------------
  if (tests) {
    await settle(SETTLE_MS);
    const log = `${out}/pacing.log`;
    let both = '';
    for (const name of PACING_CASES) {
      const { ended, text } = runCase(name, log);
      both += text;
      const result = pacingResult(text, name);
      record.pacing.push({ ...ended, result });
      check(`pacing.${name}`, passedOnce(ended) && result?.pass === true, { ...ended, result });
    }
    fs.writeFileSync(abs(log), both); // the second run had replaced the log of the first
  }

  // ---- the record ---------------------------------------------------------------------------------------------------
  const { checks, pass, lastLine } = finish(null);
  Object.assign(record, { passed: pass, checks, lastLine, finishedAt: new Date().toISOString() });
  writeJson(`${out}/result.json`, record);
  say(`record ${out}/result.json`);
  say(lastLine);
  return pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
