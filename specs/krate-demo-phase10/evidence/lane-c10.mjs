// lane-c10.mjs -- lane C10 of Krate Demo Phase 10: replay on the desktop (specs/krate-demo-phase10 tasks.md T042 and its
// correction 11; plan §10.2, the whole row binding; spec SC-001, SC-003, SC-011 (hard kill), SC-016, SC-019, SC-020
// (real timings), "Lanes" row C10). Lane code: never a gate, never shipped. Run by the main loop only, unattended on the
// user's prepared desktop, after lane B10 passed for HEAD; no agent runs it. Builds nothing (lane B10 builds the phase
// tree), installs nothing, asks nothing and opens no socket; it reads no stdin and writes only the stdin of the runs it
// drives (`pause`, `continue`, `abort`, FR-073). It synthesises no input: the notification query is the read-only one
// of src/capture/win32-query.ts, the process lists are CIM reads, the editor is reached only by `krate-demo run`.
//
// CLI: node specs/krate-demo-phase10/evidence/lane-c10.mjs        (no arguments)
//
// What the user does first (plan §10.2): unlocks the desktop and leaves it; turns Windows notifications off (Do Not
// Disturb); makes sure the editor opens on the primary monitor; has FFmpeg on PATH or in KRATE_DEMO_FFMPEG; has run
// `npm ci` in apps/krate-demo.
//
// Preconditions, in this order; a failed one ends the lane with exit 2 naming the cause, before anything is launched or
// written:
//   1. Windows, and an unlocked desktop: the notification state read through the production route (win32-query.ts
//      notificationState over productionSeams.runTool) is neither QUNS_NOT_PRESENT nor unknown;
//   2. busyMachine() (lane-common.mjs) is null;
//   3. FFmpeg located by the capture controller's own rule (src/capture/ffmpeg-recorder.ts locateTools);
//   4. requireLaneB10ForHead(): records/lane-b10/result.json names HEAD, passed, and its binaries hash as recorded;
//   5. both reference projects' inputs exist (tests/fixtures/demo-files/{profundum,fixture}-reference/{demo.json,
//      run-configuration.json}, read through readRunConfiguration, so the version and the schema are checked), the two
//      sidecars, the two B10 bundles and host, apps/krate-demo/node_modules (no `npm ci` here), null.mjs;
//   6. the Profundum reference run-configuration.json holds the update-state seed of lane C9 member for member
//      (FR-064; specs/krate-demo-phase9/evidence/lane-c9-takes.json, the Profundum `seeds`).
//
// Then (plan §10.2 "What it runs"; every run is `node src/cli/main.ts run <dir> --host <B10 host> ...` spawned from
// apps/krate-demo with piped stdin, so the pid the lane holds is Node's):
//   (1) system-listing.mjs --out before (listing-before.json);
//   (2) Profundum project in F:/tmp/krate-demo-phase10/profundum/: init --module <B10 Profundum.vst3>, the reference
//       demo.json and run-configuration.json copied in, metadata --host --sidecar plugins/profundum/demo/metadata.json,
//       validate, then 5 complete runs (SC-001);
//   (3) fixture project in F:/tmp/krate-demo-phase10/fixture/: the same with the fixture bundle and
//       tests/fixtures/metadata/fixture-sidecar.json, then 3 complete runs (SC-019);
//   (4) in each project, run --segment <segment 2 id> (SC-003);
//   (5) one more Profundum run driven from its stdin (SC-020). Timed from the new run's
//       execution/runs/<runId>/run-events.jsonl (tasks.md correction 11): `pause` at the second `take_started`,
//       `continue` at the `paused` event, `abort` at the next `take_started`; each write time recorded. The adapter's
//       protocol log (`protocol.jsonl`, one `{dir, line}` record per line and no time, src/host/client.ts:39-40, found
//       under the run directory, plan §3.5 :383) is tailed every POLL_MS, and each line is timed when the lane first
//       sees it, which can only be later than the write: every bar is read conservatively. The recorder (each
//       ffmpeg.exe that appeared during the run, listed just before `abort`) is timed by `process.kill(pid, 0)`.
//       Bars: from the `pause` and the `abort` write, `transport.panic` in the protocol log within 1000 ms (`continue`
//       ends no take, so no panic follows it); after `abort`, every recorder exited and the loop stopped (the
//       `process.stop` response) within quitGraceMs + 2000 ms (quitGraceMs resolved from the reference capture
//       configuration by the controller's own resolveConfiguration); 0 sounding notes after each cleanup: the
//       `process.stop` stop summary after each panic releases no note (`releasedNotes` empty, src/host/types.ts:138),
//       and the session record holds the `lastPanicReleased` of the panic that cleared them; exit 5, record `aborted`;
//   (6) one more Profundum run killed with `taskkill /F /PID <node pid>` 2 s after its first `take_started`; 5 s later
//       no krate_demo_host.exe and no ffmpeg.exe that appeared during that run is alive (CIM process list); then
//       `run --resume` must exit 0 with its record `completed` (SC-011);
//   (7) system-listing.mjs --out after (listing-after.json), then --compare; every run record's
//       `hostSessions[].record.seeds` has sha256Before == sha256After, every Profundum session was seeded, and every
//       session directory (watched in os.tmpdir() while each run ran: `krate-demo-session-*` with its
//       `.krate-demo-session` marker naming the run's pid, src/host/session-dir.ts:14-15, :54) lies under os.tmpdir()
//       with its marker present (SC-016); the two `metadata` commands run with TEMP and TMP under the lane's scratch, and
//       their dump and sampling sessions' records are checked for the same seeds;
//   (8) node specs/krate-demo-phase10/evidence/null.mjs over the recorded WAVs (records/lane-c10/takes.json in,
//       null.json out): the worst-channel null per pair and segment, the reference floors, the live actions' silent
//       windows;
//   (9) the deterministic views compared through the engine's exported compareDeterministicViews, on logs loaded with
//       readExecutionLog (never a plain JSON.parse, FR-069).
// Version first (FR-069): every execution log is read with readExecutionLog, every run record with readRunRecord,
// every run event line with parseRunEvent and every capture record with readCaptureRecord; a refusal by any of them is
// exit 2 naming the file and the reason, before any comparison.
//
// Records: specs/krate-demo-phase10/evidence/records/lane-c10/ (replaced by each run that passes the preconditions):
//   runs/<label>/run-record.json, run-events.jsonl, segments/<id>/execution-log.json, capture-record.json; takes.json
//   (null.mjs's input); null.json (null.mjs); deterministic-views.json (the exclusion list and the comparisons);
//   pause-abort.json; hard-kill.json; sessions.json; listing-before.json and listing-after.json (local, .gitignore:112);
//   poll-period.json (FR-025: the times between the take poll's questions in every run but the killed one, read by
//   poll-times.mjs; a reading, not a check: compliance judges it);
//   result.json (pass / fail per check and per SC). No media file enters the repo: the WAV copies the null reads, the
//   command logs and the projects stay under F:/tmp/krate-demo-phase10/.
//
// Last line: `lane-c10: PASS <n>/<n> checks` or `lane-c10: FAIL <ids> (<k>/<n> checks passed)`.
// Exit codes: 0 every check passed; 1 a check failed; 2 usage, a failed precondition (nothing launched or written), or
// a log, record or event refused by its reader (the file and the reason named).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { performance } from 'node:perf_hooks';
import { setTimeout as delay } from 'node:timers/promises';
import { pathToFileURL } from 'node:url';

import {
  busyMachine, compareListings, headCommit, listing, phaseBase, RECORDS_DIR, REPO_ROOT, requireLaneB10ForHead,
  sha256File, writeJson,
} from './lane-common.mjs';
import { POLL_BAR_MS, pollPeriods } from './poll-times.mjs';

const SCRIPT = 'specs/krate-demo-phase10/evidence/lane-c10.mjs';
const NULL_SCRIPT = 'specs/krate-demo-phase10/evidence/null.mjs';
const POLL_SCRIPT = 'specs/krate-demo-phase10/evidence/poll-times.mjs';
const USAGE = `usage: node ${SCRIPT} (no arguments)`;
const OUT = `${RECORDS_DIR}/lane-c10`;
const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');
const MAIN_TS = 'src/cli/main.ts';

// The lane's own scratch (tasks.md rule 2): projects, WAV copies and command logs; never the repo.
const WORK = 'F:/tmp/krate-demo-phase10';
const MEDIA_DIR = `${WORK}/lane-c10-media`;
const LOG_DIR = `${WORK}/lane-c10-logs`;
// TEMP and TMP of the two `metadata` commands: their work and session directories lie here, not in the user's temp
// (SC-016 "Every written path").
const METADATA_TMP = `${WORK}/metadata-tmp`;
const METADATA_PREFIX = 'krate-demo-metadata-';   // src/cli/metadata.ts, the work directory's mkdtemp prefix

const PROJECTS = Object.freeze({
  profundum: {
    dir: `${WORK}/profundum`, reference: 'apps/krate-demo/tests/fixtures/demo-files/profundum-reference',
    sidecar: 'plugins/profundum/demo/metadata.json', b10Key: 'profundum', fullRuns: 5,
  },
  fixture: {
    dir: `${WORK}/fixture`, reference: 'apps/krate-demo/tests/fixtures/demo-files/fixture-reference',
    sidecar: 'apps/krate-demo/tests/fixtures/metadata/fixture-sidecar.json', b10Key: 'fixture', fullRuns: 3,
  },
});
const C9_TAKES = 'specs/krate-demo-phase9/evidence/lane-c9-takes.json';
const TAKES_FORMAT = 'krate-demo-phase10-lane-c10-takes';   // null.mjs reads this format, version 1

const SESSION_PREFIX = 'krate-demo-session-';   // src/host/session-dir.ts:14
const SESSION_MARKER = '.krate-demo-session';   // src/host/session-dir.ts:15
const PROTOCOL_LOG = 'protocol.jsonl';          // src/host/client.ts:40
const WATCHED_METHODS = new Set(['schedule.clear', 'transport.panic', 'process.stop']);

const PANIC_BAR_MS = 1000;          // SC-020: panic within 1000 ms of the line's write
const STOP_EXTRA_MS = 2000;         // SC-020: recorder exited and loop stopped within quitGraceMs + 2000 ms
const KILL_AFTER_TAKE_MS = 2000;    // SC-011: the hard kill 2 s after a take_started
const KILL_CHECK_MS = 5000;         // SC-011: nothing of the run left 5 s later

const POLL_MS = 10;                 // event and protocol-log tail, recorder exit poll
const DISCOVER_MS = 200;            // protocol-log discovery under the run directory
const SESSION_POLL_MS = 250;        // session directories in os.tmpdir()
// Hang guards, never timing bars.
const RUN_GUARD_MS = 30 * 60_000;
const COMMAND_GUARD_MS = 10 * 60_000;
const TOOL_GUARD_MS = 120_000;
const EXIT_CLOSE_GRACE_MS = 2000;

const abs = (p) => path.resolve(REPO_ROOT, p);
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const slash = (p) => p.split(path.sep).join('/');
const errText = (err) => (err instanceof Error ? err.message : String(err));
const isObject = (v) => typeof v === 'object' && v !== null && !Array.isArray(v);
const tailLines = (text, n) => text.split(/\r?\n/).filter((l) => l.trim() !== '').slice(-n);
const procKey = (p) => `${p.pid}@${p.created ?? ''}`;
const round = (ms) => (ms === null || ms === undefined ? null : Math.round(ms * 10) / 10);

// A reader's refusal of a versioned file: exit 2 naming the file and the reason (plan §10.2 "Version first").
class LaneRefusal extends Error {}

// ---- small helpers ----------------------------------------------------------------------------------------------------

// The bundle directory of a lane-B10 binary path: the path up to its first component ending in `.vst3`
// (build/krate-demo-probes/VST3/Release/Profundum.vst3/Contents/x86_64-win/Profundum.vst3 -> .../Profundum.vst3).
function bundleOf(binaryRelPath) {
  const parts = binaryRelPath.split('/');
  const i = parts.findIndex((p) => p.toLowerCase().endsWith('.vst3'));
  if (i < 0) throw new Error(`${binaryRelPath} holds no .vst3 component`);
  return abs(parts.slice(0, i + 1).join('/'));
}

function listDir(dir) {
  try {
    return fs.readdirSync(dir);
  } catch {
    return [];
  }
}

// dir lies inside root (case-insensitive, as Windows paths are).
function isInside(dir, root) {
  const r = path.relative(path.resolve(root).toLowerCase(), path.resolve(dir).toLowerCase());
  return r !== '' && !r.startsWith('..') && !path.isAbsolute(r);
}

// JSON with object keys sorted, for a member-for-member comparison.
function canonical(v) {
  if (Array.isArray(v)) return `[${v.map(canonical).join(',')}]`;
  if (isObject(v)) return `{${Object.keys(v).sort().map((k) => `${JSON.stringify(k)}:${canonical(v[k])}`).join(',')}}`;
  return JSON.stringify(v);
}

function copyInto(from, toRel) {
  const target = abs(toRel);
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.copyFileSync(from, target);
  return toRel;
}

// The krate_demo_host.exe and ffmpeg.exe processes alive now, [{ name, pid, parentPid, created }], read through CIM
// (Win32_Process, https://learn.microsoft.com/en-us/windows/win32/cimwin32prov/win32-process), as lane C9 read its
// recorders (specs/krate-demo-phase9/evidence/lane-c9-capture.mjs:169-180). Throws when the list cannot be read: an
// unreadable list never counts as "none left".
function hostAndRecorderProcesses() {
  const script = "$ErrorActionPreference = 'Stop'; "
    + "@(Get-CimInstance Win32_Process -Filter \"Name='krate_demo_host.exe' OR Name='ffmpeg.exe'\" | ForEach-Object { [ordered]@{ "
    + 'name = [string]$_.Name; pid = [int]$_.ProcessId; parentPid = [int]$_.ParentProcessId; '
    + "created = $(if ($_.CreationDate) { $_.CreationDate.ToString('o') } else { $null }) } }) | ConvertTo-Json -Compress -AsArray";
  const r = spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-EncodedCommand', Buffer.from(script, 'utf16le').toString('base64')],
    { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });
  if (r.error || r.status !== 0) throw new Error(`process list unreadable: ${r.error?.message ?? (r.stderr ?? '').trim()}`);
  const text = (r.stdout ?? '').trim();
  const parsed = text === '' ? [] : JSON.parse(text);
  return Array.isArray(parsed) ? parsed : [parsed];
}

function processesOrError() {
  try {
    return { list: hostAndRecorderProcesses(), error: null };
  } catch (err) {
    return { list: null, error: errText(err) };
  }
}

// ---- the orchestrator's CLI -------------------------------------------------------------------------------------------

// Spawns `node src/cli/main.ts <args>` from apps/krate-demo with stdout and stderr to a log; stdin piped.
function startCli(label, args, env = process.env, nodeArgs = []) {
  const logFile = `${LOG_DIR}/${label}.log`;
  fs.mkdirSync(path.dirname(logFile), { recursive: true });
  const out = fs.createWriteStream(logFile);
  const t0 = performance.now();
  const startedAt = new Date().toISOString();
  const child = spawn(process.execPath, [...nodeArgs, MAIN_TS, ...args], { cwd: APP_DIR, env, windowsHide: true,
    stdio: ['pipe', 'pipe', 'pipe'] });
  child.stdin.on('error', () => {});   // a write after the child ended is recorded by the caller, not thrown
  child.stdout.pipe(out, { end: false });
  child.stderr.pipe(out, { end: false });
  const exited = new Promise((resolve) => {
    let done = false;
    let exitInfo = null;
    const finish = (code, signal, error) => {
      if (done) return;
      done = true;
      out.end(() => resolve({ code, signal, error, wallMs: performance.now() - t0, endedAt: new Date().toISOString() }));
    };
    child.once('error', (err) => finish(null, null, err.message));
    child.once('close', (code, signal) => finish(code, signal, null));
    // A grandchild that inherited a pipe must not hold the run open: 'exit' plus a grace period also ends it.
    child.once('exit', (code, signal) => {
      exitInfo = { code, signal };
      setTimeout(() => finish(exitInfo.code, exitInfo.signal, null), EXIT_CLOSE_GRACE_MS).unref();
    });
  });
  return { child, pid: child.pid, logFile, t0, startedAt, args, exited };
}

// init / metadata / validate: { command, code, wallMs, log, logTail }.
async function runCommand(label, args, env) {
  const cli = startCli(label, args, env);
  cli.child.stdin.end();
  const guard = setTimeout(() => killTree(cli.pid), COMMAND_GUARD_MS);
  const r = await cli.exited;
  clearTimeout(guard);
  const text = fs.existsSync(cli.logFile) ? fs.readFileSync(cli.logFile, 'utf8') : '';
  return { command: `node ${MAIN_TS} ${args.join(' ')}`, code: r.code, signal: r.signal, error: r.error,
    wallMs: Math.round(r.wallMs), log: cli.logFile, logTail: tailLines(text, 15) };
}

function killTree(pid) {
  return spawnSync('taskkill', ['/F', '/T', '/PID', String(pid)], { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });
}

// What one `metadata` command wrote outside its project: the work directory it printed, the host-session record of its
// dump and sampling sessions, and any work directory it left in the user's temp directory instead.
function metadataRow(project, step, strayInTmpdir) {
  const workDir = /^work directory: (.+)$/m.exec((step.logTail ?? []).join('\n'))?.[1]?.trim() ?? null;
  const sessions = workDir === null ? [] : listDir(workDir).sort().flatMap((name) => {
    try {
      const r = JSON.parse(fs.readFileSync(path.join(workDir, name, 'host-session.json'), 'utf8'));
      return [{ session: name, schemaVersion: r.schemaVersion, outcome: r.outcome, seeds: r.seeds }];
    } catch (err) {
      return [{ session: name, error: errText(err) }];   // the session wrote no record, or it cannot be read
    }
  });
  return { project, code: step.code, workDir: workDir === null ? null : slash(workDir), sessions, strayInTmpdir };
}

// One `krate-demo run`, watched while it runs: its run directory (the new execution/runs/<runId>/ whose run_started
// names the child's pid), its run events (parseRunEvent, version first), the protocol logs under its run directory
// (when hooks.watchProtocol), the session directories in os.tmpdir() naming its pid, and any pid hooks ask to watch.
// hooks.onEvent(event, ctl) is called for each event in file order; ctl.write(line) writes one stdin line and returns
// its time; ctl.endStdin(); ctl.watchPid(pid); ctl.pid. Resolves the run's whole observation.
const pollRows = [];   // FR-025, one row per driven run
async function driveRun(m, label, projectDir, extraArgs, hooks = {}) {
  const runsDir = path.join(projectDir, 'execution', 'runs');
  const runsBefore = new Set(listDir(runsDir));
  const tmp = os.tmpdir();
  const sessionsBefore = new Set(listDir(tmp).filter((n) => n.startsWith(SESSION_PREFIX)));
  const args = ['run', projectDir, '--host', m.hostExe, ...extraArgs];
  const pollFile = `${LOG_DIR}/${label}.poll-times.json`;
  fs.rmSync(pollFile, { force: true });
  const cli = startCli(label, args, { ...process.env, KRATE_LANE_POLL_TIMES: pollFile },
    ['--import', pathToFileURL(abs(POLL_SCRIPT)).href]);
  const st = {
    label, pid: cli.pid, args, logFile: cli.logFile, startedAt: cli.startedAt, t0: cli.t0,
    runDir: null, runId: null, events: [], eventsOffset: 0, eventsRest: Buffer.alloc(0),
    protocol: new Map(), protocolLines: [], protocolSeq: 0, lastDiscover: -Infinity,
    sessions: new Map(), lastSessionPoll: -Infinity, pids: new Map(), writes: [], refusals: [], hookErrors: [],
    timedOut: false, exit: null,
  };
  const nowAt = () => ({ ms: performance.now(), at: new Date().toISOString() });

  // Complete lines of a growing file from `offset`; returns { lines, offset, rest }.
  const readNew = (file, offset, rest) => {
    let fd;
    try {
      fd = fs.openSync(file, 'r');
    } catch {
      return { lines: [], offset, rest };
    }
    try {
      const size = fs.fstatSync(fd).size;
      if (size <= offset) return { lines: [], offset, rest };
      const buf = Buffer.alloc(size - offset);
      fs.readSync(fd, buf, 0, buf.length, offset);
      const all = Buffer.concat([rest, buf]);
      const cut = all.lastIndexOf(0x0a);
      if (cut < 0) return { lines: [], offset: size, rest: all };
      const lines = all.subarray(0, cut).toString('utf8').split('\n').map((l) => l.replace(/\r$/, '')).filter((l) => l !== '');
      return { lines, offset: size, rest: Buffer.from(all.subarray(cut + 1)) };
    } finally {
      fs.closeSync(fd);
    }
  };

  const findRunDir = () => {
    for (const name of listDir(runsDir)) {
      if (runsBefore.has(name)) continue;
      const file = path.join(runsDir, name, 'run-events.jsonl');
      let first;
      try {
        first = fs.readFileSync(file, 'utf8').split('\n')[0];
      } catch {
        continue;
      }
      if (!first) continue;
      try {
        const ev = m.parseRunEvent(first);
        if (ev.type === 'run_started' && ev.pid === cli.pid) {
          st.runDir = path.join(runsDir, name);
          st.runId = ev.runId;
          return;
        }
      } catch {
        // a torn first line is read again on the next tick
      }
    }
  };

  const ctl = {
    pid: cli.pid,
    alive: () => cli.child.exitCode === null && cli.child.signalCode === null,
    write: (line) => {
      syncObservers();   // every protocol line already written is timed before the write
      const t = nowAt();
      cli.child.stdin.write(`${line}\n`);
      st.writes.push({ line, ...t });
      return t.ms;
    },
    endStdin: () => cli.child.stdin.end(),
    watchPid: (pid) => {
      if (!st.pids.has(pid)) st.pids.set(pid, { pid, watchedFrom: performance.now(), exitedMs: null });
    },
  };

  const tailEvents = () => {
    const file = path.join(st.runDir, 'run-events.jsonl');
    const r = readNew(file, st.eventsOffset, st.eventsRest);
    st.eventsOffset = r.offset;
    st.eventsRest = r.rest;
    for (const line of r.lines) {
      let ev;
      try {
        ev = m.parseRunEvent(line);
      } catch (err) {
        st.refusals.push(`${slash(file)}: ${errText(err)}`);
        continue;
      }
      st.events.push({ event: ev, ...nowAt() });
      if (ev.type === 'run_ended') cli.child.stdin.end();   // nothing more to drive; stdin never holds the run open
      if (hooks.onEvent) {
        try {
          hooks.onEvent(ev, ctl);
        } catch (err) {
          st.hookErrors.push(`${ev.type}: ${errText(err)}`);
        }
      }
    }
  };

  const tailProtocol = () => {
    if (performance.now() - st.lastDiscover >= DISCOVER_MS) {
      st.lastDiscover = performance.now();
      const walk = (d) => {
        for (const e of (() => { try { return fs.readdirSync(d, { withFileTypes: true }); } catch { return []; } })()) {
          const p = path.join(d, e.name);
          if (e.isDirectory()) walk(p);
          else if (e.isFile() && e.name === PROTOCOL_LOG && !st.protocol.has(p)) {
            st.protocol.set(p, { offset: 0, rest: Buffer.alloc(0), requests: new Map(), unparsed: 0 });
          }
        }
      };
      walk(st.runDir);
    }
    for (const [file, s] of st.protocol) {
      const r = readNew(file, s.offset, s.rest);
      s.offset = r.offset;
      s.rest = r.rest;
      for (const raw of r.lines) {
        const t = nowAt();
        let rec;
        let msg;
        try {
          rec = JSON.parse(raw);
          msg = JSON.parse(rec.line);
        } catch {
          s.unparsed += 1;
          continue;
        }
        const seq = st.protocolSeq++;
        if (rec.dir === 'in' && typeof msg.method === 'string') {   // 'in' / 'out' are the host's view: 'in' = engine to host
          if (msg.id !== undefined) s.requests.set(msg.id, msg.method);
          if (WATCHED_METHODS.has(msg.method)) {
            st.protocolLines.push({ file: slash(file), seq, dir: 'in', kind: 'request', method: msg.method, id: msg.id ?? null, ...t });
          }
        } else if (rec.dir === 'out' && msg.id !== undefined && s.requests.has(msg.id)) {
          const method = s.requests.get(msg.id);
          if (WATCHED_METHODS.has(method)) {
            st.protocolLines.push({ file: slash(file), seq, dir: 'out', kind: 'response', method, id: msg.id,
              result: msg.result ?? null, error: msg.error ?? null, ...t });
          }
        }
      }
    }
  };

  const pollPids = () => {
    for (const w of st.pids.values()) {
      if (w.exitedMs !== null) continue;
      try {
        process.kill(w.pid, 0);
      } catch (err) {
        if (err?.code === 'ESRCH') w.exitedMs = performance.now();
      }
    }
  };

  const pollSessions = () => {
    if (performance.now() - st.lastSessionPoll < SESSION_POLL_MS) return;
    st.lastSessionPoll = performance.now();
    for (const name of listDir(tmp)) {
      if (!name.startsWith(SESSION_PREFIX) || sessionsBefore.has(name)) continue;
      const dir = path.join(tmp, name);
      if (st.sessions.has(dir)) continue;
      let marker = null;
      try {
        marker = JSON.parse(fs.readFileSync(path.join(dir, SESSION_MARKER), 'utf8'));
      } catch {
        continue;   // the marker is written right after mkdtemp: read again on the next poll
      }
      st.sessions.set(dir, { dir: slash(dir), markerPresent: true, marker, adapterPid: marker?.adapterPid ?? null,
        ours: marker?.adapterPid === cli.pid, underTmpdir: isInside(dir, tmp), firstSeenAt: new Date().toISOString() });
    }
  };

  function syncObservers() {
    if (st.runDir !== null && hooks.watchProtocol) tailProtocol();
    pollPids();
  }

  const tick = () => {
    if (st.runDir === null) findRunDir();
    if (st.runDir !== null) tailEvents();
    syncObservers();
    pollSessions();
  };

  if (!hooks.keepStdin) cli.child.stdin.end();
  const timer = setInterval(tick, POLL_MS);
  const guard = setTimeout(() => {
    st.timedOut = true;
    killTree(cli.pid);
  }, RUN_GUARD_MS);
  st.exit = await cli.exited;
  clearTimeout(guard);
  clearInterval(timer);
  st.lastDiscover = -Infinity;
  st.lastSessionPoll = -Infinity;
  tick();   // the lines written last
  for (const s of st.sessions.values()) s.existsAfterRun = fs.existsSync(s.dir);
  const text = fs.existsSync(cli.logFile) ? fs.readFileSync(cli.logFile, 'utf8') : '';
  st.logTail = tailLines(text, 25);
  st.pollPeriods = fs.existsSync(pollFile) ? pollPeriods(JSON.parse(fs.readFileSync(pollFile, 'utf8'))) : null;
  pollRows.push({ run: label, takes: st.pollPeriods });
  console.log(`run ${label}: exit ${st.exit.code}${st.timedOut ? ' (hang guard)' : ''}, ${Math.round(st.exit.wallMs)} ms, `
    + `run ${st.runId ?? '(no run directory)'}`);
  return st;
}

// ---- reading what a run wrote (version first) -------------------------------------------------------------------------

function readText(file) {
  try {
    return fs.readFileSync(file, 'utf8');
  } catch (err) {
    throw new LaneRefusal(`${slash(file)}: unreadable (${errText(err)})`);
  }
}

function readVersioned(file, reader) {
  const text = readText(file);
  try {
    return reader(text);
  } catch (err) {
    throw new LaneRefusal(`${slash(file)}: ${errText(err)}`);
  }
}

function readCapture(m, file) {
  try {
    return m.readCaptureRecord(file);
  } catch (err) {
    throw new LaneRefusal(`${slash(file)}: ${errText(err)}`);
  }
}

// The run's record, events, per-segment logs, capture records and WAV copies; logs are kept loaded for step (9).
function collectRun(m, st, project, group, ordinal) {
  const projectDir = PROJECTS[project].dir;
  if (st.refusals.length > 0) throw new LaneRefusal(st.refusals[0]);
  const run = { label: st.label, project, group, ordinal, pid: st.pid, args: st.args, exit: st.exit, timedOut: st.timedOut,
    runId: st.runId, runDir: st.runDir === null ? null : slash(st.runDir), record: null, segments: [], hostSessions: [],
    sessionsObserved: [...st.sessions.values()].filter((s) => s.ours), logTail: st.logTail, problems: [] };
  if (st.runDir === null) {
    run.problems.push('no run directory whose run_started names this pid appeared');
    return run;
  }
  const outDir = `${OUT}/runs/${st.label}`;
  const recordFile = path.join(st.runDir, 'run-record.json');
  if (!fs.existsSync(recordFile)) {
    run.problems.push(`${slash(recordFile)} was not written`);
    return run;
  }
  const record = readVersioned(recordFile, m.readRunRecord);
  run.record = record;
  copyInto(recordFile, `${outDir}/run-record.json`);
  const eventsFile = path.join(st.runDir, 'run-events.jsonl');
  if (fs.existsSync(eventsFile)) copyInto(eventsFile, `${outDir}/run-events.jsonl`);

  for (const seg of record.segments) {
    const attempts = seg.attempts.map((a) => {
      const dir = path.resolve(projectDir, a.dir);
      const capFile = path.join(dir, 'capture-record.json');
      const cap = fs.existsSync(capFile) ? readCapture(m, capFile) : null;
      return { attemptId: a.attemptId, attempt: a.attempt, outcome: a.outcome, category: a.category, reason: a.reason,
        dir, logPath: a.logPath === null ? null : path.resolve(projectDir, a.logPath), captureFile: cap ? capFile : null,
        captureOutcome: cap?.outcome ?? null, captureCategory: cap?.category ?? null };
    });
    const entry = { segmentId: seg.id, segmentIndex: seg.index, outcome: seg.outcome, category: seg.category,
      reason: seg.reason, attempts: attempts.map(({ dir, logPath, captureFile, ...rest }) => ({ ...rest,
        dir: slash(dir), logPath: logPath === null ? null : slash(logPath), captureFile: captureFile === null ? null : slash(captureFile) })),
      log: null, logObject: null, wav: null, wavSha256: null, wavMatchesLog: null };
    const done = attempts.find((a) => a.outcome === 'completed');
    if (done) {
      const logFile = done.logPath ?? path.join(done.dir, 'execution-log.json');
      const log = readVersioned(logFile, m.readExecutionLog);
      entry.logObject = log;
      entry.log = copyInto(logFile, `${outDir}/segments/${seg.id}/execution-log.json`);
      if (done.captureFile) copyInto(done.captureFile, `${outDir}/segments/${seg.id}/capture-record.json`);
      const art = log.artifacts.find((a) => a.kind === 'plugin-audio');
      if (art) {
        const from = path.resolve(projectDir, art.path);
        const to = path.resolve(MEDIA_DIR, st.label, `${seg.id}.wav`);
        if (fs.existsSync(from)) {
          fs.mkdirSync(path.dirname(to), { recursive: true });
          fs.copyFileSync(from, to);
          entry.wav = slash(to);
          entry.wavSha256 = sha256File(to);
          entry.wavMatchesLog = entry.wavSha256 === art.sha256;
        } else {
          run.problems.push(`${seg.id}: the promoted WAV ${slash(from)} is missing`);
        }
      } else {
        run.problems.push(`${seg.id}: the completed attempt's log lists no plugin-audio artifact`);
      }
    }
    run.segments.push(entry);
  }
  run.hostSessions = record.hostSessions.map((h) => ({ number: h.number, recordDir: h.recordDir, endedAt: h.endedAt,
    outcome: h.record?.outcome ?? null, seeds: h.record?.seeds ?? null, lastPanicReleased: h.record?.lastPanicReleased ?? null,
    protocolLog: h.record?.protocolLog ?? null, hostLog: h.record?.hostLog ?? null,
    wavPaths: h.record ? h.record.runs.map((r) => r.wavPath) : [] }));
  return run;
}

// Every kept take of a run completed: exit 0, record completed, every selected segment completed, its last attempt and
// that attempt's capture record completed, no more attempts than `retries` allows (SC-001, SC-019, user ruling
// 2026-12-24: the kept take counts), and no segment outside the selection ran an attempt. Every retried attempt is
// listed in `retried`.
function runCompleted(run, selectedIds, retries) {
  const why = [...run.problems];
  const retried = [];
  if (run.exit?.code !== 0 || run.timedOut) why.push(`exit ${run.exit?.code}${run.timedOut ? ' (hang guard)' : ''}`);
  if (run.record === null) why.push('no run record');
  else {
    if (run.record.state !== 'completed') why.push(`record state ${run.record.state}`);
    for (const id of selectedIds) {
      if (!run.segments.some((s) => s.segmentId === id)) why.push(`${id} is not in the run record`);
    }
    for (const s of run.segments) {
      if (!selectedIds.includes(s.segmentId)) {
        if (s.attempts.length > 0) why.push(`${s.segmentId} was not selected but ran ${s.attempts.length} attempt(s)`);
        continue;
      }
      if (s.outcome !== 'completed') why.push(`${s.segmentId} ${s.outcome}`);
      const kept = s.attempts.at(-1);
      if (kept === undefined) why.push(`${s.segmentId} ran no attempt`);
      else if (kept.outcome !== 'completed' || kept.captureOutcome !== 'completed') {
        why.push(`${s.segmentId} attempt ${kept.attempt}: ${kept.outcome}, capture record ${kept.captureOutcome ?? 'none'}`);
      }
      for (const a of s.attempts.slice(0, -1)) {
        retried.push(`${s.segmentId} attempt ${a.attempt}: ${a.category ?? a.outcome}${a.reason ? ` (${a.reason})` : ''}`);
      }
      if (s.attempts.length > retries + 1) why.push(`${s.segmentId}: ${s.attempts.length} attempts with retries ${retries}`);
      if (s.log === null) why.push(`${s.segmentId}: no execution log`);
      if (s.wavMatchesLog !== true) why.push(`${s.segmentId}: WAV copy ${s.wav === null ? 'missing' : 'differs from the log'}`);
    }
  }
  return { pass: why.length === 0, why, retried };
}

// ---- main -------------------------------------------------------------------------------------------------------------

async function main(argv) {
  const refuse = (reason) => { console.log(`lane-c10: refused: ${reason}`); return 2; };
  if (argv.length !== 0) return refuse(`unexpected argument "${argv[0]}" (${USAGE})`);
  if (process.platform !== 'win32') return refuse('lane C10 runs on the Windows desktop only');

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  const m = {};
  let stateBefore;
  let tools;
  let b10;
  const refs = {};
  try {
    const app = (p) => import(pathToFileURL(path.join(APP_DIR, p)).href);
    if (!fs.existsSync(path.join(APP_DIR, 'node_modules', 'ajv', 'package.json'))) {
      throw new Error('apps/krate-demo/node_modules is not installed (run npm ci there first)');
    }
    ({ notificationState: m.notificationState } = await app('src/capture/win32-query.ts'));
    ({ productionSeams: m.productionSeams } = await app('src/capture/seams.ts'));
    ({ locateTools: m.locateTools } = await app('src/capture/ffmpeg-recorder.ts'));
    ({ readCaptureRecord: m.readCaptureRecord } = await app('src/capture/record.ts'));
    ({ resolveConfiguration: m.resolveConfiguration } = await app('src/capture/configuration.ts'));
    ({ readExecutionLog: m.readExecutionLog, compareDeterministicViews: m.compareDeterministicViews,
      deterministicViewExclusions: m.deterministicViewExclusions } = await app('src/engine/execution-log.ts'));
    ({ readRunRecord: m.readRunRecord, parseRunEvent: m.parseRunEvent } = await app('src/engine/jobs.ts'));
    ({ readRunConfiguration: m.readRunConfiguration } = await app('src/engine/run-configuration.ts'));

    stateBefore = await m.notificationState(m.productionSeams.runTool, { ...process.env });
    if (stateBefore === 'QUNS_NOT_PRESENT') throw new Error('desktop locked or not present (notification state QUNS_NOT_PRESENT)');
    if (stateBefore === 'unknown') throw new Error('the notification state query failed (unknown): the desktop is not known to be unlocked');
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    const located = m.locateTools({ ...process.env }, fs.existsSync);
    if ('missing' in located) throw new Error(`FFmpeg missing: ${located.missing}`);
    tools = located;
    b10 = requireLaneB10ForHead();
    m.hostExe = abs(b10.binaries.krateDemoHost.path);

    for (const [key, p] of Object.entries(PROJECTS)) {
      const bundle = bundleOf(b10.binaries[p.b10Key].path);
      for (const [label, file] of [[`${key} bundle`, bundle], [`${key} reference demo.json`, abs(`${p.reference}/demo.json`)],
        [`${key} reference run-configuration.json`, abs(`${p.reference}/run-configuration.json`)],
        [`${key} sidecar`, abs(p.sidecar)]]) {
        if (!fs.existsSync(file)) throw new Error(`${label} missing: ${slash(file)}`);
      }
      const cfg = await m.readRunConfiguration(abs(p.reference));
      if (!cfg.ok) throw new Error(`${slash(cfg.path)}: ${cfg.reason}${cfg.pointer === undefined ? '' : ` at ${cfg.pointer || '/'}`}: ${cfg.message}`);
      let demo;
      try {
        demo = JSON.parse(fs.readFileSync(abs(`${p.reference}/demo.json`), 'utf8'));
      } catch (err) {
        throw new Error(`${p.reference}/demo.json: not JSON (${errText(err)})`);
      }
      const ids = Array.isArray(demo?.segments) ? demo.segments.map((s) => s?.id) : [];
      if (ids.length < 2 || ids.some((id) => typeof id !== 'string')) {
        throw new Error(`${p.reference}/demo.json: fewer than two segments with an id (SC-003 re-runs segment 2)`);
      }
      refs[key] = { bundle, configuration: cfg.configuration, segmentIds: ids };
    }
    for (const [label, file] of [['null.mjs', abs(NULL_SCRIPT)], ['lane-c9-takes.json', abs(C9_TAKES)]]) {
      if (!fs.existsSync(file)) throw new Error(`${label} missing: ${slash(file)}`);
    }
    // FR-064: the update-state seed of lane C9, member for member.
    const c9 = JSON.parse(fs.readFileSync(abs(C9_TAKES), 'utf8'));
    const c9Seeds = (Array.isArray(c9?.plugins) ? c9.plugins : []).find((p) => p?.key === 'profundum')?.seeds;
    if (!Array.isArray(c9Seeds) || c9Seeds.length === 0) throw new Error(`${C9_TAKES}: no Profundum seeds entry`);
    const held = (refs.profundum.configuration.seeds ?? []).map(canonical);
    const lacking = c9Seeds.filter((s) => !held.includes(canonical(s)));
    if (lacking.length > 0) {
      throw new Error(`${PROJECTS.profundum.reference}/run-configuration.json lacks the update-state seed member for member `
        + `(FR-064): ${lacking.map((s) => JSON.stringify(s)).join(', ')}`);
    }
    refs.seedPaths = c9Seeds.map((s) => s.relativePath);
    refs.quitGraceMs = m.resolveConfiguration(refs.profundum.configuration.capture).quitGraceMs;
    if (!Number.isInteger(refs.quitGraceMs)) throw new Error('quitGraceMs could not be resolved from the Profundum capture configuration');
  } catch (err) {
    return refuse(errText(err));
  }

  // ---- the lane's own records and scratch (replaced) ----------------------------------------------------------------
  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  for (const d of [PROJECTS.profundum.dir, PROJECTS.fixture.dir, MEDIA_DIR, LOG_DIR, METADATA_TMP]) fs.rmSync(d, { recursive: true, force: true });
  fs.mkdirSync(WORK, { recursive: true });
  let base = null;
  try {
    base = phaseBase();
  } catch {
    base = null;
  }
  const record = {
    script: SCRIPT, command: `node ${SCRIPT}`, task: 'T042 (lane C10; plan §10.2)', startedAt: new Date().toISOString(),
    head: headCommit(), phaseBase: base,
    environment: { windows: `${os.type()} ${os.release()}`, node: process.version, tmpdir: slash(os.tmpdir()),
      ffmpeg: slash(tools.ffmpeg), ffprobe: slash(tools.ffprobe), work: WORK },
    binaries: { krateDemoHost: rel(m.hostExe), profundumBundle: rel(refs.profundum.bundle), fixtureBundle: rel(refs.fixture.bundle),
      laneB10: Object.fromEntries(Object.entries(b10.binaries).map(([k, v]) => [k, { path: v.path, sha256: v.sha256 }])) },
    notificationStateAtStart: stateBefore, quitGraceMs: refs.quitGraceMs, setup: {}, runs: [], checks: [],
  };
  const check = (id, sc, title, pass, detail) => {
    record.checks.push({ id, sc, title, pass, detail });
    console.log(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}`);
  };
  const notRun = (id, sc, title, why) => check(id, sc, title, false, { notRun: why });
  const runSummary = (r) => ({ label: r.label, project: r.project, group: r.group, ordinal: r.ordinal, pid: r.pid,
    args: r.args, exit: r.exit, timedOut: r.timedOut, runId: r.runId, state: r.record?.state ?? null,
    exitCode: r.record?.exitCode ?? null, segments: r.segments.map(({ logObject, ...s }) => s), hostSessions: r.hostSessions,
    sessionsObserved: r.sessionsObserved, problems: r.problems, logTail: r.logTail });
  const collected = [];   // every collected run, for steps (7) to (9)

  // A refusal by a reader is exit 2 naming the file (plan §10.2 "Version first"); everything recorded so far is kept.
  const refuseLate = (err) => {
    record.refused = errText(err);
    record.finishedAt = new Date().toISOString();
    record.pass = false;
    record.lastLine = `lane-c10: refused: ${record.refused}`;
    writeJson(`${OUT}/result.json`, record);
    console.log(record.lastLine);
    return 2;
  };

  try {
    // ---- (1) listing before -----------------------------------------------------------------------------------------
    const listingBefore = `${OUT}/listing-before.json`;
    const listingAfter = `${OUT}/listing-after.json`;
    const lb = listing(listingBefore);
    record.listingBefore = { code: lb.code, error: lb.error };

    // ---- (2), (3) the two projects: init, inputs, metadata, validate, complete runs --------------------------------
    const ready = {};
    const metadataRows = [];
    for (const key of ['profundum', 'fixture']) {
      const p = PROJECTS[key];
      const steps = [];
      const ok = async (name, args, env) => {
        const r = await runCommand(`${key}-${name}`, args, env);
        steps.push({ name, ...r });
        return r.code === 0;
      };
      let good = await ok('init', ['init', p.dir, '--module', refs[key].bundle]);
      if (good) {
        for (const f of ['demo.json', 'run-configuration.json']) fs.copyFileSync(abs(`${p.reference}/${f}`), path.join(p.dir, f));
        steps.push({ name: 'copy', files: ['demo.json', 'run-configuration.json'], from: p.reference });
        fs.mkdirSync(METADATA_TMP, { recursive: true });
        const temp = path.resolve(METADATA_TMP);
        const before = new Set(listDir(os.tmpdir()));
        good = await ok('metadata', ['metadata', p.dir, '--host', m.hostExe, '--sidecar', abs(p.sidecar)],
          { ...process.env, TEMP: temp, TMP: temp });
        metadataRows.push(metadataRow(key, steps.at(-1),
          listDir(os.tmpdir()).filter((n) => n.startsWith(METADATA_PREFIX) && !before.has(n))));
      }
      if (good) good = await ok('validate', ['validate', p.dir]);
      record.setup[key] = steps;
      ready[key] = good;
      check(`setup.${key}`, key === 'profundum' ? 'SC-001' : 'SC-019',
        `${key} project: init, reference inputs, metadata and validate exit 0`, good,
        { steps: steps.map((s) => ({ name: s.name, code: s.code ?? null, logTail: s.logTail ?? null })) });

      const full = [];
      if (good) {
        for (let n = 1; n <= p.fullRuns; ++n) {
          const st = await driveRun(m, `${key}-full-${n}`, p.dir, []);
          const run = collectRun(m, st, key, 'full', n);
          full.push(run);
          collected.push(run);
        }
      }
      const sc = key === 'profundum' ? 'SC-001' : 'SC-019';
      const id = key === 'profundum' ? 'sc001.runs' : 'sc019.runs';
      if (!good) notRun(id, sc, `${p.fullRuns} complete ${key} runs`, 'the project setup failed');
      else {
        const rows = full.map((r) => ({ label: r.label, ...runCompleted(r, refs[key].segmentIds, refs[key].configuration.retries) }));
        const retriedCount = rows.reduce((n, r) => n + r.retried.length, 0);
        check(id, sc, `${p.fullRuns} complete ${key} runs: exit 0, every segment's kept take completed (${retriedCount} retried)`,
          rows.length === p.fullRuns && rows.every((r) => r.pass), { runs: rows });
      }
    }

    // ---- (4) segment 2 alone in each project (SC-003) ---------------------------------------------------------------
    for (const key of ['fixture', 'profundum']) {
      const id = `sc003.${key}.run`;
      const seg2 = refs[key].segmentIds[1];
      if (!ready[key]) {
        notRun(id, 'SC-003', `${key}: run --segment ${seg2}`, 'the project setup failed');
        continue;
      }
      const st = await driveRun(m, `${key}-segment`, PROJECTS[key].dir, ['--segment', seg2]);
      const run = collectRun(m, st, key, 'segment', 1);
      collected.push(run);
      const c = runCompleted(run, [seg2], refs[key].configuration.retries);
      const ran = run.segments.filter((s) => s.attempts.length > 0).map((s) => s.segmentId);
      check(id, 'SC-003', `${key}: run --segment ${seg2} exits 0 with only that segment run, completed`,
        c.pass && ran.length === 1 && ran[0] === seg2, { why: c.why, retried: c.retried, ran });
    }

    // ---- (5) pause, continue and abort through stdin (SC-020) -------------------------------------------------------
    const paIds = [['sc020.sequence', 'pause at the second take, continue at paused, abort at the next take; a continued event'],
      ['sc020.pausePanic', `transport.panic within ${PANIC_BAR_MS} ms of the pause write`],
      ['sc020.abortPanic', `transport.panic within ${PANIC_BAR_MS} ms of the abort write`],
      ['sc020.abortStop', `after abort, every recorder exited and the loop stopped within quitGraceMs + ${STOP_EXTRA_MS} ms`],
      ['sc020.notes', '0 sounding notes after each cleanup (stop summary releasedNotes empty; lastPanicReleased recorded)'],
      ['sc020.exit', 'the run exits 5 with its record aborted']];
    if (!ready.profundum) {
      for (const [id, title] of paIds) notRun(id, 'SC-020', title, 'the Profundum project setup failed');
    } else {
      const before = processesOrError();
      const beforeKeys = new Set((before.list ?? []).map(procKey));
      const pa = { phase: 'wait_second_take', takeStarts: 0, pauseMs: null, continueMs: null, abortMs: null,
        recorders: [], recorderListError: null };
      const st = await driveRun(m, 'profundum-pause-abort', PROJECTS.profundum.dir, [], {
        keepStdin: true, watchProtocol: true,
        onEvent: (ev, ctl) => {
          if (ev.type === 'take_started') {
            pa.takeStarts += 1;
            if (pa.phase === 'wait_second_take' && pa.takeStarts === 2) {
              pa.pauseMs = ctl.write('pause');
              pa.phase = 'wait_paused';
            } else if (pa.phase === 'wait_next_take') {
              const now = processesOrError();
              pa.recorderListError = now.error;
              pa.recorders = (now.list ?? []).filter((p) => p.name.toLowerCase() === 'ffmpeg.exe' && !beforeKeys.has(procKey(p)));
              for (const p of pa.recorders) ctl.watchPid(p.pid);
              pa.abortMs = ctl.write('abort');
              ctl.endStdin();
              pa.phase = 'done';
            }
          } else if (ev.type === 'paused' && pa.phase === 'wait_paused') {
            pa.continueMs = ctl.write('continue');
            pa.phase = 'wait_next_take';
          }
        },
      });
      const run = collectRun(m, st, 'profundum', 'pause-abort', 1);
      collected.push(run);

      const rel0 = (ms) => (ms === null ? null : round(ms - st.t0));
      const after = (ms, pred) => st.protocolLines.filter((l) => ms !== null && l.ms >= ms && pred(l)).sort((a, b) => a.seq - b.seq)[0] ?? null;
      const panicAfter = (ms) => after(ms, (l) => l.kind === 'request' && l.method === 'transport.panic');
      const clearAfter = (ms) => after(ms, (l) => l.kind === 'request' && l.method === 'schedule.clear');
      const stopAfter = (ms) => after(ms, (l) => l.kind === 'response' && l.method === 'process.stop');
      const types = st.events.map((e) => e.event.type);
      const sequenceOk = pa.pauseMs !== null && pa.continueMs !== null && pa.abortMs !== null && types.includes('paused')
        && types.includes('continued');
      check('sc020.sequence', 'SC-020', paIds[0][1], sequenceOk,
        { phase: pa.phase, takeStarts: pa.takeStarts, events: types, hookErrors: st.hookErrors });

      const pausePanic = panicAfter(pa.pauseMs);
      const abortPanic = panicAfter(pa.abortMs);
      const pauseStop = stopAfter(pa.pauseMs);
      const abortStop = stopAfter(pa.abortMs);
      const latency = (line, ms) => (line === null || ms === null ? null : round(line.ms - ms));
      const pausePanicMs = latency(pausePanic, pa.pauseMs);
      const abortPanicMs = latency(abortPanic, pa.abortMs);
      check('sc020.pausePanic', 'SC-020', `${paIds[1][1]} (${pausePanicMs ?? 'none'} ms)`,
        pausePanicMs !== null && pausePanicMs <= PANIC_BAR_MS, { pausePanicMs, protocolLogs: [...st.protocol.keys()].map(slash) });
      check('sc020.abortPanic', 'SC-020', `${paIds[2][1]} (${abortPanicMs ?? 'none'} ms)`,
        abortPanicMs !== null && abortPanicMs <= PANIC_BAR_MS, { abortPanicMs });

      const stopBar = refs.quitGraceMs + STOP_EXTRA_MS;
      const loopStopMs = latency(abortStop, pa.abortMs);
      const recorderRows = pa.recorders.map((p) => {
        const w = st.pids.get(p.pid);
        return { ...p, exitedAfterAbortMs: w?.exitedMs == null || pa.abortMs === null ? null : round(w.exitedMs - pa.abortMs) };
      });
      check('sc020.abortStop', 'SC-020', `${paIds[3][1]} (loop ${loopStopMs ?? 'n/a'} ms, recorders `
        + `${recorderRows.map((r) => r.exitedAfterAbortMs ?? 'alive').join(', ') || 'none found'}; bar ${stopBar} ms)`,
        loopStopMs !== null && loopStopMs <= stopBar && recorderRows.length > 0
          && recorderRows.every((r) => r.exitedAfterAbortMs !== null && r.exitedAfterAbortMs <= stopBar),
        { loopStopMs, recorders: recorderRows, recorderListError: pa.recorderListError, barMs: stopBar });

      const released = (line) => (line === null ? null : Array.isArray(line.result?.releasedNotes) ? line.result.releasedNotes : null);
      const lastPanic = run.hostSessions.map((h) => ({ number: h.number, lastPanicReleased: h.lastPanicReleased }));
      const notesOk = released(pauseStop) !== null && released(pauseStop).length === 0 && released(abortStop) !== null
        && released(abortStop).length === 0 && lastPanic.length > 0 && lastPanic.every((h) => Array.isArray(h.lastPanicReleased));
      check('sc020.notes', 'SC-020', paIds[4][1], notesOk,
        { pauseStopReleased: released(pauseStop), abortStopReleased: released(abortStop), sessions: lastPanic });
      check('sc020.exit', 'SC-020', `${paIds[5][1]} (exit ${st.exit.code}, record ${run.record?.state ?? 'none'})`,
        st.exit.code === 5 && run.record?.state === 'aborted' && run.record?.exitCode === 5,
        { exit: st.exit, state: run.record?.state ?? null, exitCode: run.record?.exitCode ?? null });

      writeJson(`${OUT}/pause-abort.json`, {
        run: st.label, runId: st.runId, pid: st.pid, timeBase: 'ms since the run was spawned (lane clock)',
        writes: st.writes.map((w) => ({ line: w.line, at: w.at, ms: rel0(w.ms) })),
        events: st.events.map((e) => ({ type: e.event.type, seq: e.event.seq, attemptId: e.event.attemptId ?? null,
          segmentId: e.event.segmentId ?? null, eventAt: e.event.at, seenAt: e.at, ms: rel0(e.ms) })),
        protocol: st.protocolLines.map((l) => ({ seq: l.seq, file: l.file, kind: l.kind, method: l.method, id: l.id,
          seenAt: l.at, ms: rel0(l.ms), released: l.method === 'transport.panic' ? (l.result?.released ?? null)
            : l.method === 'process.stop' ? (l.result?.releasedNotes ?? null) : undefined })),
        pause: { writeMs: rel0(pa.pauseMs), scheduleClear: rel0(clearAfter(pa.pauseMs)?.ms ?? null),
          panic: rel0(pausePanic?.ms ?? null), panicAfterWriteMs: pausePanicMs, loopStop: rel0(pauseStop?.ms ?? null),
          stopReleasedNotes: released(pauseStop) },
        continue: { writeMs: rel0(pa.continueMs) },
        abort: { writeMs: rel0(pa.abortMs), scheduleClear: rel0(clearAfter(pa.abortMs)?.ms ?? null),
          panic: rel0(abortPanic?.ms ?? null), panicAfterWriteMs: abortPanicMs, loopStop: rel0(abortStop?.ms ?? null),
          loopStopAfterWriteMs: loopStopMs, stopReleasedNotes: released(abortStop), recorders: recorderRows },
        quitGraceMs: refs.quitGraceMs, bars: { panicMs: PANIC_BAR_MS, stopMs: stopBar },
        lastPanicReleased: lastPanic, exit: st.exit,
        note: 'each protocol line is timed when the lane first saw it (polled every 10 ms; the protocol log carries no time), '
          + 'so a measured latency can only be longer than the real one',
      });
    }

    // ---- (6) hard kill, then --resume (SC-011) -----------------------------------------------------------------------
    if (!ready.profundum) {
      notRun('sc011.hardKill', 'SC-011', 'no krate_demo_host.exe or ffmpeg.exe of the killed run within 5 s', 'the Profundum project setup failed');
      notRun('sc011.resume', 'SC-011', 'run --resume after the kill exits 0, record completed', 'the Profundum project setup failed');
    } else {
      const before = processesOrError();
      const beforeKeys = new Set((before.list ?? []).map(procKey));
      const hk = { takeMs: null, killMs: null, kill: null, take: null };
      const st = await driveRun(m, 'profundum-hard-kill', PROJECTS.profundum.dir, [], {
        onEvent: (ev, ctl) => {
          if (ev.type !== 'take_started' || hk.takeMs !== null) return;
          hk.takeMs = performance.now();
          hk.take = { attemptId: ev.attemptId, takeId: ev.takeId };
          setTimeout(() => {
            if (!ctl.alive()) return;   // the run ended first: never signal a pid that may have been reused
            hk.killMs = performance.now();
            const r = spawnSync('taskkill', ['/F', '/PID', String(ctl.pid)], { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });
            hk.kill = { command: `taskkill /F /PID ${ctl.pid}`, code: r.status, output: tailLines(`${r.stdout ?? ''}${r.stderr ?? ''}`, 3) };
          }, KILL_AFTER_TAKE_MS);
        },
      });
      const atKill = processesOrError();
      let after = { list: null, error: 'no kill was made' };
      if (hk.killMs !== null) {
        await delay(Math.max(0, hk.killMs + KILL_CHECK_MS - performance.now()));
        after = processesOrError();
      }
      const fromRun = (list) => (list ?? []).filter((p) => !beforeKeys.has(procKey(p)));
      const remaining = fromRun(after.list);
      const leftSessions = [...st.sessions.values()].filter((s) => s.ours && fs.existsSync(s.dir));
      check('sc011.hardKill', 'SC-011', `no krate_demo_host.exe or ffmpeg.exe of the killed run ${KILL_CHECK_MS} ms after `
        + `taskkill /F (${remaining.length} left)`,
        hk.killMs !== null && hk.kill?.code === 0 && before.error === null && after.error === null && remaining.length === 0,
        { remaining, errors: [before.error, atKill.error, after.error].filter(Boolean) });

      const resume = await driveRun(m, 'profundum-resume', PROJECTS.profundum.dir, ['--resume']);
      const resumed = collectRun(m, resume, 'profundum', 'resume', 1);
      collected.push(resumed);
      let killedRecord = null;
      let killedState = null;
      if (st.runDir !== null) {
        killedRecord = collectRun(m, st, 'profundum', 'hard-kill', 1);
        collected.push(killedRecord);
        killedState = killedRecord.record?.state ?? null;
      }
      check('sc011.resume', 'SC-011', `run --resume after the kill exits 0 with its record completed (exit ${resume.exit.code}, `
        + `record ${resumed.record?.state ?? 'none'})`,
        resume.exit.code === 0 && !resume.timedOut && resumed.record?.state === 'completed',
        { exit: resume.exit, state: resumed.record?.state ?? null, killedRunStateAfterRecovery: killedState });

      // The killed run's session directories outlive it (its adapter died): recorded, then removed (marker checked).
      const removed = [];
      for (const s of leftSessions) {
        if (s.marker?.adapterPid === st.pid) {
          fs.rmSync(s.dir, { recursive: true, force: true });
          removed.push(s.dir);
        }
      }
      writeJson(`${OUT}/hard-kill.json`, {
        run: st.label, runId: st.runId, pid: st.pid, take: hk.take,
        takeStartedMs: hk.takeMs === null ? null : round(hk.takeMs - st.t0),
        killMs: hk.killMs === null ? null : round(hk.killMs - st.t0), kill: hk.kill, exit: st.exit,
        processesBefore: before, processesAtKill: { list: fromRun(atKill.list), error: atKill.error },
        processesAfter: { atMsAfterKill: KILL_CHECK_MS, list: after.list, error: after.error }, remaining,
        sessionDirsLeftByTheKill: leftSessions.map((s) => s.dir), sessionDirsRemovedByTheLane: removed.map(slash),
        killedRunStateAfterRecovery: killedState, resume: { label: resume.label, runId: resume.runId, exit: resume.exit,
          state: resumed.record?.state ?? null },
      });
    }

    // ---- (7) listing after, seeds, session directories (SC-016) ----------------------------------------------------
    const la = listing(listingAfter);
    record.listingAfter = { code: la.code, error: la.error };
    const cmp = compareListings(listingBefore, listingAfter);
    check('sc016.listings', 'SC-016', 'system-listing.mjs --compare prints identical', lb.code === 0 && la.code === 0 && cmp.identical,
      { identical: cmp.identical, lines: cmp.lines });

    const sessionRows = collected.flatMap((r) => r.hostSessions.map((h) => ({ run: r.label, project: r.project, number: h.number,
      outcome: h.outcome, seeds: h.seeds })));
    const withRecord = sessionRows.filter((s) => Array.isArray(s.seeds));
    const seedsChanged = withRecord.filter((s) => s.seeds.some((x) => !(typeof x.sha256Before === 'string' && x.sha256Before === x.sha256After)));
    check('sc016.seeds', 'SC-016', `every host-session record's seeds unchanged (sha256Before == sha256After; ${withRecord.length} sessions)`,
      withRecord.length > 0 && seedsChanged.length === 0, { changed: seedsChanged, withoutRecord: sessionRows.filter((s) => !Array.isArray(s.seeds)) });
    const profundumSessions = withRecord.filter((s) => s.project === 'profundum');
    const unseeded = profundumSessions.filter((s) => !refs.seedPaths.every((p) => s.seeds.some((x) => x.relativePath === p)));
    check('sc016.profundumSeeded', 'SC-016', `every Profundum session seeded with ${refs.seedPaths.join(', ')} (${profundumSessions.length} sessions)`,
      profundumSessions.length > 0 && unseeded.length === 0, { unseeded });

    // The `metadata` commands' own sessions: their directories under the lane's temporary directory, their seeds.
    const metadataBad = metadataRows.filter((r) => r.workDir === null || !isInside(r.workDir, path.resolve(METADATA_TMP))
      || r.strayInTmpdir.length > 0);
    check('sc016.metadataPaths', 'SC-016', `every metadata work directory lies under ${METADATA_TMP}, none in os.tmpdir()`,
      metadataRows.length === 2 && metadataBad.length === 0, { rows: metadataRows });
    const metadataSeeds = metadataRows.flatMap((r) => r.sessions.map((s) => ({ project: r.project, ...s })));
    const metadataSeedsBad = metadataSeeds.filter((s) => s.schemaVersion !== 1 || !Array.isArray(s.seeds)
      || s.seeds.some((x) => !(typeof x.sha256Before === 'string' && x.sha256Before === x.sha256After))
      || (s.project === 'profundum' && !refs.seedPaths.every((p) => s.seeds.some((x) => x.relativePath === p))));
    check('sc016.metadataSeeds', 'SC-016', `every metadata host session: seeds unchanged, each Profundum one seeded (${metadataSeeds.length} sessions)`,
      metadataSeeds.some((s) => s.project === 'profundum') && metadataSeedsBad.length === 0, { bad: metadataSeedsBad });

    const dirRows = collected.map((r) => ({ run: r.label,
      recordSessions: r.hostSessions.length, observed: r.sessionsObserved.length,
      dirs: r.sessionsObserved.map((s) => ({ dir: s.dir, underTmpdir: s.underTmpdir, markerPresent: s.markerPresent,
        existsAfterRun: s.existsAfterRun ?? null })) }));
    const dirsOk = dirRows.length > 0 && dirRows.every((r) => r.observed >= r.recordSessions && r.observed > 0
      && r.dirs.every((d) => d.underTmpdir && d.markerPresent));
    check('sc016.sessionDirs', 'SC-016', 'every session directory of every run under os.tmpdir() with its marker present',
      dirsOk, { runs: dirRows });

    // Every path a run record names lies inside its project directory (SC-016 "Every written path").
    const outside = [];
    for (const r of collected) {
      const dir = PROJECTS[r.project].dir;
      const paths = [r.runDir, ...r.segments.flatMap((s) => s.attempts.flatMap((a) => [a.dir, a.logPath])),
        ...r.hostSessions.flatMap((h) => [h.recordDir && path.resolve(dir, h.recordDir), h.protocolLog, h.hostLog, ...h.wavPaths])];
      for (const p of paths.filter((x) => typeof x === 'string')) if (!isInside(p, dir)) outside.push({ run: r.label, path: slash(p) });
    }
    check('sc016.paths', 'SC-016', 'every path the run records name lies inside the lane\'s project directory', outside.length === 0, { outside });
    writeJson(`${OUT}/sessions.json`, { tmpdir: slash(os.tmpdir()), runs: dirRows, sessions: sessionRows, metadata: metadataRows });

    // ---- (8) the null (null.mjs) -------------------------------------------------------------------------------------
    const takeRuns = collected.filter((r) => r.group === 'full' || r.group === 'segment');
    writeJson(`${OUT}/takes.json`, { format: TAKES_FORMAT, version: 1,
      runs: takeRuns.map((r) => ({ label: r.label, project: r.project, group: r.group, ordinal: r.ordinal,
        segments: r.segments.filter((s) => s.log !== null && s.wav !== null).map((s) => ({ segmentId: s.segmentId,
          segmentIndex: s.segmentIndex, log: s.log, wav: s.wav, wavSha256: s.wavSha256 })) })) });
    const nul = spawnSync(process.execPath, [abs(NULL_SCRIPT)], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true,
      timeout: COMMAND_GUARD_MS, maxBuffer: 64 << 20 });
    fs.writeFileSync(`${LOG_DIR}/null.log`, `${nul.stdout ?? ''}${nul.stderr ?? ''}`);
    record.null = { command: `node ${NULL_SCRIPT}`, exit: nul.status, error: nul.error?.message ?? null,
      lastLines: tailLines(`${nul.stdout ?? ''}${nul.stderr ?? ''}`, 8) };
    let nullRecord = null;
    try {
      nullRecord = JSON.parse(fs.readFileSync(abs(`${OUT}/null.json`), 'utf8'));
    } catch {
      nullRecord = null;
    }
    if (nul.status === 2) throw new LaneRefusal(`${NULL_SCRIPT} refused: ${nullRecord?.refused ?? record.null.lastLines.join(' | ')}`);
    const nullCheck = (id, key, title) => {
      const s = nullRecord?.summary?.[key];
      check(id, key.split(' ')[0], `${title} (${s ? `${s.passed}/${s.comparisons}` : 'no result'})`, s?.pass === true,
        { summary: s ?? null, nullExit: nul.status });
    };
    nullCheck('sc001.null', 'SC-001 profundum', 'Profundum, every segment, the 10 run pairs null <= -80 dB with every rms(a) >= -60 dBFS');
    nullCheck('sc019.null', 'SC-019 fixture', 'fixture, every segment, the 3 run pairs null <= -80 dB with every rms(a) >= -60 dBFS');
    nullCheck('sc003.fixture.null', 'SC-003 fixture', 'fixture segment 2 alone nulls <= -80 dB against every complete run');
    nullCheck('sc003.profundum.null', 'SC-003 profundum', 'Profundum segment 2 alone nulls <= -80 dB against every complete run');

    // ---- (9) the deterministic views (DS12, FR-076) -------------------------------------------------------------------
    const views = [];
    const compareLogs = (sc, project, segmentId, ra, sa, rb, sb) => {
      const r = m.compareDeterministicViews(sa.logObject, sb.logObject);
      views.push({ sc, project, segmentId, a: ra.label, b: rb.label, equal: r.equal, pointer: r.equal ? null : r.pointer });
      return r.equal;
    };
    const viewCheck = (id, sc, project, title, kind) => {
      const full = collected.filter((r) => r.project === project && r.group === 'full');
      const start = views.length;
      const problems = [];
      if (kind === 'pairs') {
        if (full.length !== PROJECTS[project].fullRuns) problems.push(`${full.length} complete runs collected`);
        for (const segId of refs[project].segmentIds) {
          for (let i = 0; i < full.length; ++i) {
            for (let j = i + 1; j < full.length; ++j) {
              const sa = full[i].segments.find((s) => s.segmentId === segId && s.logObject);
              const sb = full[j].segments.find((s) => s.segmentId === segId && s.logObject);
              if (!sa || !sb) problems.push(`${segId}: no log in ${sa ? full[j].label : full[i].label}`);
              else compareLogs(sc, project, segId, full[i], sa, full[j], sb);
            }
          }
        }
      } else {
        const rr = collected.find((r) => r.project === project && r.group === 'segment');
        const sb = rr?.segments.find((s) => s.logObject) ?? null;
        if (!sb) problems.push('no --segment re-run log');
        else {
          for (const rf of full) {
            const sa = rf.segments.find((s) => s.segmentId === sb.segmentId && s.logObject);
            if (!sa) problems.push(`${rf.label}: no ${sb.segmentId} log`);
            else compareLogs(sc, project, sb.segmentId, rf, sa, rr, sb);
          }
        }
      }
      const mine = views.slice(start);
      const differing = mine.filter((v) => !v.equal);
      check(id, sc, `${title} (${mine.length - differing.length}/${mine.length} equal${differing.length > 0
        ? `; first differing member ${differing[0].pointer} in ${differing[0].a} vs ${differing[0].b}` : ''})`,
      problems.length === 0 && mine.length > 0 && differing.length === 0, { problems, differing });
    };
    viewCheck('sc001.views', 'SC-001', 'profundum', 'the deterministic views of the 5 Profundum logs of each segment are equal', 'pairs');
    viewCheck('sc019.views', 'SC-019', 'fixture', 'the deterministic views of the 3 fixture logs of each segment are equal', 'pairs');
    viewCheck('sc003.fixture.view', 'SC-003', 'fixture', 'the fixture re-run\'s view equals segment 2\'s in every complete run', 'rerun');
    viewCheck('sc003.profundum.view', 'SC-003', 'profundum', 'the Profundum re-run\'s view equals segment 2\'s in every complete run', 'rerun');
    writeJson(`${OUT}/deterministic-views.json`, { exclusions: m.deterministicViewExclusions(),
      route: 'apps/krate-demo/src/engine/execution-log.ts compareDeterministicViews on logs read by readExecutionLog',
      comparisons: views });
  } catch (err) {
    if (err instanceof LaneRefusal) {
      record.runs = collected.map(runSummary);
      return refuseLate(err);
    }
    throw err;
  }

  // ---- FR-025: the poll period, a reading ----------------------------------------------------------------------------
  const takes = pollRows.flatMap((r) => r.takes ?? []);
  const summary = { barMs: POLL_BAR_MS, takes: takes.length, gaps: takes.reduce((n, t) => n + t.questions - 1, 0),
    overBar: takes.reduce((n, t) => n + t.overBar.length, 0), maxMs: takes.reduce((x, t) => Math.max(x, t.maxMs), 0) };
  writeJson(`${OUT}/poll-period.json`, { route: POLL_SCRIPT, summary, runs: pollRows });
  record.pollPeriod = summary;
  console.log(`poll period: ${summary.gaps} gaps in ${summary.takes} takes, ${summary.overBar} over ${POLL_BAR_MS} ms, longest ${summary.maxMs} ms`);

  // ---- record -------------------------------------------------------------------------------------------------------
  record.runs = collected.map(runSummary);
  const passOf = (...prefixes) => {
    const rows = record.checks.filter((c) => prefixes.some((p) => c.id === p || c.id.startsWith(`${p}.`)));
    return rows.length > 0 && rows.every((c) => c.pass);
  };
  record.sc = {
    'SC-001': passOf('setup.profundum', 'sc001'),
    'SC-003': passOf('sc003'),
    'SC-011 (hard kill)': passOf('sc011'),
    'SC-016': passOf('sc016'),
    'SC-019': passOf('setup.fixture', 'sc019'),
    'SC-020 (real timings)': passOf('sc020'),
  };
  record.finishedAt = new Date().toISOString();
  const failed = record.checks.filter((c) => !c.pass).map((c) => c.id);
  record.pass = failed.length === 0;
  record.lastLine = record.pass
    ? `lane-c10: PASS ${record.checks.length}/${record.checks.length} checks`
    : `lane-c10: FAIL ${failed.join(', ')} (${record.checks.length - failed.length}/${record.checks.length} checks passed)`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
