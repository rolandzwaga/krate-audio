# Implementation Plan: Krate Demo Phase 1: Host-Control Spike and Decision Record

**Spec:** `specs/krate-demo-phase1/spec.md` (reviewed, clarified 2026-12-13, CQ1 to CQ8).
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 1 (lines 632-685); Decisions S1, Q1, Q2, Q3, Q5, Q7, Q12, Q15.
**Base:** `feat/krate-demo` at `35e99b8524c92df63a7923cf6806de469c071101`. Every repo citation below was read at this
commit on 2026-12-13.
**Probe results:** `specs/krate-demo/probes/results.md` does not exist yet (`ls specs/krate-demo` fails). This phase
creates it, so no statement below rests on a probe result.
**Status:** PLAN. Nothing implemented.

---

## 0. What this plan adds to the spec

The spec fixes what is measured and the bars. This plan fixes how the spike, the Node probes and the records are
built. The plan decisions below (PD) are new. Each one follows from a repo or doc fact cited here, and each can be
overturned in the user review.

| # | Plan decision | Why (cited) |
|---|---|---|
| PD1 | The spike links the SDK's existing `sdk_hosting` library and compiles `plugprovider.cpp`, `module_win32.cpp`, `memorystream.cpp` and the `editorhost` Win32 platform sources into a separate glue library, exactly as the SDK samples do. | `editorhost/CMakeLists.txt` links `sdk_hosting` and adds `plugprovider.cpp`, `module_win32.cpp`, `platform/win32/{platform,window}.cpp` itself; `sdk_hosting` (`extern/vst3sdk/cmake/modules/SMTG_VST3_SDK.cmake:344-366`) already compiles `module.cpp`, `connectionproxy.cpp`, `eventlist.cpp`, `hostclasses.cpp`, `parameterchanges.cpp`, `pluginterfacesupport.cpp`, `processdata.cpp`. It links `sdk_common` (`:368-371`), which compiles `vstpresetfile.cpp` and `threadchecker_win32.cpp` (`:203-221`). `memorystream.cpp` is in no library; the `validator` sample compiles it into its own target (`validator/CMakeLists.txt:3`). Together these are the FR-001 source list. |
| PD2 | The spike's own sources build at the repo's warning level (`krate_plugin_set_warnings`, `cmake/KratePlugin.cmake:440-460`). The SDK sample sources build in the glue library with the compile definitions the SDK gives its own samples. | The SDK's `/W3`, `_UNICODE` and `_CRT_SECURE_NO_WARNINGS` are directory options of `extern/vst3sdk` only (`SMTG_PlatformToolset.cmake:76-78`; the root never calls the toolset setup). CI already compiles the same files in `editorhost` with zero warnings (`ci.yml` "Compiler warning check" on all targets). The glue target sets `UNICODE`, `_UNICODE` and `_CRT_SECURE_NO_WARNINGS` explicitly, because `window.cpp:121` calls the `CreateWindowEx` macro with a `WCHAR*` class name (`window.cpp:57`). |
| PD3 | The spike subclasses `PlugProvider` as `SpikePlugProvider`. After `initialize()` it replaces the two `ConnectionProxy` objects with `LoggingConnectionProxy` objects, so it can log every `IMessage` (FR-021). | `PlugProvider`'s proxies are protected members (`plugprovider.h:83-84`) and `disconnectComponents` is protected (`:72`). `ConnectionProxy::notify` is a virtual override (`connectionproxy.h:37`) and keeps its thread checker protected (`:45`). The subclass forwards through `ConnectionProxy::notify`, so the UI-thread discard rule (`connectionproxy.cpp:71-77`) is unchanged and only logged. PlugProvider still creates, initialises and terminates the plugin (FR-020). |
| PD4 | The spike never calls `IPlatform::kill`. | The Win32 `Platform::kill` shows a `MessageBox` and then calls `exit` (`win32/platform.cpp:94-99`). An agent-run headless probe would leave a modal dialog on the user's desktop. The spike writes its error to stderr and the log, then calls `std::exit` with a documented code (§3.2.9). |
| PD5 | UI-thread dispatch goes through a **message-only window** (`HWND_MESSAGE`) that the spike creates on the UI thread in both modes. | The `editorhost` loop (`win32/platform.cpp:127-132`) dispatches window messages only, so a thread message posted with `PostThreadMessage` would be dropped. A message-only window "enables you to send and receive messages. It is not visible, has no z-order" (https://learn.microsoft.com/en-us/windows/win32/winmsg/window-features, "Message-Only Windows"). `HWND_MESSAGE` is `((HWND)-3)` (SDK 10.0.26100.0 `um/winuser.h:4097`). The posted message is in the `WM_APP` range (`winuser.h:2548`), never an input message (FR-014, FR-064). |
| PD6 | Captures use `PrintWindow(hwnd, dc, PW_CLIENTONLY \| PW_RENDERFULLCONTENT)` and are written as 32-bit BMP. Node encodes the small record crops as PNG. | VSTGUI's Win32 frame is a child window with `WS_EX_NOREDIRECTIONBITMAP` drawn through DirectComposition (`vstgui4/vstgui/lib/platform/win32/win32frame.cpp:127-157`). A GDI `BitBlt` of its DC is therefore not expected to show the content. `PW_RENDERFULLCONTENT` (0x2) is declared in `um/winuser.h:4611-4613` for `_WIN32_WINNT >= 0x0603`, but the `PrintWindow` documentation lists only `PW_CLIENTONLY` (https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-printwindow). That makes it a risk (R2). The documented fallback is Windows Graphics Capture, `IGraphicsCaptureItemInterop::CreateForWindow` (Windows 10 1903+, https://learn.microsoft.com/en-us/windows/win32/api/windows.graphics.capture.interop/nf-windows-graphics-capture-interop-igraphicscaptureiteminterop-createforwindow). The spike refuses a uniform image as a capture (error -32016), so a black capture can never pass a check. PNG needs only `zlib.deflateSync` and `zlib.crc32` (Node v24 built-ins; `crc32` added in v22.2.0, https://nodejs.org/docs/latest-v24.x/api/zlib.html). |
| PD7 | The audio thread never does file I/O and never makes a syscall that posts a message. A fourth thread, **writer**, drains a lock-free ring into the WAV and the log, and forwards a controller-bound schedule entry to the UI thread. | FR-022's lateness must measure `process()` and pacing, not disk writes. The record splits a scheduled parameter change into three times: applied on the audio thread, posted by the writer, `setParamNormalized` run on the UI thread. That split is P1-05's host-hop term (§3.2.5). FR-021 names three threads; the writer is a fourth, named and logged the same way. |
| PD8 | Pacing uses a high-resolution waitable timer (`CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`) against `steady_clock`. | The block period at 48 kHz / 256 samples is 5.333 ms. The flag "Creates a high resolution timer. Use this value for time-critical situations when short expiration delays on the order of a few milliseconds are unacceptable. ... supported in Windows 10, version 1803, and later" (https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-createwaitabletimerexw). |
| PD9 | The JSON-RPC parser in the spike is nlohmann/json v3.12.0, which the root build already fetches. | Root `CMakeLists.txt:541-549` (`GIT_TAG v3.12.0`, MIT) and `:553` (SYSTEM includes). It is not a plugin, KrateDSP or `plugins/shared` target, so FR-001 and SC-007 allow it. Writing a JSON parser for a probe would be over-building. |
| PD10 | The launcher creates a **probe root** `<tmp>\krate-demo-appdata-XXXXXX\` holding two entries: the marker file `.krate-demo-probe-appdata` and the empty directory `appdata\`, which becomes `APPDATA`. The spike runs only when the parent of `APPDATA` holds the marker and its name starts with `krate-demo-appdata-`. At exit it deletes the whole probe root, and only if the marker is there. | FR-012 wants every spike run redirected, and the spike deletes the directory itself. A spike started by hand with the real `APPDATA` (whose parent `AppData` holds no marker) must therefore refuse to run (exit 6), and must never delete the real one. The marker sits beside `APPDATA`, not in it, so `APPDATA` starts fresh and empty, as SC-031 states. |
| PD11 | The probe tree is configured with `-DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF`, in addition to FR-009's preset options. | The spike builds no plugin (FR-001). With both off, an accidental all-targets build of `build/krate-demo-probes` can still not write a system folder (`cmake/KratePlugin.cmake:370-388`, `:402-411`). The same pair is the repo's worktree-lane convention (`KratePlugin.cmake:395-399`). |
| PD12 | Every spike `.cpp` wraps its whole body in `#if defined(_WIN32)` ... `#endif`, with its includes inside. | `tools/hooks/guard-portability.js` runs `tools/check-portability.js --staged` on `git commit`. `isCheckable` (`check-portability.js:282-287`) takes every staged `.cpp` outside `extern/` and `build*`, `apps/` included, and syntax-checks it with WSL g++. A spike TU that includes `windows.h` at file scope would block the user's commit. With the guard, each TU is empty under GCC. The spec's note that `check-portability.js` scans "`dsp/include` and `plugins/*/src` only" (spec, Existing repo pieces, `tools/check-portability.js:20-30`) holds for its include roots, not for the files it checks. DS3 still holds: Phase 1 makes no portability claim. The agent does not run that check (T-PORT dropped by the user, §13): the guards alone keep the commit gate green. |
| PD13 | Headless probes run concurrently, at most 4 at a time (`run-headless.mjs --jobs 4`). | Each headless run is paced in real time, so its wall clock is bounded by audio time and not by CPU. Its functional results (onset samples, applied samples, null depths) come from the sample clock and do not depend on load. Lateness and IPC times from agent runs are "provisional, not cited" anyway (FR-022, FR-060). Root `CLAUDE.md` "Optimise Every Build and Test Run" rules out a serial queue of independent real-time runs. 4 matches "one heavy job at a time, capped" (`--share 4`). |
| PD14 | The `MorphPosition` render pair (FR-031 check 2) loads `plugins/profundum/resources/presets/Harmonic/Morph Span.vstpreset`. It is also FR-041's "preset from a second category". | Its component state holds Morph Position 0 (state bytes 68-71) and endpoints A and B that differ in 18 leaves (decoded from the preset's `Comp` chunk with the `morph_state.h` field table, `dsp/include/krate/dsp/systems/morph_state.h:145-333`; endpoint A at state bytes 88-296, B at 297-505, `plugins/profundum/CLAUDE.md` state table). The quoted differences, A then B: `recipe.depth` 0.85 / 0.5; `recipe.edge` 0.1 / 1.0; `excitation.mix` 0 / 1; `foldAmount` 15 / 80; `characterAlgorithm` 0 / 1; `ampEnv.decayMs` 150 / 1990; `field.mode` 1 / 2; `anchor.level` 0.9 / 0.5. `Sub/Bedrock.vstpreset` stays the first preset (13 differing leaves, Morph Position 0). |
| PD15 | Every comparison between two runs (render pairs, FR-037's repeatability, FR-042's reset against a fresh instance) is made on **schedule-relative samples**, and the two runs of a comparison anchor their schedules at the **same absolute sample**. | `upload_schedule` would otherwise resolve `baseSample` from wherever the free-running loop is when the request arrives (§3.2.5), which depends on wall-clock timing, so two runs of a pair would start their schedules at different absolute samples. The anchor removes that difference, including the `projectTimeSamples` the plugin sees at each schedule-relative sample (FR-023). The relative rule keeps the comparison correct if an anchor is ever not used. |
| PD16 | The redirected `APPDATA` is listed (relative path, size, SHA-256) at two points: by the driver in a `snapshot` step right before `stop`, and by the spike itself in `stop`, after the `PlugProvider` is released and before it deletes the probe root. | PD10 deletes the directory at exit, so without this nothing is left to hash. FR-046 / SC-034 need the seed's hash after the run, and FR-044 / SC-021 need to know whether `ui_state.json` appeared. The spike's listing is generic (every file, no plugin name), so the spike gains no plugin knowledge (FR-005). |

Nothing in this plan changes an FR or an SC. PD12 corrects a reading in the spec's evidence table, and §6 corrects the
reason given in FR-013's parenthesis (which code creates the user preset directory). Neither correction changes what the
spec requires.

---

## 1. Inputs verified this session

### 1.1 Repo facts (file:line, read 2026-12-13 at `35e99b85`)

These are the facts the spec does not already cite. The spec's "Existing repo pieces" table was re-read, and every
line it gives still matches.

| Fact | Where |
|---|---|
| `sdk_hosting` is a static library of the hosting sources, created unconditionally by the SDK. Its includes are marked SYSTEM by the root. | `SMTG_VST3_SDK.cmake:342-366`; `extern/vst3sdk/CMakeLists.txt:69`; root `CMakeLists.txt:338` |
| `sdk_common` compiles `vstpresetfile.cpp` and `threadchecker_win32.cpp` | `SMTG_VST3_SDK.cmake:203-221` |
| `memorystream.cpp` is compiled by the `validator` sample, not by a library | `public.sdk/samples/vst-hosting/validator/CMakeLists.txt:3` |
| The `editorhost` target: Windows sources, `/SUBSYSTEM:windows`, links `sdk_hosting` | `editorhost/CMakeLists.txt` (`SMTG_WIN` branch; `target_link_libraries ... sdk_hosting`) |
| `PlugProvider` protected members `component`, `controller`, `componentCP`, `controllerCP`; `connectComponents` / `disconnectComponents` protected | `plugprovider.h:65-87` |
| `PlugProvider::initialize` uses `PluginContextFactory::instance().getPluginContext()` | `plugprovider.cpp:61-68`; `PluginContextFactory` at `plugprovider.h:90` |
| ConnectionProxy objects are created on the thread that calls `initialize`, and their thread checker binds there | `plugprovider.cpp:236-237`; `connectionproxy.h:45` |
| `ParameterValueQueue` reserves 5 points per queue; `addPoint` past 5 grows a `std::vector` | `parameterchanges.cpp:26`, `:32` |
| `EventList` default capacity 50 | `eventlist.h:31` |
| `getTailSamples` is `[UI-thread & Setup Done]`; `setupProcessing` `[UI-thread & (Initialized \| Connected)]`; `setProcessing` UI or processing thread | `ivstaudioprocessor.h:355-360`, `:328-331`, `:333-343` |
| `getState` / `setState` are UI-thread, any state from Initialized | `ivstcomponent.h:199-204` |
| `ProcessContext` flags `kPlaying` (1<<1), `kProjectTimeMusicValid` (1<<9), `kTempoValid` (1<<10), `kTimeSigValid` (1<<13) | `ivstprocesscontext.h:102`, `:109`, `:113`, `:114` |
| `IPlugViewContentScaleSupport::setContentScaleFactor` | `iplugviewcontentscalesupport.h:57`, `:68` |
| IIDs of `IPlugView`, `IPlugFrame`, `IPlugViewContentScaleSupport` are defined in `sdk_common` | `public.sdk/source/common/commoniids.cpp:24-28` |
| Win32 window: class name `L"VSTSDK WindowClass"`; title from `createWindow`; `show()` calls `onContentScaleFactorChanged` with the monitor scale; `WM_DPICHANGED` does too | `win32/window.cpp:57`, `:121`, `:254-261`, `:208-219` |
| `Platform::kill` shows a MessageBox | `win32/platform.cpp:94-99` |
| `wWinMain` calls `CoInitialize`, then `Platform::run`, which calls `application->init(args)` and then the `GetMessage` loop | `win32/platform.cpp:148-160`, `:108-133` |
| VSTGUI Win32 frame: child window with `WS_EX_NOREDIRECTIONBITMAP` when DirectComposition is available | `vstgui4/vstgui/lib/platform/win32/win32frame.cpp:127-157` |
| Root: `vst3sdk_SOURCE_DIR` (use instead of `SDK_ROOT`, which the root sets only for AUv3); `krate_plugin_set_warnings` visible after `include(KratePlugin)` | `CMakeLists.txt:259`, `:287-290`, `:646` |
| Root insertion point: after the `VSTWORK_BUILD_KRATE_RENDER` block, before "MSVC + Ninja" | `CMakeLists.txt:1236-1242` |
| The root copies `compile_commands.json` to the source root if the build tree has one. A Visual Studio tree writes none. | `CMakeLists.txt:1278-1287` |
| `windows-x64-release` preset: `Visual Studio 17 2022`, `x64`, `CMAKE_BUILD_TYPE=Release`; base adds `CMAKE_EXPORT_COMPILE_COMMANDS=ON`, `SMTG_CXX_STANDARD=20`, `VSTWORK_BUILD_TESTS=ON` | `CMakePresets.json:9-17`, `:34-48` |
| `check-portability.js` checks every staged `.cpp` outside `extern/` and `build*` | `tools/check-portability.js:218-230`, `:282-287` |
| `affected-tests.js`: root CMake lines count only if they match `BUILD_CONFIG` (option / if / `add_subdirectory` do not); an `apps/` CMake file seeds files under its directory, which are outside `SCAN_ROOTS` | `tools/affected-tests.js:46-51`, `:241-264` |
| Profundum class IDs: processor `94C64960F7E844BEB439A0F395AF84C9`, controller `449C9192E39F4DA0AD6E7BCA260F4CA0` | `plugins/profundum/src/plugin_ids.h:107-108` |
| Profundum Voice Mode: list of 2, Mono / Poly, default Mono | `plugins/profundum/src/parameters/global_params.h:10` |
| Morph Ramp Time default 40 ms | `plugins/profundum/src/parameters/morph_params.h:175` |
| `getTailSamples` = amp release (max of both endpoints, macro-scaled) + 1250 ms + limiter look-ahead | `plugins/profundum/src/processor/processor.cpp:632-650` |
| Control rect parents (all `origin`s in design pixels): header `(0,0)` `editor.uidesc:135`; `page-main` `(0,56)` `:148`; `mass-group` `(8,8)` `:149`; `morph-anchor` `(8,332)` `:174`; `morph-band` `(308,0)` `:184` | `plugins/profundum/resources/editor.uidesc` |
| User-preset directory is `%USERPROFILE%\Documents\Krate Audio\<plugin>` (not redirected) | `plugins/shared/src/platform/preset_paths.cpp:8-14` |
| Every `PresetManager::getUserPresetDirectory()` call creates that directory if it is absent (`Platform::ensureDirectoryExists` → `fs::create_directories`). Callers: `scanPresets` (`:127`), save (`:324`), import (`:577`). The editor's preset browser scans when it opens (`PresetBrowserView::open` `:93-114` → `refreshPresetList` `:585-588`); Profundum adds the browser overlay closed in `didOpen` and opens it only from its header button | `preset_manager.cpp:597-605`; `preset_paths.cpp:82-95`; `preset_browser_view.cpp:93-114`, `:585-588`; `plugins/profundum/src/controller/controller.cpp:900-909` |
| Nothing in the vendored SDK (`public.sdk`, `base`) or VSTGUI's `lib` calls `WSAStartup` (grep, 2026-12-13), so the spike must initialise Winsock itself | `extern/vst3sdk/{public.sdk,base,vstgui4/vstgui/lib}` |
| `editorhost` lists `platform/win32/platform.cpp` (which defines `wWinMain`, `:148`) and `window.cpp` as direct sources of its executable, not of a library | `editorhost/CMakeLists.txt` (`SMTG_WIN` branch, `add_executable(${target} ${editorhost_sources})`) |
| Update state file read: `last_check_epoch` integer | `plugins/shared/src/update/update_checker.cpp:253-267`; cooldown 24 h `update_checker.h:100` |
| Repo crash-dump folder `f:/tmp/crashdumps` | `tools/test-crash-dumps.js:23` |
| Root `.gitignore` ignores `/build` | `.gitignore:44` |

Control rects in client-area pixels at zoom step 0 (100 %) and content scale 1.0 (FR-034, FR-047). These are probe
evidence only, held as data in `steps/rects-profundum.json`:

| Control | Chain (origins) | Rect x, y, w, h |
|---|---|---|
| VoiceMode `CSegmentButton` (`:138`) | header (0,0) + (170,24) | 170, 24, 120, 24 |
| MacroWeight `ArcKnob` (`:166`) | page-main (0,56) + mass-group (8,8) + (640,46) | 648, 110, 40, 40 |
| MorphPosition `MorphIndicatorSlider` (`:191`) | page-main (0,56) + morph-anchor (8,332) + morph-band (308,0) + (28,70) | 344, 458, 476, 24 |
| MorphPosition `CParamDisplay` (`:193`) | same chain + (532,72) | 848, 460, 96, 20 |
| MorphEditTarget `CSegmentButton` (`:199`) | same chain + (8,172) | 324, 560, 120, 24 |

The editor fills the client area from its origin: `createViewAndShow` sizes the window from `IPlugView::getSize`
(`editorhost.cpp:211-224`), and the spike copies that. P1-04 records the arithmetic with each factor and checks the
client size (960 x 600) before it uses a rect.

### 1.2 External facts (verified 2026-12-13)

| Fact | Source |
|---|---|
| MSVC STL `steady_clock` "wraps QueryPerformanceCounter": `now()` reads `_Query_perf_frequency()` and `_Query_perf_counter()` and returns nanoseconds | MSVC 14.44.35207 (the dev box's toolset), `VC/Tools/MSVC/14.44.35207/include/__msvc_chrono.hpp:649-658` |
| libuv `uv_hrtime` → `uv__hrtime(UV__NANOSEC)` → `QueryPerformanceCounter`, scaled by the cached `QueryPerformanceFrequency` | libuv v1.52.1 (`process.versions.uv` of Node v24.23.0), https://raw.githubusercontent.com/libuv/libuv/v1.52.1/src/win/util.c (`uv__util_init`, `uv_hrtime`, `uv__hrtime`) |
| `process.hrtime.bigint()` returns the current high-resolution real time in nanoseconds as a `bigint`, relative to an arbitrary time in the past. Pipe and socket writes are synchronous on Windows. | https://nodejs.org/docs/latest-v24.x/api/process.html (`process.hrtime.bigint()`, "A note on process I/O") |
| `node --test` takes quoted glob arguments; `mock.timers` and `t.mock` exist | https://nodejs.org/docs/latest-v24.x/api/test.html |
| `GetFinalPathNameByHandleW(h, buf, n, FILE_NAME_NORMALIZED \| VOLUME_NAME_DOS)` returns the fully resolved path (a symbolic link resolves to its target) with the `\\?\` prefix | https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfinalpathnamebyhandlew |
| `SetErrorMode(SEM_FAILCRITICALERRORS \| SEM_NOGPFAULTERRORBOX)`: no critical-error box; "The system does not invoke Windows Error Reporting" | https://learn.microsoft.com/en-us/windows/win32/api/errhandlingapi/nf-errhandlingapi-seterrormode |
| WER LocalDumps: `HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps`, `DumpFolder` default `%LOCALAPPDATA%\CrashDumps`; dumps are collected "after a user-mode application crashes" | https://learn.microsoft.com/en-us/windows/win32/wer/collecting-user-mode-dumps |
| `tasklist /m <module> /fo csv /nh` lists tasks with a matching DLL module loaded | https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/tasklist |
| `WAVE_FORMAT_IEEE_FLOAT` = 0x0003 | SDK 10.0.26100.0 `shared/mmreg.h:2110` |
| obs-websocket 5: OpCodes Hello 0, Identify 1, Identified 2, Event 5, Request 6, RequestResponse 7. Auth: base64(sha256(password + salt)), then base64(sha256(secret + challenge)). Outputs event subscription `1 << 6`. Status NotReady 207, ResourceNotFound 600. | https://raw.githubusercontent.com/obsproject/obs-websocket/master/docs/generated/protocol.md (read 2026-12-13) |
| `CreateInput` request `sceneName`, `inputName`, `inputKind`, `inputSettings`, `sceneItemEnabled`; response `inputUuid`, `sceneItemId`. `GetSceneItemTransform` request `sceneName`, `sceneItemId`; response `sceneItemTransform`. `GetSceneItemId` request `sceneName`, `sourceName`. `RemoveProfile` `profileName` ("If the current profile is chosen, it will change to a different profile first"). `GetVideoSettings` `fpsNumerator`, `fpsDenominator`, `baseWidth`, `baseHeight`, `outputWidth`, `outputHeight`. `GetRecordDirectory` `recordDirectory`. `CreateSceneCollection` switches to the new collection and blocks until the change is done. `StopRecord` `outputPath`. `RemoveInput`, `RemoveScene` exist. | same document |
| `sceneItemTransform` keys: `sourceWidth`, `sourceHeight`, `positionX`, `positionY`, `rotation`, `scaleX`, `scaleY`, `width`, `height`, `alignment`, `boundsType`, `boundsAlignment`, `boundsWidth`, `boundsHeight`, `cropLeft`, `cropRight`, `cropTop`, `cropBottom`, `cropToBounds`. `GetStats` keys include `activeFps`, `averageFrameRenderTime`, `renderSkippedFrames`, `renderTotalFrames`, `outputSkippedFrames`, `outputTotalFrames`. | obs-websocket source, https://raw.githubusercontent.com/obsproject/obs-websocket/master/src/utils/Obs_ObjectHelper.cpp (read 2026-12-13) |
| OBS `window_capture` settings: `window` (string), `method` (0 auto, 1 BitBlt, 2 WGC), `cursor`, `client_area`, `compatibility` | https://raw.githubusercontent.com/obsproject/obs-studio/master/plugins/win-capture/window-capture.c |
| The `window` string is `title:class:exe`, with `#` encoded as `#22` and then `:` as `#3A` in each field | https://raw.githubusercontent.com/obsproject/obs-studio/master/libobs/util/windows/window-helpers.c (`add_window`, `encode_dstr`, `ms_build_window_strings`) |
| FFmpeg `-progress url` writes `key=value` lines every `-stats_period` (default 0.5 s), ending each report with `progress=continue` or `progress=end`. The keys include `frame=`, `fps=`, `dup_frames=`, `drop_frames=`, `out_time_us=`, `speed=`. `q` on stdin ends the run when stdin interaction is on. `-fps_mode passthrough` keeps the demuxer's timestamps. | https://ffmpeg.org/ffmpeg.html (`-progress`, `-stats_period`, `-fps_mode`); FFmpeg `n9.1` source `fftools/ffmpeg.c` (`print_report`, `check_keyboard_interaction`), https://raw.githubusercontent.com/FFmpeg/FFmpeg/n9.1/fftools/ffmpeg.c |

The spec's external-facts table (OBS 33.0.3, obs-websocket 5 requests, launch parameters, `gdigrab`, `ddagrab`,
`child_process.spawn`) was not re-fetched. It was verified on the spec's date, which is today. The capture lanes
record the installed versions, and FR-050 lets the installed version's reading win.

---

## 2. File layout

```
CMakeLists.txt                                         + option VSTWORK_BUILD_KRATE_DEMO_PROBES (OFF) + one guarded add_subdirectory (FR-002)
apps/krate-demo/probes/
  README.md                                            what each probe is, how to run it; "never shipped, Phase 5 rewrites it test-first"
  host-spike/
    CMakeLists.txt                                     targets krate_demo_spike_sdk_glue (OBJECT) + krate_demo_host_spike (exe)
    src/
      spike_app.h/.cpp                                 SpikeApp : IApplication; wiring, CLI, startup checks, exit codes
      spike_options.h/.cpp                             SpikeOptions, parseOptions
      module_path_guard.h/.cpp                         checkModulePath (FR-011)
      thread_log.h/.cpp                                ThreadLog, AudioRecord ring, thread naming (FR-021)
      spike_plug_provider.h/.cpp                       SpikePlugProvider, LoggingConnectionProxy (PD3)
      logging_component_handler.h/.cpp                 LoggingComponentHandler : IComponentHandler (FR-021, FR-031 check 5)
      plugin_session.h/.cpp                            PluginSession: load / setup / readback / state / preset / recreate (FR-020, FR-030 to FR-043)
      process_loop.h/.cpp                              ProcessLoop: audio thread, pacing, ProcessContext, queues, schedule (FR-022, FR-023, FR-030, FR-036)
      spsc_queue.h                                     SpscQueue<T, N> (fixed capacity, lock-free)
      wav_writer.h/.cpp                                WavWriter on the writer thread (FR-024)
      ui_dispatcher.h/.cpp                             UiDispatcher: message-only window + closure queue (PD5)
      spike_window_controller.h/.cpp                   SpikeWindowController : IWindowController, IPlugFrame (FR-034, FR-044, FR-047)
      client_capture.h/.cpp                            captureClientArea: PrintWindow -> BMP (PD6)
      rpc_server.h/.cpp                                RpcServer: framing, dispatch table, errors (FR-007, FR-062)
      rpc_channels.h/.cpp                              StdioChannel, SocketChannel, StdoutGuard (FR-060, FR-061)
      rpc_methods.cpp                                  one handler per method of §3.3
    steps/
      p1-01-load.json  p1-03-param-path.json  p1-04-render-pair-{macro,voice,morph}.json  p1-07-midi.json
      p1-10-presets.json  p1-11-reset.json  p1-12-q15.json  p1-32-schedule.json  p1-02-pacing.json  p1-06-ramp.json
      l1-window-roundtrip.json  l1-dedicated-opening.json  l1-window-stdio.json  l2-l3-change-series.json
      rects-profundum.json
  driver/
    probe-driver.mjs  probe-driver.test.mjs            RpcClient, validateSteps, compileSchedule, runSteps, CLI
    launch-env.mjs    launch-env.test.mjs              redirected APPDATA, seeding, protected-root listings, Krate module processes
    run-headless.mjs                                   runs every agent-run headless probe (PD13)
  ipc/
    ipc-probe.mjs                                      FR-060 to FR-064 (modes: functional, timing, window-stdio, containment)
  capture/
    obs-probe.mjs    obs-client.mjs   obs-client.test.mjs   FR-050, FR-051, FR-054, FR-055, DS8
    ffmpeg-probe.mjs ffmpeg-progress.mjs ffmpeg-progress.test.mjs   FR-052
  analysis/
    wav.mjs level.mjs render-pair.mjs image.mjs image-pair.mjs frames.mjs clock.mjs png.mjs rect.mjs video.mjs
    *.test.mjs                                         one per module (SC-003)
  checks/
    no-input-injection.mjs  no-input-injection.test.mjs
    spike-isolation.mjs     spike-isolation.test.mjs
    no-ai-no-network.mjs    no-ai-no-network.test.mjs
    check-records.mjs       check-records.test.mjs
    lib/scan.mjs                                       shared file walker + comment stripper
specs/krate-demo/probes/results.md                     FR-070
specs/krate-demo/probes/records/P1-NN/                 text records (DS4)
specs/krate-demo/decisions/hosting.md                  FR-071
specs/krate-demo-phase1/evidence/
  lanes.md  lane-l0-profundum-bundle.js ... lane-l5-timing.js  lane-common.js  records/
```

All `.mjs` files are ES modules on Node built-ins only. FR-081 holds: no `package.json` under `apps/krate-demo/`.

---

## 3. Module design

### 3.1 CMake

**Root `CMakeLists.txt`** (FR-002). Inserted after line 1238 (`endif()` of the krate-render block), before the
"MSVC + Ninja" banner (`:1240`). Nothing else changes.

```cmake
# ==============================================================================
# apps/krate-demo/probes/host-spike -- Krate Demo Phase 1 spike (never shipped)
# ==============================================================================
# Windows-only probe host (specs/krate-demo-phase1). OFF by default: no default build, CI leg or plugin lint builds it.
# Configure it only in its own tree, build/krate-demo-probes (spec FR-009).
option(VSTWORK_BUILD_KRATE_DEMO_PROBES "Build the Krate Demo Phase 1 host spike (Windows only)" OFF)

if(VSTWORK_BUILD_KRATE_DEMO_PROBES AND WIN32)
    add_subdirectory(apps/krate-demo/probes/host-spike)
endif()
```

**`apps/krate-demo/probes/host-spike/CMakeLists.txt`** (FR-001, FR-003, PD1, PD2):

```cmake
set(_sdk "${vst3sdk_SOURCE_DIR}")
set(_eh  "${_sdk}/public.sdk/samples/vst-hosting/editorhost/source")

# SDK sample sources, compiled the way editorhost and validator compile them (warning level of the SDK samples, PD2).
# OBJECT, not STATIC: platform.cpp defines wWinMain, and its object must be linked into the exe as editorhost links it.
add_library(krate_demo_spike_sdk_glue OBJECT
    ${_sdk}/public.sdk/source/vst/hosting/plugprovider.cpp
    ${_sdk}/public.sdk/source/vst/hosting/module_win32.cpp
    ${_sdk}/public.sdk/source/common/memorystream.cpp
    ${_eh}/platform/win32/platform.cpp
    ${_eh}/platform/win32/window.cpp)
target_compile_definitions(krate_demo_spike_sdk_glue PUBLIC UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(krate_demo_spike_sdk_glue PUBLIC sdk_hosting)   # -> sdk_common -> base, pluginterfaces
target_compile_features(krate_demo_spike_sdk_glue PUBLIC cxx_std_20)

add_executable(krate_demo_host_spike
    src/spike_app.cpp src/spike_options.cpp src/module_path_guard.cpp src/thread_log.cpp
    src/spike_plug_provider.cpp src/logging_component_handler.cpp src/plugin_session.cpp
    src/process_loop.cpp src/wav_writer.cpp src/ui_dispatcher.cpp src/spike_window_controller.cpp
    src/client_capture.cpp src/rpc_server.cpp src/rpc_channels.cpp src/rpc_methods.cpp)
target_link_libraries(krate_demo_host_spike PRIVATE
    krate_demo_spike_sdk_glue nlohmann_json::nlohmann_json ws2_32 shcore)
target_compile_features(krate_demo_host_spike PRIVATE cxx_std_20)
krate_plugin_set_warnings(krate_demo_host_spike)
set_target_properties(krate_demo_host_spike PROPERTIES LINK_FLAGS "/SUBSYSTEM:windows")   # as editorhost/CMakeLists.txt
```

**Why an OBJECT library (entry point).** `win32/platform.cpp:148` defines `wWinMain`. `editorhost` compiles it as a
direct source of its executable (§1.1), so the linker sees `wWinMain` among the objects it is given and, under
`/SUBSYSTEM:windows`, picks `wWinMainCRTStartup` (https://learn.microsoft.com/en-us/cpp/build/reference/entry-entry-point-symbol).
In a STATIC archive the definition is only an archive member, the entry-point choice can fall to the default
`WinMainCRTStartup`, and the link fails with LNK2019 on `WinMain`. An OBJECT library's objects are linked directly into
the target that links it ("Linking Object Libraries", https://cmake.org/cmake/help/latest/command/target_link_libraries.html#linking-object-libraries,
CMake 3.12 and later; the root requires 3.20, `CMakeLists.txt:1`). The glue keeps its own compile options, so PD2
holds. If the first link still reports an entry-point error, the fallback is `/ENTRY:wWinMainCRTStartup` on the
executable with a one-line comment naming this reason; the native-lane log records which form linked.

There is no `add_dependencies`, no plugin or `KrateDSP` / `KratePluginsShared` target, no `POST_BUILD` and no
`install()` (FR-001). `shcore` is linked only if the platform sources need it at link time. The editorhost sample loads
Shcore functions dynamically through `ShcoreLibrary` (`win32/window.h:143`), so the first build decides, and the line
is removed if the linker does not need it. Any warning in the glue TUs is silenced on `krate_demo_spike_sdk_glue` only,
with a one-line reason (FR-003).

**Probe tree commands** (FR-009, PD11). The bash form the agent runs:

```bash
CMAKE="/c/Program Files/CMake/bin/cmake.exe"
"$CMAKE" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON \
  -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF \
  > F:/tmp/krate-demo-probes/configure-spike.log 2>&1
"$CMAKE" --build build/krate-demo-probes --config Release --target krate_demo_host_spike -- -m:2 /nr:false \
  > F:/tmp/krate-demo-probes/build-spike.log 2>&1
node tools/check-build-warnings.js F:/tmp/krate-demo-probes/build-spike.log
# SC-001 evidence build: after the last source change, a clean rebuild of the target, so the log compiles every spike TU.
"$CMAKE" --build build/krate-demo-probes --config Release --target krate_demo_host_spike --clean-first -- -m:2 /nr:false \
  > F:/tmp/krate-demo-probes/build-spike-clean.log 2>&1
node tools/check-build-warnings.js F:/tmp/krate-demo-probes/build-spike-clean.log
```

`/nr:false` stops MSBuild node reuse, so no MSBuild process outlives the build and holds files. The executable is
expected at `build/krate-demo-probes/bin/Release/krate_demo_host_spike.exe`. The probes take the actual path from
`KRATE_DEMO_SPIKE_EXE`, or by default from the path the build log names. Fix-and-rebuild iterations use the first build
command; their logs are incremental and would not show warnings of TUs they did not recompile. SC-001's evidence is
only `build-spike-clean.log`, from the `--clean-first` build run once after the last source change ("Build target
`clean` first, then build", https://cmake.org/cmake/help/latest/manual/cmake.1.html#cmdoption-cmake-build-clean-first).
The clean is of the probe tree only, and the build then recompiles every TU the spike target needs, glue and SDK
libraries included. `check-build-warnings.js` and the SC-001 greps (§7) read that log. A Visual Studio tree writes no `compile_commands.json`, so the root's copy
step (`CMakeLists.txt:1280`) does not overwrite the repository's.

### 3.2 The spike (C++20, namespace `KrateDemo::Probe`)

#### 3.2.1 Threads

| Thread | Created by | Runs | May block on |
|---|---|---|---|
| **ui** | the process (`wWinMain`, `win32/platform.cpp:148`) | `SpikeApp::init`, the `GetMessage` loop (`:127-132`), every `IEditController`, `IComponent` (except `process`), `IPlugView`, `PresetFile` and window call, the `UiDispatcher` closures | Nothing from the audio thread. It waits on the audio thread only in `thread_check`, by design, and records that wait. |
| **audio** | `ProcessLoop::start` (UI thread) | `IAudioProcessor::process` once per block, pacing wait, queue drains, schedule application | The waitable timer only. In `thread_check` it waits at a block boundary on a hold event (logged). |
| **ipc** | `SpikeApp::init` | reads requests (stdin or socket), runs `echo` and `clock_sync`, posts everything else to the UI thread | Reading its channel. It writes responses under a write mutex. |
| **writer** | `ProcessLoop::start` | drains the audio ring into the WAV and the log, forwards controller-bound schedule entries to the UI thread (PD7) | The 1 ms high-resolution timer, and file writes. |

Each thread calls `ThreadLog::nameThisThread` first. Every log line carries `thread` (name) and `tid`
(`GetCurrentThreadId`).

#### 3.2.2 `SpikeOptions` and the command line

```cpp
namespace KrateDemo::Probe {
enum class Mode : uint8_t { Headless, Window };
enum class Transport : uint8_t { Stdio, Socket };
struct SpikeOptions {
    std::wstring modulePath;               // --module (required; FR-005, FR-010)
    std::optional<std::string> classUid;   // --uid (32 hex digits; editorhost.cpp:243-248 form)
    Mode mode = Mode::Headless;            // --mode headless|window
    Transport transport = Transport::Stdio;// --transport stdio|socket
    std::filesystem::path logPath;         // --log <file.jsonl> (required)
    bool stdoutGuard = true;               // --stdout-guard on|off (FR-061)
    int probeVersion = 1;                  // --probe-version (FR-062 test switch; 2 makes replies carry "probe": 2)
    std::wstring windowTitle;              // --title (window mode; default L"KrateDemoProbe-<pid>")
};
[[nodiscard]] std::optional<SpikeOptions> parseOptions(const std::vector<std::string>& args, std::string& error);
}
```

Parameter IDs, notes and preset paths are never options. They arrive only as JSON-RPC parameters (FR-005, FR-007).

#### 3.2.3 Startup (UI thread, `SpikeApp::init`)

1. Parse options. On an error: stderr message, exit 2.
2. **APPDATA marker (PD10).** `%APPDATA%\..\.krate-demo-probe-appdata` must exist, and the parent's name must start
   with `krate-demo-appdata-`. Otherwise: stderr `refused: APPDATA is not a probe directory`, exit 6.
3. **Path guard (FR-011).** `checkModulePath(modulePath)` (§3.2.4). On refusal: stderr `refused: <resolved> is under
   <root> (system VST3 folder)`, one log line `{"event":"refused",...}`, exit 3. This runs before any
   `Module::create`, so the log has no `Module::create` line (SC-005).
4. `SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX)` for the whole run, so a fault in the plugin never
   raises a WER dialog over the user's desktop (FR-063 docs fact, §1.2).
5. `StdoutGuard` (§3.2.8), then `UiDispatcher` (message-only window), then `RpcServer` with its channel and the ipc
   thread.
6. Send the `ready` notification (§3.3). The plugin is not loaded yet. `load` loads it.

`PluginContextFactory::instance().setPluginContext(&hostApp)` is set before `load`, as `editorhost.cpp:272` does.
`hostApp` is a `Steinberg::Vst::HostApplication` (`hostclasses.h:32`).

#### 3.2.4 `module_path_guard` (FR-011, SC-005)

```cpp
struct PathVerdict { bool refused = false; std::wstring resolved; std::wstring matchedRoot; };
[[nodiscard]] PathVerdict checkModulePath(const std::wstring& path);
[[nodiscard]] std::optional<std::wstring> resolveFinalPath(const std::wstring& path); // nullopt: does not exist
```

`resolveFinalPath`:
1. `GetFullPathNameW` makes the path absolute and collapses `.` and `..`, and `/` becomes `\`.
2. If the path exists: `CreateFileW(path, 0, FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE, nullptr,
   OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr)` (the flag is required to open a directory, and a `.vst3`
   bundle is a directory), then `GetFinalPathNameByHandleW(..., FILE_NAME_NORMALIZED | VOLUME_NAME_DOS)`. This
   follows junctions and symbolic links (§1.2). Strip the `\\?\` prefix.
3. If the path does not exist: the step-1 result.

The three roots are `%LOCALAPPDATA%\Programs\Common\VST3`, `%CommonProgramFiles%\VST3` and
`%CommonProgramFiles(x86)%\VST3`, read from the environment at start and resolved the same way. A root whose variable
is unset is skipped and logged. Comparison: `CompareStringOrdinal(..., bIgnoreCase=TRUE)` on the resolved strings. A
match is the root itself, or a prefix of the path followed by `\`. A string prefix alone never matches:
`...\VST3Other` is not under `...\VST3`.

#### 3.2.5 `ProcessLoop` (audio and writer threads; FR-022 to FR-024, FR-030, FR-036)

```cpp
struct ProbeParamPoint { Steinberg::Vst::ParamID id; double value; int64_t targetSample; uint32_t entryIndex; bool toController; };
struct ProbeNoteEvent  { bool on; int16_t channel; int16_t pitch; float velocity; int64_t targetSample; uint32_t entryIndex; };
struct TimedEntry      { int64_t sample; enum class Op : uint8_t { Param, NoteOn, NoteOff } op; ProbeParamPoint param; ProbeNoteEvent note; };
struct TimedSchedule   { int64_t baseSample; std::vector<TimedEntry> entries; };   // sorted by sample; built on the ipc thread

class ProcessLoop {
public:
    ProcessLoop(Steinberg::Vst::IAudioProcessor& proc, Steinberg::Vst::IComponent& comp, ThreadLog& log,
                UiDispatcher& ui, double sampleRate, int32_t blockSize, int32_t maxParams);
    void start(const std::filesystem::path& wavPath);          // UI thread: starts audio + writer
    bool queueParam(const ProbeParamPoint& p) noexcept;        // UI thread only (single producer); false = queue full
    bool queueNote(const ProbeNoteEvent& n) noexcept;          // ipc thread only (single producer); false = queue full
    int64_t uploadSchedule(std::unique_ptr<TimedSchedule> s,   // ipc thread only; returns baseSample;
                           std::optional<int64_t> anchorSample);// throws -32010 (previous schedule not finished) / -32015
    struct HoldResult { uint64_t carryingBlock; };
    void holdAtNextBoundary();                                 // UI thread (thread_check)
    HoldResult releaseOneBlockAndHold();                       // UI thread (thread_check)
    void releaseHold();
    void requestNoteOffsAndStop(int32_t extraBlocks);          // UI thread (FR-015 steps 1-3)
    [[nodiscard]] Stats stats() const noexcept;                // atomics: blocks, samples, lastLatenessNs (provisional)
};
}
```

- **Pacing.** Block `k`'s scheduled time is `t0 + k * blockSize * 1e9 / sampleRate` in integer nanoseconds
  (`k * 256 * 1'000'000'000 / 48'000`, computed in `int64_t`, exact). The thread waits on the high-resolution
  waitable timer (PD8) until then, records `scheduledNs`, `startNs`, calls `process()`, records `endNs`. A late block
  runs at once. Nothing is skipped, so the WAV has no gap (FR-022).
- **Buffers.** `HostProcessData::prepare(component, 256, kSample32)` (`processdata.h:44`); outputs bus 0, stereo.
  `ParameterChanges` input with `setMaxParameters(paramCount)` (`parameterchanges.h:69`), cleared each block, and an
  output `ParameterChanges` for FR-030's "values the plugin reported". `EventList` with `setMaxSize(512)`.
  `compileSchedule` refuses more than 5 points per parameter per block (the reserved capacity,
  `parameterchanges.cpp:26`, `:32`), so the audio thread never grows a vector.
- **`ProcessContext`** (FR-023): `sampleRate` 48000, `projectTimeSamples = k * 256`, `tempo` 120,
  `timeSigNumerator/Denominator` 4/4, `projectTimeMusic = projectTimeSamples * 120 / (60 * 48000)` (quarter notes,
  computed from the integer sample count), `state = kPlaying | kTempoValid | kTimeSigValid | kProjectTimeMusicValid`.
  No conversion from musical time to samples occurs. If one is added, it uses `std::llround` (root `CLAUDE.md`). Block 0
  and the last block log every field (SC-010).
- **Schedule (FR-007).** `uploadSchedule` resolves the base in one of two ways:
  - **anchored** (`anchorSample` given, a multiple of 256): `baseSample = anchorSample`. If the audio thread's
    `currentSample` (an atomic it publishes per block) is already past `anchorSample - 256`, the upload is refused with
    -32015 `anchor in the past`, and the run fails loudly (it is re-run, never shifted);
  - **relative** (no anchor): `baseSample = ceilToBlock(currentSample) + startDelaySamples`, with `startDelaySamples` a
    multiple of 256 (`validateSteps` refuses another value), so every entry keeps the same in-block offset in every run.

  It rejects an entry before the next block (error -32015). Every result and every `AudioRecord` carries `baseSample`.
  At each block the audio thread applies every entry with `sample` in `[blockStart, blockStart + 256)`: a param point at
  `sampleOffset = sample - blockStart`, a note on or off as an `Event` with that `sampleOffset`. For each entry it
  writes an `AudioRecord {entryIndex, baseSample, scheduledSample, appliedSample = blockStart + sampleOffset, block,
  startNs}` to the ring (SC-032).
- **Schedule ownership (no free on the audio thread).** The `TimedSchedule` and its `entries` vector are built on the
  ipc thread and never resized after upload. The hand-off:
  1. The ipc thread refuses a new upload (-32010 `schedule still running`) unless the audio thread has published
     `activeDone` (an atomic set when the active schedule's last entry has been applied, or when there is none) and the
     pending slot is empty. The ipc thread checks overlap only against its own copy of the last upload's sample range.
  2. It stores the pointer into `pending_` (`std::atomic<TimedSchedule*>`, release).
  3. At the next block boundary, before applying entries, the audio thread takes `pending_.exchange(nullptr, acq_rel)`,
     makes it the active schedule, and pushes the retired pointer onto `retired_`, a fixed `SpscQueue<TimedSchedule*, 8>`
     (producer: audio; consumer: writer). If `retired_` is full, the audio thread keeps the pointer and pushes it at the
     next boundary; it never deletes.
  4. The writer thread pops `retired_` on each 1 ms tick and deletes the schedule. At `stop` the writer, after the audio
     thread has exited, deletes what remains in `retired_`, the active and the pending schedule.

  So no thread frees a schedule the audio thread can still be reading: the audio thread gives a pointer up only by
  pushing it onto `retired_`, after its last use.
- **Two-run alignment (PD15).** Every probe whose result compares two runs uploads its timed part anchored at the same
  absolute sample in both runs: `anchorSample` 96000 (2 s after `process_start`; the step file sets it). This covers the
  six render-pair runs, the two P1-07 / P1-08 runs, FR-042's fresh-instance reference render and the `recreate` route
  (whose `process_start` restarts the sample count at 0). Every two-run comparison (`judgeRenderPair`, `nullDepthDb`,
  onset equality) then runs on schedule-relative samples, `wavSample - baseSample`, using each run's own recorded
  `baseSample`, so it stays correct even where two bases differ. They do differ for FR-042's `setState` and preset
  routes: the loop keeps running through those resets, so their 2 s render is uploaded relative, after the reset. Their
  record gives both bases, and a null depth below 60 dB names the different `projectTimeSamples` (and the time the
  instance has run) as a candidate cause next to the route itself.
- **Controller half of a scheduled parameter** (PD7). For `toController` entries, the writer thread, on reading the
  applied record, posts `setParamNormalized(id, value)` to the UI thread through `UiDispatcher`. The UI closure logs
  `uiSetNs`. P1-05 then reports three terms: audio applied → writer posted → UI set → first changed frame.
- **Live points** (`set_parameter`, `note`) go through two `SpscQueue<..., 1024>` and land in the next block at the
  requested in-block `sampleOffset`. Each queue has exactly one producer and one consumer (the audio thread):
  - **parameter queue:** producer the UI thread. `set_parameter`, `thread_check` and `LoggingComponentHandler::performEdit`
    (which the plugin calls on the UI thread; a call on another thread is logged and refused, never queued) all run there;
  - **note queue:** producer the ipc thread (`note`).

  The other queues: the audio ring and the `AudioRecord` ring (producer audio, consumer writer), `retired_` (producer
  audio, consumer writer). The `UiDispatcher` closure queue has two producers (ipc and writer) and is a mutex-guarded
  deque that the audio thread never touches (PD7).
- **Gesture forwarding** (FR-031 check 5). `LoggingComponentHandler::performEdit` queues a `ProbeParamPoint` with
  `toController=false` for the next block and logs it.
- **WAV (FR-024).** The audio thread copies each block's two channels into a 2^20-frame SPSC ring. The writer appends
  them to `WavWriter`. If the ring overflows, the run is marked failed in the log, never silent. `WavWriter` writes
  RIFF/WAVE with `fmt ` (format tag `WAVE_FORMAT_IEEE_FLOAT` 3, 2 channels, 48000 Hz, 32 bits, block align 8), a
  `fact` chunk (frame count) and `data`. On graceful stop it patches the RIFF, `fact` and `data` sizes. A killed spike
  leaves sizes 0. `wav.mjs` then reports the file as truncated, and it is never a result (FR-015).
- **`thread_check`** (FR-031 check 6). The UI thread calls `holdAtNextBoundary()`. The audio thread stops before its
  next `process()` and signals. The UI queues the point, takes the fresh readback (old value expected), and calls
  `releaseOneBlockAndHold()`: the audio thread runs exactly one `process()`, which carries the point, and holds again.
  The UI takes the readback again (new value expected), then `releaseHold()`. The pause shows up as late blocks in the
  log, which agent runs mark provisional anyway.

#### 3.2.6 `PluginSession` (UI thread; FR-020, FR-030 to FR-043)

```cpp
class PluginSession {
public:
    struct SetupCall { std::string call; Steinberg::tresult result; std::string thread; int64_t ns; };
    struct LoadResult { int64_t loadNs; VST3::Hosting::ClassInfo info; std::string controllerCid;
                        std::optional<std::string> moduleInfoPath; int32_t paramCount; std::vector<SetupCall> setup; };
    LoadResult load(const std::wstring& path, const std::optional<std::string>& uid, double sr, int32_t block); // throws RpcError
    [[nodiscard]] std::vector<uint8_t> getState();                                   // component->getState into MemoryStream
    Steinberg::tresult setState(std::span<const uint8_t> bytes, bool transferToController); // FR-042 route 1, FR-043
    [[nodiscard]] std::map<Steinberg::Vst::ParamID, double> freshReadback(std::span<const Steinberg::Vst::ParamID> ids);
    struct PresetResult { bool ok; std::vector<std::string> calls; };
    PresetResult loadPreset(const std::wstring& path);                                // PresetFile::loadPreset
    void recreate();                                                                  // FR-042 route 3
    [[nodiscard]] std::optional<Steinberg::Vst::ParameterInfo> paramInfo(Steinberg::Vst::ParamID id);
    void terminate();                                                                 // FR-015 step 6
};
```

- **`load`** follows `editorhost.cpp:137-166`. It calls `Module::create` (`module.h:160`) and iterates
  `classInfos()`. It picks the `kVstAudioEffectClass` whose ID equals `uid` (or the first one if no `uid` is given), and
  creates a `SpikePlugProvider`, then `initialize()`. Then the FR-020 steps, each recorded as a `SetupCall`:
  1. `setComponentHandler(&handler)` (`ivsteditcontroller.h:531`);
  2. `getState` → `setComponentState` (`:474`) through `MemoryStream`;
  3. `activateBus(kEvent, kInput, 0, true)`, `activateBus(kAudio, kOutput, 0, true)` (`ivstcomponent.h:191`);
  4. `setupProcessing({kRealtime, kSample32, 256, 48000})` (`ivstaudioprocessor.h:331`);
  5. `setActive(true)` (`ivstcomponent.h:196`), `setProcessing(true)` (`ivstaudioprocessor.h:343`), on the UI thread
     before the audio thread starts.

  `paramCount` and every `ParameterInfo` are read and logged, because SC-010's readback and the "unknown parameter"
  edge case need them.
- **`freshReadback`** creates a second controller through `factory.createInstance<IEditController>(controllerCid)`,
  calls `initialize(&hostApp)`, `setComponentState(state)`, `getParamNormalized(id)` for each id, then `terminate()`.
  This instance is never connected and never gets a handler.
- **`loadPreset`** opens the file with `FileStream::open(utf8, "rb")` (`vstpresetfile.h:216`), then
  `PresetFile::loadPreset(stream, FUID::fromTUID(cid), component, controller)` (`vstpresetfile.h:186`). The calls it
  makes are logged through the handler and the proxies. The PresetFile path itself is fixed by
  `vstpresetfile.cpp:122-155`: component `setState`, controller `setComponentState`, controller state if present. A
  Membrum preset is tried once and must return false (edge case, class check `:129-140`).
- **`recreate`** stops the loop (`requestNoteOffsAndStop`), deactivates, resets the provider, then runs `load` again and
  `ProcessLoop::start` with a new WAV path.

#### 3.2.7 Window mode

`editor_open` (UI thread) follows `editorhost.cpp:204-231`: `createView(kEditor)`, `getSize`, then
`IPlatform::instance().createWindow(title, size, canResize, controller)`, then `window->show()`.
`SpikeWindowController` copies `editorhost.cpp:282-420` with two changes:
- `onContentScaleFactorChanged` records the value and **does not forward it** (FR-047).
- `resizeView` is logged.

`window_info` returns the HWND's title, class (`VSTSDK WindowClass`, `window.cpp:57`), executable name and client size,
and the monitor scale (`GetDpiForWindow / 96`). It returns no screen coordinates. The OBS `window` string is built from
it (§3.6). `content_scale` calls `IPlugViewContentScaleSupport::setContentScaleFactor` through `U::cast`, as
`editorhost.cpp:384-391` does, and returns the size before and after. `editor_close` calls `closePlugView` and destroys
the window, and the loop keeps running (edge case "Editor closed during a run").

`captureClientArea(HWND, path)`: `GetClientRect`, a 32-bit top-down DIB section, `PrintWindow(hwnd, memDC,
PW_CLIENTONLY | PW_RENDERFULLCONTENT)`. It refuses with -32016 if `PrintWindow` returns 0 or every pixel is equal. It
writes a BMP and returns `{width, height, contentScale, sha256}`. The editor is zoom step 0 at capture time
(redirected settings). P1-13 reads the step from the editor size (960 x 600 is the template size, `editor.uidesc:133`; the stored step is 0 when nothing is stored, `editor_zoom.h:74-76`), because the
spike includes no plugin header.

#### 3.2.8 `StdoutGuard` and the channels (FR-060, FR-061)

- At start the spike takes `GetStdHandle(STD_OUTPUT_HANDLE)` and duplicates it (`DuplicateHandle`) as the private
  **protocol handle**. All protocol writes use `WriteFile` on that handle. Requests are read with `ReadFile` on
  `GetStdHandle(STD_INPUT_HANDLE)`.
- With `--stdout-guard on` (the default for every run except the FR-061 measurement): `SetStdHandle(STD_OUTPUT_HANDLE,
  strayFile)` and `_dup2(_open_osfhandle(strayFile), 1)`, where `strayFile` is
  `<probe root>\stray-stdout.bin` (beside `APPDATA`, PD10, so the `APPDATA` listings hold only what the plugin wrote).
  Anything the plugin or the SDK writes to stdout lands there. Its size is
  logged at stop and is P1-21's "diverted bytes". Docs: https://learn.microsoft.com/en-us/windows/console/setstdhandle,
  https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/dup-dup2.
- With `--stdout-guard off`, stdout is left alone. The client counts every byte on the channel that is not part of a
  valid probe message. That is FR-061's raw count, measured headless (agent) and in window mode (L1).
- `SocketChannel`: its constructor calls `WSAStartup(MAKEWORD(2, 2), &wsaData)` and its destructor `WSACleanup()`
  (https://learn.microsoft.com/en-us/windows/win32/api/winsock/nf-winsock-wsastartup: an application must call
  `WSAStartup` before other Winsock functions, which otherwise fail with `WSANOTINITIALISED`; nothing in the SDK or
  VSTGUI calls it, §1.1). A non-zero `WSAStartup` result, or a `wsaData.wVersion` other than 2.2, is logged and exits
  with code 5 before `ready`. Then Winsock `socket`, `bind` to `127.0.0.1:0` only, `listen(1)`, `accept` once. The `ready`
  notification goes on stdout and carries the port. All later traffic uses the socket. `no-ai-no-network.mjs` checks
  that no other bind address appears (FR-082).

#### 3.2.9 Exit codes and the error model

| Code | Meaning |
|---|---|
| 0 | graceful stop completed (FR-015) |
| 2 | usage error (bad option) |
| 3 | module path refused: under a system VST3 folder (FR-011) |
| 4 | module not found, `Module::create` failed, or no matching class (edge case "bundle absent") |
| 5 | internal error: a thread failed to start, `WSAStartup` failed (socket transport), or the channel closed before `stop` |
| 6 | `APPDATA` is not a probe directory (PD10) |
| `0xC0DE0001` | simulated crash (FR-063) |

Errors inside a session are JSON-RPC error responses (§3.3). The spike keeps running unless the error is listed above.
A VST call that returns anything other than `kResultOk` / `kResultTrue` is returned as -32012 with `{call, tresult}`.
No C++ exception crosses a `PLUGIN_API` boundary or a thread entry. Handlers catch, log and answer with an error.

### 3.3 The probe JSON-RPC protocol (DS7, FR-007, FR-062)

A probe convention, not a contract (spec "Contracts"). Newline-delimited JSON-RPC 2.0, UTF-8, one object per line, on
stdio or on the `127.0.0.1` socket.

```json
{"jsonrpc":"2.0","probe":1,"id":7,"method":"set_parameter","params":{"id":100,"value":1.0,"path":"both","order":"processor_first","sampleOffset":0}}
{"jsonrpc":"2.0","probe":1,"id":7,"result":{"appliedBlock":812,"appliedSample":207872,"calls":[...]}}
{"jsonrpc":"2.0","probe":1,"id":7,"error":{"code":-32011,"message":"unknown parameter 9999","data":{"id":9999}}}
{"jsonrpc":"2.0","probe":1,"method":"ready","params":{"pid":1234,"mode":"headless","transport":"stdio","port":null,"log":"...","threads":{"ui":1,"ipc":2}}}
```

Both ends reject a message whose `probe` is not 1. The spike answers -32001 `probe version mismatch` and keeps running.
The client throws `ProbeVersionError` and records the message (FR-062). `--probe-version 2` makes the spike stamp 2 on
its replies, so `ipc-probe.mjs` can test its own rejection (SC-015).

**Method table.** Every FR operation maps to exactly one method (FR-007). Thread = the thread that runs the VST work.
The ipc thread only parses the request and posts it.

| Method | Params | Result | Thread | FR / SC |
|---|---|---|---|---|
| `load` | `modulePath` (must equal `--module`, else -32014), `classId?`, `sampleRate` 48000, `blockSize` 256 | `loadNs`, `classInfo{cid,name,vendor,version,sdkVersion}`, `controllerCid`, `moduleInfoPath`, `paramCount`, `setupCalls[]` | ui | FR-010, FR-020, FR-006, SC-010 |
| `param_info` | `id` | `ParameterInfo` fields (`title`, `units`, `stepCount`, `defaultNormalizedValue`, `flags` decoded: `canAutomate`, `isList`, `isReadOnly`, `isHidden`) | ui | edge case "unknown ID", FR-040 |
| `process_start` | `wavPath` | `startNs`, `startSample` 0 | ui → audio, writer | FR-022 to FR-024 |
| `process_stats` | — | `blocks`, `samples`, `wavFrames`, `ringOverflow`, `lateBlocksProvisional`, `currentSample` | ipc (atomics) | FR-022, SC-010 |
| `set_parameter` | `id`, `value`, `path` both\|processor\|controller, `order` processor_first\|controller_first, `sampleOffset` | `calls[{call,thread,ns}]`, `appliedBlock`, `appliedSample` (filled when the block runs; the reply waits for it) | ui + audio | FR-030, FR-032, FR-040 |
| `get_parameter` | `id` | `value` (`getParamNormalized`) | ui | FR-032 |
| `readback` | `ids[]` | `values{id:value}`, `stateSha256`, `stateBytes` (fresh controller) | ui | FR-031 check 1, FR-040, FR-041 |
| `param_string` | `id`, `value` | `text` (`getParamStringByValue`) | ui | FR-031 check 4 |
| `note` | `on`, `channel`, `pitch`, `velocity`, `sampleOffset` | `appliedSample` | ipc → audio | untimed use only (stop hygiene, manual) |
| `upload_schedule` | `startDelaySamples` (multiple of 256) or `anchorSample` (absolute, multiple of 256; PD15), `entries[{offset, op: param\|note_on\|note_off, id?, value?, toController?, channel?, pitch?, velocity?}]` | `baseSample`, `count` | ipc → audio | FR-007, FR-035, FR-036, FR-037, SC-032 |
| `get_tail_samples` | — | `tailSamples` | ui | FR-036 |
| `get_state` | — | `bytesBase64`, `sha256` | ui | FR-042, FR-043 |
| `reset` | `route` set_state\|preset\|recreate, `bytesBase64?`, `presetPath?` | `ns`, `stateSha256`, `calls[]`, `wavPath` (recreate) | ui (+audio restart) | FR-042 |
| `load_preset` | `path` | `ok`, `calls[]`, `thread`, `readback?` | ui | FR-041 |
| `thread_check` | `id`, `value` | `before{id:value}`, `after{id:value}`, `carryingBlock`, `heldNs` | ui + audio | FR-031 check 6 |
| `editor_open` | `title?` | `size{w,h}`, `contentScaleOffered`, `monitorScale`, `forwardedScale` (always null) | ui | FR-044, FR-047 |
| `editor_close` | — | `closed`, `loopRunning` | ui | edge case |
| `window_info` | — | `title`, `className`, `exe`, `clientSize`, `monitorScale` | ui | FR-050, FR-052, SC-033 |
| `capture` | `path`, `label` | `width`, `height`, `contentScale`, `sha256` | ui | FR-031 checks 3/4, FR-034 |
| `content_scale` | `factor` | `offered`, `tresult`, `sizeBefore`, `sizeAfter` | ui | FR-044, FR-047, SC-033 |
| `clock_sync` | `t0` (Node ns as string) | `s` (spike `steady_clock` ns as string) | ipc | FR-008 |
| `echo` | `payload` (200 bytes) | `payload` | ipc | FR-064 |
| `echo_ui` | `payload` | `payload` | ui | FR-064 |
| `simulate_hang` | — | none: the ipc thread stops reading and never answers | ipc | FR-063 |
| `simulate_crash` | — | none: `TerminateProcess(GetCurrentProcess(), 0xC0DE0001)` | ipc | FR-063 |
| `stop` | — | `steps[6]{step,thread,ns}`, `appDataListing[{relPath,size,sha256}]`, then exit 0 | ui + audio | FR-015, FR-044, FR-046 |

`stop` runs FR-015's six steps in order:
1. note offs for every sounding note (the audio thread tracks on/off per channel and pitch);
2. two more blocks;
3. WAV closed;
4. `setProcessing(false)`, `setActive(false)`;
5. editor closed if open;
6. `PlugProvider` released.

Then, with no plugin code left running (PD16), it lists every file under the redirected `APPDATA` (path relative to
`APPDATA`, size, SHA-256; the same SHA-256 routine as `capture`), writes the listing to the log, and sends the `stop`
reply with it. Only then does it delete the probe root (PD10) and call `IPlatform::quit` (`win32/platform.cpp:78-91`),
which ends the message loop. The listing is generic: the spike names no plugin and no file (FR-005).

**Error codes.** -32700 parse; -32600 invalid request; -32601 unknown method; -32602 invalid params; -32001 probe
version mismatch; -32010 wrong state (not loaded, already running); -32011 unknown parameter ID (no `ParameterInfo` has
it; the step is refused before any `process()`); -32012 VST call failed `{call, tresult}`; -32013 needs window mode;
-32014 module path mismatch; -32015 schedule entry or `anchorSample` in the past, an offset or anchor that is not a
multiple of 256, or more than 5 points per parameter per block; -32016
capture failed (`PrintWindow` 0, or a uniform image).

### 3.4 Node driver and launcher

**Step file format** (probe-local; `steps/*.json`). It is checked by `validateSteps` and is not a versioned contract.

```json
{
  "probe": 1,
  "module": "build/windows-x64-release/VST3/Release/Profundum.vst3",
  "uid": "94C64960F7E844BEB439A0F395AF84C9",
  "plugin": "Profundum",
  "mode": "window",
  "seedUpdateCheck": true,
  "steps": [
    { "call": "load", "params": { "sampleRate": 48000, "blockSize": 256 } },
    { "call": "process_start", "params": { "wavPath": "F:/tmp/krate-demo-probes/P1-07/run1.wav" } },
    { "call": "set_parameter", "params": { "id": 420, "value": 0, "path": "both", "order": "processor_first", "sampleOffset": 0 } },
    { "call": "get_tail_samples", "saveAs": "tail" },
    { "call": "editor_open" },
    { "pause": "Keep the pointer off the editor. Press Enter to start.", "answerKey": "ready" },
    { "schedule": { "anchorSample": 96000, "notes": { "pitches": [36, 43, 48], "velocity": 0.787, "channel": 0,
                    "durationSamples": 48000, "gapSamples": { "ref": "tail.tailSamples", "plus": 24000 } } } },
    { "waitSamples": { "ref": "schedule.end", "plus": 48000 } },
    { "snapshot": "appdata", "saveAs": "appdataBeforeStop" },
    { "call": "stop" }
  ]
}
```

(An example of the format, in window mode because it has a `pause`; the headless P1-07 file has the same schedule
without `editor_open` and `pause`.) The `anchorSample` is reached only if the steps before it finish within 2 s of
`process_start`; otherwise the spike refuses the upload (-32015) and the run fails (PD15). A `snapshot` step runs in
Node, not in the spike: it calls `snapshotAppData` (below) and stores the result in the record; it sends nothing.

**Headless runs take no user input.** `validateSteps(stepsJson, { allowPause })` refuses a `pause` step unless
`allowPause` is true, and refuses `"mode":"window"` when `allowPause` is false. `run-headless.mjs` calls it with
`allowPause: false` before it spawns anything, and passes `runSteps` a `prompt` that throws, so no agent-run job can
wait on a person. The lane scripts call it with `allowPause: true`.

Velocity 100 of 127 is sent as 100/127 (`Event.noteOn.velocity` is normalized float). A `schedule` step has two
forms: explicit `entries[{offset, op, ...}]`, or the `notes` generator shown above. The `changes` generator
(`{"id":105,"values":[0,1,0,...],"everySamples":96000,"toController":true}`) builds FR-035's 20-change series. The
driver compiles each form into one `upload_schedule` call.

**`driver/probe-driver.mjs`**

```js
export const KNOWN_METHODS = Object.freeze([/* the 26 methods of §3.3 */]);
export class ProbeVersionError extends Error {}
export class RpcClient {
  constructor(readable, writable, { probe = 1, onStray = (bytes) => {}, onNotification = () => {} } = {});
  call(method, params = {}, { timeoutMs = 10_000 } = {});    // Promise<result>; rejects RpcError / TimeoutError / ProbeVersionError
  close();
}
export function validateSteps(stepsJson, { allowPause });     // throws before any call: unknown method, bad schedule,
                                                              // probe != 1, startDelaySamples / anchorSample not a multiple
                                                              // of 256, a pause or window mode when !allowPause
export function compileSchedule(spec, vars);                  // -> { startDelaySamples, entries[] } (pure)
export async function runSteps(stepsJson, { client, prompt, vars = {}, log });  // live calls in order, schedule as one call
export async function launchSpike({ exe, steps, mode, transport, stdoutGuard, probeVersion, recordDir, seed }); // spawn + RpcClient
```

`launchSpike` spawns with `child_process.spawn(exe, args, { stdio: 'pipe', windowsHide: true, env })`, with the
redirected `env` from `launch-env.mjs`. A CLI front (`node probe-driver.mjs --steps <file> --record <P1-NN> [--mode
window]`) gives every run FR-006's one command line, which is recorded verbatim. A `pause` step awaits the injected
`prompt(text)` function. The lane script provides it on readline, and tests provide a stub (SC-031). The driver times
out every call and kills the spike on a timeout, which records the run as failed (Safety, FR-063).

**`driver/launch-env.mjs`**

```js
export const MARKER = '.krate-demo-probe-appdata';
export function makeLaunchEnv({ plugin, seed, baseEnv = process.env, now = () => Date.now() });
//   -> { env, probeRoot, appData, seedPath|null, seedSha256|null, seedContent|null }
//   probeRoot = fs.mkdtempSync(join(os.tmpdir(), 'krate-demo-appdata-')), holding MARKER and the empty dir appData =
//   join(probeRoot, 'appdata') (PD10); env.APPDATA = appData
export function seedUpdateState(appData, plugin, epochSeconds);   // writes exactly {"last_check_epoch":N} (FR-046)
export function snapshotAppData(appData, plugin);                  // (PD16) -> { updateState, uiState }, each
//   { path, size, sha256 } or 'absent', for <appData>\Krate Audio\<plugin>\{update_state,ui_state}.json, plus
//   files: every file under appData (relPath, size, sha256)
export function checkRemoved(probeRoot);                           // true when the probe root no longer exists (FR-012, SC-017)
export function protectedRoots(env = process.env);                 // the six FR-013 roots
export function listRoots(roots);                                  // [{root, files:[{path,size,mtimeMs,sha256}]}]
export function kratePluginProcesses();                            // tasklist /m <P>.vst3 /fo csv /nh per plugin dir under plugins/ (not shared)
export function compareListings(before, after, procs);             // 'identical' | 'inconclusive' | 'changed'
```

`compareListings` returns `inconclusive` only when every changed path is under `%APPDATA%\Krate Audio\<P>` or a system
VST3 folder for a plugin `<P>` whose module a recorded process had loaded (FR-013). The protected roots total about
126 MB in 74 files on this box (52 + 74 MB in the two VST3 folders, 20 KB and 4 KB in the two Krate folders, measured 2026-12-13), so hashing them before and after costs about a
second.

**Settings evidence of a window run (FR-044, FR-046, SC-021, SC-034; PD16).** Three readings of the redirected
directory go into every window run's record:
1. **before:** `snapshotAppData` right after `makeLaunchEnv` (seeded runs: the seed's path, content and SHA-256);
2. **before stop:** the step file's `snapshot` step, the last step before `stop`;
3. **after:** the `appDataListing` of the `stop` reply, taken by the spike after the plugin is released and before the
   directory is deleted.

SC-034's "SHA-256 of the seed file before and after the run: equal" compares reading 1 with reading 3 (reading 2 is the
cross-check, and shows when a change happened if 1 and 3 differ). FR-044's "whether a `ui_state.json` appeared" is
`uiState` of reading 2 and the `Krate Audio\<plugin>\ui_state.json` row of reading 3. The dedicated opening's (P1-23)
"whether `update_state.json` appeared" uses the same two readings. A run that was killed has no reading 3, and is
recorded as failed (§6).

**`driver/run-headless.mjs`** runs the agent-runnable probes with `--jobs 4` (PD13). It validates every step file with
`allowPause: false` before the first spawn (§3.4). Each job gets its own redirected `APPDATA` and its own record
directory:
- SC-005 refusal cases;
- P1-01, P1-02 (provisional), P1-03 (including FR-031 check 6's `thread_check` for each of MacroWeight 100, VoiceMode 1
  and MorphPosition 105);
- render pairs: three parameters × with / without, six spikes;
- P1-07 / P1-08: two fresh runs;
- P1-10, P1-11, P1-12;
- SC-032;
- `ipc-probe.mjs --mode functional`, `--mode containment`, and `--mode stdout` headless.

It prints one summary line per job and exits non-zero if any functional bar of SC-010, SC-012, SC-014 to SC-017 or
SC-032 fails.

### 3.5 `ipc/ipc-probe.mjs` (FR-060 to FR-064)

Modes:
- `functional` (agent): 8 series × 10,000 round trips, 200-byte payload (`echo`, `echo_ui`; stdio, socket; without and
  with Profundum loaded and the loop running). It counts lost, duplicated and malformed messages and records the
  answering thread from the log. Times are printed with `"provisional": true`.
- `timing` (L5): the same series, timed with `process.hrtime.bigint()`. It reports median, p99, max and jitter, and
  the `echo_ui` minus `echo` median per transport and condition. It refuses to run unless `KRATE_DEMO_L5=1` is set by
  the L5 script.
- `stdout`: a session of load, 60 s processing, preset load, stop, with `--stdout-guard off`. The headless form is
  agent-run. The window form (`--window`) is L1.
- `containment` (agent): `simulate_hang` (detection by a 2 s call timeout, then `subprocess.kill()`, exit code
  recorded) and `simulate_crash` (exit code must be `0xC0DE0001` = 3235774465). Each records whether the client process
  is alive, the surviving log file, and dump folders before and after: `f:/tmp/crashdumps` and
  `%LOCALAPPDATA%\CrashDumps` (WER LocalDumps default, §1.2).
- `version`: the two FR-062 cases.

### 3.6 Capture probes (L2, L3)

**`capture/obs-client.mjs`** is a minimal obs-websocket 5 client on the global `WebSocket` (Node v24) and
`node:crypto`:

```js
export class ObsClient {
  static async connect(url = 'ws://127.0.0.1:4455', { password = process.env.KRATE_DEMO_OBS_PASSWORD, timeoutMs = 5000 } = {});
  request(requestType, requestData = {});          // Promise<responseData>; rejects ObsRequestError {code, comment}
  on(eventType, fn);                               // eventSubscriptions = Outputs (1 << 6)
  close();
}
export function authString(password, salt, challenge);   // base64(sha256(base64(sha256(password + salt)) + challenge))
export function encodeWindowField(s);                    // '#' -> '#22', then ':' -> '#3A' (window-helpers.c encode_dstr)
```

The password is read only from the environment, never logged, and never written (DS8). `ObsClient.connect` fails
within 5 s when OBS is not running (edge case, tried once in L2 before OBS starts).

**`capture/obs-probe.mjs`**, in this order:
1. `GetVersion` (recorded).
2. Isolation snapshot: `GetProfileList`, `GetSceneCollectionList`, `GetRecordDirectory`, `GetVideoSettings`.
3. `CreateProfile krate-demo-probe` and `SetCurrentProfile`. Abort before any setting call unless `GetProfileList`
   says `currentProfileName === "krate-demo-probe"` (DS8).
4. `CreateSceneCollection krate-demo-probe` (switches, blocks); `CreateScene krate-demo-probe`;
   `SetCurrentProgramScene`.
5. `SetVideoSettings` 1920×1080, 60/1; `SetRecordDirectory F:/tmp/krate-demo-probes/P1-14`.
6. `GetInputKindList`. The window kind is the one whose id is `window_capture`; if it is absent, item 1 fails.
   `CreateInput {inputKind, inputName: "krate-demo-spike-window", inputSettings: {window:
   enc(title)+":"+enc("VSTSDK WindowClass")+":"+enc(exe), method: 2, cursor: false, client_area: true}}`. Method 2 is
   WGC. BitBlt is expected to miss DirectComposition content (PD6); if WGC fails, method 1 is tried once and both
   results are recorded.
7. `GetSceneItemTransform` for the `sceneItemId` (recorded for the rect mapping, FR-035).
8. `GetStats`; `StartRecord`; `t_send`; wait for `RecordStateChanged{outputActive:true}` → `t_active` (FR-051, FR-054
   origin).
9. Change series ≥ 60 s; the user prompts of FR-055; `GetStats`; `StopRecord` → `outputPath`; `GetRecordStatus`.
10. Restore: `SetCurrentSceneCollection` and `SetCurrentProfile` to the user's, then `RemoveProfile krate-demo-probe`.
    Then re-read the user's `GetVideoSettings` and `GetRecordDirectory` and compare with step 2 (SC-022). Record the
    lists before and after, and name the leftover collection. The restore writes no setting: the record directory and
    video settings were changed only inside `krate-demo-probe` (step 5, after step 3's check), so the user's profile
    never had them changed, and writing a value back would itself be a write to the user's profile (DS8).

**Setting requests only inside the probe profile.** `SetVideoSettings`, `SetRecordDirectory` and every other request
that changes a profile or collection setting is sent only by one helper, `inProbeProfile(fn)`, which first sends
`GetProfileList` and refuses (records the reason, sends nothing) unless `currentProfileName === "krate-demo-probe"`.
That holds in the restore too. The single exception is `RemoveProfile krate-demo-probe`, which runs after the switch
back, as DS8 orders; it names only the profile the probe created.

Any request error is recorded with `code` and `comment`, and an active recording is stopped (edge case).

**Start delay to the first frame in the file (FR-051).** The first frame's capture time is not observable on Node's
clock without a slate (FR-054's own statement). The record therefore gives: the measured `t_send` → `t_active`
interval; the file-side start, `ffprobe -select_streams v:0 -show_entries format=start_time:packet=pts_time
-read_intervals %+#1` (the first video packet's timestamp on the file's timeline; `-read_intervals` "+#N" counts
packets, https://ffmpeg.org/ffprobe.html); and, for the first frame against
Node's clock, "not observable without a slate (FR-054); bounded above by `t_send` → `t_active` under FR-054's stated
assumption". §13 lists this reading for the user.

**`capture/ffmpeg-probe.mjs`**: `ffmpeg -hide_banner -f gdigrab -framerate 60 -draw_mouse 0 -i title=<title>
-c:v libx264 -preset ultrafast -crf 0 -progress pipe:1 -y F:/tmp/krate-demo-probes/P1-15/gdigrab.mkv`, ended with `q`
on stdin after ≥ 60 s. `ffmpeg-progress.mjs` parses the `key=value` blocks into `{frame, fps, dup_frames, drop_frames,
out_time_us, progress}`. Start delay is spawn → first `frame>0` report. `ffmpeg` is found on `PATH` or in
`KRATE_DEMO_FFMPEG`. `ddagrab` is not used (spec, monitor only).

**Is the editor content in the file (FR-052 / SC-023, FR-056 / SC-024).** Two parts, both recorded:
1. **Measured:** `video.mjs` decodes every frame of the file whole (`-pix_fmt gray`, no crop: a gdigrab frame's
   placement of the client area is not known without positional data) into `frames.mjs` `contentShares`, which counts
   **black** frames (at least 99 % of pixels with luma ≤ 16) and **uniform** frames (max − min luma ≤ 8 over the
   frame). For OBS files (L2, L4) the same function also runs on the mapped client rect (`GetSceneItemTransform`).
2. **Judged by the user:** the lane writes 6 PNG frames (at 0 %, 20 %, 40 %, 60 %, 80 % and 100 % of the file's
   duration) next to the spike's `PrintWindow` reference capture of the same editor, and asks for each frame
   "editor / black / lock screen / other". The answer is recorded as theirs, as for FR-031 check 4. The agent never
   claims "shows the editor" from the metrics alone.

FR-052's "appears (not black)" is: zero black and zero uniform frames, and the user's answer is "editor" for all six.
For L4 (FR-056), whose run must be hands-off, the run ends and its record (completion, WAV, frame counts, shares) is
written first; the six-frame question is asked only after that, when the user is back, and touches no running process.

**`analysis/video.mjs`** decodes a recording for the analysis:
- `ffmpeg -i <file> -fps_mode passthrough -vf crop=w:h:x:y -f rawvideo -pix_fmt rgb24 pipe:1` for a rect;
- `-pix_fmt gray` for whole-frame identical shares;
- `ffprobe -count_frames -show_entries stream=nb_read_frames,avg_frame_rate,duration` for the frame count (FR-050 item
  6, FR-083).

It streams frames into `frames.mjs` without holding a whole video in memory.

### 3.7 Analysis modules (FR-073, SC-003)

| Module | API | Used for |
|---|---|---|
| `wav.mjs` | `readWav(buf) → {sampleRate, channels, formatTag, bits, frames, truncated, ch: Float32Array[]}`; `writeWavFloat(chs, sr)` (test fixtures) | FR-024, FR-036, SC-010 |
| `level.mjs` | `rmsDb(x, start, len)`; `findOnset(x, eventSample, sr, {windowMs:1, preMs:100, riseDb:40, floorDb:-100}) → sample\|null`; `nullDepthDb(a, b, start, len)` = `20·log10(rms(a)/rms(a−b))` (∞ is reported as `">= 300"`, never as the JS `Infinity`) | FR-036, FR-037, FR-042 |
| `render-pair.mjs` | `judgeRenderPair({ withCh, withBase, withoutCh, withoutBase, changeOffset, sr }) → {preNullDb, postNullDb, withBase, withoutBase, verdict: pass\|fail}`: each render is read from its own `base + changeOffset` (schedule-relative, PD15); pre window = the 500 ms before, post = the 500 ms after; pass = `post < 20 && pre >= 60`. `alignedNullDb({a, aBase, b, bBase, startOffset, len})` is the same relative read for FR-037 and FR-042 | FR-031 check 2, FR-037, FR-042, SC-011, SC-012 |
| `image.mjs` | `readBmp(buf) → {w, h, rgba}`; `crop(img, rect)` | FR-031, FR-034 |
| `image-pair.mjs` | `countDiff(a, b, rect, tol = 8)`; `judgeImagePair(nc1, nc2, after, rect) → {noChangeCount, changeCount, verdict: pass\|fail\|inconclusive}`: pass = change ≥ 20 && noChange = 0; noChange > 0 → inconclusive | FR-031 checks 3, 4 |
| `frames.mjs` | `frameDiff(prev, cur)` (sum of absolute channel differences); `calibrateThreshold(noChangeDiffs) = 3 × p99`; `firstChangedFrame(diffs, fromFrame, threshold)`; `identicalShare(diffs, threshold)`; `frameStats(count, wallSeconds, fps)`; `contentShares(frames, {rect?, blackLuma: 16, blackFraction: 0.99, uniformRange: 8}) → {frames, black, uniform}` | FR-035, FR-083 Q12, FR-052, FR-056 |
| `clock.mjs` | `calibrate(exchanges[{t0, s, t1}]) → {offsetNs, boundNs, minRttNs, index}`: the exchange with the smallest `t1 − t0`; offset `s − (t0 + t1)/2`; bound half that round trip (BigInt arithmetic) | FR-008 |
| `rect.mjs` | `clientRect({chain, size, zoom, scale}) → {x, y, w, h, arithmetic}` | FR-034 |
| `png.mjs` | `encodePng(rgba, w, h)` (zlib `deflateSync`, `crc32`) | DS4 crops ≤ 1 MB |

Clock exchanges per calibration: **50** (spec: at least 20, FR-008). Both clocks read QPC (§1.2): the MSVC clock as
`ctr × (1e9/freq)` in integers, libuv through a double. An offset near 0 is therefore expected and is itself a check of
the clock-domain claim.

### 3.8 Checks (`checks/`, FR-014, FR-072, FR-082, SC-002, SC-004, SC-007)

`lib/scan.mjs` walks the roots a check names (skipping `node_modules`, which must not exist) and gives each file's
text with comments stripped (C++ `//` and `/* */`, JS likewise; strings are kept). Every check has `--self-test`, which
runs its pattern table against an in-memory fixture per pattern, and a `node --test` file that calls the same table.

Roots: `spike-isolation.mjs` scans `apps/krate-demo/probes/` (its rules are about the spike). `no-input-injection.mjs`
and `no-ai-no-network.mjs` scan **both** `apps/krate-demo/probes/` and `specs/krate-demo-phase1/evidence/` (the
`.js`, `.mjs` and `.json` files there: `lane-common.js` and the lane scripts drive the spike, OBS and FFmpeg, so FR-082
and the no-injection rule reach them too). The real tree, every lane script included, must scan clean.

- **`no-input-injection.mjs`** patterns, on code (comments stripped):
  - `\b(SendInput|mouse_event|keybd_event|SetCursorPos)\s*\(`;
  - `\b(PostMessage[AW]?|SendMessage[AW]?|SendNotifyMessage[AW]?)\s*\([^;]*\bWM_(L|R|M|X)?BUTTON\w*`, the same for
    `WM_MOUSE\w*`, `WM_KEY\w*`, `WM_CHAR`, `WM_SYSKEY\w*`;
  - `\.\s*(onMouseDown|onMouseMoved|onMouseUp|onKeyDown|onKeyUp)\s*\(` and `->` forms;
  - `platformOnMouse\w*\s*\(`;
  - Node: an `import`/`require` of `robotjs`, `@nut-tree`, `nut-js`, `node-key-sender`, `iohook`, `node-window-manager`,
    `ffi-napi`, or a `user32` FFI.
- **`spike-isolation.mjs`** (SC-007):
  - an `#include "..."` or `<...>` under `host-spike/` that resolves (from the file's directory, then from the include
    roots `extern/vst3sdk`, repo root) to `plugins/` or `dsp/`;
  - in `host-spike/CMakeLists.txt`, any of `target_link_libraries|add_dependencies|target_include_directories` naming
    `KrateDSP`, `KratePluginsShared`, or a plugin target. The plugin target names come from the directory names under
    `plugins/` (except `shared`) and their `*_core` / `*_dsp` libraries, read from each plugin's `CMakeLists.txt`
    `add_library` lines at run time;
  - in `host-spike/src/`, the Profundum class IDs as hex text (`94C64960...`, `449C9192...`, case-insensitive, with or
    without separators), or a covered ID (`0|1|100|105|420|1001|1002`) as a literal argument of `setParamNormalized`,
    `getParamNormalized`, `addParameterData`, `getParamStringByValue`, `getParameterInfo`, or in a `ParamID` declaration
    initialiser (`ParamID\s+\w+\s*[{=]\s*(...)\b`);
  - in `host-spike/src/`, the text `steps/` or `wait_for_user`, or a `ReadFile`/`ifstream` on a `.json` path (FR-007).
- **`no-ai-no-network.mjs`** (FR-082), over `.mjs .js .cpp .h .json CMakeLists.txt`:
  - package or SDK names (case-insensitive word match): `@anthropic-ai`, `anthropic`, `openai`,
    `@modelcontextprotocol`, `modelcontextprotocol`, `mcp-server`, `langchain`, `@google/generative-ai`, `ollama`,
    `elevenlabs`, `speech`, `tts`, `text-to-speech`, `whisper`;
  - a URL in code (comments stripped) whose host is not `127.0.0.1` or `localhost` (`https?://`, `wss?://`);
  - a bind or connect address other than `127.0.0.1` (`INADDR_ANY`, `0.0.0.0`, `in6addr_any`, `listen(<port>)` without
    a host in Node, `host:` values).

  The `steps/*.json` files hold no URL.
- **`check-records.mjs`** (FR-072) parses `results.md` entries (`### P1-NN — <title>`, then `- **Question:**`,
  `**Procedure:**`, `**Environment:**`, `**Records:**`, `**Result:**`, `**Answer:**`) and the `hosting.md` table, and
  fails unless:
  1. P1-01 to P1-25 all exist, each with the six fields.
  2. Each Environment has `commit SHA:`, `module:` (path, size, mtime), `class ID:`, `plugin version:`, `Windows
     build:`, `tools:`.
  3. Every Option A cell has a `P1-NN` that exists, a `path:line` whose file exists (resolved from the repo root), or an
     `https://` URL, and no "not verified".
  4. There are columns `Option B: REAPER` and `Option B: Carla`. Each Option B cell has a URL or `not verified: <reason
     of at least 3 words>`. The Parameter automation, MIDI injection, Plugin state / preset loading and In-process
     extension rows of each host have a URL.
  5. The in-process extension cells read `has` or `has not` with a URL.
  6. The Q1 verdict is exactly `held`, `overturned` or `open for the user`, and the last names a mechanism and a URL.
  7. Every line of P1-09 and P1-16 that ends a sentence has a URL or a `P1-NN` (SC-027).
  8. P1-02 and P1-20 contain no "provisional", and their Records field names a path under `records/L5/`.
  9. Each of R1 to R10, R14, R15, R26, R27, Q1, Q2, Q3, Q5, Q12, Q15 appears in `hosting.md` with at least one `P1-NN`.

  The self-test has one failing fixture per rule part, with each compound SC-004 case split into its own fixture, and
  one passing fixture that satisfies all nine rules. §7 lists them by name.

### 3.9 Records

- `results.md` and `hosting.md` follow the fixed layouts above (documents, not schemas). The agent writes the entries
  from the JSON records; it does not paraphrase numbers.
- `specs/krate-demo/probes/records/P1-NN/` holds `result.json` (the numbers), `command.txt`, `env.json` (FR-006
  sub-fields), the listings, PNG crops and small logs.
- Per-block logs and logs over 1 MB, BMP captures, WAVs and videos go to `F:/tmp/krate-demo-probes/P1-NN/`. The record
  names path, size and SHA-256 (DS4).
- Lane L5's numbers live under `records/L5/`.

### 3.10 Lane scripts (`specs/krate-demo-phase1/evidence/`)

The lane scripts are inside the scan roots of `no-input-injection.mjs` and `no-ai-no-network.mjs` (§3.8).

`lane-common.js` (CommonJS; it imports the `.mjs` modules dynamically) provides `ask(question)` (readline),
`confirmOrExit`, `listingsBefore/After` (FR-013), `withLaunchEnv` (FR-012, FR-046), `writeRecord`. Every lane script:
1. prints what it will do;
2. asks for the user's confirmation (L0 also asks the user to confirm Profundum is unloaded everywhere);
3. takes the before listings and the Krate module processes;
4. runs;
5. takes the after listings;
6. writes `evidence/records/<lane>.md` and the P1 records.

§9 lists each lane.

---

## 4. Contracts

Phase 1 adds and changes **no versioned contract** (spec "Contracts").
- No schema under `apps/krate-demo/contracts/`.
- No demo-file schema, so `FORMAT.md` and the examples are untouched (none exist).
- The probe message shape (§3.3) and the step-file shape (§3.4) are probe conventions with a `"probe": 1` check at both
  ends. The spike checks it on every request. The driver checks it in `validateSteps` and on every reply. Phase 5
  defines `host-protocol` from P1-20 and P1-21.

---

## 5. Dependencies

| Dependency | Version | Verified against | Why |
|---|---|---|---|
| VST3 SDK hosting classes (`sdk_hosting`, `sdk_common`, `base`, `pluginterfaces`), `PlugProvider`, `PresetFile`, `MemoryStream`, `editorhost` Win32 platform layer | 3.8.1, MIT (`vsttypes.h:26-32`, `LICENSE.txt:1-3`) | vendored files cited in §1.1 | D1, FR-001 |
| nlohmann/json | v3.12.0, MIT | root `CMakeLists.txt:541-549` | probe JSON-RPC parsing (PD9); already fetched by the build |
| Win32 / Winsock (`user32`, `kernel32`, `gdi32`, `ws2_32`) | SDK 10.0.26100.0 headers | docs URLs in §1.2 and PD rows | window, capture, timer, path resolution, socket |
| MSVC | 14.44.35207 (VS 2022 Community) | local toolset path | build |
| Node.js | v24.23.0, built-ins only: `child_process`, `net`, `crypto`, `zlib`, `fs`, `path`, `os`, `readline`, `node:test`, `node:assert`, global `WebSocket` | Node v24 docs URLs in §1.2 and the spec | every probe client, analysis, check (FR-081) |
| OBS Studio + obs-websocket 5 | user-installed; 33.0.3 at the spec survey; rpcVersion 1 | obs-websocket `protocol.md` and source (§1.2) | L2, L4 |
| FFmpeg / ffprobe | user-installed; `n9.1` at the survey | ffmpeg.html, `fftools/ffmpeg.c` at n9.1 (§1.2) | L2 (`ffprobe`, analysis decode), L3 |
| REAPER, Carla | not installed; examined by documentation (and Carla by source) only | the URLs `hosting.md` cites, recorded with versions in P1-24 | FR-084 |

There is no npm package, no `package.json`, and no model, speech or MCP library (FR-081, FR-082). The OBS client is
about 150 lines on the global `WebSocket`. A package for it is not justified.

---

## 6. Safety design

- **Plugins load only from the build tree, by explicit path.** `--module build/windows-x64-release/VST3/Release/
  Profundum.vst3` is in every step file. `checkModulePath` refuses the three system folders after resolving junctions
  and links (§3.2.4). Nothing scans a folder.
- **The refusal tests never name the user's real folders.** SC-005's cases run the spike with `LOCALAPPDATA`,
  `CommonProgramFiles` and `CommonProgramFiles(x86)` set to `fs.mkdtemp` directories holding the stub layout
  `...\Programs\Common\VST3\Stub.vst3` and `...\VST3\Stub.vst3`, plus a junction (`mklink /J` through
  `fs.symlinkSync(target, path, 'junction')`) inside the temp directory. A regression therefore finds only a stub, and
  `Module::create` would fail on it anyway.
- **Settings redirected.** Every spike start goes through `makeLaunchEnv`. `APPDATA` is a fresh, empty directory inside
  a `mkdtemp` probe root that holds the marker beside it (PD10), seeded with `update_state.json` in every window run
  except the dedicated opening (FR-046). The spike lists it (PD16) and deletes the probe root at exit when the marker is
  there. The launcher then checks it is gone (SC-017) and deletes it itself after a kill. The remembered zoom (`ui_state.json`, `editor_zoom.h:6-8`) therefore never touches the user's file, and
  P1-13 lists the real one before and after.
- **Never written:** the three system VST3 folders, `%PROGRAMDATA%\Krate Audio`, the real `%APPDATA%\Krate Audio`,
  `%USERPROFILE%\Documents\Krate Audio`. The user preset directory is created by **any**
  `PresetManager::getUserPresetDirectory()` call when it is absent (`preset_manager.cpp:597-605`,
  `preset_paths.cpp:82-95`): save (`:324`) and import (`:577`), and also a preset scan (`:127`), which the editor's
  preset browser runs when it opens (`preset_browser_view.cpp:93-114`, `:585-588`). FR-013's parenthesis names only the
  import path; this plan corrects the reason, not the requirement. So: the spike calls no preset save or import, and
  **the preset browser is never opened** in any window session. The spike has no method that opens it (it sends no
  input), and the L1, L2 and L4 instructions tell the user not to open it (the L2 `COptionMenu` is a parameter menu, not
  the browser's header button, §10). On this box `Documents\Krate Audio\Profundum` already exists (listed 2026-12-13), so a scan would be a no-op today; the rule
  keeps the guarantee from resting on that. Each run records the before and after listings with the three-outcome
  comparison (FR-013), and the `Documents\Krate Audio` listing is the proof.
- **Where files are written:** text records under `specs/krate-demo/probes/records/`; media under
  `F:/tmp/krate-demo-probes/`; spike temporaries in the redirected `APPDATA`; the build in `build/krate-demo-probes`;
  the OBS record directory under `F:/tmp/krate-demo-probes/`, restored afterwards.
- **Stopping the host and its notes.** `stop` runs FR-015's six steps, with note offs first. Every client call has a
  timeout, and on a timeout the client kills the spike (`subprocess.kill`, forceful on Windows) and records the run
  failed. There is no audio device, so a kill silences everything (D4). The simulated crash is `TerminateProcess` under
  `SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX)`: no dialog, no WER.
- **No MessageBox.** The spike never calls `IPlatform::kill` (PD4).
- **No window and no person in an agent run.** Headless mode creates only the message-only window, which is invisible
  and has no z-order (PD5). `run-headless.mjs` refuses a step file with `"mode":"window"` or with a `pause` step, before
  any spawn, and its `prompt` throws (§3.4).
- **Network:** `127.0.0.1` only, for the socket and the OBS websocket. No outbound call. The plugin's update check is
  suppressed by the seed in window runs and recorded once (FR-045).
- **OBS:** only the `krate-demo-probe` profile, collection, scene and input are created. The user's current profile and
  collection are restored by switching back; their record directory and video settings are never written, since every
  setting request runs only inside the probe profile (§3.6), and they are re-read to prove it. The password stays in the
  environment (DS8).
- **Never in a test or an agent run:** a plugin bundle build, a desktop window, OBS, FFmpeg recording, L5 timings, CI.
  WSL is not used in this phase (T-PORT was dropped by the user's ruling, §13).
- **Load:** the build is capped at `-m:2`. Headless jobs are capped at 4 concurrent (PD13). Timings come only from L5.

---

## 7. Test plan

Phase 1 adds **no C++ test executable** (the spike is a probe, DS3), so `tools/run-gate.js` has nothing to shard and
`affected-tests.js`, `tidy-changed-files.js` and `header-consumers.js` stay as they are (spec non-goals). The
orchestrator lane in the roadmap sense (eslint, tsc, vitest) starts in Phase 4. Here the agent lanes are:

- **Tooling lane (agent):** `node --test "apps/krate-demo/probes/{checks,analysis,driver,capture}/*.test.mjs"` (quoted
  globs, one command, the Node runner runs files in parallel); the four checks; `git` checks; the local configure
  comparison.
- **Native lane (agent):** the probe-tree configure and build plus `check-build-warnings.js`.
- **Headless probe lane (agent):** `node apps/krate-demo/probes/driver/run-headless.mjs --jobs 4`.
- **Lanes that need the user:** L0 to L5 and CI (§9).

Failing test first: each analysis, driver, launcher and check module gets its `*.test.mjs` with known-answer cases
before its implementation (SC-002, SC-003, SC-004, SC-007, SC-031). The spike has no unit tests. Its behaviour is
judged by the probe records against the SC bars.

| FR / SC | Test or evidence | Name / assertion | Lane |
|---|---|---|---|
| FR-001, FR-002, FR-003, FR-009, SC-001 | native build | configure + build commands of §3.1; `check-build-warnings.js` exit 0 on `build-spike-clean.log`, the `--clean-first` build run after the last source change (§3.1); on the same log, `grep -E "(Iterum\|Disrumpo\|Ruinae\|Innexus\|Gradus\|Membrum\|Seraphis\|Vorago\|Profundum)\.vcxproj\|KrateDSP\|KratePluginsShared"` on the log finds nothing; `grep VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=ON build/windows-x64-release/CMakeCache.txt` finds nothing | native |
| SC-030 (local) | tooling | configure the scratch trees `F:/tmp/krate-demo-probes/cfg-base` (in a `git worktree` of `35e99b85`, outside the repo dir) and `cfg-head` with the preset's generator and defaults, configure only. Assert: no `krate_demo_host_spike.vcxproj` under `cfg-head`; `VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=OFF` in its cache; the full sorted lists of cache-variable names of the two trees, unfiltered, differ by that entry only (names do not depend on the tree path, so no entry is dropped from the comparison; a new variable whose value is a path still counts). Both trees and the worktree are deleted afterwards. | tooling (two configures, run one after the other, no build) |
| SC-030 (CI) | `ci.yml` `build-windows` (:468), `build-macos` (:813), `build-linux` (:1340) | green; "Configure CMake" / "Build All Targets" logs have no `krate_demo_host_spike`; "Compiler warning check" passes | CI, PENDING-CI |
| FR-004 | §11 | the ODR search table | plan (done) |
| FR-005, FR-030 (no plugin code), SC-007 | `checks/spike-isolation.test.mjs` | one positive and one negative case per pattern of §3.8; the real tree scans clean | tooling |
| FR-014, SC-002 | `checks/no-input-injection.test.mjs` | one caught case per forbidden pattern (FR-014's list), and a clean case for `PostMessage(hwnd, WM_APP + 1, ...)`; one fixture with a forbidden import in a file under `specs/krate-demo-phase1/evidence/` → caught (the second scan root, §3.8); the real tree, both roots, every lane script included, scans clean | tooling |
| FR-082, SC-007 | `checks/no-ai-no-network.test.mjs` | one case per name, URL and bind pattern; a doc URL inside a comment passes; `127.0.0.1` passes; one fixture with a non-local URL in a lane script under `specs/krate-demo-phase1/evidence/` → caught; the real tree, both roots, scans clean | tooling |
| FR-072, SC-004, SC-027 | `checks/check-records.test.mjs` | one passing fixture (all nine rules of §3.8 met) and these failing fixtures, each failing for its own reason only: **rule 1** (a) P1-17 missing, (b) an entry without `**Environment:**`; **rule 2** (c) an Environment without `class ID:` (FR-006 sub-field); **rule 3** (d) an uncited Option A cell, (e) an Option A cell reading "not verified", (f) an Option A cell citing `plugins/nope/missing.cpp:12` (a file that does not exist), while (g) one citing an existing repo `file:line` passes; **rule 4** (h) no `Option B: REAPER` column, (i) no `Option B: Carla` column, (j) an Option B "not verified" with no reason, (k) an Option B "not verified: too short" (under 3 words), (l) a REAPER Parameter automation cell with no URL; **rule 5** (m) an in-process extension cell with no URL, (n) one reading "not verified"; **rule 6** (o) a Q1 verdict "probably held", (p) "open for the user" with no mechanism, (q) "open for the user" with a mechanism and no URL; **rule 7** (r) an uncited sentence-ending line in P1-09, (s) the same in P1-16 (SC-027); **rule 8** (t) a P1-02 figure marked "provisional", (u) a P1-20 figure marked "provisional", (v) a P1-20 Records field naming a path outside `records/L5/`; **rule 9** (w) R14 absent from `hosting.md`, (x) R3 present with no `P1-NN`, (y) the Q12 ruling present with no `P1-NN`. Then `check-records.mjs` on the finished records exits 0 | tooling (after the lanes) |
| FR-073, SC-003 | `analysis/level.test.mjs` | sine at -20 dBFS → `rmsDb` within 0.01 dB; onset at sample 4800 found exactly; silence reference with a lone 1e-38 sample before the onset ignored; null depth of x vs x + noise at -70 dB → 70 ± 1 dB | tooling |
| | `analysis/render-pair.test.mjs` | identical-before / different-after pair → pass; a pair that differs before → fail; the passing pair again with the two renders' bases differing by 7 × 256 samples (each WAV padded by its own base) → still pass, with both bases in the result (PD15); `alignedNullDb` of a signal against itself shifted by a known base difference → `">= 300"` | tooling |
| | `analysis/image-pair.test.mjs` | change in rect + clean no-change → pass; change only outside rect → fail; no-change pair with differences → inconclusive | tooling |
| | `analysis/frames.test.mjs` | synthetic sequence, Gaussian noise of known σ, one step at frame 137 → 137 exactly; noise only → none; known repeat count → that count; `contentShares` on a synthetic sequence of 10 frames with 3 all-black, 2 uniform grey and 5 textured → black 3, uniform 5 (black frames are uniform too), and with a `rect` that covers only a textured region → 0 / 0 | tooling |
| | `analysis/clock.test.mjs` | known offset, known round trips → offset within half the smallest RTT, bound exactly half, index of the smallest | tooling |
| | `analysis/{wav,rect,png,image}.test.mjs` | WAV round trip of float frames, truncated header detected; rect arithmetic of §1.1 for the five controls; PNG decodes with `zlib.inflateSync` and CRC check; BMP top-down / bottom-up | tooling |
| FR-007, FR-008, FR-012, FR-046, SC-031 | `driver/probe-driver.test.mjs`, `driver/launch-env.test.mjs` | three untimed steps + two timed entries → three live calls in order + one `upload_schedule` with the stated offsets (fake transport); `pause` waits for the prompt stub; unknown method refused before any call; with `allowPause: false` a step file with a `pause` step, and one with `"mode":"window"`, are refused before any call, and the fake transport records zero calls; `startDelaySamples` 48000 (not a multiple of 256) refused; `makeLaunchEnv` gives an `APPDATA` directory that exists and has no entries, inside a probe root whose only other entry is the marker (PD10); `snapshotAppData` right after seeding gives the seed's SHA-256 equal to `makeLaunchEnv`'s `seedSha256`, and gives `'absent'` for `ui_state.json`; after the test writes a `ui_state.json` it gives that file's size and SHA-256; unseeded, both are `'absent'`; seeded file is exactly `{"last_check_epoch":N}` with N within 2 s of a mocked now at `<APPDATA>\Krate Audio\Profundum\update_state.json`; unseeded writes nothing; `compareListings` three outcomes | tooling |
| FR-050, FR-052 helpers | `capture/obs-client.test.mjs`, `capture/ffmpeg-progress.test.mjs` | `authString` against a hand-computed vector; `encodeWindowField("a#b:c") === "a#22b#3Ac"`; progress parser on a captured block sample | tooling |
| FR-010, FR-011, SC-005 | headless | `run-headless` refusal job: 3 roots + upper case + forward slashes + `..` + junction → exit 3, FR-011 message, no `Module::create` line; outputs quoted in P1-01 | headless (agent) |
| FR-006, FR-020, FR-043, SC-010 (load) | `p1-01-load.json` | load time, the setup calls with result and thread, module size and mtime, class version | headless |
| FR-022, FR-023, SC-010 (blocks, context) | `p1-02-pacing.json` (60 s) | every block processed; WAV frames = blocks × 256 exactly; context dumps of block 0 and the last; lateness provisional | headless; figures L5 |
| FR-030, FR-032, FR-033, FR-021, FR-031 check 6, SC-010 (readback) | `p1-03-param-path.json` | both orders; handler calls none for host sets; readback within 1e-6 for 100, 1, 105; VoiceMode exactly 0 / 1; output parameter changes listed; R9 representation; `thread_check` once for each of MacroWeight (100), VoiceMode (1) and MorphPosition (105): `before` = old value, `after` = new value within 1e-6, `carryingBlock` logged, every controller call on the UI thread (check 6 for all four covered controls; the read-out shares 105) | headless |
| FR-031 check 2, SC-010, SC-011 (sound) | `p1-04-render-pair-{macro,voice,morph}.json` | each run anchored at sample 96000 (PD15); `judgeRenderPair` on schedule-relative samples with each run's recorded `baseSample`, post < 20 dB, pre ≥ 60 dB per parameter (MacroWeight 0.5 → 1.0 with note 36 held; VoiceMode 0 → 1 then note 43 50 ms later, 36 held; MorphPosition 0 → 1 after `Morph Span` loaded, PD14) | headless (6 spikes, parallel) |
| FR-036, FR-037, SC-010 (MIDI), SC-012, SC-013 | `p1-07-midi.json` ×2 | Amp Attack 420 to 0 first; spacing from `get_tail_samples`; both runs anchored at sample 96000 (PD15); onsets within 10 ms (480 samples) of their scheduled sample, and equal in both runs as schedule-relative samples (`onset - baseSample`; with equal anchors the absolute samples are equal too, and both are recorded); rise ≥ 40 dB over the floor; `alignedNullDb` between runs; stop steps quoted | headless |
| FR-041, FR-042, FR-040, FR-043, SC-014 | `p1-10-presets.json`, `p1-11-reset.json`, `p1-12-q15.json` | `loadPreset` true for both presets, its component `setState` and controller `setComponentState` observed through forwarding proxies (`plugin_session.cpp`), live `get_parameter` equal to the fresh readback; Membrum preset → false; three reset routes with time, state equality and 2 s `alignedNullDb` vs a fresh instance (fresh reference and `recreate` anchored at 96000; `setState` and preset routes relative, both bases recorded, PD15); 1001 to "B" and back with readback and handler calls | headless |
| FR-007, SC-032 | `p1-32-schedule.json` | three notes + 20 MorphPosition changes in one upload; scheduled = applied for every entry; no live `set_parameter` / `note` between first and last entry | headless |
| FR-033 (ramp forms) | `p1-06-ramp.json` | one upload: four MorphPosition points 64 samples apart in one block (each at its own offset) and four MacroWeight points one per block; scheduled = applied; controller half at each ramp's last value | headless |
| FR-060 to FR-064, SC-015, SC-016, SC-017 | `ipc-probe.mjs --mode functional/stdout/containment/version` | 8 × 10,000 with lost = duplicated = malformed = 0; threads answering; non-protocol stdout bytes; crash exit code `0xC0DE0001`, client alive, log kept, no new dump file; listings identical or inconclusive | headless |
| FR-031 checks 1, 3 to 5, check 6 controller half in the window, FR-034, FR-040 UI, FR-041 UI, FR-044, FR-045, FR-047, SC-011, SC-020, SC-021, SC-033, SC-034 | L1 | `lane-l1-window-roundtrip.js`; SC-034 and FR-044 / SC-021 from the three `APPDATA` readings of §3.4 (seed SHA-256 reading 1 = reading 3; `ui_state.json` in readings 2 and 3; P1-23's `update_state.json` in readings 2 and 3 of Session B) | L1 |
| FR-035, FR-050, FR-051, FR-054, FR-055, SC-022 | L2 | `lane-l2-obs-capture.js` | L2 |
| FR-008, FR-052, SC-023 | L3 | `lane-l3-ffmpeg-capture.js`: `clock_sync` ×50 first; `contentShares` and the user's six-frame answer (§3.6) | L3 |
| FR-056, SC-024 | L4 | `lane-l4-unattended.js`: completion, WAV, frame counts and `contentShares` recorded unattended; the six-frame answer per run asked after the runs (§3.6) | L4 |
| SC-029 | L5 | `lane-l5-timing.js` | L5 |
| SC-025 | L0 | `lane-l0-profundum-bundle.js` (only if the bundle is absent; it is present now, 5,228,544 bytes, 2026-12-13 13:42) | L0 |
| FR-025, FR-053, FR-070, FR-071, FR-083, FR-084, SC-026, SC-027, SC-028 | records | `results.md`, `hosting.md`, then `check-records.mjs` exit 0 | agent, after the lanes |
| FR-080, FR-081, SC-006 | tooling | `git diff --name-only 35e99b85` and `git status --porcelain --untracked-files=all` filtered for `plugins/`, `dsp/`, `tests/`, `extern/`, and for `package.json`, `package-lock.json`, `tsconfig.json`, `node_modules` under `apps/krate-demo/` → empty | tooling |

**macOS / Linux.** The only cross-OS claim is SC-030 (the root edit changes no default build). It closes PENDING-CI on
`build-macos` and `build-linux` as above. Everything else is Windows-only by Q3 and DS1.

---

## 8. Build integration

- **package.json scripts:** none. FR-081 forbids a `package.json`. Phase 4 scaffolds the orchestrator.
- **CMake:** the root option and guarded `add_subdirectory` (§3.1); the spike's own `CMakeLists.txt`. The fixture
  plugin does not exist in this phase (Phase 3).
- **CI:** no workflow change. `.github/workflows/demo-ci.yml` is Phase 4's. `ci.yml` already reacts to `CMakeLists.txt`
  (spec, `ci.yml:3-21`) and proves SC-030.
- **clang-tidy:** no target is added to `tools/run-clang-tidy.ps1` / `.sh` (DS3). The spike's Visual Studio tree has
  no compile database, and the repo's tidy scripts read `build/windows-ninja`.
- **Scan roots:** `tools/affected-tests.js:46`, `tools/tidy-changed-files.js:38` and `tools/header-consumers.js:45`
  are unchanged. The first C++ test executable under `apps/krate-demo/` (Phase 3 or 5) extends them. As §1.1 shows,
  neither the root edit nor the spike's CMake file seeds any existing test.
- **Gate lanes run:** tooling, native (build only), headless probes. No `run-gate.js` run, because no test executable
  is reached. No plugin lane.

---

## 9. Plugin-side changes

**None** (FR-080). No file under `plugins/`, `dsp/`, `tests/` or `extern/` changes. Therefore:
- no `editor.uidesc` change, so no XSLT transform;
- the editor-baseline, state-path, audio-thread-allocation, block-rate-probe and option-menu-popup lints are not
  affected, since they walk `plugins/` (CLAUDE.md);
- the default look cannot change, so there is no screenshots lane;
- no pluginval.

---

## 10. Lanes that need the user

Each lane has an entry in `specs/krate-demo-phase1/evidence/lanes.md` (FR-074). The main loop runs it only after
asking. Every lane takes the FR-013 listings before and after, redirects `APPDATA`, seeds the update check (except
L1's dedicated opening), ends every window step file with a `snapshot` step right before `stop` (PD16, §3.4), never
opens the preset browser (§6), drives the spike only through the driver, and writes records under
`specs/krate-demo/probes/records/` and media under `F:/tmp/krate-demo-probes/`.

| Lane | The user first | Script and what it runs | Record |
|---|---|---|---|
| **L0** Profundum bundle (only if absent) | Unloads Profundum from every host and confirms. | `lane-l0-profundum-bundle.js`: `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target Profundum -- -m:2 /nr:false`, log `F:/tmp/krate-demo-probes/l0-build.log`, then `node tools/check-build-warnings.js` on it | `evidence/records/l0-profundum-bundle.md` |
| **L1** Window round trip (about 5 min) | Keeps the machine free and the pointer off the editor until asked. Never opens the preset browser (§6). Answers each check-4 question. Drags MacroWeight once when asked. Closes the editor once when asked. | `lane-l1-window-roundtrip.js`. Session A (`l1-window-roundtrip.json`, seeded), in the FR-031 L1 order: no-change pair + change + after capture for VoiceMode, MacroWeight, MorphIndicatorSlider, read-out; 1001 to B and back (FR-040 UI); Bedrock and Morph Span presets (FR-041 UI); the drag (check 5); `content_scale` 1.0 then 2.0; `editor_close` and a readback after it; the `snapshot` step; `stop`. (FR-031 check 6's `thread_check` for 100, 1 and 105 runs headless in `p1-03-param-path.json`, §3.4, so it needs no window time.) Session B (`l1-dedicated-opening.json`): fresh `APPDATA`, unseeded, open, wait 10 s, capture, `snapshot`, `stop`; `update_state.json` and `ui_state.json` are read from the `snapshot` and from the `stop` reply's `appDataListing` (PD16). Session C (`l1-window-stdio.json` via `ipc-probe.mjs --mode stdout --window`, seeded). | P1-04, P1-06 (gesture), P1-10 / P1-12 / P1-13 UI parts, P1-21 (window count), P1-23; `evidence/records/l1.md` |
| **L2** OBS capture (about 4 min) | Installs OBS (33.0.3 or newer) or chooses a portable install. Enables the websocket on 4455. Sets `KRATE_DEMO_OBS_PASSWORD` in the lane's shell. Installs FFmpeg first (for `ffprobe`). Starts OBS when the script says (the not-running case runs first). Opens one parameter `COptionMenu` and hovers one control when asked; never opens the preset browser (§6). | `lane-l2-obs-capture.js`: spike in window mode (seeded), `clock_sync` ×50, `obs-probe.mjs`, the `l2-l3-change-series.json` schedule (one note held, 20 MorphPosition changes 2 s apart, ≥ 60 s, plus a ≥ 2 s no-change interval), then the analysis (`video.mjs`, `frames.mjs`, `clock.mjs`) | P1-05, P1-14, P1-17, P1-18; `evidence/records/l2.md` |
| **L3** FFmpeg capture (about 2 min) | Installs FFmpeg (`n9.1` or newer) on `PATH` or sets `KRATE_DEMO_FFMPEG`. | `lane-l3-ffmpeg-capture.js`: spike in window mode (seeded), `clock_sync` ×50 (FR-008: the identical-frame share of the FR-035 change series places spike-logged change times on the video's Node-clock timeline, so L3 subtracts across clock domains; P1-15 records the offset, exchange count, smallest round trip and bound), the same change series, `ffmpeg-probe.mjs`, analysis (`contentShares`, then the user's six-frame answer, §3.6) | P1-15; `evidence/records/l3.md` |
| **L4** Unattended and locked (about 6 min) | Starts the script and leaves; never opens the preset browser (§6). For run 2, locks the workstation (Win+L) when the script says so. Returns after the printed time, then answers the six-frame question per run. | `lane-l4-unattended.js`: the L2 setup twice (each with its own `clock_sync` ×50), with no prompts while a run is in progress; records the first three FR-056 outcomes and `contentShares` per run unattended; after both runs are recorded, asks the six-frame question per run for the fourth outcome (§3.6) | P1-19; `evidence/records/l4.md` |
| **L5** Timing, alone (about 4 min) | Confirms no build, gate, agent lane or heavy program is running, and leaves the machine idle. | `lane-l5-timing.js`: records `tasklist`, waits 20 s to settle (the repo's `run-cpu-tests.js` practice), headless `p1-02-pacing.json` (60 s), then `ipc-probe.mjs --mode timing` | P1-02 lateness, P1-20 times under `records/L5/`; `evidence/records/l5.md` |
| **CI** | Pushes a pull request to `main`. | `ci.yml` jobs `build-windows`, `build-macos`, `build-linux` | job logs quoted in compliance (SC-030) |

Not needed in this phase: pluginval and `gen-screenshots.js` (no plugin change), an authoring trial and voice files
(no format yet), the CPU lane (no timing test case), clang-tidy (DS3), a WSL build (Windows-only spike).

---

## 11. ODR search (FR-004)

Command, run 2026-12-13 from the repo root, once per name:
`grep -rlE "(class|struct|using) <Name>\b" dsp plugins tools tests apps extern/vst3sdk/public.sdk extern/vst3sdk/pluginterfaces extern/vst3sdk/base extern/vst3sdk/vstgui4/vstgui/lib --include=*.h --include=*.hpp --include=*.cpp`

| Name (namespace `KrateDemo::Probe`) | Result |
|---|---|
| `SpikeApp`, `SpikeOptions`, `SpikePlugProvider`, `SpikeHostApplication`, `SpikeWindowController`, `LoggingConnectionProxy`, `LoggingComponentHandler`, `PluginSession`, `ProcessLoop`, `SpscQueue`, `TimedEntry`, `TimedSchedule`, `ProbeParamPoint`, `ProbeNoteEvent`, `AudioRecord`, `WavWriter`, `ThreadLog`, `UiDispatcher`, `RpcServer`, `StdioChannel`, `SocketChannel`, `StdoutGuard`, `ClientCapture`, `PathVerdict` | none found |
| `ScheduleEntry` | **exists** in `dsp/tests/unit/systems/profundum_core_excitation_test.cpp`, so it is **not used**; the spike uses `TimedEntry` |
| `CaptureResult`, `ModuleLoadError`, `RpcError`, `Reply`, `ExitCode`, `SpikeContext`, `ScaleCall`, `BlockTiming` (namespace scope); `Sha256`, `GdiCapture`, `MethodState`, `PresetLoadComponentProxy`, `PresetLoadControllerProxy` (unnamed namespace of their `.cpp`); `SetupCall`, `LoadResult`, `PresetResult`, `Call`, `Stats`, `AppliedPoint`, `HoldResult`, `On`, `Method`, `Tagged`, `State`, `Op`, `PerformEditSink`, `Handler` (nested in a spike class), `PI` (a function-local alias) | none found for all but `Call`, `Stats`, `State` and `Handler` (re-run 2026-12-13 with `enum` and `enum class` added to the pattern) |
| `Channel` (namespace scope) | found only as other names: nested `struct Channel` in `dsp/include/krate/dsp/processors/harmonic_fold.h:309`, `rectifier.h:218`, `dsp/include/krate/dsp/systems/bass_character_stage.h:1318`, `shape_morph.h:399`, and `using Channel` in `extern/vst3sdk/public.sdk/source/vst/utility/mpeprocessor.h:30` and `ump.h:71`; none in `KrateDemo::Probe`, so no clash |
| `Mode`, `Transport` (namespace-scope enums) | found only nested or in other namespaces (`Mode`: 9 files, e.g. `dsp/include/krate/dsp/primitives/sample_rate_reducer.h:76`, `tools/membrum-fit/src/types.h:57`; `Transport`: `tests/test_helpers/block_rate_probe.h:187`, nested); none in `KrateDemo::Probe`, so no clash |
| `EditorSession` (namespace scope) | found as `class EditorSession` in the unnamed namespace of `plugins/vorago/tests/unit/controller/editor_layout_test.cpp:651` (another binary, internal linkage); not in `KrateDemo::Probe`, so no clash |
| `Call`, `Stats`, `State`, `Handler` (nested only) | found as other nested or file-local types (`Handler`: 4 files; `Call`: `plugins/disrumpo/tests/unit/controller/node_proxy_wiring_test.cpp:49` and two aliases in `dsp/tests/unit/systems/profundum_note_behaviour_test.cpp`; `Stats`: 4 test files; `State`: 16 files); the spike's are members of its own classes, so no clash |

The namespace `KrateDemo` appears in no file outside `apps/krate-demo/probes/` (`grep -rl "namespace KrateDemo"` over the same roots: 0 files), so a spike name can only clash inside the spike. The full list above is every `class`, `struct`, `enum` and `using` alias declared under `apps/krate-demo/probes/host-spike/src/` (grep of the same pattern there, 2026-12-13). `SpikeHostApplication` is reserved in case the spike needs to subclass `HostApplication`. The plan uses
`HostApplication` as it is.

---

## 12. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | Profundum's 50 ms processor→controller timer and the VSTGUI timers need the UI message loop. A blocked UI thread stalls them. | No UI-thread closure blocks except `thread_check`'s bounded hold (one block, logged). Long work (recreate, preset) is timed and logged. |
| R2 | `PW_RENDERFULLCONTENT` is in the SDK header but not in the `PrintWindow` docs. It may return a black image for the DirectComposition child. | The spike refuses uniform captures (-32016). L1's first step is one capture judged by the user ("does this image show the editor?"). If it fails, the lane stops, and the plan's fallback (Windows Graphics Capture, `CreateForWindow`, §1.2) is implemented before L1 is re-run. That is a recorded deviation, not a silent swap. |
| R3 | FFmpeg `gdigrab title=` reads the window DC through GDI and may show the editor black (PD6). | That is a measured outcome FR-052 asks for ("not black"), decided by `contentShares` and the user's six-frame answer (§3.6). P1-15 records it, and FR-083's Q12 comparison uses it. The probe is not changed to hide it. |
| R4 | `GetFinalPathNameByHandleW` fails on a stub without access rights, or on an unmounted volume. | On failure the guard uses the `GetFullPathNameW` form and logs `resolution: lexical`. SC-005's junction case would then fail visibly, which is the intent. |
| R5 | A GUI-subsystem process started with pipes: the CRT may not bind fd 1 to the pipe, so stray writes vanish instead of polluting. | FR-061 records the subsystem and whether pipes worked. The protocol uses the Win32 handles directly. The stray file (guard on) and the client's count (guard off) are both recorded. |
| R6 | Concurrent headless jobs inflate provisional times and may make a WAV ring overflow under load. | Functional bars use the sample clock. A ring overflow fails the run loudly (§3.2.5). `--jobs 1` re-runs a failed job alone before it is called a defect. |
| R7 | The real `%APPDATA%` is touched if a spike is started by hand. | The marker refusal (PD10): exit 6 before anything loads, and no deletion without the marker. |
| R8 | `tools/clean-test-output.js` clears all of `F:\tmp` and would delete the media. | Records hold path, size and SHA-256, so a deleted media file is detectable. Lane scripts warn not to run it during the phase. Text records live in the repo. |
| R9 | OBS leaves the `krate-demo-probe` scene collection behind (no remove request). | Named in the record and in the lane's closing message. The portable-install option is offered in `lanes.md` (DS8). |
| R10 | The commit gate's portability check would block the user's commit of Win32 TUs. | PD12's `#if defined(_WIN32)` guards: every TU is empty under GCC. |
| R11 | The probe tree's first configure runs every FetchContent (Catch2, Highway, pffft, nlohmann, Eigen) and costs several minutes. | One-time cost, recorded with its wall clock in the native-lane log. The tree is kept for re-builds and deleted at phase close only if the user asks. |
| R12 | Profundum's `setState` from the UI thread while the loop runs (`loadPreset`) could race in the plugin. | It is by the plugin's own contract ("`setState` makes no engine call: the next `process()` applies", `plugins/profundum/CLAUDE.md` state section). P1-10 records the thread, and any audible artefact shows in the null depths of P1-11. |
| R13 | Node's exit code for `0xC0DE0001` may be reported signed or unsigned. | `ipc-probe.mjs` compares `(code >>> 0) === 0xC0DE0001` and records the raw value. |

---

## 13. Points decided by the user (plan review, 2026-12-13)

Recorded in the spec's Clarifications, session "plan review".

- **Gate tree.** The build stage runs with `args.build_tree` (`build/krate-demo-probes` and the §3.1 configure
  command), so the workflow's gate builds `krate_demo_host_spike` in the probe tree and checks its warnings. The
  dispatcher lists the spike as the phase's only native target; `test_targets` stays empty.
- **PD12 / T-PORT.** T-PORT is dropped: DS3 holds as written, and the build stage runs with `args.portability:
  false`. PD12's `#if defined(_WIN32)` guards stay, so the commit gate's portability check passes.
- **PD13.** Headless probes run 4 at a time; their timings are provisional.
- **R2 fallback.** Accepted: if `PrintWindow` returns a black or uniform frame of the DirectComposition editor, L1's
  capture switches to Windows Graphics Capture before L1 is re-run.
- **PD3, PD11, SHA-256.** Accepted: the `SpikePlugProvider` subclass, the probe tree's install options OFF, and
  SHA-256 from Windows CNG (`bcrypt`).
- **PD14.** Harmonic/Morph Span.vstpreset for the MorphPosition render pair and as FR-041's second-category preset.
- **FR-036 onsets.** Non-overlapping 1 ms windows from the scheduled sample.
- **FR-051, FR-052 / FR-056, FR-013, PD15.** The readings above are accepted as written; FR-013's wording was fixed
  in the spec (never open the preset browser).
- **Task-list additions** (variant filter, lane `--dry-run`, `run-headless --only`, `checks/scan.test.mjs`): kept.
