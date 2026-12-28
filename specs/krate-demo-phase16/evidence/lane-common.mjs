// Shared helpers of the Krate Demo Phase 16 lane scripts (specs/krate-demo-phase16 tasks.md T015, plan §3.8 and §4.1).
// Exports only, no CLI. Re-exports what fits of Phase 14's and Phase 15's helpers and adds this phase's paths, the
// versioned reads, the acceptance data file, the check of lane B16's record, the redaction and the child runner. Names no
// plugin: the plugin comes from the data file. Reads no stdin, asks nothing, opens no socket.
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { performance } from 'node:perf_hooks';

import { sha256File } from '../../krate-demo-phase14/evidence/lane-common.mjs';
import { abs, APP_DIR, errText, MAIN_TS } from '../../krate-demo-phase15/evidence/lane-common.mjs';

export {
  busyMachine, requireTool, sha256File, writeJson, headCommit, listing, compareListings, checkInstallsOff, PHASE_TREE, bundleOf,
} from '../../krate-demo-phase14/evidence/lane-common.mjs';
export { loadApp, checkList, errText, abs, APP_DIR, MAIN_TS } from '../../krate-demo-phase15/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase16/evidence/records';
// Projects, media and full logs; never the repository.
export const SCRATCH_DIR = 'F:/tmp/krate-demo-phase16';
export const TRIALS_DIR = 'specs/krate-demo/trials';

const START_RECORD = `${RECORDS_DIR}/start.md`;
// What lane B16's binaries are built from (spec "Order").
const BUILD_INPUTS = ['plugins', 'dsp', 'cmake', 'extern', 'apps/krate-demo/host', 'CMakeLists.txt'];

const MINUTE_MS = 60_000;
// Hang guards by subcommand, no timing bars (plan §3.8).
const APP_GUARD_MS = { run: 60 * MINUTE_MS, export: 30 * MINUTE_MS, preview: 30 * MINUTE_MS };
const DEFAULT_GUARD_MS = 5 * MINUTE_MS;
const TOOL_GUARD_MS = MINUTE_MS;
const EXIT_CLOSE_GRACE_MS = 5000;

const isObject = (v) => typeof v === 'object' && v !== null && !Array.isArray(v);
const isText = (v) => typeof v === 'string' && v.trim() !== '';

// ---- paths ------------------------------------------------------------------------------------------------------------

/** The record folder of a lane. `plugin` is the data file's member, so no lane touches another plugin's record. */
export const laneRecords = (plugin, lane, root = RECORDS_DIR) => `${root}/lane-${lane}-${plugin}`;

export const laneScratch = (plugin, lane) => `${SCRATCH_DIR}/${plugin}/lane-${lane}`;

/** The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent. */
export function phaseBase() {
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(fs.readFileSync(abs(START_RECORD), 'utf8'));
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}

// ---- reading ----------------------------------------------------------------------------------------------------------

/** A JSON document of the wanted schemaVersion. Throws when `file` cannot be read, is no JSON or has another version. */
export function readVersioned(file, { version = 1, what = 'file' } = {}) {
  let value;
  const text = fs.readFileSync(abs(file), 'utf8'); // its error names the file
  try {
    value = JSON.parse(text);
  } catch (err) {
    throw new Error(`${what} ${file} is not JSON (${errText(err)})`);
  }
  const found = value?.schemaVersion;
  if (found !== version) {
    throw new Error(`${what} ${file}: schemaVersion ${found === undefined ? '(none)' : JSON.stringify(found)}, this script reads ${version}`);
  }
  return value;
}

const relativePath = (v) => (isText(v) && !/[\\:]/.test(v) && !v.startsWith('/') && !v.split('/').includes('..') ? null
  : 'is no path relative to the repository with "/" that stays inside it');
const someText = (v) => (isText(v) ? null : 'is no text');

// One rule per member: null, or what is wrong with the value. An object of rules is an object with exactly those members.
const DATA_RULES = {
  schemaVersion: () => null, // readVersioned
  plugin: (v) => (typeof v === 'string' && /^[a-z0-9]+$/.test(v) ? null : 'is not of the form [a-z0-9]+'),
  bundle: relativePath,
  host: relativePath,
  sidecar: relativePath,
  runConfiguration: (v) => relativePath(v)
    // The application's reader takes the folder.
    ?? (v.endsWith('/run-configuration.json') ? null : 'does not end with /run-configuration.json'),
  manual: { file: relativePath, url: (v) => (isText(v) && /^https?:$/.test(URL.parse(v)?.protocol) ? null : 'is no web address') },
  demoFile: relativePath,
  trialRecord: relativePath,
  segmentEdit: {
    segmentId: someText,
    actionIndex: (v) => (Number.isInteger(v) && v >= 0 ? null : 'is no index'),
    member: (v) => (v === 'value' || v === 'to' ? null : 'is neither "value" nor "to"'),
    value: (v) => (typeof v === 'number' && v >= 0 && v <= 1 ? null : 'is no number from 0 to 1'),
  },
  narrationEdit: { narrationId: someText, text: someText },
};
// null until the trial is finished.
const TRIAL_MEMBERS = ['demoFile', 'trialRecord', 'segmentEdit', 'narrationEdit'];

function memberProblems(value, rules, prefix = '') {
  const problems = Object.keys(value).filter((name) => !Object.hasOwn(rules, name)).map((name) => `unknown member ${prefix}${name}`);
  for (const [name, rule] of Object.entries(rules)) {
    const at = `${prefix}${name}`;
    const v = value[name];
    if (!Object.hasOwn(value, name)) problems.push(`member ${at} is missing`);
    else if (prefix === '' && v === null && TRIAL_MEMBERS.includes(name)) continue;
    else if (typeof rule !== 'function') problems.push(...(isObject(v) ? memberProblems(v, rule, `${at}.`) : [`${at} is no object`]));
    else if (rule(v) !== null) problems.push(`${at} ${rule(v)}`);
  }
  return problems;
}

/**
 * The acceptance data file (plan §4.1). Throws naming everything that is wrong with it. With `needsTrial`, which only an
 * explicit false turns off, a member that is filled in after the trial must not be null.
 */
export function readAcceptanceData(file, { needsTrial = true } = {}) {
  const data = readVersioned(file, { what: 'acceptance data file' });
  const problems = memberProblems(data, DATA_RULES);
  if (problems.length > 0) throw new Error(`acceptance data file ${file}: ${problems.join('; ')}`);
  const open = TRIAL_MEMBERS.filter((name) => data[name] === null);
  if (needsTrial && open.length > 0) {
    throw new Error(`acceptance data file ${file}: ${open.join(', ')} still null (filled in when lane T16 is finished)`);
  }
  return data;
}

/**
 * null, or why a run configuration does not keep the editor from a live update check, an outbound network call: it needs a
 * seed with a key that is set to the session's start (specs/krate-demo-phase10/spec.md:936-941).
 */
export function seedProblem(configuration) {
  const seeds = configuration?.seeds;
  if (!Array.isArray(seeds) || seeds.length === 0) return 'the run configuration has no seeds';
  return seeds.some((s) => Array.isArray(s?.sessionStartKeys) && s.sessionStartKeys.length > 0) ? null
    : 'no seed of the run configuration has sessionStartKeys';
}

// ---- lane B16's record ------------------------------------------------------------------------------------------------

const git = (args) => spawnSync('git', args, { cwd: abs('.'), encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });

// `git diff --quiet` of the working tree against `commit` for what the binaries are built from: 0 the same, 1 changed
// (an untracked file too), anything else when the commit is not in HEAD's history or git gave no answer.
function diffQuiet(commit) {
  if (git(['merge-base', '--is-ancestor', commit, 'HEAD']).status !== 0) return 128;
  const diff = git(['diff', '--quiet', commit, '--', ...BUILD_INPUTS]).status;
  if (diff !== 0) return diff;
  const status = git(['status', '--porcelain', '--untracked-files=all', '--', ...BUILD_INPUTS]);
  if (status.status !== 0) return 128;
  return status.stdout.trim() === '' ? 0 : 1;
}

/**
 * Why lane B16's record (read with readVersioned) cannot be used now; [] when it can. HEAD may have moved, but nothing the
 * binaries are built from may have (spec "Order", PD8). `gitDiffQuiet(commit)` gives an exit code as diffQuiet does.
 */
export function buildProblems(record, { gitDiffQuiet = diffQuiet, sha256 = sha256File } = {}) {
  const problems = [];
  if (record.pass !== true) problems.push('the build did not pass');
  if (!/^[0-9a-f]{40}$/.test(record.head ?? '')) {
    problems.push('the record names no commit');
  } else {
    const code = gitDiffQuiet(record.head);
    if (code === 1) problems.push(`${BUILD_INPUTS.join(', ')}: changed since the build at ${record.head}`);
    else if (code !== 0) problems.push(`commit ${record.head} of the build is not in this branch's history`);
  }
  for (const key of ['host', 'plugin']) {
    const binary = record.binaries?.[key];
    if (!isText(binary?.path) || !isText(binary.sha256)) problems.push(`no ${key} binary with a path and a SHA-256 in the record`);
    else if (!fs.existsSync(abs(binary.path))) problems.push(`${binary.path} (${key}) is missing`);
    else if (sha256(binary.path) !== binary.sha256) problems.push(`${binary.path} (${key}) changed since the build`);
  }
  return problems;
}

// ---- redaction --------------------------------------------------------------------------------------------------------

/**
 * A function that gives a copy of a string or of a JSON value, at every depth and member names included, with `folder`
 * replaced by `word`: with back slashes, forward slashes or both, as JSON escapes them, in any letter case, and as the real
 * path when the folder is behind a link.
 */
export function redactor(folder, word) {
  const folders = [path.resolve(folder)];
  try {
    folders.push(fs.realpathSync.native(folder));
  } catch {
    // It does not exist (yet): there is no other path to it.
  }
  const spellings = folders.map((f) => {
    const parts = f.split(/[\\/]+/).filter((p) => p !== '').map((p) => RegExp.escape(p));
    // A drive root alone would also match the end of a word before a colon.
    return parts.length === 1 ? `${parts[0]}[\\\\/]+` : parts.join('[\\\\/]+');
  });
  // The longest first, so that a folder inside the other one is replaced whole.
  const pattern = new RegExp(spellings.sort((a, b) => b.length - a.length).join('|'), 'gi');
  const clean = (value) => {
    if (typeof value === 'string') return value.replace(pattern, () => word);
    if (Array.isArray(value)) return value.map(clean);
    return isObject(value) ? Object.fromEntries(Object.entries(value).map(([k, v]) => [clean(k), clean(v)])) : value;
  };
  return clean;
}

// ---- children ---------------------------------------------------------------------------------------------------------

// `base` with `changes`, whose names replace a variable of the same name in any letter case: Windows knows one, and Node
// would hand over the one that sorts first.
function mergedEnv(base, changes) {
  const env = { ...base };
  for (const [name, value] of Object.entries(changes)) {
    for (const other of Object.keys(env)) if (other.toLowerCase() === name.toLowerCase()) delete env[other];
    env[name] = value;
  }
  return env;
}

/**
 * Runs a program with its stdin at its end and TEMP and TMP in the scratch folder (`env` adds to the environment and
 * wins); resolves { label, exitCode, timedOut, wallMs, stdout, stderr }. Both outputs go through `clean` before they are
 * returned or written to `log`, stdout first. After `guardMs`, a hang guard, the program is ended with its process tree.
 * exitCode is null when it could not be started; stderr then ends with the reason.
 */
export function runChild(label, exe, args, { cwd, env = {}, log, guardMs = DEFAULT_GUARD_MS, clean = (s) => s } = {}) {
  const temp = path.resolve(SCRATCH_DIR, 'tmp');
  const childEnv = mergedEnv(mergedEnv(process.env, { TEMP: temp, TMP: temp }), env);
  if (Object.values(childEnv).includes(temp)) fs.mkdirSync(temp, { recursive: true });
  return new Promise((resolve) => {
    const t0 = performance.now();
    const child = spawn(exe, args, { cwd, env: childEnv, windowsHide: true, stdio: ['pipe', 'pipe', 'pipe'] });
    child.stdin.on('error', () => {}); // the child ended first
    child.stdin.end();
    const out = { stdout: [], stderr: [] };
    for (const name of ['stdout', 'stderr']) child[name].on('data', (d) => out[name].push(d));
    let timedOut = false;
    const guard = setTimeout(() => {
      timedOut = true;
      spawnSync('taskkill', ['/F', '/T', '/PID', String(child.pid)], { windowsHide: true, timeout: TOOL_GUARD_MS });
    }, guardMs);
    let done = false;
    const finish = (exitCode, error) => {
      if (done) return;
      done = true;
      clearTimeout(guard);
      const wallMs = Math.round(performance.now() - t0);
      for (const name of ['stdout', 'stderr']) child[name].destroy();
      const stdout = clean(Buffer.concat(out.stdout).toString('utf8'));
      const stderr = clean(`${Buffer.concat(out.stderr).toString('utf8')}${error}`);
      if (log !== undefined) {
        fs.mkdirSync(path.dirname(abs(log)), { recursive: true });
        fs.writeFileSync(abs(log), `${stdout}${stderr}`);
      }
      resolve({ label, exitCode, timedOut, wallMs, stdout, stderr });
    };
    child.once('error', (err) => finish(null, `${errText(err)}\n`));
    child.once('close', (code) => finish(code, ''));
    // A grandchild that inherited a pipe must not hold the script.
    child.once('exit', (code) => setTimeout(() => finish(code, ''), EXIT_CLOSE_GRACE_MS).unref());
  });
}

/** The application's command line: runChild with node, src/cli/main.ts and apps/krate-demo. */
export function runApp(label, args, options = {}) {
  return runChild(label, process.execPath, [MAIN_TS, ...args],
    { ...options, cwd: APP_DIR, guardMs: options.guardMs ?? APP_GUARD_MS[args[0]] });
}

/**
 * The processes of that name alive now, as `pid@created`. Throws when the list cannot be read: an unreadable list never
 * counts as "none left".
 */
export function hostProcesses(name = 'krate_demo_host.exe', shell = 'pwsh') {
  const script = `$ErrorActionPreference = 'Stop'; @(Get-CimInstance Win32_Process -Filter "Name='${name}'" | `
    + "ForEach-Object { \"$($_.ProcessId)@$($_.CreationDate.ToString('o'))\" }) | ConvertTo-Json -Compress -AsArray";
  const r = spawnSync(shell, ['-NoProfile', '-NonInteractive', '-EncodedCommand', Buffer.from(script, 'utf16le').toString('base64')],
    { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });
  if (r.error || r.status !== 0) throw new Error(`process list unreadable: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout.trim() === '' ? [] : JSON.parse(r.stdout);
}
