// lane-c9-capture.mjs -- lane C9 of Krate Demo Phase 9: desktop capture on the real desktop (specs/krate-demo-phase9
// tasks.md T051; plan §10 row C9 (binding), §7.1 hidden table, §7.3 row capture-desktop.test.ts, §6 items 2 and 3;
// spec SC-009, SC-011, SC-012, SC-016, SC-021 (with ddagrab), "Lanes" row C9). Lane code: never a gate, never shipped.
// Run by the main loop only, unattended under the 2026-12-15 ruling, after lane B9 passed for HEAD; no agent runs it.
// Builds nothing (lane B9 builds the phase tree), installs nothing, reads no stdin, asks nothing, opens no socket and
// synthesises no input (the window and notification queries are the read-only ones of src/capture/win32-query.ts).
//
// CLI: node specs/krate-demo-phase9/evidence/lane-c9-capture.mjs        (no arguments)
//
// What the user does first (spec "Lanes" row C9): unlocks the desktop and leaves it; nothing else running; Windows
// notifications off (Do Not Disturb; the application never changes the setting); the editor opens on the primary
// monitor (FR-026); FFmpeg on PATH or in KRATE_DEMO_FFMPEG.
//
// Preconditions, in this order (tasks.md T051); a failed one ends the lane with exit 2 naming the reason, before any
// host, test, recorder or listing is launched and before anything is written:
//   1. Windows, and an unlocked desktop: the FR-025 notification state, read through the production route
//      (win32-query.ts notificationState over productionSeams.runTool, the same PowerShell route as the window
//      rectangle), is neither QUNS_NOT_PRESENT ("A screen saver is displayed, the machine is locked, or a nonactive
//      Fast User Switching session is in progress", QUERY_USER_NOTIFICATION_STATE,
//      https://learn.microsoft.com/en-us/windows/win32/api/shellapi/ne-shellapi-query_user_notification_state) nor
//      unknown (a failed query never counts as unlocked);
//   2. busyMachine() (lane-common.mjs, Phase 3's process list) is null;
//   3. FFmpeg located by the controller's own rule (ffmpeg-recorder.ts locateTools: KRATE_DEMO_FFMPEG, then PATH),
//      and `ffmpeg -hide_banner -h filter=ddagrab` prints `Filter ddagrab`;
//   4. requireLaneB9ForHead(): records/lane-b9/result.json names HEAD, passed, and each of its four binaries has on
//      disk the SHA-256 it recorded (the lane builds nothing: "run lane B9 first");
//   5. the lane's inputs exist: tests/capture-real/capture-desktop.test.ts, evidence/lane-c9-takes.json (T050), the
//      orchestrator's installed node_modules/vitest (the lane never runs npm ci), the two plugin bundles.
//
// Then (plan §10 row C9):
//   (1) the system listing before (Phase 3 / Phase 5 system-listing.mjs);
//   (2) the two hidden [.][krate-demo-host-window] cases, KrateDemoHostWindow_SlateOnComposedScreen and
//       KrateDemoHostWindow_SlateEditorClosedPending, by name (runCaseByName, one case per run) from the lane-B9 test
//       executable (SC-009); a failure stops the lane before any take (risk R1: the slate's origin);
//   (3) `npm run test:capture -- tests/capture-real/capture-desktop.test.ts` from apps/krate-demo with
//       KRATE_DEMO_CAPTURE_LANE=1, KRATE_DEMO_HOST_EXE, KRATE_DEMO_FIXTURE_VST3, KRATE_DEMO_PROFUNDUM_VST3 (lane B9's
//       binaries) and KRATE_DEMO_CAPTURE_OUT=F:/tmp/krate-demo-phase9: the per-plugin size check, SC-011's 10 takes,
//       SC-012's host-kill take and driver-kill take with ddagrab (SC-021), every Profundum session seeded; then the
//       lane's own reads of what that run wrote (new or changed files under the output only), and the ffmpeg.exe
//       processes alive after the run that were not alive before it (none may remain: SC-012 both halves, SC-021);
//   (4) the notification state read again, with Do Not Disturb on (FR-025, SC-011 last sentence);
//   (5) six PNG frames of the first completed take of each plugin under F:/tmp/krate-demo-phase9/lane-c9-png/
//       (`ffmpeg -ss <t> -i <video> -frames:v 1`, FFmpeg's input seek, https://ffmpeg.org/ffmpeg.html "-ss position"),
//       for the user's look; only their size and SHA-256 enter the record;
//   (6) the system listing after and the comparison; every sessions.json entry's directory lies under os.tmpdir() with
//       its session marker present, and every seed's sha256Before equals its sha256After (SC-016, plan §6 item 2).
//
// What the lane reads from capture-desktop.test.ts's output (KRATE_DEMO_CAPTURE_OUT, plan §7.3 row; T050): every
// capture record (a JSON file with `schemaVersion`, `takeId` and `outcome`, read through the production
// readCaptureRecord, so the version check and the schema run where it is read); `sessions.json` (an array, or
// `{ sessions: [...] }`, of `{ takeId, sessionDir, markerPresent, seeds: [{ relativePath, sha256Before, sha256After }] }`
// per host session); and every `*av-check*.json` (the AV-check numbers of SC-011). A take's plugin is read from its
// configured videoSize: the fixture 600 x 400 (apps/krate-demo/fixture-plugin/resources/editor.uidesc:23), Profundum
// 960 x 600 (plugins/profundum/resources/editor.uidesc:133), the sizes lane-c9-takes.json configures (plan §10).
//
// Records: specs/krate-demo-phase9/evidence/records/lane-c9/ (replaced by each run that passes the preconditions):
//   takes/<takeId>/capture-record.json, ffprobe.json (ffprobe -show_streams -show_format -of json,
//   https://ffmpeg.org/ffprobe.html), take-log.json (the take log's size, SHA-256 and line count per `type`: the log
//   itself holds the FFmpeg offsets and the slate position, which DS9 allows in the log, and stays under
//   F:/tmp/krate-demo-phase9/), media.json (video and WAV size and SHA-256); av-check/*.json; sessions.json;
//   hidden-cases.log; notification-state.json; listing-before.json; listing-after.json; pngs.json; result.json (pass /
//   fail per SC-009, SC-011, SC-012, SC-016 both clauses, SC-021, the seed check). No image or media file enters the repo.
//
// Last line: `lane-c9-capture: PASS <n>/<n> checks` or `lane-c9-capture: FAIL <ids> (<k>/<n> checks passed)`.
// Exit codes: 0 every check passed; 1 a check failed; 2 usage or a failed precondition (nothing launched or written).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  busyMachine, compareListings, headCommit, listing, phaseBase, RECORDS_DIR, REPO_ROOT, requireLaneB9ForHead,
  requireTool, runCaseByName, sha256File, writeJson,
} from './lane-common.mjs';
import { locateTools } from '../../../apps/krate-demo/src/capture/ffmpeg-recorder.ts';
import { readCaptureRecord } from '../../../apps/krate-demo/src/capture/record.ts';
import { productionSeams } from '../../../apps/krate-demo/src/capture/seams.ts';
import { notificationState } from '../../../apps/krate-demo/src/capture/win32-query.ts';

const SCRIPT = 'specs/krate-demo-phase9/evidence/lane-c9-capture.mjs';
const USAGE = `usage: node ${SCRIPT} (no arguments)`;
const OUT = `${RECORDS_DIR}/lane-c9`;
const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');
const DESKTOP_TEST = 'tests/capture-real/capture-desktop.test.ts';
const TAKES_FILE = 'specs/krate-demo-phase9/evidence/lane-c9-takes.json';
const VITEST_PACKAGE = path.join(APP_DIR, 'node_modules', 'vitest', 'package.json');

// The lane's media output (plan §6 item 3; tasks.md rule 2): takes, logs, videos, WAVs and PNGs stay here.
const CAPTURE_OUT = 'F:/tmp/krate-demo-phase9';
const PNG_DIR = `${CAPTURE_OUT}/lane-c9-png`;
const HIDDEN_DIR = `${CAPTURE_OUT}/lane-c9-hidden`;
const VITEST_LOG = `${CAPTURE_OUT}/lane-c9-vitest.log`;

// Plan §7.1 hidden table (SC-009), run by name, one case per run.
const HIDDEN_CASES = ['KrateDemoHostWindow_SlateOnComposedScreen', 'KrateDemoHostWindow_SlateEditorClosedPending'];

// SC-011: 5 completed takes per plugin, told apart by the configured videoSize (see the header).
const PLUGINS = [
  { key: 'fixture', width: 600, height: 400 },
  { key: 'profundum', width: 960, height: 600 },
];
const TAKES_PER_PLUGIN = 5;
const PNG_FRAMES = 6;
const EXPECTED_CODEC = 'h264';         // FR-011's encoder arguments (libx264, yuv444p), plan §7.2 capture-controller row
const EXPECTED_PIX_FMT = 'yuv444p';

// Hang guards, never timing bars.
const CASE_GUARD_MS = 10 * 60_000;
const VITEST_GUARD_MS = 110 * 60_000;  // a background Bash task dies at 2 h; run the lane detached if it nears that
const TOOL_GUARD_MS = 120_000;
const MAX_JSON_BYTES = 16 << 20;       // a capture record or a sessions.json is far smaller

const abs = (p) => path.resolve(REPO_ROOT, p);
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const slash = (p) => p.split(path.sep).join('/');
const errText = (err) => (err instanceof Error ? err.message : String(err));
const tailLines = (text, n) => text.split(/\r?\n/).filter((l) => l.trim() !== '').slice(-n);
const safeName = (s) => String(s).replace(/[^A-Za-z0-9._-]+/g, '_').slice(0, 120) || 'take';
const isObject = (v) => typeof v === 'object' && v !== null && !Array.isArray(v);

// ---- helpers ----------------------------------------------------------------------------------------------------------

// The bundle directory of a lane-B9 binary path: the path up to its first component ending in `.vst3`
// (e.g. build/krate-demo-probes/VST3/Release/Profundum.vst3/Contents/x86_64-win/Profundum.vst3 -> .../Profundum.vst3).
function bundleOf(binaryRelPath) {
  const parts = binaryRelPath.split('/');
  const i = parts.findIndex((p) => p.toLowerCase().endsWith('.vst3'));
  if (i < 0) throw new Error(`${binaryRelPath} holds no .vst3 component`);
  return abs(parts.slice(0, i + 1).join('/'));
}

// Every file under dir (recursive) as Map<absolute path, "size:mtimeMs">; a missing dir is empty.
function fileStates(dir) {
  const states = new Map();
  const walk = (d) => {
    let entries;
    try {
      entries = fs.readdirSync(d, { withFileTypes: true });
    } catch {
      return;
    }
    for (const e of entries) {
      const p = path.join(d, e.name);
      if (e.isDirectory()) walk(p);
      else if (e.isFile()) {
        const st = fs.statSync(p);
        states.set(p, `${st.size}:${st.mtimeMs}`);
      }
    }
  };
  walk(path.resolve(dir));
  return states;
}

// The files new or changed since `before` (fileStates), excluding the lane's own PNG and hidden-case folders.
function changedFiles(before, after) {
  const own = [path.resolve(PNG_DIR), path.resolve(HIDDEN_DIR), path.resolve(VITEST_LOG)].map((p) => p.toLowerCase());
  return [...after.entries()]
    .filter(([p, state]) => before.get(p) !== state)
    .map(([p]) => p)
    .filter((p) => !own.some((o) => p.toLowerCase() === o || p.toLowerCase().startsWith(`${o}${path.sep}`)))
    .sort();
}

// The ffmpeg.exe processes alive now, as [{ pid, parentPid, created }], read through CIM (Win32_Process,
// https://learn.microsoft.com/en-us/windows/win32/cimwin32prov/win32-process). Throws when the list cannot be read: an
// unreadable list never counts as "none left".
function ffmpegProcesses() {
  const script = "$ErrorActionPreference = 'Stop'; "
    + "@(Get-CimInstance Win32_Process -Filter \"Name='ffmpeg.exe'\" | ForEach-Object { [ordered]@{ "
    + "pid = [int]$_.ProcessId; parentPid = [int]$_.ParentProcessId; "
    + "created = $(if ($_.CreationDate) { $_.CreationDate.ToString('o') } else { $null }) } }) | ConvertTo-Json -Compress -AsArray";
  const r = spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-EncodedCommand', Buffer.from(script, 'utf16le').toString('base64')],
    { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });
  if (r.error || r.status !== 0) throw new Error(`ffmpeg process list unreadable: ${r.error?.message ?? (r.stderr ?? '').trim()}`);
  const text = (r.stdout ?? '').trim();
  const parsed = text === '' ? [] : JSON.parse(text);
  return Array.isArray(parsed) ? parsed : [parsed];
}

// Spawns a command with stdout and stderr to logFile; resolves { code, signal, error, timedOut, wallMs }.
function runLogged(command, { cwd, env, logFile, guardMs, shell = false, args = [] }) {
  fs.mkdirSync(path.dirname(logFile), { recursive: true });
  return new Promise((resolve) => {
    const out = fs.createWriteStream(logFile);
    const t0 = Date.now();
    const child = shell
      ? spawn(command, { cwd, env, shell: true, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] })
      : spawn(command, args, { cwd, env, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] });
    child.stdout.pipe(out, { end: false });
    child.stderr.pipe(out, { end: false });
    let timedOut = false;
    const guard = setTimeout(() => { timedOut = true; child.kill(); }, guardMs);
    let finished = false;
    const finish = (code, signal, error) => {
      if (finished) return;
      finished = true;
      clearTimeout(guard);
      out.end(() => resolve({ code, signal, error, timedOut, wallMs: Date.now() - t0 }));
    };
    child.once('error', (err) => finish(null, null, err.message));
    child.once('close', (code, signal) => finish(code, signal, null));
  });
}

// A JSON file's parsed value, or null (too large, unreadable or not JSON).
function readJsonOrNull(file) {
  try {
    if (fs.statSync(file).size > MAX_JSON_BYTES) return null;
    return JSON.parse(fs.readFileSync(file, 'utf8'));
  } catch {
    return null;
  }
}

// { exists, bytes, sha256 } of a file on disk.
function fileFacts(file) {
  if (typeof file !== 'string' || !fs.existsSync(file)) return { path: file ?? null, exists: false };
  return { path: slash(file), exists: true, bytes: fs.statSync(file).size, sha256: sha256File(file) };
}

// The take log's size, SHA-256 and line count per `type` (record.ts TakeLog: one JSON object per line).
function takeLogSummary(logPath) {
  const facts = fileFacts(logPath);
  if (!facts.exists) return { ...facts, linesByType: null, lines: 0 };
  const counts = {};
  let lines = 0;
  for (const line of fs.readFileSync(logPath, 'utf8').split(/\r?\n/)) {
    if (line.trim() === '') continue;
    lines += 1;
    let type = '(unparsed)';
    try {
      const v = JSON.parse(line);
      if (isObject(v) && typeof v.type === 'string') type = v.type;
      else type = '(no type)';
    } catch {
      // counted as unparsed
    }
    counts[type] = (counts[type] ?? 0) + 1;
  }
  return { ...facts, lines, linesByType: counts };
}

// ffprobe's streams and format of a video, or { error }.
function ffprobeJson(ffprobe, video) {
  const r = spawnSync(ffprobe, ['-v', 'error', '-show_streams', '-show_format', '-of', 'json', video],
    { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS, maxBuffer: 64 << 20 });
  if (r.error || r.status !== 0) return { error: r.error?.message ?? `exit ${r.status}: ${(r.stderr ?? '').trim()}` };
  try {
    return JSON.parse(r.stdout);
  } catch (err) {
    return { error: `unparsable ffprobe JSON: ${errText(err)}` };
  }
}

function pluginOf(record) {
  const size = record?.configuration?.videoSize;
  const p = PLUGINS.find((q) => size && size.width === q.width && size.height === q.height);
  return p ? p.key : null;
}

function sessionsOf(value) {
  if (Array.isArray(value)) return value;
  if (isObject(value) && Array.isArray(value.sessions)) return value.sessions;
  return null;
}

// dir lies inside root (case-insensitive, as Windows paths are).
function isInside(dir, root) {
  const r = path.relative(path.resolve(root).toLowerCase(), path.resolve(dir).toLowerCase());
  return r !== '' && !r.startsWith('..') && !path.isAbsolute(r);
}

// ---- main -------------------------------------------------------------------------------------------------------------

async function main(argv) {
  const refuse = (reason) => { console.log(`lane-c9-capture: refused: ${reason}`); return 2; };
  if (argv.length !== 0) return refuse(`unexpected argument "${argv[0]}" (${USAGE})`);
  if (process.platform !== 'win32') return refuse('lane C9 runs on the Windows desktop only');

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let stateBefore;
  let tools;
  let b9;
  let head;
  let hostExe;
  let testsExe;
  let fixtureBundle;
  let profundumBundle;
  try {
    stateBefore = await notificationState(productionSeams.runTool, { ...process.env });
    if (stateBefore === 'QUNS_NOT_PRESENT') throw new Error('desktop locked or not present (notification state QUNS_NOT_PRESENT)');
    if (stateBefore === 'unknown') throw new Error('the notification state query failed (unknown): the desktop is not known to be unlocked');
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    const located = locateTools({ ...process.env }, fs.existsSync);
    if ('missing' in located) throw new Error(`ffmpeg/ddagrab missing: ${located.missing}`);
    tools = located;
    requireTool('ffmpeg/ddagrab', [tools.ffmpeg, '-hide_banner', '-h', 'filter=ddagrab'], 'Filter ddagrab');
    b9 = requireLaneB9ForHead();
    head = b9.head;
    hostExe = abs(b9.binaries.krateDemoHost.path);
    testsExe = abs(b9.binaries.krateDemoHostTests.path);
    fixtureBundle = bundleOf(b9.binaries.fixture.path);
    profundumBundle = bundleOf(b9.binaries.profundum.path);
    for (const [label, p] of [['fixture bundle', fixtureBundle], ['Profundum bundle', profundumBundle],
      ['capture-desktop.test.ts', path.join(APP_DIR, DESKTOP_TEST)], ['lane-c9-takes.json', abs(TAKES_FILE)],
      ['apps/krate-demo node_modules/vitest (run npm ci there first)', VITEST_PACKAGE]]) {
      if (!fs.existsSync(p)) throw new Error(`${label} missing: ${slash(p)}`);
    }
  } catch (err) {
    return refuse(errText(err));
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });   // this lane's own record only
  fs.mkdirSync(abs(OUT), { recursive: true });
  let base = null;
  try {
    base = phaseBase();
  } catch {
    base = null;
  }
  const record = {
    script: SCRIPT,
    command: `node ${SCRIPT}`,
    task: 'T051 (lane C9; plan §10 row C9)',
    startedAt: new Date().toISOString(),
    head,
    phaseBase: base,
    environment: { windows: `${os.type()} ${os.release()}`, node: process.version, tmpdir: slash(os.tmpdir()),
      ffmpeg: slash(tools.ffmpeg), ffprobe: slash(tools.ffprobe), captureOut: CAPTURE_OUT },
    binaries: { krateDemoHost: rel(hostExe), krateDemoHostTests: rel(testsExe), fixtureBundle: rel(fixtureBundle),
      profundumBundle: rel(profundumBundle), laneB9: Object.fromEntries(Object.entries(b9.binaries)
        .map(([k, v]) => [k, { path: v.path, sha256: v.sha256 }])) },
    notificationStateAtStart: stateBefore,
    checks: [],
  };
  const check = (id, sc, title, pass, detail) => {
    record.checks.push({ id, sc, title, pass, detail });
    console.log(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}`);
  };
  const notRun = (id, sc, title, why) => check(id, sc, title, false, { notRun: why });

  // ---- (1) listing before -------------------------------------------------------------------------------------------
  const listingBefore = `${OUT}/listing-before.json`;
  const listingAfter = `${OUT}/listing-after.json`;
  const lb = listing(listingBefore);
  record.listingBefore = { code: lb.code, error: lb.error };

  // ---- (2) the hidden window cases (SC-009); a failure stops the lane before any take (R1) --------------------------
  const hidden = [];
  let hiddenLog = '';
  for (const name of HIDDEN_CASES) {
    const r = await runCaseByName(testsExe, name, {}, `${HIDDEN_DIR}/${name}.log`, { timeoutMs: CASE_GUARD_MS });
    hidden.push({ name, command: `${rel(testsExe)} "${name}"`, code: r.code, signal: r.signal, timedOut: r.timedOut,
      wallMs: r.wallMs, oneCasePassed: r.oneCasePassed, logTail: tailLines(r.log, 5) });
    hiddenLog += `===== ${name} (exit ${r.code}${r.timedOut ? ', timed out' : ''}, ${r.wallMs} ms) =====\n${r.log}\n`;
    check(`sc009.${name}`, 'SC-009', `${name} passed (one case, exit 0)`, r.oneCasePassed,
      { code: r.code, timedOut: r.timedOut, wallMs: r.wallMs });
  }
  fs.writeFileSync(abs(`${OUT}/hidden-cases.log`), hiddenLog);
  record.hiddenCases = hidden;
  const hiddenPassed = hidden.every((h) => h.oneCasePassed);

  // ---- (3) the takes ------------------------------------------------------------------------------------------------
  const takeChecks = [['sc011.vitest', 'SC-011, SC-012, SC-021'], ['sc012.noRecorderLeft', 'SC-012, SC-021'],
    ['sc011.takeCount', 'SC-011'], ['sc011.takes', 'SC-011'], ['sc011.media', 'SC-011'], ['sc011.ffprobe', 'SC-011'],
    ['sc011.avCheck', 'SC-011'], ['sc012.hostKill', 'SC-012'], ['sc016.sessions', 'SC-016'], ['seeds', 'plan §6 item 2']];
  const records = [];
  let sessions = null;
  if (!hiddenPassed) {
    for (const [id, sc] of takeChecks) notRun(id, sc, `${id} (takes)`, 'a hidden window case failed: no take runs (risk R1)');
  } else {
    fs.mkdirSync(CAPTURE_OUT, { recursive: true });
    const filesBefore = fileStates(CAPTURE_OUT);
    let ffmpegBefore = null;
    let ffmpegBeforeError = null;
    try {
      ffmpegBefore = ffmpegProcesses();
    } catch (err) {
      ffmpegBeforeError = errText(err);
    }
    const env = { ...process.env, KRATE_DEMO_CAPTURE_LANE: '1', KRATE_DEMO_HOST_EXE: hostExe,
      KRATE_DEMO_FIXTURE_VST3: fixtureBundle, KRATE_DEMO_PROFUNDUM_VST3: profundumBundle,
      KRATE_DEMO_CAPTURE_OUT: CAPTURE_OUT };
    const command = `npm run test:capture -- ${DESKTOP_TEST}`;
    console.log(`takes: ${command} (from apps/krate-demo; log ${VITEST_LOG})`);
    const vitest = await runLogged(command, { cwd: APP_DIR, env, logFile: VITEST_LOG, guardMs: VITEST_GUARD_MS, shell: true });
    const vitestText = fs.existsSync(VITEST_LOG) ? fs.readFileSync(VITEST_LOG, 'utf8') : '';
    record.vitest = { command, cwd: 'apps/krate-demo', env: { KRATE_DEMO_CAPTURE_LANE: '1', KRATE_DEMO_HOST_EXE: rel(hostExe),
      KRATE_DEMO_FIXTURE_VST3: rel(fixtureBundle), KRATE_DEMO_PROFUNDUM_VST3: rel(profundumBundle),
      KRATE_DEMO_CAPTURE_OUT: CAPTURE_OUT }, ...vitest, log: fileFacts(path.resolve(VITEST_LOG)), logTail: tailLines(vitestText, 30) };
    check('sc011.vitest', 'SC-011, SC-012, SC-021', `${DESKTOP_TEST} passed (exit 0)`, vitest.code === 0 && !vitest.timedOut,
      { code: vitest.code, timedOut: vitest.timedOut, wallMs: vitest.wallMs });

    // No recorder left: every ffmpeg.exe alive now that was not alive before the run (SC-012 both halves, SC-021).
    let ffmpegAfter = null;
    let ffmpegAfterError = null;
    try {
      ffmpegAfter = ffmpegProcesses();
    } catch (err) {
      ffmpegAfterError = errText(err);
    }
    const beforePids = new Set((ffmpegBefore ?? []).map((p) => p.pid));
    const left = (ffmpegAfter ?? []).filter((p) => !beforePids.has(p.pid));
    check('sc012.noRecorderLeft', 'SC-012, SC-021',
      'no ffmpeg.exe started during the takes is alive after them (host-kill take and driver-kill take with ddagrab)',
      ffmpegBeforeError === null && ffmpegAfterError === null && left.length === 0,
      { before: ffmpegBefore, after: ffmpegAfter, left, errors: [ffmpegBeforeError, ffmpegAfterError].filter(Boolean) });

    // What the run wrote: new or changed files under the output only.
    const written = changedFiles(filesBefore, fileStates(CAPTURE_OUT));
    record.outputFiles = written.length;
    const recordErrors = [];
    for (const file of written.filter((f) => f.toLowerCase().endsWith('.json'))) {
      const v = readJsonOrNull(file);
      if (!isObject(v) || !('schemaVersion' in v) || typeof v.takeId !== 'string' || typeof v.outcome !== 'string') continue;
      try {
        const r = readCaptureRecord(file);
        records.push({ file, record: r, mtimeMs: fs.statSync(file).mtimeMs });
      } catch (err) {
        recordErrors.push(`${slash(file)}: ${errText(err)}`);
      }
    }
    const sessionFiles = written.filter((f) => path.basename(f).toLowerCase() === 'sessions.json');
    const avFiles = written.filter((f) => /av-check/i.test(path.basename(f)) && f.toLowerCase().endsWith('.json'));

    // Per take: the record, ffprobe JSON, the take log summary, the media facts.
    const takes = [];
    for (const { file, record: r } of records) {
      const dir = `${OUT}/takes/${safeName(r.takeId)}`;
      fs.mkdirSync(abs(dir), { recursive: true });
      fs.copyFileSync(file, abs(`${dir}/capture-record.json`));
      const video = r.files.video?.path ?? null;
      const wav = r.files.wav?.path ?? null;
      const media = { video: fileFacts(video), wav: fileFacts(wav),
        recorded: { video: r.files.video, wav: r.files.wav } };
      writeJson(`${dir}/media.json`, media);
      const log = takeLogSummary(r.files.log);
      writeJson(`${dir}/take-log.json`, log);
      const probe = media.video.exists ? ffprobeJson(tools.ffprobe, video) : { error: 'no video file' };
      writeJson(`${dir}/ffprobe.json`, probe);
      takes.push({ takeId: r.takeId, plugin: pluginOf(r), outcome: r.outcome, category: r.category, file: slash(file),
        record: r, media, log, probe });
    }
    record.captureRecords = { found: records.length, errors: recordErrors };

    // SC-011: 5 completed takes per plugin.
    const completed = takes.filter((t) => t.outcome === 'completed');
    const counts = Object.fromEntries(PLUGINS.map((p) => [p.key, completed.filter((t) => t.plugin === p.key).length]));
    check('sc011.takeCount', 'SC-011', `${TAKES_PER_PLUGIN} completed takes per plugin (${JSON.stringify(counts)})`,
      recordErrors.length === 0 && PLUGINS.every((p) => counts[p.key] === TAKES_PER_PLUGIN)
        && completed.length === PLUGINS.length * TAKES_PER_PLUGIN,
      { counts, completed: completed.map((t) => t.takeId), recordErrors });

    // SC-011: every check of every completed take passes and |residual| <= one frame period.
    const takeRows = completed.map((t) => {
      const frameMs = 1000 / t.record.configuration.frameRate;
      const failedChecks = t.record.checks.filter((c) => !c.pass).map((c) => `${c.name}: ${c.message}`);
      const residual = t.record.latency?.residualMs;
      return { takeId: t.takeId, plugin: t.plugin, failures: t.record.failures.length, failedChecks,
        checks: t.record.checks.length, residualMs: residual, frameMs, notificationState: t.record.notificationState,
        warnings: t.record.warnings, pass: t.record.failures.length === 0 && failedChecks.length === 0
          && t.record.checks.length > 0 && typeof residual === 'number' && Math.abs(residual) <= frameMs };
    });
    check('sc011.takes', 'SC-011', 'every completed take: no failure, every check passes, |residual| <= one frame period',
      takeRows.length > 0 && takeRows.every((r) => r.pass), { takes: takeRows });

    // SC-011: the video and the WAV of every completed take exist with the size and SHA-256 the record states.
    const mediaRows = completed.map((t) => {
      const same = (facts, rec) => facts.exists && rec !== null && facts.bytes === rec.bytes && facts.sha256 === rec.sha256;
      return { takeId: t.takeId, video: same(t.media.video, t.record.files.video), wav: same(t.media.wav, t.record.files.wav) };
    });
    check('sc011.media', 'SC-011', 'every completed take\'s video and WAV match the record (size, SHA-256)',
      mediaRows.length > 0 && mediaRows.every((m) => m.video && m.wav), { takes: mediaRows });

    // SC-011: ffprobe: each file's size and frame rate equal its configuration; one codec and pixel format across all.
    const probeRows = completed.map((t) => {
      const v = Array.isArray(t.probe.streams) ? t.probe.streams.find((s) => s.codec_type === 'video') : null;
      const cfg = t.record.configuration;
      const row = { takeId: t.takeId, error: t.probe.error ?? null, codec: v?.codec_name ?? null, pixFmt: v?.pix_fmt ?? null,
        width: v?.width ?? null, height: v?.height ?? null, avgFrameRate: v?.avg_frame_rate ?? null,
        configured: { width: cfg.videoSize.width, height: cfg.videoSize.height, frameRate: `${cfg.frameRate}/1` } };
      row.pass = v != null && row.width === cfg.videoSize.width && row.height === cfg.videoSize.height
        && row.avgFrameRate === `${cfg.frameRate}/1` && row.codec === EXPECTED_CODEC && row.pixFmt === EXPECTED_PIX_FMT;
      return row;
    });
    const codecs = new Set(probeRows.map((r) => `${r.codec}/${r.pixFmt}`));
    check('sc011.ffprobe', 'SC-011', `ffprobe: configured size and frame rate per file; one codec and pixel format (${[...codecs].join(', ')})`,
      probeRows.length > 0 && probeRows.every((r) => r.pass) && codecs.size === 1, { takes: probeRows });

    // SC-011: the AV-check numbers of the fixture takes (the test asserts the bar; the lane keeps the numbers).
    const avDir = `${OUT}/av-check`;
    const avCopied = [];
    for (const f of avFiles) {
      fs.mkdirSync(abs(avDir), { recursive: true });
      const target = abs(`${avDir}/${safeName(path.relative(CAPTURE_OUT, f))}`);
      fs.copyFileSync(f, target);
      avCopied.push({ from: slash(f), to: rel(target), sha256: sha256File(target) });
    }
    record.avCheck = avCopied;
    check('sc011.avCheck', 'SC-011', `AV-check numbers written by the run (${avCopied.length} file(s)) and the run passed`,
      avCopied.length > 0 && vitest.code === 0, { files: avCopied });

    // SC-012: the host-kill take.
    const hostKill = takes.filter((t) => t.outcome === 'failed' && t.category === 'host_failed');
    const hk = hostKill[0] ?? null;
    const hkRow = hk === null ? null : {
      takeId: hk.takeId, logExists: hk.log.exists, sessionRecord: hk.record.host.sessionRecord,
      sessionRecordExists: typeof hk.record.host.sessionRecord === 'string' && fs.existsSync(hk.record.host.sessionRecord),
      partialFiles: { video: hk.record.files.video === null ? 'not written' : hk.media.video.exists,
        wav: hk.record.files.wav === null ? 'not written' : hk.media.wav.exists },
    };
    check('sc012.hostKill', 'SC-012', 'one take failed / host_failed with its take log, its session record and its partial files kept',
      hostKill.length === 1 && hkRow.logExists && hkRow.sessionRecordExists
        && hkRow.partialFiles.video !== false && hkRow.partialFiles.wav !== false,
      { hostKillTakes: hostKill.map((t) => t.takeId), take: hkRow });

    // SC-016 (second clause) and the seed check (plan §6 item 2): sessions.json.
    if (sessionFiles.length === 1) {
      sessions = sessionsOf(readJsonOrNull(sessionFiles[0]));
      fs.copyFileSync(sessionFiles[0], abs(`${OUT}/sessions.json`));
    }
    if (sessions === null) {
      const why = sessionFiles.length === 1 ? `${slash(sessionFiles[0])} holds no session list` : `${sessionFiles.length} sessions.json files written`;
      notRun('sc016.sessions', 'SC-016', 'every host session ran with its redirected settings directory', why);
      notRun('seeds', 'plan §6 item 2', 'every seed unchanged; every Profundum session seeded', why);
    } else {
      const byTake = new Map(takes.map((t) => [t.takeId, t]));
      const sessionRows = sessions.map((s) => {
        const dir = s?.sessionDir ?? null;
        return { takeId: s?.takeId ?? null, sessionDir: dir, underTmpdir: typeof dir === 'string' && isInside(dir, os.tmpdir()),
          markerPresent: s?.markerPresent === true };
      });
      const sessionTakes = new Set(sessionRows.map((r) => r.takeId));
      const recordsWithoutSession = takes.map((t) => t.takeId).filter((id) => !sessionTakes.has(id));
      check('sc016.sessions', 'SC-016', 'every sessions.json entry under os.tmpdir() with its marker present; every take has a session',
        sessionRows.length > 0 && sessionRows.every((r) => r.underTmpdir && r.markerPresent) && recordsWithoutSession.length === 0,
        { sessions: sessionRows, recordsWithoutSession });

      const seedRows = sessions.map((s) => {
        const seeds = Array.isArray(s?.seeds) ? s.seeds : [];
        const plugin = typeof s?.plugin === 'string' ? s.plugin.toLowerCase() : pluginOf(byTake.get(s?.takeId)?.record);
        const changed = seeds.filter((x) => !(typeof x?.sha256Before === 'string' && x.sha256Before === x.sha256After));
        return { takeId: s?.takeId ?? null, plugin, seeds: seeds.map((x) => ({ relativePath: x?.relativePath ?? null,
          sha256Before: x?.sha256Before ?? null, sha256After: x?.sha256After ?? null })), changed: changed.length,
          seededIfProfundum: plugin === 'profundum' ? seeds.length > 0 : true };
      });
      check('seeds', 'plan §6 item 2', 'every seed\'s sha256Before equals its sha256After; every Profundum session seeded',
        seedRows.length > 0 && seedRows.every((r) => r.changed === 0 && r.seededIfProfundum), { sessions: seedRows });
    }

    // ---- (5) six PNG frames of the first completed take of each plugin (for the user's look) ------------------------
    const pngs = [];
    fs.rmSync(PNG_DIR, { recursive: true, force: true });
    for (const p of PLUGINS) {
      const first = completed.filter((t) => t.plugin === p.key && t.media.video.exists)
        .sort((a, b) => (fs.statSync(a.media.video.path).mtimeMs - fs.statSync(b.media.video.path).mtimeMs))[0];
      if (!first) continue;
      const duration = Number(first.probe.format?.duration);
      if (!Number.isFinite(duration) || duration <= 0) {
        pngs.push({ plugin: p.key, takeId: first.takeId, error: 'no duration from ffprobe' });
        continue;
      }
      for (let i = 0; i < PNG_FRAMES; ++i) {
        const t = (duration * (i + 0.5)) / PNG_FRAMES;
        const out = path.resolve(PNG_DIR, p.key, `${safeName(first.takeId)}-${i + 1}.png`);
        fs.mkdirSync(path.dirname(out), { recursive: true });
        const r = spawnSync(tools.ffmpeg, ['-hide_banner', '-nostdin', '-loglevel', 'error', '-ss', t.toFixed(3), '-i',
          first.media.video.path, '-frames:v', '1', '-y', out], { encoding: 'utf8', windowsHide: true, timeout: TOOL_GUARD_MS });
        pngs.push({ plugin: p.key, takeId: first.takeId, atSeconds: Number(t.toFixed(3)), exit: r.status,
          error: r.error?.message ?? (r.status === 0 ? null : tailLines(r.stderr ?? '', 3).join(' | ')), ...fileFacts(out) });
      }
    }
    writeJson(`${OUT}/pngs.json`, { dir: PNG_DIR, pngs });
    record.pngs = pngs.length;
  }

  // ---- (4) the notification state with Do Not Disturb on ------------------------------------------------------------
  const stateNow = await notificationState(productionSeams.runTool, { ...process.env });
  writeJson(`${OUT}/notification-state.json`, {
    route: 'apps/krate-demo/src/capture/win32-query.ts notificationState over productionSeams.runTool (read-only)',
    atStart: stateBefore, afterTakes: stateNow, readAt: new Date().toISOString(),
    note: stateNow === 'QUNS_ACCEPTS_NOTIFICATIONS'
      ? 'Do Not Disturb did not move the state off QUNS_ACCEPTS_NOTIFICATIONS (the records carry the warning, policy warn)'
      : null,
  });
  check('sc011.notificationState', 'SC-011', `the FR-025 notification state was read with Do Not Disturb on (${stateNow})`,
    stateNow !== 'unknown', { atStart: stateBefore, afterTakes: stateNow });

  // ---- (6) listing after and the comparison (SC-016 first clause) ---------------------------------------------------
  const la = listing(listingAfter);
  record.listingAfter = { code: la.code, error: la.error };
  const cmp = compareListings(listingBefore, listingAfter);
  check('sc016.listings', 'SC-016', 'the system listings before and after are identical',
    lb.code === 0 && la.code === 0 && cmp.identical, { identical: cmp.identical, lines: cmp.lines });

  // ---- record -------------------------------------------------------------------------------------------------------
  const passOf = (...ids) => ids.every((id) => record.checks.some((c) => c.id === id) && record.checks.filter((c) => c.id === id).every((c) => c.pass));
  record.sc = {
    'SC-009': passOf(...HIDDEN_CASES.map((n) => `sc009.${n}`)),
    'SC-011': passOf('sc011.vitest', 'sc011.takeCount', 'sc011.takes', 'sc011.media', 'sc011.ffprobe', 'sc011.avCheck',
      'sc011.notificationState'),
    'SC-012': passOf('sc011.vitest', 'sc012.hostKill', 'sc012.noRecorderLeft'),
    'SC-016 (listings)': passOf('sc016.listings'),
    'SC-016 (sessions)': passOf('sc016.sessions'),
    'SC-021 (ddagrab)': passOf('sc011.vitest', 'sc012.noRecorderLeft'),
    seeds: passOf('seeds'),
  };
  record.finishedAt = new Date().toISOString();
  const failed = record.checks.filter((c) => !c.pass).map((c) => c.id);
  record.pass = failed.length === 0;
  record.lastLine = record.pass
    ? `lane-c9-capture: PASS ${record.checks.length}/${record.checks.length} checks`
    : `lane-c9-capture: FAIL ${failed.join(', ')} (${record.checks.length - failed.length}/${record.checks.length} checks passed)`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
