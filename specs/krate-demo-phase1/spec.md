# Feature Specification: Krate Demo Phase 1: Host-Control Spike and Decision Record

**Spec slug:** `krate-demo-phase1`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 1 (lines 632-685). Decisions log S1 (line 41), Q1 (:52), Q2 (:54),
Q3 (:57), Q5 (:61), Q7 (:65), Q12 (:77), Q15 (:84). Design proposals D1 to D4, D6, D7 (lines 372-385). "Dedicated host
versus existing host" (lines 387-406). Research questions R1 to R10, R14, R15, R26, R27 (lines 438-480). Reuse Inventory
(lines 482-517). Repository Layout (lines 519-591). Workflow Hand-off (lines 593-621). Cross-Cutting Constraints
(lines 2122-2195).
**Plan sections read in full** (roadmap Plan Coverage Matrix rows naming Phase 1): `specs/ai_vst_demo_production_system_plan.md`
§1, §7 (intro), §7.1, §7.2, §7.3, §7.6, §13.2, §19.1, §20, §21 (Milestone 1), §23, §24. Read for context: §7.4, §7.5,
§8, §13.1, §13.3, §17, §18, §19.2.
**Depends on:** nothing (roadmap Dependency Graph, line 1999: "1, 2, 4 | nothing"). Phases 3, 5 and 9 read this phase's
records (edges at lines 2001-2007).
**Probe results:** `specs/krate-demo/probes/results.md` does not exist yet. This phase creates it.
**Status:** DRAFT. Specification only, no implementation.
**Date:** 2026-12-13. Verified against `feat/krate-demo` at `35e99b85`.

---

## Overview

Phase 1 is the plan's Milestone 1 (plan §21): "Build the smallest possible host experiment". It loads Profundum, sets a
parameter programmatically, confirms that the custom UI updates, sends MIDI, captures audio and captures the plugin
window. It also takes the measurements that the plan says must come before any implementation (plan §20: "The coding
model should explicitly investigate these questions before committing to an implementation").

The phase delivers **measurements and a decision record, not a product**:

- **Spike code** under `apps/krate-demo/probes/`. It is never shipped, and Phase 5 rewrites it test-first.
  - A C++20 host spike on the vendored VST3 SDK hosting classes and the `editorhost` platform layer.
  - Node probe clients for IPC, OBS and FFmpeg.
  - Node analysis and check scripts with their own `node --test` files.
- `specs/krate-demo/probes/results.md`: one numbered entry per measurement, each with the command that produced it.
- `specs/krate-demo/decisions/hosting.md`: the plan §7.1 comparison with evidence in every cell, at least one existing
  host examined for Option B, and a verdict for each of the rulings Q1, Q2, Q3, Q5, Q12 and Q15: held or overturned.

**Exit criterion (plan §21):** "Demonstrate that host automation drives the real UI and sound without GUI interaction for
parameter changes." Evidence: the spike contains no input-injection call; the before and after images of the real
editor differ inside the changed control's rect while a no-change pair does not (roadmap lines 663-665); and the sound
changes with the parameter against a no-change control render. SC-011 is the one definition of this gate.

**Not in this phase:**
- No plugin source changes. No Presentation API, no demo-file format and no orchestrator.
- No `apps/krate-demo/package.json`: Phase 4 scaffolds the orchestrator.
- No product host: Phase 5 builds that.

The phase is Windows only (Q3).

---

## Scope

**In scope (roadmap Phase 1 components, lines 640-657):**

1. `apps/krate-demo/probes/host-spike/`: the C++20 spike (CMake target `krate_demo_host_spike`).
   - It loads `Profundum.vst3` from the build tree by explicit path.
   - It runs a device-free process loop paced in real time, and writes the plugin's output to a WAV (D4).
   - It runs in two modes:
     - *headless*: no window, platform message loop running.
     - *window*: the real editor in a real top-level window.
2. **The parameter probe** (R6 to R9). The six round-trip checks of plan §7.3, on four covered controls.
3. **The MIDI probe:** note on and note off through the event list. (An abort probe with a release bar is not in
   scope: plan §19.2 "No stuck notes after abort/failure" belongs to Phase 5, roadmap Plan Coverage Matrix line 2260.)
4. **The audio probe:** the WAV route (D4), plus an assessment of the other three routes in plan §7.6.
5. **The window capture probe.** It records with OBS Studio and with FFmpeg, and notes direct capture from the host as
   the third candidate (plan §13.2).
6. **The IPC probe.** A Node child-process client talks to the spike over stdio, then over a localhost socket. Round-trip latency and jitter are measured for each of two methods, one answered on the IPC thread and one on the UI thread (R5, R26, R27; FR-064). The same JSON-RPC channel is the spike's only control path: a Node driver reads each probe-step file and makes the calls (FR-007).
7. **The recorded checks of roadmap lines 677-680:**
   - the non-automatable parameter 1001 (Q15);
   - `.vstpreset` loading through `PresetFile`;
   - a reset-to-known-state route;
   - a known editor scale that leaves the remembered zoom untouched.
8. `specs/krate-demo/probes/results.md` and `specs/krate-demo/decisions/hosting.md`.
9. The supporting repo edit: one option-gated `add_subdirectory` in the root `CMakeLists.txt` (FR-002).
10. `specs/krate-demo-phase1/evidence/`: the lane scripts and `lanes.md`.

**Non-goals.** The roadmap's "Does NOT" list (line 682-683), and what later phases own:

| Not in Phase 1 | Owner |
|---|---|
| A product host, the host protocol schema (`host-protocol`), `krate_demo_host`, `krate_demo_host_tests` | Phase 5 |
| Any part of the Presentation API: contract, wire schema, transport, implementation | Phases 2, 3, 11, 12 |
| The demo file format, the validator, `FORMAT.md` | Phase 7 |
| `apps/krate-demo/package.json`, `tsconfig.json`, eslint, vitest, `demo-ci.yml`, the "no AI inside" check | Phase 4 |
| The fixture plugin (`apps/krate-demo/fixture-plugin`, D10) | Phase 3 |
| The `CaptureController` adapter, the sync slate (D6), capture reliability checks (plan §13.3) | Phase 9 |
| Parameter ramps as an action, smoothing versus display lag (plan §7.4) | Phases 5, 7 |
| MIDI chords, sequences and later MIDI actions beyond note on and note off (plan §7.5) | Phases 5, 25 |
| Extending `SCAN_ROOTS` in `tools/affected-tests.js:46` and `tools/tidy-changed-files.js:38`, the `dsp\|plugins\|tests` filter in `tools/header-consumers.js:45`, and the clang-tidy target lists | The phase that adds the first C++ test executable under `apps/krate-demo/` (Phase 3 or 5) |
| macOS and Linux hosting and capture | Phase 21 |
| Any edit under `plugins/`, `dsp/`, `tests/` | never for this phase (roadmap line 682: "touch any plugin source") |

Removed by ruling and never built here (roadmap "Removed or Moved by Ruling", lines 2080-2120): a documentation
ingester, a planner, a model call, text-to-speech, approval records, an MCP server.

---

## Existing repo pieces (verified this session)

| File (lines) | What it is | What Phase 1 does with it |
|---|---|---|
| `extern/vst3sdk/pluginterfaces/vst/vsttypes.h:26-31` | `kVstVersionString "VST 3.8.1"`, major 3, minor 8, sub 1 | SDK version recorded in hosting.md (R3) |
| `extern/vst3sdk/LICENSE.txt:1-3` | MIT License, "Copyright (c) 2026, Steinberg Media Technologies GmbH" | Licensing cell of the §7.1 table |
| `extern/vst3sdk/public.sdk/source/vst/hosting/module.h:137-170` | `VST3::Hosting::Module::create (path, errorDescription)` (:160), `getFactory ()` (:170); `PluginFactory::classInfos ()` (:124), `createInstance<T>` (:127) | Loads the module by explicit path |
| `.../hosting/plugprovider.h:36-72`, `plugprovider.cpp:216-258` | `PlugProvider` creates and initialises component and controller, and connects them through two `ConnectionProxy` objects (`connectComponents`, :226-258). It does **not** call `setComponentHandler` or transfer component state to the controller. | Base of the spike's plugin lifetime. The spike does the two missing steps itself and records them (FR-020). |
| `.../hosting/connectionproxy.cpp:71-77` | `ConnectionProxy::notify` discards a message "if we are not in the UI main thread" | The thread rule the spike records for processor→controller messages (FR-021) |
| `.../hosting/parameterchanges.h:29-95` | `ParameterValueQueue::addPoint` (:39), `ParameterChanges::addParameterData` (:74), `setMaxParameters` (:69), `ParameterChangeTransfer` (:88) | Input parameter changes of `process()` |
| `.../hosting/eventlist.h:28-36` | `EventList::addEvent` (:36) | MIDI note on and note off |
| `.../hosting/processdata.h:35-47` | `HostProcessData::prepare (component, bufferSamples, symbolicSampleSize)` (:44) | Buffers of the process loop |
| `.../hosting/hostclasses.h:32-86` | `HostApplication` (:32), `HostAttributeList` (:54), `HostMessage` (:82) | Host context for `initialize` |
| `extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/editorhost.cpp` | `WindowController : IWindowController, IPlugFrame` (:51), stub `ComponentHandler` (:93-128), `App::openEditor` (:137-202), `createViewAndShow` (:204-231), `onContentScaleFactorChanged` → `IPlugViewContentScaleSupport::setContentScaleFactor` (:384-393) | Pattern for the window mode. The spike's component handler logs every call with its thread (FR-021). |
| `.../editorhost/source/platform/{iplatform.h:30-44, iwindow.h, iapplication.h, appinit.h:29-33}`, `win32/platform.cpp:128` (`GetMessage` loop), `:148` (`wWinMain`) | The platform layer: `IPlatform::createWindow`, `quit`, `kill`, `getPluginFactoryContext` | Run loop and window. `wWinMain` makes it a GUI-subsystem program, which matters for stdio (FR-061). |
| `.../editorhost/CMakeLists.txt:1-60` | The sample compiles the platform sources into its own target, not into a library | The spike compiles the same SDK sources into its own target (FR-001) |
| `CMakeLists.txt:270-271` | `SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF`, `SMTG_ENABLE_VST3_HOSTING_EXAMPLES ON` | The hosting sources are already configured in this tree |
| `CMakeLists.txt:633-656`, `:1213-1240` | `add_subdirectory` for dsp, shared and the nine plugins; option-gated tools (`BUILD_CONTROL_TESTBENCH`, `VSTWORK_BUILD_MEMBRUM_FIT` :560, `VSTWORK_BUILD_KRATE_RENDER` :1236). There is no `apps/` entry. | Gains one option-gated entry (FR-002) |
| `cmake/KratePlugin.cmake:370-388`, `:402-411` | `VSTWORK_COPY_TO_VST3_FOLDER` (ON) copies the bundle to `$ENV{LOCALAPPDATA}/Programs/Common/VST3`. `VSTWORK_INSTALL_PRESETS` (ON) copies presets to `$ENV{PROGRAMDATA}/Krate Audio/<target>`. | Why a Profundum bundle build is a user lane (L0), and the system folders the spike refuses (FR-011) |
| `build/windows-x64-release/VST3/Release/Profundum.vst3/Contents/x86_64-win/Profundum.vst3` | Present on this box (5,228,544 bytes, built 2026-12-13 13:42) | The module the spike loads |
| `plugins/profundum/src/processor/processor.cpp:191-194` | `addEventInput("Event In")`, `addAudioOutput("Main Out", kStereo)`, no audio input | Bus setup of the spike |
| `plugins/profundum/src/plugin_ids.h:133-160`, `:185`, `:237-238` | `kOutputGainId = 0`, `kVoiceModeId = 1`, `kMacroWeightId = 100`, `kMorphPositionId = 105`, `kAmpAttackId = 420`, `kMorphEditTargetId = 1001`, `kMorphRampTimeId = 1002` | The covered parameters (FR-031) |
| `plugins/profundum/src/parameters/morph_params.h:284-287` | Edit Target 1001: `flags = ParameterInfo::kIsList; // FR-004: NOT kCanAutomate` | The Q15 parameter |
| `plugins/profundum/CLAUDE.md` ("Edit Target model") | Switching 1001 re-displays the 60 E-parameters and calls `restartComponent(kParamValuesChanged)` with no `performEdit`. Processor→controller messages are sent from a 50 ms SDK timer on Windows. | What the Q15 probe expects to observe |
| `extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:75-90`, `:217-240`, `:474`, `:519-525`, `:538` | Flags `kCanAutomate`, `kIsReadOnly`, `kIsList`, `kIsHidden`. `IComponentHandler` `beginEdit` (:224), `performEdit` (:229), `endEdit` (:235), `restartComponent` (:240). `setComponentState` (:474), `getParamNormalized` (:519), `setParamNormalized` (:525), `createView` (:538). | The calls the parameter probe records |
| `plugins/profundum/resources/editor.uidesc` | `:4` "Fixed 960 x 600" and `:133` template size 960 × 600. Header: `:138` `CSegmentButton` VoiceMode, `:142` page strip (session tag 9100). `page-main` (`:148`): `:166` `ArcKnob` MacroWeight, `:191` `MorphIndicatorSlider` MorphPosition, `:193` `CParamDisplay` MorphPosition, `:199` `CSegmentButton` MorphEditTarget. `page-advanced` at `:207`. Control-tag map: `:42` VoiceMode=1, `:45` MacroWeight=100, `:50` MorphPosition=105, `:121` MorphEditTarget=1001. | The covered controls and their rects (FR-031, FR-034) |
| `plugins/profundum/src/ui/panel_sub_controller.h:69-71` | `kSessionTagBase = 9000`, `kPageStripTag = 9100`, `kTabStripTag = 9110`: UI-only session tags | Recorded as "page selection is not a parameter". Phase 1 does not drive it. |
| `plugins/shared/src/ui/krate_vst3_editor.h:38-75` | `KrateVST3Editor::enableZoom` loads the remembered step (`loadEditorZoomStep`, :47) and applies it | The remembered zoom the scale probe must not change (FR-044) |
| `plugins/shared/src/ui/editor_zoom.h:6-8`, `:76-79` | The step is stored in `getAppSettingsDirectory(pluginName)/ui_state.json` as `{"zoom_percent": N}` | The file the scale probe protects |
| `plugins/shared/src/platform/preset_paths.cpp:53-60` | Windows: `getAppSettingsDirectory` = `%APPDATA%\Krate Audio\<plugin>` | Redirected for every spike run (FR-012) |
| `tests/test_helpers/scoped_settings_dir.h:1-60` | `kSettingsEnvVar = "APPDATA"` on `_WIN32`. Redirects and restores. | The same variable the spike's launcher redirects |
| `plugins/shared/src/update/update_checker.cpp:35-43` | `checkForUpdate(force)` with a cooldown read from `update_state.json` | With `APPDATA` redirected there is no cooldown, so an opened editor checks the feed. Window runs seed the cooldown (`:253-267`) to suppress it (FR-046); one dedicated opening does not, and records the check in P1-23. |
| `plugins/shared/src/preset/preset_manager.cpp:576-577` | The user preset directory is created only on import or save | The spike never calls a preset save path (FR-013) |
| `extern/vst3sdk/public.sdk/source/vst/vstpresetfile.h:92`, `:186-188`; `vstpresetfile.cpp:122-155`, `:480-489` | `PresetFile::loadPreset (stream, classID, component, editController)` restores component state (:142), then the controller via `setComponentState` (:148, :486), then controller state if present | The preset route (FR-041) |
| `plugins/profundum/resources/presets/` | Category folders Animated, Driven, Harmonic, Kicks, Plucked, Resonant, Sub; for example `Sub/Bedrock.vstpreset` | Loaded by explicit path from the repo |
| `tools/check-build-warnings.js:1-24` | Fails on any warning in a build log | Native gate of the spike build (SC-001) |
| `tools/lint-odr.js:31-35`, `tools/check-portability.js:20-30` | Scan `dsp/include` and `plugins/*/src` only | They do not reach `apps/`. ODR is checked by a manual search (FR-004). Portability: Decision DS3. |
| `.github/workflows/ci.yml:3-21`, `:468`, `:813`, `:1340` | Path filters include `CMakeLists.txt` (on push and pull_request to `main`). Jobs `build-windows`, `build-macos`, `build-linux`. | The PENDING-CI proof that the root edit changes no default build (SC-030) |

Name check (2026-12-13): `grep -rn "krate_demo\|krate-demo"` over `CMakeLists.txt`, `cmake/` and `tools/` (`*.txt`,
`*.js`, `*.cmake`) found nothing. The roadmap's survey reports the same for `plugins`, `dsp`, `tools`, `tests`,
`apps/krate-manager/src` and `.github` (line 513-515).

## External facts used (verified this session)

| Fact | Source |
|---|---|
| OBS Studio latest release is 33.0.3, published 2026-11-22. Not installed on this box (`/c/Program Files/obs-studio` absent). | https://api.github.com/repos/obsproject/obs-studio/releases/latest |
| obs-websocket 5.x is bundled with OBS Studio 28.0.0 and later; its default port is 4455 | obs-websocket 5.0.0 release notes, https://github.com/obsproject/obs-websocket/releases/tag/5.0.0 |
| obs-websocket protocol: latest `rpcVersion` 1. Authentication only when `Hello` carries `authentication`. | https://raw.githubusercontent.com/obsproject/obs-websocket/master/docs/generated/protocol.md ("Hello") |
| Recording requests: `StartRecord`, `StopRecord` (response `outputPath`), `GetRecordStatus` (`outputActive`, `outputPaused`, `outputTimecode`, `outputDuration`, `outputBytes`), `SetRecordDirectory`. Event `RecordStateChanged` (`outputActive`, `outputState`, `outputPath`). | same document |
| Setup requests: `GetVersion` (`obsVersion`, `obsWebSocketVersion`, `rpcVersion`); `GetProfileList`, `CreateProfile`, `SetCurrentProfile`; `GetSceneCollectionList`, `CreateSceneCollection`, `SetCurrentSceneCollection`; `SetCurrentProgramScene`; `CreateInput` (`sceneName`, `inputName`, `inputKind`, `inputSettings`, `sceneItemEnabled`); `GetInputKindList`; `SetVideoSettings` (`fpsNumerator`, `fpsDenominator`, `baseWidth`, `baseHeight`, `outputWidth`, `outputHeight`) | same document |
| `GetStats` fields: `activeFps`, `renderSkippedFrames`, `renderTotalFrames`, `outputSkippedFrames`, `outputTotalFrames`, `averageFrameRenderTime` | same document ("GetStats") |
| OBS launch parameters: `--startrecording`, `--profile`, `--collection`, `--scene`, `--portable`/`-p`, `--minimize-to-tray`, `--multi`. `--safe-mode` disables websockets. | https://obsproject.com/kb/launch-parameters |
| FFmpeg latest release tag `n9.1`. Not installed on this box (`which ffmpeg` empty). | https://api.github.com/repos/FFmpeg/FFmpeg/tags |
| `gdigrab` captures "the contents of a single window, regardless of its position on the screen" with `-i title=<name>` (or `hwnd=`). Options `framerate` (default 30000/1001), `draw_mouse` (default 1), `video_size`, `offset_x`/`offset_y`. | https://ffmpeg.org/ffmpeg-devices.html ("gdigrab") |
| `ddagrab` (Desktop Duplication) captures an output (monitor) selected by `output_idx`, cropped by `video_size`, `offset_x`, `offset_y`. It has no option that targets a window. | FFmpeg source `libavfilter/vsrc_ddagrab.c` (master), https://raw.githubusercontent.com/FFmpeg/FFmpeg/master/libavfilter/vsrc_ddagrab.c |
| Node on this box: v24.23.0. The global `WebSocket` is "No longer experimental" since v22.4.0. | `node --version`; https://nodejs.org/docs/latest-v24.x/api/globals.html |
| `child_process.spawn`: `stdio` defaults to `'pipe'`; `windowsHide` hides the console window. On Windows `subprocess.kill('SIGTERM')` terminates "forcefully and abruptly (similar to 'SIGKILL')". | https://nodejs.org/docs/latest-v24.x/api/child_process.html |

Every OBS and FFmpeg fact above is a candidate for the probes to confirm against the installed version. The version
the user installs is recorded in each capture entry. If it differs from the one above, the entry's reading wins.

---

## Decisions taken in this spec (open to challenge in the clarify scan)

These close points the roadmap names but does not pin down. Each binds unless the grill overturns it.

- **DS1, build gating.**
  - The spike is built only when `VSTWORK_BUILD_KRATE_DEMO_PROBES` is ON. The option is OFF by default, so no default
    build, CI leg or plugin lint ever builds it.
  - The target exists only on Windows (Q3). The option name follows `VSTWORK_BUILD_KRATE_RENDER` (`CMakeLists.txt:1236`).
  - It is configured and built in its own tree, `build/krate-demo-probes`, never in the user's `build/windows-x64-release` (FR-009).
- **DS2, desktop windows are user lanes.** Every run that opens a window on the user's desktop is a lane that needs the
  user, recorder or not: it appears over their work and can take focus. Headless runs (no window) are agent-runnable.
- **DS3, probe code is not tidied or portability-checked.**
  - The spike is Windows-only probe code that is never shipped, and Phase 5 rewrites it test-first.
  - Phase 1 therefore adds no clang-tidy target and does not run `tools/check-portability.js` on it.
  - Compiler warnings still must be zero (SC-001).
  - The phase that adds the first C++ test executable under `apps/krate-demo/` adds the tidy target (task text, repo
    facts).
- **DS4, where records live.**
  - Text records (logs, JSON readings, small PNG crops of at most 1 MB each) go under `specs/krate-demo/probes/records/P1-NN/`.
  - Media (recordings, full WAVs) stays outside the repo under `F:/tmp/krate-demo-probes/P1-NN/`. The record names the
    path, size and SHA-256 of each media file.
- **DS5, covered controls** (roadmap line 670: one continuous knob, one list or segment control, one custom-drawn view,
  one value read-out):

  | Control | Parameter | Where |
  |---|---|---|
  | Continuous knob | `ArcKnob` MacroWeight (100) | `editor.uidesc:166` |
  | List / segment control | `CSegmentButton` VoiceMode (1) | `editor.uidesc:138` |
  | Custom-drawn view | `MorphIndicatorSlider` MorphPosition (105) | `editor.uidesc:191` |
  | Value read-out | `CParamDisplay` MorphPosition (105) | `editor.uidesc:193` |

  All four are visible on the default page, without a page switch. The Q15 control is `CSegmentButton` MorphEditTarget
  (1001, `:199`).
- **DS6, audio format.** The process loop runs at 48 kHz (Q7's audio rate), with 256-sample blocks. The WAV is stereo,
  32-bit float. Each entry records the block size and the rate.
- **DS7, IPC framing in the probe.** JSON-RPC 2.0, one message per line (newline-delimited JSON), on both transports.
  The localhost socket binds to `127.0.0.1` only. This is a probe choice, not a contract: Phase 5 owns `host-protocol`.
- **DS8, OBS isolation.**
  - The probe creates its own profile and scene collection, both named `krate-demo-probe`. Before it starts, it records
    the current profile, scene collection and record directory, and it restores all three at the end.
  - It never edits or deletes a profile, collection, scene or input it did not create.
  - `SetVideoSettings` and `SetRecordDirectory` act on whatever profile is current, so the probe calls them only after
    `GetProfileList` returns `currentProfileName: "krate-demo-probe"`; otherwise it stops before any setting call and
    records why.
  - Before switching away, it records the user's profile's `GetVideoSettings` and `GetRecordDirectory` responses; after
    restoring the user's profile it reads both again, and they must be equal (SC-022).
  - At the end, after switching back, it removes its profile with `RemoveProfile`. obs-websocket 5 has no request that
    removes a scene collection (its Config Requests list only `GetSceneCollectionList`, `SetCurrentSceneCollection` and
    `CreateSceneCollection`; https://raw.githubusercontent.com/obsproject/obs-websocket/master/docs/generated/protocol.md,
    read 2026-12-13), so the `krate-demo-probe` collection stays behind. The probe records the profile and collection
    lists (`GetProfileList`, `GetSceneCollectionList`) before and after, names what it left behind, and the lane script
    tells the user so they can delete it in OBS. A portable OBS install (`--portable`, its own config directory,
    https://obsproject.com/kb/launch-parameters) avoids the leftover entirely; the lane offers it as the user's choice in
    `lanes.md`.
  - The websocket password is read from the environment variable `KRATE_DEMO_OBS_PASSWORD` and never written to a file
    or a record.
- **DS9, how the rulings are judged** (FR-083). Q2 is judged on function, not latency. Recorded runs upload a schedule
  that the host applies on the sample clock (roadmap "Who owns time", lines 319-323), so live IPC latency is not on the
  recorded path.

---

## Functional Requirements

### A. The spike program and its build

- **FR-001 (target).** The C++20 executable target `krate_demo_host_spike` is defined in
  `apps/krate-demo/probes/host-spike/CMakeLists.txt`.
  - It is built from:
    - the vendored hosting sources: `module.cpp`, `module_win32.cpp`, `plugprovider.cpp`, `hostclasses.cpp`,
      `parameterchanges.cpp`, `eventlist.cpp`, `processdata.cpp`, `connectionproxy.cpp`, `pluginterfacesupport.cpp`;
    - the `editorhost` Windows platform layer, taken the way `editorhost/CMakeLists.txt` takes it;
    - the spike's own sources.
  - Its code lives in namespace `KrateDemo::Probe`.
  - It installs nothing and has no `POST_BUILD` copy step.
  - It depends on no plugin target and links no plugin, `KrateDSP` or `plugins/shared` target: no
    `add_dependencies(krate_demo_host_spike <plugin>)` and no `target_link_libraries` entry naming one. Building it
    therefore never builds a plugin bundle, which would copy itself into the system VST3 folder
    (`cmake/KratePlugin.cmake:370-388`, lane L0). The Profundum module it loads is an input found by path (FR-010).
  - No file under `apps/krate-demo/probes/` includes a header under `plugins/` or `dsp/` (FR-030, SC-007).
  - Source: roadmap line 641-643; Q1; D1.
- **FR-002 (gating).** The root `CMakeLists.txt` gains `option(VSTWORK_BUILD_KRATE_DEMO_PROBES ... OFF)` and an
  `add_subdirectory(apps/krate-demo/probes/host-spike)` under `if(VSTWORK_BUILD_KRATE_DEMO_PROBES AND WIN32)`.
  - Nothing else in the root file changes.
  - With the option OFF, no `krate_demo_host_spike` target is generated on any OS, and the CMake cache differs from a
    configure of the base commit only by the new `VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=OFF` entry (SC-030 defines the
    comparison).
  - Source: DS1; roadmap task note "The root CMakeLists.txt has no apps/ entry".
- **FR-003 (zero warnings).** The spike compiles with zero warnings under the repo's warning level, as read by
  `tools/check-build-warnings.js`.
  - A warning in the vendored SDK sources compiled into the target is silenced for this target only, with a one-line
    reason (root `CLAUDE.md` "Compiler Warnings").
  - Source: Cross-Cutting "Zero warnings".
- **FR-004 (ODR).** Before a class or struct is added, the plan stage searches the tree for its name; the class list is
  in `plan.md` with the search result. `tools/lint-odr.js` does not reach `apps/` (`:31-35`), so the search is manual.
  Source: Cross-Cutting "ODR".
- **FR-005 (no plugin-specific code path).**
  - The spike takes the module path and the class ID (optional, as `--uid` in `editorhost.cpp:243-248`) as arguments, and parameter IDs, note numbers and preset paths as parameters of JSON-RPC calls (FR-007). The Node driver builds those calls from a probe-step file; the spike itself reads no step file.
  - Profundum's IDs appear only in the probe-step files under `apps/krate-demo/probes/host-spike/steps/` and in the
    records, never in C++ source. Verified by SC-007.
  - Source: Cross-Cutting "No plugin-specific knowledge"; plan §5.1 quoted at roadmap line 172.
- **FR-006 (one command per entry).** Every probe run is started by one command line. That command is recorded verbatim
  in its results entry, together with:
  - the commit SHA;
  - the module path, size and mtime;
  - the class ID;
  - the plugin version that `IPluginFactory`/`moduleinfo.json` reports;
  - the Windows build;
  - the version of every external tool used.

  `check-records.mjs` (FR-072) requires each of these as a named sub-field of the entry's Environment field.
  Source: roadmap line 655 ("with the command that produced it").

- **FR-007 (one control path: JSON-RPC methods and a Node driver).** The spike has one control path, the JSON-RPC 2.0
  channel of DS7 (stdio or the `127.0.0.1` socket, FR-060). It has no step-file interpreter and no stdin "wait"
  protocol.
  - **Methods.** Each probe operation is a JSON-RPC method:
    - `load` (module path, optional class ID);
    - `set_parameter` (ID, normalized value, the path of FR-030);
    - `note` (on or off, channel, pitch, velocity);
    - `capture` (client-area image to a path, window mode);
    - `load_preset` (path);
    - `stop` (the graceful stop of FR-015);
    - `upload_schedule` (below);
    - `clock_sync` (FR-008);
    - `echo` and `echo_ui` (FR-064).

    Every further operation the FRs below name (readback, `getTailSamples`, a reset route, `setContentScaleFactor`,
    closing the editor, the simulated hang and crash) is one method as well. `plan.md` carries the method table and
    maps each operation of these FRs to exactly one method.
  - **Driver.** `apps/krate-demo/probes/driver/probe-driver.mjs` reads a probe-step file (`steps/*.json`, FR-005) and
    makes the calls in order. A step file may contain a `pause` step: the driver stops there and hands control to the
    lane script, which prompts the user and lets the driver resume only when the user has answered. A lane script never
    writes to the spike directly.
  - **Schedule upload.** The timed series are not live calls. FR-035's 20 parameter changes and FR-036's notes (and
    any other step whose result is judged against a sample position) go in one `upload_schedule` call: a list of
    entries (sample index, operation, arguments). The audio thread applies each entry at its sample index on the sample
    clock and logs the entry's scheduled sample and the sample at which it was applied. Live calls are for untimed
    steps only (load, capture, preset load, readback, scale, stop).

  Source: roadmap "Who owns time" (lines 319-323); DS9; one control path also exercises the shape Phase 5 builds.
- **FR-008 (one clock domain for the spike and Node).** Every timestamp that one side subtracts from the other's is a
  QueryPerformanceCounter-based monotonic reading in raw nanoseconds: the spike's `std::chrono::steady_clock`, Node's
  `process.hrtime.bigint()`. System time (`Date.now()`, `GetSystemTimePreciseAsFileTime`) is not used for them.
  - `plan.md` cites the MSVC STL source for `steady_clock` and the libuv source behind `process.hrtime.bigint()`, each
    with the version, showing that both read QueryPerformanceCounter.
  - **Calibration.** At startup of every run whose result subtracts a spike timestamp from a Node timestamp (FR-035,
    FR-054: lanes L2, L3 and L4), the driver runs a `clock_sync` exchange over the IPC channel: a fixed number of
    exchanges stated in `plan.md` (at least 20), each with Node's send time `t0`, the spike's reading `s`, and Node's
    receive time `t1`. The offset is `s - (t0 + t1) / 2` of the exchange with the smallest round trip, and its error is
    bounded by half of that round trip.
  - The record states the offset, the number of exchanges, the smallest round trip and the bound, and names the clock
    domain of every timestamp it quotes.
  - The bound enters the uncertainty budgets of FR-035 and FR-054.

  Source: CQ3 ruling; FR-022, FR-035, FR-051, FR-054.
- **FR-009 (the spike builds in its own tree).** The spike is configured and built in `build/krate-demo-probes`, with
  `VSTWORK_BUILD_KRATE_DEMO_PROBES=ON` and the generator and options of the `windows-x64-release` preset (`plan.md`
  names the command).
  - No phase command configures the user's `build/windows-x64-release` tree (no `cmake -S` / `-B` / `--preset` names it
    with the probe option), so its cache never holds `VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=ON` and a later
    all-targets build of it never builds the spike.
  - Profundum is still loaded from `build/windows-x64-release/VST3/Release/Profundum.vst3` by explicit path (FR-010).
  - The first configure of the new tree pays its own FetchContent and configure cost; the build is capped at `-m:2`.
  - Verified by SC-001.

  Source: CQ8 ruling; DS1.

### B. Loading and safety

- **FR-010 (explicit path).**
  - The spike loads exactly the module path it is given, through `VST3::Hosting::Module::create` (`module.h:160`).
  - It never scans a folder and never resolves a plugin by name.
  - The default path in every probe-step file is `build/windows-x64-release/VST3/Release/Profundum.vst3`.
  - Source: roadmap line 642 ("from the build tree (never the system install)"); Cross-Cutting "Never touch the user's
    real setup".
- **FR-011 (refuse system folders).** The spike exits with a non-zero code and a one-line message, before it loads
  anything, when the resolved module path lies under any of:
  - `%LOCALAPPDATA%\Programs\Common\VST3` (`cmake/KratePlugin.cmake:374`);
  - `%CommonProgramFiles%\VST3`;
  - `%CommonProgramFiles(x86)%\VST3`.

  The roots are read from those environment variables at start. "Resolved" means: made absolute, `..` and `.`
  collapsed, forward slashes turned into backslashes, junctions and symbolic links followed (the plan stage names the
  Win32 call and cites its docs), and compared case-insensitively. The refusal tests (SC-005) redirect the three
  variables to temporary directories, so a regression can never load the user's installed plugin.
  Source: as FR-010.
- **FR-012 (settings redirected).**
  - Every spike run sets `APPDATA` to a fresh temporary directory, through the Node launcher's `env` or before the module
    loads. That is the variable `getAppSettingsDirectory` reads (`preset_paths.cpp:53-60`) and the one
    `scoped_settings_dir.h` redirects. The spike deletes the directory at exit. Window runs seed `update_state.json` in it first (FR-046).
  - The run's record states the directory it used and, checked by the launcher after the spike exits, that the
    directory no longer exists (SC-017).
  - Source: Cross-Cutting "the editor's remembered zoom and any settings location are redirected".
- **FR-013 (no writes to the user's folders).** No spike run and no probe client writes under:
  - the system VST3 folders of FR-011;
  - `%PROGRAMDATA%\Krate Audio`;
  - the real `%APPDATA%\Krate Audio`;
  - `%USERPROFILE%\Documents\Krate Audio`.

  The spike calls no preset save or import path and never opens the preset browser: any `getUserPresetDirectory()`
  call creates the user preset directory (`preset_manager.cpp:576-577` is one such call; a preset-browser scan is
  another), so every window session leaves the preset browser closed.
  Every spike run and every lane script records a recursive listing (path, size, mtime, SHA-256) of each root above
  (the three system VST3 folders, `%PROGRAMDATA%\Krate Audio`, the real `%APPDATA%\Krate Audio` and
  `%USERPROFILE%\Documents\Krate Audio`), before and after. With the listings it records the running processes that
  have any Krate plugin module loaded (`tasklist /m` with each `<Plugin>.vst3` module name). The comparison has three
  outcomes:
  - **identical:** pass;
  - **changed, and a recorded process with that plugin's module loaded could have written the changed file** (for
    example the user's host rewriting `ui_state.json` or `update_state.json`): inconclusive, recorded with the process,
    and the run is repeated once with that host closed if the user agrees;
  - **changed otherwise:** fail.

  Source: Cross-Cutting "Never touch the user's real setup".
- **FR-014 (no input injection).** No file under `apps/krate-demo/probes/` calls an input-injection API.
  - Win32: `SendInput`, `mouse_event`, `keybd_event`, `SetCursorPos`, and `PostMessage`/`SendMessage` with a `WM_*BUTTON*`,
    `WM_MOUSE*`, `WM_KEY*` or `WM_CHAR` message.
  - VSTGUI: a direct call of a view's `onMouseDown`/`onMouseMoved`/`onMouseUp`/`onKeyDown`/`onKeyUp` or of
    `CFrame::platformOnMouse*`.
  - Node: any input-automation package.

  **Ruling 2026-12-15 (user, the ddagrab crop):** `apps/krate-demo/probes/capture/window-rect.mjs` is exempt from the
  `node-user32-ffi` pattern only. It finds the editor window by title and reads its client rectangle through read-only
  user32 calls (`FindWindowW`, `GetClientRect`, `ClientToScreen`, `MonitorFromWindow`, `GetMonitorInfoW`,
  `GetDpiForWindow`), with `SetThreadDpiAwarenessContext` on its own thread so the rectangle is in physical pixels,
  for lane L3c's `--crop` run. Every other pattern still scans that file, so an input call or an
  input message added there still fails the check.

  `apps/krate-demo/probes/checks/no-input-injection.mjs` scans for these and exits non-zero on a hit. It has a
  `--self-test` that proves each pattern is caught, and its `node --test` file is
  `apps/krate-demo/probes/checks/no-input-injection.test.mjs` (every test file under `checks/` and `analysis/` is named
  `*.test.mjs`, so the quoted globs of SC-002 and SC-003 match them). Source: roadmap line 664; plan §1; Cross-Cutting
  "Semantic, never positional".
- **FR-015 (stopping the host and its notes).**
  - Graceful stop:
    1. Send a note off for every note the spike has sent a note on for and not yet a note off.
    2. Process two more blocks.
    3. Close the WAV.
    4. Stop and deactivate the component.
    5. Close the editor if open.
    6. Terminate and release through `PlugProvider`.
  - The spike logs each of the six steps, with its thread, as it runs them. This is spike hygiene with no SC threshold:
    the abort probe and its release bar are Phase 5's (plan §19.2, roadmap line 2260).
  - A probe client that kills the spike (`subprocess.kill`, forceful on Windows) records that the WAV may be truncated.
    It never treats a truncated WAV as a result.
  - Source: plan §18 ("Cleanup that releases all MIDI notes").

### C. The device-free process loop and the WAV route (D4)

- **FR-020 (plugin setup as a host does it).** After `PlugProvider::initialize`, the spike does what a real host does.
  `PlugProvider` itself does neither of the first two (`plugprovider.cpp:216-258`).
  1. It sets its own logging `IComponentHandler` on the controller.
  2. It transfers the component state to the controller (`getState` → `setComponentState`).
  3. It activates the event-input bus and the stereo output bus (`processor.cpp:191-194`).
  4. It calls `setupProcessing` with 48 kHz, 256 samples, `kSample32`, `kRealtime`.
  5. It calls `setActive(true)`, then `setProcessing(true)`.

  The record lists each call, its result code and its thread. Source: R1, R4, R6; plan §7.1 "Requires implementing or
  integrating VST hosting correctly".
- **FR-021 (threads named and logged).**
  - The spike names three threads:
    - the **UI thread**: the thread running the platform message loop (`win32/platform.cpp:128`), in both modes;
    - the **audio thread**: the spike's own process-loop thread;
    - the **IPC thread**: where stdio or the socket is read.
  - Every logged call carries its thread name. Logged calls are:
    - controller calls;
    - `process()`;
    - every `IComponentHandler` callback;
    - every `IMessage` that crosses the `ConnectionProxy`, with its ID, direction and thread. Messages off the UI thread
      are discarded there (`connectionproxy.cpp:75-77`).
  - Source: R7, R8; plan §7.3 last item.
- **FR-022 (paced in real time).** The audio thread calls `process()` once per block, paced against `std::chrono::steady_clock` (the spike's clock domain, FR-008) to the block's audio time. For every block it records:
  - scheduled time;
  - start time;
  - end time;
  - lateness (start minus scheduled).

  A late block is still processed and written, so the WAV has no gap.
  - The lateness numbers are wall-clock timing. They are read only in lane L5, run alone with nothing else executing
    (root `CLAUDE.md`: timing-sensitive work needs an idle machine; task constraint "timing cases run alone, outside
    this workflow"). An agent headless run records the per-block log and the functional result (every block processed,
    WAV sample count), and marks any lateness figure it prints "provisional, not cited". Only L5's figures enter P1-02.

  Source: roadmap line 327 ("from a device-free process loop paced in real time"); D4.
- **FR-023 (process context).** Every block passes a `ProcessContext` with:
  - sample rate 48 kHz;
  - a running `projectTimeSamples`;
  - tempo 120 BPM, 4/4, transport playing;
  - `kTempoValid`, `kTimeSigValid` and `kProjectTimeMusicValid` set.

  Musical time is derived from the integer sample count; a value converted from musical time to samples uses
  `std::llround` (root `CLAUDE.md`, fast-math rules). The spike logs every field and the `state` flags of the
  `ProcessContext` it passed for block 0 and for the last block of the run; P1-02 quotes both dumps (SC-010).
  Source: plan §7.6 ("known sample rate").
- **FR-024 (WAV writer).**
  - The spike writes the output bus to a WAV: 48 kHz, two channels, IEEE float 32-bit.
  - Every sample `process()` produced is written, in order, with no resampling and no device. The latency is zero by
    construction.
  - The header is finalised on graceful stop.
  - Source: D4; plan §7.6 "Prefer a deterministic capture route with known sample rate, channel layout and latency".
- **FR-025 (other audio routes assessed).** The audio entry assesses the three other routes of plan §7.6:
  - host audio output to a device;
  - a virtual audio device;
  - OBS audio capture.

  For each it records what it would need: an API or driver, an install on the user's machine, sample-rate control,
  latency knowledge, and how audio would line up with the video. Each fact is cited to a doc URL and version, or to a
  measurement when the lane measured it. Source: roadmap line 648-649.

### D. The parameter probe and the round trip (plan §7.3)

- **FR-030 (one host-originated change, the host's way).** A parameter set by the spike is applied in two ways:
  - as a point in the input `IParameterChanges` of the next `process()` call, at a stated sample offset
    (`ParameterChanges::addParameterData` / `addPoint`, `parameterchanges.h:39`, `:74`);
  - as `IEditController::setParamNormalized` on the UI thread (`ivsteditcontroller.h:525`).

  The record states:
  - the order of the two calls;
  - the thread of each;
  - the sample offset;
  - what the spike's `IComponentHandler` received (expected: no `beginEdit`/`performEdit`/`endEdit` for a
    host-originated change);
  - every value the plugin reported in the output parameter changes.

  The spike writes no DSP variable and calls no plugin-internal API; it uses only VST3 interfaces, reached through the
  module's factory. It includes no plugin or DSP header and links no plugin or DSP target (FR-001); SC-007 checks this.
  Source: roadmap lines 644-646 and 671-672 ("No internal DSP variable is written by the spike"); plan §7.3 "Do not
  assume that changing an internal DSP variable directly is equivalent to host automation"; R6, R7, R8.
- **FR-031 (the six checks, four controls).** For each covered control of DS5, the record gives a pass, fail,
  inconclusive or "not applicable: <reason>" (only where the rule below allows it) with its evidence for each of the
  six plan §7.3 checks. The checks and their evidence are:
  1. **The change reaches the plugin.** The processor received the point. Evidence: after the change, `getState` read
     into a fresh controller instance (`setComponentState` then `getParamNormalized`) returns the set value within 1e-6.
  2. **The internal state updates (the sound).** Evidence distinct from check 1, one per covered parameter: a
     **controlled render pair**. The same schedule is rendered twice, each from a fresh instance: once with the change
     and once without it. Check 2 passes when the two renders' segments in the 500 ms after the change null **below
     20 dB** (they differ) AND their segments in the 500 ms before the change null at **60 dB or more** (FR-037's
     repeatability bar, so the difference is the parameter's and not the run's). The schedule per parameter:
     - **MacroWeight (100):** one note held across the change.
     - **VoiceMode (1)** ("Mono" / "Poly", `plugins/profundum/CLAUDE.md`): a single held note may sound the same in
       both modes, so the schedule holds two overlapping notes (36, then 43 while 36 is held) and the change is made
       before the second note.
     - **MorphPosition (105):** a fresh instance's two endpoints may be equal, in which case the morph cannot change
       the sound. The schedule first loads a factory preset whose endpoints A and B differ (the plan stage names it and
       quotes the differing state fields), then holds one note across the change.

     If a parameter still cannot change the sound in any reachable state, the entry says so explicitly with the reason
     and check 2 is recorded "not applicable: <reason>" for it; check 1's evidence is never reused for check 2.
  3. **The custom GUI control updates.** A **controlled image pair**. Immediately before each change the spike takes
     two client-area captures with no change between them (the no-change pair), then makes the change and takes the
     after capture (the change pair is the second before capture and the after capture). Inside the control's rect
     (FR-034), a pixel "differs" when any channel differs by more than 8 of 255. Check 3 passes when the change pair
     has **at least 20** differing pixels AND the no-change pair has **0**. A no-change pair with differing pixels makes
     the check "inconclusive", recorded with the count and the suspected cause (a live view, a timer redraw, hover),
     never a pass. No note sounds during a capture pair, so nothing audio-driven animates inside the rects.
  4. **The displayed value updates.** The `CParamDisplay` rect at `editor.uidesc:193` passes the same controlled image
     pair rule as check 3. Beside the after crop the record writes the controller's `getParamStringByValue` for the new
     value. Whether the crop shows that text is **judged by the user in L1** and recorded as their answer; the spike
     never reads text from pixels, and the agent does not claim the equality.
  5. **Gestures.** In the window lane, the user drags the MacroWeight knob by hand once. The record shows:
     - the `beginEdit`, `performEdit` and `endEdit` sequence the plugin sent;
     - that the spike forwarded each `performEdit` value to the processor as an input parameter change;
     - that no host-originated set caused a gesture callback.
  6. **The thread.** Controller half: every controller call was on the UI thread (FR-021 log). Processor half: the
     change reaches the processor only through `process()`. The spike holds the audio thread between two blocks, queues
     the point, takes `getState` before the `process()` call that carries the point (it must still show the old value),
     then lets that block run and takes `getState` again (it must show the new value). Both readings are by
     fresh-controller readback, as in check 1.

  **L1 order** (fixed, so the exit-criterion images precede any GUI interaction and any scale change): all FR-031
  capture pairs at the default zoom step and content scale 1.0 (pinned, FR-047), with the user asked to keep the pointer off the editor;
  then FR-040 and FR-041's UI parts; then the user's drag (check 5); then FR-044's `setContentScaleFactor` calls; then
  the editor-close edge case. The controlled render pairs of check 2 need no window and run headless (agent).

  Source: roadmap lines 666-670; plan §7.3; plan §19.1 ("Verify UI reflects host-originated changes. Test custom-drawn
  controls. Test discrete and continuous parameters.").
- **FR-032 (readback).** For each covered parameter, `getParamNormalized` after the set returns the set value within 1e-6.
  For VoiceMode (a two-entry list) it returns exactly 0 or 1. Source: plan §19.1 "Verify readback where possible".
- **FR-033 (gestures and ramps, answered).** The R9 answer records how a host-originated change is represented:
  - a value-queue point per block;
  - whether a ramp is several points within one block or one point per block;
  - whether the host sends any `beginEdit`/`endEdit` itself (VST3 has no host-to-plugin gesture call; the record says
    what the plugin does instead).

  Ramps as demo actions are Phases 5 and 7. Source: R9.
- **FR-034 (window images and control rects).** In window mode, the spike captures an image of the editor window's
  client area before and after each change. It uses a non-injecting capture call (the plan stage names the API and cites
  its docs).
  - The control rect is in client-area pixels: the control's origin and size in `editor.uidesc`, offset by its parent
    containers, times the editor's zoom step, times the content scale factor in effect at the capture (1.0 for every FR-031 and FR-035 capture, pinned by FR-047, so the editor is 960 x 600 physical pixels at the default zoom step), relative to the client-area origin of the captured image. The record shows the
    arithmetic with each factor's value and source, and cites the uidesc lines.
  - The rect is used only by the analysis script that judges the probe. It appears in no protocol message and no
    contract.
  - Source: roadmap line 664-665; Cross-Cutting "Semantic, never positional" (the rect is probe evidence, not a control
    input).
- **FR-035 (parameter-to-visible delay).** In the OBS window-capture run, the spike makes at least 20 changes of
  MorphPosition (105), 2 s apart, with one note held throughout. The changes are one uploaded schedule (FR-007), applied by the audio thread on the sample clock and never sent as live calls; the spike logs each change's applied sample and its monotonic time (FR-008). L3 runs the same series for the FFmpeg file (FR-083, Q12). The analysis finds, for
  each change, the first video frame whose MorphIndicatorSlider rect differs from the frame before. "Differs" is defined
  against the recording's own noise:
  - **Rect in the video:** the FR-034 client-area rect, mapped into the canvas with the window-capture scene item's
    transform as read back with `GetSceneItemTransform` (position, scale, crop; the plan stage cites the obs-websocket
    protocol document for the fields) and recorded.
  - **Threshold:** over a no-change interval of the same recording (at least 2 s with no parameter change, recorded),
    compute the frame-to-frame difference inside the mapped rect (sum of absolute channel differences). The threshold
    is three times the 99th percentile of that distribution. A frame "differs" when its difference from the frame
    before exceeds the threshold. Lossy-encoding noise therefore cannot fire the detector on its own.

  The entry records:
  - the delay from the change to that frame: median, maximum and count;
  - the threshold and the no-change interval it came from;
  - the uncertainty budget: one frame period plus the measured error of the recording's wall-clock origin (FR-054) plus the clock-calibration bound (FR-008);
  - how the recording's wall-clock origin was obtained.

  The detector has synthetic known-answer cases in SC-003.

  Source: roadmap line 674.

### E. The MIDI probe

- **FR-036 (note on and note off).**
  - The spike sends note on and note off through the `IEventList` input (`eventlist.h:36`) at the sample offsets of an uploaded schedule (FR-007), never as live calls:
    channel 0, three notes (36, 43, 48), velocity 100, 1 s each.
  - **Spacing.** Profundum's tail after a note off is the amp release plus 1250 ms plus the limiter look-ahead
    (`plugins/profundum/src/processor/processor.cpp:632-650`), longer than a 1 s gap. So the driver reads `getTailSamples()` from the spike (a method of FR-007) after `setupProcessing` (and again after the probe-step file's parameter sets) and builds the schedule with each note on at least `getTailSamples()` + 500 ms after the previous note off. The record gives the value it read
    and the resulting schedule. A note's pre-event reference is then the previous note's settled tail or silence.
  - Each run records:
    - the sample at which each event was scheduled;
    - the onset sample found in the WAV: the first sample of the first 1 ms window after the event whose RMS exceeds
      **max(pre-event RMS, -100 dBFS) + 40 dB**, the pre-event RMS being the 100 ms before the event. The -100 dBFS floor
      keeps the criterion defined when the reference is digital silence (note 1 of a device-free loop), where any
      denormal or DC-blocker residue would otherwise be an "onset";
    - the release: the RMS in the 100 ms that start `getTailSamples()` after the note off.
  - The probe-step file sets Amp Attack (420) to its minimum through the parameter path first, so the onset is sharp.
  - Source: roadmap line 647; plan §7.5 (note on, note off, velocity, channel, duration); plan §19.2.
- **FR-037 (repeatability).** The MIDI and parameter schedule of FR-036 runs twice from a fresh instance. The record
  gives:
  - the onset sample of each note in both runs, which must be equal for D3 to be confirmed;
  - the null depth between the two WAVs, measured with a tolerance and never by a bit-exact digest.

  D4's "repeatable" is claimed only at a null depth of 60 dB or more. Below that, the entry names the source of the
  difference. Source: D3, D4; plan §19.2 "Timing consistency"; Cross-Cutting "Never a bit-exact digest over float
  samples".
- **FR-038 (removed in review).** The abort probe with a -80 dBFS release bar was scope creep: plan §19.2 "No stuck notes
  after abort/failure" belongs to Phase 5 (roadmap Plan Coverage Matrix, line 2260), and the roadmap's Phase 1 outcomes
  (lines 660-683) do not ask for it. FR-015's stop sequence stays as spike hygiene. The ID is kept so later references
  do not shift.

### F. Presets, reset, Q15, editor scale

- **FR-040 (Q15: the writable, non-automatable parameter).**
  - The spike sets 1001 (Edit Target) to "B" and back, through both paths of FR-030 (`morph_params.h:284-287`: `kIsList`,
    not `kCanAutomate`).
  - It records:
    - whether the processor's state holds the value (fresh-controller readback, as in FR-031 check 1);
    - whether `getParamNormalized` returns it;
    - which `IComponentHandler` calls arrived (the leaf `CLAUDE.md` expects `restartComponent(kParamValuesChanged)`);
    - in the window lane, whether the `CSegmentButton` at `editor.uidesc:199` shows the new selection.
  - The answer is: an instant set at an action boundary works, or it does not. Ramps on 1001 are not tried (Q15 refuses
    them).
  - Source: roadmap line 678; Q15.
- **FR-041 (preset loading).** The spike loads `plugins/profundum/resources/presets/Sub/Bedrock.vstpreset` and one preset
  from a second category through `PresetFile::loadPreset (stream, classID, component, controller)`
  (`vstpresetfile.h:186`), on the UI thread while the process loop runs. The record gives:
  - the return value;
  - the calls `loadPreset` made (component `setState`, controller `setComponentState`, `vstpresetfile.cpp:142-153`);
  - the thread;
  - whether the controller's values after loading equal the state's values (fresh-controller readback);
  - in the window lane, whether the editor shows them.

  Source: roadmap line 678-679; plan §6.4 ("Preset loading is a validated host / plugin action", roadmap line 354); plan
  §19.1.
- **FR-042 (reset to a known state).** The spike tries three routes:
  1. `setState` with the state bytes captured right after initialisation;
  2. loading a preset (FR-041);
  3. destroying and re-creating the instance.

  For each route the record gives:
  - the time it took;
  - whether `getState` bytes afterwards equal the initial bytes (stored bytes may be pinned by digest, Cross-Cutting);
  - the null depth of a fixed 2 s render after the reset against the same render from a fresh instance.

  The entry names the route Phase 5 should build on. Source: roadmap line 679 ("a reset-to-known-state route"); plan
  §7.2 `resetToKnownState`; plan §18 "Known initial plugin state before each segment or run".
- **FR-043 (state transfer recorded).** The record states every place the spike had to move state between component and
  controller itself (FR-020 step 2, after `setState`, after a preset). Phase 5 must repeat these places. Source: R6, R7.
- **FR-044 (known editor scale, remembered zoom untouched).** With `APPDATA` redirected (FR-012), the window lane opens
  the editor and records:
  - the zoom step the editor started at (`krate_vst3_editor.h:47`);
  - whether `IPlugViewContentScaleSupport` is offered and what `setContentScaleFactor(1.0)` and `(2.0)` do to the editor size (`editorhost.cpp:384-393`), by explicit calls only, since the spike forwards no monitor scale (FR-047);
  - whether a `ui_state.json` appeared in the redirected directory.

  Before and after the lane, the record lists the real `%APPDATA%\Krate Audio\Profundum\ui_state.json`: path, size, mtime
  and SHA-256, or "absent". The real file must be unchanged. The entry names the route that gives a known scale. Source:
  roadmap line 679-680; plan §8 "Set a known UI scale".
- **FR-045 (the update check, observed).** The one dedicated L1 editor opening of FR-046, which does not seed the cooldown, records whether opening the editor started the plugin's update check (`update_checker.cpp:35-43`, with no cooldown because `APPDATA` is redirected) and whether an update
  banner appeared in the captured window. This is the plugin's existing behaviour and is not changed. It is recorded for
  Phases 9 and 12, because a banner would appear in a recording. Source: root `CLAUDE.md` "Every Plugin Editor Carries
  the Update Check"; plan §13.1 "exclude irrelevant ... notifications".

- **FR-046 (the update check is suppressed in every other window run).** Before the spike starts in every window run
  except the one dedicated opening, the launcher (`apps/krate-demo/probes/driver/launch-env.mjs`) writes
  `{"last_check_epoch": <now>}` to `update_state.json` in the plugin's redirected settings directory
  (`<APPDATA>\Krate Audio\Profundum\update_state.json`, FR-012), with `<now>` an integer count of seconds since the Unix
  epoch, the form `update_checker.cpp:253-267` reads. The cooldown is 24 hours (`update_checker.h:100`), so the plugin
  starts no check and shows no banner.
  - This applies to L1 (except its dedicated opening), L2, L3 and L4.
  - **Dedicated opening.** One L1 editor opening is its own session with a fresh redirected `APPDATA` and no seed. It
    records FR-045: whether the check started, whether `update_state.json` appeared in the redirected directory (the
    positive control: a check rewrites the file), and whether a banner appeared in the captured window.
  - **Evidence for the seeded runs.** The SHA-256 of the seeded file before and after the run is equal, since a check
    would rewrite it with a newer epoch.
  - **Suppression route.** P1-23 records the seed as the route for Phases 9 and 12.

  Source: CQ6 ruling; `update_checker.cpp:35-43`, `:253-267`; plan §13.1.
- **FR-047 (DPI mode and content scale).** The window mode is per-monitor DPI aware (the `editorhost` default;
  `-noHIDPI` is never passed, `win32/platform.cpp:121-123`). The spike does not forward the monitor's scale to the
  plug view (it does not use the `Window::show` scale of `win32/window.cpp:245-257` or the
  `onContentScaleFactorChanged` forwarding of `editorhost.cpp:384-393`).
  - The content scale is therefore 1.0 for every FR-031 and FR-035 capture, and the editor is 960 x 600 physical pixels
    at the default zoom step.
  - The only content-scale calls are FR-044's explicit `setContentScaleFactor(1.0)` and `(2.0)`, made through their
    FR-007 method, last in the L1 order.
  - The record names the monitor's scale, every `setContentScaleFactor` call the spike made with its value, and for each
    capture the content scale in effect and the client-area size.

  Source: CQ2 ruling; FR-034.

### G. Window capture (plan §13.2; Q12)

- **FR-050 (OBS probe).** `apps/krate-demo/probes/capture/obs-probe.mjs` drives the installed OBS Studio over
  obs-websocket 5 (rpcVersion 1). It uses Node's global `WebSocket` and no npm package. It records each of the six plan
  §13.2 items with its evidence: items 1 and 3 to 6 as a pass or fail, item 2 as an assessment:
  1. **Window capture of the spike's editor window.** The input kind is discovered with `GetInputKindList`, never
     assumed.
  2. **Audio capture**, assessed for FR-025: whether OBS could capture the spike's audio, and what that would need.
     This item is an **assessment, not a pass or fail**: the spike's process loop is device-free by design (D4, FR-022,
     FR-024), so it produces no audio OBS could capture. The finding feeds FR-025, P1-09 and D4's status, and does not
     decide Q12 (FR-083).
  3. **Scene and profile configuration**, through `CreateProfile`, `CreateSceneCollection`, `CreateInput` and
     `SetVideoSettings` (DS8).
  4. **Programmatic start and stop** with `StartRecord` and `StopRecord` (`outputPath`).
  5. **Status and error detection** with `GetRecordStatus`, `RecordStateChanged` and the error responses.
  6. **Consistent resolution and frame rate.** Canvas and output 1920 × 1080 at 60/1 fps (Q7), verified on the file by
     `ffprobe` from the FFmpeg install.

  Source: roadmap line 650-651; plan §13.2; Q12.
- **FR-051 (OBS numbers).** For one run of at least 60 s, the OBS entry records:
  - **Start delay:** from sending `StartRecord` to the `RecordStateChanged` event with `outputActive: true`, and to the
    first frame in the file.
  - **Skipped frames:** `renderSkippedFrames`/`renderTotalFrames` and `outputSkippedFrames`/`outputTotalFrames` from
    `GetStats`, read at start and at stop.
  - **The file:** frame count, duration and average frame rate, as `ffprobe` reports them.

  Source: roadmap line 674-675.
- **FR-052 (FFmpeg probe).** `apps/krate-demo/probes/capture/ffmpeg-probe.mjs` records the same window with `gdigrab`
  (`-i title=<window title>`, `-framerate 60`, `-draw_mouse 0`) for at least 60 s, and records:
  - start delay;
  - dropped and duplicated frames from FFmpeg's progress output;
  - frame count, duration and frame rate of the file;
  - whether the hardware-rendered VSTGUI editor content appears (not black).

  `ddagrab` is noted as monitor-only (FFmpeg source, above) and is not used for window capture. Source: plan §13.2 "Also
  evaluate ... FFmpeg-based approaches".

  **Ruling 2026-12-13 (lanes):** the gdigrab run of lane L3 recorded 4040 of 4040 frames uniform and the user judged
  all six sampled frames "other" (FR-052 editor content visible: false, `evidence/records/l3.md`). The user asked for
  a second L3 variant: `lane-l3-ffmpeg-capture.js --grabber ddagrab` records the whole main monitor (ddagrab output
  0, `-vf hwdownload,format=bgra`, the same encode, change series and analysis), with records under
  `P1-15/ddagrab/` and `evidence/records/l3-ddagrab.md`. Its contentShares measure the whole monitor, so its FR-052
  verdict rests on the user's six-frame answers. The gdigrab record stays as measured.
- **FR-053 (direct capture noted).** The capture entry notes direct capture from the host process as the third candidate
  (plan §13.2): which Windows API it would use, cited to its docs, and what it would need. It is not built. Source:
  roadmap line 652.
- **FR-054 (audio / video offset).** For the OBS run, the entry gives the offset between the host's WAV timeline and the
  video timeline, its uncertainty budget, and the method. The method: the monotonic time (FR-008) the audio thread logged for a parameter change at a known sample, against the first frame showing it (FR-035's detector), against the recording's origin on Node's monotonic clock, brought into the spike's clock domain by the FR-008 calibration.
  - **Origin error.** The origin is taken as the time (Node's monotonic clock, FR-008) at which the `RecordStateChanged` event with `outputActive: true` arrived. The first encoded frame's true wall-clock time is not observable without a slate. The entry
    bounds the origin error by the measured interval from sending `StartRecord` to that event (FR-051), and states the
    assumption this rests on (the first frame is captured within that interval). Because the origin error and the
    parameter-to-visible delay are confounded in this method, FR-035's delay is reported as "including origin error".
  - **Uncertainty budget:** one frame period plus the origin-error bound plus the clock-calibration bound (FR-008: half of the smallest calibration round trip). The entry states each term; it does not claim ± one frame unless the origin-error bound and the calibration bound together are below one frame period.

  Phase 9 replaces this with the sync slate (D6). Source: roadmap line 675 ("capture start delay and
  audio / video offset"); R16 is answered in Phase 9.
- **FR-055 (native popup and tooltip, observed).** During the OBS run, the user opens one of Profundum's `COptionMenu`s
  by hand and hovers one control until its tooltip shows. The entry records whether the menu and the tooltip appear in
  the recording made with window capture. This is evidence for D7 and Q12 ("popups, tooltips and highlights drawn inside
  the plugin frame"), which Phase 3 confirms. The spike does nothing to open them. Source: Q12; D7 (roadmap line 380).
- **FR-056 (unattended run).** A lane runs the window-mode probe from one script start to its finish with nobody
  touching the machine. A second run is made with the workstation locked after it starts. For each, the entry records
  whether:
  - the spike completed;
  - the WAV is complete;
  - the OBS file has frames for the whole run;
  - the frames show the editor or something else (lock screen, black).

  Source: roadmap line 675-676 ("whether a run completes with nobody at the machine"); plan §7.1 "Headless or unattended
  operation".

### H. IPC (R5, R26, R27; Q2)

- **FR-060 (two transports, one client).** `apps/krate-demo/probes/ipc/ipc-probe.mjs` starts the spike in headless mode
  as a child process (`child_process.spawn`, `stdio: 'pipe'`, `windowsHide: true`). It runs two transports:
  - JSON-RPC over the child's stdin and stdout;
  - the same messages over a TCP socket the spike opens on `127.0.0.1`.

  For each transport and for each of the two methods of FR-064 (`echo` and `echo_ui`), 10,000 round trips of a request with a 200-byte payload, under two conditions:
  - with no module loaded;
  - with Profundum loaded and the process loop running.

  For each of the eight series (two transports, two methods, two conditions) the entry records the median, p99 and maximum round trip, the jitter (p99 minus median), and the counts of lost, duplicated and malformed messages.
  - **Who measures what.** The lost, duplicated and malformed counts are functional and are taken by the agent's
    headless run. The round-trip times are wall-clock timing: only lane L5's run, alone on an idle machine, supplies
    the median, p99, maximum and jitter that P1-20 and `hosting.md` cite. An agent run marks any time it prints
    "provisional, not cited".

  Source: roadmap line 653-654.
- **FR-061 (stdout is the protocol's).** The entry records:
  - **Subsystem:** the subsystem the spike was linked with (console or GUI; `editorhost` uses `wWinMain`,
    `win32/platform.cpp:148`), whether the inherited pipes worked with it, and whether a console window appeared.
  - **Stray output:** whether any byte on stdout was not a protocol message during a session that loads Profundum,
    processes 60 s, loads a preset and unloads. Diagnostics go to stderr or the log file only. The session runs twice:
    headless (agent), and in window mode with the editor open and the VSTGUI message loop running, started through
    `ipc-probe.mjs` (lane L1, because it opens a window), since the product host will run stdio with the editor open.
    Both counts are recorded.
  - **Mitigation:** if the plugin or the SDK wrote to stdout, how the spike kept the channel clean (for example, a
    duplicated private handle).

  Source: R27; Q2.
- **FR-062 (version field in probe messages).** Every probe message carries `"probe": 1`, and both ends reject any other
  value with an error message. This keeps a mismatched client from running against a newer spike. It is a probe
  convention, not a contract (DS7). `ipc-probe.mjs` proves both ends: it sends a request with `"probe": 2` and expects
  the spike's error response; and it runs its own message handler on a spike reply with `"probe": 2` (the spike's
  `--probe-version 2` switch makes it send one) and expects the client's rejection. Both results go into P1-21
  (SC-015). Source: Cross-Cutting "Every contract is a versioned schema" (applied in spirit;
  Phase 5 defines the contract).
- **FR-063 (crash and hang containment).** The IPC probe has the spike simulate a hang (stop answering) and a crash. The
  simulated crash calls `SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX)` and then
  `TerminateProcess(GetCurrentProcess(), 0xC0DE0001)` (the plan stage cites the Win32 docs for both). It is never
  `abort()` or an access violation, so Windows Error Reporting shows no dialog on the desktop and writes no dump during
  an agent-run headless probe. For each, it records:
  - how the client detected it, with timeout and exit code;
  - that the client process stayed up;
  - what log survived.

  The plugin is not made to crash. Source: roadmap line 313-315 ("A plugin or host crash therefore kills only the child");
  plan §13.3 "preserve logs and mark the run as failed".

- **FR-064 (two round-trip methods: transport and UI-thread hop).** The spike answers two methods of the FR-060
  round trip:
  - `echo`, answered on the IPC thread: it measures the transport only;
  - `echo_ui`, which the IPC thread posts to the UI thread and which the UI thread answers: it measures the transport
    plus the hop a controller-touching command takes (FR-021). The post is a `WM_APP`-range message or the platform
    run loop, never an input message (FR-014).

  Each runs 10,000 round trips on both transports in both conditions (eight series). With no module loaded, the UI
  thread is the platform message loop running without a plugin.
  - The entry reports the transport cost (the `echo` series) and the UI-thread hop (the `echo_ui` series, and its median
    minus the matching `echo` median) as separate figures, and never merges them.
  - The FR-021 log names the thread that answered each series.
  - Who measures what is FR-060's: counts from the agent's headless run, times from lane L5 only.

  Source: CQ7 ruling; FR-021; Phase 5 hops to the UI thread for any controller-touching command.

### I. The records

- **FR-070 (results file).** `specs/krate-demo/probes/results.md` holds one entry per measurement, numbered `P1-01`
  upward in the order below. Later phases continue with their own prefix (`P3-..`).
  - Each entry has these fields:
    - **Question:** the R-ids, ruling or design proposal it answers;
    - **Procedure:** the exact command, FR-006;
    - **Environment;**
    - **Records:** paths, plus media paths and digests per DS4;
    - **Result:** the numbers;
    - **Answer:** one paragraph.
  - The required entries:

    | Entry | Subject |
    |---|---|
    | P1-01 | Load |
    | P1-02 | Process-loop pacing |
    | P1-03 | Parameter path, threads and handler calls (R6, R7, R8) |
    | P1-04 | The six round-trip checks |
    | P1-05 | Parameter-to-visible delay |
    | P1-06 | Gestures and ramp representation (R9) |
    | P1-07 | MIDI note on and note off |
    | P1-08 | WAV route and repeatability (D3, D4) |
    | P1-09 | The other audio routes (R15) |
    | P1-10 | Preset loading |
    | P1-11 | Reset routes |
    | P1-12 | Q15 |
    | P1-13 | Editor scale and remembered zoom |
    | P1-14 | OBS capture (R14) |
    | P1-15 | FFmpeg capture |
    | P1-16 | Direct capture, noted |
    | P1-17 | Audio / video offset |
    | P1-18 | Native popup and tooltip in a window capture |
    | P1-19 | Unattended and locked runs |
    | P1-20 | IPC latency (R5, R27) |
    | P1-21 | stdout and subsystem |
    | P1-22 | Crash and hang containment |
    | P1-23 | Update check and banner |
    | P1-24 | Option B hosts examined (REAPER, Carla), in-process extension check |
    | P1-25 | Libraries and frameworks (R3) |

  A probe that could not run gets its entry anyway, with the reason and what would make it runnable. Source: roadmap
  line 655.
- **FR-071 (decision record).** `specs/krate-demo/decisions/hosting.md` holds:
  - **The plan §7.1 table:** ten criteria, plus the addendum row (roadmap lines 394-406, addendum row :406), for Option A and Option B, with one Option B column per examined host.
    - Every **Option A** cell cites a `P1-NN` entry, a repo `file:line`, or a doc URL with its version. "not verified"
      is not allowed in an Option A cell. A criterion a Windows-only phase cannot measure (cross-platform support, ease
      of automated testing in CI) cites the repo files that carry it (for example the `editorhost` platform layers) and
      says which phase measures it.
    - **Option B** cells cite a doc URL with its version. "not verified" is allowed only in an Option B cell, and only
      with a stated reason (the host's documentation is silent, or closed). Each examined host's Parameter automation, MIDI injection, Plugin state / preset loading and in-process extension (FR-084) cells must each be backed by a doc URL with its version (for Carla, a source URL at a tag or commit also counts).
  - **Two existing hosts examined for Option B**, REAPER and Carla (FR-084), each in its own column, by its own documentation (Carla also by its source). A cell with no verification says
    "not verified: <reason>" and makes no claim (plan §7.1: "Do not assume a particular host has a sufficiently
    accessible control API without verifying it").
  - **The answers to R1 to R10, R14, R15, R26 and R27**, each citing its entries.
  - **A verdict for each of Q1, Q2, Q3, Q5, Q12 and Q15** ("held" or "overturned"; Q1 may also be "open for the user") under the criteria of FR-083, citing
    its entries.
  - **The status of D1, D2, D3 and D4** after the measurements (D6 and D7 are confirmed by Phases 9 and 3; this phase
    records only its inputs to them).

  Source: roadmap line 656-658, line 672-673, line 677; R-table (lines 438-480).
- **FR-072 (record check).** `apps/krate-demo/probes/checks/check-records.mjs`, with a `--self-test`, exits non-zero
  unless all of these hold:
  - `results.md` has every entry of FR-070 with all six fields, and each Environment field has the FR-006 sub-fields
    (commit SHA, module path / size / mtime, class ID, plugin version, Windows build, tool versions);
  - every Option A cell of the `hosting.md` table contains a `P1-NN` that exists, a repo `file:line` whose file exists,
    or a URL; an Option A cell reading "not verified" fails;
  - the table has an Option B column for each of REAPER and Carla; every Option B cell contains a URL, or "not verified: " followed by a reason; the Parameter automation, MIDI injection, Plugin state and in-process extension rows of each examined host contain a URL;
  - the Q1 verdict is exactly one of "held", "overturned" or "open for the user", and "open for the user" names the extension mechanism with its URL;
  - every line of P1-09 and P1-16 that states a fact carries a URL or a `P1-NN` (SC-027);
  - P1-02 and P1-20 cite only figures from lane L5's record, never one marked "provisional";
  - each required R-id and each of the six rulings appears with a citation.

  Its test file is `apps/krate-demo/probes/checks/check-records.test.mjs`.

  Source: roadmap line 673 ("holds no claim about an existing host's control API without a cited verification").
- **FR-073 (analysis scripts).** The judgements of FR-031, FR-035, FR-036, FR-037, FR-042 and FR-051 are computed by Node
  scripts under `apps/krate-demo/probes/analysis/`: a WAV reader, RMS and onset (with the -100 dBFS floor), null depth,
  the controlled render pair of FR-031 check 2, the controlled image pair (rect diff with its no-change control), the
  FR-035 frame-difference detector with its calibrated threshold, frame statistics (frame count against wall clock, identical-frame share), and the clock calibration of FR-008 (offset and error bound from the exchanges). They use only Node built-ins. Each script has a `node --test` file run on synthetic inputs with
  known answers. Source: Cross-Cutting "Tests: a failing test first"; "Helper scripts are Node".
- **FR-074 (lanes file).** `specs/krate-demo-phase1/evidence/lanes.md` lists every lane of "Lanes that need the user"
  below. For each it gives the script under `specs/krate-demo-phase1/evidence/`, what the user does first, the command,
  and the record file. Source: roadmap Workflow Hand-off, lines 616-621.

### J. What the phase must not change

- **FR-080.** No file under `plugins/`, `dsp/`, `tests/` or `extern/` changes. Source: roadmap line 682.
- **FR-081.** No `package.json`, `package-lock.json`, `tsconfig.json` or `node_modules` is added under `apps/krate-demo/`.
  The probes use only Node built-ins. Source: roadmap line 683 ("build an orchestrator beyond the IPC probe"); Phase 4
  owns the scaffold.
- **FR-082.** Nothing in the phase calls a model, a speech service or an MCP server. The only network connections are
  the IPC probe's `127.0.0.1` socket and the OBS probe's local websocket. The plugin's own update check (FR-045) is the plugin's existing behaviour and is recorded, not added; seeded runs suppress it (FR-046). `apps/krate-demo/probes/checks/no-ai-no-network.mjs`, with a
  `--self-test` and a `no-ai-no-network.test.mjs`, scans every code file under `apps/krate-demo/probes/` (`.mjs`, `.js`,
  `.cpp`, `.h`, `.json`, `CMakeLists.txt`) and exits non-zero on: a model, speech or MCP package or SDK name (the plan
  stage lists the patterns, at least `@anthropic-ai`, `openai`, `@modelcontextprotocol`, `speech`, `tts`); a URL outside
  a comment whose host is not `127.0.0.1` or `localhost` (a doc citation in a comment is allowed); a socket bind or
  connect to an address other than `127.0.0.1` (SC-007). Source: S1; Cross-Cutting "No AI inside".
- **FR-083 (verdict criteria for the rulings).** These are the criteria FR-071 applies:
  - **Q1 (dedicated host)** holds if the spike demonstrates all six Milestone 1 items (SC-010) and the exit criterion
    (SC-011), **and** the addendum row (Presentation API access, roadmap line 406) decides the §7.1 comparison: no examined Option B host (REAPER, Carla) has an in-process extension mechanism that could reach a plugin's `IEditController` (FR-084). The parameter automation, MIDI injection and plugin state rows of the examined hosts are recorded for the record and do not alone turn Q1.
    R2 ("Is a dedicated host justified, or should the first version use an existing host?", roadmap line 448) is answered by that comparison. The verdict is one of three:
    - **held**;
    - **overturned**, only when SC-010 or SC-011 fails;
    - **open for the user**, when an examined host has such an in-process extension mechanism. It is never recorded as held in that case: the entry names the mechanism and its citation, and Q1 waits for the user's decision.
  - **Q2 (separate process, stdio)** holds if:
    - stdio carried all 10,000 round trips of every stdio series (`echo` and `echo_ui`, both conditions, FR-064) with no lost, duplicated or malformed message;
    - stdout stayed clean, or was kept clean by a recorded mitigation, in both the headless and the window-mode session
      (FR-061);
    - P1-22 shows the client survived the simulated crash and the simulated hang, detected each, and kept its log
      (D2's stated reason, "Crash isolation", roadmap line 375).

    The latency numbers (L5) are recorded and compared with the socket, but alone they overturn nothing (DS9).
  - **Q3 (Windows first)** holds unless a Windows-specific blocker is recorded. Each recorded blocker cites the Windows
    API or behaviour involved (docs URL, or the P1-NN that hit it). Whether another OS shares a blocker is not judged
    in this Windows-only phase: the verdict states "not judged for other OSes; Phase 21" as its limit.
  - **Q5 (VST3 only)** holds if no probe needed another plugin format.
  - **Q12 (OBS first)** is about how the plugin window is recorded (roadmap lines 77-79); the audio route is D4's
    question (FR-025). It holds if:
    - FR-050 items 1, 3, 4, 5 and 6 pass (item 2 is an assessment for FR-025, P1-09 and D4, not a Q12 criterion);
    - the 60 fps run skipped at most 0.1 % of its frames (render plus output, `GetStats`);
    - the frame count `ffprobe -count_frames` reports is within ±0.5 % of the wall-clock recording length × 60;
    - duplicated frames are counted rather than hidden by a constant-frame-rate file: over the same moving-content
      interval of at least 10 s (the FR-035 change series with one note held, so any audio-driven view moves too), the
      share of frames identical to their predecessor (whole frame, below FR-035's noise threshold) is recorded for the
      OBS file and for the FFmpeg file of L3. The editor's own redraw rate is not known and may be below 60 Hz, so the
      share is not judged against an absolute bar: Q12 is overturned toward FFmpeg if OBS's share exceeds FFmpeg's by
      more than 5 percentage points. Both shares and the interval are in P1-14 and P1-15.

    Otherwise the entry names the better candidate from FR-052 and FR-053.

    **Ruling 2026-12-14 (records close):** Q12 is **overturned toward FFmpeg ddagrab**. The share rule is applied
    against the ddagrab variant of L3 (P1-15 `ddagrab/`), not the gdigrab file, whose frames were all uniform: OBS's
    share exceeds ddagrab's by more than 5 points. ddagrab also records the option menu and the tooltip (FR-055),
    which OBS window capture does not. Recorded with it, as open for Phase 9: ddagrab's whole-monitor run dropped
    frames above the 0.1 % bar Q12 applies to OBS (P1-15), and the two shares are measured over different content
    (the whole monitor against OBS's canvas) with different noise thresholds (P1-14, P1-15).
    **Update 2026-12-15 (lane L3c):** cropped to the editor's client rectangle, ddagrab dropped 2 frames of 4036,
    inside the 0.1 % bar, and still recorded the menu and the tooltip (P1-15 `ddagrab-crop/`). The dropped-frame item
    is closed for the cropped capture. The share comparison over different content does not reopen the ruling, since
    OBS window capture records no option menu or tooltip (user, 2026-12-15). Open for Phase 9: crop (popups past the
    editor's edge are cut off) or whole monitor (72 frames dropped), and how the capture controller finds and keeps
    the window's screen rectangle (lane L3c finds it by title, outside the host protocol; a moved window breaks it).
  - **Q15 (instant set of a non-automatable parameter)** holds if FR-040 shows the processor, the controller and the UI
    all follow an instant set. Otherwise the ruling is overturned toward "a demo file never sets a non-automatable
    parameter".

  Source: roadmap line 38-39 ("Phase 1 may still overturn Q1, Q2, Q3, Q5, Q12 or Q15 with a measurement"); DS9.

- **FR-084 (Option B hosts and the in-process extension check).** `hosting.md` examines two existing hosts for Option B:
  REAPER (ReaScript, OSC and web remote, by its documentation) and Carla (OSC remote control, by its documentation and
  source). Plan §7.1: no host is assumed to have a sufficient control API without verification.
  - Each host has its own column. A Carla cell may cite a source file URL at a tag or commit as well as documentation.
  - **In-process extension check.** For each host, `hosting.md` records, cited from its documentation (Carla: and
    source), whether the host has an in-process extension mechanism (a native extension, a scripting or plugin API running
    in the host process) that could reach a plugin's `IEditController`. The cell says "has" or "has not" and cites a
    URL; it may not read "not verified".
  - **Effect on Q1.** If either host has such a mechanism, the Q1 verdict is "open for the user" (FR-083), with the
    mechanism and what it would need named. The addendum row decides Q1; the other rows are recorded for the record.
  - The examination is recorded in P1-24 and answers R2 with FR-083.

  Source: CQ4 and CQ5 rulings; roadmap line 406; plan §7.1.

---

## Success Criteria

"Agent" means the workflow runs it. "Lane Lx" means its evidence comes from a lane in the next section. The probe SCs
pass on their numbered entry in `specs/krate-demo/probes/results.md`.

**Build and checks (agent)**

- **SC-001.** Configuring the separate tree `build/krate-demo-probes` (FR-009) with `-DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON` and building target `krate_demo_host_spike` there (`--config Release -- -m:2`) succeeds. The user's `build/windows-x64-release` is not configured by any phase command, and a grep of its `CMakeCache.txt` after the build finds no `VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=ON`. A regeneration that cmake runs itself on a later build of that tree adds only the OFF entry (SC-030). `node tools/check-build-warnings.js <log>` reports 0
  warnings on the log of a build that compiled every spike TU (a clean build of the target, not an incremental one).
  The same log names no plugin project: a grep for `<Plugin>.vcxproj` over every directory under `plugins/` (for
  example `Profundum.vcxproj`), for `KrateDSP` and for `KratePluginsShared` finds nothing (FR-001).
- **SC-002.** `node apps/krate-demo/probes/checks/no-input-injection.mjs` exits 0 over `apps/krate-demo/probes/`.
  `node --test "apps/krate-demo/probes/checks/*.test.mjs"` (the quoted-glob form: Node v24 does not accept a bare
  directory as a `--test` argument) passes, including a self-test case per forbidden pattern of FR-014 that shows each
  one is caught.
- **SC-003.** `node --test "apps/krate-demo/probes/analysis/*.test.mjs"` passes. Each analysis function has at least one
  case with a known answer:
  - RMS of a sine at a set level within 0.01 dB;
  - an onset at a known sample found exactly, including a case whose pre-event reference is digital silence (the
    -100 dBFS floor of FR-036 applies, and a lone denormal-level sample before the true onset is not found);
  - the null depth of a signal against itself plus noise at -70 dB reading 70 ± 1 dB;
  - the controlled render pair of FR-031 check 2: a synthetic pair identical before a known sample and different after
    it passes; a pair that differs before it too fails;
  - the controlled image pair of FR-031 check 3: a change inside the rect with an unchanged no-change pair passes; a
    change only outside the rect fails; a no-change pair with differing pixels reads "inconclusive";
  - the FR-035 frame-difference detector: a synthetic frame sequence with encoder-like noise of known spread and one
    step change at a known frame finds that frame exactly, and finds nothing on the noise alone;
    - frame statistics: a sequence with a known number of repeated frames reports that number;
  - the clock calibration of FR-008: synthetic exchanges with a known offset and known round trips give the offset within half of the smallest round trip, report exactly that bound, and take it from the exchange with the smallest round trip.
- **SC-004.** `node apps/krate-demo/probes/checks/check-records.mjs` exits 0 on the finished records, and its
  `--self-test` passes, including cases that:
  - fail an uncited `hosting.md` cell;
  - fail an Option A cell reading "not verified";
  - pass an Option A cell citing a repo `file:line` that exists, and fail one citing a file that does not;
  - fail an Option B "not verified" with no reason;
  - fail an entry whose Environment lacks an FR-006 sub-field;
    - fail a P1-20 figure marked "provisional";
  - fail a `hosting.md` table with no Option B column for REAPER or none for Carla;
  - fail a Q1 verdict that is not "held", "overturned" or "open for the user", and an "open for the user" with no extension mechanism and URL;
  - fail an in-process extension cell with no URL or reading "not verified".
- **SC-005.** The refusal cases run with `LOCALAPPDATA`, `CommonProgramFiles` and `CommonProgramFiles(x86)` redirected to
  temporary directories, each holding a stub file at `...\VST3\Stub.vst3` (and `Programs\Common\VST3` for
  `LOCALAPPDATA`); the user's real folders are never named. For each of the three roots, and for variants of one root
  (upper-case path, forward slashes, a path reaching it through `..`, a path reaching it through a directory junction
  created in the temp directory), the spike exits non-zero before loading, with the FR-011 message, and its log has no
  `Module::create` line. The commands and outputs are quoted in P1-01.
- **SC-006.** Both of these hold (FR-080, FR-081):
  - `git diff --name-only 033f2e86` (the phase's base, modified tracked files; the branch was rebased after this spec
    was written against `35e99b85`, which is no longer an ancestor of HEAD) lists no path under `plugins/`, `dsp/`,
    `tests/` or `extern/`;
  - `git status --porcelain --untracked-files=all` (new files too, since nothing in the phase is committed) lists no
    path under `plugins/`, `dsp/`, `tests/` or `extern/`, and no `package.json`, `package-lock.json`, `tsconfig.json`
    or `node_modules` path under `apps/krate-demo/`.
- **SC-007 (spike uses only the VST3 pathway; no AI, no network).**
  `node apps/krate-demo/probes/checks/spike-isolation.mjs` (with `--self-test` and `spike-isolation.test.mjs`) exits
  non-zero if:
  - any file under `apps/krate-demo/probes/host-spike/` has an `#include` that resolves to a path under `plugins/` or
    `dsp/`;
  - `apps/krate-demo/probes/host-spike/CMakeLists.txt` names a plugin target, `KrateDSP` or a `plugins/shared` target in
    `target_link_libraries`, `add_dependencies` or `target_include_directories`;
  - a C++ source under `host-spike/src/` contains Profundum's class ID or one of the covered IDs (0, 1, 100, 105, 420,
    1001, 1002) as a literal passed where a `ParamID` is expected (the plan stage defines the pattern; IDs belong in `steps/*.json`);
  - a C++ source under `host-spike/src/` reads a probe-step file or implements a step interpreter or a stdin wait (FR-007): it names `steps/` or `wait_for_user` (the plan stage defines the pattern).

  And `node apps/krate-demo/probes/checks/no-ai-no-network.mjs` (FR-082) exits 0. Both self-tests have a case per
  pattern. Source: FR-005, FR-030, FR-082; roadmap lines 671-672.

- **SC-031 (driver and launcher, agent).** `node --test "apps/krate-demo/probes/driver/*.test.mjs"` passes. Cases with known answers:
  - a step file with three untimed steps and two timed entries makes the three live calls in order and one `upload_schedule` call whose entries carry the stated sample indices (FR-007);
  - a `pause` step stops the driver and resumes it only when the lane script's prompt hook resolves;
  - a step naming an unknown method is refused before any call;
  - the launch environment redirects `APPDATA` to a fresh, empty directory; seeding writes exactly `{"last_check_epoch": N}` with `N` an integer within 2 s of now, at `<APPDATA>\Krate Audio\<plugin>\update_state.json`; the unseeded mode writes no file (FR-046).

**Headless probes (agent; Profundum loaded from the build tree, no window)**

- **SC-010 (Milestone 1, headless half).** P1-01, P1-02, P1-03, P1-07 and P1-08 exist and show:
  - Profundum loaded from `build/windows-x64-release/VST3/Release/Profundum.vst3`, with load time recorded;
  - a parameter set programmatically, with readback within 1e-6 for all three covered parameters (FR-032);
  - MIDI sent: each of three notes, spaced by at least `getTailSamples()` + 500 ms (FR-036), onsets within 10 ms of its
    scheduled sample, and the RMS of the 100 ms after the note on is at least 40 dB above **max(the RMS of the 100 ms
    before it, -100 dBFS)**;
  - audio captured: WAV sample count = blocks × 256 exactly, 48 kHz, two channels, float;
  - every block of a 60 s run processed, with the per-block log present (the lateness numbers are SC-029's, from L5);
  - the `ProcessContext` dumps of block 0 and the last block (FR-023): 48 kHz, 120 BPM, 4/4, playing, the three
    `kTempoValid` / `kTimeSigValid` / `kProjectTimeMusicValid` flags set, and `projectTimeSamples` of the last block =
    its block index × 256.
  - the controlled render pairs of FR-031 check 2 for MacroWeight, VoiceMode and MorphPosition: for each, the
    post-change null depth, the pre-change null depth, and pass, fail or "not applicable: <reason>" by FR-031's rule.

  The two Milestone 1 items that need the window ("the actual custom UI updates", "the plugin window is captured") are
  SC-020 and SC-022.
- **SC-012 (repeatability).** P1-08 gives the onset samples of both runs: equal for all three notes, or the entry says
  D3 is not confirmed and why. It gives the null depth between the two WAVs, and states "D4 repeatable" only at 60 dB or
  more.
- **SC-013 (removed in review).** The abort SC went with FR-038 (Phase 5 owns plan §19.2). P1-07 quotes the spike log
  of FR-015's six stop steps, in order, as hygiene evidence with no threshold.
- **SC-014 (preset, reset, Q15 processor side).** P1-10, P1-11 and P1-12 exist:
  - `loadPreset` returned true for both presets, and the fresh-controller readback matches;
  - each reset route has its time, its state-bytes comparison and its null depth against a fresh instance;
  - 1001's processor-state and controller readback are recorded for "B" and back, with the handler calls that arrived.
- **SC-015 (IPC, functional).** P1-20 gives, for each of the eight series of FR-064 (stdio and the socket, `echo` and `echo_ui`, both conditions): 10,000 round trips each, the lost / duplicated / malformed counts, and the thread that answered (the IPC thread for `echo`, the UI thread for `echo_ui`, from the FR-021 log); the times are SC-029's. P1-21 gives the count of non-protocol stdout bytes
  over the headless FR-061 session (the window-mode count is SC-021's), the subsystem result, and the two FR-062
  version-mismatch cases: the spike's error response to `"probe": 2`, and the client's rejection of a `"probe": 2`
  reply.
- **SC-016 (containment).** P1-22 shows, for the simulated hang and the simulated crash: detection time, exit code (the
  crash's is exactly `0xC0DE0001`, FR-063), the client still running, the surviving log, and no Windows Error Reporting
  dialog or dump: the run finished inside its timeout, and no new file appeared in `f:/tmp/crashdumps`
  (`tools/test-crash-dumps.js:23`) or in any other dump folder the plan stage names with its docs citation.
- **SC-017 (real setup untouched, headless).** Every headless run's record has the FR-013 recursive before and after
  listings of all six roots, with the comparison outcome (identical; or inconclusive with the process that had a Krate
  module loaded; never "changed otherwise"). It states the redirected `APPDATA` it used and the launcher's check that
  the directory no longer exists after the spike exited (FR-012).

- **SC-032 (schedule on the sample clock, agent, headless).** For FR-036's three notes and a 20-change MorphPosition series (FR-035's schedule, headless), the spike's log gives each schedule entry's scheduled sample and the sample at which the audio thread applied it: equal for every entry. The record shows the schedule arrived as one `upload_schedule` call and that no live `set_parameter` or `note` call was made between the first and the last entry (FR-007). P1-07 quotes the log lines.

**Lanes that need the user (each closes `pending-lane` until its record exists)**

- **SC-020 (window round trip, L1).** P1-04 has the six checks × four controls of FR-031, each pass, fail,
  inconclusive or "not applicable: <reason>" with evidence (check 2's from the headless render pairs of SC-010). Each
  check-3 and check-4 result cites its no-change crop pair and its change crop pair under
  `specs/krate-demo/probes/records/P1-04/`, with the analysis output (differing-pixel count of each pair against the
  FR-031 bars). Check 4 also records the `getParamStringByValue` text and the user's answer on whether the crop shows
  it. Check 5 has the recorded gesture sequence. Check 6 has the two `getState` readings around the carrying
  `process()` call. The log shows the L1 order of FR-031 was kept. This SC records the round trip; the exit gate is
  SC-011.
- **SC-011 (exit criterion, L1 + agent).** The one definition of the phase's exit criterion (plan §21: "host automation
  drives the real UI and sound without GUI interaction for parameter changes"). It is met only when all of these hold:
  - SC-002 passes (no input injection) and SC-007 passes (only the VST3 pathway);
  - FR-031 check 3 passes, by the controlled image pair rule, for the knob (MacroWeight), the segment control
    (VoiceMode) and the custom-drawn view (MorphIndicatorSlider), from captures taken before any GUI interaction (the
    L1 order);
  - FR-031 check 4's image pair passes for the read-out (MorphPosition `CParamDisplay`);
  - FR-031 check 2 passes for MacroWeight: with a note held, the controlled render pair's post-change segments null
    below 20 dB and its pre-change segments at 60 dB or more.
- **SC-021 (Q15 UI side, scale, update check: L1).**
  - P1-12 records whether the 1001 segment button shows the new selection.
  - P1-13 records the starting zoom step, the `setContentScaleFactor` outcome, the redirected `ui_state.json`, and the
    real `ui_state.json` listing, identical before and after.
  - P1-23 records, for the dedicated unseeded opening, whether an update check started and whether a banner showed (SC-034).
  - P1-21 records the count of non-protocol stdout bytes over the window-mode FR-061 session.
- **SC-033 (content scale pinned, L1, L2).** Every FR-031 and FR-035 capture's record states the content scale in effect (1.0) and the client-area size (960 x 600). P1-13 states the monitor's scale and lists every `setContentScaleFactor` call the spike made with its value: no call carries the monitor's scale unless that scale is 1.0, and the only calls are FR-044's `1.0` then `2.0`, after the capture pairs (FR-047).
- **SC-034 (update check, L1 and every window lane).** Every window run except the dedicated opening has, in its record, the seed's path and content and the SHA-256 of the seed file before and after the run: equal (FR-046). The dedicated opening's P1-23 records whether the check started, whether `update_state.json` appeared in the redirected directory (the positive control), whether a banner appeared in the captured window, and the suppression route for Phases 9 and 12. If the dedicated opening shows no check, the entry says so, and the seeded runs' evidence is the unchanged file alone.
- **SC-022 (OBS, L2).** P1-14 has FR-050 items 1, 3, 4, 5 and 6 with pass or fail, and item 2's assessment. For a run of
  at least 60 s it gives the start delay, the skipped and total frames (render and output), the `ffprobe -count_frames`
  frame count against wall-clock length × 60, duration, and the identical-frame share of FR-083's moving-content
  interval. P1-05 gives the median and maximum parameter-to-visible delay over at least 20 changes, with the
  `GetSceneItemTransform` mapping, the calibrated threshold and its no-change interval, and the uncertainty budget of
  FR-054 (one frame period, 16.7 ms at 60 fps, plus the origin-error bound and the clock-calibration bound of FR-008, whose offset, exchange count and bound it also records). P1-17 gives the A/V offset, its budget and
  its method. P1-18 records whether the menu and the tooltip appear in the recording. OBS isolation (DS8): after the
  run, the current profile, scene collection and record directory equal the ones recorded before it; the user's
  profile's `GetVideoSettings` and `GetRecordDirectory` responses are equal before and after; the profile and
  collection lists before and after are recorded, with what the probe left behind named (the `krate-demo-probe` scene
  collection, unless OBS ran portable) and the probe profile removed.
  **Ruling 2026-12-15 (user):** no further OBS run. Q12 is overturned toward ddagrab (FR-083), so SC-022 is closed on
  the run of 2026-12-14 as recorded: P1-05's delay over 19 of 20 changes (change 6 undetected, changes 1 to 10
  overlapping the FR-055 interaction) and the profile list read right after RemoveProfile still naming
  `krate-demo-probe` stay as recorded gaps of a capture path that is not used; the L2 re-run is dropped.
- **SC-023 (FFmpeg, L3).** P1-15 gives, for a `gdigrab` window capture of at least 60 s: start delay, dropped and
  duplicated frames, frame count, duration, frame rate, the identical-frame share over the same FR-035 change series,
  and whether the editor content is visible (not black).
- **SC-024 (unattended, L4).** P1-19 records, for the hands-off run and the locked run, the four FR-056 outcomes.
- **SC-025 (bundle, L0, only if needed).** If `Profundum.vst3` is absent from the build tree when the phase runs, L0's
  record shows the user confirmed Profundum was unloaded, the target built with `-m:2`, and
  `node tools/check-build-warnings.js` reported 0 warnings on its log. If the bundle is present, P1-01 records its mtime
  and L0 is "not needed".
- **SC-029 (timing readings, L5).** Run alone, with nothing else executing (the record lists the processes running and
  the user's confirmation that no build, gate or agent lane was active). P1-02 gives the process-loop lateness over a
  60 s headless run: median, p99, maximum and the count of late blocks. P1-20 gives, for each of the eight series of FR-064, the median, p99 and maximum round trip and the jitter over 10,000 round trips, and reports the transport cost (the `echo` series) and the UI-thread hop (the `echo_ui` series, and its median minus the matching `echo` median) as separate figures. Only these figures are
  cited by `hosting.md`; SC-004 fails a cited figure marked "provisional".

**Decision record (agent, after the lanes)**

- **SC-026.** `specs/krate-demo/decisions/hosting.md` exists and SC-004's check passes on it. It examines REAPER and Carla for Option B, citing each host's documentation (Carla's source too) with URL and version, and records the in-process extension check of FR-084 for each. It gives each of Q1, Q2, Q3, Q5, Q12
  and Q15 a verdict by the FR-083 criteria (Q1: held, overturned or open for the user), citing entries. It gives R1 to R10, R14, R15, R26 and R27 each an answer
  citing at least one entry.
- **SC-027.** P1-09 and P1-16 cite a doc URL and version, or a measurement, for every statement about the three
  non-WAV audio routes and about direct capture. SC-004's check fails an uncited line in these entries.
- **SC-028.** P1-24 (REAPER, Carla and the in-process extension check) and P1-25 exist. P1-25 names the VST3 SDK version 3.8.1 and its MIT licence (`vsttypes.h:27`,
  `LICENSE.txt:1`), and every other library it compares, each with URL, version and licence.

**macOS and Linux (CI, PENDING-CI)**

- **SC-030.** The root `CMakeLists.txt` edit (FR-002) leaves the default build unchanged.
  - **Locally (agent, configure only, no build):** before the FR-002 edit is applied, configure a scratch directory
    with the `windows-x64-release` preset's generator ("Visual Studio 17 2022", `CMakePresets.json:38`) and default
    options; after the edit, configure a second scratch directory the same way. Pass when: no
    `krate_demo_host_spike.vcxproj` exists anywhere under the second directory; its `CMakeCache.txt` has
    `VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=OFF`; and the sorted list of cache variable names of the two directories
    differs only by that entry. (A Visual Studio build tree has no `help` target, so `cmake --build <dir> --target help`
    is not used.) Both scratch directories are deleted afterwards.
  - **CI (PENDING-CI):** in `.github/workflows/ci.yml`, jobs `build-windows` (`:468`, "Windows (MSVC)"),
    `build-macos` (`:813`, "macOS (Clang)") and `build-linux` (`:1340`, "Linux (GCC)") conclude green; the logs of
    their "Configure CMake" and "Build All Targets" steps (`:545`, `:553`; `:858`, `:867`; `:1394`, `:1405`) contain no
    line with `krate_demo_host_spike`; and their "Compiler warning check" step passes. Closes PENDING-CI until the user
    pushes a pull request to `main`.

---

## Lanes that need the user

Each lane is a Node script under `specs/krate-demo-phase1/evidence/`, listed in `evidence/lanes.md` (FR-074). The main
loop runs it after asking the user. No agent runs it. Every lane script:
- writes the FR-013 listings before and after;
- redirects `APPDATA` (FR-012);
- seeds the update-check cooldown in every window run except the dedicated opening (FR-046);
- drives the spike only through the probe driver (FR-007), which pauses for the user between calls;
- writes its records under `specs/krate-demo/probes/records/` and its media under `F:/tmp/krate-demo-probes/` (DS4).

| Lane | Why it needs the user | What the user does first | What is run | Record |
|---|---|---|---|---|
| **L0** Profundum bundle build (only if the bundle is absent) | Building the `Profundum` target copies it into `%LOCALAPPDATA%\Programs\Common\VST3` and its presets into `%PROGRAMDATA%\Krate Audio\Profundum` (`KratePlugin.cmake:370-411`). A plugin loaded in the user's host locks the folder. | Unloads Profundum from every host and confirms. | `evidence/lane-l0-profundum-bundle.js`: `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target Profundum -- -m:2`, log to `F:/tmp/krate-demo-probes/l0-build.log`, then `node tools/check-build-warnings.js` on it | `specs/krate-demo-phase1/evidence/records/l0-profundum-bundle.md` |
| **L1** Window round trip | Opens Profundum's real editor on the desktop (DS2) | Closes nothing. Keeps the machine free for about 5 minutes and the pointer off the editor until asked. Answers, for each check-4 crop, whether it shows the recorded text. Drags the MacroWeight knob once by hand when the script asks. | `evidence/lane-l1-window-roundtrip.js`: the spike in window mode with the FR-031 (in its L1 order), FR-040, FR-041 and FR-044 steps, seeded (FR-046); then the dedicated unseeded opening for FR-045, as its own session with a fresh `APPDATA`; then the window-mode FR-061 stdio session through `ipc-probe.mjs` | P1-04, P1-06 (gesture part), P1-10/P1-12/P1-13 (UI parts), P1-21 (window-mode count), P1-23 under `specs/krate-demo/probes/` |
| **L2** OBS window capture | A real-window recording on the desktop, and OBS must be installed | Installs OBS Studio (33.0.3 at the survey, or newer), or chooses a portable install so the probe's scene collection stays out of their own OBS config (DS8). Enables the websocket server (Tools → WebSocket Server Settings) on port 4455. Sets `KRATE_DEMO_OBS_PASSWORD` in the shell that runs the lane. Starts OBS. Installs FFmpeg first (L3), so that `ffprobe` exists. During the run, opens one `COptionMenu` and hovers one control when asked. | `evidence/lane-l2-obs-capture.js`: the spike in window mode, `obs-probe.mjs`, the FR-035 change series, then the analysis | P1-05, P1-14, P1-17, P1-18 |
| **L3** FFmpeg window capture | A real-window recording on the desktop, and FFmpeg must be installed | Installs FFmpeg (`n9.1` at the survey, or newer) on `PATH`, or sets `KRATE_DEMO_FFMPEG` to its folder | `evidence/lane-l3-ffmpeg-capture.js`: the spike in window mode with the FR-035 change series (one note held) and `ffmpeg-probe.mjs` | P1-15 |
| **L4** Unattended and locked runs | Needs the user away from the machine, and the workstation locked once | Starts the script, then leaves the machine. For the second run, locks the workstation (Win+L) when the script says so. Returns after the time the script prints. | `evidence/lane-l4-unattended.js`: the L2 setup twice, with no prompts | P1-19 |
| **L5** Timing readings, alone | Wall-clock measurements need an idle machine: nothing else may run, and no workflow agent may be active (root `CLAUDE.md`, timing-sensitive tests; task constraint "timing cases run alone, outside this workflow") | Confirms that no build, gate, agent lane or other heavy program is running, and leaves the machine idle for the run | `evidence/lane-l5-timing.js`: the headless spike for the 60 s FR-022 pacing run, then `ipc-probe.mjs` for the FR-060 round-trip timings; no window opens | P1-02 (lateness), P1-20 (times) |
| **CI** | Only the user triggers CI | Pushes a pull request to `main` | `ci.yml` `build-windows`, `build-macos`, `build-linux` | The run's job logs, quoted in compliance (SC-030) |

Lanes the workflow lists that this phase does not need, and why:
- pluginval and `tools/gen-screenshots.js`: no plugin source changes (FR-080).
- An authoring trial and voice files: no demo file exists yet.
- The CPU lane (`tools/run-cpu-tests.js`): no C++ timing test case. The phase's wall-clock readings are lane L5.
- clang-tidy: DS3.
- A WSL build: the spike is Windows-only (DS1).

---

## Contracts

Phase 1 adds and changes **no versioned contract**.
- No JSON Schema is added under `apps/krate-demo/contracts/` (Phase 4 creates the directory).
- The demo-file schema does not exist yet, so `FORMAT.md` does not change.
- The IPC probe's message shape (DS7, FR-062) is a probe convention with a `"probe": 1` check at both ends. It is not the
  host protocol: Phase 5 defines `host-protocol` as a versioned schema from the measurements in P1-20 and P1-21.
- `results.md` and `hosting.md` follow a fixed document layout (FR-070, FR-071), checked by `check-records.mjs`. They are
  documents, not schemas.

---

## Safety

- **Where plugins are loaded from:**
  - Only the explicit path given, by default `build/windows-x64-release/VST3/Release/Profundum.vst3` (FR-010).
  - Paths under the system VST3 folders are refused before loading (FR-011, SC-005).
  - Nothing scans a folder.
- **Settings redirected:** `APPDATA`, for every spike run, to a fresh temporary directory that is deleted at exit
  (FR-012). That covers `ui_state.json` (the remembered zoom, `editor_zoom.h:6-8`) and `update_state.json`, which every window run except the dedicated FR-046 opening seeds with `{"last_check_epoch": <now>}`, so the plugin starts no update check.
- **What is never written:** the system VST3 folders; `%PROGRAMDATA%\Krate Audio`; the real `%APPDATA%\Krate Audio`;
  `%USERPROFILE%\Documents\Krate Audio`. No preset save or import is called (FR-013). Every lane proves it with before
  and after listings (SC-017, SC-021).
- **Where files are written:**
  - text records under `specs/krate-demo/probes/records/`;
  - media under `F:/tmp/krate-demo-probes/`;
  - spike temporaries in the redirected temporary directory;
  - OBS recordings into the record directory the probe sets, under `F:/tmp/krate-demo-probes/`, restored afterwards
    (DS8).

  No recording or WAV is committed.
- **OBS:** the probe touches only the profile and scene collection it created and restores the user's current ones
  (DS8). The password is never written down.
- **How the host and its notes are stopped:** the graceful stop sequence of FR-015 releases every held note before
  deactivation. A forceful kill ends all audio with the process, because there is no audio device (D4). Every probe
  client sets a timeout after which it kills the spike and records the run as failed (FR-063). The simulated crash
  uses `TerminateProcess` with error-reporting dialogs disabled, so no dialog appears on the desktop (FR-063).
- **Network:** only `127.0.0.1` (the IPC socket and the OBS websocket). No model, speech or MCP call (FR-082).
- **A test must never touch:** the user's installed plugins, their OBS profiles, their settings files, their
  presets, or WSL (never shut down or restarted).
- **Build tree:** the spike builds in `build/krate-demo-probes` only; the user's `build/windows-x64-release` is never configured with the probe option (FR-009).
- **Machine load:** one heavy job at a time. The build is capped at `-m:2`. The IPC and pacing timings are read only
  in lane L5, alone on an idle machine (SC-029); agent runs record only their functional results and mark any time
  they print "provisional, not cited".
- **OBS leftovers:** the probe removes its profile; obs-websocket 5 cannot remove its scene collection, so the lane
  names it for the user to delete, or the user runs a portable OBS (DS8).

---

## Edge cases (as far as Phase 1 reaches them)

| Case | Phase 1 behaviour |
|---|---|
| Invalid or stale demo file | Not reachable: Phase 1 has no demo file and no validator (Phase 7) |
| Unknown parameter ID in a probe-step file | The spike reports it (`getParameterInfo` finds no such ID) and refuses the step before any `process()` call. The record lists it. |
| Unknown preset path, or a preset of another class | `loadPreset` returns false (class ID check, `vstpresetfile.cpp:129-140`). The spike reports the step as failed and keeps running. Tried once in P1-10 with a Membrum preset. |
| Unknown pattern or element name | Not reachable (patterns: Phase 6; elements: Phase 2) |
| Ramp on a non-automatable parameter | Not tried. Q15 refuses ramps on 1001. Phase 1 records instant sets only (FR-040). |
| Plugin crashes or hangs during a run | Simulated in the spike (FR-063). The client detects it by exit code or timeout, keeps its log and marks the run failed. The real plugin is not made to crash. |
| Notes left on after an abort | The graceful stop releases them (FR-015, logged, no threshold). A kill ends all audio with the process (D4). The abort probe and its release bar are Phase 5's (plan §19.2). |
| Editor closed during a run | In L1 the script asks the user to close the editor once, near the end. The record shows whether the spike kept processing, whether the controller's view-dependent timers stopped, and whether any later parameter set still read back correctly. |
| Recorder not running | `obs-probe.mjs` with OBS not running, or the websocket disabled, fails within 5 s with the connection error and records it. No recording is assumed. Tried once in L2, before OBS starts. |
| Recorder returns an error | Any websocket request error is recorded with its code and comment, and the probe stops the recording if one is active |
| Missing or mis-sized voice file | Not reachable: no narration (Phase 14) |
| Catalog or contract version mismatch | Not reachable (catalog: Phase 6; contracts: Phases 2 to 5). The probe-message version mismatch is FR-062. |
| Profundum bundle absent from the build tree | The spike exits with "module not found" and the run records that L0 is needed |
| Build-tree bundle older than HEAD | Allowed: Phase 1 changes no plugin source. P1-01 records the bundle's mtime and version. |
| High-DPI display or a remembered zoom other than 100 % | Redirected `APPDATA` gives the default step. The spike is per-monitor DPI aware and pins content scale 1.0 (FR-047). P1-13 records the display scale and the editor size actually shown. |

---

## New components

| Module / target / file | Purpose |
|---|---|
| `apps/krate-demo/probes/README.md` | What each probe is, how to run it, "never shipped; Phase 5 rewrites it test-first" |
| `apps/krate-demo/probes/host-spike/CMakeLists.txt`, target `krate_demo_host_spike` | The C++20 spike: hosting classes plus the `editorhost` Windows platform layer (FR-001 to FR-063) |
| `apps/krate-demo/probes/host-spike/src/*` | Loading and refusal, process loop, WAV writer, parameter and MIDI scheduling, logging component handler, thread log, window image capture, stdio and socket JSON-RPC, simulated hang and crash |
| `apps/krate-demo/probes/host-spike/steps/*.json` | Probe-step files: the plugin path, IDs, notes, presets per probe (FR-005) |
| `apps/krate-demo/probes/ipc/ipc-probe.mjs` | IPC latency, stdout, containment (FR-060 to FR-064) |
| `apps/krate-demo/probes/driver/probe-driver.mjs`, `launch-env.mjs` and their `*.test.mjs` | The Node driver: reads a step file, makes the JSON-RPC calls, uploads the schedule, pauses for the lane script, builds the redirected and seeded environment (FR-007, FR-008, FR-012, FR-046, SC-031) |
| `apps/krate-demo/probes/capture/obs-probe.mjs` | OBS over obs-websocket 5 (FR-050, FR-051, FR-054, FR-055) |
| `apps/krate-demo/probes/capture/ffmpeg-probe.mjs` | FFmpeg `gdigrab` capture (FR-052) |
| `apps/krate-demo/probes/analysis/*.mjs` and `*.test.mjs` | WAV, RMS, onset, null depth, rect diff, frame statistics (FR-073, SC-003) |
| `apps/krate-demo/probes/checks/no-input-injection.mjs` and its test | FR-014, SC-002 |
| `apps/krate-demo/probes/checks/check-records.mjs` and its test | FR-072, SC-004 |
| `apps/krate-demo/probes/checks/spike-isolation.mjs` and its test | FR-001, FR-005, FR-030, SC-007 |
| `apps/krate-demo/probes/checks/no-ai-no-network.mjs` and its test | FR-082, SC-007 |
| Root `CMakeLists.txt`: option `VSTWORK_BUILD_KRATE_DEMO_PROBES` (OFF) and one guarded `add_subdirectory` | FR-002 |
| `specs/krate-demo/probes/results.md`, `specs/krate-demo/probes/records/P1-NN/` | FR-070, DS4 |
| `specs/krate-demo/decisions/hosting.md` | FR-071 |
| `specs/krate-demo-phase1/evidence/lanes.md`, `lane-l0-...js` to `lane-l5-...js`, `records/` | FR-074; the lanes above |

---

## Open questions

None. The roadmap defers no decision to this spec. The points it leaves open are taken as DS1 to DS9 above, and each
can be overturned in the clarify scan. The rulings Q1, Q2, Q3, Q5, Q12 and Q15 are answered by measurement (FR-083),
not by a question.

---

## Review notes

Every review issue of the first challenge round was applied. Two were applied in a different form from the one
suggested, and one ID was retired:

- **Q12 duplicate frames (FR-083).** The review asked for a threshold on the share of frames identical to their
  predecessor. An absolute bar is not defensible here: the editor's own redraw rate is not known and may be below
  60 Hz, so identical frames can be correct. The share is recorded for OBS and FFmpeg over the same content and
  compared (Q12 is overturned toward FFmpeg if OBS's exceeds it by more than 5 points). The frame-count check against
  wall clock × 60 is the absolute bar.
- **A/V origin error (FR-054, FR-035).** The review asked for an uncertainty budget that adds the "measured origin
  error". Without a slate, the first encoded frame's wall-clock time cannot be observed, so the error is bounded by the
  measured `StartRecord`-to-`RecordStateChanged` interval under a stated assumption, and the parameter-to-visible delay
  is reported as including it. Phase 9's slate (D6) removes the confound.
- **FR-038 and SC-013** are retired (scope creep: plan §19.2 is Phase 5's, roadmap line 2260). Their IDs are kept with
  a "removed in review" note so references do not shift.

---

## Clarifications

### Session 2026-12-13

The clarify scan raised eight questions (CQ1 to CQ8); the user decided each. Every behavioural clause is carried by the
FR / SC ids in brackets.

- Q: How is the spike driven during a probe, and how does a lane script pause it for the user? (CQ1) → A: Each probe
  operation is a JSON-RPC method (load, set parameter, note, capture, load preset, stop); a Node driver reads the step
  file and makes the calls, and the lane script prompts the user between calls. Plus a schedule upload for the timed
  series (FR-035's 20 changes, FR-036's notes), applied by the spike on the sample clock; live calls only for untimed
  steps. One control path in the spike. [FR-007, FR-005, FR-035, FR-036, SC-007, SC-031, SC-032]
- Q: Which DPI mode and content scale does the window mode use? (CQ2) → A: Per-monitor DPI aware; the spike does not
  forward the monitor scale, so the content scale is pinned to 1.0 for every FR-031 and FR-035 capture. FR-044 still
  sets 1.0 and 2.0 explicitly. [FR-047, FR-034, FR-044, SC-033]
- Q: Which clock do the spike and the Node probes share for FR-035, FR-051 and FR-054? (CQ3) → A:
  QueryPerformanceCounter-based monotonic time on both sides (the spike's `steady_clock` as raw ns, Node's
  `process.hrtime.bigint()`); a startup calibration exchange over IPC measures the offset between the two readings and
  bounds its error by half the round trip; the calibration error enters the FR-054 uncertainty budget. [FR-008, FR-035,
  FR-054, FR-073, SC-003, SC-022]
- Q: Which existing host(s) does `hosting.md` examine for Option B, and how? (CQ4) → A: Both REAPER (ReaScript / OSC /
  web remote, by its documentation) and Carla (OSC remote control, by documentation and source). [FR-084, FR-071,
  FR-072, SC-004, SC-026, SC-028]
- Q: Can an examined Option B host overturn Q1? (CQ5) → A: The addendum row (Presentation API access) still decides Q1,
  and Option B is examined for the record. In addition `hosting.md` makes an explicit, doc-cited check of whether each
  examined host has an in-process extension mechanism that could reach a plugin's `IEditController`; if one has, Q1 is
  left "open for the user" instead of marked held. [FR-083, FR-084, FR-071, FR-072, SC-004, SC-026]
- Q: Does the plugin's update check run during the window lanes? (CQ6) → A: Every window run seeds the update-check
  cooldown (`{"last_check_epoch": now}` in the redirected settings directory) before the spike starts, so there is no
  outbound call and no banner, except one dedicated L1 editor opening that lets the check run and observes FR-045. The
  suppression route is recorded for Phases 9 and 12. [FR-046, FR-045, FR-012, FR-082, SC-031, SC-034]
- Q: What does the spike do with an FR-060 round-trip request, and on which thread? (CQ7) → A: Two methods: an echo
  answered on the IPC thread, and one posted to the UI thread (a `WM_APP` message or the run loop, never an input
  message) and answered from there. Each runs 10,000 round trips in both conditions on both transports (eight series);
  the transport cost and the UI-thread hop are reported separately. [FR-064, FR-060, FR-083, SC-015, SC-029]
- Q: Which build tree does the spike build in? (CQ8) → A: A separate tree, `build/krate-demo-probes`, configured with
  `VSTWORK_BUILD_KRATE_DEMO_PROBES=ON`. The user's main `build/windows-x64-release` tree and cache are never
  reconfigured with the option. Profundum is still loaded from `build/windows-x64-release` by explicit path. [FR-009,
  FR-010, SC-001]

### Session 2026-12-13 (plan review)

The user reviewed plan.md and tasks.md and decided the points they left open. Plan-level choices are recorded here and
in plan §13; the only requirement text that changed is FR-013's.

- Q: Does the workflow's gate build the spike, given that it may not touch `build/windows-x64-release` (CQ8)? → A:
  Yes. The build stage runs with `args.build_tree` = `build/krate-demo-probes` and its configure command, so the
  independent gate builds `krate_demo_host_spike` in the probe tree and checks its warnings; it never configures the
  main tree. [FR-009, SC-001]
- Q: Is `tools/check-portability.js` run on the spike's files (plan PD12, T-PORT)? → A: No. DS3 holds as written. The
  `#if defined(_WIN32)` guards of PD12 stay, so the commit gate's portability check passes; the build stage runs with
  `args.portability: false`. [DS3, SC-001]
- Q: Headless probes run 4 at a time or serially (PD13)? → A: 4 at a time; their timings stay provisional, the final
  numbers come from the user's lanes. [FR-083, SC-031]
- Q: Accept the probe-tree safety choices (install options OFF, the `SpikePlugProvider` subclass, SHA-256 from Windows
  CNG) and the Windows Graphics Capture fallback if `PrintWindow` returns a black frame (R2)? → A: Accepted.
  [FR-009, FR-021, FR-031, SC-011]
- Q: Which presets do the MorphPosition render pair and the second-category preset use (PD14)? → A: Harmonic/Morph
  Span.vstpreset; Sub/Bedrock stays the first preset. [FR-041]
- Q: Is a 1 ms onset grid fine for FR-036's 10 ms bar? → A: Yes, non-overlapping 1 ms windows from the scheduled
  sample. [FR-036]
- Q: Keep the task-list additions (step-file variant filter, `--dry-run` on every lane script, `run-headless --only`,
  `checks/scan.test.mjs`)? → A: All four kept.
- Q: Accept the plan's readings of FR-051 (start delay to the first frame is recorded as not observable on Node's
  clock without a slate, with the file-side first-packet timestamp and the send-to-active bound beside it), FR-052 /
  FR-056 ("editor visible" = zero black and zero uniform frames plus the user's yes on six sampled frames per file),
  FR-013 (never open the preset browser) and PD15 (two-run comparisons anchor at sample 96000; an overrun fails and is
  re-run, never shifted)? → A: All four accepted. [FR-051, FR-052, FR-056, FR-013, FR-037, FR-042]

### Session 2026-12-13 (lanes)

- Q: Lane L3 (gdigrab) recorded only uniform frames of the editor. Add FFmpeg's ddagrab (whole-monitor Desktop
  Duplication capture) as an extra L3 variant? → A: Yes, after L2 and L4. [FR-052, SC-023]
- Q: L2 (OBS window capture) recorded neither the option menu nor the tooltip (FR-055). Add the FR-055 check to the
  ddagrab variant of L3? → A: Yes (2026-12-14). [FR-055, FR-052]
- Q: Q12 cannot be decided by its written rule: OBS window capture passes every numeric bar but misses the menu and
  the tooltip; ddagrab shows both but dropped frames above the 0.1 % bar; the identical-frame shares are over
  different content. How is Q12 recorded? → A: Overturned toward FFmpeg ddagrab, its dropped frames recorded as open
  for Phase 9 (2026-12-14). [FR-083]
