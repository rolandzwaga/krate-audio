// lane-u13-off.mjs -- lane U13: the published build of Seraphis is unchanged (specs/krate-demo-phase13 tasks.md T048;
// plan §10 "U13"; SC-037). Run by the main loop, nothing else running, AFTER THE USER HAS UNLOADED SERAPHIS FROM EVERY
// HOST: the OFF build installs the bundle into the system VST3 folder and the factory presets into ProgramData, as every
// build of that target does. Never run by an agent. Reads no stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase13/evidence/lane-u13-off.mjs --plugin-unloaded
//   --plugin-unloaded is the main loop's statement that the user has unloaded the plugin; without it nothing starts.
//
// Steps, in order; a failing one of 1 to 3 ends the run:
//   preconditions, before anything is launched or written: busyMachine() null; no process has a Krate plugin loaded; CMake
//     and FFmpeg answer; pluginval present; the switches of both build trees; HEAD and the phase base (records/start.md)
//     readable; no uncommitted source; BASE does not exist; the drive holds the checkout and a tree of the measured size
//     of the ON tree;
//   1. the phase base in a clone with a configuration of its own, BASE, without the network. This repository is only
//      read: no git config, git submodule or git worktree runs in it, and its .git/config is compared byte for byte;
//   2. the clone configured OFF with both installs OFF, its dependencies from the OFF tree's _deps;
//   3. capped builds: seraphis_tests of the base, then Seraphis and seraphis_tests OFF, then seraphis_tests ON; the
//      warnings of the last two;
//   4. tools/check-presentation-absent.js on the OFF bundle must exit 0; pluginval at strictness 5 on it by its path in the
//      build tree, behind a test profile;
//   5. four renders, no build in between: base, OFF, ON, base again, each behind a test profile, never into
//      plugins/seraphis/images/;
//   6. the two base renders compared, then OFF and ON with the base, pixel by pixel, tolerance 0;
//   7. BASE deleted, in every case, and .git/config compared again.
// Record: records/lane-u13/result.json (HEAD, phase base, hashes, every step, a row per image, passed) and the logs. The
// renders lie inside BASE and go with it; when a comparison failed they are moved out first (keptRenders).
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage or a failed precondition (nothing launched,
// nothing written), or the two base renders differ: then the machine changed the pixels, the run proves nothing and is
// repeated.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { toolPath } from '../../../apps/krate-demo/probes/analysis/video.mjs';
import { kratePluginProcesses } from '../../../apps/krate-demo/probes/driver/launch-env.mjs';
import {
  abs, bundleCheck, cacheValue, cappedBuild, CMAKE, exitFailures, hashBinaries, PLUGINVAL, profiledFailures, readCache,
  requireCommittedSources, runLogged, warningCheck,
} from '../../krate-demo-phase11/evidence/lane-b11-build.mjs';
import { compareFolders } from '../../krate-demo-phase11/evidence/lane-u11-off.mjs';
import { switchProblems } from './lane-b13-build.mjs';
import { busyMachine, headCommit, PHASE_TREE, phaseBase, RECORDS_DIR, REPO_ROOT, requireTool, writeJson } from './lane-common.mjs';
import { makeProfile, removeProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = 'specs/krate-demo-phase13/evidence/lane-u13-off.mjs';
const FLAG = '--plugin-unloaded';
const OUT = `${RECORDS_DIR}/lane-u13`;
const SCRATCH = 'F:/tmp/krate-demo-phase13';
export const BASE = `${SCRATCH}/base`;
const RENDERS = `${BASE}/renders`;
const REPO = REPO_ROOT.replaceAll('\\', '/'); // for git and CMake
const SDK = 'extern/vst3sdk';
export const SDK_SUBMODULES = ['base', 'cmake', 'doc', 'pluginterfaces', 'public.sdk', 'tutorials', 'vstgui4'];

const OFF_TREE = 'build/windows-x64-release';
// The base tree's name is short, so that no path in it is longer than in the ON tree.
const TREES = { base: `${BASE}/build/off`, off: OFF_TREE, on: PHASE_TREE };
export const TARGETS = { base: ['seraphis_tests'], off: ['Seraphis', 'seraphis_tests'], on: ['seraphis_tests'] };
const BUILDS = ['base', 'off', 'on'];
const RENDER_ORDER = ['base', 'off', 'on', 'baseAgain'];
const LABELS = { base: 'base', off: 'OFF', on: 'ON', baseAgain: 'second base' };
const BUNDLE = `${OFF_TREE}/VST3/Release/Seraphis.vst3`; // the build tree's, never the installed copy
const BINARIES = {
  seraphisOff: `${BUNDLE}/Contents/x86_64-win/Seraphis.vst3`,
  seraphisTestsBase: `${TREES.base}/bin/Release/seraphis_tests.exe`,
  seraphisTestsOff: `${TREES.off}/bin/Release/seraphis_tests.exe`,
  seraphisTestsOn: `${TREES.on}/bin/Release/seraphis_tests.exe`,
};
const OFF_SWITCHES = ['KRATE_PRESENTATION_API', 'VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];

const MB = 2 ** 20;
const CHECKOUT_BYTES = 917 * MB; // measured for plan §10
const GIT_GUARD_MS = 30 * 60_000; // a hang guard, not a timing bar

// ---- preconditions ----------------------------------------------------------------------------------------------------

/** The reason a command line is refused, or null. */
export function usageError(argv) {
  const other = argv.find((a) => a !== FLAG);
  if (other !== undefined) return `unexpected argument "${other}"`;
  if (argv.length === 0) {
    return `${FLAG} missing: this lane installs into the system VST3 folder, so it starts only when the user has unloaded Seraphis from every host`;
  }
  return null;
}

/**
 * The reason the machine is refused, or null. loaded: kratePluginProcesses(); onTreeBytes: the measured size of the ON
 * tree, which holds more targets than the base tree will.
 */
export function refusal({ loaded, freeBytes, onTreeBytes, baseExists }) {
  if (loaded.length > 0) {
    return `a Krate plugin is loaded: ${loaded.map((p) => `${p.module} in ${p.image} (pid ${p.pid})`).join(', ')}`;
  }
  if (baseExists) return `${BASE} already exists (an interrupted run left it): delete that folder first`;
  const needed = CHECKOUT_BYTES + onTreeBytes;
  if (freeBytes < needed) {
    const mb = (bytes) => `${Math.round(bytes / MB)} MB`;
    return `the drive of ${BASE} has ${mb(freeBytes)} free, needed are ${mb(needed)}: the checkout and a tree as large as ${PHASE_TREE}, measured ${mb(onTreeBytes)}`;
  }
  return null;
}

function treeBytes(dir) {
  return fs.readdirSync(dir, { recursive: true, withFileTypes: true })
    .filter((e) => e.isFile())
    .reduce((sum, e) => sum + fs.statSync(path.join(e.parentPath, e.name)).size, 0);
}

// ---- the base checkout ------------------------------------------------------------------------------------------------

/**
 * The git command lines that make the base checkout. --shared neither copies nor hard-links an object of the repository;
 * a linked worktree is not used, because its git config writes into the repository's own .git/config.
 */
export function checkoutCommands({ sha, repo = REPO, base = BASE }) {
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
 * The environment of git and of the base configure, from a copy of baseEnv: no inherited GIT_ variable, because GIT_DIR
 * would send a git config into the repository, and no transport but file (https://git-scm.com/docs/git,
 * GIT_ALLOW_PROTOCOL), so nothing can be downloaded.
 */
export function gitEnv(baseEnv = process.env) {
  const kept = Object.entries(baseEnv).filter(([key]) => !key.toUpperCase().startsWith('GIT_'));
  return { ...Object.fromEntries(kept), GIT_ALLOW_PROTOCOL: 'file' };
}

/** `git submodule status` as ["<sha> <path>"]; a "+", "-" or "U" (not at the recorded commit) stays in front. */
export function commitsOf(status) {
  return status.split(/\r?\n/).filter((l) => l !== '').map((l) => l.trim().split(' ').slice(0, 2).join(' '));
}

/**
 * Makes the checkout and returns the commits of its SDK submodules; throws at the first failing command, and when they
 * are not the commits checked out in the repository. Everything git prints goes to `log`.
 */
export function runCheckout({ sha, repo = REPO, base = BASE, log }) {
  const git = (args) => {
    const r = spawnSync('git', args, {
      cwd: path.dirname(base), env: gitEnv(), encoding: 'utf8', windowsHide: true, timeout: GIT_GUARD_MS, maxBuffer: 64 * MB,
    });
    fs.appendFileSync(abs(log), `$ git ${args.join(' ')}\n${r.stdout ?? ''}${r.stderr ?? ''}`);
    if (r.status !== 0) throw new Error(`git ${args.join(' ')}: exit ${r.status}${r.error ? `, ${r.error.message}` : ''} (see ${log})`);
    return r.stdout;
  };
  for (const args of checkoutCommands({ sha, repo, base })) git(args);

  const commits = commitsOf(git(['-C', `${base}/${SDK}`, 'submodule', 'status']));
  const wanted = SDK_SUBMODULES.map((name) => `${git(['-C', `${repo}/${SDK}/${name}`, 'rev-parse', 'HEAD']).trim()} ${name}`);
  const different = [...wanted.filter((c) => !commits.includes(c)), ...commits.filter((c) => !wanted.includes(c))];
  if (different.length > 0) throw new Error(`the SDK submodules of the clone and of the repository differ: ${different.join(', ')}`);
  return commits;
}

/** CMake's arguments for the base tree; depsFolders are the folder names of the OFF tree's _deps. */
export function configureArgs(depsFolders, repo = REPO) {
  return [
    '-S', BASE, '-B', TREES.base, '-G', 'Visual Studio 17 2022', '-A', 'x64',
    '-DCMAKE_BUILD_TYPE=Release', '-DSMTG_CXX_STANDARD=20', '-DVSTWORK_BUILD_TESTS=ON',
    ...OFF_SWITCHES.map((name) => `-D${name}=OFF`),
    '-DGIT_EXECUTABLE=C:/Program Files/Git/cmd/git.exe',
    ...depsFolders.filter((f) => f.endsWith('-src')).map((f) =>
      `-DFETCHCONTENT_SOURCE_DIR_${f.slice(0, -'-src'.length).toUpperCase()}=${repo}/${OFF_TREE}/_deps/${f}`),
  ];
}

/** Deletes the one folder this lane made. The retries cover a file Windows still holds just after a process ended. */
export function removeBase(remove = fs.rmSync) {
  remove(BASE, { recursive: true, force: true, maxRetries: 10, retryDelay: 500 });
}

// ---- the renders ------------------------------------------------------------------------------------------------------

/** Node's arguments for one render: the script of the checkout the tree belongs to. */
export function renderCommand(name) {
  const isBase = name === 'base' || name === 'baseAgain';
  return [
    `${isBase ? BASE : REPO}/tools/gen-screenshots.js`, 'seraphis', '--no-build',
    '--build-dir', abs(TREES[isBase ? 'base' : name]), '--out', `${RENDERS}/${name}`,
  ];
}

// runLogged behind a Seraphis profile of its own, with `seedUnchanged` added.
function runProfiled(command, args, log) {
  const profile = makeProfile();
  try {
    return { ...runLogged(command, args, log, { env: profile.env }), seedUnchanged: seedUnchanged(profile) };
  } finally {
    removeProfile(profile);
  }
}

// ---- the verdict ------------------------------------------------------------------------------------------------------

function rowFailure({ file, inBase, inRender, diff, error }) {
  if (!inRender) return `${file} not rendered`;
  if (!inBase) return `${file} not in the base`;
  if (diff === null) return `${file} not compared: ${error ?? 'no result'}`;
  return diff === 0 ? null : `${file}: ${diff} pixel(s) differ from the base`;
}

// The verdict on the images alone; a render that did not end well is not compared. -> { repeat, failures }
function judgeImages({ renders, comparisons }) {
  const rendered = (name) => renders[name]?.exitCode === 0;
  if (!comparisons || !rendered('base') || !rendered('baseAgain')) return { repeat: false, failures: [] };
  if (comparisons.baseAgain.length === 0) return { repeat: false, failures: ['the base renders hold no image'] };

  const changed = comparisons.baseAgain.map(rowFailure).filter((f) => f !== null);
  if (changed.length > 0) {
    return { repeat: true, failures: [`the two base renders differ, so this run proves nothing (${changed.join(', ')})`] };
  }
  const failures = ['off', 'on'].filter(rendered).flatMap((side) => {
    const rows = comparisons[side];
    const found = rows.length === 0 ? ['no image compared'] : rows.map(rowFailure).filter((f) => f !== null);
    return found.map((f) => `${LABELS[side]} render, ${f}`);
  });
  return { repeat: false, failures };
}

/** The verdict on the lane's record; a step that did not run is null. -> { passed, exitCode, failures, lastLine } */
export function judgeU13(r) {
  const images = r.stopped ? { repeat: false, failures: [] } : judgeImages(r);
  const failures = [...images.failures];
  if (r.stopped) {
    failures.push(r.stopped);
  } else {
    failures.push(
      ...r.missingBinaries.map((file) => `${file} missing after the build`),
      ...['off', 'on'].flatMap((side) => exitFailures(`${LABELS[side]} build, compiler warning check`, r.warnings[side])),
      ...exitFailures('bundle check (the OFF bundle must not hold the interface)', r.bundleCheck),
      ...profiledFailures('pluginval', r.pluginval),
      ...RENDER_ORDER.flatMap((name) => profiledFailures(`${LABELS[name]} render`, r.renders[name])),
    );
  }
  if (r.repoConfigUnchanged.afterCheckout === false || r.repoConfigUnchanged.atEnd !== true) {
    failures.push('the .git/config of this repository changed during the run');
  }
  if (r.removeError) failures.push(`${BASE} not deleted: ${r.removeError}`);

  if (failures.length === 0) {
    const lastLine = `lane-u13: PASS bundle check exit 0, pluginval exit 0, ${r.comparisons.off.length} images OFF and ON equal to the base`;
    return { passed: true, exitCode: 0, failures, lastLine };
  }
  const lastLine = `lane-u13: ${images.repeat ? 'NO RESULT, repeat the run' : 'FAIL'} ${failures.join('; ')}`;
  return { passed: false, exitCode: images.repeat ? 2 : 1, failures, lastLine };
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

function requireExit0(name, run) {
  if (run.exitCode !== 0) throw new Error(`${name}: exit ${run.exitCode} (see ${run.log})`);
}

// Steps 1 to 6; fills the record and throws the reason when the run cannot go on.
function runSteps(record, repoConfigUnchanged) {
  // ---- 1. the base checkout -----------------------------------------------------------------------------------------
  record.sdkCommits = runCheckout({ sha: record.phaseBase, log: `${OUT}/checkout.log` });
  record.repoConfigUnchanged.afterCheckout = repoConfigUnchanged();
  if (!record.repoConfigUnchanged.afterCheckout) throw new Error('stopped after the checkout');

  // ---- 2. the base tree, which must not install ---------------------------------------------------------------------
  record.configure = runLogged(CMAKE, configureArgs(fs.readdirSync(abs(`${OFF_TREE}/_deps`))), `${OUT}/configure-base.log`,
    { env: gitEnv() });
  requireExit0('configure of the base tree', record.configure);
  const cache = readCache(TREES.base);
  const wrong = OFF_SWITCHES.filter((name) => cacheValue(cache, name) !== 'OFF');
  if (wrong.length > 0) throw new Error(`${TREES.base}: ${wrong.join(', ')} not OFF`);

  // ---- 3. the capped builds -----------------------------------------------------------------------------------------
  for (const side of BUILDS) {
    record.builds[side] = cappedBuild(TREES[side], TARGETS[side], `${OUT}/build-${side}.log`);
    requireExit0(`${LABELS[side]} build of ${TARGETS[side].join(', ')}`, record.builds[side]);
  }
  for (const side of ['off', 'on']) record.warnings[side] = warningCheck(record.builds[side].log, `${OUT}/warnings-${side}.log`);
  const { binaries, missing } = hashBinaries(BINARIES);
  record.binaries = binaries;
  record.missingBinaries = missing;

  // ---- 4. the OFF bundle --------------------------------------------------------------------------------------------
  record.bundleCheck = bundleCheck(BUNDLE, `${OUT}/bundle-check.log`);
  record.pluginval = runProfiled(abs(PLUGINVAL), ['--strictness-level', '5', '--validate', abs(BUNDLE)], `${OUT}/pluginval.log`);

  // ---- 5. and 6. the renders, back to back, and the comparisons ------------------------------------------------------
  for (const name of RENDER_ORDER) {
    fs.mkdirSync(`${RENDERS}/${name}`, { recursive: true });
    record.renders[name] = runProfiled(process.execPath, renderCommand(name), `${OUT}/render-${name}.log`);
  }
  record.comparisons = Object.fromEntries(['baseAgain', 'off', 'on']
    .map((name) => [name, compareFolders(`${RENDERS}/base`, `${RENDERS}/${name}`)]));
}

function main(argv) {
  const usage = usageError(argv);
  if (usage) {
    console.error(`lane-u13: ${usage}\nusage: node ${SCRIPT} ${FLAG}`);
    return 2;
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let head;
  let base;
  let space;
  const readRepoConfig = () => fs.readFileSync(abs('.git/config'));
  let repoConfig;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    requireTool('ffmpeg', [toolPath('ffmpeg'), '-version'], 'ffmpeg version');
    if (!fs.existsSync(abs(PLUGINVAL))) throw new Error(`${PLUGINVAL} missing`);
    if (cacheValue(readCache(OFF_TREE), 'KRATE_PRESENTATION_API') === 'ON') {
      throw new Error(`${OFF_TREE} is configured with KRATE_PRESENTATION_API=ON: its bundle would be installed with the interface`);
    }
    const problems = switchProblems(readCache(PHASE_TREE));
    if (problems.length > 0) throw new Error(problems.join('; '));
    head = headCommit();
    base = phaseBase();
    requireCommittedSources();
    const { bavail, bsize } = fs.statfsSync(path.parse(BASE).root);
    space = { freeBytes: bavail * bsize, onTreeBytes: treeBytes(abs(PHASE_TREE)) };
    const reason = refusal({ loaded: kratePluginProcesses(), baseExists: fs.existsSync(BASE), ...space });
    if (reason) throw new Error(reason);
    repoConfig = readRepoConfig();
  } catch (err) {
    console.log(`lane-u13: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  fs.mkdirSync(SCRATCH, { recursive: true });
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base, space,
    stopped: null, sdkCommits: null, configure: null, builds: { base: null, off: null, on: null },
    warnings: { off: null, on: null }, binaries: {}, missingBinaries: [], bundleCheck: null, pluginval: null,
    renders: { base: null, off: null, on: null, baseAgain: null }, comparisons: null, keptRenders: null,
    repoConfigUnchanged: { afterCheckout: null, atEnd: null }, removeError: null,
  };
  const repoConfigUnchanged = () => readRepoConfig().equals(repoConfig);

  try {
    runSteps(record, repoConfigUnchanged);
  } catch (err) {
    record.stopped = err.message;
  }

  // ---- 7. the clone, deleted in every case, and the repository's configuration ---------------------------------------
  try {
    if (!record.stopped && judgeImages(record).failures.length > 0) {
      const kept = `${SCRATCH}/u13-renders-${Date.now()}`;
      fs.renameSync(RENDERS, kept);
      record.keptRenders = kept;
    }
    removeBase();
  } catch (err) {
    record.removeError = err.message;
  }
  record.repoConfigUnchanged.atEnd = repoConfigUnchanged();

  // ---- record -------------------------------------------------------------------------------------------------------
  const { exitCode, ...verdict } = judgeU13(record);
  Object.assign(record, verdict, { finishedAt: new Date().toISOString() });
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  if (record.keptRenders) console.log(`renders ${record.keptRenders}`);
  console.log(record.lastLine);
  return exitCode;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
