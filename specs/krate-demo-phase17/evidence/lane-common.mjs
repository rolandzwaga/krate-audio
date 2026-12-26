// Shared helpers of the Krate Demo Phase 17 lane scripts (specs/krate-demo-phase17 tasks.md T002; plan §10, §11). Exports
// only, no CLI. Imports Node built-ins and the folder list of the host probe's launch-env.mjs, and nothing from another
// phase's evidence folder. Reads no stdin, asks nothing, opens no socket.
//
// Every lane of this phase writes records/lane-<id>/result.json with at least
//   { "head": "<40 hex>", "phaseBase": "<40 hex>", "passed": true | false, "lastLine": "..." }
import { spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { protectedRoots } from '../../../apps/krate-demo/probes/driver/launch-env.mjs';

export const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
export const RECORDS_DIR = 'specs/krate-demo-phase17/evidence/records';
export const SCRATCH_DIR = 'F:/tmp/krate-demo-phase17';
export const PHASE_TREE = 'build/krate-demo-probes'; // the ON tree; both install switches OFF
export const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
export const PLUGINVAL = 'tools/pluginval.exe';

const INSTALL_SWITCHES = ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];
// Everything the lanes compile: a record's HEAD must describe it.
const SOURCE_PATHS = ['plugins', 'dsp', 'cmake', 'extern', 'tests', 'apps/krate-demo', 'CMakeLists.txt'];

// Hang guards, not timing bars.
const BUILD_GUARD_MS = 180 * 60_000;
const RUN_GUARD_MS = 90 * 60_000;
const TOOL_GUARD_MS = 60_000;

/** The full path of a repo-relative path; a full path stays as it is. */
export const abs = (p) => path.resolve(REPO_ROOT, p);

const readText = (file) => fs.readFileSync(abs(file), 'utf8');

// ---- the start record and the records of other lanes ------------------------------------------------------------------

/**
 * The phase base: the hash of the one line `## Phase base: <40-hex>` of records/start.md, the default `text`. Throws when
 * that line is missing, there twice, or holds anything but a full hash.
 */
export function phaseBase(text = readText(`${RECORDS_DIR}/start.md`)) {
  const lines = text.split(/\r?\n/).filter((line) => line.startsWith('## Phase base:'));
  if (lines.length === 0) throw new Error('start record: no "## Phase base:" line');
  if (lines.length > 1) throw new Error(`start record: ${lines.length} "## Phase base:" lines, exactly one is allowed`);
  const m = /^## Phase base: ([0-9a-f]{40})\s*$/.exec(lines[0]);
  if (!m) throw new Error(`start record: "${lines[0]}" does not hold a hash of 40 hex digits`);
  return m[1];
}

/**
 * The record of lane `name` ("A17" -> records/lane-a17/result.json) when it passed for the commit `head`; otherwise
 * throws the reason, naming the lane to run first. `readJson` takes the repo-relative path and returns the parsed file.
 */
export function requireLaneRecord(name, head, readJson = (file) => JSON.parse(readText(file))) {
  const file = `${RECORDS_DIR}/lane-${name.toLowerCase()}/result.json`;
  const refusal = (reason) => new Error(`run lane ${name} first (${file}: ${reason})`);
  let record;
  try {
    record = readJson(file);
  } catch (err) {
    throw refusal(err.message);
  }
  if (typeof record !== 'object' || record === null) throw refusal('no record');
  if (!head || record.head !== head) {
    throw refusal(`names HEAD ${record.head ?? '(none)'}, required is HEAD ${head ?? '(none)'}`);
  }
  if (record.passed !== true) throw refusal(`did not pass for HEAD ${head}: ${record.lastLine ?? 'no last line'}`);
  return record;
}

// ---- the CMake cache --------------------------------------------------------------------------------------------------

export const readCache = (tree) => readText(`${tree}/CMakeCache.txt`);

/** The value of an entry of a CMakeCache.txt text, a BOOL in upper case; throws when it has no such entry. */
export function cacheValue(cacheText, name) {
  for (const line of cacheText.split(/\r?\n/)) {
    const m = /^([^:=]+):([A-Z]+)=(.*)$/.exec(line);
    if (m && m[1] === name) return m[2] === 'BOOL' ? m[3].trim().toUpperCase() : m[3].trim();
  }
  throw new Error(`${name} is not set in the CMake cache`);
}

/** Throws unless both install switches are OFF in the cache file; returns them as { name: 'OFF' }. */
export function checkInstallsOff(cacheFile) {
  const text = readText(cacheFile); // its error names the file
  return Object.fromEntries(INSTALL_SWITCHES.map((name) => {
    const value = cacheValue(text, name);
    if (value !== 'OFF') {
      throw new Error(`${name} is ${value === '' ? 'empty' : value} in ${cacheFile}, required is OFF (the build would install into the system)`);
    }
    return [name, value];
  }));
}

// ---- builds and runs --------------------------------------------------------------------------------------------------

/**
 * Runs a command to its end with its output in the file `log`, whose folder is created.
 * -> { command, exitCode, error, log, wallS, lastLine }; exitCode is null when it was killed or could not start.
 */
export function runLogged(command, args, log, { env = process.env, guardMs = RUN_GUARD_MS } = {}) {
  const shown = `"${command}" ${args.join(' ')}`;
  console.log(`run: ${shown} (log ${log})`);
  fs.mkdirSync(path.dirname(abs(log)), { recursive: true });
  const started = Date.now();
  const fd = fs.openSync(abs(log), 'w');
  let r;
  try {
    r = spawnSync(command, args, { cwd: REPO_ROOT, env, stdio: ['ignore', fd, fd], windowsHide: true, timeout: guardMs });
  } finally {
    fs.closeSync(fd);
  }
  const lines = readText(log).split(/\r?\n/).filter((line) => line.trim() !== '');
  return {
    command: shown,
    exitCode: r.status,
    error: r.error?.message ?? null,
    log,
    wallS: (Date.now() - started) / 1000,
    lastLine: lines.at(-1)?.trim() ?? '',
  };
}

// Targets that stand for others: each builds, installs or runs more than its name says.
const AGGREGATE_TARGETS = ['all', 'all_build', 'install', 'package', 'run_tests', 'test'];

/**
 * One capped Release build of exactly `targets`; runLogged's result. Throws, and starts nothing, for an empty list
 * (CMake would build everything), an aggregate target, and anything that is not one target name, such as an option that
 * would lift the cap. `run` is for the tests.
 */
export function cappedBuild(tree, targets, log, { env = process.env, run = runLogged } = {}) {
  if (!Array.isArray(targets) || targets.length === 0) throw new Error('cappedBuild: no target named');
  for (const target of targets) {
    if (!/^\w[\w.+-]*$/.test(target) || AGGREGATE_TARGETS.includes(target.toLowerCase())) {
      throw new Error(`cappedBuild: "${target}" is not the name of one target`);
    }
  }
  return run(CMAKE, ['--build', tree, '--config', 'Release', '--target', ...targets, '--', '-m:2', '/nr:false'], log,
    { env, guardMs: BUILD_GUARD_MS });
}

export const warningCheck = (buildLog, log) => runLogged(process.execPath, ['tools/check-build-warnings.js', buildLog], log);
/** Exit 1: the bundle holds the presentation interface; 0: it does not; 2: there is no such bundle. */
export const bundleCheck = (bundle, log) => runLogged(process.execPath, ['tools/check-presentation-absent.js', bundle], log);

/** The failures of one step that must end with the exit code `want`; a step that did not run (null) is one. */
export function exitFailures(name, run, want = 0) {
  if (!run) return [`${name}: did not run`];
  return run.exitCode === want ? [] : [`${name}: exit ${run.exitCode}, required is ${want}`];
}

/** Runs a tool (no shell) and returns its output when it exits 0 and a line starts with `linePrefix`; throws otherwise. */
export function requireTool(label, argv, linePrefix) {
  const r = spawnSync(argv[0], argv.slice(1), { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS, maxBuffer: 64 << 20 });
  const output = `${r.stdout ?? ''}${r.stderr ?? ''}`;
  if (r.error || r.status !== 0 || !output.split(/\r?\n/).some((line) => line.startsWith(linePrefix))) {
    throw new Error(`${label} missing`);
  }
  return output;
}

// ---- files and commits ------------------------------------------------------------------------------------------------

export const sha256File = (file) => crypto.createHash('sha256').update(fs.readFileSync(abs(file))).digest('hex');

/** { key: path } -> { binaries: { key: { path, sha256 } }, missing: [path] } */
export function hashBinaries(files) {
  const present = Object.entries(files).filter(([, file]) => fs.existsSync(abs(file)));
  return {
    binaries: Object.fromEntries(present.map(([key, file]) => [key, { path: file, sha256: sha256File(file) }])),
    missing: Object.values(files).filter((file) => !fs.existsSync(abs(file))),
  };
}

/** Indented JSON with a final newline; creates the folder. */
export function writeJson(file, value) {
  fs.mkdirSync(path.dirname(abs(file)), { recursive: true });
  fs.writeFileSync(abs(file), `${JSON.stringify(value, null, 2)}\n`);
}

function git(args) {
  const r = spawnSync('git', args, { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
  if (r.error || r.status !== 0) throw new Error(`git ${args[0]} failed: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout;
}

/** The full hash of HEAD. */
export const headCommit = () => git(['rev-parse', 'HEAD']).trim();

/** Throws when a file the lanes compile differs from HEAD or is untracked. `readStatus` gives git's porcelain text. */
export function requireCommittedSources(
  readStatus = () => git(['status', '--porcelain=v1', '--untracked-files=all', '--', ...SOURCE_PATHS]),
) {
  const changed = readStatus().split(/\r?\n/).filter((line) => line !== '').map((line) => line.slice(3));
  if (changed.length > 0) {
    throw new Error(`${changed.length} uncommitted source file(s), commit first: ${changed.slice(0, 10).join(', ')}`);
  }
}

// ---- listings of the system folders -----------------------------------------------------------------------------------

const LISTING_VERSION = 1;

/** The system VST3 folders and ProgramData\Krate Audio. */
export const systemFolders = (env = process.env) => protectedRoots(env)
  .filter(({ kind }) => kind === 'vst3' || kind === 'programdata').map(({ root }) => root);

// Everything below `root`, itself first: { path, type, size, mtimeMs }, the path with the root in front. A folder has no
// size or time: its entries carry the change. A link is listed and never followed. A missing root gives an empty list.
function entriesOf(root) {
  if (!fs.existsSync(root)) return [];
  const entries = [{ path: root, type: 'folder' }];
  const visit = (folder, shown) => {
    for (const entry of fs.readdirSync(folder, { withFileTypes: true })) {
      const full = path.join(folder, entry.name);
      const at = `${shown}/${entry.name}`;
      if (entry.isDirectory()) {
        entries.push({ path: at, type: 'folder' });
        visit(full, at);
      } else {
        const { size, mtimeMs } = fs.lstatSync(full);
        entries.push({ path: at, type: entry.isSymbolicLink() ? 'link' : 'file', size, mtimeMs });
      }
    }
  };
  visit(root, root);
  return entries;
}

/**
 * Writes the names, sizes and times of everything below `roots` to `outFile`; opens no file there. -> { file, error }.
 * After an error there is no `outFile`, so that compareListings cannot find the folders identical. The file holds real
 * paths of this machine: name it listing-*.json, which stays local (.gitignore).
 */
export function listing(outFile, { roots = systemFolders() } = {}) {
  const file = abs(outFile);
  fs.rmSync(file, { force: true });
  try {
    writeJson(file, { schemaVersion: LISTING_VERSION, roots, entries: roots.flatMap(entriesOf) });
    return { file, error: null };
  } catch (err) {
    return { file, error: err.message };
  }
}

function readListing(file) {
  const doc = JSON.parse(readText(file)); // the error of a missing file names it
  if (doc.schemaVersion !== LISTING_VERSION) {
    throw new Error(`${file}: schemaVersion ${doc.schemaVersion ?? '(none)'}, this script reads ${LISTING_VERSION}`);
  }
  return doc;
}

/**
 * Compares two files that listing() wrote. -> { identical, lines }: lines is ['identical'], or one line `added: `,
 * `removed: ` or `changed: ` with the path per entry, or the reason why the two cannot be compared.
 */
export function compareListings(beforeFile, afterFile) {
  let before;
  let after;
  try {
    [before, after] = [readListing(beforeFile), readListing(afterFile)];
  } catch (err) {
    return { identical: false, lines: [err.message] };
  }
  if (JSON.stringify(before.roots) !== JSON.stringify(after.roots)) {
    return { identical: false, lines: ['the two listings do not cover the same folders'] };
  }
  const [old, now] = [before, after].map((doc) => new Map(doc.entries.map((entry) => [entry.path, JSON.stringify(entry)])));
  const lines = [
    ...[...now.keys()].filter((p) => !old.has(p)).map((p) => `added: ${p}`),
    ...[...old.keys()].filter((p) => !now.has(p)).map((p) => `removed: ${p}`),
    ...[...old.keys()].filter((p) => now.has(p) && now.get(p) !== old.get(p)).map((p) => `changed: ${p}`),
  ];
  return lines.length === 0 ? { identical: true, lines: ['identical'] } : { identical: false, lines };
}

// ---- a busy machine ---------------------------------------------------------------------------------------------------

const BUSY_IMAGES = ['cmake.exe', 'msbuild.exe', 'cl.exe', 'clang-tidy.exe', 'krate_demo_host_spike.exe'];
const GATE_SCRIPT = 'run-gate.js';

/** Every running process as { pid, image, commandLine }; commandLine is null where Windows does not give it. */
export function runningProcesses() {
  const query = "$ErrorActionPreference = 'Stop'; Get-CimInstance Win32_Process | "
    + "Select-Object @{n='pid';e={$_.ProcessId}}, @{n='image';e={$_.Name}}, @{n='commandLine';e={$_.CommandLine}} | "
    + 'ConvertTo-Json -Compress -AsArray -EscapeHandling EscapeNonAscii'; // the console code page turns an arrow into 0x1A
  const r = spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-Command', query],
    { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS, maxBuffer: 64 << 20 });
  if (r.error || r.status !== 0) throw new Error(`process list unreadable: ${r.error?.message ?? r.stderr.trim()}`);
  return JSON.parse(r.stdout);
}

/**
 * The first running build, clang-tidy, test executable, host spike or gate as "<image> (pid N)[: <command line>]", or
 * null. Throws when the process list is unreadable or empty: that never counts as an idle machine.
 */
export function busyMachine(readProcesses = runningProcesses) {
  const processes = readProcesses();
  if (processes.length === 0) throw new Error('process list unreadable: it is empty');
  for (const { pid, image, commandLine } of processes) {
    if (pid === process.pid) continue;
    const name = image.toLowerCase();
    if (BUSY_IMAGES.includes(name) || name.endsWith('_tests.exe')) return `${image} (pid ${pid})`;
    if (name === 'node.exe' && commandLine?.includes(GATE_SCRIPT)) return `${image} (pid ${pid}): ${commandLine.trim()}`;
  }
  return null;
}
