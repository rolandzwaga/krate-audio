// lane-s27-compare.mjs -- lane S27: the plugins look, register and save as before Phase 27, and the two-window cases are
// fast enough (specs/krate-demo-phase27 tasks.md T091; plan 10, row S27; SC-008 third bullet, SC-011, SC-016). Run by the
// main loop, nothing else running, never by an agent. Installs nothing, opens no window, downloads nothing. Reads no
// stdin, asks nothing. It can take more than two hours: start it detached with a log and watch the log's last line.
//
// CLI: node specs/krate-demo-phase27/evidence/lane-s27-compare.mjs [--before-w27]
//   --before-w27: lane W27 is still open (it waits for the user), so a passed P27 is enough. W27 needs the OFF tree
//   afterwards, so it stays then.
//
// Steps, in order; a failing one of 1 and 2 ends the run:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; no uncommitted source; the
//     record of lane W27 (or P27, see above) passed for HEAD; the source areas of the comparison base equal the phase
//     base's; the three switches of OFF_TREE are OFF; plugins/<p>/images/ as at the phase base; BASE_TREE does not exist;
//   1. the comparison base in a clone of its own, BASE_TREE, with the SDK submodules from the local copies. This
//      repository is only read, and its .git/config is compared byte for byte. The clone gets the version.json files of the
//      end, because the editors show the version (the user bumped all nine on 2026-12-28);
//   2. a tree in the clone configured with the three switches OFF and read back; one capped build of the nine test
//      programs there and one in OFF_TREE, which is the end of the phase;
//   3. base, end, base again: per plugin the file of <Plugin>_StateFingerprint and tools/gen-screenshots.js, each behind
//      a test profile, into a folder inside BASE_TREE, never into plugins/<p>/images/;
//   4. both base sides must be byte-equal, else NO RESULT: then the machine changed them, and the run is repeated. The
//      end must equal the base: a fingerprint in every byte, an image in every pixel, tolerance 0;
//   5. each <Plugin>_EditorWindows (or its parts by close order) and <Plugin>_TwoInstances alone, at most 5 s (Disrumpo 20 s);
//   6. plugins/<p>/images/ again;
//   7. after a pass BASE_TREE and OFF_TREE are deleted. After a red both stay, with the images and fingerprints in
//      OUTPUT; BASE_TREE must be deleted by its full name before the lane runs again.
// Record: records/lane-s27/result.json (HEAD, both bases, every step, a row per file, every time, passed) and the logs.
//
// Exit codes: 0 passed; 1 a check failed or NO RESULT (the last line names which); 2 usage or a failed precondition
// (nothing started, nothing written).
import { spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

import {
  abs, BASE_TREE, busyMachine, cappedBuild, checkSwitches, CMAKE, comparisonBase, exitFailures, hashBinaries, headCommit,
  OFF_TREE, offConfigureArgs, PHASE_TREE, phaseBase, PLUGINS, readCache, RECORDS_DIR, removeTree, REPO_ROOT,
  requireCommittedSources, requireLaneRecord, requireTool, runLogged, writeJson,
} from './lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = 'specs/krate-demo-phase27/evidence/lane-s27-compare.mjs';
const FLAG = '--before-w27';
const OUT = `${RECORDS_DIR}/lane-s27`;
const REPO = REPO_ROOT.replaceAll('\\', '/'); // for git
const SDK = 'extern/vst3sdk';
export const SDK_SUBMODULES = ['base', 'cmake', 'doc', 'pluginterfaces', 'public.sdk', 'tutorials', 'vstgui4'];

const BASE_BUILD = `${BASE_TREE}/build/off`;
export const OUTPUT = `${BASE_TREE}/lane-s27`; // goes with the clone
export const TARGETS = PLUGINS.map((p) => p.target);

/** The order of the measurements; `end` is this repository at HEAD. */
export const SIDES = ['base', 'end', 'baseAgain'];
const LABELS = { base: 'first base', end: 'end', baseAgain: 'second base' };
const buildOf = (side) => (side === 'end' ? OFF_TREE : BASE_BUILD);
const programOf = (tree, target) => `${tree}/bin/Release/${target}.exe`;

export const FINGERPRINT = 'state-fingerprint.txt';
const FINGERPRINT_VARIABLE = 'KRATE_STATE_FINGERPRINT_OUT'; // tests/test_helpers/state_fingerprint_probe.h
export const fingerprintFile = (output, side, folder) => `${output}/${side}/${folder}/${FINGERPRINT}`;
export const imageFolder = (output, side, folder) => `${output}/${side}/${folder}/images`;

const MAX_SECONDS = 5; // SC-016
const MAX_SECONDS_DISRUMPO = 20; // SC-016, user ruling of 2026-12-28
const GIT_GUARD_MS = 30 * 60_000; // hang guards, not timing bars
const CASE_GUARD_MS = 10 * 60_000;

const linesOf = (text) => text.split(/\r?\n/).filter((line) => line.trim() !== '');

// ---- git --------------------------------------------------------------------------------------------------------------

/**
 * The environment of git and of the base configure, from a copy of baseEnv: no inherited GIT_ variable, because GIT_DIR
 * would send a git config into the repository, and no transport but file (https://git-scm.com/docs/git,
 * GIT_ALLOW_PROTOCOL), so nothing can be downloaded.
 */
export function gitEnv(baseEnv = process.env) {
  const kept = Object.entries(baseEnv).filter(([key]) => !key.toUpperCase().startsWith('GIT_'));
  return { ...Object.fromEntries(kept), GIT_ALLOW_PROTOCOL: 'file' };
}

// Runs git and returns its output; throws unless it exits 0. With `log` everything it prints is added to that file.
function git(args, { cwd = REPO_ROOT, log } = {}) {
  const r = spawnSync('git', args, {
    cwd, env: gitEnv(), encoding: 'utf8', windowsHide: true, timeout: GIT_GUARD_MS, maxBuffer: 64 << 20,
  });
  if (log) fs.appendFileSync(abs(log), `$ git ${args.join(' ')}\n${r.stdout ?? ''}${r.stderr ?? ''}`);
  if (r.status !== 0) {
    throw new Error(`git ${args.join(' ')}: exit ${r.status}, ${r.error?.message ?? linesOf(r.stderr ?? '').at(-1) ?? 'no message'}`);
  }
  return r.stdout;
}

/**
 * The git command lines that make the base checkout. --shared neither copies nor hard-links an object of the repository;
 * a linked worktree is not used, because its git config writes into the repository's own .git/config.
 */
export function checkoutCommands({ sha, repo = REPO, base = BASE_TREE }) {
  const sdk = `${base}/${SDK}`;
  const update = ['-c', 'protocol.file.allow=always', 'submodule', 'update'];
  return [
    ['clone', '--shared', '--no-checkout', repo, base],
    ['-C', base, 'checkout', '--detach', sha],
    ['-C', base, 'submodule', 'init'],
    ['-C', base, 'config', `submodule.${SDK}.url`, `file:///${repo}/${SDK}`],
    ['-C', base, ...update],
    ['-C', sdk, 'submodule', 'init'],
    ...SDK_SUBMODULES.map((name) => ['-C', sdk, 'config', `submodule.${name}.url`, `file:///${repo}/${SDK}/${name}`]),
    ['-C', sdk, ...update],
  ];
}

/**
 * Makes the checkout and returns the commits of its SDK submodules as ["<sha> <path>"]. Throws at the first failing
 * command, when they are not the commits checked out in the repository, and when its .git/config changed.
 */
export function runCheckout({ sha, repo = REPO, base = BASE_TREE, log }) {
  const readConfig = () => fs.readFileSync(`${repo}/.git/config`);
  const config = readConfig();
  const run = (args) => git(args, { cwd: path.dirname(base), log });
  for (const args of checkoutCommands({ sha, repo, base })) run(args);

  // `git submodule status` puts "+", "-" or "U" in front of one that is not at the recorded commit; it stays there.
  const commits = linesOf(run(['-C', `${base}/${SDK}`, 'submodule', 'status']))
    .map((line) => line.trim().split(' ').slice(0, 2).join(' '));
  const wanted = SDK_SUBMODULES.map((name) => `${run(['-C', `${repo}/${SDK}/${name}`, 'rev-parse', 'HEAD']).trim()} ${name}`);
  const different = [...wanted.filter((c) => !commits.includes(c)), ...commits.filter((c) => !wanted.includes(c))];
  if (different.length > 0) throw new Error(`the SDK submodules of the clone and of the repository differ: ${different.join(', ')}`);
  if (!readConfig().equals(config)) throw new Error('the .git/config of this repository changed during the checkout');
  return commits;
}

/** Gives the clone the version.json of every plugin of the repository: the pictures show the version. */
export function takeVersions({ repo = REPO, base = BASE_TREE } = {}) {
  for (const { folder } of PLUGINS) {
    const file = `plugins/${folder}/version.json`;
    fs.copyFileSync(`${repo}/${file}`, `${base}/${file}`);
  }
}

// ---- preconditions ----------------------------------------------------------------------------------------------------

/** The reason a command line is refused, or null. */
export function usageError(argv) {
  const other = argv.find((arg, i) => arg !== FLAG || i > 0);
  return other === undefined ? null : `unexpected argument "${other}"`;
}

/**
 * The lane whose passed record for `head` lets this one start: W27, or P27 when `beforeW27` is given and W27 has no record
 * for `head`. Throws the reason otherwise. A red W27 is not open. `readJson` is requireLaneRecord's.
 */
export function requireEarlierLane(head, beforeW27, readJson = (file) => JSON.parse(fs.readFileSync(abs(file), 'utf8'))) {
  let w27 = null;
  try {
    w27 = readJson(`${RECORDS_DIR}/lane-w27/result.json`);
  } catch {
    // no record: W27 is open
  }
  const name = beforeW27 && w27?.head !== head ? 'P27' : 'W27';
  requireLaneRecord(name, head, readJson);
  return name;
}

/** Throws when a source file of a plugin, of the shared code or of dsp/ differs between the two bases (FR-065). */
export function requireSameSources(phase, comparison, runGit = git) {
  const areas = [...PLUGINS.map((p) => `plugins/${p.folder}/src`), 'plugins/shared/src', 'dsp'];
  const changed = linesOf(runGit(['diff', '--name-only', phase, comparison, '--', ...areas]));
  if (changed.length > 0) {
    throw new Error(`${changed.length} source file(s) differ between the phase base and the comparison base: ${changed.slice(0, 10).join(', ')}`);
  }
}

/** The files below plugins/<p>/images/ that differ from the commit `base`, committed or not, and the new ones. */
export function changedImages(base, runGit = git) {
  const folders = PLUGINS.map((p) => `plugins/${p.folder}/images`);
  return [
    ...linesOf(runGit(['diff', '--name-only', base, '--', ...folders])),
    ...linesOf(runGit(['ls-files', '--others', '--', ...folders])),
  ];
}

// ---- the pixels of a PNG file -----------------------------------------------------------------------------------------

const PNG_SIGNATURE = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
const BYTES_PER_PIXEL = 4;

function paeth(left, above, corner) {
  const p = left + above - corner;
  const [toLeft, toAbove, toCorner] = [Math.abs(p - left), Math.abs(p - above), Math.abs(p - corner)];
  if (toLeft <= toAbove && toLeft <= toCorner) return left;
  return toAbove <= toCorner ? above : corner;
}

/**
 * { w, h, rgba } of a PNG file's bytes (https://www.w3.org/TR/png-3/, 5.3 chunks, 9.2 filters). Reads what the screenshot
 * cases write, 8-bit RGBA without interlacing; throws for every other file and a damaged one.
 */
export function decodePng(bytes) {
  if (!bytes.subarray(0, 8).equals(PNG_SIGNATURE)) throw new Error('not a PNG file');
  const w = bytes.readUInt32BE(16);
  const h = bytes.readUInt32BE(20);
  const [depth, colour, , , interlace] = bytes.subarray(24, 29);
  if (depth !== 8 || colour !== 6 || interlace !== 0) {
    throw new Error(`depth ${depth}, colour type ${colour}, interlace ${interlace}: not 8-bit RGBA without interlacing`);
  }
  const data = [];
  for (let at = 8, type = ''; type !== 'IEND';) {
    const length = bytes.readUInt32BE(at); // throws at the end of a file without IEND
    type = bytes.toString('latin1', at + 4, at + 8);
    if (type === 'IDAT') data.push(bytes.subarray(at + 8, at + 8 + length));
    at += length + 12;
  }
  const raw = zlib.inflateSync(Buffer.concat(data));
  const stride = w * BYTES_PER_PIXEL;
  if (raw.length !== h * (stride + 1)) throw new Error(`${raw.length} bytes decoded, expected ${h} rows of ${stride + 1}`);

  const rgba = Buffer.alloc(h * stride);
  for (let y = 0; y < h; y++) {
    const filter = raw[y * (stride + 1)];
    if (filter > 4) throw new Error(`row ${y} has the unknown filter ${filter}`);
    const row = y * stride;
    for (let x = 0; x < stride; x++) {
      const left = x >= BYTES_PER_PIXEL ? rgba[row + x - BYTES_PER_PIXEL] : 0;
      const above = y > 0 ? rgba[row + x - stride] : 0;
      const corner = x >= BYTES_PER_PIXEL && y > 0 ? rgba[row + x - stride - BYTES_PER_PIXEL] : 0;
      let predicted = 0;
      if (filter === 1) predicted = left;
      else if (filter === 2) predicted = above;
      else if (filter === 3) predicted = (left + above) >> 1;
      else if (filter === 4) predicted = paeth(left, above, corner);
      rgba[row + x] = raw[y * (stride + 1) + 1 + x] + predicted; // a Buffer keeps the low 8 bits
    }
  }
  return { w, h, rgba };
}

/** The number of pixels of two PNG files' bytes that differ in any channel; throws when the sizes differ. */
export function differingPixels(bytesA, bytesB) {
  const [a, b] = [decodePng(bytesA), decodePng(bytesB)];
  if (a.w !== b.w || a.h !== b.h) throw new Error(`size ${a.w} x ${a.h} and ${b.w} x ${b.h}`);
  let count = 0;
  for (let i = 0; i < a.rgba.length; i += BYTES_PER_PIXEL) {
    if (a.rgba.readUInt32LE(i) !== b.rgba.readUInt32LE(i)) count++;
  }
  return count;
}

// ---- the comparison ---------------------------------------------------------------------------------------------------

// The row of one file from its bytes on the three sides, null where it is missing.
// state: equal, different, missing (at the end), not in the base, or unstable (the two bases differ).
function compareFile(file, [base, end, again]) {
  const row = (state, detail = null) => ({
    file, state, detail, sha256: base && crypto.createHash('sha256').update(base).digest('hex'),
  });
  if (!base && !again) return row('not in the base');
  if (!base || !again) return row('unstable', `missing in the ${LABELS[base ? 'baseAgain' : 'base']}`);
  if (!base.equals(again)) return row('unstable');
  if (!end) return row('missing');
  if (end.equals(base)) return row('equal');
  if (file === FINGERPRINT) return row('different', 'not the same bytes');
  try {
    const pixels = differingPixels(base, end);
    return pixels === 0 ? row('equal') : row('different', `${pixels} pixel(s)`);
  } catch (err) {
    return row('different', `not comparable: ${err.message}`);
  }
}

/** One row { file, state, detail, sha256 } for the fingerprint and for each image name that any side has. */
export function comparePlugin(output, folder) {
  const images = SIDES.flatMap((side) => {
    const dir = imageFolder(output, side, folder);
    return fs.existsSync(dir) ? fs.readdirSync(dir).filter((f) => f.endsWith('.png')) : [];
  });
  const read = (file) => (fs.existsSync(file) ? fs.readFileSync(file) : null);
  return [
    compareFile(FINGERPRINT, SIDES.map((side) => read(fingerprintFile(output, side, folder)))),
    ...[...new Set(images)].sort().map((file) =>
      compareFile(file, SIDES.map((side) => read(`${imageFolder(output, side, folder)}/${file}`)))),
  ];
}

// ---- the cases of SC-016 ----------------------------------------------------------------------------------------------

/**
 * The cases to time, out of the listed names: <prefix>_EditorWindows or its parts by close order, and
 * <prefix>_TwoInstances. -> { cases, problems }
 */
export function selectCases(prefix, names) {
  const whole = `${prefix}_EditorWindows`;
  const two = `${prefix}_TwoInstances`;
  const windows = names.filter((name) => name.startsWith(whole) && name !== `${whole}Short`);
  const problems = [];
  if (windows.length === 0) problems.push(`${whole} missing`);
  if (windows.length === 1 && windows[0] !== whole) problems.push(`${whole} has only one part, ${windows[0]}`);
  if (!names.includes(two)) problems.push(`${two} missing`);
  return { cases: [...windows, ...names.filter((name) => name === two)], problems };
}

/**
 * The seconds of the case `name` in a log made with `--durations yes`, or null. Catch2 prints "<seconds> s: <name>" at
 * the end of every section, and the case itself is one, once for each of its runs (catch_reporter_console.cpp,
 * sectionEnded). The text of a case can stand in front of it on the same line.
 */
export function caseSeconds(log, name) {
  const times = linesOf(log).map((line) => /(\d+\.\d{3}) s: (.*)$/.exec(line))
    .filter((m) => m && m[2].trim() === name).map((m) => Number(m[1]));
  return times.length === 0 ? null : times.reduce((sum, seconds) => sum + seconds, 0);
}

// ---- the measurements -------------------------------------------------------------------------------------------------

/**
 * runLogged behind a test profile of its own, with the variables `env` added and `seedUnchanged` in the result. `run` and
 * `root`, the folder of the profile, are for the tests.
 */
export function runProfiled(command, args, log, { env = {}, run = runLogged, root } = {}) {
  const profile = makeProfile({ root, baseEnv: { ...process.env, ...env } });
  try {
    const result = run(command, args, log, { env: profile.env, guardMs: CASE_GUARD_MS });
    return { ...result, seedUnchanged: seedUnchanged(profile) };
  } finally {
    removeProfile(profile);
  }
}

/** The failures of one profiled run that must exit 0 with an unchanged seed. */
function profiledFailures(name, run) {
  const failures = exitFailures(name, run);
  if (run && run.seedUnchanged !== true) failures.push(`${name}: the seeded update_state.json changed (an update check ran)`);
  return failures;
}

/** Node's arguments for the images of one plugin on one side: the script of the checkout that the tree belongs to. */
export function renderArgs(output, side, folder) {
  return [
    side === 'end' ? abs('tools/gen-screenshots.js') : `${BASE_TREE}/tools/gen-screenshots.js`, folder,
    '--no-build', '--build-dir', buildOf(side), '--out', imageFolder(output, side, folder),
  ];
}

/** Step 3 and 4 for all plugins; fills record.sides and record.comparisons. A plugin with a failed run is not compared. */
export function measureSides(record, { output = OUTPUT, run = runProfiled } = {}) {
  for (const side of SIDES) {
    record.sides[side] = {};
    for (const { folder, target, prefix } of PLUGINS) {
      fs.mkdirSync(imageFolder(output, side, folder), { recursive: true });
      const fingerprint = run(programOf(buildOf(side), target), [`${prefix}_StateFingerprint`],
        `${OUT}/fingerprint-${side}-${folder}.log`, { env: { [FINGERPRINT_VARIABLE]: fingerprintFile(output, side, folder) } });
      const render = run(process.execPath, renderArgs(output, side, folder), `${OUT}/render-${side}-${folder}.log`);
      record.sides[side][folder] = { fingerprint, render };
    }
  }
  for (const { folder } of PLUGINS) {
    if (sideFailures(record, folder).length === 0) record.comparisons[folder] = comparePlugin(output, folder);
  }
}

/** Step 5 for all plugins; fills record.runTimes. */
export function measureTimes(record, { run = runProfiled, readLog = (log) => fs.readFileSync(abs(log), 'utf8') } = {}) {
  for (const { folder, target, prefix } of PLUGINS) {
    const program = programOf(OFF_TREE, target);
    const list = run(program, ['--list-tests', '--verbosity', 'quiet', `${prefix}_EditorWindows*,${prefix}_TwoInstances`],
      `${OUT}/cases-${folder}.log`);
    const { cases, problems } = list.exitCode === 0
      ? selectCases(prefix, linesOf(readLog(list.log)).map((line) => line.trim())) : { cases: [], problems: [] };
    record.runTimes[folder] = {
      list,
      problems,
      cases: cases.map((name) => {
        const caseRun = run(program, [name, '--durations', 'yes'], `${OUT}/time-${name}.log`);
        return { name, seconds: caseSeconds(readLog(caseRun.log), name), run: caseRun };
      }),
    };
  }
}

// ---- the verdict ------------------------------------------------------------------------------------------------------

function sideFailures(record, folder) {
  return SIDES.flatMap((side) => ['fingerprint', 'render'].flatMap((kind) =>
    profiledFailures(`${folder}, ${LABELS[side]}, ${kind}`, record.sides[side]?.[folder]?.[kind])));
}

// -> { failures, unstable }, both lists of text
function judgeFiles(record, folder) {
  const failed = sideFailures(record, folder);
  if (failed.length > 0) return { failures: failed, unstable: [] };
  const rows = record.comparisons[folder];
  if (!rows) return { failures: [`${folder}: not compared`], unstable: [] };
  const shown = (r) => `${folder} ${r.file}`;
  const failures = rows.filter((r) => r.state !== 'equal' && r.state !== 'unstable')
    .map((r) => `${shown(r)}: ${r.state}${r.detail ? `, ${r.detail}` : ''}`);
  if (!rows.some((r) => r.file !== FINGERPRINT)) failures.push(`${folder}: no image`);
  return { failures, unstable: rows.filter((r) => r.state === 'unstable').map(shown) };
}

function timeFailures(times, folder) {
  const failures = profiledFailures(`${folder}, list of the cases`, times?.list);
  if (failures.length > 0) return failures;
  return [
    ...times.problems,
    ...times.cases.flatMap(({ name, seconds, run }) => {
      const failed = profiledFailures(name, run);
      if (failed.length > 0) return failed;
      if (seconds === null) return [`${name}: no time in its log`];
      const allowed = folder === 'disrumpo' ? MAX_SECONDS_DISRUMPO : MAX_SECONDS;
      return seconds <= allowed ? [] : [`${name}: ${seconds.toFixed(3)} s, allowed are ${allowed} s`];
    }),
  ];
}

/** The verdict on the lane's record; what did not run is missing in it. -> { passed, exitCode, failures, lastLine } */
export function judge(record) {
  const failures = record.stopped ? [record.stopped] : [];
  let unstable = [];
  if (!record.stopped) {
    const files = PLUGINS.map(({ folder }) => judgeFiles(record, folder));
    unstable = files.flatMap((f) => f.unstable);
    if (unstable.length > 0) failures.push(`the two base sides differ, so this run proves nothing: ${unstable.join(', ')}`);
    failures.push(...files.flatMap((f) => f.failures));
    failures.push(...PLUGINS.flatMap(({ folder }) => timeFailures(record.runTimes[folder], folder)));
  }
  if (record.changedImages.length > 0) failures.push(`images of the repo changed: ${record.changedImages.join(', ')}`);
  failures.push(...record.removeErrors.map((message) => `not deleted: ${message}`));

  if (failures.length > 0) {
    const word = unstable.length > 0 ? 'NO RESULT, repeat the run:' : 'FAIL';
    return { passed: false, exitCode: 1, failures, lastLine: `lane-s27: ${word} ${failures.join('; ')}` };
  }
  const rows = Object.values(record.comparisons).flat();
  const images = rows.filter((r) => r.file !== FINGERPRINT).length;
  const seconds = Object.values(record.runTimes).flatMap((t) => t.cases.map((c) => c.seconds));
  return {
    passed: true, exitCode: 0, failures,
    lastLine: `lane-s27: PASS ${rows.length - images} fingerprints and ${images} images equal to the base, `
      + `${seconds.length} cases, the longest ${Math.max(...seconds).toFixed(3)} s`,
  };
}

/** The trees to delete now. Lane W27 runs the bundles of OFF_TREE, so that tree stays while W27 is open. */
export function treesToDelete({ passed, earlierLane }) {
  if (!passed) return [];
  return earlierLane === 'W27' ? [BASE_TREE, OFF_TREE] : [BASE_TREE];
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

function requireExit0(name, run) {
  const failures = exitFailures(name, run);
  if (failures.length > 0) throw new Error(`${failures[0]} (see ${run.log})`);
}

// Steps 1 to 5; fills the record and throws the reason when the run cannot go on.
function runSteps(record) {
  record.sdkCommits = runCheckout({ sha: record.comparisonBase, log: `${OUT}/checkout.log` });
  takeVersions();

  record.configure = runLogged(CMAKE,
    offConfigureArgs(fs.readdirSync(abs(`${PHASE_TREE}/_deps`)), { source: BASE_TREE, tree: BASE_BUILD }),
    `${OUT}/configure-base.log`, { env: gitEnv() });
  requireExit0('configure of the base tree', record.configure);
  record.switches = checkSwitches(readCache(BASE_BUILD));

  for (const [name, tree] of [['base', BASE_BUILD], ['end', OFF_TREE]]) {
    record.builds[name] = cappedBuild(tree, TARGETS, `${OUT}/build-${name}.log`);
    requireExit0(`${name} build of the nine test programs`, record.builds[name]);
  }
  const { binaries, missing } = hashBinaries(Object.fromEntries([['base', BASE_BUILD], ['end', OFF_TREE]]
    .flatMap(([name, tree]) => TARGETS.map((target) => [`${name} ${target}`, programOf(tree, target)]))));
  record.binaries = binaries;
  if (missing.length > 0) throw new Error(`missing after the build: ${missing.join(', ')}`);

  measureSides(record);
  measureTimes(record);
}

function main(argv) {
  const usage = usageError(argv);
  if (usage) {
    console.error(`lane-s27: ${usage}\nusage: node ${SCRIPT} [${FLAG}]`);
    return 2;
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head: null, phaseBase: null, comparisonBase: null, earlierLane: null,
    stopped: null, sdkCommits: null, configure: null, switches: null, builds: { base: null, end: null }, binaries: {},
    sides: {}, comparisons: {}, runTimes: {}, changedImages: [], removeErrors: [],
  };
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    record.head = headCommit();
    record.phaseBase = phaseBase();
    record.comparisonBase = comparisonBase();
    requireCommittedSources();
    record.earlierLane = requireEarlierLane(record.head, argv.includes(FLAG));
    requireSameSources(record.phaseBase, record.comparisonBase);
    checkSwitches(readCache(OFF_TREE));
    const images = changedImages(record.phaseBase);
    if (images.length > 0) throw new Error(`images differ from the phase base: ${images.join(', ')}`);
    if (fs.existsSync(BASE_TREE)) throw new Error(`${BASE_TREE} already exists (an earlier run left it): delete that folder first`);
  } catch (err) {
    console.log(`lane-s27: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  try {
    runSteps(record);
  } catch (err) {
    record.stopped = err.message;
  }
  try {
    record.changedImages = changedImages(record.phaseBase);
  } catch (err) {
    record.stopped ??= err.message; // the measurements still get their record
  }

  for (const tree of treesToDelete({ passed: judge(record).passed, earlierLane: record.earlierLane })) {
    try {
      removeTree(tree);
    } catch (err) {
      record.removeErrors.push(`${tree}: ${err.message}`);
    }
  }
  const { exitCode, ...verdict } = judge(record);
  Object.assign(record, verdict, { finishedAt: new Date().toISOString() });
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  if (fs.existsSync(OUTPUT)) console.log(`images and fingerprints ${OUTPUT}`);
  if (fs.existsSync(OFF_TREE)) console.log(`kept ${OFF_TREE}`);
  console.log(record.lastLine);
  return exitCode;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
