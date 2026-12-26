// lane-w17.mjs -- lane W17: the real windows of the fixture, Profundum and Seraphis on the new build (specs/krate-demo-phase17
// tasks.md T048; plan §10, both "W17" entries; spec "Lane W17, step by step"; SC-030, the window half of SC-033). Run by the
// main loop only, after lane B17 passed for HEAD, on the user's unlocked desktop with notifications off and with their
// agreement; never by an agent. Builds nothing, installs nothing, reads no stdin, asks nothing, generates no input.
//
// CLI: node specs/krate-demo-phase17/evidence/lane-w17.mjs --check | --fixture | --judge | --restore
//
// The window lanes of Phases 11 and 13 run again with their own scripts, unchanged. Those scripts overwrite the committed
// records of closed phases, so this script moves the new records to its own folder and puts the old ones back:
//   --check    first: the four folders of LANES are committed and unchanged. Otherwise exit 2, and nothing may start.
//   --fixture  the fixture's window case (tests/host-real/presentation-fixture.test.ts) on lane B17's binaries.
//   then       lane-b11-build.mjs and lane-w11-window.mjs of Phase 11, lane-b13-build.mjs and lane-w13-window.mjs of
//              Phase 13; the main loop answers every line of both judgement.md; lane-w13-window.mjs --judge.
//   --judge    last: all four records passed for HEAD, 28 and 38 lines, each "yes" with the SHA-256 of its PNG, and the
//              fixture's case green for HEAD. Copies the four folders, compares each copy with its original, and only then
//              restores the folders, also when the judgement failed.
//   --restore  the same restore by hand, when a step before --judge failed or was aborted. It discards what that step wrote.
// No commit is made between the first and the last step: the records name HEAD.
//
// The restore: `git restore` for the tracked files, then the files that git lists as untracked in the four folders are
// deleted one by one. Files that git ignores (listing-*.json, real paths of this machine) are neither copied nor deleted:
// git could not bring one back.
//
// Record: records/lane-w17/: fixture-window.log, fixture-window.json, result.json and the copies lane-{b11,w11,b13,w13}/.
//
// Exit codes: 0 passed; 1 a check failed (the last line names it); 2 usage or a failed precondition (nothing changed).
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, busyMachine, hashBinaries, headCommit, PHASE_TREE, phaseBase, RECORDS_DIR, REPO_ROOT, requireCommittedSources,
  requireLaneRecord, runLogged, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase17/evidence/lane-w17.mjs';
const OUT = `${RECORDS_DIR}/lane-w17`;
const FIXTURE_RECORD = `${OUT}/fixture-window.json`;
const APP_DIR = 'apps/krate-demo';

const lane = (phase, name, frames) => ({ name, frames, folder: `specs/krate-demo-phase${phase}/evidence/records/${name}` });
/** The four record folders; `frames` is the number of lines a window lane's judgement.md must have. */
export const LANES = Object.freeze([
  lane(11, 'lane-b11', null), lane(11, 'lane-w11', 28), lane(13, 'lane-b13', null), lane(13, 'lane-w13', 38),
]);
const FOLDERS = LANES.map(({ folder }) => folder);

const isListing = (file) => /^listing-.*\.json$/.test(path.posix.basename(file));

// ---- git --------------------------------------------------------------------------------------------------------------

/** The environment without git's own variables: a GIT_DIR of a calling hook would redirect every command here. */
export const gitEnv = (base = process.env) => Object.fromEntries(
  Object.entries(base).filter(([name]) => !name.toUpperCase().startsWith('GIT_')));

function git(repo, ...args) {
  const r = spawnSync('git', args, { cwd: repo, env: gitEnv(), encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
  if (r.error || r.status !== 0) throw new Error(`git ${args[0]} failed: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout;
}

/** git's status lines of the four folders, new files included; empty when nothing is uncommitted. */
const changedRecords = (repo) => git(repo, 'status', '--porcelain=v1', '--untracked-files=all', '--', ...FOLDERS)
  .split(/\r?\n/).filter((line) => line !== '');

/** Brings the four folders back from git. -> { deleted, problems }; without a problem git shows no change in them. */
function restoreRecords(repo) {
  const deleted = [];
  const problems = [];
  for (const folder of FOLDERS) {
    try {
      git(repo, 'restore', '--', folder);
      const created = git(repo, 'ls-files', '--others', '--exclude-standard', '-z', '--', folder).split('\0').filter((f) => f !== '');
      for (const file of created) {
        if (!file.startsWith(`${folder}/`)) throw new Error(`${file} is not in the folder`);
        fs.rmSync(path.join(repo, file));
        deleted.push(file);
      }
    } catch (err) {
      problems.push(`${folder}: ${err.message}`);
    }
  }
  try {
    problems.push(...changedRecords(repo).map((line) => `git still shows "${line}"`));
  } catch (err) {
    problems.push(err.message);
  }
  return { deleted, problems };
}

// ---- the judgement ----------------------------------------------------------------------------------------------------

const readRecord = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));

/** The files below `dir`, relative and with forward slashes, sorted; none when there is no such folder. */
function filesIn(dir) {
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir, { recursive: true, withFileTypes: true }).filter((entry) => !entry.isDirectory())
    .map((entry) => path.relative(dir, path.join(entry.parentPath, entry.name)).replaceAll('\\', '/')).sort();
}

/** The frame lines of a judgement.md: [{ file, sha256, answer }]. */
const parseJudgement = (text) => text.split(/\r?\n/).map((line) => line.split('|').map((cell) => cell.trim()))
  .filter((cells) => cells.length >= 6 && /^`zoom-\d+\/[^`/\\]+\.png`$/.test(cells[1]))
  .map((cells) => ({ file: cells[1].slice(1, -1), sha256: cells[3], answer: cells[4].toLowerCase() }));

/** Why the answers in `dir` are not `frames` times yes, one for each PNG in it; empty when they are. */
function judgementProblems(dir, frames) {
  const rows = parseJudgement(fs.readFileSync(path.join(dir, 'judgement.md'), 'utf8'));
  const problems = rows.length === frames ? [] : [`${rows.length} lines in judgement.md, required are ${frames}`];
  const lines = Map.groupBy(rows, ({ file }) => file);
  for (const [file, own] of lines) {
    if (own.length > 1) problems.push(`${file}: ${own.length} lines in judgement.md`);
    const png = path.join(dir, file);
    if (!fs.existsSync(png)) problems.push(`${file}: the PNG is missing`);
    else if (own.some(({ sha256 }) => sha256 !== sha256File(png))) problems.push(`${file}: the line does not hold the SHA-256 of the PNG`);
    const other = own.find(({ answer }) => answer !== 'yes');
    if (other) problems.push(`${file}: the answer is "${other.answer}"`);
  }
  problems.push(...filesIn(dir).filter((file) => file.endsWith('.png') && !lines.has(file)).map((file) => `${file}: no line in judgement.md`));
  return problems;
}

/** The problems of one lane's new record for the commit `head`. */
function laneProblems(repo, { folder, frames }, head) {
  const dir = path.join(repo, folder);
  const problems = [];
  try {
    const record = readRecord(path.join(dir, 'result.json'));
    if (record.head !== head) problems.push(`the record names HEAD ${record.head ?? '(none)'}, required is ${head}`);
    if (record.passed !== true) problems.push(`the record did not pass: ${record.lastLine ?? 'no last line'}`);
  } catch (err) {
    problems.push(`result.json: ${err.message}`);
  }
  if (frames !== null) {
    try {
      problems.push(...judgementProblems(dir, frames));
    } catch (err) {
      problems.push(`judgement.md: ${err.message}`);
    }
  }
  return problems;
}

/** The record of --fixture and why it is not green for `head`. */
function fixtureVerdict(repo, head) {
  try {
    const record = readRecord(path.join(repo, FIXTURE_RECORD));
    const problems = [];
    if (record.head !== head) problems.push(`the record names HEAD ${record.head ?? '(none)'}, required is ${head}`);
    if (record.exitCode !== 0) problems.push(`exit ${record.exitCode}, required is 0`);
    return { record, problems };
  } catch (err) {
    return { record: null, problems: [`run --fixture first (${err.message})`] };
  }
}

/** Copies one folder without its listings, in place of an earlier copy, and compares. -> what differs */
function copyRecord(repo, { name, folder }, copyFile) {
  const [from, to] = [path.join(repo, folder), path.join(repo, OUT, name)];
  try {
    fs.rmSync(to, { recursive: true, force: true });
    const files = filesIn(from).filter((file) => !isListing(file));
    for (const file of files) {
      fs.mkdirSync(path.dirname(path.join(to, file)), { recursive: true });
      copyFile(path.join(from, file), path.join(to, file));
    }
    const copied = filesIn(to);
    return [
      ...files.filter((file) => !copied.includes(file) || sha256File(path.join(to, file)) !== sha256File(path.join(from, file))),
      ...copied.filter((file) => !files.includes(file)),
    ].map((file) => `the copy of ${file} is not the original`);
  } catch (err) {
    return [`the copy failed: ${err.message}`];
  }
}

// ---- the four calls: each gives the exit code ---------------------------------------------------------------------------

function check(repo, say) {
  try {
    const changed = changedRecords(repo);
    if (changed.length > 0) throw new Error(`${changed.length} uncommitted change(s) in the records: ${changed.slice(0, 10).join(', ')}`);
    const absent = FOLDERS.filter((folder) => git(repo, 'ls-files', '--', folder) === '');
    if (absent.length > 0) throw new Error(`no committed record in ${absent.join(', ')}`);
  } catch (err) {
    say(`lane-w17: refused: ${err.message}`);
    return 2;
  }
  say('lane-w17: the four record folders of Phases 11 and 13 are committed and unchanged');
  return 0;
}

const HOST_EXE = `${PHASE_TREE}/bin/Release/krate_demo_host.exe`;
const FIXTURE_BUNDLE = `${PHASE_TREE}/VST3/Release/KrateDemoFixture.vst3`; // the build tree, never a system folder

// The keys of lane B17's record.
const FIXTURE_BINARIES = {
  krateDemoHost: HOST_EXE, krateDemoFixture: `${FIXTURE_BUNDLE}/Contents/x86_64-win/KrateDemoFixture.vst3`,
};

/** The two binaries that are missing on disk or are not the ones lane B17 recorded; both maps are { key: { path, sha256 } }. */
export const staleBinaries = (recorded, onDisk) => Object.entries(FIXTURE_BINARIES)
  .filter(([key]) => !onDisk[key] || onDisk[key].sha256 !== recorded?.[key]?.sha256).map(([, file]) => file);

/** `npm run test:host -- <the window case>` in apps/krate-demo; npm's own script, since Node starts no .cmd without a shell. */
export function fixtureCommand(baseEnv = process.env) {
  return {
    command: process.execPath,
    args: [path.join(path.dirname(process.execPath), 'node_modules/npm/bin/npm-cli.js'), '--prefix', APP_DIR,
      'run', 'test:host', '--', 'tests/host-real/presentation-fixture.test.ts'],
    env: {
      ...baseEnv,
      KRATE_DEMO_HOST_EXE: abs(HOST_EXE),
      KRATE_DEMO_FIXTURE_VST3: abs(FIXTURE_BUNDLE),
      KRATE_DEMO_PRESENTATION_EDITOR: '1',
    },
  };
}

// Opens a real window of this repository's build, so it takes no other repository and no test calls it.
function fixture(say) {
  const { command, args, env } = fixtureCommand();
  const record = { script: SCRIPT, startedAt: new Date().toISOString() };
  try {
    if (process.platform !== 'win32') throw new Error('this lane runs on the Windows desktop only');
    record.head = headCommit();
    record.phaseBase = phaseBase();
    const b17 = requireLaneRecord('B17', record.head);
    requireCommittedSources();
    record.binaries = hashBinaries(FIXTURE_BINARIES).binaries;
    const stale = staleBinaries(b17.binaries, record.binaries);
    if (stale.length > 0) throw new Error(`run lane B17 first (not the files it built: ${stale.join(', ')})`);
    if (!fs.existsSync(abs(`${APP_DIR}/node_modules`))) throw new Error(`${APP_DIR}/node_modules is missing: run npm ci there`);
    if (!fs.existsSync(args[0])) throw new Error(`${args[0]} is missing`);
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
  } catch (err) {
    say(`lane-w17: refused: ${err.message}`);
    return 2;
  }
  fs.rmSync(abs(FIXTURE_RECORD), { force: true }); // an interrupted run leaves no green record behind
  Object.assign(record, runLogged(command, args, `${OUT}/fixture-window.log`, { env }), { finishedAt: new Date().toISOString() });
  record.passed = record.exitCode === 0;
  writeJson(FIXTURE_RECORD, record);
  say(`record ${FIXTURE_RECORD}`);
  say(`lane-w17: the fixture's window case: ${record.passed ? 'PASS' : 'FAIL'} exit ${record.exitCode}`);
  return record.passed ? 0 : 1;
}

function judge(repo, say, copyFile) {
  const record = { script: SCRIPT, judgedAt: new Date().toISOString() };
  try {
    record.head = git(repo, 'rev-parse', 'HEAD').trim();
    record.phaseBase = phaseBase(fs.readFileSync(path.join(repo, RECORDS_DIR, 'start.md'), 'utf8'));
    // After a --judge or --restore the folders hold the old records: judging those would replace a verdict and its copies.
    if (changedRecords(repo).length === 0) throw new Error('the four folders hold the committed records, there is no new one to judge');
  } catch (err) {
    say(`lane-w17: refused: ${err.message}`);
    return 2;
  }

  const fixtureWindow = fixtureVerdict(repo, record.head);
  const failures = fixtureWindow.problems.map((problem) => `fixture window: ${problem}`);
  record.fixtureWindow = fixtureWindow.record;
  record.lanes = {};
  const copyProblems = [];
  for (const one of LANES) {
    const problems = laneProblems(repo, one, record.head);
    record.lanes[one.name] = { from: one.folder, copy: `${OUT}/${one.name}`, frames: one.frames, problems };
    failures.push(...problems.map((problem) => `${one.name}: ${problem}`));
    copyProblems.push(...copyRecord(repo, one, copyFile).map((problem) => `${one.name}: ${problem}`));
  }
  failures.push(...copyProblems);

  // Until the copies are proven, the four folders hold the only new records.
  if (copyProblems.length === 0) {
    record.restore = restoreRecords(repo);
    failures.push(...record.restore.problems.map((problem) => `restore: ${problem}`));
  } else {
    record.restore = null;
    failures.push('the four folders were not restored: save what is wanted, then run --restore');
  }

  record.failures = failures;
  record.passed = failures.length === 0;
  const [w11, w13] = LANES.flatMap(({ frames }) => frames ?? []);
  record.lastLine = record.passed
    ? `lane-w17: PASS ${w11} of ${w11} and ${w13} of ${w13} frames judged yes, records of Phases 11 and 13 unchanged`
    : `lane-w17: FAIL ${failures.join('; ')}`;
  writeJson(path.join(repo, OUT, 'result.json'), record);
  say(`record ${OUT}/result.json`);
  say(record.lastLine);
  return record.passed ? 0 : 1;
}

function restore(repo, say) {
  const { deleted, problems } = restoreRecords(repo);
  for (const file of deleted) say(`deleted ${file}`);
  say(problems.length === 0
    ? 'lane-w17: the four record folders of Phases 11 and 13 are as committed'
    : `lane-w17: FAIL restore: ${problems.join('; ')}`);
  return problems.length === 0 ? 0 : 1;
}

/** The command line; returns the exit code. `repo`, `say` and `copyFile` are for the tests. */
export function main(argv, { repo = REPO_ROOT, say = console.log, copyFile = fs.copyFileSync } = {}) {
  const calls = {
    '--check': () => check(repo, say),
    '--fixture': () => fixture(say),
    '--judge': () => judge(repo, say, copyFile),
    '--restore': () => restore(repo, say),
  };
  if (argv.length !== 1 || !Object.hasOwn(calls, argv[0])) {
    say(`usage: node ${SCRIPT} ${Object.keys(calls).join(' | ')}`);
    return 2;
  }
  return calls[argv[0]]();
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
