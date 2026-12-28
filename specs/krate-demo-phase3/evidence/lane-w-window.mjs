// lane-w-window.mjs -- lane W of Krate Demo Phase 3: the window, popups, tooltips and capture on the desktop
// (specs/krate-demo-phase3 tasks.md T130; plan §3.13 "lane-w-window.mjs" (binding), §3.6 "a stated substitution",
// PD9, PD10, PD11; spec FR-060, FR-062 to FR-065, FR-102, FR-107, FR-108, SC-015, SC-020). Probe code: never shipped.
// Run by the main loop only, alone, on the unlocked interactive desktop of this machine; no agent runs it.
// Reads no stdin, asks nothing, synthesises no input event, holds no document address (tasks.md rule 4: the FFmpeg
// documentation is cited in specs/krate-demo-phase3/evidence/lanes.md).
//
// CLI: node specs/krate-demo-phase3/evidence/lane-w-window.mjs [--self-test]
//   --self-test  runs the decision rules of this file (heartbeat p95, the FR-062 verdict, the thread rule, the DS12
//                rule, the PNG capture arguments) on seeded inputs; launches nothing, reads no tool.
//
// Preconditions, in this order, all before the spike starts or any timer is armed (FR-107, plan §3.13):
//   1. the spike exe and both fixture bundles exist in the phase tree (build/krate-demo-probes, installs OFF);
//   2. busyMachine() (lane-common.mjs): a running build, gate, clang-tidy, spike or *_tests.exe ends the lane;
//   3. requireTool('ffmpeg/ddagrab', ffmpeg -hide_banner -h filter=ddagrab, 'Filter ddagrab'): the printed line is the
//      test, not the exit code alone ("-h filter=<name>": FFmpeg 9.1 ffmpeg documentation, "Generic options");
//   4. the first line of `ffmpeg -hide_banner -version`, kept for P3-09 (expected 9.1, P1-15);
//   5. the spike in window mode on KrateDemoFixtureProbe.vst3: load, presentation_supported = true,
//      get_presentation_schema (seven elements, SC-020, for P3-08), popup_close_timer {afterMs: 5000, close:
//      "close_editor"} before any editor = kWrongState, editor_open {topmost: true} (PD11), then the interactive-desktop
//      check: measureWindow(title) finds the editor and regionOnMonitor puts its client area wholly on the primary
//      monitor (window-rect.mjs :57, :72; ddagrab output_idx 0, PD10), and one whole-monitor ddagrab frame is written.
// A failed precondition ends the lane with exit 2 and the reason named; nothing is written under records/.
//
// Then, per realisation (FR-062): (a) probe.native_popup closed by the spike's end_menu timer, (b) probe.generic_popup
// closed by its close_editor timer (then the editor is reopened), (c) controls.mode_popup closed by the contract's
// close. Each: arm the timer (a, b), send `open` through presentation_call (the 5 s window starts at that send),
// echo_ui every 100 ms for 5 s (p95, max), at 2 s highlight then clear_highlight on controls.gain_control (terminal
// within 2 s of its send, read with get_operation_status), at 1 s two ddagrab PNG captures (cropped to the editor, then
// the whole monitor), the close (at most 60 s for a and b, 2 s for c; past that "not closed" and the P1-22 containment
// kill, after which the next realisation runs in a fresh spike). Then the platform tooltip on the probe bundle
// (show_tooltip / hide_tooltip on controls.gain_control.tooltip, FR-063), then the standard KrateDemoFixture.vst3 for
// FR-060's sequence (FR-056's eight steps) with the highlight and in-frame tooltip frames.
//
// A PNG frame: `-nostdin`, captureArgs (ffmpeg-probe.mjs :91-104, ddagrab) up to its encoder arguments, then `-frames:v 6 -update 1`
// (FFmpeg 9.1 ffmpeg-formats documentation, image2 muxer, option `update`: the file name is a plain name and the file
// is overwritten with each new image), so the file holds the 6th frame (100 ms at 60 fps). SHA-256 per frame.
//
// Verdict per realisation, from the record alone (FR-062): "blocks" when popup() has not returned by the end of the
// window (a, b: the open operation's terminal presentation_event is not before popup_close_timer_fired in the spike's
// log; c: its terminal event did not arrive within 5 s), or when the echo_ui p95 in the window exceeds 100 ms (an
// unanswered heartbeat counts as above every bar). Whether the menu was still shown is the main loop's frame judgement.
// The spike's own popupReturned field is recorded but not used: the spike keys it on the operationId it knew when the
// timer was armed (presentation_methods.cpp:326), which is before `open` is sent.
//
// Thread pass rule (plan §3.6, a stated substitution): every presentation_call_entered on the RPC thread (thread
// "ipc", tid = ready.threads.ipc) and every presentation_event log line and presentation_events notification on thread
// "ui". GUI-mutation threads are not read from the spike's log (see THREAD_SUBSTITUTION).
//
// DS12 is refuted (FR-066) by: a presentation_call that hit its 10 s hang guard; a spike that exited with no stop and no
// kill of this lane (a crash); a presentation_call_entered off the RPC thread; or an answer that waited for the UI
// thread: a presentation_call whose answer took over 100 ms and was sent while an echo_ui was stalled over 100 ms.
//
// Writes specs/krate-demo/probes/records/P3-08/ (result.json, the probe spike logs), P3-09/ (frames/*.png,
// frames.json, judgement.md with an empty yes / no column the main loop fills) and P3-11/lane-w.json (+ the standard
// spike log). Scratch (spike work dirs, the desktop-check frame) under F:/tmp/krate-demo-phase3/lane-w/.
//
// Exit codes: 0 every record complete and the pass rule holds (the (b) verdict "does not block", DS12 not refuted,
// the thread rule, FR-060's sequence completed, seven probe elements, the wrong-state row); 1 a record is incomplete or
// the pass rule fails (the last line names which); 2 usage or a failed precondition (the reason named).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { busyMachine, readApiVersionFromHeader, REPO_ROOT, requireTool, sha256File, writeJson } from './lane-common.mjs';
import { launchSpike, RpcError, TimeoutError } from '../../../apps/krate-demo/probes/driver/probe-driver.mjs';
import { checkRemoved } from '../../../apps/krate-demo/probes/driver/launch-env.mjs';
import { measureWindow, regionOnMonitor } from '../../../apps/krate-demo/probes/capture/window-rect.mjs';
import { captureArgs } from '../../../apps/krate-demo/probes/capture/ffmpeg-probe.mjs';

const SPIKE_EXE = path.join(REPO_ROOT, 'build', 'krate-demo-probes', 'bin', 'Release', 'krate_demo_host_spike.exe');
// Explicit build-tree paths, never a system folder (FR-103: the probe variant; FR-060: the standard bundle).
const PROBE_BUNDLE = 'build/krate-demo-probes/VST3/Release/KrateDemoFixtureProbe.vst3';
const STANDARD_BUNDLE = 'build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3';
const PROBE_SETTINGS = 'KrateDemoFixtureProbe';   // the redirected APPDATA's settings directory (launch-env.mjs)
const STANDARD_SETTINGS = 'KrateDemoFixture';
const RECORDS = path.join(REPO_ROOT, 'specs', 'krate-demo', 'probes', 'records');
const WORK_ROOT = 'F:/tmp/krate-demo-phase3/lane-w';

const WINDOW_MS = 5000;            // FR-062 measurement window
const HEARTBEAT_MS = 100;          // echo_ui period (FR-062: about 50 samples)
const BEATS = WINDOW_MS / HEARTBEAT_MS;
const HIGHLIGHT_AT_MS = 2000;      // highlight then clear_highlight, 2 s into the window
const CAPTURE_AT_MS = 1000;        // the two captures start here, mid-window
const TERMINAL_LIMIT_MS = 2000;    // each request terminal within 2 s of its send
const CLOSE_LIMIT_MS = 60_000;     // a and b: at most 60 s from the window start for the close
const P95_LIMIT_MS = 100;          // FR-062: echo_ui p95 above this blocks
const CALL_TIMEOUT_MS = 10_000;    // hang guard per call (launchSpike kills the spike on a timeout: P1-22)
const HEARTBEAT_TIMEOUT_MS = CLOSE_LIMIT_MS + 10_000; // a stalled UI thread must not trip the hang guard first
const STOP_TIMEOUT_MS = 15_000;
const EXIT_WAIT_MS = 10_000;
const POLL_MS = 50;                // get_operation_status poll period
const SETTLE_MS = 300;             // after a terminal status, before a capture of what it shows
const CAPTURE_FRAMES = 6;
const CAPTURE_TIMEOUT_MS = 20_000;
const OUTPUT_IDX = 0;              // regionOnMonitor requires the primary monitor, ddagrab output 0 (window-rect.mjs:51-53)
const TERMINAL = new Set(['completed', 'failed', 'cancelled']);

// Phase 1 plan §3.3 error codes (presentation_methods.cpp:48-50).
const K_WRONG_STATE = -32010;

const GAIN_CONTROL = 'controls.gain_control';
const GAIN_TOOLTIP = 'controls.gain_control.tooltip';
const PROBE_IDS = ['probe.native_popup', 'probe.generic_popup'];

const REALISATIONS = [
  { key: 'a', elementId: 'probe.native_popup', close: 'end_menu', what: 'native COptionMenu (TrackPopupMenu)' },
  { key: 'b', elementId: 'probe.generic_popup', close: 'close_editor', what: 'generic in-frame menu (setupGenericOptionMenu)' },
  { key: 'c', elementId: 'controls.mode_popup', close: 'contract', what: "the fixture's in-frame overlay popup" },
];

// FR-056's sequence (FR-060), on the standard bundle; `capture` names the frames taken after that step's terminal.
const FR060_STEPS = [
  { elementId: 'main.about_tab', action: 'select' },
  { elementId: 'main.controls_tab', action: 'select' },
  { elementId: 'controls.mode_popup', action: 'open' },
  { elementId: 'controls.mode_popup', action: 'close' },
  { elementId: GAIN_CONTROL, action: 'highlight', capture: { slug: 'std-highlight', subject: 'highlight overlay on controls.gain_control' } },
  { elementId: GAIN_CONTROL, action: 'clear_highlight' },
  { elementId: GAIN_TOOLTIP, action: 'show_tooltip', capture: { slug: 'std-inframe-tooltip', subject: 'in-frame tooltip view of controls.gain_control' } },
  { elementId: GAIN_TOOLTIP, action: 'hide_tooltip' },
];

const THREAD_SUBSTITUTION = 'GUI-mutation threads: proved in-process by the FR-048 gate cases (Δ guard); the spike log '
  + 'shows call entry and event threads only';

const USAGE = 'usage: node specs/krate-demo-phase3/evidence/lane-w-window.mjs [--self-test]';

const T0 = process.hrtime.bigint();
const nowMs = () => Number(process.hrtime.bigint() - T0) / 1e6;
const round = (ms) => (ms === null || ms === undefined || !Number.isFinite(ms) ? null : Math.round(ms * 1000) / 1000);
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, Math.max(0, ms)));
const sleepUntil = (tMs) => sleep(tMs - nowMs());
const rel = (file) => path.relative(REPO_ROOT, file).split(path.sep).join('/');
const errInfo = (err) => ({ name: err?.name, message: err?.message, code: err?.code, data: err?.data });

// ---- decision rules (pure; --self-test) ---------------------------------------------------------------------------

// Nearest-rank percentile of finite-or-Infinity values; null for an empty list.
export function percentile(values, p) {
  if (values.length === 0) return null;
  const sorted = [...values].sort((x, y) => x - y);
  return sorted[Math.max(0, Math.ceil((p / 100) * sorted.length) - 1)];
}

// samples: [{ sentMs, rxMs | null }] -> latencies; an unanswered sample counts as Infinity (above every bar).
export function heartbeatSummary(samples) {
  const latencies = samples.map((s) => (s.rxMs === null || s.rxMs === undefined ? Infinity : s.rxMs - s.sentMs));
  const p95 = percentile(latencies, 95);
  const max = latencies.length === 0 ? null : Math.max(...latencies);
  return {
    count: samples.length,
    answered: latencies.filter(Number.isFinite).length,
    unanswered: latencies.filter((l) => !Number.isFinite(l)).length,
    p95Ms: round(p95),
    p95Unanswered: p95 === Infinity,
    maxMs: round(max),
    maxUnanswered: max === Infinity,
    latenciesMs: latencies.map((l) => round(l)),
  };
}

// FR-062: blocks when popup() has not returned by the end of the window, or the echo_ui p95 exceeds 100 ms.
export function verdictOf({ returnedInWindow, heartbeat }) {
  const reasons = [];
  if (returnedInWindow !== true) reasons.push('popup() had not returned at the end of the 5 s window');
  if (heartbeat.p95Unanswered || heartbeat.p95Ms === null || heartbeat.p95Ms > P95_LIMIT_MS) {
    reasons.push(`echo_ui p95 ${heartbeat.p95Unanswered ? 'unanswered' : `${heartbeat.p95Ms} ms`} > ${P95_LIMIT_MS} ms`);
  }
  return { verdict: reasons.length === 0 ? 'does not block' : 'blocks', reasons };
}

// The thread pass rule over one spike's log and its presentation_events notifications (plan §3.6).
export function threadRule(log, notifications, threads) {
  const threadsDiffer = Number.isInteger(threads?.ipc) && Number.isInteger(threads?.ui) && threads.ipc !== threads.ui;
  const entered = log.filter((l) => l.event === 'presentation_call_entered');
  const events = log.filter((l) => l.event === 'presentation_event');
  const offIpc = entered.filter((l) => l.thread !== 'ipc' || l.tid !== threads?.ipc);
  const offUiLog = events.filter((l) => l.thread !== 'ui' || l.tid !== threads?.ui);
  const offUiNotifications = notifications.filter((n) => n.thread !== 'ui');
  const brief = (l) => ({ index: l.index, event: l.event, thread: l.thread, tid: l.tid });
  return {
    threads: threads ?? null,
    threadsDiffer,
    callsEntered: entered.length,
    eventLines: events.length,
    notifications: notifications.length,
    offIpc: offIpc.map(brief),
    offUiLog: offUiLog.map(brief),
    offUiNotifications: offUiNotifications.map((n) => ({ tMs: n.tMs, thread: n.thread, type: n.event?.type ?? null })),
    pass: threadsDiffer && entered.length > 0 && events.length > 0 && offIpc.length === 0 && offUiLog.length === 0
      && offUiNotifications.length === 0,
  };
}

// DS12's "an answer that waits for the host's UI thread", measured at the stdio level: a presentation_call answered
// after more than 100 ms and sent while an echo_ui was stalled more than 100 ms (sent at or after that echo's send and
// before its answer). calls: [{ label, method, sentMs, rxMs | null }].
export function waitedForUi(calls) {
  const stalls = calls
    .filter((c) => c.method === 'echo_ui' && Number.isFinite(c.sentMs))
    .map((c) => ({ from: c.sentMs, to: c.rxMs ?? Infinity }))
    .filter((s) => s.to - s.from > P95_LIMIT_MS);
  return calls
    .filter((c) => c.method === 'presentation_call' && c.rxMs !== null && c.rxMs !== undefined
      && c.rxMs - c.sentMs > P95_LIMIT_MS && stalls.some((s) => c.sentMs >= s.from && c.sentMs < s.to))
    .map((c) => ({ label: c.label, sentMs: c.sentMs, latencyMs: round(c.rxMs - c.sentMs) }));
}

// ddagrab to one PNG: captureArgs's source and filter, its encoder arguments replaced by the image2 single-file form.
export function pngCaptureArgs(title, outPng, region) {
  const base = captureArgs(title, outPng, { grabber: 'ddagrab', outputIdx: OUTPUT_IDX, region });
  const cut = base.indexOf('-c:v');
  if (cut < 0) throw new Error('captureArgs no longer ends with its encoder arguments');
  // -nostdin: no interaction on standard input (FFmpeg 9.1 ffmpeg documentation, option -stdin).
  return ['-nostdin', ...base.slice(0, cut), '-frames:v', String(CAPTURE_FRAMES), '-update', '1', '-y', outPng];
}

function selfTest() {
  const failures = [];
  const expect = (name, ok) => { if (!ok) failures.push(name); console.log(`${ok ? 'ok  ' : 'FAIL'} ${name}`); };
  const beats = (lat) => lat.map((l, i) => ({ sentMs: i * 100, rxMs: l === null ? null : i * 100 + l }));

  expect('percentile nearest rank: p95 of 1..20 is 19', percentile([...Array(20).keys()].map((i) => i + 1), 95) === 19);
  expect('percentile of nothing is null', percentile([], 95) === null);
  const quiet = heartbeatSummary(beats(Array(50).fill(2)));
  expect('a quiet heartbeat: p95 2 ms, 50 answered', quiet.p95Ms === 2 && quiet.answered === 50 && !quiet.p95Unanswered);
  const stalled = heartbeatSummary(beats([...Array(47).fill(2), ...Array(3).fill(4000)]));
  expect('3 stalled samples of 50 move p95 (rank 48)', stalled.p95Ms === 4000 && stalled.maxMs === 4000);
  const two = heartbeatSummary(beats([...Array(48).fill(2), ...Array(2).fill(4000)]));
  expect('2 stalled samples of 50 leave p95 (rank 48) alone', two.p95Ms === 2 && two.maxMs === 4000);
  const lost = heartbeatSummary(beats([...Array(40).fill(2), ...Array(10).fill(null)]));
  expect('unanswered samples count above every bar', lost.p95Unanswered && lost.maxUnanswered && lost.p95Ms === null);

  expect('returned and quiet: does not block', verdictOf({ returnedInWindow: true, heartbeat: quiet }).verdict === 'does not block');
  expect('not returned: blocks', verdictOf({ returnedInWindow: false, heartbeat: quiet }).verdict === 'blocks');
  expect('p95 over 100 ms: blocks', verdictOf({ returnedInWindow: true, heartbeat: stalled }).verdict === 'blocks');
  expect('unanswered p95: blocks', verdictOf({ returnedInWindow: true, heartbeat: lost }).verdict === 'blocks');
  const edge = heartbeatSummary(beats(Array(50).fill(100)));
  expect('p95 exactly 100 ms does not block', verdictOf({ returnedInWindow: true, heartbeat: edge }).verdict === 'does not block');

  const threads = { ipc: 10, ui: 20 };
  const goodLog = [
    { index: 0, event: 'presentation_call_entered', thread: 'ipc', tid: 10 },
    { index: 1, event: 'presentation_event', thread: 'ui', tid: 20 },
  ];
  expect('thread rule passes on ipc entries and ui events', threadRule(goodLog, [{ thread: 'ui' }], threads).pass);
  expect('an entry on the UI thread fails the thread rule', !threadRule(
    [{ ...goodLog[0], thread: 'ui', tid: 20 }, goodLog[1]], [{ thread: 'ui' }], threads).pass);
  expect('an event off the UI thread fails the thread rule', !threadRule(
    [goodLog[0], { ...goodLog[1], thread: 'ipc', tid: 10 }], [{ thread: 'ui' }], threads).pass);
  expect('a notification off the UI thread fails the thread rule', !threadRule(goodLog, [{ thread: 'ipc' }], threads).pass);
  expect('no entry at all fails the thread rule (vacuous)', !threadRule([goodLog[1]], [{ thread: 'ui' }], threads).pass);
  expect('equal thread ids fail the thread rule', !threadRule(goodLog, [], { ipc: 10, ui: 10 }).pass);

  const stall = { label: 'echo', method: 'echo_ui', sentMs: 1000, rxMs: 5000 };
  expect('a fast answer during a UI stall holds DS12', waitedForUi([stall,
    { label: 'p', method: 'presentation_call', sentMs: 2000, rxMs: 2003 }]).length === 0);
  expect('an answer held until the stall ends refutes DS12', waitedForUi([stall,
    { label: 'p', method: 'presentation_call', sentMs: 2000, rxMs: 5001 }]).length === 1);
  expect('a slow answer with no UI stall is not read as waiting', waitedForUi([
    { label: 'e', method: 'echo_ui', sentMs: 1000, rxMs: 1002 },
    { label: 'p', method: 'presentation_call', sentMs: 2000, rxMs: 2500 }]).length === 0);

  const args = pngCaptureArgs('T', 'F:/x/a.png', { x: 9, y: 38, w: 961, h: 600 });
  expect('png args: ddagrab source with the even-rounded region', args.includes('ddagrab=output_idx=0:framerate=60:draw_mouse=0:video_size=960x600:offset_x=9:offset_y=38'));
  expect('png args: no encoder, single-file image2 form', !args.includes('-c:v') && args.join(' ').endsWith('-frames:v 6 -update 1 -y F:/x/a.png'));
  const whole = pngCaptureArgs('T', 'F:/x/b.png', null);
  expect('png args: whole monitor has no region', whole.includes('ddagrab=output_idx=0:framerate=60:draw_mouse=0'));

  console.log(failures.length === 0 ? 'lane-w-window self-test: PASS' : `lane-w-window self-test: FAIL (${failures.join('; ')})`);
  return failures.length === 0 ? 0 : 1;
}

// ---- files and tools ----------------------------------------------------------------------------------------------

function readLog(file) {
  if (!fs.existsSync(file)) return [];
  return fs.readFileSync(file, 'utf8').split(/\r?\n/).filter((l) => l.trim() !== '').map((l, index) => {
    try {
      return { index, ...JSON.parse(l) };
    } catch {
      return { index, event: '(unparsed)', text: l };
    }
  });
}

function statOf(file) {
  const st = fs.statSync(file);
  return { path: rel(file), bytes: st.isDirectory() ? null : st.size, mtime: st.mtime.toISOString() };
}

function gitHead() {
  const head = spawnSync('git', ['rev-parse', 'HEAD'], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  const dirty = spawnSync('git', ['status', '--porcelain', '--untracked-files=no'], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  return { sha: head.status === 0 ? head.stdout.trim() : null, trackedChanges: dirty.status === 0 ? dirty.stdout.trim() !== '' : null };
}

function pngSize(file) {
  const b = fs.readFileSync(file);
  const signature = b.length >= 24 && b.readUInt32BE(0) === 0x89504e47 && b.toString('latin1', 12, 16) === 'IHDR';
  return signature ? { width: b.readUInt32BE(16), height: b.readUInt32BE(20) } : null;
}

// One ddagrab PNG, asynchronously (the heartbeat keeps running meanwhile); a run past 20 s is killed.
function capturePng(title, outPng, region) {
  const args = pngCaptureArgs(title, outPng, region);
  fs.mkdirSync(path.dirname(outPng), { recursive: true });
  if (fs.existsSync(outPng)) fs.rmSync(outPng);
  const startedMs = nowMs();
  return new Promise((resolve) => {
    let stderr = '';
    let killed = false;
    const child = spawn('ffmpeg', args, { stdio: ['ignore', 'ignore', 'pipe'], windowsHide: true });
    const timer = setTimeout(() => { killed = true; child.kill(); }, CAPTURE_TIMEOUT_MS);
    child.stderr.on('data', (chunk) => { stderr = (stderr + chunk.toString('utf8')).slice(-4096); });
    const done = (exitCode, spawnError) => {
      clearTimeout(timer);
      const written = fs.existsSync(outPng) && fs.statSync(outPng).size > 0;
      resolve({
        args: ['ffmpeg', ...args].join(' '),
        startedMs: round(startedMs), endedMs: round(nowMs()), exitCode, killed, spawnError: spawnError ?? null,
        written, bytes: written ? fs.statSync(outPng).size : null, sha256: written ? sha256File(outPng) : null,
        size: written ? pngSize(outPng) : null, stderrTail: stderr,
      });
    };
    child.once('error', (err) => done(null, err.message));
    child.once('close', (code) => done(code));
  });
}

// ---- a spike session ----------------------------------------------------------------------------------------------

async function openSession(name, bundle, settings, workRoot) {
  const workDir = path.join(workRoot, name);
  const session = {
    name, bundle, workDir, logFile: path.join(workDir, 'spike-log.jsonl'), calls: [], notifications: [],
    stray: { bytes: 0, lines: 0 }, exit: null, stopSent: false, editorOpen: false, title: null, region: null,
    windowMeasurements: [], launchError: null,
  };
  try {
    session.spawned = await launchSpike({
      exe: SPIKE_EXE,
      steps: { probe: 1, module: bundle, plugin: settings, mode: 'window' },
      mode: 'window',
      transport: 'stdio',
      recordDir: workDir,
      onStray: (bytes) => { session.stray.bytes += bytes.length; session.stray.lines += 1; },
    });
  } catch (err) {
    session.launchError = { ...errInfo(err), kills: err.kills ?? [] };
    session.dead = () => true;
    return session;
  }
  const { client, child } = session.spawned;
  session.ready = session.spawned.ready;
  session.exited = new Promise((resolve) => {
    child.once('exit', (code, signal) => { session.exit = { code, signal, tMs: round(nowMs()) }; resolve(session.exit); });
  });
  session.dead = () => session.exit !== null || client.closed;
  client.onNotification = (msg) => {
    if (msg.method === 'presentation_events') session.notifications.push({ tMs: round(nowMs()), ...msg.params });
  };
  // call: never rejects; the entry records send and receive times on the Node clock.
  session.call = (label, method, params = {}, timeoutMs = CALL_TIMEOUT_MS) => {
    const entry = { label, method, params, sentMs: round(nowMs()), rxMs: null, outcome: null };
    session.calls.push(entry);
    return client.call(method, params, { timeoutMs }).then(
      (result) => { entry.rxMs = round(nowMs()); entry.outcome = { kind: 'result', result }; return entry; },
      (err) => {
        let kind = 'closed';
        if (err instanceof TimeoutError) kind = 'timeout';
        else if (err instanceof RpcError) { kind = 'error'; entry.rxMs = round(nowMs()); }
        entry.outcome = { kind, error: errInfo(err) };
        return entry;
      },
    );
  };
  const load = await session.call('load', 'load', { modulePath: session.spawned.launch.modulePath });
  const supported = await session.call('presentation_supported', 'presentation_supported', {});
  session.loaded = load.outcome.kind === 'result';
  session.supported = supported.outcome.result?.supported === true;
  return session;
}

const responseOf = (entry) => (entry.outcome?.kind === 'result' ? entry.outcome.result?.response ?? null : null);

async function presentation(session, label, operation, request) {
  const entry = await session.call(label, 'presentation_call', { operation, request });
  return { entry, response: responseOf(entry) };
}

const performAction = (session, label, elementId, action) =>
  presentation(session, label, 'perform_presentation_action', { elementId, action });

// Polls get_operation_status until a terminal status or 2 s after the request was sent.
async function waitTerminal(session, label, sent) {
  const opId = sent.response?.operationId;
  let status = sent.response?.status ?? null;
  const out = { operationId: Number.isInteger(opId) ? opId : null, initialStatus: status, statusesSeen: [status], polls: 0 };
  if (!Number.isInteger(opId)) {
    return { ...out, status, terminal: false, completed: false, afterMs: null,
      reason: sent.response ? `no operationId (error ${sent.response.error?.code ?? '?'})` : `no response (${sent.entry.outcome?.kind})` };
  }
  let atMs = sent.entry.rxMs;
  const limit = sent.entry.sentMs + TERMINAL_LIMIT_MS;
  while (!TERMINAL.has(status) && nowMs() < limit && !session.dead()) {
    await sleep(POLL_MS);
    const s = await presentation(session, `${label}.status`, 'get_operation_status', { operationId: opId });
    out.polls += 1;
    if (!s.response || typeof s.response.status !== 'string') {
      out.statusesSeen.push(s.response?.error?.code ?? s.entry.outcome?.kind ?? 'no answer');
      break;
    }
    status = s.response.status;
    atMs = s.entry.rxMs;
    out.statusesSeen.push(status);
  }
  const afterMs = atMs === null ? null : round(atMs - sent.entry.sentMs);
  const terminal = TERMINAL.has(status) && afterMs !== null && afterMs <= TERMINAL_LIMIT_MS;
  return { ...out, status, terminal, completed: terminal && status === 'completed', afterMs };
}

async function openEditor(session) {
  const entry = await session.call('editor_open', 'editor_open', { topmost: true });
  const result = entry.outcome.result ?? null;
  session.editorOpen = entry.outcome.kind === 'result';
  session.title = typeof result?.title === 'string' ? result.title : null;
  return { outcome: entry.outcome.kind, result, error: entry.outcome.error ?? null };
}

// The window by its title, wholly on the primary monitor (FR-108, PD10). Throws with the reason.
function measure(session, when) {
  if (!session.title) throw new Error('editor_open returned no window title');
  const info = measureWindow(session.title);
  const m = { when, tMs: round(nowMs()), info };
  session.windowMeasurements.push(m);
  session.region = regionOnMonitor(info);
  m.region = session.region;
  return session.region;
}

async function stopSession(session) {
  if (!session.spawned) return;
  if (!session.dead()) {
    session.stopSent = true;
    await session.call('stop', 'stop', {}, STOP_TIMEOUT_MS);
  }
  const exit = await Promise.race([session.exited, sleep(EXIT_WAIT_MS).then(() => null)]);
  if (exit === null) {
    session.spawned.kill('lane W: no exit within 10 s after stop');
    await Promise.race([session.exited, sleep(EXIT_WAIT_MS)]);
  }
  session.spawned.client.close();
}

// ---- the realisations (FR-062) ------------------------------------------------------------------------------------

async function captureTwo(session, framesDir, slug, meta, frames) {
  const out = [];
  for (const kind of ['cropped', 'whole']) {
    const file = path.join(framesDir, `${slug}-${kind}.png`);
    const result = await capturePng(session.title, file, kind === 'cropped' ? session.region : null);
    const frame = { file: rel(file), kind, outputIdx: OUTPUT_IDX, region: kind === 'cropped' ? session.region : null, ...meta, ...result };
    frames.push(frame);
    out.push(frame);
  }
  return out;
}

async function runRealisation(session, spec, framesDir, frames) {
  const rec = { key: spec.key, elementId: spec.elementId, realisation: spec.what, closeBy: spec.close, spikeSession: session.name };
  measure(session, `before (${spec.key})`);
  rec.region = session.region;
  const firedBefore = readLog(session.logFile).filter((l) => l.event === 'popup_close_timer_fired').length;

  if (spec.close !== 'contract') {
    const arm = await session.call(`${spec.key}.popup_close_timer`, 'popup_close_timer', { afterMs: WINDOW_MS, close: spec.close });
    rec.closeTimer = { outcome: arm.outcome.kind, result: arm.outcome.result ?? null, error: arm.outcome.error ?? null };
  }

  const windowStart = nowMs();
  rec.windowStartMs = round(windowStart);
  const openPromise = performAction(session, `${spec.key}.open`, spec.elementId, 'open');

  const heartbeat = (async () => {
    const pending = [];
    for (let i = 0; i < BEATS; i++) {
      await sleepUntil(windowStart + i * HEARTBEAT_MS);
      pending.push(session.call(`${spec.key}.echo_ui#${i}`, 'echo_ui', { payload: i }, HEARTBEAT_TIMEOUT_MS));
    }
    return pending;
  })();

  const requests = (async () => {
    await sleepUntil(windowStart + HIGHLIGHT_AT_MS);
    const highlightSent = await performAction(session, `${spec.key}.highlight`, GAIN_CONTROL, 'highlight');
    const highlight = await waitTerminal(session, `${spec.key}.highlight`, highlightSent);
    const clearSent = await performAction(session, `${spec.key}.clear_highlight`, GAIN_CONTROL, 'clear_highlight');
    const clear = await waitTerminal(session, `${spec.key}.clear_highlight`, clearSent);
    return { highlight, clearHighlight: clear, pass: highlight.completed && clear.completed };
  })();

  const captures = (async () => {
    await sleepUntil(windowStart + CAPTURE_AT_MS);
    const subject = `${spec.what} (${spec.elementId}) open`;
    const two = await captureTwo(session, framesDir, `${spec.key}-popup`, { realisation: spec.key, subject, bundle: session.bundle }, frames);
    return two.map((f) => ({ file: f.file, kind: f.kind, startedInWindowMs: round(f.startedMs - windowStart),
      endedInWindowMs: round(f.endedMs - windowStart), written: f.written }));
  })();

  const open = await openPromise;
  rec.open = { sentMs: open.entry.sentMs, rxMs: open.entry.rxMs, outcome: open.entry.outcome.kind, response: open.response,
    error: open.entry.outcome.error ?? null };
  const openOpId = Number.isInteger(open.response?.operationId) ? open.response.operationId : null;
  rec.openOk = openOpId !== null && open.response?.status !== 'failed';

  const beatEntries = await heartbeat;       // every echo_ui sent; their answers settle below
  rec.requests = await requests;
  rec.frames = await captures;
  await sleepUntil(windowStart + WINDOW_MS);

  // ---- the close ----
  const terminalEvent = () => session.notifications.find((n) => n.event?.operationId === openOpId
    && (n.event?.type === 'action_completed' || n.event?.type === 'action_failed')) ?? null;
  const nthFired = () => readLog(session.logFile).filter((l) => l.event === 'popup_close_timer_fired')[firedBefore] ?? null;
  const close = { how: null, closed: false };
  if (spec.close === 'contract') {
    const sent = await performAction(session, 'c.close', spec.elementId, 'close');
    close.request = await waitTerminal(session, 'c.close', sent);
    close.closed = close.request.completed;
    close.how = close.closed ? "the contract's close, completed within 2 s" : 'not closed within 2 s';
  } else {
    const deadline = windowStart + CLOSE_LIMIT_MS;
    let fired = nthFired();
    while (nowMs() < deadline && !session.dead() && !(fired && (spec.close === 'close_editor' || (openOpId !== null && terminalEvent())))) {
      await sleep(100);
      fired = nthFired();
    }
    close.timerFired = fired;
    close.spikePopupReturnedField = fired ? { popupReturned: fired.popupReturned, keyedOnOperationId: fired.openOperationId,
      openOperationId: openOpId, note: 'keyed on the operationId the spike knew when the timer was armed; not used' } : null;
    if (spec.close === 'end_menu') {
      close.closed = fired !== null && openOpId !== null && terminalEvent() !== null;
      close.how = close.closed ? `EndMenu() from the close timer (endMenu ${fired.result?.endMenu}), popup() returned` : null;
    } else {
      session.editorOpen = !(fired?.result?.closed === true);
      const log = readLog(session.logFile);
      const editorCloseLine = fired ? log.find((l) => l.event === 'editor_close' && l.index < fired.index) ?? null : null;
      const lifecycle = session.dead() ? null : await presentation(session, 'b.get_lifecycle_status', 'get_lifecycle_status', {});
      close.editorCloseLine = editorCloseLine;
      close.lifecycle = lifecycle?.response ?? null;
      close.closed = fired?.result?.closed === true && editorCloseLine !== null && lifecycle?.response?.editorExists === false;
      close.how = close.closed ? 'EditorSession::close from the close timer (CFrame::close ends the modal session); '
        + 'editor_close logged, get_lifecycle_status editorExists false' : null;
    }
  }
  if (!close.closed) {
    close.how = close.how ?? `not closed within ${CLOSE_LIMIT_MS / 1000} s`;
    session.spawned.kill(`lane W: (${spec.key}) not closed; P1-22 containment`);
    close.containmentKill = true;
  }
  rec.close = close;

  // ---- popup return and heartbeat ----
  const beats = await Promise.all(beatEntries);
  rec.heartbeat = heartbeatSummary(beats.map((b) => ({ sentMs: b.sentMs, rxMs: b.outcome.kind === 'result' ? b.rxMs : null })));
  rec.heartbeat.sentInWindowMs = beats.map((b) => round(b.sentMs - windowStart));
  const ev = openOpId === null ? null : terminalEvent();
  const completedInResponse = open.response?.status === 'completed';
  let returnedInWindow = false;
  let atMs = null;
  if (completedInResponse) {
    returnedInWindow = true;
    atMs = round(open.entry.rxMs - windowStart);
  } else if (ev) {
    atMs = round(ev.tMs - windowStart);
    if (spec.close === 'contract' || !close.timerFired) {
      returnedInWindow = atMs <= WINDOW_MS;
    } else {
      const logEvent = readLog(session.logFile).find((l) => l.event === 'presentation_event' && l.operationId === openOpId
        && (l.type === 'action_completed' || l.type === 'action_failed'));
      returnedInWindow = logEvent !== undefined && logEvent.index < close.timerFired.index;
    }
  }
  rec.popupReturn = ev || completedInResponse
    ? { returned: returnedInWindow ? 'within the window' : 'after the window', atMsFromWindowStart: atMs,
      terminalEvent: ev ? { type: ev.event.type, status: ev.event.status, thread: ev.thread, tNs: ev.tNs } : 'status completed in the open response' }
    : { returned: 'not returned', atMsFromWindowStart: null };
  rec.returnedInWindow = returnedInWindow;
  Object.assign(rec, verdictOf({ returnedInWindow, heartbeat: rec.heartbeat }));
  rec.menuStillShown = 'pending: the main loop\'s frame judgement (P3-09 judgement.md)';
  return rec;
}

// ---- completeness and pass ----------------------------------------------------------------------------------------

function missingItems(r) {
  const missing = [];
  if (!r.environment?.ffmpegVersionLine) missing.push('ffmpeg version line');
  if (!Array.isArray(r.probeSchema?.elementIds)) missing.push('probe schema elements');
  if (!r.wrongStateRow) missing.push('popup_close_timer wrong-state row');
  for (const spec of REALISATIONS) {
    const x = r.realisations[spec.key];
    if (!x || x.error) { missing.push(`realisation ${spec.key}${x?.error ? ` (${x.error})` : ''}`); continue; }
    if (!x.openOk) missing.push(`(${spec.key}) open was not accepted`);
    if (!x.popupReturn) missing.push(`(${spec.key}) popup return`);
    if (x.heartbeat?.count !== BEATS || (x.heartbeat.p95Ms === null && !x.heartbeat.p95Unanswered)) missing.push(`(${spec.key}) echo_ui p95 / max`);
    if (!x.requests?.highlight || !x.requests?.clearHighlight) missing.push(`(${spec.key}) highlight / clear_highlight`);
    if (!x.close?.how) missing.push(`(${spec.key}) how it closed`);
    if (!x.verdict) missing.push(`(${spec.key}) verdict`);
  }
  const want = [...REALISATIONS.map((s) => `${s.key}-popup`), 'probe-platform-tooltip', 'std-highlight', 'std-inframe-tooltip'];
  for (const slug of want) {
    for (const kind of ['cropped', 'whole']) {
      const f = r.frames.find((x) => x.file.endsWith(`/${slug}-${kind}.png`));
      if (!f?.written || !f.sha256) missing.push(`frame ${slug}-${kind}.png`);
    }
  }
  if (r.fr060?.steps?.length !== FR060_STEPS.length) missing.push('FR-060 sequence');
  if (r.threadRules.length === 0) missing.push('thread rule');
  return missing;
}

function judgementMarkdown(frames, ffmpegLine) {
  const lines = [
    '# Lane W frame judgement (P3-09; FR-064, SC-015)',
    '',
    'Written by `specs/krate-demo-phase3/evidence/lane-w-window.mjs`. The main loop views each PNG and fills **Visible**',
    '(yes / no: is the subject visible in the frame) and **Description** (one line). The frames stay in `frames/`, so the',
    'user can re-judge any of them. A "no" on an overlay refutes DS8; a "no" on (b) fails FR-102 (FR-066 stops the run).',
    '',
    `FFmpeg: \`${ffmpegLine}\`; ddagrab output_idx ${OUTPUT_IDX} (the primary monitor, window-rect.mjs regionOnMonitor).`,
    '',
    '| Frame | Subject | Kind | SHA-256 | Visible | Description |',
    '|---|---|---|---|---|---|',
  ];
  for (const f of frames) {
    lines.push(`| \`${path.basename(f.file)}\` | ${f.subject} | ${f.kind} | ${f.sha256 ?? '(not written)'} |  |  |`);
  }
  return `${lines.join('\n')}\n`;
}

// ---- main ---------------------------------------------------------------------------------------------------------

async function main(argv) {
  if (argv.length === 1 && argv[0] === '--self-test') return selfTest();
  if (argv.length !== 0) {
    process.stderr.write(`unknown argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }
  const refuse = (reason) => { console.log(`lane-w-window: refused: ${reason}`); return 2; };
  if (process.platform !== 'win32') return refuse('lane W runs on the Windows desktop only');

  // 1. inputs
  for (const file of [SPIKE_EXE, path.join(REPO_ROOT, PROBE_BUNDLE), path.join(REPO_ROOT, STANDARD_BUNDLE)]) {
    if (!fs.existsSync(file)) return refuse(`${rel(file)} missing (built in build/krate-demo-probes by the phase gate)`);
  }
  // 2. busy machine
  try {
    const busy = busyMachine();
    if (busy) return refuse(`the machine is busy: ${busy}`);
  } catch (err) {
    return refuse(err.message);
  }
  // 3. and 4. FFmpeg with ddagrab, and its version line
  let ffmpegVersionLine;
  try {
    requireTool('ffmpeg/ddagrab', ['ffmpeg', '-hide_banner', '-h', 'filter=ddagrab'], 'Filter ddagrab');
    const version = requireTool('ffmpeg', ['ffmpeg', '-hide_banner', '-version'], 'ffmpeg version');
    ffmpegVersionLine = version.split(/\r?\n/)[0].trim();
  } catch (err) {
    return refuse(err.message);
  }
  console.log(`ffmpeg: ${ffmpegVersionLine}`);

  const runId = new Date().toISOString().replace(/[:.]/g, '-');
  const workRoot = path.join(WORK_ROOT, runId);
  const dirs = { p308: path.join(RECORDS, 'P3-08'), p309: path.join(RECORDS, 'P3-09'), p311: path.join(RECORDS, 'P3-11') };
  const framesDir = path.join(dirs.p309, 'frames');

  const record = {
    script: 'specs/krate-demo-phase3/evidence/lane-w-window.mjs',
    command: 'node specs/krate-demo-phase3/evidence/lane-w-window.mjs',
    startedAt: new Date().toISOString(),
    environment: {
      commit: gitHead(), windows: `${os.type()} ${os.release()}`, node: process.version, ffmpegVersionLine,
      ffmpegVersionExpected: '9.1 (P1-15)', ffmpegVersionMatches: /^ffmpeg version n?9\.1\b/.test(ffmpegVersionLine),
      apiVersion: readApiVersionFromHeader(), spikeExe: statOf(SPIKE_EXE),
      probeBundle: statOf(path.join(REPO_ROOT, PROBE_BUNDLE)), standardBundle: statOf(path.join(REPO_ROOT, STANDARD_BUNDLE)),
    },
    thresholds: { windowMs: WINDOW_MS, heartbeatPeriodMs: HEARTBEAT_MS, beats: BEATS, p95LimitMs: P95_LIMIT_MS,
      highlightAtMs: HIGHLIGHT_AT_MS, terminalLimitMs: TERMINAL_LIMIT_MS, closeLimitMs: CLOSE_LIMIT_MS,
      captureAtMs: CAPTURE_AT_MS, captureFrames: CAPTURE_FRAMES, outputIdx: OUTPUT_IDX },
    workRoot,
    realisations: {},
    frames: [],
    threadRules: [],
    sessions: [],
  };
  const sessions = [];
  const newSession = async (bundle, settings) => {
    const s = await openSession(`${settings === PROBE_SETTINGS ? 'probe' : 'standard'}-${sessions.length + 1}`, bundle, settings, workRoot);
    sessions.push(s);
    return s;
  };

  // 5. the probe spike, the schema, the wrong-state row, the editor and the interactive-desktop check
  let probe = await newSession(PROBE_BUNDLE, PROBE_SETTINGS);
  const abort = async (reason) => {
    for (const s of sessions) await stopSession(s);
    return refuse(reason);
  };
  if (probe.launchError) return abort(`the spike did not start: ${probe.launchError.message}`);
  if (!probe.loaded || !probe.supported) return abort(`load / presentation_supported failed on ${PROBE_BUNDLE}`);
  {
    const schema = await presentation(probe, 'probe.get_presentation_schema', 'get_presentation_schema', {});
    const ids = Array.isArray(schema.response?.elements) ? schema.response.elements.map((e) => e.id) : null;
    record.probeSchema = { elementIds: ids, count: ids?.length ?? null,
      sevenWithProbeIds: ids !== null && ids.length === 7 && PROBE_IDS.every((id) => ids.includes(id)) };
    const row = await probe.call('wrong-state row', 'popup_close_timer', { afterMs: WINDOW_MS, close: 'close_editor' });
    const code = row.outcome.kind === 'error' ? row.outcome.error.code : null;
    record.wrongStateRow = { params: { afterMs: WINDOW_MS, close: 'close_editor' }, expected: K_WRONG_STATE, outcome: row.outcome.kind,
      code, pass: code === K_WRONG_STATE };
  }
  const firstEditor = await openEditor(probe);
  record.firstEditorOpen = firstEditor;
  if (!probe.editorOpen) return abort(`editor_open {topmost: true} failed: ${JSON.stringify(firstEditor.error)}`);
  if (firstEditor.result?.topmost !== true) return abort('editor_open did not place the window topmost');
  try {
    measure(probe, 'interactive-desktop check');
    const check = await capturePng(probe.title, path.join(workRoot, 'desktop-check.png'), null);
    record.desktopCheck = { region: probe.region, frame: check };
    if (!check.written || check.exitCode !== 0) throw new Error(`ddagrab wrote no frame (exit ${check.exitCode}): ${check.stderrTail.trim().split(/\r?\n/).pop()}`);
  } catch (err) {
    return abort(`no interactive desktop: ${err.message}`);
  }
  console.log(`interactive desktop: "${probe.title}" at ${JSON.stringify(probe.region)} on output ${OUTPUT_IDX}`);

  if (fs.existsSync(framesDir)) fs.rmSync(framesDir, { recursive: true, force: true }); // this lane's own output only

  // the three realisations
  const ensureProbe = async () => {
    if (probe.dead()) {
      probe = await newSession(PROBE_BUNDLE, PROBE_SETTINGS);
      if (probe.launchError || !probe.loaded || !probe.supported) throw new Error('the relaunched probe spike did not load');
    }
    if (!probe.editorOpen) {
      const e = await openEditor(probe);
      if (!probe.editorOpen || e.result?.topmost !== true) throw new Error(`editor_open {topmost: true} failed: ${JSON.stringify(e.error)}`);
    }
  };
  for (const spec of REALISATIONS) {
    try {
      await ensureProbe();
      record.realisations[spec.key] = await runRealisation(probe, spec, framesDir, record.frames);
    } catch (err) {
      record.realisations[spec.key] = { key: spec.key, elementId: spec.elementId, error: err.message };
    }
    const x = record.realisations[spec.key];
    console.log(`(${spec.key}) ${spec.elementId}: ${x.error ? `ERROR ${x.error}` : `${x.verdict}; popup ${x.popupReturn.returned}; `
      + `echo_ui p95 ${x.heartbeat.p95Unanswered ? 'unanswered' : `${x.heartbeat.p95Ms} ms`}; highlight ${x.requests.pass ? 'pass' : 'fail'}; `
      + `closed: ${x.close.how}`}`);
  }

  // the platform tooltip (FR-063) on the probe bundle
  try {
    await ensureProbe();
    measure(probe, 'platform tooltip');
    const show = await waitTerminal(probe, 'tooltip.show', await performAction(probe, 'tooltip.show', GAIN_TOOLTIP, 'show_tooltip'));
    await sleep(SETTLE_MS);
    await captureTwo(probe, framesDir, 'probe-platform-tooltip',
      { realisation: 'platform tooltip', subject: 'platform tooltip (IPlatformFrame::showTooltip) of controls.gain_control', bundle: PROBE_BUNDLE }, record.frames);
    const hide = await waitTerminal(probe, 'tooltip.hide', await performAction(probe, 'tooltip.hide', GAIN_TOOLTIP, 'hide_tooltip'));
    record.platformTooltip = { show, hide, pass: show.completed && hide.completed };
  } catch (err) {
    record.platformTooltip = { error: err.message };
  }
  for (const s of sessions) await stopSession(s);

  // FR-060's sequence on the standard bundle
  const standard = await newSession(STANDARD_BUNDLE, STANDARD_SETTINGS);
  record.fr060 = { bundle: STANDARD_BUNDLE, steps: [] };
  try {
    if (standard.launchError || !standard.loaded || !standard.supported) throw new Error(`load / presentation_supported failed on ${STANDARD_BUNDLE}`);
    const schema = await presentation(standard, 'standard.get_presentation_schema', 'get_presentation_schema', {});
    record.fr060.schemaElementIds = Array.isArray(schema.response?.elements) ? schema.response.elements.map((e) => e.id) : null;
    const e = await openEditor(standard);
    if (!standard.editorOpen || e.result?.topmost !== true) throw new Error(`editor_open {topmost: true} failed: ${JSON.stringify(e.error)}`);
    measure(standard, 'FR-060 sequence');
    for (const step of FR060_STEPS) {
      const label = `fr060.${step.action}.${step.elementId}`;
      const result = await waitTerminal(standard, label, await performAction(standard, label, step.elementId, step.action));
      const row = { elementId: step.elementId, action: step.action, ...result };
      if (step.capture) {
        await sleep(SETTLE_MS);
        const two = await captureTwo(standard, framesDir, step.capture.slug,
          { realisation: 'FR-060 sequence', subject: step.capture.subject, bundle: STANDARD_BUNDLE }, record.frames);
        row.frames = two.map((f) => f.file);
      }
      record.fr060.steps.push(row);
    }
  } catch (err) {
    record.fr060.error = err.message;
  }
  record.fr060.completed = !record.fr060.error && record.fr060.steps.length === FR060_STEPS.length
    && record.fr060.steps.every((s) => s.completed);
  await stopSession(standard);

  // ---- threads and DS12 ----
  const ds12 = { refuted: false, reasons: [] };
  for (const s of sessions) {
    const logCopy = path.join(s.bundle === STANDARD_BUNDLE ? dirs.p311 : dirs.p308, `spike-log-${s.name}.jsonl`);
    fs.mkdirSync(path.dirname(logCopy), { recursive: true });
    if (fs.existsSync(s.logFile)) fs.copyFileSync(s.logFile, logCopy);
    const log = readLog(s.logFile);
    const rule = s.ready ? threadRule(log, s.notifications, s.ready.threads) : { pass: false, reason: 'the spike never became ready' };
    record.threadRules.push({ session: s.name, bundle: s.bundle, spikeLog: rel(logCopy), ...rule });
    const hung = s.calls.filter((c) => c.method === 'presentation_call' && c.outcome?.kind === 'timeout').map((c) => c.label);
    if (hung.length > 0) ds12.reasons.push(`${s.name}: presentation_call hang (10 s guard): ${hung.join(', ')}`);
    if (rule.offIpc?.length > 0) ds12.reasons.push(`${s.name}: presentation_call_entered off the RPC thread`);
    const waited = waitedForUi(s.calls);
    if (waited.length > 0) ds12.reasons.push(`${s.name}: answers that waited for the UI thread: ${waited.map((w) => w.label).join(', ')}`);
    const crashed = s.exit !== null && !s.stopSent && (s.spawned?.kills.length ?? 0) === 0;
    if (crashed) ds12.reasons.push(`${s.name}: the spike exited without stop or kill (code ${s.exit.code}, signal ${s.exit.signal})`);
    const stderrFile = path.join(s.workDir, 'spike-stderr.txt');
    record.sessions.push({
      name: s.name, bundle: s.bundle, workDir: s.workDir, launchError: s.launchError, ready: s.ready ?? null,
      title: s.title, windowMeasurements: s.windowMeasurements, exit: s.exit, stopSent: s.stopSent,
      kills: s.spawned?.kills ?? [], crashed, waitedForUi: waited, strayStdout: s.stray,
      probeRootRemovedBySpike: s.spawned ? checkRemoved(s.spawned.launch.probeRoot) : null,
      spikeStderr: fs.existsSync(stderrFile) ? fs.readFileSync(stderrFile, 'utf8').slice(-4096) : null,
      calls: s.calls, notifications: s.notifications,
    });
  }
  ds12.refuted = ds12.reasons.length > 0;
  record.ds12 = ds12;
  record.threadPass = record.threadRules.length > 0 && record.threadRules.every((t) => t.pass);
  record.threadSubstitution = THREAD_SUBSTITUTION;
  record.ds8 = 'pending: the main loop\'s frame judgement (P3-09 judgement.md): an overlay not captured refutes DS8';

  // ---- verdict ----
  const missing = missingItems(record);
  const failed = [];
  if (missing.length > 0) failed.push(`record incomplete: ${missing.join(', ')}`);
  if (record.realisations.b?.verdict !== 'does not block') failed.push(`(b) verdict "${record.realisations.b?.verdict ?? 'none'}" (FR-102)`);
  if (ds12.refuted) failed.push(`DS12 REFUTED: ${ds12.reasons.join('; ')}`);
  if (!record.threadPass) failed.push('thread rule');
  if (!record.fr060.completed) failed.push('FR-060 sequence not completed');
  if (record.probeSchema?.sevenWithProbeIds !== true) failed.push(`probe schema has ${record.probeSchema?.count ?? 'no'} elements, not the seven of SC-020`);
  if (record.wrongStateRow?.pass !== true) failed.push('popup_close_timer close_editor before the editor did not answer kWrongState');
  record.missing = missing;
  record.pass = failed.length === 0;
  record.finishedAt = new Date().toISOString();
  record.lastLine = record.pass
    ? `lane-w-window: PASS ((b) does not block; DS12 holds; thread rule holds; FR-060 completed; ${record.frames.length} frames to judge)`
    : `lane-w-window: FAIL (${failed.join('; ')})`;

  // ---- records ----
  const realisationSummary = Object.fromEntries(REALISATIONS.map((s) => {
    const x = record.realisations[s.key];
    return [s.key, x?.error ? { error: x.error } : x ? { verdict: x.verdict, reasons: x.reasons, popupReturn: x.popupReturn,
      echoUiP95Ms: x.heartbeat.p95Ms, echoUiP95Unanswered: x.heartbeat.p95Unanswered, echoUiMaxMs: x.heartbeat.maxMs,
      highlightPass: x.requests.pass, closed: x.close.how } : null];
  }));
  writeJson(path.join(dirs.p308, 'result.json'), {
    entry: 'P3-08', subject: 'popup realisations (FR-062, FR-102, SC-015, SC-020)', lastLine: record.lastLine,
    environment: record.environment, thresholds: record.thresholds, probeSchema: record.probeSchema,
    wrongStateRow: record.wrongStateRow, summary: realisationSummary, realisations: record.realisations,
    platformTooltip: record.platformTooltip, sessions: record.sessions.filter((s) => s.bundle === PROBE_BUNDLE).map((s) => s.name),
    detail: rel(path.join(dirs.p311, 'lane-w.json')),
  });
  writeJson(path.join(dirs.p309, 'frames.json'), {
    entry: 'P3-09', subject: 'ddagrab frames (FR-064)', ffmpegVersionLine, outputIdx: OUTPUT_IDX,
    judgement: rel(path.join(dirs.p309, 'judgement.md')), desktopCheck: record.desktopCheck, frames: record.frames,
  });
  fs.writeFileSync(path.join(dirs.p309, 'judgement.md'), judgementMarkdown(record.frames, ffmpegVersionLine));
  writeJson(path.join(dirs.p311, 'lane-w.json'), record);

  console.log(`records: ${rel(dirs.p308)}/result.json, ${rel(dirs.p309)}/ (frames.json, judgement.md, frames/), ${rel(dirs.p311)}/lane-w.json`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
