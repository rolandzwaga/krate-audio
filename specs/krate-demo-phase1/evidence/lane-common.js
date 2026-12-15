// Helpers shared by the lane scripts of specs/krate-demo-phase1/evidence/ (plan §3.10, task T033).
// - ask / confirmOrExit: the user's confirmation before a lane runs (plan §3.10 step 2);
// - listingsBefore / listingsAfter: the FR-013 listings of the user's folders and the Krate module processes;
// - withLaunchEnv: a redirected, marker-guarded APPDATA around one spike run (FR-012, FR-046), with its first reading;
// - writeRecord: writes only under the two records roots;
// - envRecord / missingEnvFields: the FR-006 environment of a lane run;
// - spikeExe, parseLaneArgs, repoRoot.
// CommonJS; the .mjs modules of apps/krate-demo/probes/ are imported dynamically. Node built-ins only (FR-081).
'use strict';

const { execFileSync } = require('node:child_process');
const crypto = require('node:crypto');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const readline = require('node:readline');
const { pathToFileURL } = require('node:url');

const repoRoot = path.resolve(__dirname, '..', '..', '..');

// The only directories a lane script writes records into (plan §3.9, §3.10 step 6).
const RECORD_ROOTS = ['specs/krate-demo-phase1/evidence/records', 'specs/krate-demo/probes/records'];

const LAUNCH_ENV = path.join(repoRoot, 'apps', 'krate-demo', 'probes', 'driver', 'launch-env.mjs');
const importLaunchEnv = () => import(pathToFileURL(LAUNCH_ENV).href);

/** One line from `input`, after printing `question` to `output`. Resolves '' if the input closes first. */
function ask(question, { input = process.stdin, output = process.stdout } = {}) {
  return new Promise((resolve) => {
    const rl = readline.createInterface({ input, output });
    let answered = false;
    rl.on('close', () => {
      if (!answered) resolve('');
    });
    rl.question(question, (answer) => {
      answered = true;
      rl.close();
      resolve(answer);
    });
  });
}

/** Asks `question`; 'y' or 'yes' (any case) resolves true, anything else calls exit(1). */
async function confirmOrExit(question, { ask: askFn = ask, exit = process.exit } = {}) {
  const answer = String(await askFn(`${question} [y/N] `)).trim().toLowerCase();
  if (answer === 'y' || answer === 'yes') return true;
  console.log('Not confirmed: the lane stops here.');
  exit(1);
  return false;
}

/**
 * FR-013 "before": the six protected roots of `env` (never a launch env), their recursive listings and the processes
 * with a Krate plugin module loaded. `processes` is kratePluginProcesses unless injected.
 * -> { roots, listings, processes, takenAt }
 */
async function listingsBefore({ env = process.env, processes } = {}) {
  const le = await importLaunchEnv();
  const roots = le.protectedRoots(env);
  const listings = le.listRoots(roots);
  const procs = (processes ?? le.kratePluginProcesses)();
  return { roots, listings, processes: procs, takenAt: new Date().toISOString() };
}

/**
 * FR-013 "after" for the same roots as `before`, compared with compareListings against every process recorded before
 * or after. -> { listings, processes, outcome: 'identical' | 'inconclusive' | 'changed', takenAt }
 */
async function listingsAfter(before, { processes } = {}) {
  const le = await importLaunchEnv();
  const listings = le.listRoots(before.roots);
  const procs = (processes ?? le.kratePluginProcesses)();
  const outcome = le.compareListings(before.listings, listings, [...before.processes, ...procs]);
  return { listings, processes: procs, outcome, takenAt: new Date().toISOString() };
}

/**
 * Runs `fn(launch)` with a fresh launch env (makeLaunchEnv): reading 1 of the redirected APPDATA is taken before fn.
 * Afterwards (also when fn throws) it checks the probe root is gone (FR-012). A root still there with its marker is
 * deleted here and recorded as deletedByLauncher; one without the marker is left in place and recorded.
 * `plugin` defaults to Profundum, the plugin of every Phase 1 step file (plan §6).
 * -> { result, launch, reading1, removedBySpike, deletedByLauncher, leftInPlace }
 */
async function withLaunchEnv({ plugin = 'Profundum', seed = false, baseEnv } = {}, fn) {
  const le = await importLaunchEnv();
  const launch = le.makeLaunchEnv(baseEnv ? { plugin, seed, baseEnv } : { plugin, seed });
  const cleanUp = () => {
    const removedBySpike = le.checkRemoved(launch.probeRoot);
    let deletedByLauncher = false;
    let leftInPlace = false;
    if (!removedBySpike) {
      if (fs.existsSync(path.join(launch.probeRoot, le.MARKER))) {
        fs.rmSync(launch.probeRoot, { recursive: true, force: true });
        deletedByLauncher = true;
      } else {
        leftInPlace = true;
      }
    }
    return { removedBySpike, deletedByLauncher, leftInPlace };
  };

  let reading1;
  let result;
  try {
    reading1 = le.snapshotAppData(launch.appData, plugin);
    result = await fn(launch);
  } catch (err) {
    cleanUp();
    throw err;
  }
  return { result, launch, reading1, ...cleanUp() };
}

/**
 * Writes `content` (a string or Buffer; anything else as indented JSON) to `file`, relative to `repoRoot` or absolute.
 * Throws "outside records" unless the file lies inside one of RECORD_ROOTS. -> the absolute path written.
 */
function writeRecord(file, content, { repoRoot: root = repoRoot } = {}) {
  const full = path.resolve(root, file);
  const inside = RECORD_ROOTS.some((r) => {
    const rel = path.relative(path.resolve(root, r), full);
    return rel !== '' && !rel.startsWith('..') && !path.isAbsolute(rel);
  });
  if (!inside) throw new Error(`lane-common: ${file} is outside records (${RECORD_ROOTS.join(', ')})`);
  const data = typeof content === 'string' || Buffer.isBuffer(content)
    ? content
    : `${JSON.stringify(content, null, 2)}\n`;
  fs.mkdirSync(path.dirname(full), { recursive: true });
  fs.writeFileSync(full, data);
  return full;
}

const fileFacts = (file) => {
  if (!fs.existsSync(file) || !fs.statSync(file).isFile()) return { path: file, absent: true };
  const data = fs.readFileSync(file);
  return {
    path: file, size: data.length, mtime: fs.statSync(file).mtime.toISOString(),
    sha256: crypto.createHash('sha256').update(data).digest('hex'),
  };
};
const run = (cmd, args) => execFileSync(cmd, args, { cwd: repoRoot, encoding: 'utf8', windowsHide: true }).trim();

/**
 * FR-006 environment of a lane run: commit, the module binary (a Windows bundle keeps it at
 * Contents/x86_64-win/<name>.vst3) with size / mtime / SHA-256, the class ID and plugin version of the spike's `load`
 * reply (IPluginFactory class info), the Windows build and the tools (node, the spike exe). The git and OS readers can
 * be injected for tests.
 */
function envRecord({
  modulePath, classInfo, spike,
  gitHead = () => run('git', ['rev-parse', 'HEAD']),
  gitDirty = () => run('git', ['status', '--porcelain']) !== '',
  windowsBuild = () => ({ osRelease: os.release(), ver: run(process.env.ComSpec || 'cmd.exe', ['/d', '/c', 'ver']) }),
}) {
  const binary = fs.existsSync(modulePath) && fs.statSync(modulePath).isDirectory()
    ? path.join(modulePath, 'Contents', 'x86_64-win', path.basename(modulePath))
    : modulePath;
  const facts = fileFacts(binary);
  return {
    commitSha: gitHead(),
    uncommittedChanges: gitDirty(),
    module: { path: modulePath, binary, size: facts.size ?? null, mtime: facts.mtime ?? null, sha256: facts.sha256 ?? null },
    classId: classInfo?.cid ?? null,
    pluginVersion: classInfo?.version ?? null,
    windowsBuild: windowsBuild(),
    tools: { node: process.version, spikeExe: fileFacts(spike) },
  };
}

/** The FR-006 fields `env` (envRecord) lacks, by name; empty when complete. */
function missingEnvFields(env) {
  const missing = [];
  if (!env.commitSha) missing.push('commit SHA');
  if (env.module?.size == null) missing.push('module size');
  if (env.module?.mtime == null) missing.push('module mtime');
  if (!env.classId) missing.push('class ID');
  if (!env.pluginVersion) missing.push('plugin version');
  if (!env.windowsBuild?.osRelease) missing.push('Windows build');
  if (!env.tools?.node) missing.push('node');
  if (!env.tools?.spikeExe || env.tools.spikeExe.absent) missing.push('spike exe');
  return missing;
}

/** The host spike: KRATE_DEMO_SPIKE_EXE, else the probe build tree's path (plan §3.1 build). */
function spikeExe({ env = process.env } = {}) {
  return env.KRATE_DEMO_SPIKE_EXE
    || path.join(repoRoot, 'build', 'krate-demo-probes', 'bin', 'Release', 'krate_demo_host_spike.exe');
}

/** Lane script arguments: only --dry-run. -> { dryRun } */
function parseLaneArgs(argv) {
  let dryRun = false;
  for (const arg of argv) {
    if (arg === '--dry-run') dryRun = true;
    else throw new Error(`lane-common: unknown argument ${arg} (only --dry-run)`);
  }
  return { dryRun };
}

module.exports = {
  ask,
  confirmOrExit,
  listingsBefore,
  listingsAfter,
  withLaunchEnv,
  writeRecord,
  envRecord,
  missingEnvFields,
  spikeExe,
  parseLaneArgs,
  repoRoot,
};
