// Launch environment for the host spike (specs/krate-demo-phase1 plan §3.4 "driver/launch-env.mjs", task T024).
// - makeLaunchEnv: a redirected APPDATA inside a marker-guarded probe root (PD10, FR-012), seeded with the update
//   checker's update_state.json when asked (FR-046);
// - snapshotAppData: the reading of the redirected APPDATA that a `snapshot` step stores (PD16, FR-044, SC-034);
// - protectedRoots / listRoots / kratePluginProcesses / compareListings: the FR-013 before / after evidence that no run
//   wrote into the user's folders (SC-017).
// Node built-ins only (FR-081).
import { execFileSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const MARKER = '.krate-demo-probe-appdata';
const PROBE_ROOT_PREFIX = 'krate-demo-appdata-';
const DEFAULT_PLUGINS_DIR = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..', '..', 'plugins');

const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex');

// Environment variable names are case-insensitive on Windows, but a copied process.env is a plain object.
function envKey(env, name) {
  if (Object.hasOwn(env, name)) return name;
  const upper = name.toUpperCase();
  return Object.keys(env).find((k) => k.toUpperCase() === upper);
}

function envValue(env, name) {
  const key = envKey(env, name);
  return key === undefined ? undefined : env[key];
}

function requireEnv(env, name) {
  const value = envValue(env, name);
  if (!value) throw new Error(`launch-env: environment variable ${name} is not set`);
  return value;
}

function assertPluginName(plugin) {
  if (typeof plugin !== 'string' || !/^[A-Za-z0-9_-]+$/.test(plugin)) {
    throw new Error(`launch-env: plugin name ${JSON.stringify(plugin)} is not a plain directory name`);
  }
}

// Krate Audio settings directory of a plugin under an APPDATA directory: the path the update checker and the zoom
// store use (plugins/shared/src/update/update_checker.cpp:310, plugins/shared/src/ui/editor_zoom.h:7).
const pluginSettingsDir = (appData, plugin) => path.join(appData, 'Krate Audio', plugin);

/**
 * A fresh probe root `<TEMP>/krate-demo-appdata-XXXXXX/` holding the marker file and the empty directory `appdata/`,
 * which becomes APPDATA in the returned env (PD10). TEMP is read from baseEnv when it is given, so tests stay in their
 * own temp directory. With `seed`, update_state.json is written into it (FR-046). `seedFiles` is a list of
 * { relativePath, content } written below appdata/ (specs/krate-demo-phase11 plan 3.12); a path outside it is refused
 * before anything is created.
 * -> { env, probeRoot, appData, seedPath|null, seedSha256|null, seedContent|null, seedFiles: [{ relPath, sha256 }] }
 */
export function makeLaunchEnv({ plugin, seed, seedFiles = [], baseEnv = process.env, now = () => Date.now() }) {
  assertPluginName(plugin);
  const filesToSeed = seedFiles.map(checkedSeedFile);
  const tmp = envValue(baseEnv, 'TEMP') || envValue(baseEnv, 'TMP') || os.tmpdir();
  const probeRoot = fs.mkdtempSync(path.join(tmp, PROBE_ROOT_PREFIX));
  fs.writeFileSync(path.join(probeRoot, MARKER), '');
  const appData = path.join(probeRoot, 'appdata');
  fs.mkdirSync(appData);

  const env = { ...baseEnv };
  for (const key of Object.keys(env)) {
    if (key.toUpperCase() === 'APPDATA') delete env[key];
  }
  env.APPDATA = appData;

  let seeded = { path: null, sha256: null, content: null };
  if (seed) seeded = seedUpdateState(appData, plugin, Math.floor(now() / 1000));
  for (const { relPath, content } of filesToSeed) {
    const file = path.join(appData, relPath);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, content);
  }
  return {
    env, probeRoot, appData, seedPath: seeded.path, seedSha256: seeded.sha256, seedContent: seeded.content,
    seedFiles: filesToSeed.map(({ relPath, content }) => ({ relPath, sha256: sha256(content) })),
  };
}

// One seedFiles entry as { relPath, content }, relPath normalized with forward slashes; throws when the path is not
// that of a file below the folder. `C:x` is refused by its drive: path.isAbsolute does not count it as absolute.
function checkedSeedFile({ relativePath, content }) {
  const refuse = (why) => { throw new Error(`launch-env: seed file ${JSON.stringify(relativePath)} ${why}`); };
  if (typeof relativePath !== 'string') refuse('has no path');
  if (path.isAbsolute(relativePath) || /^[A-Za-z]:/.test(relativePath)) refuse('is not a relative path');
  const relPath = path.normalize(relativePath).replace(/\\/g, '/');
  if (relPath === '..' || relPath.startsWith('../')) refuse('leaves the APPDATA folder');
  if (relPath === '.' || relPath.endsWith('/')) refuse('does not name a file');
  if (typeof content !== 'string' && !(content instanceof Uint8Array)) refuse('has no content (a string or bytes)');
  return { relPath, content };
}

/**
 * Writes exactly {"last_check_epoch":N} to <appData>/Krate Audio/<plugin>/update_state.json (FR-046): the key the
 * update checker reads (plugins/shared/src/update/update_checker.cpp:265-266). -> { path, content, sha256 }
 */
export function seedUpdateState(appData, plugin, epochSeconds) {
  assertPluginName(plugin);
  if (!Number.isInteger(epochSeconds)) throw new Error(`launch-env: epoch ${epochSeconds} is not an integer`);
  const dir = pluginSettingsDir(appData, plugin);
  fs.mkdirSync(dir, { recursive: true });
  const file = path.join(dir, 'update_state.json');
  const content = `{"last_check_epoch":${epochSeconds}}`;
  fs.writeFileSync(file, content);
  return { path: file, content, sha256: sha256(content) };
}

// Every file and directory under `root`, sorted by relative path (forward slashes). Links and junctions are recorded
// as files of size 0 with no hash and are never followed, so a listing never leaves its root.
function walkTree(root) {
  const files = [];
  const dirs = [];
  const visit = (dir, rel) => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const relPath = rel ? `${rel}/${entry.name}` : entry.name;
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        dirs.push(relPath);
        visit(full, relPath);
      } else if (entry.isSymbolicLink()) {
        files.push({ full, relPath, link: true });
      } else {
        files.push({ full, relPath, link: false });
      }
    }
  };
  visit(root, '');
  const byPath = (a, b) => (a < b ? -1 : a > b ? 1 : 0);
  files.sort((a, b) => byPath(a.relPath, b.relPath));
  dirs.sort(byPath);
  return { files, dirs };
}

function fileReading(full) {
  if (!fs.existsSync(full)) return 'absent';
  const data = fs.readFileSync(full);
  return { path: full, size: data.length, sha256: sha256(data) };
}

/**
 * The reading of a redirected APPDATA (PD16): update_state.json and ui_state.json of <appData>/Krate Audio/<plugin>,
 * each { path, size, sha256 } or 'absent', plus every file under appData as { relPath, size, sha256 }.
 */
export function snapshotAppData(appData, plugin) {
  assertPluginName(plugin);
  const dir = pluginSettingsDir(appData, plugin);
  const files = walkTree(appData).files.map(({ full, relPath, link }) => {
    if (link) return { relPath, size: 0, sha256: null, link: true };
    const data = fs.readFileSync(full);
    return { relPath, size: data.length, sha256: sha256(data) };
  });
  return {
    updateState: fileReading(path.join(dir, 'update_state.json')),
    uiState: fileReading(path.join(dir, 'ui_state.json')),
    files,
  };
}

/**
 * FR-046 / SC-034 evidence of one seeded run: the seed `launch` wrote (makeLaunchEnv's seedPath / seedContent /
 * seedSha256) and the update_state.json row of `listingAfter` (the stop reply's appDataListing, or a snapshot's
 * `files`; relPath with either slash). -> { path, content, sha256Before, sha256After, equal }, or null when unseeded.
 * With launch.seedFiles it also holds `files`, one { relPath, sha256Before, sha256After, equal } per declared file, and
 * `equal` covers them all; without the update-check seed the four fields before `equal` are then null.
 */
export function seedEvidence(launch, listingAfter, plugin) {
  const seedFiles = launch.seedFiles ?? [];
  if (!launch.seedPath && seedFiles.length === 0) return null;
  const hashAfter = (rel) => {
    if (!Array.isArray(listingAfter)) return 'absent: no listing after the run';
    return listingAfter.find((f) => String(f.relPath).replace(/\\/g, '/') === rel)?.sha256 ?? 'absent';
  };
  const sha256After = launch.seedPath ? hashAfter(`Krate Audio/${plugin}/update_state.json`) : null;
  const evidence = {
    path: launch.seedPath, content: launch.seedContent, sha256Before: launch.seedSha256, sha256After,
    equal: sha256After === launch.seedSha256,
  };
  if (seedFiles.length === 0) return evidence;
  const files = seedFiles.map(({ relPath, sha256: before }) => {
    const after = hashAfter(relPath);
    return { relPath, sha256Before: before, sha256After: after, equal: after === before };
  });
  return { ...evidence, equal: evidence.equal && files.every((f) => f.equal), files };
}

/** True when the probe root no longer exists (FR-012, SC-017). */
export function checkRemoved(probeRoot) {
  return !fs.existsSync(probeRoot);
}

/**
 * The six FR-013 roots, from the given environment: the three system VST3 folders of FR-011, %PROGRAMDATA%\Krate Audio,
 * the real %APPDATA%\Krate Audio and %USERPROFILE%\Documents\Krate Audio. Each is { kind, root }; compareListings
 * uses `kind` to decide which changes a host with a plugin loaded could explain. Pass the real environment, never a
 * launch env (its APPDATA is the redirected one).
 */
export function protectedRoots(env = process.env) {
  return [
    { kind: 'vst3', root: path.join(requireEnv(env, 'LOCALAPPDATA'), 'Programs', 'Common', 'VST3') },
    { kind: 'vst3', root: path.join(requireEnv(env, 'CommonProgramFiles'), 'VST3') },
    { kind: 'vst3', root: path.join(requireEnv(env, 'CommonProgramFiles(x86)'), 'VST3') },
    { kind: 'programdata', root: path.join(requireEnv(env, 'ProgramData'), 'Krate Audio') },
    { kind: 'appdata', root: path.join(requireEnv(env, 'APPDATA'), 'Krate Audio') },
    { kind: 'documents', root: path.join(requireEnv(env, 'USERPROFILE'), 'Documents', 'Krate Audio') },
  ];
}

/**
 * Recursive listing of each root (a path string or a { kind, root } of protectedRoots):
 * [{ root, kind, absent, dirs: [relPath], files: [{ path, size, mtimeMs, sha256 }] }], paths relative to the root with
 * forward slashes. A missing root gives absent: true and empty lists. Directories are listed too, because creating one
 * (the user preset directory, for example) is a write.
 */
export function listRoots(roots) {
  return roots.map((r) => {
    const { root, kind = null } = typeof r === 'string' ? { root: r } : r;
    if (!fs.existsSync(root)) return { root, kind, absent: true, dirs: [], files: [] };
    const { files, dirs } = walkTree(root);
    return {
      root,
      kind,
      absent: false,
      dirs,
      files: files.map(({ full, relPath, link }) => {
        const st = fs.lstatSync(full);
        if (link) return { path: relPath, size: 0, mtimeMs: st.mtimeMs, sha256: null, link: true };
        return { path: relPath, size: st.size, mtimeMs: st.mtimeMs, sha256: sha256(fs.readFileSync(full)) };
      }),
    };
  });
}

/** Parses `tasklist /fo csv /nh` output into [{ image, pid }]; the "INFO: No tasks ..." line gives no row. */
export function parseTasklistCsv(text) {
  const rows = [];
  for (const line of text.split(/\r?\n/)) {
    if (!line.startsWith('"')) continue;
    const fields = [];
    let i = 0;
    while (i < line.length && line[i] === '"') {
      let value = '';
      i++;
      while (i < line.length) {
        if (line[i] === '"' && line[i + 1] === '"') {
          value += '"';
          i += 2;
        } else if (line[i] === '"') {
          i++;
          break;
        } else {
          value += line[i++];
        }
      }
      fields.push(value);
      if (line[i] === ',') i++;
    }
    rows.push({ image: fields[0], pid: Number(fields[1]) });
  }
  return rows;
}

const runTasklist = (cmd, args) => execFileSync(cmd, args, { encoding: 'utf8', windowsHide: true });

/**
 * The running processes that have a Krate plugin module loaded: `tasklist /m <Plugin>.vst3 /fo csv /nh` for every
 * directory under plugins/ except shared (FR-013).
 * tasklist /m docs: https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/tasklist
 * -> [{ image, pid, plugin, module }]
 */
export function kratePluginProcesses({ pluginsDir = DEFAULT_PLUGINS_DIR, exec = runTasklist } = {}) {
  const plugins = fs.readdirSync(pluginsDir, { withFileTypes: true })
    .filter((e) => e.isDirectory() && e.name !== 'shared')
    .map((e) => e.name)
    .sort();
  const procs = [];
  for (const plugin of plugins) {
    const module = `${plugin[0].toUpperCase()}${plugin.slice(1)}.vst3`;
    for (const row of parseTasklistCsv(exec('tasklist', ['/m', module, '/fo', 'csv', '/nh']))) {
      procs.push({ ...row, plugin, module });
    }
  }
  return procs;
}

// The changes between two listings of the same roots: [{ root, kind, path, change }], path '' for the root itself.
function diffListings(before, after) {
  if (before.length !== after.length || before.some((b, i) => b.root !== after[i].root)) {
    throw new Error('launch-env: the two listings do not cover the same roots in the same order');
  }
  const changes = [];
  before.forEach((b, i) => {
    const a = after[i];
    const add = (p, change) => changes.push({ root: b.root, kind: b.kind, path: p, change });
    if (b.absent !== a.absent) add('', a.absent ? 'root-removed' : 'root-created');
    const bDirs = new Set(b.dirs);
    const aDirs = new Set(a.dirs);
    for (const d of a.dirs) if (!bDirs.has(d)) add(d, 'dir-added');
    for (const d of b.dirs) if (!aDirs.has(d)) add(d, 'dir-removed');
    const bFiles = new Map(b.files.map((f) => [f.path, f]));
    const aFiles = new Map(a.files.map((f) => [f.path, f]));
    for (const [p, f] of aFiles) {
      const old = bFiles.get(p);
      if (!old) add(p, 'added');
      else if (old.size !== f.size || old.mtimeMs !== f.mtimeMs || old.sha256 !== f.sha256) add(p, 'modified');
    }
    for (const p of bFiles.keys()) if (!aFiles.has(p)) add(p, 'removed');
  });
  return changes;
}

/**
 * FR-013's three outcomes: 'identical' when nothing changed; 'inconclusive' when every changed path lies under
 * %APPDATA%\Krate Audio\<P> or under <P>.vst3 in a system VST3 folder, for a plugin <P> whose module a recorded process
 * had loaded; 'changed' otherwise. `procs` is kratePluginProcesses()'s list.
 */
export function compareListings(before, after, procs) {
  const changes = diffListings(before, after);
  if (changes.length === 0) return 'identical';
  const loaded = new Set(procs.map((p) => (p.plugin ?? p.module.replace(/\.vst3$/i, '')).toLowerCase()));
  const explained = ({ kind, path: p }) => {
    const top = p.split('/')[0].toLowerCase();
    if (p === '') return false;
    if (kind === 'appdata') return loaded.has(top);
    if (kind === 'vst3') return top.endsWith('.vst3') && loaded.has(top.slice(0, -'.vst3'.length));
    return false;
  };
  return changes.every(explained) ? 'inconclusive' : 'changed';
}
