# Feature Specification: Krate Demo Phase 9: Capture Controller

**Spec slug:** `krate-demo-phase9`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 9 (lines 1241-1280: components :1247-1267, measurable outcomes
:1269-1276, "Does NOT" :1278, "Needs from the user" :1280). Decisions log Q3 (:67), Q7 (:75-76), Q12 with the Phase 1
ruling of 2026-12-14 (:87-91). Design decisions D4 (:385), D6 (:387, "Pre-roll sync slate to measure and correct
capture latency ... Phase 9"), D7 (:388). Architecture Overview: audio route (:337-341), capture (:343-346),
"Platform" (:348-349). Technology direction row "Capture" (:436). Research rows R14 to R16 (:471-473). Repository
Layout `src/capture/` (:540) and the demo-project media layout (:593). Dependency Graph: Phase 9 needs 1, 4 and 5
(:1997); Phase 10 (:1998) and Phase 15 (:2003) build on it. Cross-Cutting Constraints (:2112-2183). Review notes on
the slate: "Phase 9 may find a better one" (:2317-2318).
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §7.6 Audio output (:482-490), §13
Video and audio capture with §13.1 (:750-759), §13.2 (:761-773) and §13.3 (:775-785), §18 (:899-924, the capture lines
:909-913), §19.4 (:956-962), §20 "Audio/video capture" (:1003-1007), §21 Milestone 2 (:1044-1051).
**Depends on:** Phase 1 (the capture measurements P1-15 to P1-19 and the Q12 ruling, `specs/krate-demo-phase1/spec.md`
FR-083 :956-967, `specs/krate-demo/decisions/hosting.md` Q12 :199-203), Phase 4 (the project layout with one recording
per demo segment, `specs/krate-demo-phase4/spec.md` FR-097 :770-778 and Q8 :1224-1226; the recorder allowance DS8
:168-171; the secrets FR-080 :663-666), Phase 5 (the demo host, its protocol, its `HostAdapter` and the rule that no
message carries a screen position, `specs/krate-demo-phase5/spec.md` DS12 :209-211 and non-goal :84-85).
**Probe results read:** `specs/krate-demo/probes/results.md` P1-02 (:38-60, the absolute pacing schedule), P1-08
(:221-233, the WAV route), P1-09 (:235-291, the other audio routes), P1-13 (:375-401, known editor scale), P1-15
(:456-504, FFmpeg capture: gdigrab, ddagrab whole monitor, ddagrab editor rectangle), P1-16 (:506-564, direct capture
noted; C4: Desktop Duplication is monitor level), P1-17 (:566-592, the WAV-to-video start gap differs per run),
P1-18 (:594-612, native menus and tooltips are separate top-level windows), P1-19 (:614-632, unattended runs),
P1-22 (:693-706, crash and hang containment).
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-18. Verified against `feat/krate-demo` at `3523c84b1` (working tree clean).

---

## Overview

Phase 9 builds the `CaptureController` (plan §4 "Record plugin video and audio"; roadmap :1245) and its one recorder:
FFmpeg's `ddagrab` (Desktop Duplication) source, by the Phase 1 ruling on Q12 of 2026-12-14 (roadmap :87-91,
hosting.md :199-203). The controller records the real editor window in real time while the demo host plays the
plugin, and takes the plugin's sound from the WAV the host writes itself (D4), never from the recorder. Each recording
is one **take**: one demo segment, as Phase 4 fixed it (one `screen-recording` and one `plugin-audio` per demo
segment, FR-097). A take starts the host's WAV, starts the recorder, shows a host-drawn **sync slate** at a known
sample time before the segment's content (D6), lets the caller (Phase 10's engine, or this phase's lane driver) upload
the segment's schedule after the slate, shows a second slate after the content, stops both, and then runs the six
verifications of plan §13.3. Its result is a versioned **capture record**: the files, the measured capture latency
(the offset between the WAV's timeline and the video's), the capture markers with both their sample time and their
video time, every verification with its evidence, and the outcome. A take that fails any verification, or whose host
or recorder dies, is marked failed with its logs kept; it never yields a silently broken output (plan §13.3 :785).

The application stays free of AI and of network use: FFmpeg is a child process controlled through its arguments and
stdin, so the recorder needs no control connection and no secret (Phase 4 DS8, FR-080).
## Clarifications

### Session 2026-12-18

- Q: Which recorded-region modes ship? → A: `editor` only: the editor's client rectangle (P1-15 crop run, 2 of
  4036 frames dropped); no `editor-margin`, no `monitor`; the larger-frame cases and margin clipping of SC-003 drop
  out. [FR-020, FR-022, FR-035, SC-003, SC-018, SC-023]
- Q: How does the controller get and hold the editor's screen rectangle? → A: It measures the window through
  `src/capture/win32-query.ts` by the title it gave in `editor.open`, at `start` and again at `finish`; a move in
  between is caught by the finish measurement and the post-roll slate position; the host does not change. [FR-003,
  FR-023, FR-035, FR-047, SC-018, SC-023]
- Q: Which monitor? → A: The primary monitor only: `outputIdx` leaves the configuration, the DXGI output of the
  primary monitor is used, and a take whose client area is not wholly on it is refused with the new category
  `window_off_output`. [FR-020, FR-026, FR-053, SC-018, SC-023]
- Q: What does "resolution is configuration" mean? → A: DS11 as written: `videoSize` is required configuration
  reached through `contentScale`; a mismatching take is refused before it starts with `size_mismatch` and verification
  5 checks the size in the file; 1920 × 1080 and 2560 × 1440 are Phase 15 canvas sizes. [FR-020, FR-022, FR-044,
  SC-001, SC-011]
- Q: What does verification 3 require of a take with no audible interval? → A: The "at least one window above the
  floor" clause applies only when `audibleIntervals` is non-empty; with an empty list the WAV's structure is checked
  (frame count, rate, channels, finite samples) and the measured peak and RMS are recorded. [FR-042, FR-051, SC-002]
- Q: Notifications reported as not suppressed? → A: `notificationPolicy` defaults to `warn`, `refuse` is
  available by configuration; lane C9 records the state it reads with Do Not Disturb on. [FR-025, SC-011, SC-020]
- Q (2026-12-19, after lane C9): `SHQueryUserNotificationState` reads `QUNS_ACCEPTS_NOTIFICATIONS` with Windows 11
  Do Not Disturb on, so `refuse` would block every take. Keep it? → A: no. `warn` is the only policy; `refuse` and its
  preflight failure are removed, and `notifications_not_suppressed` is a warning name only. [FR-025, SC-020]
- Q: What baseline does FR-048's noise threshold use? → A: Only differences between consecutive frames that both lie
  after the slate is gone (from the first frame whose sub-rectangle no longer decodes the slate, plus one frame);
  `settleMs` is raised (default 500 ms) so that at least `minSettlePairs` (15) such pairs remain, refused or failed
  with `settle_too_short` otherwise. [FR-020, FR-048, FR-053, SC-019]
- Q: Where do the record and the take log live in a project? → A: Phase 9 adds no project kind; Phase 10 decides the
  paths it passes and embeds the record in `execution-log.json` by `$ref`; Phase 10's spec must name both paths.
  [FR-066, SC-022]
- Standing (Q12 ruling 2026-12-14): capture is FFmpeg `ddagrab` only, and Krate Demo is Windows-only. [FR-010, FR-011]
- Plan §13 D-1 (ruled 2026-12-18 by the user, as recommended): the slate is drawn by a DirectComposition topmost
  target on the editor's top-level window (PD1). [FR-031]
- Plan §13 D-2 (ruled 2026-12-18 by the user, as recommended): `child_process` is allowed in exactly
  `src/capture/seams.ts` (PD11), with a test case. [FR-016]
- Plan §13 D-3 (ruled 2026-12-18 by the user, as recommended): a title matching two windows is the refusal
  `window_title_ambiguous` before anything starts (PD4). [FR-002]
- Plan §13 D-4 (ruled 2026-12-18 by the user, as recommended): the build agent may run `capture-ffmpeg.test.ts` and
  `capture-win32.test.ts` outside the gate (plan 7.3). [SC-010, SC-021]
- Q: lane C9 run 1 failed 9 of 10 takes: at `framerate=60` on the 240 Hz primary panel ddagrab leaves empty frame
  slots and drops frames when the content moves. How is the recorder fixed? → A: capture at a fixed 240 and pick
  `<frameRate>` frames a second with the `fps` filter before `hwdownload` (user, 2026-12-19). [FR-011]

## Scope

In scope (roadmap :1247-1267):

- The `CaptureController` interface in `apps/krate-demo/src/capture/` with its operations, its take state machine,
  its configuration, and the capture record.
- The FFmpeg `ddagrab` recorder: preflight, start, progress and error detection, stop, consistent frame rate and
  region size; nothing else records video.
- The sync slate (D6): drawn by the demo host on its UI thread at a scheduled sample (a host protocol addition),
  found and decoded in the recording by the controller; the per-take latency measurement and its check.
- The six recorder verifications of plan §13.3, each a named check with evidence in the record.
- The failure path: host crash, hang or kill, recorder failure, editor closed, abort; logs preserved, take failed,
  recorder stopped, notes released.
- Capture markers stored with both the video timestamp and the sample time (roadmap :1267).
- What is captured, as plan §13.1 lists it: the real plugin window and its real UI updates; the real plugin audio
  (the host WAV); no host window other than the editor and no system audio (both optional in the plan and not
  required by anything); no desktop clutter (the recorded region, FR-022).
- The two items the Q12 ruling left open for this phase (roadmap :1253-1256), as the user ruled them (Clarifications,
  2026-12-18): the recorded region is the editor's client rectangle on the primary monitor and nothing else (FR-022,
  FR-026), and the controller finds and keeps the window's screen rectangle by measuring it through
  `src/capture/win32-query.ts` by the title it gave in `editor.open`, at `start` and again at `finish` (FR-023).
  "Resolution is configuration" means the recorded frame size `videoSize` (DS11, FR-020). A notification state that
  Windows reports as not suppressed gives a warning (FR-025).

**Non-goals** (roadmap "Does NOT" :1278, and what later phases own)

- No assembly, no narration, no trimming of the pre-roll, no applying the latency correction to a render, no canvas
  composition, no MP4 (Phase 15; roadmap :1600 "The capture-latency correction of Phase 9 applied here").
- No execution engine: no demo-file replay, no segment loop, no modes, no retries, no segment entry states, no
  `execution-log.json` (Phase 10). Phase 9 defines the capture section that log embeds (Contracts).
- No CLI command. `run` is Phase 10's; this phase's lane drives the controller through its TypeScript API.
- No manifest entries: the controller writes to the paths it is given; Phase 10 passes the FR-020 paths of Phase 4
  and records `screen-recording` and `plugin-audio` (their `replay: true` rows need a validated demo file,
  `apps/krate-demo/src/project/kinds.ts:79-91`).
- No presentation actions and no Presentation API traffic (Phase 12). The slate is a host drawing, not a plugin
  presentation element.
- No recorder other than FFmpeg `ddagrab` (Q12 ruling, roadmap :89-90); no Windows Graphics Capture or `PrintWindow`
  recorder (P1-16 notes them and builds neither); no audio recorded by the recorder (D4).
- No demo-file schema change, so `FORMAT.md` does not change; `capture_marker` already exists (Phase 7 DS10).
- No change to any plugin, no plugin bundle build, no pluginval, no screenshots.
- Nothing for macOS, Linux or WSL (Platform ruling 2026-12-15).

## Decisions this spec makes (DS)

- **DS1, one take per demo segment.** Phase 4 ruled one recording file per demo segment, started and stopped by
  Phase 9 (`specs/krate-demo-phase4/spec.md:146`, FR-097 :777). A take therefore holds one WAV, one video file and
  one capture record, each with its own slates and its own latency. Whole-run recording does not exist.
- **DS2, the controller owns the take's WAV start and stop.** The latency is the offset between the WAV's sample 0
  and the video's time 0, so the controller starts the host's process loop for the take (`HostAdapter.start(wavPath)`,
  `apps/krate-demo/src/host/index.ts:35`) and stops it (`stop()`, :36). The caller owns the segment's schedule and
  uploads it between `start` and `finish`, at or after the content start sample the controller returns.
- **DS3, the slate is a schedule entry.** "The host shows a pre-roll marker at a known sample time" (roadmap :1260):
  the slate is a new entry kind of the existing `schedule.upload` (today `param`, `noteOn`, `noteOff`,
  `apps/krate-demo/contracts/host-protocol/schedule-upload.schema.json:57-88`; `ScheduleEntry::Kind`,
  `apps/krate-demo/host/src/schedule.h:34`), applied on the sample clock like every other entry. The audio thread
  only publishes that the entry's sample was reached, through a lock-free queue as the parameter mirror does
  (`apps/krate-demo/host/src/mirror.h:1-12`); the UI thread draws. The host reports the draw in a new notification,
  `slate.drawn`, with the sample on the process loop's nominal clock at which the slate was on screen (block k is due
  at t0 + k × blockSize / sampleRate, `apps/krate-demo/host/src/process_loop.cpp:1667`). The protocol major stays 1:
  Phase 5 reserves a major change for an incompatible change (`specs/krate-demo-phase5/spec.md` FR-082 :577-580); the
  addition is advertised in the `host.ready` capabilities, and the controller refuses a take when the host does not
  advertise it (FR-041).
- **DS4, the slate covers the editor and says which take it is.** The slate is drawn over the editor's client area
  by the host, never by the plugin and never by the compositor. It encodes a per-take token with an error check, so
  "the correct window / source is captured" (plan §13.3) is proven by this take's own mark in the recorded frames,
  not by a window title. It takes no focus, receives no input, changes no plugin state and is removed after its
  hold time. Whatever lies under it during the pre- and post-roll is outside the segment's content.
- **DS5, two slates per take.** A pre-roll slate before the content measures the latency; a post-roll slate after
  the content measures it again. The pre-roll value is the take's correction; the post-roll value checks it (drift,
  a dropped stretch, a moved region). This answers R16 ("How should capture latency be measured and corrected?",
  roadmap :473) and is the measurement behind "after latency correction the audio / video offset is at most one
  frame" (roadmap :1274).
- **DS6, the offset definition is Phase 1's.** Offset = video time minus WAV time of the same instant, in ms; a
  negative value means the WAV started before the video (P1-17 Result, results.md:576). P1-17 measured that the start
  gap is set by when recording starts and differs per run (-9901.931633 ms in one run, -4770.811767 ms in another,
  results.md:588-591), which is why the slate measures it per take.
- **DS7, the recorder's settings are Phase 1's measured ones, with the pixel format pinned.** `ddagrab` with
  `output_idx`, `framerate`, `draw_mouse=0` and the region, `hwdownload,format=bgra`, `libx264 -preset ultrafast
  -crf 0`, `-progress pipe:1`, ended with `q` on stdin, into a Matroska file (P1-15 Procedure, results.md:466-467;
  `apps/krate-demo/probes/capture/ffmpeg-probe.mjs:91-109`). The editor-rectangle run of that command dropped 2 of
  4036 frames (results.md:498). libx264 takes no `bgra` input: FFmpeg 9.1 on the dev box lists its pixel formats as
  `yuv420p yuvj420p yuv422p yuvj422p yuv444p yuvj444p nv12 nv16 nv21 yuv420p10le yuv422p10le yuv444p10le nv20le gray
  gray10le` (`ffmpeg -hide_banner -h encoder=libx264`, 2026-12-18), and a `bgra` source encoded with the Phase 1
  arguments is auto-converted to `yuv444p(tv, progressive)` (measured 2026-12-18: `ffmpeg -f lavfi -i
  color=red:s=64x64:d=0.1,format=bgra -c:v libx264 -preset ultrafast -crf 0 -f null -`). So the Phase 1 runs encoded
  `yuv444p`, and this phase pins that same format explicitly (`-pix_fmt yuv444p`, FR-011) rather than leaving it to
  auto-selection. `-crf 0` is lossless in YUV, but the BGRA to limited-range YUV conversion rounds, so the file is
  **not** lossless in RGB: the slate pattern is built to survive that conversion (large cells, thresholded luminance,
  FR-031) and the slate codec is tested through it (SC-003, SC-010). The final MP4's codec is Phase 15's.
- **DS8, the recorder allowance stays empty and no secret is named.** FFmpeg is spawned with `node:child_process`,
  which the "no AI inside" check does not count as a network call (`tools/lint-demo-no-ai.js:561`); its output is a
  local file and its progress goes to `pipe:1`. `RECORDER_ALLOWANCE` (`tools/lint-demo-no-ai.js:71`) stays `[]` and
  the secret variable of Phase 4 FR-080 stays unnamed (Phase 4 DS8 :168-171 anticipated exactly this).
- **DS9, no screen position in any contract.** The rectangle the recorder crops to (measured by FR-023) lives only in
  the controller's memory and in the FFmpeg arguments of the take's log file. It is never in the host protocol (Phase
  5 DS12), the demo file, the catalog, the metadata, the Presentation API or the capture record. The record holds the
  region's size and the output index, never an offset.
- **DS10, the gate never records the desktop.** Every gate case runs on recorded facts, synthetic frames, a fake
  recorder process and the fake host (`apps/krate-demo/tests/helpers/fake-host.ts`, `fake-host-process.ts`). The
  fakes reach the controller only through injected seams (FR-016), the way Phase 5's fake host reaches the adapter
  through an injected `HostLauncher` (`apps/krate-demo/src/host/launcher.ts:17`;
  `apps/krate-demo/tests/helpers/fake-host-process.ts:9`), never through a fake executable on `PATH`: on Windows a
  Node script is not an `.exe`, and a `.cmd` shim cannot be spawned without a shell (Node's child_process docs,
  "Spawning .bat and .cmd files on Windows", https://nodejs.org/api/child_process.html, read 2026-12-18), which
  FR-011 forbids. Cases that need FFmpeg without a desktop are opt-in; cases that need the desktop are lanes.
- **DS11, "resolution is configuration" means the recorded frame size, fixed before the take (user ruling
  2026-12-18).** The roadmap (:1251-1252) and plan §13.2 (:773) make resolution and frame rate configuration, and the
  measurable outcome (roadmap :1273) compares the file's resolution with the configuration. A recording of the editor
  cannot be 1920 × 1080 unless the editor is that size, and the roadmap's canvas composition (Phase 15, roadmap
  :1598-1599 "Canvas composition": Profundum's editor is 960 × 600, the capture "is placed on a background ... never
  stretched") owns the output canvas. Phase 9's resolution is therefore the recorded frame size: the configuration
  holds `videoSize {width, height}` (required) and `contentScale` (the factor passed to Phase 5's
  `window.setContentScale`, `apps/krate-demo/contracts/host-protocol/window-setContentScale.schema.json:15-19`, range
  0.5 to 4). Before the recorder starts, the controller applies the scale, reads `window.info`, computes the editor
  region (FR-022) and refuses the take with `size_mismatch` when that region's size is not `videoSize`; verification 5
  compares the file's width and height with the configured `videoSize` (FR-044). The output canvas sizes the roadmap
  names as examples (1920 × 1080, 2560 × 1440) are Phase 15's canvas sizes.

## Existing repo pieces (verified 2026-12-18 at `3523c84b1`)

| File | What this phase reuses or changes |
|---|---|
| `apps/krate-demo/src/capture/index.ts:1-7` | The Phase 4 placeholder `CaptureController { component: 'capture' }`, "Built in Phase 9, which defines its operations". Changed: gains the operations of FR-001 |
| `apps/krate-demo/probes/capture/ffmpeg-probe.mjs` | Probe code, never shipped (:1-2). Precedents reused by rewriting test-first in `src/capture/`: FFmpeg lookup through `KRATE_DEMO_FFMPEG` then `PATH` with a named failure (:28-29, :63-83); the `ddagrab` arguments with a region (:87-109); first-frame timeout 20 s and quit grace 15 s (:39-42); start delay measured from spawn to the first report with frame > 0 (:24-26) |
| `apps/krate-demo/probes/capture/ffmpeg-progress.mjs:1-30` | The `-progress` report parser (keys `frame`, `fps`, `dup_frames`, `drop_frames`, `out_time_us`, `progress`); rewritten in TypeScript |
| `apps/krate-demo/probes/capture/window-rect.mjs:1-84` | The read-only window measurement by title (`FindWindowW`, `GetClientRect`, `ClientToScreen`, `MonitorFromWindow`, `GetMonitorInfoW`, `GetDpiForWindow`, physical pixels) and `regionOnMonitor` (primary monitor only, client area wholly on it). The model for `src/capture/win32-query.ts` (FR-023, FR-026) |
| `apps/krate-demo/probes/checks/no-input-injection.mjs:15-23, 56-58, 60` | The input-injection check: its `ROOTS` include neither `apps/krate-demo/src` nor `specs/krate-demo-phase9/evidence`; its one exemption is `window-rect.mjs` for the `node-user32-ffi` pattern only (Phase 1 ruling 2026-12-15, `specs/krate-demo-phase1/spec.md:385-390`); `langOf` classes only `.js` / `.mjs` / `.cjs` as `js`. Changed by FR-063 |
| `apps/krate-demo/src/host/index.ts:32-55`, `adapter.ts:292-298` | `HostAdapter`: `start(wavPath, {startSample})`, `stop()`, `uploadSchedule(items, {atSample})`, `panic()`, `onEvent`, `presentation.info()` / `focus()`; reused as it is, plus the slate entry and the `slate.drawn` event (FR-030 to FR-034) |
| `apps/krate-demo/src/host/launcher.ts:8-17`, `apps/krate-demo/tests/helpers/fake-host-process.ts:9, 64-69`, `fake-host-core.ts` | The injected `HostLauncher` seam and the fake host behind it. The seam is the model for FR-016; `FakeHostCore` is extended with slate entries and `slate.drawn` (New components) |
| `apps/krate-demo/fixture-plugin/src/fixture_processor.cpp:26, 168`, `resources/editor.uidesc:21, 29` | The fixture's voice level (0.1 · velocity · gain), its bypass silencing the voices, and its one `Gain` slider (tag 0): the audible and visible gain step lane C9 uses (SC-011) |
| `apps/krate-demo/src/host/types.ts:250-252, 268` | Host events `editor.closed {byUser}`, `host.error`, `host.exiting`; session outcomes `stopped`, `crashed`, `hung`, `killed`, `refused`, `version_mismatch`. The controller's failure path reads them |
| `apps/krate-demo/contracts/host-session/host-session.schema.json` | Phase 5's failed-run record (`outcome`, `exit`, the WAV path and frames). The capture record links it, never copies it |
| `apps/krate-demo/contracts/host-protocol/schedule-upload.schema.json:57-88` | Entry kinds `param`, `noteOn`, `noteOff`. Changed: gains `slate` (FR-030) |
| `apps/krate-demo/contracts/host-protocol/host-protocol.lock.json` | 26 methods and 9 notifications, pinned by `host-protocol-contract.test.mjs:168-175`. Changed: gains `slate.drawn` (FR-032) |
| `apps/krate-demo/contracts/host-protocol/editor-open.schema.json:18`, `window-info.schema.json:4, 26-47` | `editor.open {title}` (the orchestrator names the window); `window.info` reports sizes and scales, "never a screen position". Reused; unchanged |
| `apps/krate-demo/host/src/schedule.h:32-47` | `ScheduleEntry` and `Kind {Param, NoteOn, NoteOff}`. Changed: `Slate` |
| `apps/krate-demo/host/src/mirror.h:1-40` | The audio-to-UI queue pattern the slate signal follows (FR-031) |
| `apps/krate-demo/host/src/editor_window.h:38-101` | The editor's top-level window, its client size (`clientSize()` :82), "No screen position is read, stored or reported anywhere" (:6-7). Changed: the slate is drawn over its client area (FR-031); the no-position rule is kept |
| `apps/krate-demo/host/src/process_loop.cpp:1667` | The absolute block schedule t0 + offset(k × blockSize) that defines the nominal sample clock of `slate.drawn` |
| `apps/krate-demo/host/src/host_app.cpp:127`, `host_methods.cpp:251` | `host.ready` and `host.capabilities` carry `hostVersion` (`KRATE_DEMO_HOST_VERSION`); changed to advertise the slate (FR-033) |
| `apps/krate-demo/host/tests/` (`schedule_test.cpp`, `alloc_test.cpp`, `window_test.cpp`) | Gate cases `[krate-demo][host][schedule]`; hidden window cases `[.][krate-demo-host-window]`. New cases follow both forms (SC-008, SC-009) |
| `apps/krate-demo/src/engine/compile.ts:42, 205` | The compiled schedule's `markers` (`path`, `marker`, `atMs`, `sample`, `holdable`). The controller maps a marker's sample to video time (FR-050) |
| `apps/krate-demo/src/project/kinds.ts:73-91` | `execution-log`, `screen-recording` (`media/segments/<key>/screen-recording.mkv`), `plugin-audio` (`.../plugin-audio.wav`), keyed by demo segment. Unchanged; Phase 10 records them |
| `apps/krate-demo/package.json:13-14`, `vitest.host.config.ts` | `test:contracts` globs and the opt-in `test:host` pattern. Changed: the capture contract glob and an opt-in `test:capture` (FR-062) |
| `tools/lint-demo-no-ai.js:71, 561` | `RECORDER_ALLOWANCE = []`; `node:child_process` is not a hit. Unchanged (DS8) |
| `specs/krate-demo-phase5/evidence/lane-w5-window.mjs:20-21, 613-617` | The lane precondition "`ffmpeg -hide_banner -h filter=ddagrab` exits 0 and prints `Filter ddagrab`". Reused by the preflight (FR-010) and the lane |
| Root `CMakeLists.txt:688-689` | `apps/krate-demo/fixture-plugin` and `apps/krate-demo/host` targets; unchanged (no new native target) |

## Functional requirements

### A. The controller and the take

- **FR-001.** `CaptureController` (`src/capture/index.ts`) keeps `component: 'capture'` and offers: `preflight(env)`,
  `start(take)`, `finish(content)`, `abort(reason)`, `status()` and `onEvent(listener)`, and is constructed with the
  seams of FR-016. The plan stage fixes the exact signatures; nothing above the controller spawns FFmpeg. Source: roadmap :1248-1251 "programmatic start / stop;
  recording status and error detection"; plan §13.2 :767-768.
- **FR-002.** A take moves through `idle → starting → recording → finishing → completed | failed`, and to `failed`
  from any state on abort or a detected failure. `status()` returns the state, the frames written, the dropped and
  duplicated counts so far, and every error detected. One take at a time per controller; `start` during a take is
  refused by name. Source: plan §18 :909 "Capture start/stop status".
  **Amendment A-7 (plan §14, 2026-12-18):** PD4's split: caller mistakes are named refusals that write no record (for
  example `window_title_ambiguous`, D-3); FR-053's categories are take outcomes.
- **FR-003.** `start(take)` takes: an open host session (a `HostAdapter` whose editor is open), the title the caller gave in `editor.open`, the process configuration for the take (FR-006), the WAV path, the video path and the configuration (FR-020). In order it: runs
  the preflight (FR-010, FR-025); checks the editor is open (`window.info().open`); applies `contentScale` and checks
  the region's size (measured by title, FR-023, on the primary monitor, FR-026) against `videoSize` (DS11, FR-022); brings the window to the front (FR-024); applies the process
  configuration (FR-006) and starts the host's process loop on the WAV; starts the recorder; waits for the recorder's
  first frame (FR-012); reads the loop's position (`HostAdapter.stats()`, `samples`,
  `apps/krate-demo/src/host/index.ts:37`; `process-stats.schema.json:33`) at that moment and uploads the pre-roll
  slate (FR-030) at that position plus `slateLeadMs` (FR-020); waits for its `slate.drawn`; and returns the **content
  start sample**, the first sample after the slate's hold and the settle time (FR-021) at which the caller may place
  the segment's schedule. Source: roadmap :1260-1261; DS2, DS3.
- **FR-004.** `finish(content)` takes what only the caller knows once it has placed the content: the content end
  sample; the markers (FR-050); the **audible intervals** (`audibleIntervals`, sample ranges in which the caller's content is expected to sound, FR-042; an empty list is allowed); and the **visible changes** (`visibleChanges`, the samples of scheduled
  events whose effect the editor shows, FR-048). It uploads the post-roll slate after the content end, waits for its
  `slate.drawn` and its hold, stops the recorder (FR-013), stops the host's process loop, then runs the verifications
  (section E) and returns the capture record (section F). Every interval and sample it is given lies inside the
  content, else it is refused by name. Source: roadmap :1262-1264.
- **FR-005.** `abort(reason)` from any state: releases every note through the host (`panic()`), stops the recorder
  (FR-013), stops the process loop if the host still answers, and returns a record with outcome `failed`,
  category `aborted` and the reason. Source: plan §18 :913 "Cleanup that releases all MIDI notes and stops capture".
  **Amendment A-10 (plan §14, 2026-12-18):** `abort` with no take is the refusal `no_take` and writes no record (no
  record path exists).
- **FR-006.** A take runs only on a paced process loop. The process configuration the take carries is applied
  through `HostAdapter.configure()` (`apps/krate-demo/src/host/index.ts:34`), and `start` refuses the take with
  `host_not_realtime` before anything starts when the requested `pacing` or the effective `pacing` the host returns
  (`process-configure.schema.json:60, 81`; `apps/krate-demo/src/host/types.ts:64`) is not `realtime`. Reason: the
  nominal sample clock that `drawnSample` and every WAV time use (block k due at t0 + k × blockSize / sampleRate,
  `apps/krate-demo/host/src/process_loop.cpp:1667-1670`, applied only `if (paced)`) matches wall time, and so the
  video, only when the loop is paced; an unpaced take would make the latency and drift checks meaningless. Source:
  DS3, DS5.

### B. The recorder (FFmpeg `ddagrab`)

- **FR-010.** `preflight(env)` takes the environment explicitly (never reads or mutates `process.env` itself, so
  parallel test workers cannot race), finds FFmpeg and ffprobe in the folder named by `env.KRATE_DEMO_FFMPEG`, else
  on `env.PATH` (precedent `ffmpeg-probe.mjs:28-29, 63-83`), and confirms `ffmpeg -hide_banner -h filter=ddagrab`
  exits 0, prints `Filter ddagrab`, and lists the options the recorder passes: `output_idx`, `draw_mouse`,
  `framerate`, `video_size`, `offset_x`, `offset_y` (FFmpeg 9.1 prints all six; `ffmpeg -h filter=ddagrab` on the dev
  box, 2026-12-18). Any miss fails with `recorder_unavailable`, naming `KRATE_DEMO_FFMPEG`, `PATH` and the missing
  item. The application installs nothing. Source: roadmap :1248; Phase 5 lane W5 precondition 4.
- **FR-011.** The recorder spawns FFmpeg with an argument array (no shell): the `ddagrab` source with
  `output_idx`, `framerate=<frameRate>`, `draw_mouse=0` and the region of FR-022, then `-vf hwdownload,format=bgra`,
  `-c:v libx264 -preset ultrafast -crf 0 -pix_fmt yuv444p` (DS7), `-an`, `-progress pipe:1`, `-y`, and the absolute
  local video path. `dup_frames` is not passed: its default is true ("duplicate frames to maintain framerate (default
  true)", `ffmpeg -hide_banner -h filter=ddagrab` on the dev box, 2026-12-18), which is the setting Phase 1 measured
  (the probe's source string carries no `dup_frames`, `ffmpeg-probe.mjs:99`); its absence from a future FFmpeg is
  therefore not a preflight failure. Documentation: FFmpeg 9.1 "Gauss" (released 2026-11-20,
  https://ffmpeg.org/download.html), ddagrab (https://ffmpeg.org/ffmpeg-filters.html#ddagrab: "The filter exclusively
  returns D3D11 Hardware Frames ... an explicit hwdownload is needed"; `framerate` is a maximum; `video_size` /
  `offset_x` / `offset_y` capture "a subsection of the desktop"), `-pix_fmt`, `-progress` and `-stats_period`
  (https://ffmpeg.org/ffmpeg.html). Source: DS7; plan §13.2 :769, :773.
  **Ruling 2026-12-19 (user, after lane C9):** the source runs at a fixed capture rate of 240 (`framerate=240`) and
  `-vf` is `fps=<frameRate>,hwdownload,format=bgra`. Reason: `framerate` is a maximum, so at `framerate=60` on the
  dev box's 240 Hz primary panel ddagrab left 217 of about 3600 slots empty over 60 static seconds (33 ms gaps) and
  dropped frames whenever the content moved (lane C9 run 1: 9 of 10 takes failed, `frames_dropped`,
  `slate_not_found` at 27 of 28 frames, `duration_implausible` by a third of a frame). With the ruling, measured on
  the dev box 2026-12-19: 1800 of 1800 frames over 30 s and 1200 of 1200 over 20 s, every gap 16 or 17 ms, 0 dropped,
  speed 0.995x. The `fps` filter runs before `hwdownload`, so only `<frameRate>` frames a second are downloaded; on a
  monitor slower than 240 Hz ddagrab repeats frames (`dup_frames` default true) and `fps` picks one per slot. The
  record's `framerate` is the capture rate 240; the configured `frameRate` stays the file's rate (verification 5).
- **FR-012.** "Recording actually started" is the first `-progress` report with `frame > 0` within `startTimeoutMs`
  (default 10 000 ms; Phase 1 measured start delays of 598, 1130 and 1680 ms, results.md:479, :498, :487). The start
  delay (spawn to that report) is recorded. No report in time fails the take with `recorder_start_timeout` and stops
  FFmpeg. Source: plan §13.3 :778.
- **FR-013.** Stopping sends `q` on FFmpeg's stdin and waits for `progress=end` and exit code 0 within
  `quitGraceMs` (default 15 000 ms, `ffmpeg-probe.mjs:41-42`); past it the process is killed and the take fails with
  `recorder_killed`. FFmpeg's stderr tail (the last 64 KiB) and every progress report are kept in the take's log.
  Source: plan §13.3 :781 "Recording completed successfully".
- **FR-014.** An FFmpeg exit before `finish`, a report with a growing `drop_frames` above the bar of FR-044 while
  recording, or no report for `stallMs` (default 3 000 ms; reports come every 0.5 s by default, `-stats_period`) is a
  detected failure: the take moves to `failed` with `recorder_exited`, `frames_dropped` or `recorder_stalled`, the
  host's notes are released and the process loop stopped. Source: roadmap :1250 "recording status and error
  detection".
- **FR-015.** No FFmpeg process outlives its take, including when the Node process itself is terminated. Three
  mechanisms, each for the case it covers: (1) the controller kills its child on `abort` and on a failed take; (2) a
  Node `exit` listener kills it on an orderly Node exit (it does not run when Node is terminated, and a SIGKILL cannot
  have a listener: https://nodejs.org/api/process.html#signal-events); (3) for a hard kill of Node (TerminateProcess,
  `taskkill /F`), the recorder is spawned **not detached**, and libuv assigns every child that is not spawned with
  `UV_PROCESS_DETACHED` to a job object whose limits include `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`
  (`uv__job_create` and `uv_spawn` in libuv v1.x `src/win/process.c`,
  https://github.com/libuv/libuv/blob/v1.x/src/win/process.c, read 2026-12-18; Win32 job limits:
  https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-jobobject_basic_limit_information), so the system
  kills FFmpeg when Node's last handle to the job closes, which a terminated process's handles do. Node's own docs do
  not state this for non-detached children, and libuv leaves the child outside any job when
  `AssignProcessToJobObject` fails with `ERROR_ACCESS_DENIED` (same file), so it is proven by measurement, not assumed: SC-021 hard-kills a Node
  driver mid-recording and requires that no FFmpeg process of it remains within 5 s. The controller never sets
  `detached`. Source: plan §13.3 :785; cross-cutting "Never touch the user's real setup".
- **FR-016.** The controller reaches every external process through injected seams, each with a production default:
  a `RecorderLauncher` `(exe, args, env) → RecorderProcessLike` (stdin, stdout, stderr, `pid`, `kill()`, `exit`
  event), shaped like Phase 5's `HostLauncher` (`apps/krate-demo/src/host/launcher.ts:8-17`); a `MediaProbe` that
  returns ffprobe's JSON for a file (FR-044); and a `FrameSource` that yields the decoded frames of a file with their
  presentation timestamps (FR-035, FR-037). `preflight` takes `env` (FR-010) and a `ToolRunner` for the
  `-h filter=ddagrab` and `-version` queries; `win32-query.ts` (the window rectangle, the primary monitor and its DXGI output, the notification state) runs its PowerShell queries through the same `ToolRunner`. Gate fakes (DS10) reach the controller only through these seams; the
  production defaults are exercised only by the opt-in `test:capture` cases (FR-062), one of which runs the real
  lookup on `PATH`. Source: DS10; plan §13.2 :767-768.
  **Amendment A-6 (plan §14, 2026-12-18):** `child_process` is imported in `src/capture/seams.ts` only (PD11, D-2),
  pinned by a source-scan test case.

### C. Configuration and the recorded region

- **FR-020.** The configuration is: `frameRate` (integer 24 to 60, default 60, Q7 :75-76); `videoSize {width, height}`
  (even integers, required) and `contentScale` (DS11); the slate lead `slateLeadMs` (default 500 ms, FR-003), hold
  `holdMs` (default 500 ms) and settle `settleMs` (default 500 ms, raised from Phase 7's 300 ms,
  `specs/krate-demo-phase7/spec.md:300-301`, so that the noise baseline of FR-048 keeps its pairs) with
  `minSettlePairs` (default 15, FR-048); `uiResponseMs` (default 500 ms, FR-048); the timeouts of FR-012 to FR-014;
  the bars of FR-041, FR-044 and FR-045; `notificationPolicy` (FR-025). There is no region mode, no margin and no
  `outputIdx`: the region is the editor's client rectangle on the primary monitor (FR-022, FR-026), and a
  configuration that names any of them is refused by name before anything starts. `start` also refuses, with
  `settle_too_short`, a `settleMs` that holds fewer than `minSettlePairs` + 2 frames at `frameRate` (settleMs ×
  frameRate ÷ 1000, FR-048). The record carries the configuration it ran with. "Resolution" is the recorded frame size
  `videoSize`, fixed before the take and compared with the file (DS11). Source: roadmap :1251-1252 "Resolution ... and
  frame rate are configuration"; plan §13.2 :773.
  **Amendment A-9 (plan §14, 2026-12-18):** the bars of FR-041 (c), FR-044 and FR-045 (and the other bars of plan 3.3)
  are fixed and recorded in the record's `bars`, never configurable, so no caller can relax a verification bar; a
  configuration naming one is refused `invalid_configuration`.
- **FR-021.** The settle time between the pre-roll slate's removal and the content start, and between the content
  end and the post-roll slate, keeps slate and content apart in both the video and the WAV. Source: DS4.
  **Amendment A-11 (plan §14, 2026-12-18):** the post-roll slate is placed at `max(contentEnd + settleMs, loopSample +
  slateLeadMs)` (plan 3.12 finish step 1): `settleMs` is the minimum gap between content and slate, and a `finish`
  called after the content has played out places the slate at the earliest sample the loop can still take, instead of
  an upload the host refuses `ScheduleInPast`. No new name.
  **Amendment A-12 (user ruling 2026-12-24, Phase 10 lane C10):** the content starts on the first whole second of the
  host's sample clock at or after the pre-roll slate's removal + `settleMs`, so `settleMs` is the minimum gap here too.
  Every take of a demo then starts its content at the same sample, whatever the recorder's start-up delay was. Lane C10
  measured why: a start that moves inside the audio block shifts block-rate parameter work (nulls of -3 to -30 dB),
  and a plugin's state also moves with the time since the loop started (-54 dB at the same place in the block). With
  one common start sample the renders were identical. No new name and no new configuration member.
- **FR-022.** The recorded region is the editor's client rectangle, and only that (user ruling 2026-12-18; Phase 1
  measured it at 2 of 4036 frames dropped, P1-15 `ddagrab-crop`, results.md:494-503, inside the 0.1 % bar). There is
  no `editor-margin` mode, no `monitor` mode and no monitor-wide recording, so the desktop around the editor is never
  recorded (plan §13.1 :759; roadmap :1258-1259). A popup that is not opened through the Presentation API and reaches
  past the editor's edge is cut off; Phase 3's D7 routes the popups and tooltips a demo shows through the Presentation
  API inside the plugin frame (roadmap :388). The region's width and height are rounded down to even numbers, as the
  Phase 1 probe does (`ffmpeg-probe.mjs:104`), so that the recorded size is the same whatever pixel format a later
  step converts to (Phase 15's MP4 is likely 4:2:0, which needs even sizes); `yuv444p` itself (DS7) does not need it.
  Before the recorder starts, the region's size must equal `videoSize`, else the take is refused with `size_mismatch`
  (DS11). Notifications are handled by FR-025. Source: plan §13.1 :759; roadmap :1253-1256, :1258-1259.
- **FR-023.** Where the rectangle comes from and how it is kept (user ruling 2026-12-18): the controller measures the
  window through `src/capture/win32-query.ts` by the title the caller gave in `editor.open` (an input of `start`,
  FR-003), at `start` before the recorder is launched and again at `finish`, and at no other time during the take; the
  host does not change (no host method, flag or refusal for window moves, no coordinate on the wire, DS9). The two
  measurements must give the same screen rectangle and the post-roll slate must sit where the pre-roll slate did
  (FR-035); a difference fails the take with `window_moved` (`window_resized` for a size change), and a window that
  closed gives `window_closed` (FR-047). Window queries are read-only and send no input (FR-063). Source: roadmap
  :1255-1256 "a moved window breaks it".
- **FR-024.** Before the recorder starts, the controller asks the host to bring the editor window to the front
  (`window.focus`, Phase 5) and checks `visible` in the reply; a hidden window fails the take with
  `window_not_visible`. Source: plan §13.3 :779 "Correct window/source is captured".
- **FR-025.** Notifications (roadmap :1258-1259, plan §13.1 :759 "excludes irrelevant desktop clutter and
  notifications") are carried in the application, not only in a lane precondition. The preflight reads, read-only,
  the user's notification state with `SHQueryUserNotificationState` (shell32;
  https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shqueryusernotificationstate: it "checks
  the state of the computer for the current user to determine whether sending a notification is appropriate", and
  "Notifications should only be displayed if this API returns QNS_ACCEPTS_NOTIFICATIONS", the page's spelling of the
  enumeration value `QUNS_ACCEPTS_NOTIFICATIONS`), through the same read-only query route as the window rectangle (FR-023, FR-063). The state is written to the record. When it is `QUNS_ACCEPTS_NOTIFICATIONS`, the take records the named warning `notifications_not_suppressed` in the record's `warnings`, which Phase 10 reports; `notificationPolicy` accepts only `warn` (its default), and any other value is refused by name. **Ruling 2026-12-19 (user, after lane C9):** `refuse` is removed. Lane C9 read `QUNS_ACCEPTS_NOTIFICATIONS` with Windows 11 Do Not Disturb on (`records/lane-c9/notification-state.json`), so `refuse` could only block every take; the warning stays as information. Nothing in the application changes the setting. Whether Windows 11's Do Not Disturb moves this state off `QUNS_ACCEPTS_NOTIFICATIONS` is not documented on that page; lane C9 records the state it reads with Do Not Disturb on (SC-011). Source: plan §13.1 :759.
  **Amendment A-10 (plan §14, 2026-12-18):** a notification query that fails or times out is `unknown` and counts as
  not suppressed (the warning).
- **FR-026.** The recorded output is the primary monitor (user ruling 2026-12-18). The controller resolves the DXGI
  output that shows the primary monitor and passes its index as `ddagrab`'s `output_idx`; no `outputIdx` is
  configurable (FR-020). Before the recorder starts, the client rectangle measured under FR-023 must lie wholly on the
  primary monitor, else the take is refused with `window_off_output`, before the host's process loop or the recorder
  starts. Reason: the SDK window is created at virtual-screen (0, 0)
  (`extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/platform/win32/window.cpp:121-123`), the host
  never moves it (`apps/krate-demo/host/src/editor_window.cpp:158`, `SWP_NOMOVE`), and the Phase 1 probe accepts only
  a client area wholly on the primary monitor (`apps/krate-demo/probes/capture/window-rect.mjs:57-66`). The record
  holds the resolved output index, never an offset (DS9). Source: roadmap :1253-1256; DS9.

### D. The sync slate (D6)

- **FR-030.** `schedule.upload` gains the entry kind `slate`: `{ sample, kind: "slate", slateId, token, holdMs }`.
  `slateId` is unique within the run; `token` is an integer of the width the plan stage fixes (at least 24 bits).
  The host refuses a `slate` entry without an open editor (`editor_unavailable`, Phase 5 FR-076) and two slates whose
  holds overlap. Source: DS3.
  **Amendment A-4 (plan §14, 2026-12-18):** the overlap refusal is `InvalidParams` (-32602) at the entry's `/sample`,
  and `holdMs` is 100..5000 (`value_out_of_range`): no new host error name.
- **FR-031.** On reaching the entry's sample the audio thread publishes the entry to the UI thread through a
  fixed-capacity lock-free queue, allocating, locking and waiting on nothing; the audio thread never waits for the
  slate. The UI thread draws the slate over the editor window's client area, holds it for `holdMs`, and removes it.
  The slate pattern encodes `token` with an error check, is drawn by host code only (the plugin's view is not asked
  to draw it), takes no focus and receives no input. The pattern survives the encoder's colour conversion (DS7): its
  cells are large (the plan stage fixes the size, at least 8 × 8 physical pixels at the smallest editor zoom step)
  and black or white only, and the finder decides each cell by thresholding its mean luminance at mid-grey, so a
  rounding of a few code values cannot flip a cell. Source: roadmap cross-cutting "Threads"; D6.
- **FR-032.** The host sends one `slate.drawn` notification per slate: `slateId`, the scheduled sample, the sample
  on the nominal clock at which the slate was on screen (`drawnSample`), the sample at which it was removed, and
  `ok`; a slate the UI thread could not draw (the editor closed first) gives `ok: false` with the reason. The stamp
  is defined exactly: the UI thread paints the slate synchronously, then calls `DwmFlush`, which "blocks the caller
  until the next call to a Present method, when all of the Microsoft DirectX surface updates that are currently
  outstanding have been made" and "waits for any queued DirectX changes that were queued by the calling application
  to be drawn to the screen before returning"
  (https://learn.microsoft.com/en-us/windows/win32/api/dwmapi/nf-dwmapi-dwmflush, read 2026-12-18), then reads
  `steadyNowNs()` (`apps/krate-demo/host/src/host_clock.h:10-14`, the clock the process loop schedules on); the
  `drawnSample` is the loop's start sample plus round((that time − t0) × sampleRate / 10⁹), with t0 the loop's paced
  origin (`process_loop.cpp:1667-1670`, FR-006). The removal sample is stamped the same way after the slate is
  removed. The notification is in `host-protocol.lock.json` and has its schema. Source: DS3, FR-043.
  **Amendment A-3 (plan §14, 2026-12-18):** `slate.drawn` params are `{ slateId, run, scheduledSample, drawnSample,
  removedSample, paced, ok, reason }` (PD3).
- **FR-033.** `host.ready` and `host.capabilities` advertise the slate (the plan stage names the member), and the
  host version (`KRATE_DEMO_HOST_VERSION`) changes. Source: DS3; cross-cutting "a version check where it is read".
  **Amendment A-3 (plan §14, 2026-12-18):** the capability is `slate: { version: 1 }`, optional in the schema (PD3);
  the host version is `0.2.0`.
- **FR-034.** The `HostAdapter` gains the `slate` entry in its schedule items and the `slate.drawn` event type; both
  are checked against their schemas where they are read (the adapter's existing schema checks,
  `apps/krate-demo/src/host/schemas.ts`). Source: Phase 5 FR-080 to FR-089.
- **FR-035.** The slate finder reads the recording's frames through the `FrameSource` (FR-016, FR-037) and, for each
  slate, returns the first frame (index and video time) that shows the take's token, the number of consecutive frames
  that show it, the last such frame, and the slate's **position and size inside the frame**. It searches the whole
  frame. The recorded frame is the editor's client rectangle (FR-022), so the rectangle the pre-roll slate covers, the
  **editor sub-rectangle** of the take, is the whole frame (position (0, 0), size `videoSize`); every later check that
  reads the editor (FR-041, FR-048) reads that rectangle. A pre-roll slate that covers less than the whole frame or
  sits elsewhere in it, or a post-roll slate found at another position or size than the pre-roll slate's, fails the
  take with `window_moved` (or `window_resized` for a size change): together with the two measurements of FR-023 this
  catches a window that moved between them. A token other than the take's, or an error-check failure, is "not this
  take's slate". The sub-rectangle's position lives only in memory and in the take's log, never in the record (DS9).
  Source: DS4; roadmap :1270 "a known host-drawn slate is found in the first frames".
- **FR-036.** Latency: for each slate, offset = (video time of the first slate frame) − (`drawnSample` ÷ sampleRate ×
  1000), in ms (DS6), with video time as FR-037 defines it. The pre-roll offset is the take's correction; the
  post-roll offset is its check, and the residual = post − pre. Both offsets and the residual are in the record, and
  the named check `latency` passes when |residual| ≤ one frame period (1000 ÷ frameRate ms), else the take fails with
  `latency_drift`. Source: roadmap :1260-1261, :1274.
- **FR-037.** **Video time** is a frame's presentation timestamp in the file, never its index ÷ frameRate: frame
  indices are not 1 ÷ frameRate apart when frames are dropped (the editor-rectangle run wrote 4034 frames into
  67.500 s at 60/1, 4050 frame slots; the whole-monitor run 3986 frames into 67.834 s, 4070 slots; results.md:490,
  :501). The `FrameSource` decodes with `-fps_mode passthrough`, so the i-th piped frame is the i-th decoded frame and
  no frame is duplicated or dropped by the decoder's output (https://ffmpeg.org/ffmpeg.html, `-fps_mode`), and pairs
  each frame with its `best_effort_timestamp_time` from `ffprobe -select_streams v:0 -show_entries
  frame=best_effort_timestamp_time -of json` (https://ffmpeg.org/ffprobe.html), in ms. A frame count from the decode
  pipe that differs from ffprobe's fails verification 5 (`output_unreadable`). FR-036, FR-041, FR-045, FR-048 and
  FR-050 use this video time. Source: roadmap :1274.
  **Amendment A-1 (plan §14, 2026-12-18):** the `FrameSource` yields the **Y plane** (`-vf extractplanes=y -f rawvideo
  -pix_fmt gray`), measured to keep limited-range values; every frame check reads luminance only, so no RGB conversion
  is needed.

### E. Verifications (plan §13.3) and audio checks

Each verification is a named check in the record with `pass`, its measured values and its bar. Any failing check
fails the take.

- **FR-040 (1, started).** The first frame arrived within `startTimeoutMs` (FR-012); the start delay is recorded.
- **FR-041 (2, correct source).** The host advertises the slate (FR-033); the window was visible (FR-024); and:
  (a) the pre-roll slate is found with the take's token in at least `holdFrames − 2` consecutive frames (`holdFrames`
  = holdMs × frameRate ÷ 1000), and the post-roll slate likewise (else `slate_not_found`); (b) **"in the first
  frames"** (roadmap :1270): the pre-roll slate's first frame has video time − video time of the file's frame 0 ≤
  `slateLeadMs` + 500 ms (the default `-stats_period`, the most a first-frame report can lag the first frame,
  https://ffmpeg.org/ffmpeg.html) + `slateMarginMs` (default 1000 ms, covering the `stats()` round trip, the upload and
  the UI thread's draw); with the defaults that is 2000 ms, which is frame index ≤ 120 at 60 fps when no frame is
  dropped. The bound depends only on the file's own timeline and configured values, never on the slate's own offset.
  A later first frame fails with `slate_late`; (c) between the pre-roll slate's last frame and the post-roll slate's
  first frame, no frame's editor sub-rectangle (FR-035) is **uniform**, where uniform means every pixel's luminance
  lies within ±2 code values of the sub-rectangle's mean (one colour after the conversion rounding of DS7; the P1-15
  "uniform" share, results.md:487-491). The bar is zero uniform frames; one fails with `content_uniform`. The sub-rectangle is the whole frame (FR-035). Source:
  plan §13.3 :779; roadmap :1270.
- **FR-042 (3, audio present).** The host's WAV exists, its frame count equals the blocks processed times the block
  size, its sample rate and channel count equal the process configuration (Phase 5), and every sample is finite; the
  measured peak and RMS of the WAV are recorded (FR-051). Where the caller passes a non-empty `audibleIntervals` to
  `finish` (FR-004), audio must also be present: at least one 50 ms window inside the content has an RMS above
  `audioFloorDbfs` (default −60 dBFS), and every 50 ms window wholly inside each audible interval has an RMS above the
  floor. With an empty `audibleIntervals` (a segment that only selects a tab or highlights a control) neither floor
  clause applies: the structural checks above are the whole verification, the measured peak and RMS are recorded, and
  a silent take is not failed (user ruling 2026-12-18). The floor applies only where the caller marks sound as
  expected, so a demonstration of turning the gain down, bypassing or letting a note decay is not failed (the
  fixture's voice level is 0.1 · velocity · gain, `apps/krate-demo/fixture-plugin/src/fixture_processor.cpp:26`, and
  its bypass silences the voices, :168). Any miss fails with `audio_invalid`. Source: plan §13.3 :780; roadmap :1271.
- **FR-043 (4, completed).** FFmpeg ended with `progress=end` and exit code 0 after `q`, unkilled; no detected failure
  occurred during the take (FR-014); the host's session is still `ok` (no crash, hang, kill or `editor.closed`).
  Source: plan §13.3 :781.
- **FR-044 (5, readable).** ffprobe reads the file (`-show_streams -show_format -count_frames -of json`;
  https://ffmpeg.org/ffprobe.html): one video stream, codec `h264`, pixel format `yuv444p` (DS7), width and height
  equal to the configured `videoSize` (DS11), average frame rate equal to `frameRate`, the counted frame count equal
  to the frames FFmpeg reported and to the `FrameSource`'s count (FR-037); any miss fails with `output_unreadable`.
  The dropped-frame ratio `drop_frames ÷ (frames + drop_frames)` is at most 0.1 % (the bar Q12 applied, Phase 1
  FR-083 :945; the editor-rectangle run measured 2 of 4036, results.md:498); above it the take fails with
  `frames_dropped`, the same category FR-014 uses for the bar while recording. Source: plan §13.3 :782; roadmap :1273.
- **FR-045 (6, duration plausible).** The counted frames lie within ±0.5 % of the bounds the wall clock sets: at
  least (quit time − first-frame time) × frameRate, at most (exit time − spawn time) × frameRate (the P1-15 rule,
  results.md:499; Phase 1 FR-083 :946); else `duration_implausible`. **Amendment A-13 (user ruling 2026-12-25, Phase
  10 lane C10 run 2):** the upper bound ended at the quit time, but FFmpeg reads `q` only once per `-stats_period`
  (0.5 s) and records until it does (measured 48 to 527 ms after `q`), so all 53 finished takes of that run failed by
  1 to 11 frames. It now ends at the recorder's exit. The lower bound and the 0.5 % tolerance are unchanged. (The agreement of the video and WAV intervals
  between the two slates is the `latency` check of FR-036, category `latency_drift`, not part of this one.) Source:
  plan §13.3 :783.
- **FR-046 (not clipped).** The WAV's absolute sample peak is below full scale (|x| < 1.0) on every channel.
  Source: roadmap :1271 "peak below full scale".
- **FR-047 (window kept).** The editor stayed open, visible and of the same size through the take (no `editor.closed`,
  `window.info` at `finish` equals the one at `start`), and its screen rectangle, measured by title through
  `win32-query.ts` at `finish`, equals the one measured at `start` (FR-023); the post-roll slate sits where the
  pre-roll slate did (FR-035). A change fails the take with `window_closed`, `window_resized` or `window_moved`.
  Source: roadmap :1255-1256.
- **FR-048 (UI updates reach the recording).** Plan §13.1 (:754) and roadmap :1257 require "real plugin UI updates" in
  the capture, and `dup_frames` (DS7) fills a frozen source with repeated frames, so the controller checks that the
  editor's changes reach the file. Noise threshold, by the P1-15 method (results.md:490, :501: a threshold from a
  no-change interval): let F be the first frame after the pre-roll slate whose sub-rectangle (FR-035) no longer
  decodes the slate. Only pairs of consecutive frames that both lie after the slate is gone are counted, that is both
  with index ≥ F + 1; the pair of the slate's last frame and F, and the pair (F, F + 1), differ in nearly every pixel
  and are never counted. The threshold is the largest per-frame difference (the count of pixels whose luminance
  changed by more than 2 code values from the previous frame) over those pairs up to the content start, in which
  nothing is scheduled. At least `minSettlePairs` (default 15) such pairs must remain: `settleMs` is configured so
  that it holds at least `minSettlePairs` + 2 frames (FR-020, refused before the take with `settle_too_short`), and a
  take that measures fewer pairs fails with `settle_too_short`. For each visible change the caller passes to `finish`
  (`visibleChanges`, FR-004), mapped to video time with the pre-roll offset (FR-050), at least one frame whose video
  time lies in [t, t + `uiResponseMs`] differs from the last frame before t by more than that threshold. A visible
  change with no such frame fails the take with `ui_not_updating`. Source: plan §13.1 :754; roadmap :1257.
  **Correction 2026-12-19 (main loop, lane C9 run 2):** both edges move back by one frame period (1000 ÷ `frameRate`
  ms): the settle pairs end one frame period before the content start, and each change's reference is the last frame
  before t − one frame period. Reason: the pre-roll offset aligns audio and video only to ±1 frame (SC-011's bar), and
  the frame times have 1 ms resolution, so a change can show in a frame stamped just before its computed t. Run 2
  measured it twice on the fixture: take 4's first gain change, scheduled at the content start (video ≈ 2017 ms),
  showed in frame 121 at 2017 ms and was counted as settle noise (threshold 3938, both changes then "not seen"); take
  3's second change, computed at 3233.7 ms, showed in frame 194 at 3233 ms, which became its own reference (difference
  0). Each change is still a 3938-pixel difference in the gain control; a frozen editor still differs by 0 and fails.

### F. Markers, the record and the failure path

- **FR-050.** For each marker the caller gives (its JSON path, its name and its effective sample, from the compiled
  schedule, `src/engine/compile.ts:42, 205`, or the engine's effective time of a delayed marker, Phase 7 DS10), the
  record stores the sample time and the video time: video ms = sample ÷ sampleRate × 1000 + the pre-roll offset, and
  the index of the frame it falls in, which is the last frame whose video time (FR-037) is at or before it. A marker
  outside the take's content is refused by name. Source: roadmap :1267.
- **FR-051.** The capture record (Contracts) is returned by `finish` and `abort` and written as JSON to the path the
  caller gives. It holds: schema version; outcome `completed` or `failed`; a failure category from the closed list of
  FR-053 when failed; the configuration; FFmpeg's and ffprobe's version strings and the FFmpeg arguments as a
  structured list in which the `ddagrab` source is stored as its option names and non-positional values only
  (`output_idx`, `framerate`, `draw_mouse`, the `video_size` width and height), never `offset_x` / `offset_y`
  (DS9); the video and WAV paths, sizes and SHA-256; the start delay; the content start and end samples; both slates
  (scheduled, drawn and removed samples, first and last frame with their video times, consecutive frames, offset);
  the residual; the markers; the six verifications and the checks of FR-036, FR-046, FR-047 and FR-048 with
  evidence; the notification state and the `warnings` (FR-025); the measured peak and RMS of the WAV (FR-042); the resolved output index (FR-026); the dropped and duplicated counts; the path of the
  host's `host-session.json` when the host session ended; and the path of the take's log. Source: roadmap :1261
  "writes it to the execution log for the compositor"; plan §18 :909-910.
- **FR-052.** The take's log is a JSON-lines file beside the record holding every progress report, the stderr tail,
  each state change with its time, and each host event the controller acted on. It is kept for every take, failed or
  not. Source: plan §13.3 :785 "preserve logs".
- **FR-053.** Failure categories (closed list), each produced by exactly one check clause:
  **Ruling 2026-12-19 (user, after lane C9):** `notifications_not_suppressed` leaves this list (26 names); it is a
  warning name only, since `refuse` is removed (FR-025).
  **Amendment A-10 (plan §14, 2026-12-18):** the table gains these producers (no new category; the closed list and the
  schema enum are unchanged): `window_closed` from an editor not open at `start` (`window.info` `open` false) or no
  window with the title at start step 5, from `slate.drawn ok: false, reason: editor_closed`, and from a finish
  `window.info` with `visible` false (FR-047; evidence `visibleFinish`); `slate_not_found` from `slate.drawn ok:
  false` with `editor_unavailable`, `not_reached`, `signal_overflow` or `compositor_failed`, from no `slate.drawn`
  within its timeout, and from a second `ScheduleInPast` refusal of a slate upload, the host's reason or error kept
  verbatim in the failure message, in `slates.<slate>.hostReason` and in the take log; `size_mismatch` from an
  `unsupported` `setContentScale` answer at start step 4. Each producer has a `capture-controller.test.ts` or
  `capture-notifications.test.ts` case.

  | Category | Produced by |
  |---|---|
  | `recorder_unavailable` | FR-010 lookup or `ddagrab` option miss |
  | `host_not_realtime` | FR-006 |
  | `size_mismatch` | FR-022 region size ≠ `videoSize` before recording |
  | `window_off_output` | FR-026 client rectangle not wholly on the primary monitor, before anything starts |
  | `settle_too_short` | FR-020 `settleMs` holds fewer than `minSettlePairs` + 2 frames, before anything starts; FR-048 fewer than `minSettlePairs` measured pairs |
  | `slate_unsupported` | FR-041 capability (FR-033) missing, before any recorder starts |
  | `window_not_visible` | FR-024 |
  | `recorder_start_timeout` | FR-012 (verification 1) |
  | `recorder_exited` | FR-014 exit before `finish`; FR-043 exit code ≠ 0 or no `progress=end` (verification 4) |
  | `recorder_stalled` | FR-014 no report for `stallMs` |
  | `recorder_killed` | FR-013 quit grace exceeded |
  | `frames_dropped` | FR-014 while recording, and FR-044 dropped-frame ratio (verification 5) |
  | `slate_not_found` | FR-041 (a) (verification 2) |
  | `slate_late` | FR-041 (b) (verification 2) |
  | `content_uniform` | FR-041 (c) (verification 2) |
  | `audio_invalid` | FR-042 (verification 3) |
  | `audio_clipped` | FR-046 |
  | `output_unreadable` | FR-044 every clause but the dropped-frame ratio, and FR-037 (verification 5) |
  | `duration_implausible` | FR-045 (verification 6) |
  | `latency_drift` | FR-036 `latency` check, absolute residual > one frame period |
  | `window_closed`, `window_resized`, `window_moved` | FR-047, FR-035 |
  | `ui_not_updating` | FR-048 |
  | `host_failed` (with Phase 5's session outcome) | FR-054 |
  | `aborted` | FR-005 |

  When several checks fail, the record lists every failing check and its category; the take's `category` is the
  first in the order the checks run (preflight, start, recording, the verifications 1 to 6, then FR-036, FR-046 to
  FR-048). Source: plan §18 :911 "Clear error categories".
- **FR-054.** When the host crashes, hangs or is killed during a take (the `HostAdapter`'s outcome, Phase 5 FR-091),
  the controller stops the recorder, keeps the partial video, the partial WAV, its log and the host-session record,
  and returns a `failed` record with `host_failed`; it never reports `completed` and never deletes a file. A failed
  take's files are marked unusable by its record alone (Phase 7 DS9 "the segment's recordings are not usable").
  Source: roadmap :1265-1266, :1275.
- **FR-055.** A failed take leaves no note on: `panic()` runs before the process loop stops whenever the host still
  answers, and a dead host holds no notes. Source: plan §18 :913, :924.

### G. Contracts, tests and tooling

- **FR-060.** `apps/krate-demo/contracts/capture/capture-record.schema.json`, `$id`
  `urn:krate-demo:capture-record:v1`, `schemaVersion` 1, `additionalProperties: false` on every object, with valid
  and invalid fixtures and a `node --test` file; no member can hold a screen offset or position (an invalid fixture
  carrying one is rejected). Source: cross-cutting "Every contract is a versioned schema"; DS9.
- **FR-061.** The host-protocol additions (FR-030, FR-032, FR-033) come with schemas, fixtures and the lock file
  change, and `host-protocol-contract.test.mjs` pins the new lists.
- **FR-062.** Gate tests are vitest cases under `tests/unit/` and the contract tests; they spawn no FFmpeg, open no
  window and use no desktop (DS10). The real-FFmpeg cases that need no desktop (encoding synthetic slate frames
  through the recorder's encoder arguments and reading them back with ffprobe and the slate finder) are an opt-in
  `test:capture` vitest config in the pattern of `vitest.host.config.ts`, using a desktop-free source (`-f lavfi -i
  testsrc2`) in place of `ddagrab` and otherwise the recorder's own spawn path. Source: cross-cutting "Lanes that need
  the user are never run by an agent".
- **FR-063.** The input-injection check (`apps/krate-demo/probes/checks/no-input-injection.mjs`) gains two roots:
  `{ root: 'apps/krate-demo/src', exts: ['.ts'] }` and `{ root: 'specs/krate-demo-phase9/evidence', exts: ['.js',
  '.mjs', '.json'] }` (today's `ROOTS`, :15-23, hold neither). Its `langOf` (:60) classes only `.js` / `.mjs` /
  `.cjs` as `js`, so `.ts` would fall under `other` and the js-only patterns (`node-input-package`,
  `node-user32-ffi`, :47-53) would not run; `langOf` is extended to class `.ts` as `js`. The production read-only
  queries (the window rectangle of FR-023, the primary monitor and its output of FR-026, and the notification state of FR-025) use the route the probe
  uses: Windows PowerShell with `Add-Type` / `DllImport`, spawned through `node:child_process`
  (`apps/krate-demo/probes/capture/window-rect.mjs:7-12, 14-30`), so no npm dependency is added (`package.json`
  dependencies: `ajv` only). That route names `user32.dll` inside a string, so the one file that holds it
  (`src/capture/win32-query.ts`) gets an exemption for `node-user32-ffi` only, in the form of the Phase 1 ruling
  (`no-input-injection.mjs:56-58`); every other pattern still scans it, and the self-test gains a case proving it (an
  injected `SendInput` text in that file is still caught). Any desktop query in a Phase 9 lane script reuses that
  file, so the evidence root needs no exemption. Source: cross-cutting "no input injection anywhere".
- **FR-064.** No orchestrator source outside tests names a plugin (`tools/lint-demo-plugin-names.js`), and the "no AI
  inside" check is green with `RECORDER_ALLOWANCE` empty (DS8).
- **FR-065.** The native changes compile with zero warnings (`tools/check-build-warnings.js` on the log), are
  clang-tidy clean on the changed files (Phase 5's `krate-demo` tidy target, Phase 5 DS14), and keep
  `host-source-rules.test.mjs` green (no input call, no allocation in the audio-loop translation units).
- **FR-066.** Phase 9 adds no project kind and no manifest entry (user ruling 2026-12-18). The controller writes the
  capture record (FR-051) and the take's log (FR-052) to two separate absolute paths the caller gives, and writes no
  other file besides the video and the WAV; Phase 4's layout (FR-020 there, FR-097) and
  `apps/krate-demo/src/project/kinds.ts` are unchanged by this phase. Handoff: Phase 10 decides both paths it passes,
  and embeds the record in `execution-log.json` by `$ref` (Contracts); Phase 10's spec must name both paths. Source:
  Phase 4 FR-097; Contracts.

## Success criteria

Every SC is on Windows. Gate SCs run in the orchestrator lane (`npm run lint`, `typecheck`, `test`, `test:contracts`,
`check:no-ai`, `check:plugin-names`) or the native lane: a capped build (`-m:2 /nr:false`) of `krate_demo_host` and
`krate_demo_host_tests` in the phase tree `build/krate-demo-probes` (both install options OFF, Phase 5 lane P5,
`specs/krate-demo-phase5/evidence/lanes.md:30`; the host targets install nothing, so agents build them), then
`node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter
'[krate-demo]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_host_tests`. `run-gate.js`
refuses any filter term without the four timing exclusions (`tools/run-gate.js:91-93`), and the filter keeps out
`KrateDemoHost_RealtimePacingBound` (`[krate-demo][host][performance]`,
`apps/krate-demo/host/tests/pacing_test.cpp:269`), which is lane T9's.

Each gate vitest case reaches FFmpeg, ffprobe and the frame decoder only through the FR-016 seams, and the environment
only through `preflight(env)`; no gate case mutates `process.env` or puts a file on `PATH`.

- **SC-001 (verifications).** Each of the six verifications of plan §13.3 (FR-040 to FR-045) has passing vitest
  cases and injected-failure cases that the controller catches with the FR-053 category named (roadmap :1272). The
  cases, 7 passing + 12 injected = **19 cases, 19 pass**:
  - Verification 1: pass; injected no first frame (`recorder_start_timeout`).
  - Verification 2: pass; pass with the pre-roll slate's first frame exactly at the FR-041 (b) bound; injected a
    foreign token (`slate_not_found`), a missing slate (`slate_not_found`), the pre-roll slate's first frame one frame
    period past the bound (`slate_late`), an all-uniform editor sub-rectangle between the slates (`content_uniform`).
  - Verification 3: pass; injected a truncated WAV (`audio_invalid`), one 50 ms window at −61 dBFS inside an audible
    interval (`audio_invalid`).
  - Verification 4: pass; injected FFmpeg exit 1 before `q` (`recorder_exited`).
  - Verification 5: pass; injected ffprobe failing (`output_unreadable`), a size other than `videoSize`
    (`output_unreadable`), a dropped-frame ratio of 0.2 % (`frames_dropped`).
  - Verification 6: pass; injected a frame count 1 % below the lower bound (`duration_implausible`).
- **SC-002 (audio).** vitest cases on synthetic WAVs: a peak of 1.0 fails with `audio_clipped`, 0.999 passes; with a
  non-empty `audibleIntervals`, an audible interval at −61 dBFS RMS fails, −59 dBFS passes; a −90 dBFS stretch outside
  every audible interval passes while one window of the content is above the floor; content with no window above the
  floor fails; a NaN sample fails; with an **empty** `audibleIntervals`, a WAV that is silent throughout (−120 dBFS)
  passes verification 3 and the record holds its measured peak and RMS, a loud WAV passes with its measured values
  recorded, and a truncated WAV, a wrong rate or channel count or a NaN sample still fails with `audio_invalid`
  (roadmap :1271; FR-042).
- **SC-003 (slate codec and location).** vitest: every token of a 1 000-token sample decodes back from synthetic
  frames at the region sizes of the five editor zoom steps of a 960 × 600 editor, **after** each frame went through
  the encoder's colour conversion in software (BGRA → `yuv444p` limited range → BGRA, rounded to 8-bit, the BT.601
  matrix the plan stage confirms against ffprobe's `color_space` of an SC-010 file); a frame with one flipped cell
  fails the error check; a frame of another token is "not this take's slate" (FR-035). Location: a slate covering the
  whole frame is found at position (0, 0) with the size of the frame; a pre-roll slate found covering less than the
  whole frame, or at another position, yields `window_moved` (another size `window_resized`); a post-roll slate drawn
  10 pixels right of the pre-roll slate (clipped by the frame edge) yields `window_moved`, one of another size
  `window_resized`.
  **Amendment A-2 (plan §14, 2026-12-18):** the software conversion is BGRA to limited-range Y (the finder's input)
  rather than BGRA to `yuv444p` to BGRA; the matrix question is moot for a black-and-white slate (PD2: Y is 16 / 235
  under any matrix, and ffprobe reports `color_space=unknown`).
- **SC-004 (latency and markers).** vitest on synthetic frame sequences with presentation timestamps (FR-037) and a
  known shift: the computed offsets are exact to the frame; a post-roll 2 frames off yields `latency_drift`, 1 frame
  off passes; a sequence with 1 dropped frame (one timestamp gap) and one with 3 dropped frames (three gaps) between
  the slates, and no real shift, pass; a sequence with a real 2-frame shift fails with `latency_drift`; a marker's
  video time equals sample ÷ rate + offset and its frame index is the last frame at or before it, also across a gap;
  a marker outside the content is refused (FR-036, FR-037, FR-050).
- **SC-005 (failure path).** vitest with the fake host (extended for slates, New components) and a fake recorder
  reached through the `RecorderLauncher` seam (an in-memory process that writes progress reports and a file):
  killing the host mid-take yields `failed` / `host_failed`, the host-session record path, the take log and the
  partial files present, the fake recorder gone within `quitGraceMs`, and no `completed` outcome (roadmap :1275);
  `editor.closed` mid-take yields `window_closed`; `abort` yields `aborted` and a `panic` call recorded by the fake
  host; the fake recorder exiting early yields `recorder_exited`; no recorder or host process object is left
  unexited after any case.
- **SC-006 (preflight).** vitest through `preflight(env)` and the `ToolRunner` seam: an `env` with an empty `PATH`
  and no `KRATE_DEMO_FFMPEG` fails with `recorder_unavailable` naming both; a `ToolRunner` whose `-h filter=ddagrab`
  output lacks `offset_x` fails naming it; one that lacks `dup_frames` (and has the six options FR-010 lists) passes;
  a host without the slate capability fails with `slate_unsupported` before any recorder starts; a process
  configuration with `pacing: "unpaced"`, and a host that returns `unpaced` for a `realtime` request, both fail with
  `host_not_realtime` before the loop starts (FR-006).
- **SC-007 (contracts).** `npm run test:contracts`: the capture-record schema accepts its valid fixtures and rejects
  each invalid one (a missing member, a screen-offset member, an `args` entry carrying `offset_x`, `schemaVersion` 2);
  a reader given `schemaVersion` 2 rejects it by name; the host-protocol lock lists `slate.drawn`, and the `slate`
  entry and `slate.drawn` schemas accept and reject their fixtures.
- **SC-008 (host, headless gate).** Catch2 cases in `krate_demo_host_tests`, `[krate-demo][host][schedule]`, through
  the native gate command above, with no editor ever opened (as `window_headless_test.cpp:1-5` does): a `slate`
  upload without an open editor is refused with `editor_unavailable` through the protocol; two slates whose holds
  overlap are refused; at the `ScheduleEntry` and queue level, a `Slate` entry run through the process loop's
  schedule apply is published to the slate queue on its scheduled sample in a realtime and in an unpaced run, read
  back through `HostTestAccess` (`apps/krate-demo/host/tests/host_test_access.cpp:1-5`, the test-only friend that
  `krate_demo_host` never defines) on the audio-side queue only: no seam opens or fakes an editor; the audio-loop
  allocation case stays green with slate entries in the schedule.
- **SC-009 (host, window, lane C9).** Hidden Catch2 cases `[.][krate-demo-host-window]` with the fixture plugin, run
  by lane C9: through the protocol, a slate is published on its scheduled sample in a realtime run and `slate.drawn`
  arrives with `ok: true` and 0 ≤ `drawnSample` − scheduled sample ≤ 100 ms worth of samples (a proposal); closing the
  editor while a slate is pending yields `ok: false`. The frame is read from the **composed screen** through Desktop
  Duplication (`IDXGIOutputDuplication::AcquireNextFrame`), never from the window's own surface, its bitmap or
  `PrintWindow`: the client rectangle of that frame during the hold decodes to the token. Independent check of the
  stamp: the `LastPresentTime` of the first duplicated frame that shows the slate ("The time stamp of the last update
  of the desktop image. The operating system calls the QueryPerformanceCounter function to obtain the value",
  https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/ns-dxgi1_2-dxgi_outdupl_frame_info), mapped onto
  `steadyNowNs()` by reading both clocks back to back in the case, lies within one frame period at 60 fps (16.7 ms)
  of the slate's stamped time, in each of 5 repetitions.
- **SC-010 (opt-in, FFmpeg, no desktop).** `npm run test:capture` on the dev box: synthetic slate frames encoded with
  the FR-011 encoder arguments read back with ffprobe as `h264`, `yuv444p`, the configured size and frame rate, and
  every slate frame decodes to its token after the real encoder's conversion (DS7).
  **Amendment A-8 (plan §14, 2026-12-18):** the case feeds synthetic slate frames to FFmpeg as a rawvideo pipe (`-f
  rawvideo -pix_fmt bgra -s WxH -r 60 -i pipe:0`) in place of `testsrc2`, launched through the production
  `RecorderLauncher` and followed by the production `encoderArgs` that `recorderArgs` also uses, because the case must
  decode the slate after the real encoder and the `ddagrab` half (`hwdownload`) cannot run on a pipe. `testsrc2` stays
  the source of SC-021's driver. A gate case pins `recorderArgs`' exact array.
- **SC-011 (desktop takes, lane C9).** On a real desktop, 5 takes with the fixture plugin and 5 with Profundum (the
  phase tree of lane B9, never a system folder). Each take's content: a note sequence; for the fixture, a gain step
  from 0.25 to 1.0 during a held note (an event both audible, the voice level scales with gain,
  `fixture_processor.cpp:26`, and visible, the `Gain` slider, `editor.uidesc:29`); for Profundum, parameter changes
  the lane's data names. The lane marks as audible intervals only stretches in which no scheduled change lowers the
  level (no bypass, no gain below 0.25, the first second after each note-on), and passes every scheduled change the
  editor shows as a visible change. Bars, in every take: outcome `completed`; all six verifications pass; the
  pre-roll slate's first frame within the FR-041 (b) bound; the file's width, height and frame rate equal the
  configured `videoSize` and `frameRate`; dropped-frame ratio ≤ 0.1 %; the WAV peak below full scale and the FR-042
  floor met in every audible interval; every visible change seen (FR-048); |residual| ≤ one frame period (roadmap
  :1274); and, for each fixture take, an independent audio-visual check of the corrected offset: the gain step's time
  in the WAV (the first sample from which the 1 ms RMS stays above the midpoint of the levels before and after) and
  in the video (the first frame whose editor sub-rectangle differs from the frame before by more than the FR-048
  threshold), the video time corrected by the pre-roll offset, give Δ = video − audio with −1 frame period ≤ Δ ≤ one
  frame period + 100 ms (the plugin's own editor redraw after a parameter change is part of the event and is not a
  capture error, so the upper bar carries a stated allowance; the stamp itself is checked without it in SC-009).
  Across the 10 files ffprobe reports the same codec and pixel format, and each file's size and frame rate equal its
  configuration (roadmap :1276 "structurally valid outputs"). The lane also records the FR-025 notification state it
  reads with Do Not Disturb on (FR-025, the default `warn`). Record: `specs/krate-demo-phase9/evidence/records/lane-c9/`.
- **SC-012 (desktop failure, lane C9).** In one real take the lane kills the host process during the content: the
  record is `failed` / `host_failed`, the take log and the host-session record exist, no `ffmpeg.exe` child of the
  lane remains 5 s after the record, and the partial files are kept (roadmap :1275). In a second real take the lane
  hard-kills its own Node driver (`taskkill /F /PID <driver>`, a process kill, not input) mid-recording, and no
  `ffmpeg.exe` with that driver as parent remains 5 s later (FR-015).
- **SC-013 (no AI, no input, no names).** `npm run check:no-ai` green with `RECORDER_ALLOWANCE` `[]`;
  `node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test` passes with a caught case under
  `apps/krate-demo/src` (a `.ts` file), a caught case under `specs/krate-demo-phase9/evidence`, and a caught
  `SendInput` in the exempted `src/capture/win32-query.ts` (FR-063), and the check exits 0 on the tree;
  `npm run check:plugin-names` green.
- **SC-014 (native quality).** Zero warnings in the build log of `krate_demo_host` and `krate_demo_host_tests`
  (`tools/check-build-warnings.js`); `tools/run-clang-tidy.ps1 -Target krate-demo` clean on the changed files.
- **SC-015 (CPU lane).** The host audio loop changed (FR-031), so lane T9 runs the host's timing cases alone and they
  pass (Phase 5's realtime pacing bound, P5-01), with the command form of Phase 5's lane T5
  (`specs/krate-demo-phase5/plan.md:1503`): `node tools/run-cpu-tests.js --check --no-long --bin
  build/krate-demo-probes/bin/Release --base <phase base> krate_demo_host_tests` first (on STALE / NOT BUILT one capped
  build of `krate_demo_host_tests`, then `--check` again; a second failure ends the lane); then the same without
  `--check`, alone; on `SKIP krate_demo_host_tests (no timing case affected` the fallback `pwsh -NoProfile -File
  tools/pin-perf-cores.ps1 -Exe build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe -InputFile <file naming
  KrateDemoHost_RealtimePacingBound>`; the lane fails unless `KrateDemoHost_RealtimePacingBound` appears among the
  cases run. (`run-cpu-tests.js` defaults to `build/windows-x64-release/bin/Release`, `tools/run-cpu-tests.js:91`,
  and to `--base HEAD`, :93, so neither default is used.)
- **SC-016 (real setup untouched).** Lane C9's system listing before and after (the Phase 3 / Phase 5 listing,
  `specs/krate-demo-phase3/evidence/system-listing.mjs`) is identical, and every host session ran with its redirected
  settings directory (Phase 5 FR-148).
- **SC-017 (CI, PENDING-CI).** `demo-ci.yml` on `windows-2022` runs the new vitest and contract tests and the native
  build and gate of `krate_demo_host_tests`, green. Only the user triggers it, on the roadmap-wide pull request.
- **SC-018 (controller mechanics).** vitest with the fake host and the seams of FR-016, one case each: `start` during
  a take is refused by name and `status()` reports the state, frames, dropped and duplicated counts after a scripted
  run of progress reports (FR-002); a fake recorder that ignores `q` is killed after `quitGraceMs` and the take fails
  with `recorder_killed` (FR-013); one that stops reporting for `stallMs` gives `recorder_stalled`; one whose
  `drop_frames` grows past the 0.1 % bar while recording gives `frames_dropped` (FR-014); `focus()` answering
  `visible: false` gives `window_not_visible` (FR-024); a `window.info` at `finish` with another size gives
  `window_resized`, and a window rectangle measured at `finish` (through the `ToolRunner` seam) at another position than at `start` gives `window_moved` (FR-047, FR-023); region cases (FR-022): an odd editor size is rounded down to even, and a region whose size differs from `videoSize` gives `size_mismatch` before the fake recorder is launched; the record's
  `args` hold no `offset_x`, no `offset_y` and no position value while the launched argument list does (FR-051, DS9);
  on `host_failed` and on `recorder_exited` the fake host records `transport.panic` before `process.stop` (FR-055);
  a `finish` whose audible interval, visible change or marker lies outside the content is refused by name (FR-004).
- **SC-019 (UI updates).** vitest on synthetic frame sequences (FR-048): a sequence whose editor sub-rectangle changes
  5 frames after each visible change passes; one frozen after the second visible change (the same frame repeated, as
  `dup_frames` repeats it) fails with `ui_not_updating`; a change of less than the noise threshold fails; the
  threshold is the largest difference among pairs of consecutive frames that both lie at or after F + 1 (FR-048), read
  from a sequence with injected noise; a sequence whose pair of last slate frame and first frame without the slate
  differs in every pixel does not raise the threshold (a visible change of 1 000 changed pixels passes); a sequence
  with 14 pairs after F + 1 fails with `settle_too_short` and one with 15 passes; `start` refuses, before the host
  loop or the recorder starts, a configuration whose `settleMs` holds fewer than `minSettlePairs` + 2 frames at
  `frameRate` with `settle_too_short` (500 ms at 60 fps passes, 250 ms at 60 fps fails). Lane C9 runs the check on
  every take (SC-011).
- **SC-020 (notifications).** vitest through the `ToolRunner` seam (FR-025): a state of `QUNS_ACCEPTS_NOTIFICATIONS`
  lets the take proceed and the record carries the warning `notifications_not_suppressed`; `notificationPolicy:
  refuse` is refused by name as an invalid configuration (ruling 2026-12-19); `QUNS_QUIET_TIME` gives neither;
  a failing query is recorded as state `unknown` with the warning, never a silent pass.
- **SC-021 (no orphaned recorder, opt-in).** A `test:capture` case starts a Node driver that launches the real FFmpeg
  through the production `RecorderLauncher` with a `testsrc2` source (no desktop), waits for the first progress
  report, then hard-kills the driver with `taskkill /F /PID <driver>`; within 5 s no process with FFmpeg's PID exists
  (`tasklist /FI "PID eq <pid>"`). Lane C9 repeats it with `ddagrab` (SC-012).
- **SC-022 (no project kind).** vitest: the project kinds list holds no kind named `capture-record` or `capture-log`
  and `git diff --name-only <phase base>` holds neither `apps/krate-demo/src/project/kinds.ts` nor a Phase 4 layout
  contract (FR-066); with the fake host and the seams of FR-016, a take's `finish` writes the record to the record
  path and the log to the log path the caller gave (two distinct absolute paths) and no other file besides the video
  and the WAV (a directory listing before and after); the capture-record contract test validates a record fixture
  embedded through a `$ref` from a stub parent schema, the way Phase 10 embeds it in `execution-log.json`; the
  Contracts section names the Phase 10 obligation to name both paths (FR-066).
- **SC-023 (region, output and window measurement).** vitest through the `ToolRunner` seam and the fake host (FR-022,
  FR-023, FR-026): a configuration that names a region mode, a margin or `outputIdx` is refused by name before
  anything starts; the controller measures the window by the title it was given for `editor.open` exactly twice, once
  at `start` before the recorder is launched and once at `finish`, and at no time in between; a rectangle that differs
  at `finish` yields `window_moved` and a size that differs `window_resized`; a client rectangle not wholly on the
  primary monitor yields `window_off_output` before the host's process loop and the recorder are launched; when the
  fake answers that the primary monitor is DXGI output 1, the launched argument list holds `output_idx=1` and the
  record holds the output index and no offset; the host-protocol lock holds no method or notification for window moves
  besides the SC-007 lists (the host does not change for this, FR-023). Lane C9's takes (SC-011) run with the editor
  on the primary monitor.

## Lanes that need the user or the main loop

Each lane is a script under `specs/krate-demo-phase9/evidence/` with an entry in
`specs/krate-demo-phase9/evidence/lanes.md`; its compliance rows stay `pending-lane` until its record exists.

| Lane | SCs | What the user does first | What is run | Record |
|---|---|---|---|---|
| B9 phase build (main loop) | the build that C9 and T9 check against | Nothing; nothing else running | `node specs/krate-demo-phase9/evidence/lane-b9-build.mjs`, modelled on Phase 5 lane P5 (`specs/krate-demo-phase5/evidence/lanes.md:25-35`): checks that the phase tree `build/krate-demo-probes/CMakeCache.txt` holds `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` and `VSTWORK_INSTALL_PRESETS:BOOL=OFF` (else stops), then one capped build `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host krate_demo_host_tests KrateDemoFixture -- -m:2 /nr:false` to a log, then `node tools/check-build-warnings.js <log>` (exit 0 required) | `specs/krate-demo-phase9/evidence/records/lane-b9/result.json`: HEAD, the phase base, and the SHA-256 of `krate_demo_host.exe`, `krate_demo_host_tests.exe`, the fixture plugin binary and the `Profundum.vst3` binary in the phase tree; `build.log` |
| C9 desktop capture (main loop, unattended under the 2026-12-15 ruling, roadmap :626-628) | SC-009, SC-011, SC-012, SC-016, SC-021 (with `ddagrab`) | Unlocks the desktop and leaves it; nothing else running; Windows notifications off (Do Not Disturb), which the application never changes; the editor is on the primary monitor (FR-026); FFmpeg on `PATH` or in `KRATE_DEMO_FFMPEG` (installed for Phase 1, `ffmpeg version 9.1-full_build-www.gyan.dev`, results.md:469) | `node specs/krate-demo-phase9/evidence/lane-c9-capture.mjs`: refuses with exit 2 on a locked desktop, a busy machine, a missing FFmpeg or `ddagrab`, or binaries that do not match the **lane-B9 record** for the current HEAD (it builds nothing; run lane B9 first); the hidden window cases; 10 takes; the host-kill take; the driver-kill take; the listings | `specs/krate-demo-phase9/evidence/records/lane-c9/` (each take's capture record and log, the ffprobe JSON, the notification state, listings); every image and media file stays under `F:/tmp/krate-demo-phase9/` with size and SHA-256 in the record, including the six-frame PNGs of the first take of each plugin for the user's look: no screenshot of the desktop enters the repo |
| T9 CPU (main loop, alone, idle) | SC-015 | Nothing; the machine idle, not straight after a heavy job; lane B9's record for HEAD | `node specs/krate-demo-phase9/evidence/lane-t9-cpu.mjs`, running the SC-015 command sequence | `specs/krate-demo-phase9/evidence/records/lane-t9/` |
| CI | SC-017 | Opens the roadmap-wide pull request | `demo-ci.yml` | PENDING-CI in `compliance.md` |

Profundum is rebuilt only by lane B9, by the main loop, in the install-OFF phase tree, so the build installs nothing
and the user unloads nothing (the Phase 5 lane P5 precedent). No lane runs pluginval, runs `tools/gen-screenshots.js`,
needs voice files or an authoring trial: this phase changes no plugin.

## Contracts

| Contract | Version | Written by | Read by, and where the version is checked |
|---|---|---|---|
| `contracts/capture/capture-record.schema.json` (`urn:krate-demo:capture-record:v1`) | 1, new | `CaptureController.finish` / `abort` | Phase 10 embeds it in `execution-log` by `$ref` and validates on read; Phase 15 reads the offset, slates and markers and checks `schemaVersion` 1, refusing any other by name; this phase's lane and tests validate every record they write |
| Host protocol: `schedule.upload` entry `slate`, notification `slate.drawn`, the slate capability in `host.ready` / `host.capabilities`; `host-protocol.lock.json` | protocol major 1 (additive, DS3); host version changes | The demo host (`slate.drawn`, capabilities); the `HostAdapter` (`slate` entries) | The adapter validates every message against its schema (Phase 5); the controller checks the slate capability before a take (FR-041, SC-006) |

Project layout: this phase adds no project kind (FR-066); the record and the take's log go to two paths the caller gives, Phase 10's spec must name both, and Phase 10 embeds the record in `execution-log.json` by `$ref`. No demo-file schema change, so `FORMAT.md` is unchanged; no change to the manifest, metadata, catalog,
validation-report or presentation schemas.

## Safety

- **Plugins** load only by explicit path from a build tree: the fixture plugin from the phase build, Profundum from
  `build/krate-demo-probes/VST3/Release/Profundum.vst3` (the phase tree, both install options OFF, built only by lane
  B9 as Phase 5's lane P5 built it, `specs/krate-demo-phase5/evidence/lanes.md:30`), refused under a system VST3 folder by the host's path guard
  (Phase 5).
- **Settings:** every host session runs with `APPDATA` and `USERPROFILE` in a marked temporary directory (Phase 5
  FR-148), so the editor's remembered zoom and update state are never the user's. No Windows setting (notifications,
  display scale, focus assist) is changed; the notification state is only read (FR-025).
- **Files:** the controller writes only to the video, WAV, record and log paths it is given; tests and lanes give a
  temporary directory or `F:/tmp/krate-demo-phase9/`; the output path must be an absolute local file path (no URL,
  no protocol prefix); nothing is written in the repo tree except a lane's record folder.
- **Processes:** FFmpeg is stopped with `q`, killed after its grace, killed by the controller on abort and failure and by an
  exit listener on an orderly Node exit, and, for a hard kill of Node, killed by the job object libuv puts a
  non-detached child in (FR-013, FR-015; measured by SC-021 and SC-012); the
  host is stopped through the protocol and killed by the adapter on a hang (Phase 5); notes are released before the
  loop stops (FR-055).
- **Never in a test or a gate:** the desktop, a real window recording, a system VST3 folder, ProgramData, the user's
  settings, the network, a plugin bundle build.
- **No input:** no input injection, no synthesised mouse or key message, no `user32` call outside the one exempted
  read-only query file `src/capture/win32-query.ts` (FR-063). Desktop images of a lane stay under
  `F:/tmp/krate-demo-phase9/`, never in the repo (Lanes).

## Edge cases (as far as this phase reaches them)

| Case | Behaviour |
|---|---|
| Recorder not installed, or `ddagrab` / an option missing | `recorder_unavailable` at preflight, naming `KRATE_DEMO_FFMPEG`, `PATH` and the missing item; no host process loop is started (FR-010) |
| Recorder starts but never delivers a frame (secure desktop, locked session: Desktop Duplication answers `E_ACCESSDENIED` for the secure desktop, P1-16 C2) | `recorder_start_timeout`; FFmpeg stopped; notes released (FR-012) |
| Recorder dies, stalls or drops frames during a take | `recorder_exited`, `recorder_stalled` or `frames_dropped`; take failed, logs kept (FR-014) |
| Plugin or host crashes or hangs during a take | `host_failed` with Phase 5's outcome; recorder stopped; partial files and logs kept (FR-054) |
| Notes left on after an abort | `panic()` before the loop stops; a dead host holds none (FR-055); SC-005 checks the call |
| Editor closed during a take | `editor.closed` → `window_closed`; a pending slate reports `ok: false` (FR-032, FR-047) |
| Window moved or resized during a take | `window_moved` / `window_resized` caught by the measurement at `finish` and the post-roll slate's position (FR-047, FR-023, FR-035) |
| Another window or a notification covers the region | Notifications: the preflight reads the notification state and warns (FR-025, `notifications_not_suppressed`). A cover over a slate: `slate_not_found`; a cover that freezes the editor sub-rectangle over a visible change: `ui_not_updating` (FR-048); a uniform cover: `content_uniform` (FR-041) |
| Process loop configured unpaced | `host_not_realtime` before the loop starts (FR-006) |
| Editor size at the configured scale differs from `videoSize` | `size_mismatch` before the recorder starts (DS11, FR-022) |
| Window not wholly on the primary monitor | `window_off_output` before the recorder starts (FR-026) |
| `settleMs` too short for the noise baseline | `settle_too_short` before anything starts (FR-020, FR-048) |
| Take with no audible interval | Structural WAV checks only; measured peak and RMS recorded; a silent take passes verification 3 (FR-042) |
| Frames dropped between the slates | Video time is the frame timestamp, so the latency and marker times stay right (FR-037); the ratio is held to 0.1 % (FR-044) |
| The Node process running the controller is killed | The recorder dies with it through the job object (FR-015, SC-021) |
| A slate from an earlier take still on screen, or another take's file | The token differs: "not this take's slate" (FR-035) |
| Host without the slate capability (an older host build) | `slate_unsupported` before the recorder starts (FR-041) |
| Capture record of another version | Refused by name by every reader (SC-007) |
| A marker outside the take's content | Refused by name (FR-050) |
| A WAV with NaN or a clipped peak | `audio_invalid` / `audio_clipped` (FR-042, FR-046) |
| Invalid or stale demo file, unknown parameter / preset / pattern / element, ramp on a non-automatable parameter | Not reached: the controller takes no demo file; the gate (Phase 7) and the engine (Phase 10) own them |
| Missing or mis-sized voice file | Not reached (Phase 14) |
| Catalog version mismatch | Not reached (Phases 8, 12) |

## New components

| Module / target / file | Purpose |
|---|---|
| `apps/krate-demo/src/capture/controller.ts` | `CaptureController`: the take state machine, start / finish / abort / status / events (FR-001 to FR-005) |
| `apps/krate-demo/src/capture/ffmpeg-recorder.ts` | The `ddagrab` recorder: lookup, preflight, arguments, spawn, progress, quit, kill (FR-010 to FR-015) |
| `apps/krate-demo/src/capture/seams.ts` | `RecorderLauncher`, `MediaProbe`, `FrameSource`, `ToolRunner` and their production defaults (FR-016, FR-037) |
| `apps/krate-demo/src/capture/win32-query.ts` | The read-only PowerShell `Add-Type` queries: the window rectangle by title (FR-023), the primary monitor and its DXGI output (FR-026) and the notification state (FR-025); the one `node-user32-ffi` exemption (FR-063) |
| `apps/krate-demo/src/capture/progress.ts` | The `-progress` parser (rewrite of the probe's) |
| `apps/krate-demo/src/capture/region.ts` | The editor region of FR-022 on the primary monitor (FR-026), from the measurement of FR-023 |
| `apps/krate-demo/src/capture/slate.ts` | Token encoding and the slate finder over decoded frames (FR-035) |
| `apps/krate-demo/src/capture/verify.ts` | The six verifications, the audio checks, latency and markers (FR-036, FR-040 to FR-050) |
| `apps/krate-demo/src/capture/record.ts` | Capture record and take log writers, schema check on write and read (FR-051, FR-052) |
| `apps/krate-demo/contracts/capture/` | `capture-record.schema.json`, fixtures, `capture-record-contract.test.mjs` (FR-060) |
| `apps/krate-demo/contracts/host-protocol/slate-drawn.schema.json`, changes to `schedule-upload`, `host-ready`, `host-capabilities`, the lock | The protocol additions (FR-061) |
| `apps/krate-demo/host/src/` (`schedule.*`, a slate queue and a slate drawer on the UI thread, `editor_window.*`, `host_methods.cpp`, `host_app.cpp`) | The `slate` entry, its UI-thread drawing and `slate.drawn` (FR-030 to FR-033) |
| `apps/krate-demo/host/tests/` slate cases | SC-008 (gate), SC-009 (hidden window cases) |
| `apps/krate-demo/tests/unit/capture-*.test.ts`, an in-memory fake recorder, fake `MediaProbe` / `FrameSource` / `ToolRunner` under `tests/helpers/` | SC-001 to SC-006, SC-018 to SC-020 |
| `apps/krate-demo/tests/helpers/fake-host-core.ts` (extended) | `FakeHostCore` accepts `slate` schedule entries, emits `slate.drawn` at the scheduled sample, and advertises the slate capability (switchable off for SC-006) |
| `apps/krate-demo/probes/checks/no-input-injection.mjs` (changed) | The two new roots, `.ts` in `langOf`, the `win32-query.ts` exemption and its self-test cases (FR-063) |
| `apps/krate-demo/vitest.capture.config.ts`, `tests/capture-real/` | The opt-in `test:capture` (SC-010, SC-021) |
| `specs/krate-demo-phase9/evidence/lane-b9-build.mjs`, `lane-c9-capture.mjs`, `lane-t9-cpu.mjs`, `lanes.md` | Lanes B9, C9 (SC-009, SC-011, SC-012, SC-016, SC-021) and T9 (SC-015) |

## Review notes

- The slate's pattern, token width, drawing method (a host child or owned window over the client area) and the exact
  `slate.drawn` member names are the plan stage's, within FR-030 to FR-036.
- The numeric defaults (slate lead 500 ms, hold 500 ms, slate margin 1000 ms, start timeout 10 s, stall 3 s, floor
  −60 dBFS, 50 ms RMS windows, `uiResponseMs` 500 ms, `settleMs` 500 ms, `minSettlePairs` 15, the ±2 code-value uniformity and change tolerances, the 100 ms
  bound on `drawnSample` − scheduled sample in SC-009, the 100 ms editor-redraw allowance in SC-011's audio-visual
  check) are this spec's proposals; the 0.1 % and ±0.5 % bars and the one-frame residual are the roadmap's and
  Phase 1's.
- Review round 1 (2026-12-18), how the issues were resolved: resolution became configuration (DS11);
  "in the first frames" got a bound from the file's own timeline (FR-041 (b)); UI updates got a check (FR-048,
  SC-019); notifications got an application check (FR-025, SC-020); video time is the frame timestamp (FR-037); the pixel format is pinned and the lossless claim
  corrected (DS7); SC-008 was split from SC-009; the external processes go through seams (FR-016); the audio floor
  applies to caller-marked audible intervals (FR-042); the stamp is defined and checked independently (FR-032, SC-009,
  SC-011); FR-015 names the mechanism for a hard kill and SC-021 measures it; a Phase-9 build lane B9 replaces the
  lane-P5 record as C9's reference; paced loops only (FR-006); each failure category maps to one clause (FR-053);
  `dup_frames` is no longer passed or required (FR-010, FR-011); the input-injection check covers `.ts` and the phase's
  evidence root (FR-063); desktop images stay out of the repo (Lanes).
- One suggestion was applied in a different form: the reviewer offered an `|Δ| ≤ one frame` bar for SC-011's
  audio-visual event. A plugin's editor redraws a parameter change on its own UI timing, which is part of that
  event and not a capture error, so the bar there is −1 frame ≤ Δ ≤ one frame + 100 ms; the stamp itself is held to
  one frame without any allowance by SC-009's Desktop Duplication `LastPresentTime` check. No threshold of the roadmap,
  the Decisions log or a probe result was relaxed.
- Plan §13.1's optional host window and optional system audio are not built: nothing requires them, and the audio is
  the host WAV by D4 (P1-08, P1-09).
