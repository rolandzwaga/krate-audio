// lane-w5-window.mjs -- lane W5 of Krate Demo Phase 5: the demo host's editor window on Profundum, on the desktop
// (specs/krate-demo-phase5 tasks.md T020; plan §10 row W5 (binding), §7.1 hidden table rows SC-021 / SC-050 and the
// SC-022 row (binding), §7.4 row host-window.test.ts; spec "Lane W5", SC-021, SC-022, SC-025 (2), SC-027, SC-028,
// SC-049 (preset-folder half), SC-050). Lane code: never a gate, never shipped.
// Run by the main loop only, unattended, alone, on the unlocked interactive desktop of this machine; no agent runs it.
// Builds nothing (lane P5 builds the phase tree), installs nothing, reads no stdin, asks nothing, synthesises no input
// event (no SendInput, no mouse or key message: FR-088), holds no document address and opens no socket (tasks.md
// rule 4). The control rectangles are lane data only (DS12): lane-w5-control-rects.json, never the host or the protocol.
//
// CLI: node specs/krate-demo-phase5/evidence/lane-w5-window.mjs
//
// Preconditions, in this order, before anything starts (plan §10 row W5 "First"); a failed one ends the lane with
// exit 2 and its reason, and nothing is written under records/:
//   1. Windows, and an unlocked interactive desktop: `query user` shows this session (the line marked ">") Active,
//      and a foreground-window probe (user32 GetForegroundWindow non-null, OpenInputDesktop names "Default"; the
//      input desktop is "Winlogon" or cannot be opened while the workstation is locked) agrees; else "desktop locked".
//   2. busyMachine() (lane-common.mjs, Phase 3's process list) is null.
//   3. <phase tree>/VST3/Release/Profundum.vst3, bin/Release/krate_demo_host.exe and krate_demo_host_tests.exe exist,
//      and records/lane-p5/result.json names the current HEAD and the same SHA-256 for each; else "run lane P5 first".
//   4. FFmpeg with ddagrab: `ffmpeg -hide_banner -h filter=ddagrab` exits 0 and prints `Filter ddagrab` (Phase 3 lane W
//      precondition 3); else "ffmpeg/ddagrab missing".
//   5. Every uidescLines entry of lane-w5-control-rects.json still reads as recorded, in the working tree and at HEAD,
//      and its origins still sum to the recorded rect; else "control rects stale".
//
// Then: the SC-027 listing before; the five hidden [.][krate-demo-host-window] cases (plan §7.1) by name, one per run,
// with KRATE_DEMO_PROFUNDUM_VST3 set and the test exe's sockets sampled every 100 ms; `npm run test:host --
// tests/host-real/host-window.test.ts` with KRATE_DEMO_WINDOW_LANE=1; sc022HostOriginatedChanges() (SC-022, with the
// host's sockets sampled every 100 ms for SC-028 and the seed checks of SC-028 (2)); the listing after and the compare.
// "Every 100 ms" (SC-028 (1)): lane-common's startSampler, warmed before the watched process is spawned, reads on a
// 50 ms schedule across eight pwsh samplers; a sampled run passes only with samples while the process was alive and no
// interval between consecutive samples above 100 ms, and its record states the schedule and the measured intervals.
//
// Records: specs/krate-demo-phase5/evidence/records/lane-w5/ (result.json with pass / fail per SC, binaries.json,
// control-rects.json (the rect file and the uidesc lines it was checked against), cases/*.log, sockets-tests-exe.json,
// vitest-host-window.log, sc022.json, crops/*.png (SHA-256 in sc022.json), sockets-host.json, session/ (the session
// record, the protocol log, the host stderr), listing-before.json, listing-after.json, judgement.md: the template the
// main loop fills with its yes / no per control after viewing the crops).
//
// Exit codes: 0 every SC this lane proves passes; 1 a step failed (the last line names which); 2 a precondition failed.

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import {
  busyMachine, compareListings, headCommit, listing, PHASE_TREE, RECORDS_DIR, REPO_ROOT, requireTool, sha256File,
  startSampler, writeJson,
} from './lane-common.mjs';
import { openHostSession } from '../../../apps/krate-demo/src/host/index.ts';
import { spawnHost } from '../../../apps/krate-demo/src/host/launcher.ts';
import { measureWindow, regionOnMonitor } from '../../../apps/krate-demo/probes/capture/window-rect.mjs';
import { captureArgs } from '../../../apps/krate-demo/probes/capture/ffmpeg-probe.mjs';
import { countDiff } from '../../../apps/krate-demo/probes/analysis/image-pair.mjs';
import { encodePng } from '../../../apps/krate-demo/probes/analysis/png.mjs';

const TREE = path.join(REPO_ROOT, PHASE_TREE);
const PROFUNDUM_BUNDLE = path.join(TREE, 'VST3', 'Release', 'Profundum.vst3');
const PROFUNDUM_BINARY = path.join(PROFUNDUM_BUNDLE, 'Contents', 'x86_64-win', 'Profundum.vst3');
const FIXTURE_BUNDLE = path.join(TREE, 'VST3', 'Release', 'KrateDemoFixture.vst3');
const HOST_EXE = path.join(TREE, 'bin', 'Release', 'krate_demo_host.exe');
const TESTS_EXE = path.join(TREE, 'bin', 'Release', 'krate_demo_host_tests.exe');
const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');
const RECORDS = path.join(REPO_ROOT, RECORDS_DIR, 'lane-w5');
const P5_RESULT = path.join(REPO_ROOT, RECORDS_DIR, 'lane-p5', 'result.json');
const RECTS_FILE = path.join(REPO_ROOT, 'specs', 'krate-demo-phase5', 'evidence', 'lane-w5-control-rects.json');

// Plan §7.1 hidden table, row SC-021 / SC-050 / FR-073: the [.][krate-demo-host-window] cases, run by name.
const WINDOW_CASES = [
  { name: 'KrateDemoHostWindow_ProfundumSizesAndScales', sc: 'SC-021' },
  { name: 'KrateDemoHostWindow_UserCloseKeepsProcessing', sc: 'SC-021' },
  { name: 'KrateDemoHostWindow_ResetReopensAtScale', sc: 'SC-021' },
  { name: 'KrateDemoHostWindow_MonitorScaleNeverForwarded', sc: 'SC-050' },
  { name: 'KrateDemoHostWindow_PluginResizeHonoured', sc: 'SC-021' },
];
const CASE_GUARD_MS = 10 * 60_000;     // a case still running after this is killed and fails
const VITEST_GUARD_MS = 30 * 60_000;

// SC-022 (plan §7.1 row, binding): the lane-side parameter map; Profundum's IDs are lane data
// (plugins/profundum/src/plugin_ids.h:134 kVoiceModeId = 1, :143 kMacroWeightId = 100, :148 kMorphPositionId = 105).
const SC022_PARAMETERS = [
  { semanticId: 'macroWeight', vstId: 100 },
  { semanticId: 'voiceMode', vstId: 1 },
  { semanticId: 'morphPosition', vstId: 105 },
];
// Settings seeds (DS8, plan §6): APPDATA = the session dir, so Platform::getAppSettingsDirectory("Profundum") is
// <session>/Krate Audio/Profundum (plugins/shared/src/platform/preset_paths.cpp:53-58; version.h:35 "Profundum").
// update_state.json's last_check_epoch is the session start (update_checker.cpp:265-267 reads it, :310 the name), so
// didOpen's checkForUpdate(false) finds the 24 h cooldown running; ui_state.json zoom_percent 100 (editor_zoom_store.cpp
// :20-21), the descriptor as host-window.test.ts holds it (tasks.md T042; editor_zoom.h:28).
const SETTINGS_REL = 'Krate Audio/Profundum';
const UPDATE_SEED = { relativePath: `${SETTINGS_REL}/update_state.json`, content: `${JSON.stringify({ last_check_epoch: 0 })}\n`,
  sessionStartKeys: ['last_check_epoch'] };
const ZOOM_SEED = { relativePath: `${SETTINGS_REL}/ui_state.json`, content: `${JSON.stringify({ zoom_percent: 100 })}\n` };
const ZOOM_DESCRIPTOR = { relativePath: `${SETTINGS_REL}/ui_state.json`, key: 'zoom_percent', steps: [1, 1.25, 1.5, 1.75, 2] };

// The rects hold at zoom 100 / content scale 1, where Profundum's client area is its template size
// (editor.uidesc:133 size="960, 600"; spec SC-021: editor.open reports 960 x 600 at content scale 1).
const CLIENT = { width: 960, height: 600 };
const OUTPUT_IDX = 0;                  // regionOnMonitor requires the primary monitor, ddagrab output 0 (window-rect.mjs:51-53)
const CAPTURE_FRAMES = 6;              // the 6th ddagrab frame (100 ms at 60 fps), Phase 3 lane W's PNG method
const CAPTURE_TIMEOUT_MS = 20_000;
const SETTLE_AFTER_OPEN_MS = 1000;     // the first paint of the editor before the first capture
const AHEAD_S = 1;                     // the transition one second ahead of the loop sample (plan §7.1 SC-022 row)
const APPLIED_TIMEOUT_MS = 10_000;     // schedule.applied {final: true} naming the transition, after the upload
const REDRAW_MS = 200;                 // after schedule.applied, for the redraw (plan §7.1 SC-022 row)
const DIFF_TOLERANCE = 8;              // image-pair.mjs countDiff default, the P1-04 method (results.md P1-04 "Check 3")
const EPOCH_WINDOW_S = 60;             // SC-028: the written epoch within 60 s of the session's start time
const SOCKET_PERIOD_MS = 100;          // SC-028: no two consecutive samples further apart (startSampler's bar)
const HOST_EXIT_WAIT_MS = 10_000;      // after the session ended, for the host's exit (a hang guard, not a bar)

const rel = (file) => path.relative(REPO_ROOT, file).split(path.sep).join('/');
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, Math.max(0, ms)));
const slug = (name) => name.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '');
const errText = (err) => (err instanceof Error ? `${err.name}: ${err.message}` : String(err));

function headSha() {
  const h = headCommit();
  return typeof h === 'string' ? h.trim() : h?.sha ?? null;
}

// lane-common's startSampler returns the samples and the count of non-loopback rows; the count is read by its name.
function nonLoopbackOf(result) {
  const key = Object.keys(result ?? {}).find((k) => /non.?loopback/i.test(k) && typeof result[k] === 'number');
  if (key === undefined) throw new Error('startSampler returned no non-loopback count');
  return result[key];
}

// SC-028 (1): the run was sampled at all, every 100 ms, and every read of the tables succeeded.
function samplingHeld(sockets) {
  return sockets !== null && sockets.samplesWhileAlive > 0 && sockets.intervalsOverPeriod === 0
    && sockets.errors.length === 0;
}

// The sampling figures a record states (the samples themselves stay in the sockets-*.json files).
function samplingFigures(sockets) {
  if (sockets === null) return null;
  return { periodMs: sockets.periodMs, scheduleMs: sockets.scheduleMs, samplers: sockets.samplers,
    samplesWhileAlive: sockets.samplesWhileAlive, measuredIntervalMs: sockets.measuredIntervalMs,
    intervalsOverPeriod: sockets.intervalsOverPeriod, errors: sockets.errors.length };
}

// ---- precondition 1: the unlocked interactive desktop ---------------------------------------------------------------

// user32 GetForegroundWindow, OpenInputDesktop (DESKTOP_READOBJECTS = 0x0001) and GetUserObjectInformationW (UOI_NAME
// = 2), from Windows PowerShell 5.1 through Add-Type, as window-rect.mjs does. Reads desktop state, sends nothing.
const DESKTOP_PS = String.raw`
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class KrateDemoLaneDesktop {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", SetLastError = true)] public static extern IntPtr OpenInputDesktop(uint flags, bool inherit, uint access);
  [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)] public static extern bool GetUserObjectInformationW(IntPtr obj, int index, StringBuilder info, int length, out int needed);
  [DllImport("user32.dll")] public static extern bool CloseDesktop(IntPtr desk);
}
'@
$fg = [KrateDemoLaneDesktop]::GetForegroundWindow()
$desk = [KrateDemoLaneDesktop]::OpenInputDesktop(0, $false, 1)
$name = $null
if ($desk -ne [IntPtr]::Zero) {
  $sb = New-Object System.Text.StringBuilder 256
  $needed = 0
  if ([KrateDemoLaneDesktop]::GetUserObjectInformationW($desk, 2, $sb, 512, [ref]$needed)) { $name = $sb.ToString() }
  [void][KrateDemoLaneDesktop]::CloseDesktop($desk)
}
[ordered]@{ foreground = ($fg -ne [IntPtr]::Zero); inputDesktop = $name } | ConvertTo-Json -Compress
`;

function desktopState() {
  const q = spawnSync('query', ['user'], { encoding: 'utf8', windowsHide: true, timeout: 30_000 });
  const current = (q.stdout ?? '').split(/\r?\n/).find((l) => l.startsWith('>')) ?? null;
  const encoded = Buffer.from(DESKTOP_PS, 'utf16le').toString('base64');
  const p = spawnSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-EncodedCommand', encoded],
    { encoding: 'utf8', windowsHide: true, timeout: 30_000 });
  let probe = null;
  try {
    probe = p.status === 0 ? JSON.parse(p.stdout.trim()) : null;
  } catch {
    probe = null;
  }
  const sessionActive = current !== null && /\bActive\b/.test(current);
  const unlocked = sessionActive && probe?.foreground === true && probe?.inputDesktop === 'Default';
  return { queryUserLine: current?.trim() ?? null, queryUserError: q.error?.message ?? null, probe, sessionActive, unlocked };
}

// ---- precondition 3: lane P5's record -------------------------------------------------------------------------------

function stringsIn(value, out = new Set()) {
  if (typeof value === 'string') out.add(value.toLowerCase());
  else if (Array.isArray(value)) value.forEach((v) => stringsIn(v, out));
  else if (value && typeof value === 'object') Object.values(value).forEach((v) => stringsIn(v, out));
  return out;
}

// The three binaries' SHA-256 and HEAD, checked against records/lane-p5/result.json; returns the reason or null.
function checkLaneP5(binaries, head) {
  for (const b of binaries) if (!fs.existsSync(b.path)) return `run lane P5 first (${rel(b.path)} missing)`;
  if (!fs.existsSync(P5_RESULT)) return `run lane P5 first (${rel(P5_RESULT)} missing)`;
  let p5;
  try {
    p5 = JSON.parse(fs.readFileSync(P5_RESULT, 'utf8'));
  } catch (err) {
    return `run lane P5 first (${rel(P5_RESULT)} unreadable: ${err.message})`;
  }
  const named = stringsIn(p5);
  if (!head || !named.has(head.toLowerCase())) return `run lane P5 first (its record does not name HEAD ${head})`;
  for (const b of binaries) {
    if (!named.has(b.sha256)) return `run lane P5 first (its record does not name ${b.label} SHA-256 ${b.sha256})`;
  }
  return null;
}

// ---- precondition 5: the control rects ------------------------------------------------------------------------------

const ORIGIN_RE = /origin="(\d+), (\d+)"/;
const SIZE_RE = /size="(\d+), (\d+)"/;

// Each control's uidesc lines must still hold their recorded origin / size text, in the working tree and at HEAD, and
// the origins must still sum to the recorded rect (the size is the last line's). Returns { stale: [...], checked }.
export function checkControlRects(rects) {
  const source = rects.source;
  const work = fs.readFileSync(path.join(REPO_ROOT, source), 'utf8').split(/\r?\n/);
  const show = spawnSync('git', ['show', `HEAD:${source}`], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
  const atHead = show.status === 0 ? show.stdout.split(/\r?\n/) : null;
  const stale = [];
  const checked = [];
  if (rects.schemaVersion !== 1) stale.push(`schemaVersion ${rects.schemaVersion}, expected 1`);
  if (atHead === null) stale.push(`git show HEAD:${source} failed`);
  for (const c of rects.controls) {
    let x = 0;
    let y = 0;
    let size = null;
    for (const { line, text } of c.uidescLines) {
      const wLine = work[line - 1] ?? '';
      const hLine = atHead?.[line - 1] ?? '';
      const ok = wLine.includes(text) && hLine.includes(text);
      checked.push({ control: c.name, line, text, workingTree: wLine.trim(), head: atHead ? hLine.trim() : null, ok });
      if (!ok) stale.push(`${c.name}: ${source}:${line} no longer reads ${text}`);
      const o = ORIGIN_RE.exec(text);
      const s = SIZE_RE.exec(text);
      if (!o || !s) {
        stale.push(`${c.name}: ${source}:${line} text holds no origin / size`);
        continue;
      }
      x += Number(o[1]);
      y += Number(o[2]);
      size = { width: Number(s[1]), height: Number(s[2]) };
    }
    const r = c.rect;
    if (!size || r.x !== x || r.y !== y || r.width !== size.width || r.height !== size.height) {
      stale.push(`${c.name}: the lines sum to ${x}, ${y}, ${size?.width} x ${size?.height}, the rect is ${r.x}, ${r.y}, ${r.width} x ${r.height}`);
    }
  }
  return { stale, checked };
}

// ---- running a child with its sockets sampled -----------------------------------------------------------------------

// Spawns `argv` (no shell unless `shell`), its output to `logFile`; samples the child's sockets from its spawn to its
// exit (the samplers are warmed first, so a short run is sampled too).
async function runSampled(argv, { cwd = REPO_ROOT, env = process.env, logFile, guardMs, shell = false, sample = true }) {
  fs.mkdirSync(path.dirname(logFile), { recursive: true });
  let sampler = null;
  let samplingError = null;
  if (sample) {
    try {
      sampler = await startSampler(SOCKET_PERIOD_MS);
    } catch (err) {
      samplingError = errText(err);
    }
  }
  const out = fs.openSync(logFile, 'w');
  return new Promise((resolve) => {
    let killed = false;
    const child = shell
      ? spawn(argv.join(' '), { cwd, env, shell: true, stdio: ['ignore', out, out], windowsHide: true })
      : spawn(argv[0], argv.slice(1), { cwd, env, stdio: ['ignore', out, out], windowsHide: true });
    const guard = setTimeout(() => { killed = true; child.kill(); }, guardMs);
    if (sampler && child.pid !== undefined) sampler.setPid(child.pid);
    let finished = false;
    const finish = async (code, spawnError) => {
      if (finished) return;   // 'error' and 'close' can both fire
      finished = true;
      clearTimeout(guard);
      fs.closeSync(out);
      let sockets = null;
      let nonLoopback = null;
      if (sampler) {
        try {
          sockets = await sampler.stop();
          nonLoopback = nonLoopbackOf(sockets);
        } catch (err) {
          samplingError = errText(err);
        }
      }
      resolve({ command: argv.join(' '), code, killed, spawnError: spawnError ?? null, pid: child.pid ?? null, sockets,
        nonLoopback, samplingError, log: fs.readFileSync(logFile, 'utf8') });
    };
    child.once('error', (err) => { finish(null, err.message); });
    child.once('close', (code) => { finish(code); });
  });
}

// ---- the captures (Phase 3 lane W's method, raw frames instead of PNG) ----------------------------------------------

// captureArgs (ffmpeg-probe.mjs:91) with ddagrab on the region, its encoder arguments replaced by the raw video muxer
// (FFmpeg ffmpeg-formats documentation, "rawvideo" muxer): the frames leave `hwdownload,format=bgra` as packed BGRA.
export function rawCaptureArgs(title, outRaw, region) {
  const base = captureArgs(title, outRaw, { grabber: 'ddagrab', outputIdx: OUTPUT_IDX, region });
  const cut = base.indexOf('-c:v');
  if (cut < 0) throw new Error('captureArgs no longer ends with its encoder arguments');
  return ['-nostdin', ...base.slice(0, cut), '-frames:v', String(CAPTURE_FRAMES), '-f', 'rawvideo', '-y', outRaw];
}

// ffmpeg without blocking the event loop: a live host session's heartbeat watchdog (2 s, DS11 rule 1) runs on it, and
// a synchronous capture under load held it past the bar (lane W5, 2026-12-18; spec B-16). { status, stderr, error }.
function runFfmpeg(args) {
  return new Promise((resolve) => {
    const child = spawn('ffmpeg', args, { windowsHide: true, stdio: ['ignore', 'ignore', 'pipe'] });
    let stderr = '';
    child.stderr.setEncoding('utf8');
    child.stderr.on('data', (c) => { if (stderr.length < (16 << 20)) stderr += c; });
    const guard = setTimeout(() => child.kill(), CAPTURE_TIMEOUT_MS);
    child.once('error', (error) => { clearTimeout(guard); resolve({ status: null, stderr, error }); });
    child.once('close', (status) => { clearTimeout(guard); resolve({ status, stderr, error: null }); });
  });
}

// One capture of `region` (monitor pixels): the last raw frame as { w, h, rgba } (image.mjs's form, alpha 255).
async function captureRegion(title, region, outRaw) {
  const args = rawCaptureArgs(title, outRaw, region);
  if (fs.existsSync(outRaw)) fs.rmSync(outRaw);
  const r = await runFfmpeg(args);
  const w = region.w - (region.w % 2);
  const h = region.h - (region.h % 2);
  const frameBytes = w * h * 4;
  const bytes = fs.existsSync(outRaw) ? fs.readFileSync(outRaw) : Buffer.alloc(0);
  const frames = bytes.length / frameBytes;
  if (r.status !== 0 || bytes.length === 0 || !Number.isInteger(frames)) {
    const tail = `${r.stderr ?? ''}`.trim().split(/\r?\n/).pop();
    throw new Error(`ddagrab capture failed (exit ${r.status}, ${bytes.length} bytes, ${w} x ${h}): ${r.error?.message ?? tail}`);
  }
  const last = bytes.subarray((frames - 1) * frameBytes);
  const rgba = new Uint8Array(frameBytes);
  for (let i = 0; i < frameBytes; i += 4) {
    rgba[i] = last[i + 2];
    rgba[i + 1] = last[i + 1];
    rgba[i + 2] = last[i];
    rgba[i + 3] = 255;   // the alpha byte of a desktop frame never takes part in a comparison (image.mjs:30)
  }
  return { w, h, rgba, frames, args: ['ffmpeg', ...args].join(' ') };
}

function writeCrop(img, file) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, encodePng(img.rgba, img.w, img.h));
  return { file: rel(file), bytes: fs.statSync(file).size, sha256: sha256File(file) };
}

// ---- SC-022 ---------------------------------------------------------------------------------------------------------

/**
 * SC-022 (plan §7.1 row, binding): host-originated parameter changes reach Profundum's custom UI. Drives the real host
 * through the orchestrator's adapter, opens the editor at content scale 1 (zoom seed 100), runs realtime, and per
 * parameter of the lane map: two captures of each of its controls' rects with no change, one uploadSchedule of an
 * immediate transition one second ahead, the schedule.applied {final: true} event naming it (FR-147), 200 ms, one
 * capture. The window is found by its title through measureWindow, never by the host (DS12). Also samples the host's
 * sockets from its start to its exit (SC-028 (1)) and reads the seed checks of the session record (SC-028 (2)).
 * Pass: for every control the no-change pair differs in 0 pixels and the change pair in > 0; no input synthesised.
 */
export async function sc022HostOriginatedChanges({
  rects = JSON.parse(fs.readFileSync(RECTS_FILE, 'utf8')), hostExe = HOST_EXE, modulePath = PROFUNDUM_BUNDLE,
  outDir = RECORDS,
} = {}) {
  const work = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-w5-'));
  const workDir = path.join(work, 'host');
  const sessionRecordDir = path.join(outDir, 'session');
  fs.mkdirSync(workDir, { recursive: true });
  fs.mkdirSync(sessionRecordDir, { recursive: true });
  const title = `krate-demo-w5-${process.pid}`;
  const rec = { title, hostExe: rel(hostExe), modulePath: rel(modulePath), parameterMap: SC022_PARAMETERS,
    seeds: [UPDATE_SEED, ZOOM_SEED], zoomDescriptor: ZOOM_DESCRIPTOR, tolerance: DIFF_TOLERANCE, groups: [], controls: [],
    inputSynthesised: false, errors: [] };

  // The launcher wrapper: the spawned host's PID, sampled from spawn until exit (SC-028 (1)); host.ready's PID is
  // compared with it from the protocol log after the session.
  // The samplers are warmed before the session spawns the host, so the reads start at its spawn.
  let launchedPid = null;
  let hostExit = null;
  let sampler = null;
  try {
    sampler = await startSampler(SOCKET_PERIOD_MS);
  } catch (err) {
    rec.errors.push(`host socket sampler: ${errText(err)}`);
  }
  const launcher = (exe, args, env) => {
    const child = spawnHost(exe, args, env);
    launchedPid = child.pid ?? null;
    hostExit = new Promise((resolve) => child.once('exit', resolve));
    if (sampler && launchedPid !== null) sampler.setPid(launchedPid);
    return child;
  };

  const events = [];
  let host = null;
  let ended = null;
  try {
    host = await openHostSession({
      hostExe, modulePath,
      parameterMap: { entries: SC022_PARAMETERS.map((p) => ({ semanticId: p.semanticId, vstId: p.vstId })) },
      presetMap: { entries: [] },
      seeds: [UPDATE_SEED, ZOOM_SEED], zoomSeed: ZOOM_DESCRIPTOR,
      recordDir: sessionRecordDir, workDir, launcher,
    });
    rec.sessionDir = host.presentation.sessionDir;
    host.onEvent((e) => { if (e.method === 'schedule.applied' || e.method === 'editor.closed') events.push({ tMs: performance.now(), ...e }); });

    rec.configuration = await host.configure({ pacing: 'realtime' });
    const sampleRate = rec.configuration.sampleRate;
    rec.editorOpen = await host.presentation.openEditor(title);
    if (rec.editorOpen.contentScale !== 1) rec.editorScaled = await host.presentation.setContentScale(1);
    await host.start(path.join(work, 'sc022.wav'));
    rec.focus = await host.presentation.focus();
    rec.windowInfo = await host.presentation.info();
    await sleep(SETTLE_AFTER_OPEN_MS);

    const measurement = measureWindow(title);
    const client = regionOnMonitor(measurement);
    rec.window = { measurement, client };
    if (client.w !== CLIENT.width || client.h !== CLIENT.height) {
      throw new Error(`client area ${client.w} x ${client.h}; the rects hold for ${CLIENT.width} x ${CLIENT.height} (zoom 100, scale 1)`);
    }

    const byVst = new Map(SC022_PARAMETERS.map((p) => [p.vstId, p.semanticId]));
    const groups = new Map();
    for (const c of rects.controls) {
      const semanticId = byVst.get(c.parameterId);
      if (semanticId === undefined) throw new Error(`${c.name}: parameter ${c.parameterId} is not in the lane map`);
      const g = groups.get(semanticId) ?? { semanticId, vstId: c.parameterId, value: c.changeValue, controls: [] };
      if (g.value !== c.changeValue) throw new Error(`${c.name}: change value ${c.changeValue} differs from ${g.value} of its parameter`);
      g.controls.push(c);
      groups.set(semanticId, g);
    }

    const cropsDir = path.join(outDir, 'crops');
    fs.rmSync(cropsDir, { recursive: true, force: true });
    for (const g of groups.values()) {
      const grec = { semanticId: g.semanticId, vstId: g.vstId, value: g.value, controls: g.controls.map((c) => c.name) };
      rec.groups.push(grec);
      grec.before = await host.getParameter(g.semanticId);
      if (Math.abs(grec.before - g.value) < 1e-6) throw new Error(`${g.semanticId} already holds ${g.value}: no change to see`);

      const shots = [];
      for (const c of g.controls) {
        const region = { x: client.x + c.rect.x, y: client.y + c.rect.y, w: c.rect.width, h: c.rect.height };
        const raw = path.join(work, `${slug(c.name)}.raw`);
        const nc1 = await captureRegion(title, region, raw);
        const nc2 = await captureRegion(title, region, raw);
        shots.push({ c, region, raw, nc1, nc2 });
      }

      const stats = await host.stats();
      const atSample = Number(stats.samples) + Math.round(AHEAD_S * sampleRate);
      const firstEvent = events.length;
      grec.upload = await host.uploadSchedule([{ kind: 'immediate', parameter: g.semanticId, value: g.value, atMs: 0 }], { atSample });
      grec.atSample = atSample;
      const wanted = grec.upload.transitions;
      const deadline = performance.now() + APPLIED_TIMEOUT_MS;
      let applied = null;
      while (applied === null && performance.now() < deadline) {
        applied = events.slice(firstEvent).find((e) => e.method === 'schedule.applied' && e.params.uploadId === grec.upload.uploadId
          && e.params.final === true && wanted.every((t) => e.params.completedTransitions.includes(t))) ?? null;
        if (applied === null) await sleep(20);
      }
      if (applied === null) throw new Error(`${g.semanticId}: no schedule.applied {final: true} naming ${JSON.stringify(wanted)} within ${APPLIED_TIMEOUT_MS} ms`);
      grec.applied = applied.params;
      await sleep(REDRAW_MS);

      for (const s of shots) {
        const after = await captureRegion(title, s.region, s.raw);
        const base = path.join(cropsDir, slug(s.c.name));
        const crops = { nc1: writeCrop(s.nc1, `${base}-nc1.png`), nc2: writeCrop(s.nc2, `${base}-nc2.png`),
          after: writeCrop(after, `${base}-after.png`) };
        const noChange = countDiff(s.nc1, s.nc2, null, DIFF_TOLERANCE);
        const change = countDiff(s.nc2, after, null, DIFF_TOLERANCE);
        rec.controls.push({
          name: s.c.name, parameter: g.semanticId, vstId: g.vstId, value: g.value, rect: s.c.rect, region: s.region,
          captureArgs: after.args, framesInCapture: { nc1: s.nc1.frames, nc2: s.nc2.frames, after: after.frames }, crops,
          noChangePixels: noChange, changePixels: change,
          exactPixels: { noChange: countDiff(s.nc1, s.nc2, null, 0), change: countDiff(s.nc2, after, null, 0) },
          pass: noChange === 0 && change > 0,
        });
      }
      grec.after = await host.getParameter(g.semanticId);
    }

    rec.stop = await host.stop();
    ended = await host.shutdown();
  } catch (err) {
    rec.errors.push(errText(err));
    if (host !== null && ended === null) {
      try {
        ended = await host.abort(`lane W5: ${err instanceof Error ? err.message : String(err)}`);
      } catch (abortErr) {
        rec.errors.push(`abort: ${errText(abortErr)}`);
      }
    }
  }

  // SC-028 (1): the host's sockets, sampled from spawn to exit.
  rec.hostPid = launchedPid;
  if (sampler && hostExit !== null) {
    try {
      await Promise.race([hostExit, sleep(HOST_EXIT_WAIT_MS)]);
      const sockets = await sampler.stop();
      writeJson(path.join(outDir, 'sockets-host.json'), { pid: launchedPid, periodMs: SOCKET_PERIOD_MS, sockets });
      rec.hostNonLoopback = nonLoopbackOf(sockets);
      rec.hostSampling = samplingFigures(sockets);
      rec.hostSamplingHeld = samplingHeld(sockets);
    } catch (err) {
      rec.errors.push(`host socket sampling: ${errText(err)}`);
    }
  } else {
    if (sampler) await sampler.stop();
    rec.errors.push('the host was never spawned or never sampled: no socket samples');
  }

  // The session: its record, protocol log and stderr; host.ready's PID; the seeds (SC-028 (2)); the session dir gone.
  if (ended) {
    rec.outcome = ended.outcome;
    rec.sessionRecord = ended.recordPath;
    const r = ended.record;
    rec.sessionOk = ended.outcome === 'stopped' && r.ok === true;
    const seed = r.seeds.find((s) => s.relativePath === UPDATE_SEED.relativePath) ?? null;
    rec.updateSeed = seed;
    rec.updateSeedKept = seed !== null && seed.sha256Before === seed.sha256After;
    rec.sessionStartEpochSeconds = r.sessionStartEpochSeconds ?? null;
    const startedS = Date.parse(r.startedAt) / 1000;
    rec.epochWithinWindow = Number.isFinite(rec.sessionStartEpochSeconds)
      && Math.abs(rec.sessionStartEpochSeconds - startedS) <= EPOCH_WINDOW_S;
  }
  for (const name of ['protocol.jsonl', 'host-stderr.txt']) {
    const src = path.join(workDir, name);
    if (fs.existsSync(src)) fs.copyFileSync(src, path.join(sessionRecordDir, name));
  }
  const protocolLog = path.join(workDir, 'protocol.jsonl');
  if (fs.existsSync(protocolLog)) {
    const ready = fs.readFileSync(protocolLog, 'utf8').split(/\r?\n/).find((l) => /\\?"method\\?"\s*:\s*\\?"host\.ready\\?"/.test(l));
    const pid = ready ? /\\?"pid\\?"\s*:\s*(\d+)/.exec(ready) : null;
    rec.readyPid = pid ? Number(pid[1]) : null;
  }
  rec.readyPidMatchesSampled = rec.readyPid !== null && rec.readyPid === launchedPid;
  rec.sessionDirRemoved = rec.sessionDir ? !fs.existsSync(rec.sessionDir) : null;
  fs.rmSync(work, { recursive: true, force: true });

  rec.pass = rec.errors.length === 0 && rec.controls.length === rects.controls.length && rec.controls.every((c) => c.pass);
  rec.sc028Pass = rec.hostNonLoopback === 0 && rec.hostSamplingHeld === true && rec.readyPidMatchesSampled
    && rec.updateSeedKept === true && rec.epochWithinWindow === true;
  return rec;
}

// ---- records --------------------------------------------------------------------------------------------------------

function judgementMarkdown(sc022) {
  const lines = [
    '# Lane W5 crop judgement (SC-022)',
    '',
    'Written by `specs/krate-demo-phase5/evidence/lane-w5-window.mjs`. The main loop views each control\'s three crops in',
    '`crops/` and fills **Change visible** (yes / no: the after crop shows the scheduled value, the two no-change crops',
    'match) and **Note** (one line). The pixel counts are the lane\'s (image-pair.mjs countDiff, tolerance '
      + `${DIFF_TOLERANCE}).`,
    '',
    '| Control | Parameter | Crops | No-change px | Change px | Change visible | Note |',
    '|---|---|---|---|---|---|---|',
  ];
  for (const c of sc022.controls) {
    const crops = ['nc1', 'nc2', 'after'].map((k) => `\`${path.basename(c.crops[k].file)}\``).join(', ');
    lines.push(`| ${c.name} | ${c.parameter} (${c.vstId}) -> ${c.value} | ${crops} | ${c.noChangePixels} | ${c.changePixels} |  |  |`);
  }
  return `${lines.join('\n')}\n`;
}

// ---- main -----------------------------------------------------------------------------------------------------------

async function main(argv) {
  const refuse = (reason) => { console.log(`lane-w5-window: refused: ${reason}`); return 2; };
  if (argv.length !== 0) return refuse(`unknown argument "${argv[0]}" (usage: node specs/krate-demo-phase5/evidence/lane-w5-window.mjs)`);
  if (process.platform !== 'win32') return refuse('lane W5 runs on the Windows desktop only');

  // 1. the unlocked interactive desktop
  const desktop = desktopState();
  if (!desktop.unlocked) return refuse(`desktop locked or not interactive: ${JSON.stringify(desktop)}`);
  // 2. nothing else running
  try {
    const busy = busyMachine();
    if (busy) return refuse(`the machine is busy: ${busy}`);
  } catch (err) {
    return refuse(err.message);
  }
  // 3. the three binaries, as lane P5 recorded them
  const head = headSha();
  const binaries = [
    { label: 'Profundum.vst3 binary', path: PROFUNDUM_BINARY },
    { label: 'krate_demo_host.exe', path: HOST_EXE },
    { label: 'krate_demo_host_tests.exe', path: TESTS_EXE },
  ].map((b) => ({ ...b, sha256: fs.existsSync(b.path) ? sha256File(b.path).toLowerCase() : null }));
  const p5 = checkLaneP5(binaries, head);
  if (p5) return refuse(p5);
  // 4. FFmpeg with ddagrab
  try {
    requireTool('ffmpeg/ddagrab', ['ffmpeg', '-hide_banner', '-h', 'filter=ddagrab'], 'Filter ddagrab');
  } catch {
    return refuse('ffmpeg/ddagrab missing');
  }
  // 5. the control rects
  const rects = JSON.parse(fs.readFileSync(RECTS_FILE, 'utf8'));
  const rectCheck = checkControlRects(rects);
  if (rectCheck.stale.length > 0) return refuse(`control rects stale: ${rectCheck.stale.join('; ')}`);

  fs.rmSync(RECORDS, { recursive: true, force: true });   // this lane's own output only
  fs.mkdirSync(RECORDS, { recursive: true });
  const startedAt = new Date().toISOString();
  writeJson(path.join(RECORDS, 'binaries.json'), { head, binaries: binaries.map((b) => ({ ...b, path: rel(b.path) })) });
  writeJson(path.join(RECORDS, 'control-rects.json'), { file: rel(RECTS_FILE), rects, checkedLines: rectCheck.checked });

  const failed = [];
  const listingBefore = path.join(RECORDS, 'listing-before.json');
  const listingAfter = path.join(RECORDS, 'listing-after.json');
  await listing(listingBefore);

  // The hidden window cases by name, the test exe's sockets sampled (didOpen's update check would show here).
  const caseEnv = { ...process.env, KRATE_DEMO_PROFUNDUM_VST3: PROFUNDUM_BUNDLE };
  const cases = [];
  for (const c of WINDOW_CASES) {
    const r = await runSampled([TESTS_EXE, c.name], { env: caseEnv, logFile: path.join(RECORDS, 'cases', `${c.name}.log`), guardMs: CASE_GUARD_MS });
    const summary = r.log.split(/\r?\n/).map((l) => l.trim()).find((l) => /^All tests passed \(\d+ assertions? in 1 test case\)/.test(l)) ?? null;
    const row = { name: c.name, sc: c.sc, command: `${rel(TESTS_EXE)} "${c.name}"`, code: r.code, killed: r.killed,
      spawnError: r.spawnError, summary, pid: r.pid, nonLoopback: r.nonLoopback, samplingError: r.samplingError, sockets: r.sockets };
    row.pass = r.code === 0 && summary !== null && r.nonLoopback === 0;
    row.sampling = samplingFigures(r.sockets);
    row.samplingHeld = samplingHeld(r.sockets);
    cases.push(row);
    console.log(`${c.name}: ${row.pass ? 'pass' : 'FAIL'} (exit ${r.code}, non-loopback ${r.nonLoopback}, `
      + `${r.sockets?.samplesWhileAlive ?? 0} samples, max interval ${r.sockets?.measuredIntervalMs?.max ?? 'none'} ms)`);
  }
  writeJson(path.join(RECORDS, 'sockets-tests-exe.json'), { periodMs: SOCKET_PERIOD_MS,
    cases: cases.map((c) => ({ name: c.name, pid: c.pid, nonLoopback: c.nonLoopback, samplingError: c.samplingError, sockets: c.sockets })) });
  for (const c of cases) delete c.sockets;
  if (!cases.every((c) => c.pass)) failed.push(`window cases: ${cases.filter((c) => !c.pass).map((c) => c.name).join(', ')}`);
  if (!cases.every((c) => c.samplingHeld)) {
    failed.push(`SC-028 sampling (test exe): ${cases.filter((c) => !c.samplingHeld).map((c) => c.name).join(', ')}`);
  }

  // The opt-in vitest window cases (SC-021 zoom steps, SC-025 (2), SC-049 preset-folder half).
  const vitestEnv = { ...process.env, KRATE_DEMO_HOST_EXE: HOST_EXE, KRATE_DEMO_PROFUNDUM_VST3: PROFUNDUM_BUNDLE,
    KRATE_DEMO_FIXTURE_VST3: FIXTURE_BUNDLE, KRATE_DEMO_WINDOW_LANE: '1' };
  const vitest = await runSampled(['npm', 'run', 'test:host', '--', 'tests/host-real/host-window.test.ts'], {
    cwd: APP_DIR, env: vitestEnv, logFile: path.join(RECORDS, 'vitest-host-window.log'), guardMs: VITEST_GUARD_MS,
    shell: true, sample: false });
  const vitestRow = { command: 'npm run test:host -- tests/host-real/host-window.test.ts (KRATE_DEMO_WINDOW_LANE=1)',
    code: vitest.code, killed: vitest.killed, spawnError: vitest.spawnError, pass: vitest.code === 0 };
  console.log(`host-window.test.ts: ${vitestRow.pass ? 'pass' : 'FAIL'} (exit ${vitest.code})`);
  if (!vitestRow.pass) failed.push('host-window.test.ts');

  // SC-022 and SC-028 on one real-host session.
  const sc022 = await sc022HostOriginatedChanges({ rects });
  writeJson(path.join(RECORDS, 'sc022.json'), sc022);
  fs.writeFileSync(path.join(RECORDS, 'judgement.md'), judgementMarkdown(sc022));
  for (const c of sc022.controls) {
    console.log(`SC-022 ${c.name}: no-change ${c.noChangePixels} px, change ${c.changePixels} px: ${c.pass ? 'pass' : 'FAIL'}`);
  }
  if (!sc022.pass) failed.push(`SC-022${sc022.errors.length > 0 ? ` (${sc022.errors.join('; ')})` : ''}`);
  if (!sc022.sc028Pass) failed.push('SC-028');
  if (sc022.sessionOk !== true) failed.push(`sc022 session outcome ${sc022.outcome ?? 'none'}`);

  // SC-027: the listing after, identical; the session's settings dir removed.
  await listing(listingAfter);
  const compare = await compareListings(listingBefore, listingAfter);
  const sc027Pass = compare?.identical === true && sc022.sessionDirRemoved === true;
  if (!sc027Pass) failed.push(`SC-027 (listings ${compare?.identical === true ? 'identical' : 'differ'}; session dir removed: ${sc022.sessionDirRemoved})`);

  const caseOf = (sc) => cases.filter((c) => c.sc === sc);
  const result = {
    lane: 'W5', script: rel(path.join(REPO_ROOT, 'specs', 'krate-demo-phase5', 'evidence', 'lane-w5-window.mjs')),
    startedAt, finishedAt: new Date().toISOString(), head, binaries: binaries.map((b) => ({ label: b.label, path: rel(b.path), sha256: b.sha256 })),
    desktop, environment: { windows: `${os.type()} ${os.release()}`, node: process.version },
    cases, vitest: vitestRow,
    sc: {
      'SC-021': { pass: caseOf('SC-021').every((c) => c.pass) && vitestRow.pass, by: [...caseOf('SC-021').map((c) => c.name), 'host-window.test.ts'] },
      'SC-022': { pass: sc022.pass, by: 'sc022HostOriginatedChanges', judgement: 'pending: the main loop fills judgement.md' },
      'SC-025 (2)': { pass: vitestRow.pass, by: 'host-window.test.ts' },
      'SC-027 (W5)': { pass: sc027Pass, identical: compare?.identical ?? null, lines: compare?.lines ?? null, sessionDirRemoved: sc022.sessionDirRemoved },
      'SC-028': { pass: sc022.sc028Pass && cases.every((c) => c.nonLoopback === 0 && c.samplingHeld),
        periodMs: SOCKET_PERIOD_MS, hostSampling: sc022.hostSampling ?? null,
        testsExeSampling: cases.map((c) => ({ name: c.name, ...c.sampling })),
        hostPid: sc022.hostPid, readyPid: sc022.readyPid, hostNonLoopback: sc022.hostNonLoopback,
        testsExeNonLoopback: cases.map((c) => c.nonLoopback), updateSeed: sc022.updateSeed ?? null,
        sessionStartEpochSeconds: sc022.sessionStartEpochSeconds ?? null, epochWithinWindow: sc022.epochWithinWindow ?? null },
      'SC-049 (preset-folder half)': { pass: vitestRow.pass, by: 'host-window.test.ts' },
      'SC-050': { pass: caseOf('SC-050').every((c) => c.pass), by: caseOf('SC-050').map((c) => c.name) },
    },
    pass: failed.length === 0,
  };
  result.lastLine = result.pass ? 'lane-w5-window: PASS (crops to judge in judgement.md)' : `lane-w5-window: FAIL (${failed.join('; ')})`;
  writeJson(path.join(RECORDS, 'result.json'), result);
  console.log(`records: ${rel(RECORDS)}/`);
  console.log(result.lastLine);
  return result.pass ? 0 : 1;
}

// Runs only as the lane's entry point, so another script may import sc022HostOriginatedChanges or checkControlRects.
if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  process.exitCode = await main(process.argv.slice(2));
}
