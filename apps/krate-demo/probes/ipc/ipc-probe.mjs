// ipc-probe.mjs -- the IPC probe of the Krate Demo Phase 1 spike (specs/krate-demo-phase1, plan 3.5, task T042;
// FR-060 to FR-064, FR-083 (Q2); SC-015, SC-016, SC-021 (window count), SC-029 (times)). Probe code: never shipped.
//
// Modes (plan 3.5):
//   functional   8 series x 10,000 round trips of a 200-byte payload: echo (ipc thread) and echo_ui (ui thread), over
//                stdio and the 127.0.0.1 socket, with no module loaded and with the step file's plugin loaded and its
//                process loop running. Counts lost, duplicated and malformed messages; the answering thread is read
//                from the spike log (FR-021). Times are printed with "provisional": true (FR-060: not cited).
//   timing       the same series, timed with process.hrtime.bigint(): median, p99, max, jitter (p99 - median), and
//                the echo_ui minus echo median per transport and condition. Lane L5 only: refuses unless
//                KRATE_DEMO_L5=1, before anything is spawned.
//   stdout       --stdout-guard off; load, 60 s processing, a preset load, stop (l1-window-stdio.json without its
//                editor_open). Every byte on stdout that is not a valid probe message is counted (FR-061). --window
//                plays l1-window-stdio.json itself (lane L1 only) and refuses unless --allow-window is passed.
//   containment  simulate_hang (2 s call timeout, then the child is killed; exit code recorded) and simulate_crash
//                ((code >>> 0) === 0xC0DE0001, plan R13); client alive, the surviving log, dump folders before/after.
//   version      both FR-062 cases: the spike's error response to a "probe": 2 request, and the client's rejection
//                of a spike that stamps "probe": 2 (--probe-version 2).
//
// Every spike goes through launchSpike (driver/probe-driver.mjs) with a redirected APPDATA (driver/launch-env.mjs).
// The probe roots are made under a private TEMP of this run, so a killed spike's probe root is removed with it.
//
// CLI: node ipc-probe.mjs --mode functional|timing|stdout|containment|version [--window --allow-window]
//      [--record <P1-NN | L5/P1-NN | dir>]
//   --record: a bare record name goes under specs/krate-demo/probes/records/; anything else is a directory path.
//   Defaults: functional P1-20, timing L5/P1-20, stdout and version P1-21, containment P1-22.
//   Writes <record>/ipc-<mode>[-window].json, and one sub-directory per spike (spike-log.jsonl, spike-stderr.txt).
// Exit: 0 every functional bar held; 1 a bar failed or a run failed; 2 usage error or refusal (nothing spawned).

import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { REPO_ROOT, RpcError, TimeoutError, launchSpike, resolveSpikeExe, runSteps } from '../driver/probe-driver.mjs';
import { MARKER, checkRemoved, seedEvidence } from '../driver/launch-env.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const STEPS_DIR = path.join(HERE, '..', 'host-spike', 'steps');
const RECORDS_ROOT = path.join(REPO_ROOT, 'specs', 'krate-demo', 'probes', 'records');
// WAVs are scratch output, never under specs/ (tasks T051); deleted after each session.
const SCRATCH_ROOT = 'F:/tmp/krate-demo-probes';

const ROUND_TRIPS = 10_000; // FR-060
const PAYLOAD_BYTES = 200; // FR-060
const SIMULATED_CRASH_CODE = 0xC0DE0001; // FR-063, host-spike/src/spike_app.h:42
const HANG_TIMEOUT_MS = 2_000; // plan 3.5
const CALL_TIMEOUT_MS = 10_000; // a round trip slower than this is a lost message (the timeout kills the spike)
const EXIT_WAIT_MS = 30_000;
const MODES = ['functional', 'timing', 'stdout', 'containment', 'version'];
const DEFAULT_RECORD = { functional: 'P1-20', timing: 'L5/P1-20', stdout: 'P1-21', containment: 'P1-22', version: 'P1-21' };
// The answering thread each method must name in the log (FR-064, FR-021; the names of host-spike thread_log).
const EXPECTED_THREAD = { echo: 'ipc', echo_ui: 'ui' };

const USAGE = 'usage: node ipc-probe.mjs --mode functional|timing|stdout|containment|version '
  + '[--window --allow-window] [--record <P1-NN | L5/P1-NN | dir>]';

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

// Resolves to the promise's value, or to `fallback` after ms (the timer is cleared either way).
async function within(promise, ms, fallback = null) {
  let timer;
  const timeout = new Promise((resolve) => { timer = setTimeout(() => resolve(fallback), ms); });
  try {
    return await Promise.race([promise, timeout]);
  } finally {
    clearTimeout(timer);
  }
}

const errInfo = (err) => ({ name: err?.name, message: err?.message, code: err?.code, data: err?.data });
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));

function readLog(file) {
  if (!fs.existsSync(file)) return [];
  return fs.readFileSync(file, 'utf8').split('\n').filter((l) => l.trim() !== '').map((l) => {
    try {
      return JSON.parse(l);
    } catch {
      return { unparsed: l };
    }
  });
}

// ---------------------------------------------------------------------------------------------------------------
// CLI
// ---------------------------------------------------------------------------------------------------------------
function parseCli(argv) {
  const opts = { window: false, allowWindow: false };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--window') opts.window = true;
    else if (a === '--allow-window') opts.allowWindow = true;
    else if ((a === '--mode' || a === '--record') && i + 1 < argv.length) opts[a.slice(2)] = argv[++i];
    else throw new Error(`unknown or incomplete argument "${a}"`);
  }
  if (!MODES.includes(opts.mode)) throw new Error(`--mode must be one of ${MODES.join(', ')}`);
  if (opts.window && opts.mode !== 'stdout') throw new Error('--window is accepted only with --mode stdout');
  if (opts.window && !opts.allowWindow) {
    throw new Error('--window opens a real editor window (lane L1): refused unless the lane script passes --allow-window');
  }
  if (opts.allowWindow && !opts.window) throw new Error('--allow-window is accepted only with --window');
  return opts;
}

function recordDirOf(record) {
  if (/^(?:L\d\/)?P1-\d\d$/.test(record)) return path.join(RECORDS_ROOT, record);
  return path.resolve(record);
}

// A record file is at most 1 MB; a larger log (the stdout mode's per-block spike log) moves to the scratch root, and
// the record names its path, size and SHA-256 (plan §3.9, DS4).
const RECORD_FILE_LIMIT = 1_000_000;
function moveLargeFiles(recordDir) {
  const rel = path.relative(RECORDS_ROOT, recordDir);
  const inRecords = rel !== '' && !rel.startsWith('..') && !path.isAbsolute(rel);
  const target = path.join(SCRATCH_ROOT, inRecords ? rel : path.basename(recordDir));
  const moved = [];
  const walk = (dir) => {
    for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, e.name);
      if (e.isDirectory()) walk(full);
      else if (fs.statSync(full).size > RECORD_FILE_LIMIT) {
        const dest = path.join(target, path.relative(recordDir, full));
        fs.mkdirSync(path.dirname(dest), { recursive: true });
        fs.copyFileSync(full, dest);
        fs.rmSync(full);
        const bytes = fs.readFileSync(dest);
        moved.push({
          from: path.relative(REPO_ROOT, full).split(path.sep).join('/'), path: dest, size: bytes.length,
          sha256: crypto.createHash('sha256').update(bytes).digest('hex'),
        });
      }
    }
  };
  walk(recordDir);
  return moved;
}

// ---------------------------------------------------------------------------------------------------------------
// Sessions: one launchSpike each, under the run's private TEMP.
// ---------------------------------------------------------------------------------------------------------------
function exitPromise(child) {
  if (child.exitCode !== null || child.signalCode !== null) {
    return Promise.resolve({ code: child.exitCode, signal: child.signalCode });
  }
  return new Promise((resolve) => child.once('exit', (code, signal) => resolve({ code, signal })));
}

// Runs body({ client, child, launch, ready, exited, session }) on a launched spike, then makes sure the spike is gone.
// Never throws: a failure is recorded in the session.
async function withSession(ctx, { name, steps, transport = 'stdio', stdoutGuard = true, mode }, body) {
  const dir = path.join(ctx.recordDir, name);
  const session = { name, transport, stdoutGuard, dir: path.relative(REPO_ROOT, dir), strayBytes: 0, strayLines: 0, straySample: '' };
  const onStray = (bytes) => {
    session.strayBytes += bytes.length;
    session.strayLines += 1;
    if (session.straySample.length < 2048) session.straySample += bytes.toString('latin1').slice(0, 2048 - session.straySample.length);
  };
  let spawned;
  let exited;
  try {
    spawned = await launchSpike({
      exe: ctx.exe, steps, mode: mode ?? steps.mode ?? 'headless', transport, stdoutGuard, recordDir: dir,
      baseEnv: ctx.baseEnv, onStray,
    });
    exited = exitPromise(spawned.child);
    // A write to a killed spike (EPIPE) or a reset socket must be recorded, not end this process as an unhandled
    // 'error' event.
    const onStreamError = (where) => (err) => { (session.streamErrors ??= []).push({ where, ...errInfo(err) }); };
    spawned.child.stdin.on('error', onStreamError('stdin'));
    if (spawned.client.readable !== spawned.child.stdout) spawned.client.readable.on('error', onStreamError('socket'));
    session.ready = spawned.ready;
    session.args = spawned.launch.args;
    session.appData = spawned.launch.appData; // SC-017: the redirected APPDATA this session used
    session.result = await body({ ...spawned, exited, session });
  } catch (err) {
    session.error = errInfo(err);
    if (!spawned && err.launch) session.appData = err.launch.appData;
  } finally {
    if (spawned) {
      let exit = await within(exited, EXIT_WAIT_MS);
      if (exit === null) {
        session.killedAfterWait = true;
        spawned.kill('no exit after the session (killedAfterWait)');
        exit = await within(exited, EXIT_WAIT_MS, { code: null, signal: 'no exit event' });
      }
      session.exitCode = exit.code;
      session.exitSignal = exit.signal;
      // FR-015: every forceful kill (a call timeout, the wait above), each with wavMayBeTruncated: true.
      session.kills = spawned.kills;
      session.wavMayBeTruncated = spawned.kills.length > 0;
      spawned.client.close();
      session.probeRootRemovedBySpike = checkRemoved(spawned.launch.probeRoot);
    }
  }
  return session;
}

// A load + process_start prelude through runSteps (validated, modulePath filled in), so the loop runs while the
// series are measured. The module, class ID and plugin come from the step file: the probe names no plugin.
function loadedPrelude(source, wavPath) {
  return {
    probe: 1,
    module: source.module,
    uid: source.uid,
    plugin: source.plugin,
    mode: 'headless',
    steps: [
      { call: 'load', params: { ...(source.uid ? { classId: source.uid } : {}), sampleRate: 48000, blockSize: 256 } },
      { call: 'process_start', params: { wavPath } },
    ],
  };
}

const noPrompt = async (text) => { throw new Error(`no pause is expected in an ipc-probe session: "${text}"`); };

function driverLog(dir) {
  const file = path.join(dir, 'driver-log.jsonl');
  return (entry) => fs.appendFileSync(file, `${JSON.stringify({ t: Date.now(), ...entry })}\n`);
}

async function stopSpike(client, exited) {
  const reply = await client.call('stop', {}, { timeoutMs: EXIT_WAIT_MS });
  await within(exited, EXIT_WAIT_MS);
  return { stopSteps: reply?.steps, appDataListing: reply?.appDataListing };
}

// ---------------------------------------------------------------------------------------------------------------
// Round-trip series (functional, timing)
// ---------------------------------------------------------------------------------------------------------------
function makePayload(tag, seq) {
  const head = `${tag}#${String(seq).padStart(8, '0')}#`;
  return head.padEnd(PAYLOAD_BYTES, '.');
}

function percentile(sorted, p) {
  if (sorted.length === 0) return null;
  return sorted[Math.min(sorted.length, Math.max(1, Math.ceil(p * sorted.length))) - 1];
}

function timeStats(ns, provisional) {
  const sorted = Float64Array.from(ns).sort();
  const median = percentile(sorted, 0.5);
  const p99 = percentile(sorted, 0.99);
  return {
    ...(provisional ? { provisional: true, note: 'provisional, not cited (FR-060)' } : {}),
    samples: sorted.length,
    medianNs: median,
    p99Ns: p99,
    maxNs: sorted.length > 0 ? sorted[sorted.length - 1] : null,
    jitterNs: median === null ? null : p99 - median,
  };
}

// One series of sequential round trips. A request carries a unique sequence number in its payload; a reply whose
// payload is not the request's is malformed.
async function runSeries({ client, session }, { transport, condition, method, provisional }) {
  const tag = `${transport}/${condition}/${method}`;
  const s = {
    name: tag, transport, condition, method, sent: 0, answered: 0, lost: 0, late: 0, duplicated: 0,
    malformed: { total: 0, strayLines: 0, versionRejected: 0, payloadMismatch: 0 }, rpcErrors: 0, replyThreads: {},
  };
  const ns = [];
  const idStart = client.nextId;
  const strayBefore = session.strayLines;
  const rejectedBefore = client.rejectedMessages.length;
  const timedOutIds = new Set();
  for (let seq = 0; seq < ROUND_TRIPS; seq++) {
    const payload = makePayload(tag, seq);
    const id = client.nextId; // the id call() is about to use (one call in flight)
    s.sent += 1;
    const t0 = process.hrtime.bigint();
    try {
      const result = await client.call(method, { payload }, { timeoutMs: CALL_TIMEOUT_MS });
      ns.push(Number(process.hrtime.bigint() - t0));
      if (result?.payload !== payload) s.malformed.payloadMismatch += 1;
      else s.answered += 1;
      const thread = String(result?.thread);
      s.replyThreads[thread] = (s.replyThreads[thread] ?? 0) + 1;
    } catch (err) {
      if (err instanceof TimeoutError) {
        s.lost += 1;
        timedOutIds.add(id);
      } else if (err instanceof RpcError) {
        s.rpcErrors += 1;
        s.lastRpcError = errInfo(err);
      } else {
        // The channel closed (the timeout killed the spike, or it died): the rest of the series is lost.
        s.aborted = errInfo(err);
        s.lost += ROUND_TRIPS - seq;
        break;
      }
    }
  }
  s.idRange = [idStart, client.nextId];
  s.malformed.strayLines = session.strayLines - strayBefore;
  s.malformed.versionRejected = client.rejectedMessages.length - rejectedBefore;
  s.timedOutIds = [...timedOutIds];
  s.times = timeStats(ns, provisional);
  return s;
}

// Replies that arrived for an id with no pending call: late (its call had timed out) or duplicated.
function countUnmatched(client, series) {
  for (const s of series) {
    const [lo, hi] = s.idRange;
    const timedOut = new Set(s.timedOutIds);
    for (const m of client.unmatched) {
      if (typeof m.id !== 'number' || m.id < lo || m.id >= hi) continue;
      if (timedOut.has(m.id)) {
        s.late += 1;
        timedOut.delete(m.id); // a second answer to a timed-out call is a duplicate
      } else {
        s.duplicated += 1;
      }
    }
    s.malformed.total = s.malformed.strayLines + s.malformed.versionRejected + s.malformed.payloadMismatch;
    delete s.timedOutIds;
  }
}

async function roundTrips(ctx, { provisional }) {
  const source = readJson(path.join(STEPS_DIR, 'p1-01-load.json'));
  const sessions = [];
  const series = [];
  for (const transport of ['stdio', 'socket']) {
    for (const condition of ['none', 'loaded']) {
      const name = `${transport}-${condition}`;
      const wavPath = path.join(SCRATCH_ROOT, 'P1-20', `${ctx.mode}-${name}.wav`);
      const session = await withSession(ctx, { name, steps: source, transport }, async ({ client, exited, launch, session: sess }) => {
        if (condition === 'loaded') {
          fs.mkdirSync(path.dirname(wavPath), { recursive: true });
          await runSteps(loadedPrelude(source, wavPath), {
            client, log: driverLog(path.join(ctx.recordDir, name)), modulePath: launch.modulePath, appData: launch.appData,
          });
        }
        const done = [];
        for (const method of ['echo', 'echo_ui']) {
          done.push(await runSeries({ client, session: sess }, { transport, condition, method, provisional }));
        }
        countUnmatched(client, done);
        series.push(...done);
        return stopSpike(client, exited);
      });
      fs.rmSync(wavPath, { force: true });
      // The answering thread of each method, from the spike log (FR-021, FR-064).
      const logThreads = {};
      for (const line of readLog(path.join(ctx.recordDir, name, 'spike-log.jsonl'))) {
        if (line.event === 'echo_answered') logThreads[line.method] = line.thread;
      }
      for (const s of series.filter((x) => x.transport === transport && x.condition === condition)) {
        s.logThread = logThreads[s.method] ?? null;
      }
      sessions.push(session);
    }
  }

  const failures = [];
  for (const s of series) {
    const bad = [];
    if (s.sent !== ROUND_TRIPS || s.answered !== ROUND_TRIPS) bad.push(`answered ${s.answered} of ${ROUND_TRIPS}`);
    if (s.lost !== 0) bad.push(`lost ${s.lost}`);
    if (s.duplicated !== 0) bad.push(`duplicated ${s.duplicated}`);
    if (s.malformed.total !== 0) bad.push(`malformed ${s.malformed.total}`);
    if (s.rpcErrors !== 0) bad.push(`rpc errors ${s.rpcErrors}`);
    if (s.logThread !== EXPECTED_THREAD[s.method]) bad.push(`log names thread ${s.logThread}, expected ${EXPECTED_THREAD[s.method]}`);
    if (bad.length > 0) failures.push(`${s.name}: ${bad.join(', ')}`);
  }
  for (const t of ['stdio', 'socket']) {
    for (const c of ['none', 'loaded']) {
      if (!series.some((s) => s.transport === t && s.condition === c)) failures.push(`${t}/${c}: no series ran`);
    }
  }
  for (const s of sessions) {
    if (s.error) failures.push(`session ${s.name}: ${s.error.message}`);
    else if (s.exitCode !== 0) failures.push(`session ${s.name}: exit ${s.exitCode}`);
  }

  // The UI-thread hop: echo_ui median minus the matching echo median, never merged with the transport cost (FR-064).
  const uiHop = [];
  for (const t of ['stdio', 'socket']) {
    for (const c of ['none', 'loaded']) {
      const echo = series.find((s) => s.transport === t && s.condition === c && s.method === 'echo');
      const ui = series.find((s) => s.transport === t && s.condition === c && s.method === 'echo_ui');
      if (!echo || !ui || echo.times.medianNs === null || ui.times.medianNs === null) continue;
      uiHop.push({
        transport: t, condition: c, ...(provisional ? { provisional: true } : {}),
        echoMedianNs: echo.times.medianNs, echoUiMedianNs: ui.times.medianNs,
        hopMedianNs: ui.times.medianNs - echo.times.medianNs,
      });
    }
  }
  return {
    roundTrips: ROUND_TRIPS, payloadBytes: PAYLOAD_BYTES, ...(provisional ? { provisional: true } : {}),
    conditions: { none: 'spike started, no module loaded', loaded: `${source.plugin} loaded at 48000 / 256, process loop running` },
    series, uiHop, sessions, failures,
  };
}

// ---------------------------------------------------------------------------------------------------------------
// stdout (FR-061)
// ---------------------------------------------------------------------------------------------------------------
// The subsystem field of the exe's PE optional header: offset 68 in both PE32 and PE32+; 2 = WINDOWS_GUI,
// 3 = WINDOWS_CUI. https://learn.microsoft.com/en-us/windows/win32/debug/pe-format ("Optional Header Windows-Specific
// Fields", "Windows Subsystem").
function peSubsystem(exe) {
  try {
    const head = Buffer.alloc(4096);
    const fd = fs.openSync(exe, 'r');
    try {
      fs.readSync(fd, head, 0, head.length, 0);
    } finally {
      fs.closeSync(fd);
    }
    if (head.readUInt16LE(0) !== 0x5a4d) return { error: 'no MZ header' };
    const pe = head.readUInt32LE(0x3c);
    if (pe + 24 + 70 > head.length || head.readUInt32LE(pe) !== 0x00004550) return { error: 'no PE signature' };
    const value = head.readUInt16LE(pe + 24 + 68);
    return { value, name: { 2: 'windows-gui', 3: 'windows-console' }[value] ?? 'other' };
  } catch (err) {
    return { error: err.message };
  }
}

// The window session's own step file; the headless session is the same file without editor_open, so the two
// counts differ only by the editor and its message loop (FR-061). Preset paths are made absolute (repo root).
function stdoutSteps(window) {
  const file = readJson(path.join(STEPS_DIR, 'l1-window-stdio.json'));
  const steps = file.steps
    .filter((s) => window || s.call !== 'editor_open')
    .map((s) => {
      if (s.call === 'load_preset') return { ...s, params: { ...s.params, path: path.resolve(REPO_ROOT, s.params.path) } };
      if (s.call === 'process_start' && !window) {
        return { ...s, params: { ...s.params, wavPath: path.join(SCRATCH_ROOT, 'P1-21', 'headless-stdio.wav') } };
      }
      return s;
    });
  return { ...file, mode: window ? 'window' : 'headless', steps };
}

async function stdoutMode(ctx, { window }) {
  const steps = stdoutSteps(window);
  const wavPath = steps.steps.find((s) => s.call === 'process_start')?.params.wavPath;
  if (wavPath) fs.mkdirSync(path.dirname(wavPath), { recursive: true });
  const name = window ? 'stdout-window' : 'stdout-headless';
  let rejectedBytes = 0;
  let rejectedCount = 0;
  const session = await withSession(ctx, { name, steps, stdoutGuard: false }, async ({ client, exited, launch }) => {
    try {
      const { records } = await runSteps(steps, {
        client, prompt: window ? noPrompt : undefined, log: driverLog(path.join(ctx.recordDir, name)),
        modulePath: launch.modulePath, appData: launch.appData,
      });
      await within(exited, EXIT_WAIT_MS);
      // FR-046 / SC-034: a seeded window session records the seed and its hash before and after (the stop listing).
      const stop = records.find((r) => r.kind === 'call' && r.method === 'stop')?.result;
      return {
        seed: seedEvidence(launch, stop?.appDataListing, steps.plugin),
        calls: records.map((r) => ({ kind: r.kind, method: r.method, ok: r.kind !== 'call' || r.result !== undefined })) };
    } finally {
      // A message with another probe version is not a valid probe message: its bytes count too (newline included).
      rejectedCount = client.rejectedMessages.length;
      rejectedBytes = client.rejectedMessages.reduce((n, m) => n + Buffer.byteLength(m) + 1, 0);
    }
  });
  if (wavPath) fs.rmSync(wavPath, { force: true });
  const nonProtocolBytes = session.strayBytes + rejectedBytes;
  const failures = [];
  if (session.error) failures.push(`session: ${session.error.message}`);
  else if (session.exitCode !== 0) failures.push(`session: exit ${session.exitCode}`);
  return {
    stdoutGuard: 'off',
    window,
    stepFile: 'apps/krate-demo/probes/host-spike/steps/l1-window-stdio.json',
    session,
    nonProtocolBytes,
    nonProtocol: { strayBytes: session.strayBytes, strayLines: session.strayLines, versionRejectedMessages: rejectedCount, versionRejectedBytes: rejectedBytes },
    subsystem: peSubsystem(ctx.exe),
    pipesWorked: session.error === undefined && session.exitCode === 0,
    failures,
  };
}

// ---------------------------------------------------------------------------------------------------------------
// containment (FR-063, SC-016)
// ---------------------------------------------------------------------------------------------------------------
function listDumpFolder(dir) {
  if (!dir) return { dir: null, state: 'variable not set' };
  if (!fs.existsSync(dir)) return { dir, state: 'absent', files: [] };
  const files = fs.readdirSync(dir, { withFileTypes: true }).filter((e) => e.isFile()).map((e) => {
    const st = fs.statSync(path.join(dir, e.name));
    return { name: e.name, size: st.size, mtimeMs: st.mtimeMs };
  });
  return { dir, state: 'present', files };
}

function dumpFolders() {
  const local = process.env.LOCALAPPDATA;
  return [
    listDumpFolder('f:/tmp/crashdumps'), // tools/test-crash-dumps.js:23
    listDumpFolder(local ? path.join(local, 'CrashDumps') : null), // WER LocalDumps default, plan 1.2
  ];
}

function newDumpFiles(before, after) {
  const out = [];
  after.forEach((a, i) => {
    const seen = new Map((before[i].files ?? []).map((f) => [f.name, f.mtimeMs]));
    for (const f of a.files ?? []) if (seen.get(f.name) !== f.mtimeMs) out.push(path.join(a.dir, f.name));
  });
  return out;
}

function survivingLog(dir, event) {
  const file = path.join(dir, 'spike-log.jsonl');
  if (!fs.existsSync(file)) return { path: path.relative(REPO_ROOT, file), exists: false };
  const lines = readLog(file);
  return {
    path: path.relative(REPO_ROOT, file),
    exists: true,
    size: fs.statSync(file).size,
    lines: lines.length,
    lastEvent: lines.at(-1)?.event ?? null,
    hasEvent: lines.some((l) => l.event === event),
  };
}

async function containmentMode(ctx) {
  const source = readJson(path.join(STEPS_DIR, 'p1-01-load.json'));
  const before = dumpFolders();
  const cases = {};

  // Hang: the ipc thread stops answering; a 2 s call timeout detects it and kills the child (launchSpike's onTimeout).
  const hang = await withSession(ctx, { name: 'containment-hang', steps: source }, async ({ client, exited }) => {
    const t0 = process.hrtime.bigint();
    let detection;
    try {
      await client.call('simulate_hang', {}, { timeoutMs: HANG_TIMEOUT_MS });
      detection = { how: 'answered (not expected)' };
    } catch (err) {
      detection = { how: err instanceof TimeoutError ? 'call timeout' : 'other error', error: errInfo(err) };
    }
    detection.detectionMs = Number(process.hrtime.bigint() - t0) / 1e6;
    detection.detectionProvisional = true; // agent-run time: provisional, not cited
    detection.timeoutMs = HANG_TIMEOUT_MS;
    const exit = await within(exited, EXIT_WAIT_MS, null);
    detection.exitAfterKill = exit;
    return detection;
  });
  cases.hang = { ...hang, log: survivingLog(path.join(ctx.recordDir, 'containment-hang'), 'simulate_hang') };

  // Crash: TerminateProcess(GetCurrentProcess(), 0xC0DE0001) under SetErrorMode (no dialog, no WER).
  const crash = await withSession(ctx, { name: 'containment-crash', steps: source }, async ({ client, exited }) => {
    const t0 = process.hrtime.bigint();
    let detection;
    try {
      await client.call('simulate_crash', {}, { timeoutMs: CALL_TIMEOUT_MS });
      detection = { how: 'answered (not expected)' };
    } catch (err) {
      detection = { how: err instanceof TimeoutError ? 'call timeout' : 'channel closed', error: errInfo(err) };
    }
    const exit = await within(exited, EXIT_WAIT_MS, null);
    detection.detectionMs = Number(process.hrtime.bigint() - t0) / 1e6;
    detection.detectionProvisional = true; // agent-run time: provisional, not cited
    detection.exit = exit;
    return detection;
  });
  const rawCode = crash.exitCode;
  cases.crash = {
    ...crash,
    rawExitCode: rawCode,
    exitCodeUnsigned: typeof rawCode === 'number' ? rawCode >>> 0 : null,
    exitCodeMatches: typeof rawCode === 'number' && (rawCode >>> 0) === SIMULATED_CRASH_CODE, // plan R13
    log: survivingLog(path.join(ctx.recordDir, 'containment-crash'), 'simulate_crash'),
  };

  const after = dumpFolders();
  const newDumps = newDumpFiles(before, after);
  // This line runs after both cases: the client process survived them.
  const client = { pid: process.pid, alive: true };

  const failures = [];
  if (hang.error) failures.push(`hang: ${hang.error.message}`);
  if (hang.result?.how !== 'call timeout') failures.push(`hang: detected by ${hang.result?.how}`);
  if (!cases.hang.log.hasEvent) failures.push('hang: the log has no simulate_hang line');
  if (crash.error) failures.push(`crash: ${crash.error.message}`);
  if (crash.result?.how !== 'channel closed') failures.push(`crash: detected by ${crash.result?.how}`);
  if (!cases.crash.exitCodeMatches) failures.push(`crash: exit code ${rawCode}, expected 0x${SIMULATED_CRASH_CODE.toString(16).toUpperCase()}`);
  if (!cases.crash.log.hasEvent) failures.push('crash: the log has no simulate_crash line');
  if (newDumps.length > 0) failures.push(`new dump files: ${newDumps.join(', ')}`);
  return { cases, client, dumpFolders: { before, after, newFiles: newDumps }, failures };
}

// ---------------------------------------------------------------------------------------------------------------
// version (FR-062)
// ---------------------------------------------------------------------------------------------------------------

/**
 * FR-062 case 2 verdict: the ready timeout, the spike log's `start` with probeVersion 2 and its `ready`, zero stray
 * bytes, and the client's own rejection of the probe-2 `ready` with an error message (clientRejections).
 */
export function judgeClientRejects(c) {
  const rejectedReady = (c.clientRejections ?? []).some((r) => {
    let msg;
    try { msg = JSON.parse(r.raw); } catch { return false; }
    return msg?.method === 'ready' && msg.probe === 2 && /^probe version mismatch: expected 1, got 2$/.test(r.error ?? '');
  });
  return c.timeout === true && /waiting for ready/.test(c.launchError?.message ?? '')
    && c.logStartProbeVersion === 2 && c.logReady === true && c.strayBytes === 0 && rejectedReady;
}

async function versionMode(ctx) {
  const source = readJson(path.join(STEPS_DIR, 'p1-01-load.json'));
  const failures = [];

  // Case 1: the spike answers a "probe": 2 request with -32001 and keeps running.
  const caseId = 'version-case-1';
  const spikeSide = await withSession(ctx, { name: 'version-spike-rejects', steps: source }, async ({ client, exited }) => {
    const request = { jsonrpc: '2.0', probe: 2, id: caseId, method: 'echo', params: { payload: makePayload('version', 0) } };
    client.writable.write(`${JSON.stringify(request)}\n`);
    let reply;
    for (let waited = 0; waited < 5_000 && !reply; waited += 20) {
      reply = client.unmatched.find((m) => m.id === caseId);
      if (!reply) await sleep(20);
    }
    let afterwards;
    try {
      const r = await client.call('echo', { payload: makePayload('version', 1) }, { timeoutMs: CALL_TIMEOUT_MS });
      afterwards = { ok: r?.payload === makePayload('version', 1) };
    } catch (err) {
      afterwards = { ok: false, error: errInfo(err) };
    }
    const stopped = await stopSpike(client, exited);
    return { request, reply: reply ?? null, spikeKeptRunning: afterwards, stopSteps: stopped.stopSteps };
  });
  const r1 = spikeSide.result;
  const case1 = {
    ...spikeSide,
    pass: r1?.reply?.error?.code === -32001 && r1?.reply?.probe === 1 && r1?.spikeKeptRunning?.ok === true,
  };
  if (!case1.pass) failures.push(`case 1 (spike rejects probe 2): ${spikeSide.error?.message ?? JSON.stringify(r1?.reply ?? null)}`);

  // Case 2: a spike started with --probe-version 2 stamps 2 on every message, its `ready` first. The client's handler
  // refuses it (RpcClient.handleLine: probe !== 1 -> rejections, each with its error message), so launchSpike never
  // sees ready. The evidence is: the client's rejection of the ready with its error message (launchSpike's error
  // carries it as clientRejections), the ready timeout, the spike log's `start` (probeVersion 2) and `ready` lines,
  // and zero stray bytes (the message was well-formed JSON-RPC, refused for its version only).
  const dir = path.join(ctx.recordDir, 'version-client-rejects');
  const clientSide = { name: 'version-client-rejects', dir: path.relative(REPO_ROOT, dir), strayBytes: 0 };
  try {
    const spawned = await launchSpike({
      exe: ctx.exe, steps: source, mode: 'headless', probeVersion: 2, recordDir: dir, baseEnv: ctx.baseEnv,
      readyTimeoutMs: 5_000, onStray: (bytes) => { clientSide.strayBytes += bytes.length; },
    });
    clientSide.unexpected = 'launchSpike accepted a probe-2 ready';
    spawned.kill('version case: a probe-2 ready was accepted');
    clientSide.kills = spawned.kills;
    spawned.client.close();
  } catch (err) {
    clientSide.launchError = errInfo(err);
    clientSide.timeout = err instanceof TimeoutError;
    clientSide.kills = err.kills ?? []; // FR-015: the ready timeout killed the spike (no WAV was ever opened)
    clientSide.wavMayBeTruncated = clientSide.kills.length > 0;
    clientSide.clientRejections = err.clientRejections ?? []; // FR-062: { error, raw } per refused message
    clientSide.appData = err.launch?.appData ?? null; // SC-017
  }
  await sleep(1_500); // the killed spike's stdout closes; RpcClient.close flushes any partial line to onStray
  const lines = readLog(path.join(dir, 'spike-log.jsonl'));
  clientSide.logStartProbeVersion = lines.find((l) => l.event === 'start')?.probeVersion ?? null;
  clientSide.logReady = lines.some((l) => l.event === 'ready');
  clientSide.pass = judgeClientRejects(clientSide);
  if (!clientSide.pass) failures.push(`case 2 (client rejects probe 2): ${clientSide.unexpected ?? clientSide.launchError?.message}`);

  return { case1, case2: clientSide, failures };
}

// ---------------------------------------------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------------------------------------------
async function main(argv) {
  let opts;
  try {
    opts = parseCli(argv);
  } catch (err) {
    process.stderr.write(`${err.message}\n${USAGE}\n`);
    return 2;
  }
  if (opts.mode === 'timing' && process.env.KRATE_DEMO_L5 !== '1') {
    process.stderr.write('refused: --mode timing is lane L5 only (an idle machine, nothing else running). '
      + 'Run it through specs/krate-demo-phase1/evidence/lane-l5-timing.js, which sets KRATE_DEMO_L5=1. Nothing was spawned.\n');
    return 2;
  }

  const recordDir = recordDirOf(opts.record ?? DEFAULT_RECORD[opts.mode]);
  fs.mkdirSync(recordDir, { recursive: true });
  const privateTemp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-ipc-'));
  const ctx = {
    mode: opts.mode,
    recordDir,
    exe: resolveSpikeExe(),
    baseEnv: { ...process.env, TEMP: privateTemp, TMP: privateTemp },
  };
  const command = ['node', ...process.argv.slice(1)].map((a) => (/[\s"]/.test(a) ? `"${a.replace(/"/g, '\\"')}"` : a)).join(' ');
  const record = {
    probe: 'ipc-probe', mode: opts.mode, window: opts.window, command, exe: ctx.exe, privateTemp, startedAt: new Date().toISOString(),
  };

  try {
    let out;
    if (opts.mode === 'functional') out = await roundTrips(ctx, { provisional: true });
    else if (opts.mode === 'timing') out = await roundTrips(ctx, { provisional: false });
    else if (opts.mode === 'stdout') out = await stdoutMode(ctx, { window: opts.window });
    else if (opts.mode === 'containment') out = await containmentMode(ctx);
    else out = await versionMode(ctx);
    Object.assign(record, out);
  } catch (err) {
    record.failures = [...(record.failures ?? []), `run: ${err.message}`];
    record.error = errInfo(err);
  } finally {
    // Probe roots the spike did not remove (killed or crashed spikes) live under the private TEMP; only marked
    // probe roots are named, then the private TEMP is removed whole.
    record.leftoverProbeRoots = fs.existsSync(privateTemp)
      ? fs.readdirSync(privateTemp).filter((n) => fs.existsSync(path.join(privateTemp, n, MARKER)))
      : [];
    fs.rmSync(privateTemp, { recursive: true, force: true });
    record.privateTempRemoved = checkRemoved(privateTemp);
    record.movedLogs = moveLargeFiles(recordDir);
    record.finishedAt = new Date().toISOString();
  }
  record.pass = (record.failures ?? []).length === 0;
  const file = path.join(recordDir, `ipc-${opts.mode}${opts.window ? '-window' : ''}.json`);
  fs.writeFileSync(file, `${JSON.stringify(record, null, 2)}\n`);

  if (record.series) {
    for (const s of record.series) {
      const t = s.times;
      process.stdout.write(`${s.name}: answered ${s.answered}/${ROUND_TRIPS}, lost ${s.lost}, duplicated ${s.duplicated}, `
        + `malformed ${s.malformed.total}, thread ${s.logThread}; median ${t.medianNs} ns, p99 ${t.p99Ns} ns, max ${t.maxNs} ns`
        + `${t.provisional ? ' (provisional, not cited)' : ''}\n`);
    }
  }
  if (record.nonProtocolBytes !== undefined) process.stdout.write(`non-protocol stdout bytes: ${record.nonProtocolBytes}\n`);
  for (const f of record.failures ?? []) process.stdout.write(`FAIL ${f}\n`);
  process.stdout.write(`ipc-probe ${opts.mode}${opts.window ? ' --window' : ''}: ${record.pass ? 'ok' : 'FAILED'} -> ${path.relative(REPO_ROOT, file)}\n`);
  return record.pass ? 0 : 1;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  process.exitCode = await main(process.argv.slice(2));
}
