// run-headless.mjs -- runs every agent-run headless probe of the Krate Demo Phase 1 spike (specs/krate-demo-phase1
// plan §3.4 "driver/run-headless.mjs", task T041; PD13, PD15; FR-006, FR-011, FR-013, FR-022, FR-031 check 2, FR-036,
// FR-037, FR-041, FR-042, FR-060 to FR-064; SC-005, SC-010, SC-012, SC-014 to SC-017, SC-032). Probe code: never shipped.
//
// CLI: node run-headless.mjs [--jobs N] [--only <job name>] [--dry-run]
//   --jobs N     at most N jobs at a time, 1 to 4 (default 4, PD13)
//   --only name  run one job alone (plan R6: a failed job is re-run alone before it is called a defect)
//   --dry-run    validate every step file, print the plan and the estimate, spawn nothing
//
// Before any spawn it validates every step file it uses with allowPause: false (a `pause` step or "mode":"window" is
// refused, plan §3.4 "Headless runs take no user input") and prints the job list and the estimated wall clock
// (audio seconds / jobs). It refuses to start when the estimate exceeds 300 s: such a measurement is a main-loop lane.
//
// Every job is a child process with one command line (FR-006): a step-file job is the probe-driver.mjs CLI in headless
// mode, which has no prompt, so its validateSteps refuses a pause a second time; an IPC job is ipc-probe.mjs (T042's
// CLI); the SC-005 refusal job spawns the spike once per case, each case one command line. Each job gets its own TEMP
// directory, so the probe roots its spikes create (launch-env.mjs makeLaunchEnv, PD10) can be found and checked.
// Per job: FR-013 listings before and after with the comparison outcome and the Krate module processes, env.json
// (FR-006 sub-fields), command.txt, result.json, the redirected APPDATA and the removal check (SC-017).
// Records go to specs/krate-demo/probes/records/<P1-NN>/<job>/; logs and media to F:/tmp/krate-demo-probes/<P1-NN>/.
// Analyses record numbers only and invent no threshold: every bar below is the spec's (cited where it is checked).
//
// Exit codes: 0 every functional bar met; 1 a job or a bar failed; 2 usage, validation or a missing input (nothing
// spawned); 3 refused: the estimate exceeds 300 s (nothing spawned).

import { execFileSync, spawn } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { compileSchedule, REPO_ROOT, resolveSpikeExe, selectVariant, validateSteps } from './probe-driver.mjs';
import {
  checkRemoved, compareListings, kratePluginProcesses, listRoots, makeLaunchEnv, MARKER, protectedRoots,
} from './launch-env.mjs';
import { findOnset, NULL_CEILING, rmsDb } from '../analysis/level.mjs';
import { alignedNullDb, judgeRenderPair } from '../analysis/render-pair.mjs';
import { readWav } from '../analysis/wav.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const STEPS_DIR = path.join(HERE, '..', 'host-spike', 'steps');
const DRIVER = path.join(HERE, 'probe-driver.mjs');
const IPC_PROBE = path.join(HERE, '..', 'ipc', 'ipc-probe.mjs');
const RECORDS = path.join(REPO_ROOT, 'specs', 'krate-demo', 'probes', 'records');
const MEDIA = 'F:/tmp/krate-demo-probes';

const MAX_JOBS = 4; // PD13
const ESTIMATE_LIMIT_S = 300; // tasks.md T041: a measurement longer than about 5 minutes is a main-loop lane
const SR = 48000; // every step file loads at 48000 / 256 (FR-020)
const BLOCK = 256;
const PROBE_ROOT_PREFIX = 'krate-demo-appdata-'; // launch-env.mjs makeLaunchEnv
// A ref the driver resolves only at run time (the plugin's tail) is estimated at 576000 samples: the bound
// p1-07-midi.json's own comment derives for the largest tail the plugin can report (about 540070 samples).
const UNKNOWN_REF_SAMPLES = 576000;
// Run time of the IPC modes in seconds, for the estimate only. stdout is plan §3.5's "60 s processing"; the others
// are round trips and timeouts with no audio clock, guessed here until P1-20 and P1-22 measure them.
const IPC_MODES = [
  { mode: 'functional', entry: 'P1-20', sc: 'SC-015', estimateS: 20 },
  { mode: 'stdout', entry: 'P1-21', sc: 'SC-015', estimateS: 60 },
  { mode: 'containment', entry: 'P1-22', sc: 'SC-016', estimateS: 5 },
  { mode: 'version', entry: 'P1-21', sc: 'SC-015', estimateS: 2 },
];

// The spec's bars.
const READBACK_TOL = 1e-6; // FR-032, SC-010
const ONSET_BAR_SAMPLES = Math.round(SR * 0.010); // SC-010: onset within 10 ms (480 samples, plan §7)
const RISE_BAR_DB = 40; // SC-010: 100 ms after at least 40 dB above max(100 ms before, -100 dBFS)
const FLOOR_DB = -100;
const WINDOW_100MS = Math.round(SR * 0.100);
const SPACING_EXTRA = Math.round(SR * 0.500); // FR-036: notes spaced by at least getTailSamples() + 500 ms
const PACING_SECONDS = 60; // SC-010: every block of a 60 s run processed
const REPEATABLE_DB = 60; // SC-012: "D4 repeatable" only at 60 dB or more
const RESET_NULL_LEN = SR * 2; // plan §7: the 2 s null of each reset route against a fresh instance
const CONTEXT_FLAGS = ['kPlaying', 'kTempoValid', 'kTimeSigValid', 'kProjectTimeMusicValid']; // SC-010, FR-023
const REFUSAL_EXIT = 3; // spike_app.h ExitCode::PathRefused (FR-011)
const REFUSAL_MESSAGE = /^refused: .+ is under .+ \(system VST3 folder\)$/; // spike_app.cpp startUp step 3

// ---------------------------------------------------------------------------------------------------------------
// Jobs
// ---------------------------------------------------------------------------------------------------------------
function stepJob(name, file, entry, sc, variant, extra = {}) {
  return { name, kind: 'steps', file, entry, sc, variant, ...extra };
}

export function buildJobs() {
  const jobs = [{ name: 'sc005-refusals', kind: 'refusals', entry: 'P1-01', sc: 'SC-005' }];
  jobs.push(stepJob('p1-01-load', 'p1-01-load.json', 'P1-01', 'SC-010'));
  jobs.push(stepJob('p1-02-pacing', 'p1-02-pacing.json', 'P1-02', 'SC-010'));
  jobs.push(stepJob('p1-03-param-path', 'p1-03-param-path.json', 'P1-03', 'SC-010'));
  for (const pair of ['macro', 'voice', 'morph']) {
    for (const v of ['with', 'without']) {
      jobs.push(stepJob(`p1-04-render-${pair}-${v}`, `p1-04-render-pair-${pair}.json`, 'P1-04', 'SC-010', v, { pair }));
    }
  }
  for (const v of ['run1', 'run2']) jobs.push(stepJob(`p1-07-midi-${v}`, 'p1-07-midi.json', 'P1-07', 'SC-010', v));
  jobs.push(stepJob('p1-10-presets', 'p1-10-presets.json', 'P1-10', 'SC-014'));
  for (const v of ['routes', 'fresh-default', 'fresh-preset']) {
    jobs.push(stepJob(`p1-11-reset-${v}`, 'p1-11-reset.json', 'P1-11', 'SC-014', v));
  }
  jobs.push(stepJob('p1-12-q15', 'p1-12-q15.json', 'P1-12', 'SC-014'));
  jobs.push(stepJob('p1-32-schedule', 'p1-32-schedule.json', 'P1-07', 'SC-032')); // SC-032: P1-07 quotes the lines
  jobs.push(stepJob('p1-06-ramp', 'p1-06-ramp.json', 'P1-06', 'FR-033')); // R9: several points within one block, or one per block
  for (const m of IPC_MODES) jobs.push({ name: `ipc-${m.mode}`, kind: 'ipc', mode: m.mode, entry: m.entry, sc: m.sc, estimateS: m.estimateS });
  return jobs;
}

// Cross-job analyses, run when every input job's record exists and at least one input ran in this invocation.
const CROSS = [
  ...['macro', 'voice', 'morph'].map((pair) => ({
    name: `p1-04-check2-${pair}`, entry: 'P1-04', sc: 'SC-010', inputs: [`p1-04-render-${pair}-with`, `p1-04-render-${pair}-without`],
    file: `p1-04-render-pair-${pair}.json`, run: crossRenderPair,
  })),
  { name: 'p1-08-repeatability', entry: 'P1-08', sc: 'SC-012', inputs: ['p1-07-midi-run1', 'p1-07-midi-run2'], run: crossRepeatability },
  {
    name: 'p1-11-reset-nulls', entry: 'P1-11', sc: 'SC-014',
    inputs: ['p1-11-reset-routes', 'p1-11-reset-fresh-default', 'p1-11-reset-fresh-preset'], run: crossResetNulls,
  },
];

// ---------------------------------------------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------------------------------------------
const quoteArg = (a) => (/[\s"]/.test(a) ? `"${a.replace(/"/g, '\\"')}"` : a);
const repoRel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
const writeJson = (file, value) => fs.writeFileSync(file, `${JSON.stringify(value, null, 2)}\n`);
const sha256File = (file) => crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const bar = (sc, name, pass, detail = undefined) => ({ sc, name, pass: Boolean(pass), ...(detail === undefined ? {} : { detail }) });
const within = (a, b, tol) => typeof a === 'number' && typeof b === 'number' && Math.abs(a - b) <= tol;

// Environment names are case-insensitive on Windows, but a copied process.env is a plain object.
function withEnv(base, overrides) {
  const env = { ...base };
  for (const [name, value] of Object.entries(overrides)) {
    for (const k of Object.keys(env)) if (k.toUpperCase() === name.toUpperCase()) delete env[k];
    env[name] = value;
  }
  return env;
}

function fileFacts(file) {
  if (!file || !fs.existsSync(file)) return { path: file ?? null, absent: true };
  const st = fs.statSync(file);
  return { path: file, size: st.size, mtime: st.mtime.toISOString(), sha256: st.isFile() ? sha256File(file) : null };
}

function readJsonl(file) {
  if (!fs.existsSync(file)) return [];
  const out = [];
  for (const line of fs.readFileSync(file, 'utf8').split(/\r?\n/)) {
    if (line.trim() === '') continue;
    try {
      out.push(JSON.parse(line));
    } catch {
      out.push({ event: '<unparsed>', raw: line.slice(0, 200) });
    }
  }
  return out;
}

// The driver log (probe-driver.mjs runSteps) as an ordered list of calls with their resolved params and outcome.
function callsFromDriverLog(entries) {
  const calls = [];
  for (const e of entries) {
    if (e.event === 'call') calls.push({ method: e.method, params: e.params });
    else if (e.event === 'result' || e.event === 'error') {
      const open = [...calls].reverse().find((c) => c.method === e.method && !('result' in c) && !('error' in c));
      if (!open) continue;
      if (e.event === 'result') {
        open.result = e.result;
        open.ns = e.ns;
      } else open.error = { message: e.message, code: e.code, data: e.data };
    }
  }
  return calls;
}

// Every schedule upload, with the WAV that holds it: process_start's file, or a recreate's new file (FR-042).
function uploadsOf(calls) {
  const uploads = [];
  let wavPath = null;
  let afterReset = null;
  for (const c of calls) {
    if (c.method === 'process_start') wavPath = c.params?.wavPath ?? null;
    if (c.method === 'reset') {
      afterReset = c.params?.route ?? null;
      if (c.params?.route === 'recreate' && c.result?.wavPath) wavPath = c.result.wavPath;
    }
    if (c.method === 'upload_schedule') {
      uploads.push({
        label: afterReset ?? 'schedule', wavPath, baseSample: c.result?.baseSample ?? null,
        anchorSample: c.params?.anchorSample ?? null, startDelaySamples: c.params?.startDelaySamples ?? null,
        entries: c.params?.entries ?? [], error: c.error ?? null,
      });
      afterReset = null;
    }
  }
  return uploads;
}

// Depth ordering of render-pair.mjs: null (unmeasurable) is the worst, NULL_CEILING the deepest null.
const depthRank = (d) => (d === NULL_CEILING ? Infinity : d);
function worstDepth(depths) {
  if (depths.length === 0 || depths.includes(null)) return null;
  return depths.reduce((w, d) => (depthRank(d) < depthRank(w) ? d : w));
}
const depthAtLeast = (d, db) => d === NULL_CEILING || (typeof d === 'number' && d >= db);

// notBeforeMs: a WAV older than the job's start is a stale file of an earlier run, never this run's result.
function wavOf(file, notBeforeMs = 0) {
  if (!file || !fs.existsSync(file)) throw new Error(`WAV ${file} does not exist`);
  if (fs.statSync(file).mtimeMs < notBeforeMs) throw new Error(`WAV ${file} predates this run (a stale file)`);
  const wav = readWav(fs.readFileSync(file));
  if (wav.truncated) throw new Error(`WAV ${file} is truncated (unpatched header): never a result (FR-015)`);
  return wav;
}

function killTree(pid) {
  try {
    // taskkill /T ends the child and its children (the spike under a node child):
    // https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/taskkill
    execFileSync('taskkill', ['/pid', String(pid), '/T', '/F'], { stdio: 'ignore', windowsHide: true });
  } catch {
    // already gone
  }
}

// ---------------------------------------------------------------------------------------------------------------
// Validation and the estimate (before any spawn)
// ---------------------------------------------------------------------------------------------------------------
function replaceRefs(value) {
  if (value !== null && typeof value === 'object' && !Array.isArray(value) && typeof value.ref === 'string') {
    return UNKNOWN_REF_SAMPLES + (value.plus ?? 0);
  }
  if (Array.isArray(value)) return value.map(replaceRefs);
  if (value !== null && typeof value === 'object') return Object.fromEntries(Object.entries(value).map(([k, v]) => [k, replaceRefs(v)]));
  return value;
}

// Audio samples a step-file run processes: the loop runs from process_start; a recreate restarts the count (PD15).
export function estimateAudioSamples(file) {
  let cursor = null;
  let total = 0;
  let scheduleEnd = null;
  for (const s of file.steps) {
    if (s.call === 'process_start') cursor = 0;
    else if (s.call === 'reset' && s.params?.route === 'recreate') {
      total += cursor ?? 0;
      cursor = 0;
    } else if (s.schedule !== undefined) {
      const compiled = compileSchedule(replaceRefs(s.schedule), {});
      const base = compiled.anchorSample ?? (cursor ?? 0) + compiled.startDelaySamples;
      const last = compiled.entries.length > 0 ? compiled.entries[compiled.entries.length - 1].offset : 0;
      scheduleEnd = base + last;
    } else if (s.waitSamples !== undefined) {
      const now = cursor ?? 0;
      if (typeof s.waitSamples === 'number') cursor = now + s.waitSamples;
      else {
        const from = s.waitSamples.ref === 'schedule.end' && scheduleEnd !== null ? scheduleEnd : UNKNOWN_REF_SAMPLES;
        cursor = Math.max(now, from + (s.waitSamples.plus ?? 0));
      }
    }
  }
  return total + (cursor ?? 0);
}

function prepare(jobs) {
  const files = new Map();
  for (const job of jobs.filter((j) => j.kind === 'steps')) {
    if (!files.has(job.file)) {
      const full = path.join(STEPS_DIR, job.file);
      const json = readJson(full);
      validateSteps(json, { allowPause: false }); // refuses a pause step and "mode":"window" (plan §3.4)
      files.set(job.file, { full, json });
    }
    job.stepsPath = files.get(job.file).full;
    job.steps = files.get(job.file).json;
    job.selected = selectVariant(job.steps, job.variant);
    job.estimateS = estimateAudioSamples(job.selected) / SR;
  }
  for (const job of jobs.filter((j) => j.kind === 'refusals')) job.estimateS = 0;
  return files;
}

// ---------------------------------------------------------------------------------------------------------------
// Environment facts (FR-006)
// ---------------------------------------------------------------------------------------------------------------
function moduleFacts(modulePath) {
  if (!fs.existsSync(modulePath)) return { path: modulePath, absent: true };
  const st = fs.statSync(modulePath);
  // A Windows VST3 bundle keeps its binary at Contents/x86_64-win/<name>.vst3.
  const binary = st.isDirectory() ? path.join(modulePath, 'Contents', 'x86_64-win', path.basename(modulePath)) : modulePath;
  const facts = fileFacts(binary);
  return { path: modulePath, binary: facts.path, size: facts.size ?? null, mtime: facts.mtime ?? null, sha256: facts.sha256 ?? null };
}

function staticEnvFacts(exe) {
  const run = (cmd, args) => {
    try {
      return execFileSync(cmd, args, { encoding: 'utf8', windowsHide: true, cwd: REPO_ROOT }).trim();
    } catch (err) {
      return `error: ${err.message.split('\n')[0]}`;
    }
  };
  const exeFacts = fs.existsSync(exe) ? fs.statSync(exe) : null;
  return {
    commitSha: run('git', ['rev-parse', 'HEAD']),
    windowsBuild: { osRelease: os.release(), ver: run('cmd.exe', ['/d', '/c', 'ver']) },
    tools: {
      node: process.version,
      spikeExe: { path: exe, size: exeFacts?.size ?? null, mtime: exeFacts?.mtime.toISOString() ?? null },
    },
  };
}

// ---------------------------------------------------------------------------------------------------------------
// Probe roots of a job: created in the job's own TEMP, removed by the spike at exit (PD10, FR-012, SC-017)
// ---------------------------------------------------------------------------------------------------------------
function watchProbeRoots(dir) {
  const names = new Set();
  let watcher = null;
  try {
    watcher = fs.watch(dir, (_event, filename) => {
      if (filename && String(filename).startsWith(PROBE_ROOT_PREFIX)) names.add(String(filename));
    });
  } catch {
    watcher = null; // the leftover listing below still finds a root that was not removed
  }
  return { names, close: () => watcher?.close() };
}

function probeRootReport(jobTemp, watched, loggedPaths, { spikeOwnsRemoval = true } = {}) {
  const names = new Set(watched);
  for (const e of fs.readdirSync(jobTemp)) if (e.startsWith(PROBE_ROOT_PREFIX)) names.add(e);
  for (const p of loggedPaths) if (path.basename(p).startsWith(PROBE_ROOT_PREFIX)) names.add(path.basename(p));
  return [...names].sort().map((name) => {
    const probeRoot = path.join(jobTemp, name);
    const removedBySpike = checkRemoved(probeRoot);
    let removedByLauncher = false;
    let error = null;
    if (!removedBySpike && fs.existsSync(path.join(probeRoot, MARKER))) {
      try {
        fs.rmSync(probeRoot, { recursive: true, force: true });
        removedByLauncher = checkRemoved(probeRoot);
      } catch (err) {
        error = err.message;
      }
    }
    return {
      probeRoot, appData: path.join(probeRoot, 'appdata'), removedBySpike, removedByLauncher,
      checkRemoved: checkRemoved(probeRoot), spikeOwnsRemoval, ...(error ? { error } : {}),
    };
  });
}

// ---------------------------------------------------------------------------------------------------------------
// Child processes
// ---------------------------------------------------------------------------------------------------------------
function runChild({ exe, args, cwd, env, timeoutMs, stdoutFile, stderrFile, stdin = 'ignore' }) {
  return new Promise((resolve) => {
    const t0 = process.hrtime.bigint();
    const child = spawn(exe, args, { cwd, env, stdio: [stdin, 'pipe', 'pipe'], windowsHide: true });
    if (stdin === 'pipe') {
      child.stdin.on('error', () => {}); // a spike that already exited closes the pipe first
      child.stdin.end();
    }
    const out = [];
    const err = [];
    child.stdout.on('data', (b) => out.push(b));
    child.stderr.on('data', (b) => err.push(b));
    let timedOut = false;
    const timer = setTimeout(() => {
      timedOut = true; // FR-015: the killed tree's WAV may be truncated (recorded as wavMayBeTruncated by the caller)
      killTree(child.pid);
    }, timeoutMs);
    const finish = (code, signal, spawnError = null) => {
      clearTimeout(timer);
      const stdout = Buffer.concat(out);
      const stderr = Buffer.concat(err);
      if (stdoutFile) fs.writeFileSync(stdoutFile, stdout);
      if (stderrFile) fs.writeFileSync(stderrFile, stderr);
      resolve({
        code, signal, timedOut, spawnError, stdout: stdout.toString('utf8'), stderr: stderr.toString('utf8'),
        stdoutBytes: stdout.length, wallNsProvisional: String(process.hrtime.bigint() - t0),
      });
    };
    child.once('error', (e) => finish(null, null, e.message));
    child.once('close', (code, signal) => finish(code, signal));
  });
}

// ---------------------------------------------------------------------------------------------------------------
// SC-005 refusal cases (FR-011, plan §6): seven spike starts against a stub layout in the job's temp directory
// ---------------------------------------------------------------------------------------------------------------
async function runRefusals(job, ctx) {
  const stubRoot = fs.realpathSync.native(fs.mkdtempSync(path.join(ctx.jobTemp, 'sc005-')));
  const local = path.join(stubRoot, 'localappdata');
  const common = path.join(stubRoot, 'commonprogramfiles');
  const common86 = path.join(stubRoot, 'commonprogramfiles-x86');
  const stubs = {
    local: path.join(local, 'Programs', 'Common', 'VST3', 'Stub.vst3'),
    common: path.join(common, 'VST3', 'Stub.vst3'),
    common86: path.join(common86, 'VST3', 'Stub.vst3'),
  };
  for (const f of Object.values(stubs)) {
    fs.mkdirSync(path.dirname(f), { recursive: true });
    fs.writeFileSync(f, 'stub: not a VST3 module (SC-005)\n');
  }
  fs.mkdirSync(path.join(stubRoot, 'elsewhere'));
  const junction = path.join(stubRoot, 'junction-to-vst3');
  fs.symlinkSync(path.join(common, 'VST3'), junction, 'junction');

  const cases = [
    { name: 'root-localappdata', module: stubs.local },
    { name: 'root-commonprogramfiles', module: stubs.common },
    { name: 'root-commonprogramfiles-x86', module: stubs.common86 },
    { name: 'upper-case', module: stubs.common.toUpperCase() },
    { name: 'forward-slashes', module: stubs.local.split('\\').join('/') },
    // Built as text so nothing collapses the `..` before the spike resolves it.
    { name: 'dot-dot', module: `${stubRoot}\\elsewhere\\..\\commonprogramfiles-x86\\VST3\\Stub.vst3` },
    { name: 'junction', module: path.join(junction, 'Stub.vst3') },
  ];
  // The three FR-011 roots point at the stub layout; the user's real folders are never named (SC-005).
  // CommonProgramW6432 too: Windows sets a 64-bit child's CommonProgramFiles from it at process start, so setting
  // CommonProgramFiles alone never reaches the spike (measured by T051: a child given CommonProgramFiles=X and
  // CommonProgramW6432=Y reads CommonProgramFiles=Y; the first run's spike logged the real root in vst3_roots).
  const baseEnv = withEnv(process.env, {
    LOCALAPPDATA: local, CommonProgramFiles: common, CommonProgramW6432: common, 'CommonProgramFiles(x86)': common86,
    TEMP: ctx.jobTemp, TMP: ctx.jobTemp,
  });

  const results = [];
  const commands = [];
  for (const c of cases) {
    const launch = makeLaunchEnv({ plugin: 'Stub', seed: false, baseEnv });
    const logPath = path.join(ctx.recordDir, `${c.name}.spike-log.jsonl`);
    const args = ['--module', c.module, '--mode', 'headless', '--transport', 'stdio', '--log', logPath];
    const command = [ctx.exe, ...args].map(quoteArg).join(' ');
    commands.push(command);
    const r = await runChild({ exe: ctx.exe, args, cwd: REPO_ROOT, env: launch.env, timeoutMs: 10_000, stdin: 'pipe' });
    const log = readJsonl(logPath);
    const stderrLines = r.stderr.split(/\r?\n/).filter((l) => l !== '');
    const removedBySpike = checkRemoved(launch.probeRoot);
    if (!removedBySpike && fs.existsSync(path.join(launch.probeRoot, MARKER))) fs.rmSync(launch.probeRoot, { recursive: true, force: true });
    const moduleCreateLines = log.filter((e) => e.event === 'module_create').length;
    const refusedLine = log.find((e) => e.event === 'refused') ?? null;
    const pass = r.code === REFUSAL_EXIT && stderrLines.length === 1 && REFUSAL_MESSAGE.test(stderrLines[0])
      && moduleCreateLines === 0 && !r.timedOut;
    results.push({
      case: c.name, command, modulePath: c.module, exitCode: r.code, timedOut: r.timedOut, stderr: stderrLines,
      stdoutBytes: r.stdoutBytes, refusedLogLine: refusedLine, moduleCreateLines, logPath: repoRel(logPath),
      probeRoot: launch.probeRoot, appData: launch.appData, removedBySpike, checkRemoved: checkRemoved(launch.probeRoot), pass,
    });
  }
  fs.rmSync(stubRoot, { recursive: true, force: true });
  const bars = results.map((r) => bar('SC-005', `${r.case}: exit ${REFUSAL_EXIT}, the FR-011 message, no Module::create line`, r.pass,
    `exit ${r.exitCode}${r.timedOut ? ' (timed out)' : ''}; ${r.moduleCreateLines} module_create line(s)`));
  return {
    command: commands.join('\n'),
    exitCode: results.every((r) => r.pass) ? 0 : 1,
    analysis: { stubLayout: { stubRoot, ...stubs, junction }, cases: results },
    bars,
    // The spike refuses before it owns the probe root (spike_app.cpp startUp steps 2-3 exit at once), so the launcher
    // removes each one; the report says so per case.
    probeRoots: results.map((r) => ({
      probeRoot: r.probeRoot, appData: r.appData, removedBySpike: r.removedBySpike, removedByLauncher: !r.removedBySpike && r.checkRemoved,
      checkRemoved: r.checkRemoved, spikeOwnsRemoval: false,
    })),
    env: { module: { path: 'stub layout (no plugin loaded: SC-005 refusal cases)', stubs }, classId: null, pluginVersion: null },
    headline: `${results.filter((r) => r.pass).length}/${results.length} cases refused`,
  };
}

// ---------------------------------------------------------------------------------------------------------------
// Step-file and IPC jobs
// ---------------------------------------------------------------------------------------------------------------
async function runProcessJob(job, ctx) {
  let args;
  if (job.kind === 'steps') {
    args = [repoRel(DRIVER), '--steps', repoRel(job.stepsPath), '--record', job.entry,
      ...(job.variant ? ['--variant', job.variant] : []), '--out', ctx.mediaDir, '--exe', ctx.exe];
  } else {
    fs.mkdirSync(path.join(ctx.recordDir, 'ipc-probe'), { recursive: true });
    args = [repoRel(IPC_PROBE), '--mode', job.mode, '--record', path.join(ctx.recordDir, 'ipc-probe')];
  }
  const command = ['node', ...args].map(quoteArg).join(' ');
  const env = withEnv(process.env, { TEMP: ctx.jobTemp, TMP: ctx.jobTemp, KRATE_DEMO_SPIKE_EXE: ctx.exe });
  const r = await runChild({
    exe: process.execPath, args, cwd: REPO_ROOT, env, timeoutMs: (job.estimateS * 2 + 120) * 1000,
    stdoutFile: path.join(ctx.mediaDir, 'child-stdout.txt'), stderrFile: path.join(ctx.mediaDir, 'child-stderr.txt'),
  });
  const out = {
    command, exitCode: r.code, timedOut: r.timedOut, spawnError: r.spawnError, wallNsProvisional: r.wallNsProvisional,
    childOutputTail: `${r.stdout}${r.stderr}`.split(/\r?\n/).filter((l) => l !== '').slice(-20),
  };
  if (job.kind === 'ipc') return { ...out, ...analyzeIpc(job, ctx, r) };
  return { ...out, ...analyzeStepJob(job, ctx, r) };
}

// Modes whose spikes are killed by design (a hang, a crash, a refused "probe": 2 ready): their probe roots are removed
// by ipc-probe.mjs, not by the spike.
const IPC_KILLS_BY_DESIGN = ['containment', 'version'];

function filesNamed(dir, name) {
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir, { withFileTypes: true }).flatMap((e) => {
    const full = path.join(dir, e.name);
    if (e.isDirectory()) return filesNamed(full, name);
    return e.name === name ? [full] : [];
  });
}

// FR-006: the class info a session's own `load` reply carried (the sessions' driver logs under the record).
function loadReplyClassInfo(dir) {
  for (const log of filesNamed(dir, 'driver-log.jsonl')) {
    const hit = readJsonl(log).find((e) => e.event === 'result' && e.method === 'load' && e.result?.classInfo?.cid);
    if (hit) return hit.result.classInfo;
  }
  return null;
}

// FR-006 for a job whose sessions never call load: the audio class of the bundle's Contents/Resources/moduleinfo.json
// (JSON5: trailing commas are dropped before JSON.parse), matched by the step file's class ID when it names one.
function moduleInfoClass(modulePath, uid) {
  const file = path.join(modulePath, 'Contents', 'Resources', 'moduleinfo.json');
  if (!fs.existsSync(file)) return null;
  const info = JSON.parse(fs.readFileSync(file, 'utf8').replace(/,(\s*[}\]])/g, '$1'));
  const cls = (info.Classes ?? []).find((k) => k.Category === 'Audio Module Class' && (!uid || k.CID?.toUpperCase() === uid.toUpperCase()));
  return cls ? { cid: cls.CID, version: cls.Version, source: `moduleinfo.json (${file}); no session of this job calls load` } : null;
}

/**
 * The probe roots a killed or crashed spike left in ipc-probe.mjs's private TEMP (record.leftoverProbeRoots, names),
 * each with its full path and redirected APPDATA under record.privateTemp (SC-017). The launcher removed them with the
 * private TEMP. A record without privateTemp keeps the bare name and no APPDATA.
 */
export function leftoverProbeRootRows(record, spikeOwnsRemoval) {
  return (record?.leftoverProbeRoots ?? []).map((name) => {
    const probeRoot = record.privateTemp ? path.join(record.privateTemp, name) : name;
    return {
      probeRoot, appData: record.privateTemp ? path.join(probeRoot, 'appdata') : null, removedBySpike: false,
      removedByLauncher: record.privateTempRemoved === true, checkRemoved: record.privateTempRemoved === true, spikeOwnsRemoval,
    };
  });
}

function analyzeIpc(job, ctx, r) {
  const dir = path.join(ctx.recordDir, 'ipc-probe');
  const recordFile = path.join(dir, `ipc-${job.mode}.json`); // ipc-probe.mjs writes <record>/ipc-<mode>.json
  const record = fs.existsSync(recordFile) ? readJson(recordFile) : null;
  const find = (v, depth) => {
    if (depth > 6 || v === null || typeof v !== 'object') return null;
    if (v.classInfo?.version !== undefined) return v.classInfo;
    for (const x of Object.values(v)) {
      const hit = find(x, depth + 1);
      if (hit) return hit;
    }
    return null;
  };
  const classInfo = (record ? find(record, 0) : null) ?? loadReplyClassInfo(dir);
  const fallback = classInfo ? null : moduleInfoClass(ctx.defaultModule, ctx.defaultUid);
  // The spikes' probe roots live in ipc-probe.mjs's private TEMP; each spike logs the root it deleted (PD10). A log
  // over 1 MB was moved to the scratch root by ipc-probe.mjs (record.movedLogs) and is read there.
  const movedSpikeLogs = (record?.movedLogs ?? []).map((m) => m.path).filter((p) => path.basename(p) === 'spike-log.jsonl');
  const probeRoots = [...filesNamed(dir, 'spike-log.jsonl'), ...movedSpikeLogs].flatMap((log) => readJsonl(log)
    .filter((e) => e.event === 'probe_root_deleted')
    .map((e) => ({
      probeRoot: e.path, appData: path.join(e.path, 'appdata'), removedBySpike: e.exists === false && checkRemoved(e.path),
      removedByLauncher: false, checkRemoved: checkRemoved(e.path), spikeOwnsRemoval: true,
    })));
  probeRoots.push(...leftoverProbeRootRows(record, !IPC_KILLS_BY_DESIGN.includes(job.mode)));
  // ipc-probe.mjs judges its own bars (plan §3.5) and exits non-zero when one fails; its records are in ipc-probe/.
  return {
    analysis: {
      mode: job.mode, probeRecord: fileFacts(recordFile), probePass: record?.pass ?? null, probeFailures: record?.failures ?? null,
      privateTempRemoved: record?.privateTempRemoved ?? null, leftoverProbeRoots: record?.leftoverProbeRoots ?? null,
      movedLogs: record?.movedLogs ?? null,
    },
    bars: [bar(job.sc, `ipc-probe --mode ${job.mode}: exit 0 (its functional bars, plan §3.5)`, r.code === 0 && !r.timedOut && record?.pass === true,
      `exit ${r.code}, record pass ${record?.pass ?? 'absent'}`)],
    env: {
      module: moduleFacts(ctx.defaultModule),
      classId: classInfo?.cid ?? fallback?.cid ?? null,
      pluginVersion: classInfo?.version ?? fallback?.version ?? null,
      // FR-006: where the two came from: this job's own load replies, or (no session of the job calls load) the
      // bundle's moduleinfo.json, the file the factory's class info is generated from.
      classInfoSource: classInfo ? 'load reply (IPluginFactory class info)' : fallback ? fallback.source : null,
    },
    probeRoots,
    headline: `ipc-probe ${job.mode} exit ${r.code}`,
  };
}

function analyzeStepJob(job, ctx, r) {
  const runFile = path.join(ctx.mediaDir, 'run.json');
  const run = fs.existsSync(runFile) ? readJson(runFile) : null;
  const driverLog = readJsonl(path.join(ctx.mediaDir, 'driver-log.jsonl'));
  const spike = readJsonl(path.join(ctx.mediaDir, 'spike-log.jsonl'));
  const calls = callsFromDriverLog(driverLog);
  const uploads = uploadsOf(calls);
  const load = calls.find((c) => c.method === 'load')?.result ?? null;
  const ok = r.code === 0 && !r.timedOut && run?.ok === true;

  const applied = spike.filter((e) => e.event === 'applied');
  const common = {
    driverRun: {
      ok: run?.ok ?? false, exitCode: run?.exitCode ?? null, error: run?.error ?? null,
      strayStdoutBytes: run?.strayStdoutBytes ?? null, probeRootRemoved: run?.probeRootRemoved ?? null,
      // FR-015: a spike killed by the driver (run.kills) or with the job (killed on the job timeout) may have left a
      // truncated WAV; such a WAV is never a result (wavOf throws on it).
      kills: run?.kills ?? [], wavMayBeTruncated: run?.wavMayBeTruncated === true || r.timedOut === true,
    },
    callCount: calls.length,
    renders: uploads.map((u) => ({ label: u.label, wavPath: u.wavPath, baseSample: u.baseSample, entries: u.entries.length })),
    applied: {
      lines: applied.length,
      scheduledNotApplied: applied.filter((a) => a.scheduledSample !== a.appliedSample).length,
      recordsDropped: spike.filter((e) => e.event === 'records_dropped').map((e) => e.total),
    },
    stopSteps: spike.filter((e) => e.event === 'stop_step'),
    // FR-043: every place the spike moved component state to the controller itself (plugin_session.cpp).
    stateTransfers: spike.filter((e) => e.event === 'state_transfer'),
    runFailedLines: spike.filter((e) => e.event === 'run_failed'),
  };
  const bars = [bar(job.sc, 'driver run completed (exit 0, run.json ok)', ok, `exit ${r.code}${r.timedOut ? ', killed on the job timeout' : ''}${run?.error ? `, ${run.error.message}` : ''}`)];
  let analysis = {};
  let headline = ok ? 'run ok' : 'run FAILED';
  try {
    const specific = analyzeByJob(job, { calls, uploads, spike, load, ctx });
    analysis = specific.analysis;
    bars.push(...specific.bars);
    if (specific.headline) headline = `${headline}; ${specific.headline}`;
  } catch (err) {
    bars.push(bar(job.sc, 'analysis', false, `analysis error: ${err.message}`));
  }

  const wavPaths = [...new Set(uploads.map((u) => u.wavPath).concat(calls.filter((c) => c.method === 'process_start').map((c) => c.params?.wavPath)).filter(Boolean))];
  const media = [
    ...fs.readdirSync(ctx.mediaDir).map((f) => fileFacts(path.join(ctx.mediaDir, f))),
    ...wavPaths.map((p) => fileFacts(p)),
  ];
  const resolvedModule = path.resolve(REPO_ROOT, job.steps.module);
  return {
    analysis: { ...common, ...analysis },
    bars,
    media,
    env: {
      module: moduleFacts(resolvedModule),
      classId: load?.classInfo?.cid ?? job.steps.uid ?? null,
      pluginVersion: load?.classInfo?.version ?? null,
    },
    loggedProbeRoots: spike.filter((e) => e.event === 'probe_root_deleted').map((e) => e.path),
    headline,
  };
}

function analyzeByJob(job, data) {
  if (job.name === 'p1-01-load') return analyzeLoad(job, data);
  if (job.name === 'p1-02-pacing') return analyzePacing(job, data);
  if (job.name === 'p1-03-param-path') return analyzeParamPath(job, data);
  if (job.name.startsWith('p1-07-midi-')) return analyzeMidi(job, data);
  if (job.name === 'p1-10-presets') return analyzePresets(job, data);
  if (job.name.startsWith('p1-11-reset-')) return analyzeReset(job, data);
  if (job.name === 'p1-12-q15') return analyzeQ15(job, data);
  if (job.name === 'p1-32-schedule') return analyzeSchedule(job, data);
  if (job.name === 'p1-06-ramp') return analyzeRamp(job, data);
  return { analysis: {}, bars: [] }; // the render jobs are judged in pairs (crossRenderPair)
}

// P1-01 (FR-010, FR-020, SC-010): loaded from the build tree, with load time.
function analyzeLoad(job, { calls, load, spike }) {
  const created = spike.filter((e) => e.event === 'module_create');
  const expected = path.resolve(REPO_ROOT, job.steps.module);
  const loadedFrom = created.map((e) => e.path);
  const fromBuildTree = loadedFrom.length > 0 && loadedFrom.every((p) => path.resolve(p).toLowerCase() === expected.toLowerCase());
  return {
    analysis: {
      loadNsProvisional: load?.loadNs ?? null, classInfo: load?.classInfo ?? null, controllerCid: load?.controllerCid ?? null,
      paramCount: load?.paramCount ?? null, setupCalls: load?.setupCalls ?? null, moduleCreate: created,
      paramInfo: calls.filter((c) => c.method === 'param_info').map((c) => c.result ?? c.error),
      tail: calls.find((c) => c.method === 'get_tail_samples')?.result ?? null,
      setupCallLines: spike.filter((e) => e.event === 'setup_call' || e.event === 'state_transfer'),
    },
    bars: [
      bar('SC-010', 'loaded from the build tree by explicit path', fromBuildTree, loadedFrom.join(', ') || 'no module_create line'),
      bar('SC-010', 'load time recorded', load?.loadNs !== undefined && load?.loadNs !== null, `loadNs ${load?.loadNs} (provisional, not cited)`),
    ],
    headline: `loadNs ${load?.loadNs ?? 'none'} (provisional)`,
  };
}

// P1-02 (FR-022, FR-023, FR-024, SC-010): blocks, frames = blocks x 256, the per-block log, the context dumps.
function checkContext(c, block) {
  if (!c) return { pass: false, why: 'no context line' };
  const flags = c.stateFlags ?? [];
  const missing = CONTEXT_FLAGS.filter((f) => !flags.includes(f));
  const why = [];
  if (c.sampleRate !== SR) why.push(`sampleRate ${c.sampleRate}`);
  if (c.tempo !== 120) why.push(`tempo ${c.tempo}`);
  if (c.timeSigNumerator !== 4 || c.timeSigDenominator !== 4) why.push(`time signature ${c.timeSigNumerator}/${c.timeSigDenominator}`);
  if (missing.length > 0) why.push(`flags missing ${missing.join(' ')}`);
  if (c.projectTimeSamples !== block * BLOCK) why.push(`projectTimeSamples ${c.projectTimeSamples} != ${block} x ${BLOCK}`);
  return { pass: why.length === 0, why: why.join('; ') || 'ok' };
}

function analyzePacing(job, { calls, spike, ctx }) {
  const wavPath = calls.find((c) => c.method === 'process_start')?.params?.wavPath;
  const closed = spike.find((e) => e.event === 'stop_step' && e.name === 'wav_closed' && e.blocks !== undefined);
  const blocks = closed?.blocks ?? null;
  const wav = wavOf(wavPath, ctx.startedMs);
  const blockLines = spike.filter((e) => e.event === 'block');
  const numbers = blockLines.map((e) => e.block).sort((a, b) => a - b);
  const contiguous = numbers.every((n, i) => n === i);
  const first = spike.find((e) => e.event === 'context' && e.which === 'first');
  const last = spike.find((e) => e.event === 'context' && e.which === 'last');
  const firstCheck = checkContext(first, 0);
  const lastCheck = checkContext(last, last?.block ?? -1);
  const lateness = blockLines.map((e) => BigInt(e.latenessNs)).sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
  const dropped = spike.filter((e) => e.event === 'records_dropped');
  return {
    analysis: {
      blocks, wavFrames: wav.frames, wavHeader: { sampleRate: wav.sampleRate, channels: wav.channels, formatTag: wav.formatTag, bits: wav.bits },
      blockLogLines: blockLines.length, blockLogContiguous: contiguous, recordsDropped: dropped.map((e) => e.total),
      contextFirst: first ?? null, contextLast: last ?? null,
      stats: calls.find((c) => c.method === 'process_stats')?.result ?? null,
      lateness: {
        provisional: true, note: 'provisional, not cited: only lane L5 supplies P1-02 figures (FR-022)',
        medianNs: lateness.length ? String(lateness[Math.floor(lateness.length / 2)]) : null,
        maxNs: lateness.length ? String(lateness[lateness.length - 1]) : null,
      },
    },
    bars: [
      bar('SC-010', 'WAV 48 kHz, two channels, 32-bit float', wav.sampleRate === SR && wav.channels === 2 && wav.formatTag === 3 && wav.bits === 32,
        `${wav.sampleRate} Hz, ${wav.channels} ch, tag ${wav.formatTag}, ${wav.bits} bit`),
      bar('SC-010', 'WAV frames = blocks x 256 exactly', blocks !== null && wav.frames === blocks * BLOCK, `${wav.frames} frames, ${blocks} blocks`),
      bar('SC-010', `every block of a ${PACING_SECONDS} s run processed`, blocks !== null && blocks * BLOCK >= PACING_SECONDS * SR, `${blocks} blocks`),
      bar('SC-010', 'per-block log present for every block', blocks !== null && blockLines.length === blocks && contiguous && dropped.length === 0,
        `${blockLines.length} block lines, contiguous ${contiguous}, ${dropped.length} records_dropped line(s)`),
      bar('SC-010', 'ProcessContext of block 0', firstCheck.pass, firstCheck.why),
      bar('SC-010', 'ProcessContext of the last block', lastCheck.pass, lastCheck.why),
    ],
    headline: `${blocks} blocks, ${wav.frames} frames (lateness provisional)`,
  };
}

// P1-03 (FR-030 to FR-033, FR-031 check 6, SC-010): readback within 1e-6, stepped values exact, thread_check.
function analyzeParamPath(job, { calls, spike }) {
  const info = {};
  const lastSet = {};
  const sets = [];
  const gets = [];
  const readbacks = [];
  const threadChecks = [];
  const strings = [];
  for (const c of calls) {
    const id = c.params?.id;
    if (c.method === 'param_info' && c.result) info[id] = c.result;
    else if (c.method === 'set_parameter') {
      sets.push({ params: c.params, result: c.result ?? null, error: c.error ?? null });
      if (c.result) lastSet[id] = c.params.value;
    } else if (c.method === 'get_parameter') {
      gets.push({ id, value: c.result?.value ?? null, expected: lastSet[id] ?? null });
    } else if (c.method === 'param_string') {
      strings.push({ id, value: c.params?.value, text: c.result?.text ?? null });
    } else if (c.method === 'readback') {
      for (const rid of c.params?.ids ?? []) {
        const value = c.result?.values?.[String(rid)];
        const steps = info[rid]?.stepCount ?? 0;
        readbacks.push({
          id: rid, value: value ?? null, expected: lastSet[rid] ?? null,
          withinTol: lastSet[rid] === undefined ? null : within(value, lastSet[rid], READBACK_TOL),
          stepCount: steps, steppedExact: steps > 0 ? typeof value === 'number' && Number.isInteger(value * steps) : null,
          stateSha256: c.result?.stateSha256 ?? null,
        });
      }
    } else if (c.method === 'thread_check') {
      const before = c.result?.before?.[String(id)];
      const after = c.result?.after?.[String(id)];
      threadChecks.push({
        id, value: c.params?.value, before: before ?? null, expectedBefore: lastSet[id] ?? null, after: after ?? null,
        beforeOk: within(before, lastSet[id], READBACK_TOL), afterOk: within(after, c.params?.value, READBACK_TOL),
        carryingBlock: c.result?.carryingBlock ?? null, appliedBlock: c.result?.appliedBlock ?? null,
        heldNsProvisional: c.result?.heldNs ?? null, thread: c.result?.thread ?? null, handlerCalls: c.result?.handlerCalls ?? [],
        error: c.error ?? null,
      });
      if (c.result) lastSet[id] = c.params.value;
    }
  }
  const controllerCalls = sets.flatMap((s) => (s.result?.calls ?? []).filter((k) => /^IEditController::/.test(k.call ?? '')));
  const offUi = controllerCalls.filter((k) => k.thread !== 'ui');
  const setIds = [...new Set(sets.map((s) => s.params?.id))];
  const checked = readbacks.filter((r) => r.withinTol !== null);
  const bars = [
    ...setIds.map((id) => {
      const mine = checked.filter((r) => r.id === id);
      return bar('SC-010', `readback within 1e-6 for parameter ${id}`, mine.length > 0 && mine.every((r) => r.withinTol),
        mine.map((r) => `${r.value} vs ${r.expected}`).join('; ') || 'no readback');
    }),
    ...readbacks.filter((r) => r.steppedExact !== null).map((r) => bar('SC-010', `stepped parameter ${r.id} reads back an exact step`, r.steppedExact, `${r.value} (stepCount ${r.stepCount})`)),
    ...threadChecks.map((t) => bar('FR-031 check 6', `thread_check ${t.id}: before = old value, after = new value within 1e-6, carrying block logged`,
      t.beforeOk && t.afterOk && t.carryingBlock !== null, `before ${t.before} (old ${t.expectedBefore}), after ${t.after} (new ${t.value}), carryingBlock ${t.carryingBlock}`)),
    bar('FR-031 check 6', 'every controller call on the UI thread', controllerCalls.length > 0 && offUi.length === 0,
      `${controllerCalls.length} controller call(s), ${offUi.length} off the ui thread`),
  ];
  return {
    analysis: {
      paramInfo: info, sets, gets, readbacks, displayStrings: strings, threadChecks,
      handlerLines: spike.filter((e) => e.event === 'handler' || e.event === 'perform_edit_forwarded' || e.event === 'perform_edit_dropped'),
      outputParameterChanges: spike.filter((e) => e.event === 'reported'),
    },
    bars,
    headline: `${checked.filter((r) => r.withinTol).length}/${checked.length} readbacks within 1e-6`,
  };
}

// FR-036: the getTailSamples() readings of one run. afterSetup is the reading taken after load (setupProcessing,
// plugin_session.cpp) and before any parameter set; afterParams is the first reading after the last set_parameter.
export function tailReadings(calls) {
  const tails = calls.map((c, i) => ({ i, c })).filter(({ c }) => c.method === 'get_tail_samples');
  const value = (t) => (typeof t?.c.result?.tailSamples === 'number' ? t.c.result.tailSamples : null);
  const firstSet = calls.findIndex((c) => c.method === 'set_parameter');
  const lastSet = calls.findLastIndex((c) => c.method === 'set_parameter');
  const afterSetup = tails.find(({ i }) => firstSet < 0 || i < firstSet);
  const afterParams = tails.find(({ i }) => i > lastSet);
  return { afterSetup: value(afterSetup), afterParams: firstSet < 0 ? null : value(afterParams) };
}

// P1-07 / P1-08 per run (FR-036, SC-010): onset per note against its scheduled sample, rise, release, spacing.
// The release is the RMS of the 100 ms that start tailSamples after the note off (FR-036).
export function analyzeNotesOf(upload, wav, tailSamples) {
  const base = upload.baseSample;
  const ons = upload.entries.filter((e) => e.op === 'note_on');
  const live = wav.ch.map((x) => x.some((v) => v !== 0));
  const notes = ons.map((on) => {
    const scheduled = base + on.offset;
    const off = upload.entries.find((e) => e.op === 'note_off' && e.pitch === on.pitch && e.channel === on.channel && e.offset > on.offset);
    const releaseSample = off ? base + off.offset + tailSamples : null;
    const channels = wav.ch.map((x, c) => {
      if (!live[c]) return { channel: c, silent: true };
      const safe = (fn) => {
        try {
          return fn();
        } catch {
          return null;
        }
      };
      const onset = findOnset(x, scheduled, SR);
      const pre = scheduled >= WINDOW_100MS ? safe(() => rmsDb(x, scheduled - WINDOW_100MS, WINDOW_100MS)) : null;
      const post = safe(() => rmsDb(x, scheduled, WINDOW_100MS));
      const riseDb = post === null ? null : post - Math.max(pre ?? FLOOR_DB, FLOOR_DB);
      const releaseDb = releaseSample === null ? null : safe(() => rmsDb(x, releaseSample, WINDOW_100MS));
      return { channel: c, onset, onsetLag: onset === null ? null : onset - scheduled, preDb: pre, postDb: post, riseDb, releaseDb };
    });
    const heard = channels.filter((c) => !c.silent);
    const onsets = heard.map((c) => c.onset).filter((o) => o !== null);
    const onsetOk = heard.length > 0 && heard.every((c) => c.onset !== null && c.onsetLag <= ONSET_BAR_SAMPLES);
    const riseOk = heard.length > 0 && heard.every((c) => c.riseDb !== null && c.riseDb >= RISE_BAR_DB);
    return {
      pitch: on.pitch, scheduledSample: scheduled, offset: on.offset, noteOffSample: off ? base + off.offset : null, releaseSample,
      onset: onsets.length > 0 ? Math.min(...onsets) : null, relativeOnset: onsets.length > 0 ? Math.min(...onsets) - base : null,
      channels, onsetOk, riseOk,
    };
  });
  const spacing = [];
  for (let i = 0; i + 1 < notes.length; i++) {
    const gap = notes[i + 1].offset - (notes[i].noteOffSample - base);
    spacing.push({ between: [notes[i].pitch, notes[i + 1].pitch], gapSamples: gap, required: tailSamples + SPACING_EXTRA, ok: gap >= tailSamples + SPACING_EXTRA });
  }
  return { baseSample: base, notes, spacing };
}

function analyzeMidi(job, { calls, uploads, spike, ctx }) {
  const tails = tailReadings(calls);
  const tail = tails.afterParams; // the schedule's gap ref (p1-07-midi.json "tail") and the release window
  const upload = uploads[0];
  if (!upload || upload.baseSample === null) throw new Error('no schedule upload with a baseSample');
  const wav = wavOf(upload.wavPath, ctx.startedMs);
  const notesResult = analyzeNotesOf(upload, wav, tail ?? 0);
  const bars = [
    bar('SC-010', 'tail read from get_tail_samples after setupProcessing', tails.afterSetup !== null, `tailSamples ${tails.afterSetup}`),
    bar('SC-010', 'tail read again from get_tail_samples after the parameter sets', tail !== null, `tailSamples ${tail}`),
    ...notesResult.notes.map((n) => bar('SC-010', `note ${n.pitch}: onset within ${ONSET_BAR_SAMPLES} samples of its scheduled sample`, n.onsetOk,
      n.channels.map((c) => (c.silent ? `ch${c.channel} silent` : `ch${c.channel} lag ${c.onsetLag}`)).join(', '))),
    ...notesResult.notes.map((n) => bar('SC-010', `note ${n.pitch}: rise >= ${RISE_BAR_DB} dB over max(100 ms before, ${FLOOR_DB} dBFS)`, n.riseOk,
      n.channels.map((c) => (c.silent ? `ch${c.channel} silent` : `ch${c.channel} ${c.riseDb?.toFixed(2)} dB`)).join(', '))),
    ...notesResult.spacing.map((s) => bar('SC-010', `notes ${s.between.join(' -> ')} spaced by >= tail + 500 ms`, s.ok, `${s.gapSamples} >= ${s.required}`)),
    bar('SC-010', 'three notes analysed', notesResult.notes.length === 3, `${notesResult.notes.length} note(s)`),
  ];
  return {
    analysis: {
      tailSamplesAfterSetup: tails.afterSetup, tailSamples: tail, ...notesResult, wavPath: upload.wavPath, wavFrames: wav.frames,
      quotedStopSteps: spike.filter((e) => e.event === 'stop_step'),
    },
    bars,
    headline: `onsets ${notesResult.notes.map((n) => n.relativeOnset).join('/')} (schedule-relative)`,
  };
}

// P1-10 (FR-041, FR-043, SC-014): load_preset return values against the step file's expectation; the calls loadPreset
// made on the component and the controller (the spike's observing proxies, plugin_session.cpp); the fresh-controller
// readback after each load against the live controller's getParamNormalized for the same IDs.
const PRESET_STATE_CALLS = [/^IComponent::setState tresult=0 /, /^IEditController::setComponentState tresult=0 /];
function analyzePresets(job, { calls }) {
  const presets = [];
  for (const c of calls) {
    if (c.method === 'load_preset') {
      presets.push({
        path: c.params?.path, ok: c.result?.ok ?? null, calls: c.result?.calls ?? null, thread: c.result?.thread ?? null,
        handlerCalls: c.result?.handlerCalls ?? null, error: c.error ?? null, readback: null, live: {},
      });
    } else if (c.method === 'readback' && presets.length > 0) {
      presets.at(-1).readback = c.result ?? c.error;
    } else if (c.method === 'get_parameter' && presets.length > 0 && c.result) {
      presets.at(-1).live[String(c.result.id)] = c.result.value;
    }
  }
  for (const p of presets) {
    const fresh = p.readback?.values ?? null;
    const ids = Object.keys(p.live);
    p.liveMatchesFresh = fresh !== null && ids.length > 0 && ids.every((id) => within(p.live[id], fresh[id], READBACK_TOL));
    p.stateCalls = (p.calls ?? []).filter((k) => /^(IComponent|IEditController)::/.test(k));
  }
  const readbacks = presets.map((p) => p.readback);
  const expect = job.steps.judge?.expectPresetOk ?? [];
  const got = presets.map((p) => p.ok);
  const same = (a, b) => JSON.stringify(a?.values ?? null) === JSON.stringify(b?.values ?? null);
  const accepted = presets.filter((p) => p.ok === true);
  const refused = presets.filter((p) => p.ok === false);
  return {
    analysis: {
      presets, readbacks, expectPresetOk: expect,
      readbackUnchangedByRefusedPreset: readbacks.length >= 3 ? same(readbacks[1], readbacks[2]) : null,
    },
    bars: [
      bar('SC-014', 'loadPreset results match the expectation', expect.length > 0 && JSON.stringify(got) === JSON.stringify(expect),
        `got ${JSON.stringify(got)}, expected ${JSON.stringify(expect)}`),
      ...accepted.map((p) => bar('FR-041', `${p.path}: loadPreset called component setState and controller setComponentState, each kResultOk`,
        PRESET_STATE_CALLS.every((re) => p.stateCalls.some((k) => re.test(k))), p.stateCalls.join('; ') || 'no state call observed')),
      ...refused.map((p) => bar('FR-041', `${p.path}: a refused preset reached neither setState nor setComponentState`,
        p.calls !== null && p.stateCalls.length === 0, p.stateCalls.join('; ') || 'none')),
      ...presets.map((p) => bar('SC-014', `${p.path}: live controller values equal the fresh-controller readback within ${READBACK_TOL}`,
        p.liveMatchesFresh, `live ${JSON.stringify(p.live)}, fresh ${JSON.stringify(p.readback?.values ?? null)}`)),
    ],
    headline: `loadPreset ${JSON.stringify(got)}`,
  };
}

// P1-11 per run (FR-042, FR-043): reset routes with time and state hash; the nulls are crossResetNulls.
function analyzeReset(job, { calls, uploads }) {
  const initial = calls.find((c) => c.method === 'get_state')?.result ?? null;
  const resets = calls.filter((c) => c.method === 'reset').map((c) => ({
    route: c.params?.route, nsProvisional: c.result?.ns ?? null, stateSha256: c.result?.stateSha256 ?? null,
    stateBytes: c.result?.stateBytes ?? null, wavPath: c.result?.wavPath ?? null, calls: c.result?.calls ?? null,
    handlerCalls: c.result?.handlerCalls ?? null, error: c.error ?? null,
    stateEqualsInitial: initial && c.result?.stateSha256 ? c.result.stateSha256 === initial.sha256 : null,
  }));
  return {
    analysis: { initialState: initial ? { sha256: initial.sha256, size: initial.size } : null, resets, uploads: uploads.map(({ entries, ...u }) => u) },
    bars: [bar('SC-014', 'every schedule upload has a baseSample', uploads.length > 0 && uploads.every((u) => u.baseSample !== null),
      uploads.map((u) => `${u.label} @ ${u.baseSample}`).join(', '))],
    headline: resets.length ? resets.map((r) => `${r.route}${r.error ? ' FAILED' : ''}`).join(', ') : `${uploads.length} render(s)`,
  };
}

// P1-12 (ruling Q15, FR-040, SC-014): MorphEditTarget to "B" and back, readbacks and handler calls recorded.
function analyzeQ15(job, { calls }) {
  const steps = [];
  for (const c of calls) {
    if (c.method === 'set_parameter') steps.push({ set: c.params, result: c.result ?? null, error: c.error ?? null, get: null, readback: null });
    else if (c.method === 'get_parameter' && steps.length) steps[steps.length - 1].get = c.result ?? c.error;
    else if (c.method === 'readback' && steps.length) steps[steps.length - 1].readback = c.result ?? c.error;
  }
  const complete = steps.filter((s) => s.result && s.get && s.readback);
  return {
    analysis: { steps },
    bars: [bar('SC-014', 'set, get and fresh readback recorded for "B" and back', steps.length === 2 && complete.length === 2, `${complete.length}/${steps.length} complete`)],
    headline: steps.map((s) => `${s.set?.value} -> get ${s.get?.value}`).join('; '),
  };
}

// SC-032 (FR-007): one upload; every applied line on its scheduled sample; no live call between first and last entry.
function analyzeSchedule(job, { calls, uploads, spike }) {
  const upload = uploads[0];
  const uploadIndex = calls.findIndex((c) => c.method === 'upload_schedule');
  const applied = spike.filter((e) => e.event === 'applied' && upload && e.baseSample === upload.baseSample);
  const mismatched = applied.filter((a) => a.scheduledSample !== a.appliedSample);
  const firstApplied = applied.length ? Math.min(...applied.map((a) => a.appliedSample)) : null;
  const lastApplied = applied.length ? Math.max(...applied.map((a) => a.appliedSample)) : null;
  const liveBetween = spike.filter((e) => e.event === 'live_applied' && firstApplied !== null && e.appliedSample >= firstApplied && e.appliedSample <= lastApplied);
  const stopIndex = calls.findIndex((c) => c.method === 'stop');
  const liveCalls = calls.slice(uploadIndex + 1, stopIndex < 0 ? calls.length : stopIndex).filter((c) => c.method === 'set_parameter' || c.method === 'note');
  const expected = upload ? upload.entries.length : 0;
  return {
    analysis: {
      uploadCalls: uploads.length, baseSample: upload?.baseSample ?? null, entries: expected, appliedLines: applied,
      mismatched, liveAppliedBetween: liveBetween, liveCallsAfterUpload: liveCalls.map((c) => c.method),
    },
    bars: [
      bar('SC-032', 'the schedule arrived as one upload_schedule call', uploads.length === 1, `${uploads.length} upload(s)`),
      bar('SC-032', 'an applied line for every entry, scheduledSample === appliedSample', expected > 0 && applied.length === expected && mismatched.length === 0,
        `${applied.length}/${expected} applied, ${mismatched.length} mismatched`),
      bar('SC-032', 'no live set_parameter or note between the first and the last entry', liveBetween.length === 0 && liveCalls.length === 0,
        `${liveBetween.length} live_applied line(s), ${liveCalls.length} live call(s)`),
    ],
    headline: `${applied.length}/${expected} entries applied on their sample`,
  };
}

// P1-06 headless (FR-033, R9): a ramp as several value-queue points within one block, and as one point per block.
// The applied lines (written only when addParamPoint put the point into the block's queue, process_loop.cpp) give
// each point's block and sample; the controller half's last value is read back with get_parameter.
function analyzeRamp(job, { calls, uploads, spike }) {
  const upload = uploads[0];
  const entries = upload?.entries ?? [];
  const applied = spike.filter((e) => e.event === 'applied' && upload && e.baseSample === upload.baseSample);
  const ramp = (spec) => {
    const idx = entries.map((e, i) => ({ e, i })).filter(({ e }) => e.op === 'param' && e.id === spec.id).map(({ i }) => i);
    const lines = applied.filter((a) => idx.includes(a.entryIndex)).map((a) => ({
      entryIndex: a.entryIndex, value: entries[a.entryIndex].value, scheduledSample: a.scheduledSample,
      appliedSample: a.appliedSample, block: a.block, offsetInBlock: a.appliedSample - a.block * BLOCK,
    }));
    const live = calls.find((c) => c.method === 'get_parameter' && c.params?.id === spec.id)?.result?.value ?? null;
    return {
      id: spec.id, points: idx.length, appliedLines: lines, blocks: [...new Set(lines.map((l) => l.block))],
      onTheirSample: lines.every((l) => l.scheduledSample === l.appliedSample),
      controllerAfter: live, lastValue: idx.length ? entries[idx.at(-1)].value : null,
    };
  };
  const inBlock = ramp(job.steps.judge.withinBlock);
  const perBlock = ramp(job.steps.judge.perBlock);
  const offsets = inBlock.appliedLines.map((l) => l.offsetInBlock);
  return {
    analysis: { baseSample: upload?.baseSample ?? null, withinBlock: inBlock, perBlock, droppedOrLate: spike.filter((e) => e.event === 'run_failed') },
    bars: [
      bar('FR-033', `${inBlock.points} points of parameter ${inBlock.id} in one block, each queued at its own sample offset`,
        inBlock.points === job.steps.judge.withinBlock.points && inBlock.appliedLines.length === inBlock.points && inBlock.blocks.length === 1
          && new Set(offsets).size === offsets.length && inBlock.onTheirSample,
        `blocks ${JSON.stringify(inBlock.blocks)}, offsets ${JSON.stringify(offsets)}`),
      bar('FR-033', `${perBlock.points} points of parameter ${perBlock.id}, one per block`,
        perBlock.points === job.steps.judge.perBlock.points && perBlock.appliedLines.length === perBlock.points
          && perBlock.blocks.length === perBlock.points && perBlock.onTheirSample,
        `blocks ${JSON.stringify(perBlock.blocks)}`),
      ...[inBlock, perBlock].map((r) => bar('FR-033', `controller half of parameter ${r.id} ends at the ramp's last value`,
        typeof r.controllerAfter === 'number' && Math.abs(r.controllerAfter - r.lastValue) <= READBACK_TOL,
        `${r.controllerAfter} vs ${r.lastValue}`)),
    ],
    headline: `ramp: ${inBlock.appliedLines.length} points in block(s) ${JSON.stringify(inBlock.blocks)}; ${perBlock.appliedLines.length} points in ${perBlock.blocks.length} blocks`,
  };
}

// ---------------------------------------------------------------------------------------------------------------
// Cross-job analyses (PD15: schedule-relative samples, both bases recorded)
// ---------------------------------------------------------------------------------------------------------------
const jobRecordFile = (entry, name) => path.join(RECORDS, entry, name, 'result.json');

function crossRenderPair(spec, results) {
  const [withRes, withoutRes] = spec.inputs.map((n) => results.get(n));
  const steps = readJson(path.join(STEPS_DIR, spec.file));
  const changeOffset = steps.judge?.changeOffset;
  const w = withRes.analysis.renders[0];
  const wo = withoutRes.analysis.renders[0];
  const a = wavOf(w.wavPath);
  const b = wavOf(wo.wavPath);
  const judged = judgeRenderPair({ withCh: a.ch, withBase: w.baseSample, withoutCh: b.ch, withoutBase: wo.baseSample, changeOffset, sr: SR });
  return {
    analysis: { changeOffset, with: w, without: wo, ...judged },
    // SC-010 asks for both depths and the verdict by FR-031's rule; a "fail" verdict is a measured result.
    bars: [bar('SC-010', 'render pair judged (pre and post null depth, verdict)', judged.preNullDb !== null && judged.postNullDb !== null,
      `pre ${judged.preNullDb}, post ${judged.postNullDb}, ${judged.verdict}`)],
    headline: `pre ${typeof judged.preNullDb === 'number' ? judged.preNullDb.toFixed(1) : judged.preNullDb} dB, post ${typeof judged.postNullDb === 'number' ? judged.postNullDb.toFixed(1) : judged.postNullDb} dB, ${judged.verdict}`,
  };
}

function crossRepeatability(spec, results) {
  const [r1, r2] = spec.inputs.map((n) => results.get(n).analysis);
  const notes = r1.notes.map((n, i) => {
    const m = r2.notes[i];
    return {
      pitch: n.pitch, run1: { onset: n.onset, relative: n.relativeOnset, base: r1.baseSample },
      run2: { onset: m?.onset ?? null, relative: m?.relativeOnset ?? null, base: r2.baseSample },
      equal: n.relativeOnset !== null && m?.relativeOnset === n.relativeOnset,
    };
  });
  const a = wavOf(r1.wavPath);
  const b = wavOf(r2.wavPath);
  const len = Math.min(a.frames - r1.baseSample, b.frames - r2.baseSample);
  const depths = a.ch.map((x, c) => alignedNullDb({ a: x, aBase: r1.baseSample, b: b.ch[c], bBase: r2.baseSample, startOffset: 0, len }));
  const depth = worstDepth(depths);
  const found = notes.length === 3 && notes.every((n) => n.run1.relative !== null && n.run2.relative !== null);
  return {
    analysis: {
      notes, d3: notes.every((n) => n.equal) ? 'confirmed: onsets equal in both runs' : 'not confirmed: onsets differ (SC-012: the entry says why)',
      nullDb: { perChannel: depths, worst: depth, lenSamples: len, bases: [r1.baseSample, r2.baseSample] },
      d4Repeatable: depthAtLeast(depth, REPEATABLE_DB),
    },
    bars: [
      bar('SC-012', 'onset samples of both runs for all three notes', found, notes.map((n) => `${n.run1.relative}/${n.run2.relative}`).join(', ')),
      bar('SC-012', 'null depth between the two WAVs measured', depth !== null, `worst channel ${depth}`),
    ],
    headline: `onsets equal ${notes.every((n) => n.equal)}, null ${typeof depth === 'number' ? depth.toFixed(1) : depth} dB`,
  };
}

function crossResetNulls(spec, results) {
  const routes = results.get(spec.inputs[0]).analysis;
  const freshDefault = results.get(spec.inputs[1]).analysis.renders[0];
  const freshPreset = results.get(spec.inputs[2]).analysis.renders[0];
  const pairs = [
    { route: 'set_state', ref: freshDefault, refName: 'fresh-default' },
    { route: 'preset', ref: freshPreset, refName: 'fresh-preset' },
    { route: 'recreate', ref: freshDefault, refName: 'fresh-default' },
  ];
  const out = pairs.map((p) => {
    const render = routes.renders.find((r) => r.label === p.route);
    const reset = routes.resets.find((r) => r.route === p.route);
    try {
      const a = wavOf(render.wavPath);
      const b = wavOf(p.ref.wavPath);
      const depths = a.ch.map((x, c) => alignedNullDb({ a: x, aBase: render.baseSample, b: b.ch[c], bBase: p.ref.baseSample, startOffset: 0, len: RESET_NULL_LEN }));
      return {
        route: p.route, reference: p.refName, routeBase: render.baseSample, referenceBase: p.ref.baseSample, lenSamples: RESET_NULL_LEN,
        nullDbPerChannel: depths, nullDb: worstDepth(depths), nsProvisional: reset?.nsProvisional ?? null,
        stateSha256: reset?.stateSha256 ?? null,
        stateEqualsInitial: reset?.stateEqualsInitial ?? null,
        stateComparison: p.route === 'preset' ? 'no reference: p1-11-reset.json takes no state reading of the fresh-preset instance' : 'against the initial get_state',
      };
    } catch (err) {
      return { route: p.route, reference: p.refName, error: err.message };
    }
  });
  return {
    analysis: { routes: out },
    bars: out.map((o) => bar('SC-014', `${o.route}: time, state comparison and 2 s null against ${o.reference}`,
      !o.error && o.nullDb !== null && o.nsProvisional !== null && (o.route === 'preset' || o.stateEqualsInitial !== null),
      o.error ?? `null ${o.nullDb} dB, state equal ${o.stateEqualsInitial}, bases ${o.routeBase}/${o.referenceBase}`)),
    headline: out.map((o) => `${o.route} ${o.error ? 'error' : typeof o.nullDb === 'number' ? `${o.nullDb.toFixed(1)} dB` : o.nullDb}`).join(', '),
  };
}

// ---------------------------------------------------------------------------------------------------------------
// One job, start to end: listings, TEMP, the run, probe roots, the records
// ---------------------------------------------------------------------------------------------------------------
async function runJob(job, shared) {
  const recordDir = path.join(RECORDS, job.entry, job.name);
  const mediaDir = path.join(MEDIA, job.entry, job.name);
  // Both directories belong to this job alone: an earlier run's files are cleared so none is read as this run's.
  for (const dir of [recordDir, mediaDir]) {
    fs.rmSync(dir, { recursive: true, force: true });
    fs.mkdirSync(dir, { recursive: true });
  }
  const startedMs = Date.now() - 2000; // file-time granularity margin
  const roots = protectedRoots(process.env); // the real environment, never a launch env (launch-env.mjs)
  const listingBefore = listRoots(roots);
  const procsBefore = kratePluginProcesses();
  const jobTemp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-job-'));
  const watcher = watchProbeRoots(jobTemp);
  const ctx = { ...shared, recordDir, mediaDir, jobTemp, startedMs };
  let outcome;
  try {
    outcome = job.kind === 'refusals' ? await runRefusals(job, ctx) : await runProcessJob(job, ctx);
  } catch (err) {
    outcome = { command: '', exitCode: null, analysis: {}, bars: [bar(job.sc, 'job ran', false, `runner error: ${err.message}`)], env: {}, headline: 'runner error' };
  } finally {
    await sleep(200); // let the watcher deliver the last events
    watcher.close();
  }
  const listingAfter = listRoots(roots);
  const procsAfter = kratePluginProcesses();
  const fr013 = compareListings(listingBefore, listingAfter, [...procsBefore, ...procsAfter]);
  const probeRoots = outcome.probeRoots ?? probeRootReport(jobTemp, watcher.names, outcome.loggedProbeRoots ?? []);
  const leftovers = fs.readdirSync(jobTemp);
  fs.rmSync(jobTemp, { recursive: true, force: true });

  const bars = [
    ...outcome.bars,
    bar('SC-017', 'FR-013 listings: identical, or inconclusive with a Krate module process', fr013 !== 'changed', fr013),
    bar('SC-017', 'every probe root gone after the run', probeRoots.length > 0 && probeRoots.every((r) => r.checkRemoved && (r.removedBySpike || !r.spikeOwnsRemoval)),
      probeRoots.map((r) => `${path.basename(r.probeRoot)}: ${r.removedBySpike ? 'removed by the spike' : r.removedByLauncher ? 'removed by the launcher' : 'NOT removed'}`).join(', ') || 'no probe root seen'),
  ];
  fs.writeFileSync(path.join(recordDir, 'command.txt'), `${outcome.command}\n`);
  writeJson(path.join(recordDir, 'listings-before.json'), listingBefore);
  writeJson(path.join(recordDir, 'listings-after.json'), listingAfter);
  writeJson(path.join(recordDir, 'env.json'), {
    commitSha: shared.facts.commitSha, module: outcome.env?.module ?? null, classId: outcome.env?.classId ?? null,
    pluginVersion: outcome.env?.pluginVersion ?? null,
    ...(outcome.env?.classInfoSource ? { classInfoSource: outcome.env.classInfoSource } : {}),
    windowsBuild: shared.facts.windowsBuild, tools: shared.facts.tools,
  });
  const result = {
    job: job.name, entry: job.entry, kind: job.kind, stepFile: job.file ?? null, variant: job.variant ?? null, mode: job.mode ?? null,
    command: outcome.command, exitCode: outcome.exitCode, timedOut: outcome.timedOut ?? false,
    wallNsProvisional: outcome.wallNsProvisional ?? null, childOutputTail: outcome.childOutputTail ?? null,
    fr013: { outcome: fr013, processesBefore: procsBefore, processesAfter: procsAfter, listings: ['listings-before.json', 'listings-after.json'] },
    appData: probeRoots.map((r) => r.appData), checkRemoved: probeRoots.length > 0 && probeRoots.every((r) => r.checkRemoved),
    probeRoots, jobTempLeftovers: leftovers, mediaDir, media: outcome.media ?? [],
    analysis: outcome.analysis, bars, pass: bars.every((b) => b.pass),
  };
  writeJson(path.join(recordDir, 'result.json'), result);
  const failed = bars.filter((b) => !b.pass);
  process.stdout.write(`${job.name}: ${result.pass ? 'ok' : 'FAILED'} (exit ${outcome.exitCode ?? 'none'}; ${bars.length - failed.length}/${bars.length} bars; ${outcome.headline ?? ''})`
    + `${failed.length ? ` failed: ${failed.map((b) => `${b.sc} ${b.name} [${b.detail ?? ''}]`).join(' | ')}` : ''}\n`);
  return result;
}

function runCross(spec, results) {
  const dir = path.join(RECORDS, spec.entry);
  fs.mkdirSync(dir, { recursive: true });
  let outcome;
  try {
    outcome = spec.run(spec, results);
  } catch (err) {
    outcome = { analysis: { error: err.message }, bars: [bar(spec.sc, 'cross-run analysis', false, err.message)], headline: 'analysis error' };
  }
  const result = {
    analysis: spec.name, entry: spec.entry, inputs: spec.inputs.map((n) => repoRel(jobRecordFile(results.get(n).entry, n))),
    ...outcome.analysis, bars: outcome.bars, pass: outcome.bars.every((b) => b.pass),
  };
  writeJson(path.join(dir, `${spec.name}.json`), result);
  const failed = outcome.bars.filter((b) => !b.pass);
  process.stdout.write(`${spec.name}: ${result.pass ? 'ok' : 'FAILED'} (${outcome.bars.length - failed.length}/${outcome.bars.length} bars; ${outcome.headline ?? ''})`
    + `${failed.length ? ` failed: ${failed.map((b) => `${b.sc} ${b.name} [${b.detail ?? ''}]`).join(' | ')}` : ''}\n`);
  return result;
}

// ---------------------------------------------------------------------------------------------------------------
// CLI
// ---------------------------------------------------------------------------------------------------------------
const USAGE = 'usage: node run-headless.mjs [--jobs N] [--only <job name>] [--dry-run]';

export function parseCli(argv, names) {
  const opts = { jobs: MAX_JOBS, only: null, dryRun: false };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--dry-run') opts.dryRun = true;
    else if (a === '--jobs' && i + 1 < argv.length) {
      opts.jobs = Number(argv[++i]);
      if (!Number.isInteger(opts.jobs) || opts.jobs < 1 || opts.jobs > MAX_JOBS) throw new Error(`--jobs must be 1 to ${MAX_JOBS} (PD13)`);
    } else if (a === '--only' && i + 1 < argv.length) {
      opts.only = argv[++i];
      if (!names.includes(opts.only)) throw new Error(`unknown job "${opts.only}"; jobs: ${names.join(', ')}`);
    } else throw new Error(`unknown or incomplete argument "${a}"`);
  }
  return opts;
}

async function main(argv) {
  const all = buildJobs();
  let opts;
  try {
    opts = parseCli(argv, all.map((j) => j.name));
  } catch (err) {
    process.stderr.write(`${err.message}\n${USAGE}\n`);
    return 2;
  }
  const jobs = opts.only ? all.filter((j) => j.name === opts.only) : all;
  const width = opts.only ? 1 : opts.jobs;

  // 1. Validate every step file used, before any spawn (plan §3.4).
  try {
    prepare(jobs);
  } catch (err) {
    process.stderr.write(`run-headless: refused before any spawn: ${err.message}\n`);
    return 2;
  }
  // 2. The plan and the estimate.
  const exe = path.resolve(resolveSpikeExe());
  const stepModules = [...new Set(jobs.filter((j) => j.kind === 'steps').map((j) => path.resolve(REPO_ROOT, j.steps.module)))];
  const defaultSteps = readJson(path.join(STEPS_DIR, 'p1-01-load.json')); // ipc-probe.mjs loads from this step file
  const defaultModule = path.resolve(REPO_ROOT, defaultSteps.module);
  const defaultUid = defaultSteps.uid ?? null;
  const inputs = [
    { what: 'spike exe', path: exe, needed: true },
    ...stepModules.map((m) => ({ what: 'plugin module', path: m, needed: true })),
    { what: 'ipc-probe.mjs', path: IPC_PROBE, needed: jobs.some((j) => j.kind === 'ipc') },
  ];
  const totalS = jobs.reduce((s, j) => s + j.estimateS, 0);
  const estimateS = totalS / width;
  process.stdout.write(`run-headless: ${jobs.length} job(s), at most ${width} at a time (PD13); step files validated with allowPause: false\n`);
  for (const i of inputs) process.stdout.write(`  ${i.what}: ${i.path} (${fs.existsSync(i.path) ? 'present' : 'ABSENT'}${i.needed ? '' : ', not needed'})\n`);
  for (const j of jobs) {
    process.stdout.write(`  ${j.name.padEnd(30)} ${j.entry}  ~${j.estimateS.toFixed(1)} s  ${j.kind === 'steps' ? `${j.file}${j.variant ? ` --variant ${j.variant}` : ''}` : j.kind === 'ipc' ? `ipc-probe.mjs --mode ${j.mode}` : 'seven spike starts, stub layout'}\n`);
  }
  process.stdout.write(`  estimated wall clock: ${totalS.toFixed(1)} audio s / ${width} = ${estimateS.toFixed(1)} s (limit ${ESTIMATE_LIMIT_S} s)\n`);
  if (estimateS > ESTIMATE_LIMIT_S) {
    process.stdout.write(`run-headless: refused: the estimate ${estimateS.toFixed(1)} s exceeds ${ESTIMATE_LIMIT_S} s; run it as a main-loop lane\n`);
    return 3;
  }
  if (opts.dryRun) {
    process.stdout.write('run-headless: dry run, nothing spawned\n');
    return 0;
  }
  const missing = inputs.filter((i) => i.needed && !fs.existsSync(i.path));
  if (missing.length > 0) {
    process.stderr.write(`run-headless: refused before any spawn: missing ${missing.map((m) => `${m.what} ${m.path}`).join(', ')}\n`);
    return 2;
  }

  // 3. The jobs, longest first, at most `width` at a time.
  const shared = { exe, defaultModule, defaultUid, facts: staticEnvFacts(exe) };
  const results = new Map();
  const queue = [...jobs].sort((a, b) => b.estimateS - a.estimateS);
  await Promise.all(Array.from({ length: Math.min(width, queue.length) }, async () => {
    while (queue.length > 0) {
      const job = queue.shift();
      results.set(job.name, await runJob(job, shared));
    }
  }));

  // 4. Cross-run analyses whose inputs ran now; a partner that did not run is read from its record (--only).
  const cross = [];
  for (const spec of CROSS) {
    if (!spec.inputs.some((n) => results.has(n))) continue;
    const inputsMap = new Map();
    for (const n of spec.inputs) {
      const job = all.find((j) => j.name === n);
      const file = jobRecordFile(job.entry, n);
      if (results.has(n)) inputsMap.set(n, results.get(n));
      else if (fs.existsSync(file)) inputsMap.set(n, readJson(file));
    }
    if (inputsMap.size !== spec.inputs.length) {
      process.stdout.write(`${spec.name}: skipped (no record yet of ${spec.inputs.filter((n) => !inputsMap.has(n)).join(', ')})\n`);
      continue;
    }
    cross.push(runCross(spec, inputsMap));
  }

  const failedJobs = [...results.values()].filter((r) => !r.pass);
  const failedCross = cross.filter((r) => !r.pass);
  const failedBars = [...results.values(), ...cross].reduce((n, r) => n + r.bars.filter((b) => !b.pass).length, 0);
  process.stdout.write(`run-headless: ${results.size} job(s), ${failedJobs.length} failed; ${cross.length} cross-run analysis(es), ${failedCross.length} failed; ${failedBars} failed bar(s)\n`);
  return failedBars === 0 ? 0 : 1;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  process.exitCode = await main(process.argv.slice(2));
}
