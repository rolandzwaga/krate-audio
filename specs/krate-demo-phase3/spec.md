# Feature Specification: Krate Demo Phase 3: VST3 Integration Proof of Concept and Contract v1 Freeze

**Spec slug:** `krate-demo-phase3`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 3 (lines 817-869). Decisions log S1 to S4 and Q1 to Q16 (binding).
Key decisions D1 (line 374), D7 (:380, popups, tooltips and highlights drawn inside the plugin frame, Q12 ruled) and
D10 (:384, the proof-of-concept plugin lives outside `plugins/`). Dependency Graph row "3 | 1, 2" (:2004); Phase 11
needs 3 and 6 (:2011), Phase 12 needs 3, 5, 7, 8, 10, 11 (:2012). Cross-Cutting Constraints (:2126-2199). "Removed or
Moved by Ruling" (:2084-2124). Plan Coverage Matrix (:2209-2308).
**Plan sections read in full** (the Plan Coverage Matrix rows naming Phase 3): `specs/ai_vst_demo_production_system_plan.md`
§8 (lines 493-516); addendum §4 (:1344-1500), §5 and §5.1 to §5.3 (:1502-1559), §6 (:1561-1602), §8 (:1644-1685), §9
(:1687-1726), §14.3 (:1898-1905), §14.4 (:1907-1913), §15 Phase B (:1956-1965), "Proof of Concept Requirement"
(:2021-2023). Read for context: add. §11, §12, §13, §14.1 to §14.6, §16.
**Depends on:** Phase 1 (host spike, probe records, hosting decision) and Phase 2 (Presentation API contract v0), both
complete (commits `a503386c`, `a7bcea25`).
**Probe results read:** `specs/krate-demo/probes/results.md`: layout rules (:3-11, "later phases continue with their own
prefix (`P3-..`)"), P1-03 (every controller call on the UI thread, :73), P1-13 (known editor scale through a redirected
`APPDATA`), P1-15 (FFmpeg 9.1 `gdigrab` saw nothing of the editor; `ddagrab` recorded the editor, the option menu and
the tooltip; the crop to the editor rectangle dropped 2 frames), P1-18 (an OBS window capture misses the native
`TrackPopupMenu` menu and the `WS_POPUP` tooltip; "Phase 3 confirms this"; :607-610), P1-20 (stdio IPC), P1-22 (crash
and hang containment), P1-24 (Q1 "open for the user"). `specs/krate-demo/decisions/hosting.md`: row "Addendum: invoke
the Presentation API" (:29, in-process access to `IEditController`), Q12 overturned toward FFmpeg `ddagrab`
(:198-202), D1 "pending: the user's Q1 decision" (:216).
**Status:** DRAFT, revised after review round 1 (see Review notes); clarifications encoded 2026-12-15 (see
Clarifications). Specification only, no implementation. Krate Demo is a Windows-only application (user ruling
2026-12-15, FR-109), and the Presentation API is optional and Windows-only (user ruling R-OPT 2026-12-15, FR-110 to FR-118).
**Date:** 2026-12-15. Verified against `feat/krate-demo` at `a7bcea25` (working tree clean).

---

## Overview

Phase 3 is the addendum's Phase B, "VST3 Integration Proof of Concept" (add. §15, :1956-1965), together with its
mandatory "Proof of Concept Requirement" (:2021-2023). Before the public C++ contract is committed and rolled out to
real plugins, it must establish, on a minimal plugin:

1. how a custom plugin interface is exposed by the edit controller and discovered and invoked by the host;
2. how requests travel safely between host and plugin;
3. how presentation operations are dispatched to the plugin's UI thread without blocking or interfering with audio;
4. that asynchronous completion, state reporting and the editor create / destroy / recreate lifecycle behave as the v0
   contract states.

Its deliverable is the roadmap's: **a working VST3 host / plugin proof of concept** (roadmap line 829), and its exit is
the contract frozen as **v1** (API 1.0) with every VST3-specific constraint recorded as a `P3-NN` probe entry.

The public API stays transport-independent: the findings shape the adapters, never the contract header, which still
includes no VST3 or VSTGUI header (roadmap line 865).

What exists at the end of the phase:

- `apps/krate-demo/fixture-plugin/`: the fixture plugin `KrateDemoFixture` (two tabs, one popup, one highlightable
  control with one tooltip, two parameters), its implementation of `IPresentationProvider`, and its Catch2 executable
  `krate_demo_fixture_tests`. It never installs anything.
- `plugins/shared/src/presentation/vst3/`: the chosen transport's plugin-side adapter and host-side adapter, plus a C++
  codec between the contract structs and the wire documents. Linked by the fixture, its tests, `shared_tests` and the
  Phase 1 spike; linked by no product plugin.
- The Phase 1 spike (`apps/krate-demo/probes/host-spike/`) gains the host-side adapter and RPC methods that drive the
  Presentation API, so the window lane can exercise it on the desktop.
- `presentation_contract.h`, `presentation-api.md` and the fifteen wire schemas revised and frozen as v1.
- `P3-NN` entries in `specs/krate-demo/probes/results.md` and a checker that reads them.
- Tooling for the first C++ test executable under `apps/krate-demo/` (affected-tests, tidy, header-consumers,
  clang-tidy targets, the CPU lane, the option-menu lint, CI).

---

## Scope

**In scope**

- The fixture plugin and its headless test executable (FR-001 to FR-012).
- The evaluation of the three transport candidates against one check list, with the chosen one and each rejection
  recorded with its reason (FR-013 to FR-019).
- The plugin-side and host-side transport adapters and the wire codec (FR-020 to FR-029).
- The fixture's `IPresentationProvider`: UI dispatcher, published snapshot, operation tracker, events (FR-030 to FR-041).
- Lifecycle, threads, audio isolation, async completion and errors, each proved by a named case (FR-042 to FR-060).
- The popup, tooltip, highlight and capture probe for D7 (FR-061 to FR-066).
- The v1 freeze of the header, the specification and the wire schemas (FR-067 to FR-075).
- The probe entries and their checker (FR-076 to FR-078).
- Tooling, CMake and CI wiring for the new executable (FR-079 to FR-088).
- Added in review: sink re-entry (FR-089, section C), automation during presentation (FR-090, section E), the
  transport's thread rule (FR-091, section C, DS12), and the headless spike check (SC-019).
- Added by the R-OPT ruling of 2026-12-15 (FR-110 to FR-118, SC-025 to SC-029, DS14): the Presentation API is compiled only
  when the root option `KRATE_PRESENTATION_API` is ON (Windows only), with the guards that keep it out of every product build.
- Added by the clarifications of 2026-12-15 (FR-101 to FR-109, section N): the popup and tooltip realisation rule and
  its freeze gate, the probe variant bundle, the transport's operation-name ABI, Lane P in the phase tree, the single
  transport in the fixture, unattended main-loop lanes, and Windows only.

**Non-goals** (roadmap "Does NOT", line 869, and what later phases own)

- No implementation of the contract in Profundum or any product plugin; no product plugin links the new library
  (roadmap line 869; Phase 11).
- No shared helper base class for plugins (roadmap line 869; Phase 17).
- No demo host (`apps/krate-demo/host`, Phase 5): the host side of this phase lives in the Phase 1 spike and in the
  host-side adapter only. `krate_demo_host_tests` against the fixture are Phase 5's.
- No `expand`, `collapse` or `scroll_to` on the fixture; no panel, section, scroll container or region element.
  Phase 17 makes the fixture the complete-vocabulary example.
- No host-side presentation integration, demo file, catalog, validator or authoring pack (Phases 7, 8, 12).
- No recorder adapter or crop decision (Phase 9; hosting.md Q12, :198-202). This phase records the capture finding
  only.
- No demo-file schema exists yet, so no `FORMAT.md` change.
- No parameter and no state byte added to any product plugin; no product `process()` changes.
- No decision on Q1 / D1 (open for the user, hosting.md:216). The phase uses the dedicated Phase 1 spike; nothing in
  it depends on the Q1 outcome.

---

## Existing repo pieces (verified at `a7bcea25`)

| Piece | Where | What this phase uses |
|---|---|---|
| Contract header v0 | `plugins/shared/src/presentation/presentation_contract.h`: status line :2, `kPresentationInterfaceName` :24, `kPresentationInterfaceUuid` :26-27, `kApiVersion{0, 1}` :34, enums :44-80, `PresentationLimits` :215-240, responses :403-429, `IPresentationEventSink` :435-442, `IPresentationProvider` :449-480 (per-method thread comments), helpers `detail` :486 | The fixture implements `IPresentationProvider`; the freeze edits it |
| Contract specification v0 | `specs/krate-demo/contracts/presentation-api.md`: Versioning :70-107 (identifiers "fixed for API major 0 only", :74-76), Threads :448-475 (FR-042, what Phase 3 must prove, :470-475), Lifecycle :528-575, Proved by :827-861 | The FR-0xx rows proved here; the v1 revision |
| Wire schemas | `apps/krate-demo/contracts/presentation/*.schema.json` (15 files, `$id` `urn:krate-demo:presentation:v0:<stem>`), `fixtures/`, `lib/`, `presentation-wire.test.mjs`, Ajv 8.20.0 | The codec is checked against them; the freeze moves them to v1 |
| Contract cases | `plugins/shared/tests/test_presentation_contract.cpp` (e.g. `Presentation_VersionNegotiation` :1014, `Presentation_ContractMatchesWireSchema` :1498); `plugins/shared/tests/CMakeLists.txt`: `shared_tests` :7, source :40, `KRATE_PRESENTATION_WIRE_DIR` :98, `presentation_contract_isolation` OBJECT target :121-131, `catch_discover_tests` :154 | Updated for v1; the isolation target keeps proving no VST3 / VSTGUI include |
| Shared library | `plugins/shared/CMakeLists.txt`: `KratePluginsShared` STATIC :26, nlohmann PRIVATE :115-122 | Not changed: the new library is separate (DS4) |
| Headless editor harness | `tests/test_helpers/editor_lifecycle_harness.h`: `ensureVstguiInitialized` :63, `nativePlatformType` :87, `attached(nullptr, type)` builds the view tree with no platform window (:109-111) | The fixture tests open the editor headless the same way |
| Settings redirect | `tests/test_helpers/scoped_settings_dir.h` (`APPDATA` :22, `XDG_CONFIG_HOME` :26, `ScopedSettingsDirRedirect` :65) | Every fixture test case that opens an editor |
| Catch2 "no assertion" warning | `ConfigData::warnings` (`build/windows-x64-release/_deps/catch2-src/src/catch2/catch_config.hpp:79`), `WarnAbout::NoAssertions` (`.../interfaces/catch_interfaces_config.hpp:29`), Catch2 v3.16.1 | The fixture test executable's own `main` turns it on (SC-002) |
| Settings and preset locations | `%APPDATA%\Krate Audio\{pluginName}` (`plugins/shared/src/platform/preset_paths.h:30`, read at `preset_paths.cpp:57`); presets under `%ProgramData%\Krate Audio\{plugin}` | The SC-001 before / after snapshot |
| Krate editor base | `plugins/shared/src/ui/krate_vst3_editor.h:38` `KrateVST3Editor`; `enableZoom` :44 writes the remembered zoom | The fixture editor derives from it and never calls `enableZoom` |
| Generic option menu use | `plugins/iterum/src/controller/controller.cpp:855-871` (`setupGenericOptionMenu(true)` through `getPlatformFrame()`) | Precedent for the popup probe's case (b) |
| Install helpers | `cmake/KratePlugin.cmake`: `krate_plugin_install_to_system` :370-388 (copies to the user VST3 folder when `VSTWORK_COPY_TO_VST3_FOLDER`), `krate_plugin_install_presets` :407, `krate_plugin_set_warnings` :440 | The fixture calls `krate_plugin_set_warnings` only, never an install helper |
| Root CMake | `CMakeLists.txt`: `ENABLE_ASAN` :141; Catch2 v3.16.1 :438; nlohmann_json v3.12.0 :545-552; `SMTG_CREATE_PLUGIN_LINK OFF` :274; `SMTG_RUN_VST_VALIDATOR OFF` :275; `VSTWORK_BUILD_KRATE_DEMO_PROBES` OFF, WIN32 only, configured "only in its own tree, `build/krate-demo-probes`" :1243-1252 (Phase 1 configures that tree with `-DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF`, `specs/krate-demo-phase1/plan.md:31`, :260-266) | New option `KRATE_PRESENTATION_API` (DS3, DS14); the phase's build tree (DS13) |
| SDK post-build steps | `extern/vst3sdk/cmake/modules/SMTG_AddVST3Library.cmake:198-205`: `smtg_target_run_vst_validator` only `if(SMTG_RUN_VST_VALIDATOR)`, `smtg_target_create_link_to_plugin` only `if(SMTG_CREATE_PLUGIN_LINK)` | The FR-002 configure-time guard |
| Phase 1 spike | `apps/krate-demo/probes/host-spike/` (CMake :1-20 of its file: `krate_demo_spike_sdk_glue`, `krate_demo_host_spike`); `spike_plug_provider.cpp:32-40` `LoggingConnectionProxy` over `ConnectionProxy`; `rpc_methods.cpp` (editor open / close, steps; `requireWindowMode` :380-384 refuses editor methods in `--mode headless`); module path guard refusing system VST3 folders (P1-01 `sc005-refusals`, run as `--mode headless --transport stdio`, results.md:18-23) | Gains the host-side adapter and presentation RPC methods (FR-027) |
| Probe records checker | `apps/krate-demo/probes/checks/check-records.mjs`: entry ids P1-01..P1-25 :33, `P1_RE` :43, `isPending` :51, heading regex :73, rule 1 fails on any pending field :171-182 | Extended to `P3-NN` with a registered-pending contract (FR-078) |
| Test-reach tools | `tools/affected-tests.js:46` and `tools/tidy-changed-files.js:38` `SCAN_ROOTS = ['dsp','plugins','tests','tools/membrum-fit']` (self-tests: affected :567-714, tidy :162-191); `tools/header-consumers.js` (git status roots :30, path filter `^(dsp|plugins|tests)\/` :45, `area()` :48-50 maps every path outside `plugins/<p>/` to `shared` and drops cross-area includes :61, no self-test) | Extended to the fixture (FR-079 to FR-081) |
| clang-tidy targets | `tools/run-clang-tidy.ps1:84` `ValidateSet` | New target `krate-demo` (FR-082) |
| CPU lane | `tools/run-cpu-tests.js`: `BIN` fixed to `build/windows-x64-release/bin/Release` :64, `DEFAULT_TARGETS` :65-70 (fixed list); stale or missing executables fail, `--check` reports them and runs nothing (:50-57); on Windows every suite runs through `tools/pin-perf-cores.ps1` (:28-35, :204-207) | Gains `krate_demo_fixture_tests` (FR-083); lane T (SC-008) |
| Option-menu lint | `tools/lint-option-menu-popup.js` scans `plugins/*/src` only (:20, :35) | Extended to the fixture's `src/` (FR-084) |
| Audio-thread lint | `tools/lint-audio-thread-allocations.js:45` `NOT_AUDIO_DIR` excludes only `plugins/*/src/{controller,ui,preset,update}`, so `plugins/shared/src/presentation/` is scanned as audio-capable | Must stay green with no new baseline entry (FR-085) |
| CI | `.github/workflows/ci.yml`: path filters include `apps/krate-demo/contracts/presentation/**` (:10, :21); build job `build-windows` :471, configure :552, `TARGETS` :559-596; test manifest built per changed area and only `build/bin/*_tests.exe` uploaded (:668-690); test job `test-windows` :1666 | Wiring for the fixture (FR-086); no `demo-ci.yml` exists (Phase 4 creates it) |
| Phase workflow | `.claude/workflows/krate-demo-phase.js`: one build tree per phase, `args.build_tree {dir, configure}` (:594-599, default `build/windows-x64-release`), `PERF_FILTER` :592, native lane :650-690 (`-m:2 /nr:false`, `run-gate.js --share 4`, lints, `lint-odr`, changed-file clang-tidy); `USER_LANES` names "the CPU lane" (:419); the implementer may never run `tools/run-cpu-tests.js` (:708); `pending-lane` covers "the CPU lane" (:366) | The phase's own gate (DS13); native targets named in the plan |

VST3 SDK facts used (vendored, `extern/vst3sdk/`):

| Fact | Where |
|---|---|
| `FUnknown::queryInterface`; `kNoInterface`; `kResultOk` / `kResultTrue` / `kResultFalse` | `pluginterfaces/base/funknown.h:384`, :165, :166-168 |
| `DECLARE_CLASS_IID` / `DEF_CLASS_IID`; `INLINE_UID` byte order differs under `COM_COMPATIBLE` | `funknown.h:69`, :73, :77; :36 vs :49 |
| `IMessage`, `IConnectionPoint`; `connect` `[UI-thread & Initialized]`, `disconnect` / `notify` `[UI-thread & Connected]`; "some hosts will place a proxy object between the components" | `pluginterfaces/vst/ivstmessage.h:40`, :73, :78-79, :82-87, :69-70 |
| `IAttributeList::setBinary` / `getBinary` | `pluginterfaces/vst/ivstattributes.h:68`, :72 |
| A controller accepts one peer: a second `connect` returns `kResultFalse` | `public.sdk/source/vst/vstcomponentbase.cpp:66-77` |
| The SDK connection proxy discards a message not sent on the thread that created it | `public.sdk/source/vst/hosting/connectionproxy.cpp:71-79` |
| `PlugProvider::connectComponents` puts `ConnectionProxy` objects between component and controller | `public.sdk/source/vst/hosting/plugprovider.cpp:226-237` |
| `IPlugView` (`attached` :149, `removed` :153) exists only between `createView` and its release | `pluginterfaces/gui/iplugview.h:134`; `IEditController::createView` `ivsteditcontroller.h:538` |
| `IEditController` methods are UI-thread calls | `pluginterfaces/vst/ivsteditcontroller.h:468` (and P1-03) |
| `COptionMenu::popup` asks the platform frame for a platform menu with no null check | `vstgui4/vstgui/lib/controls/coptionmenu.cpp:526-540`; overloads with `PopupCallback` `coptionmenu.h:292`, :294 |
| Windows: a generic (in-frame) menu when `setupGenericOptionMenu` set a theme, else the native menu; native menu is `TrackPopupMenu` | `vstgui4/vstgui/lib/platform/win32/win32frame.cpp:526-537`, :620; `win32optionmenu.cpp:81` |
| Platform tooltip and generic option menu switch | `vstgui4/vstgui/lib/platform/iplatformframe.h:45`, :47, :87 |
| `Call::later` runs a callback on a `CVSTGUITimer` (default 10 ms) that it creates with `new CVSTGUITimer` on the calling thread; it is not a cross-thread post | `vstgui4/vstgui/lib/cvstguitimer.h:53-58` |
| The Windows platform timer is `SetTimer(nullptr, 0, ...)` with a `TIMERPROC`, delivered through the message queue of the thread that created it | `vstgui4/vstgui/lib/platform/win32/wintimer.cpp:33-41` |

External tools (version and source confirmed):

| Tool | Version | Source |
|---|---|---|
| FFmpeg (window lane capture) | 9.1 (`ffmpeg version 9.1-full_build-www.gyan.dev`, installed); `ddagrab` options `output_idx`, `draw_mouse`, `framerate`, `video_size`, `offset_x`, `offset_y`, `output_fmt`, `allow_fallback`, `force_fmt`, `dup_frames` | `ffmpeg -h filter=ddagrab` on the installed build; https://ffmpeg.org/ffmpeg-filters.html#ddagrab |
| MSVC AddressSanitizer | `/fsanitize=address` (VS 2019 16.9 and later; incompatible with `/RTC`, incremental linking, edit-and-continue) | https://learn.microsoft.com/en-us/cpp/sanitizers/asan (updated 2026-07-09); root `CMakeLists.txt:141` |
| Catch2 | v3.16.1 | `CMakeLists.txt:438` |
| nlohmann_json | v3.12.0 | `CMakeLists.txt:545-552` |
| Ajv | 8.20.0 | `apps/krate-demo/contracts/presentation/package.json` (Phase 2) |

---

## Decisions taken in this spec (DS9 and the open points ruled by the user, 2026-12-15, see Clarifications)

- **DS1, transport working assumption.** The working assumption is candidate (a), a custom interface on the edit
  controller found through `queryInterface` (`funknown.h:384`). The evidence:
  - (b) `IMessage` cannot carry host requests: the controller has one peer and refuses a second `connect`
    (`vstcomponentbase.cpp:66-77`), and the SDK proxy drops messages sent off its creating thread
    (`connectionproxy.cpp:71-79`);
  - (c) a plug-view interface exists only while an editor exists (`iplugview.h:134`), so the six editor-independent
    operations (presentation-api.md:528-534) would have no route without an editor.
  The evaluation (FR-013 to FR-019) runs before any adapter task. If a P3 check refutes the assumption, the plan is
  revised before the adapter is written.
- **DS2, what crosses the module boundary.** The VST3-facing interface carries the wire documents (UTF-8 JSON, the
  fifteen v1 schemas) and plain `int32` / `char8` / FUnknown types only. No `std::` type crosses the boundary, because
  plugin and host may be built by different compilers and runtimes. Each side converts with one C++ codec
  (`presentation_wire_codec`), checked against the wire fixtures.
- **DS3, build option (superseded by R-OPT, DS14).** The root option is `KRATE_PRESENTATION_API` (default OFF, ON is a
  `FATAL_ERROR` on any OS but Windows), not `VSTWORK_BUILD_KRATE_DEMO`; no option of that name is created. With it ON,
  `apps/krate-demo/fixture-plugin/` is added. The probes keep their own OFF option
  (`VSTWORK_BUILD_KRATE_DEMO_PROBES`), which only the tree `build/krate-demo-probes` sets (FR-103). How Phase 5 adds the
  host is Phase 5's plan; the host is not presentation code and this phase does not decide its option.
- **DS4, library placement.** The transport adapters and codec are one new STATIC library, `krate_presentation_vst3`,
  defined in `plugins/shared/CMakeLists.txt` from `plugins/shared/src/presentation/vst3/` and
  `plugins/shared/src/presentation/presentation_wire_codec.*`. It is not part of `KratePluginsShared`, so no product
  plugin links it. Its tests are `shared_tests` cases tagged `[presentation][vst3]`. The library is built only when
  `KRATE_PRESENTATION_API` is ON (FR-111). It is Windows-only code with no portability requirement (FR-117).
- **DS5, fixture code split.** The fixture's sources (processor, controller, editor, provider) are a static library,
  `krate_demo_fixture_core`, linked by the bundle `KrateDemoFixture` and by `krate_demo_fixture_tests`.
  - Cases that need the module boundary (discovery, version read, factory) load the bundle from the build tree by
    explicit path through `VST3::Hosting::Module`.
  - Lifecycle, async and thread cases create the controller from the core library in-process and reach the transport
    the same way the host does: `queryInterface` on the `IEditController`.
- **DS6, deterministic delay and clock.** The fixture provider takes three seams, all set only by C++ test code that
  links `krate_demo_fixture_core`: an injectable clock, an injectable drain trigger, and a per-action apply delay. No
  parameter, environment variable, interface or wire field reaches them.
  - There is no cross-thread "post". A request thread only pushes onto the dispatcher's bounded, locked queue
    (FR-030); it never creates a timer and never calls `Call::later`. `Call::later` creates its `CVSTGUITimer` on the
    calling thread (`cvstguitimer.h:53-58`), and the Windows timer is delivered only to the thread that created it
    (`wintimer.cpp:38`), so a call from a request thread would fire on a thread with no message loop, or never.
  - In a real host the only timer is one `CVSTGUITimer` that the editor creates on the UI thread when it opens
    (`attached` / the editor's open hook) and stops when it closes. Each tick drains the queue and checks timeouts
    (FR-041) on the UI thread. Without an editor no timer exists, which matches the contract: every mutating
    operation is editor-dependent (presentation-api.md:532-534), and the six editor-independent ones change no view.
  - In a headless test the test thread that created the controller is the UI thread. The seam replaces the timer
    tick by an explicit `drain` call that the test makes on that thread. FR-058 proves the real timer path.
  - The seam therefore holds three things: the clock, the drain trigger (timer or explicit call), and the per-action
    apply delay.
- **DS7, UI-thread assertion.** The UI thread is the thread that called `IEditController::initialize`. Every GUI
  mutation site calls one check that counts violations (and asserts in Debug). Cases read the counter: zero
  violations, and a non-zero count of checked mutations, so the check is not vacuous. One negative case,
  `KrateDemoFixture_UiThreadCheckDetectsViolation`, calls a mutation site from another thread and sees the counter
  rise, so the check has teeth.
  - The Debug assertion goes through a test-overridable hook: the negative case holds a test-only RAII guard
    (`ScopedExpectedUiThreadViolation`, set only by C++ test code linking `krate_demo_fixture_core`) for the one
    violating call. While the guard is held, the check counts the violation and does not abort; the guard asserts on
    destruction that exactly one violation was counted. Outside the guard a violation still aborts a Debug build, so
    the negative case runs in Release, RelWithDebInfo (ASan) and Debug alike and is never excluded by a tag.
- **DS8, popup, tooltip and highlight realisation (D7).** All three are drawn inside the plugin frame: plugin-drawn
  overlay views added to the editor's frame, never a platform window. They therefore work in a headless editor.
  - The native `COptionMenu` and the generic menu (`setupGenericOptionMenu`) are measured by the popup probe only
    (FR-061 to FR-063), on the probe variant bundle (FR-103). The fixture's API-driven popup does not use them: a
    headless frame has no platform frame for `COptionMenu::popup`.
  - The v1 rule for product plugins is ruled separately (FR-101): API-opened popups use the generic in-frame menu,
    API-opened tooltips a plugin-drawn in-frame view. The fixture's overlay popup proves the properties (in the
    frame, non-blocking, captured); the generic menu is measured in lane W (FR-102).
  - The fixture's popup still offers its options to a mouse user through the same in-frame view.
- **DS9, audio-bar definition (ruled by the user as written, 2026-12-15: the statistic, the margin, N and K are
  final; FR-055, SC-008).** For "no `process()` call exceeds its baseline duration bar" (roadmap lines 861-862):
  - Workload, identical in every run: 48 kHz, 128-sample stereo blocks, the fixture's gain applied. The process thread
    is paced at the block period (2.667 ms) like a host's audio callback, waiting for each deadline by spinning on
    `std::chrono::steady_clock` (never a sleep, whose granularity the OS sets). Each run is exactly N = 20,000
    `process()` calls (53.3 s of audio), fixed in advance and independent of how fast operations drain. The duration
    of each call (the `process()` call alone, not the wait) goes into a preallocated array.
  - Thread placement: the case pins nothing itself. `tools/run-cpu-tests.js` launches the executable through
    `tools/pin-perf-cores.ps1` on Windows, which pins the whole process to the cores of the highest efficiency class
    (`run-cpu-tests.js:28-35`, :204-207).
  - Baseline: three runs with the editor open and no presentation operation. Each run's p50, p99, p99.9 and maximum
    are recorded in `P3-06`.
  - Measured run: the same workload, while the FR-054 issuer (a non-UI, non-audio thread, at most K = 64 operations in
    flight) issues 1,000 mutating operations spread evenly over the first 16,000 calls (one per 16 blocks), and the UI
    thread drains them.
  - Bar: 1.5 × the largest of the three baseline p99.9 values.
  - Pass: the measured p99.9 is at or below the bar, 1,000 operations completed and 0 rejected. The measured maximum
    and the count of measured calls above the largest baseline maximum are reported, not gated.
  - Rationale for the statistic: p99.9 of 20,000 calls is the 20th-largest call, so up to 19 OS preemptions or page
    faults (each milliseconds against a call of microseconds) cannot move it, and identical code cannot flip the
    verdict on one spike. A single maximum measures the machine, not the code (root `CLAUDE.md`, timing tests). An
    interference that touches one call per operation (a shared lock, allocator contention) touches 1 call in 16,
    which raises every percentile above p93.75 and fails the bar.
  - Rationale for the margin: 1.5 covers the spread of p99.9 between baseline repetitions on one machine; that spread
    (largest / smallest baseline p99.9) is recorded in `P3-06` so the user can judge the margin against the measured
    noise. The factor, N and the percentile are not roadmap numbers; the user ruled them as written.
  - The case is timing-sensitive and runs only in lane T, alone (FR-055, SC-008).
- **DS10, v1 identity.**
  - `kApiVersion` becomes `{1, 0}`, and `kPresentationInterfaceUuid` gets 16 new random bytes, generated once in the
    build stage and recorded in the ODR record.
  - `kPresentationInterfaceName` stays `"krate.presentation"`. The v1 text states that the name is the family name
    and that the UUID together with the major identifies an interface.
  - The VST3 IID of the transport interface is derived from the v1 UUID, checked through the FUID's four `uint32`
    longs, which are independent of the `COM_COMPATIBLE` byte order (`funknown.h:36`, :49).
  - v0 never shipped and has no reader, so the v0 schemas are replaced, not kept beside v1.
- **DS11, freeze guard.** A manifest `apps/krate-demo/contracts/presentation/v1.lock.json` lists the SHA-256 of each
  v1 schema and of `presentation_contract.h`, with line endings normalised to LF before hashing. The node test fails
  when a hash differs, so a post-freeze change is a deliberate minor-version step: change, bump `kApiVersion.minor`,
  regenerate the lock in the same commit.
- **DS12, transport threading.** `IEditController` methods are UI-thread calls (`ivsteditcontroller.h:468`, P1-03).
  The transport interface is a deliberate, documented extension of that rule, enforced by the plugin side:
  - `IPresentationTransport` may be called from any thread except the audio thread. Its implementation touches no
    view and no controller state the UI thread owns. It checks the request, answers queries from the published
    snapshot, and pushes mutations onto the dispatcher queue; every GUI change happens later on the UI thread (DS6,
    DS7). This is the only reason an off-thread call is safe, and the "VST3 transport" section of
    `presentation-api.md` (FR-018) states it as the interface's thread rule.
  - Only Krate's own host (the spike now, the Phase 5 host later) calls this interface. A third-party host never sees
    it, so "does a real host tolerate it" is a question about our host and the plugin side, which this phase measures
    (FR-014 check 5, FR-029, SC-019, lane W).
  - Fallback, if a check refutes the off-thread call (a crash, a deadlock, a DS7 violation, or an answer that depends
    on the host's UI thread running): the host-side adapter marshals every transport call onto the host's UI thread,
    as P1-03 does for every controller call. FR-029 then reads "the request enters the host on a non-UI thread and is
    handed to the host's UI thread". The plugin side is unchanged and still dispatches. The finding goes into
    `P3-11`, and FR-066 stops the spec for the user's ruling before the freeze.
- **DS13, the phase's build tree.** The phase workflow builds every native target in one tree (`args.build_tree`,
  `krate-demo-phase.js:594-599`), and the spike exists only in `build/krate-demo-probes` (`CMakeLists.txt:1243-1252`).
  The phase therefore runs its builds and gates in `build/krate-demo-probes`, configured as Phase 1 configured it
  (`specs/krate-demo-phase1/plan.md:31`, :260-263: `VSTWORK_BUILD_KRATE_DEMO_PROBES=ON`,
  `VSTWORK_COPY_TO_VST3_FOLDER=OFF`, `VSTWORK_INSTALL_PRESETS=OFF`) plus `KRATE_PRESENTATION_API=ON` (R-OPT). The plan
  passes that tree as `args.build_tree {dir, configure}`. All phase targets (FR-088), the spike included, build
  there, and every `run-gate.js` command passes `--bin build/krate-demo-probes/bin/Release`. The tree is configured with
  `-DKRATE_PRESENTATION_API=ON` instead of `VSTWORK_BUILD_KRATE_DEMO=ON` (FR-112). Other trees, each alone:
  `build-asan` (FR-057, also configured ON) and an OFF tree for SC-029. `build/windows-x64-release` is never configured
  ON and never builds the fixture, so lane T times the fixture case from `build/krate-demo-probes` (FR-083, SC-008).
- **DS14, the Presentation API is optional and Windows-only (user ruling R-OPT, 2026-12-15).** Published plugins carry
  no presentation code; a special Windows build, used for the demonstrations, does.
  - One root CMake option, `KRATE_PRESENTATION_API`, default OFF. ON adds the compile definition
    `KRATE_PRESENTATION_API=1` to the targets that use it. ON on any OS but Windows is a `FATAL_ERROR` (FR-110).
  - Only with ON are built: `krate_presentation_vst3`, every presentation test TU of `shared_tests` (Phase 2's
    `[presentation]` cases and `presentation_contract_isolation` included), `KrateDemoFixture`,
    `KrateDemoFixtureProbe`, `KrateDemoFixtureProbe`'s core, `krate_demo_fixture_tests` and the spike's presentation RPC
    (FR-111). With OFF (every product build, the main tree `build/windows-x64-release` that installs plugins, every
    macOS and Linux CI leg) none of that is compiled and `shared_tests` has no presentation case.
  - Trees: `build/krate-demo-probes` is configured ON; `build/windows-x64-release` is never configured ON (FR-112).
  - Product plugins (from Phase 11) place presentation code only in controller or editor code inside
    `#if KRATE_PRESENTATION_API` blocks; processor, DSP and anything `process()` reaches never sit inside one, so the
    presentation build sounds identical to the published plugin (FR-113). Phase 3 adds the guards: a lint (FR-114) and a
    bundle check (FR-115).
  - CI keeps the product build OFF and runs the fixture and presentation tests in a Windows-only ON configuration
    (FR-116).
  - The demo host loads the presentation build by explicit path from its build tree. It is never installed and keeps the
    plugin's real UID (FR-118).

---

## Functional Requirements

### A. Fixture plugin

- **FR-001.** `apps/krate-demo/fixture-plugin/` builds a VST3 bundle `KrateDemoFixture.vst3` with
  `smtg_add_vst3plugin`, its own class IDs, and a VSTGUI editor. It sits outside `plugins/` (D10), so no product-plugin
  baseline lint applies.
- **FR-002.** The fixture's CMake calls no `krate_plugin_install_*` helper (`KratePlugin.cmake:370-388`, :407). With
  `SMTG_CREATE_PLUGIN_LINK OFF` (`CMakeLists.txt:274`) and `SMTG_RUN_VST_VALIDATOR OFF` (:275), building the fixture
  writes only inside the build tree. Three concrete checks hold it:
  - Configure time: the fixture's `CMakeLists.txt` stops with `FATAL_ERROR` when `SMTG_CREATE_PLUGIN_LINK` or
    `SMTG_RUN_VST_VALIDATOR` is ON, the only two SDK post-build steps that reach outside the bundle
    (`SMTG_AddVST3Library.cmake:198-205`).
  - Static: `fixture-isolation.test.mjs` (FR-054) fails if any CMake file under `apps/krate-demo/fixture-plugin/`
    contains `krate_plugin_install_`, `install(`, `POST_BUILD` or `add_custom_command`.
  - Runtime: the SC-001 before / after snapshot of every system location around the build and the gate.
- **FR-003.** The fixture has exactly two parameters, `gain` and `bypass` (component state: their two values; one
  writer, `Processor::getState`). The processor's `process()` applies gain and bypass to the audio only. No processor
  source includes a presentation header, the transport library or a mutex header (checked by FR-054).
- **FR-004.** The editor derives from `KrateVST3Editor` (`krate_vst3_editor.h:38`) and never calls `enableZoom`
  (:44), so it writes no remembered zoom. It contains, as views found by semantic id through `createCustomView` or a
  sub-controller (never by coordinate):
  - `main.controls_tab` and `main.about_tab` (`tab`, default `main.controls_tab`);
  - `controls.mode_popup` (`popup`, on the controls page, default closed);
  - `controls.gain_control` (`control`, on the controls page, `relatedParameters` = the `gain` parameter);
  - `controls.gain_control.tooltip` (`tooltip`, parent `controls.gain_control`).
  The tab selection is UI state held by the controller, not a parameter (PD20).
- **FR-005.** The fixture's presentation schema declares those five elements, `schemaRevision` 1, the capabilities
  `tab_selection`, `popup_control`, `highlighting`, `tooltip_control`, `state_inspection`, `state_restoration`,
  `async_completion`, `event_notifications`, and per element exactly the actions its type row allows minus `scroll_to`
  (presentation-api.md:182-191). `Presentation_*` helpers validate it (the identifier grammar, the type / action
  table).
- **FR-006.** `apps/krate-demo/fixture-plugin/tests/` builds `krate_demo_fixture_tests`, the first C++ test executable
  under `apps/krate-demo/`. Its cases are tagged `[krate-demo][fixture]` plus a topic tag, registered with
  `catch_discover_tests`, and run only through `node tools/run-gate.js`.
- **FR-007.** The module-loading case `KrateDemoFixture_DiscoverAndNegotiateThroughBundle` finds the bundle by a
  relocation-safe rule (relative to the test executable's directory, with the compiled build-tree path as fallback).
  It fails, without loading, if the resolved path lies outside the build tree or under a system VST3 folder. It then:
  - loads `KrateDemoFixture.vst3` through `VST3::Hosting::Module` and creates the edit controller from the factory;
  - calls `queryInterface` with the v1 transport IID and requires `kResultOk` (`funknown.h:166-168`);
  - requires `negotiate_presentation_version` through the host-side adapter (FR-026) to return API `{1, 0}`;
  - releases everything and requires the controller's reference count back to its pre-query value.
  This is roadmap Phase 3 outcome 2's "the host discovers the interface on the fixture, reads the API version"
  (`Krate-demo-roadmap.md:850-851`), proved in the gate through the real module boundary.
- **FR-008.** Every fixture case that opens an editor runs inside `ScopedSettingsDirRedirect`
  (`scoped_settings_dir.h:65`) and opens it headless with `attached(nullptr, nativePlatformType())`
  (`editor_lifecycle_harness.h:87`, :109-111).
- **FR-009.** Every test writes only under a temporary directory it creates and removes.
- **FR-010.** The fixture has no update check, version label, zoom control, presets or website page. It is not a
  product (D10), and `tools/lint-plugin-editor-baseline.js` and the other `plugins/` walkers never see it.
- **FR-011.** The fixture builds with zero warnings under `krate_plugin_set_warnings` (`KratePlugin.cmake:440`).
- **FR-012.** Every new class name was searched for collisions before creation (ODR). The search command and its zero
  hits go into the plan's ODR record.

### B. Transport evaluation

- **FR-013.** Each candidate is implemented minimally in the fixture, enough for `negotiate_presentation_version`,
  `get_lifecycle_status` and `perform_presentation_action` (`select` on a tab):
  - (a) a custom FUnknown interface on the edit controller;
  - (b) `IMessage` / `IConnectionPoint`;
  - (c) a custom interface on the plug view.
  The minimal (b) and (c) code lives only in the fixture and is deleted once the choice is recorded in `P3-01`, after
  its sources are copied into `specs/krate-demo/probes/records/P3-01/candidates/` as evidence (FR-106, SC-022). Only
  the chosen candidate reaches `plugins/shared/src/presentation/vst3/`, and the fixture carries one transport.
- **FR-014.** Every candidate runs the same eight checks; each check is one row of the P3 entry:
  1. discovery from the host given only `IEditController` (or the view, for (c));
  2. API version read;
  3. a clean "not supported" from a plugin without it;
  4. the six editor-independent operations with no editor;
  5. a call made off the UI thread reaches the provider and gets an immediate reply. "Immediate" is defined without a
     clock: the test holds the UI thread blocked on a latch it releases only after the call has returned. Pass: the
     call returns while the latch is still held; a mutating call returns `accepted` or `pending` with an operation
     identifier, and a query returns the snapshot state, with no UI-thread drain in between. A call that does not
     return within a 10 s hang guard (not a timing bar) is a fail, and so is any DS7 violation it causes. This row
     is also the DS12 evidence for the off-thread rule;
  6. a route for events from plugin to host;
  7. behaviour across editor destroy and recreate;
  8. behaviour when the SDK's `PlugProvider` connection proxies are in place (`plugprovider.cpp:226-237`, the spike's
     `LoggingConnectionProxy`).
- **FR-015.** For (b), the record includes:
  - the measured result of a host `connect` to a controller that is already connected (expected `kResultFalse`,
    `vstcomponentbase.cpp:72-73`);
  - the result of a message sent off the proxy's thread (expected discarded, `connectionproxy.cpp:75-77`);
  - whether `IAttributeList::setBinary` (`ivstattributes.h:68`) can carry one wire document.
- **FR-016.** For (c), the record includes the result of each editor-independent operation with no view, and the
  lifetime of the interface across `removed()` (`iplugview.h:153`) and the view's release.
- **FR-017.** For (a), the record includes:
  - the `queryInterface` result on the fixture (`kResultOk`) and on unmodified Profundum (`kNoInterface`,
    `funknown.h:165`);
  - the reference count after release;
  - the thread every call arrived on.
- **FR-018.** The chosen mechanism and every rejection, each with its reason and the check rows behind it, go into
  `P3-01` and into a new section "VST3 transport" of `presentation-api.md`. That section is informative: the contract
  stays transport-independent.
- **FR-019.** The evaluation's other VST3-specific constraints each get their own `P3-NN` entry, for example:
  - the thread the event sink may be called on;
  - the reference-count rules across the boundary;
  - the IID byte order.

### C. Plugin-side adapter

- **FR-020.** `plugins/shared/src/presentation/vst3/` defines the chosen VST3 interface (working name
  `IPresentationTransport`) with:
  - an IID from DS10;
  - one call that takes the operation name as a UTF-8 string, checked against the closed set of the eleven operation
    names (FR-104), and a request document (UTF-8, byte length), and returns the response document through a
    host-supplied `IBStream` (or an equivalent ABI-safe out parameter the plan names);
  - a call to set or clear a host-implemented FUnknown event-sink interface.
  Every method is `noexcept` in effect: it returns a `tresult` and lets no exception cross the boundary.
- **FR-021.** The plugin-side adapter wraps any `IPresentationProvider&`. For each request it:
  - validates the request document against shape and bounds (check step 1 of the eight, presentation-api.md
    "Errors");
  - decodes it with the codec;
  - calls the provider;
  - encodes the response.
  A malformed or oversized request gets the contract's error document, never a crash and never a VST3 error code for
  a contract-level failure. A `tresult` other than `kResultOk` means only a transport failure: a null pointer, an
  unknown operation name, or an output stream that cannot be written.
- **FR-022.** The adapter calls the provider's methods only on the threads that method's header comment allows
  (presentation_contract.h:449-480). It never takes a lock that the audio thread can take, and allocates only on
  non-audio threads.
- **FR-023.** The event-sink bridge delivers each event to the host sink on the plugin's UI thread only (FR-021 of v0).
  After the sink is cleared, it never calls the old sink (v0 FR-045).
- **FR-089 (added in review).** Re-entry from the host sink. The contract forbids the sink to call back into a
  mutating operation (`presentation_contract.h:437`). The plugin-side adapter enforces it: while it is delivering an
  event on the UI thread, a mutating call made on that thread (from inside `onPresentationEvent`) is not passed to
  the provider. It returns `kResultOk` with the contract error document `action_execution_failed`, reason
  `reentrant_call` (a one-segment reason, presentation-api.md:582, :639). This follows FR-021: re-entry is a
  contract-level failure, so it is a document, not a `tresult`. Queries from inside the sink answer normally from the
  snapshot. No lock is held while the sink runs, so the rejected call cannot deadlock, and the presentation state is
  unchanged. Case `KrateDemoFixture_SinkReentryRejected` (FR-053): its sink calls `perform_presentation_action` from
  inside `onPresentationEvent`. The case requires that error document, a return within a 10 s hang guard, and
  `get_presentation_state` equal before and after the rejected call. The reason is added to the v1 text (FR-068).
- **FR-091 (added in review).** The transport's thread rule is DS12. The "VST3 transport" section of
  `presentation-api.md` states it: callable from any non-audio thread; queries answered from the snapshot; mutations
  queued for the UI thread; nothing the UI thread owns touched on the calling thread.
- **FR-024.** `plugins/shared/src/presentation/presentation_wire_codec.{h,cpp}` converts every v1 request, response
  and event between the contract structs and the wire JSON. Its header includes only the standard library; nlohmann
  is a PRIVATE dependency.
- **FR-025.** Codec round trip: every document under `apps/krate-demo/contracts/presentation/fixtures/valid/` decodes
  and re-encodes to an equal JSON value (`[presentation][vst3]` case). Every document under the invalid fixtures that
  the schema rejects is rejected by the decoder with `invalid_action_arguments` or the transport's shape error the
  plan names.

### D. Host-side adapter and the spike

- **FR-026.** The host-side adapter, in `plugins/shared/src/presentation/vst3/`, takes an `IEditController*` and:
  - queries the interface;
  - reports "not supported" as a value (never an exception or a crash) when `queryInterface` returns `kNoInterface`;
  - otherwise exposes the eleven operations as typed calls through the codec;
  - registers a sink that forwards events.
  It contains no plugin-specific name, element id or schema (Cross-Cutting "No plugin-specific knowledge in the host").
- **FR-027.** The Phase 1 spike links `krate_presentation_vst3` and gains RPC methods that pass a presentation request
  document to the loaded plugin and return its response document: `presentation_supported`, `presentation_call`, and
  event notifications on its existing notification channel. They carry no screen coordinate and inject no input. They
  are compiled only with `KRATE_PRESENTATION_API` ON (FR-111).
  Probe code is still not tidied (Phase 1 DS3).
- **FR-028.** For unmodified Profundum, the spike's `presentation_supported` answers `false`. The plugin keeps working:
  parameters, process and editor open / close behave as in P1-01.
- **FR-029.** A host-side call from a non-UI host thread (the spike's RPC thread) reaches the provider directly
  through the transport, with no detour through the host's UI thread, under the DS12 rule. The spike's thread log
  records the entry thread of every presentation call and the thread of every GUI mutation. If FR-014 check 5, SC-019
  or lane W refutes the off-thread call, the DS12 fallback replaces this requirement and FR-066 stops the spec.

### E. Fixture provider

- **FR-030.** The fixture controller implements `IPresentationProvider` for the FR-004 elements, with three parts:
  - a published snapshot, `FixturePresentationSnapshot` (DS9 of v0: queries answered at once from it, its lock held
    only for the swap, never taken by the audio thread);
  - an operation tracker, `FixtureOperationTracker` (identifiers strictly increasing per plugin instance, 256
    non-terminal, 256 terminal records kept);
  - a UI dispatcher, `FixtureUiDispatcher`: request threads push onto a bounded, locked queue; the editor's
    `CVSTGUITimer`, created on the UI thread when the editor opens, drains it on the UI thread (DS6). No request
    thread calls `Call::later` or creates a timer.
  All three are fixture code in `apps/krate-demo/fixture-plugin/src/`, part of `krate_demo_fixture_core`. None is
  linked into `krate_presentation_vst3` or placed under `plugins/shared/`: the shared helper that owns operation
  tracking, UI-thread dispatch and lifecycle guards is Phase 17's (`Krate-demo-roadmap.md:1682-1684`), and Phase 3
  does not build it (:869).
- **FR-031.** Mutating requests run the eight request-check steps in order (presentation-api.md "Errors"). The steps
  that need only the snapshot run on the calling thread and return the error at once. A request that passes returns
  `accepted` (or `pending` when the fixture's delay applies) with an operation identifier. The change itself is
  applied on the UI thread.
- **FR-032.** An operation is marked `completed` only after the views show the change. The snapshot is published
  before `completed` is recorded, so a query made after `completed` reports the applied state.
- **FR-033.** Each operation ends in exactly one terminal status with exactly one terminal event (`action_completed`
  or `action_failed`). The one exception is cancellation by editor destruction, which sends no event (v0 FR-044).
- **FR-034.** A state event (`presentation_state_changed`, `selected_tab_changed`, `element_visibility_changed`) is
  sent only for a real change. A no-op success sends none, but its terminal event still fires (v0 FR-039).
- **FR-035.** Selecting `main.about_tab` hides the controls page. It closes `controls.mode_popup`, clears the
  highlight on and hides the tooltip of every element in the hidden subtree, and reports them `visible: false`
  (v0 FR-037).
- **FR-036.** At most one popup is open and one tooltip is visible (v0 FR-038, trivially met with one of each, still
  asserted).
- **FR-037.** `reset_presentation_state` returns every element to its FR-004 default and completes only when all of it
  is applied (v0 FR-019).
- **FR-038.** `get_presentation_state` with no element list returns every element with `visible`, `available` and
  every property of its type (v0 FR-020).
- **FR-039.** `get_presentation_schema` returns the same document for equal `schemaRevision` and `schemaGeneration`,
  with or without an editor (v0 FR-011).
- **FR-040.** A presentation request changes no parameter and no component state. `gain` and `bypass`, and the bytes of
  `Processor::getState`, are equal before and after a sweep of every advertised action.
- **FR-041.** Timeouts (`timeoutMs` 1 to 60000) are checked when the dispatcher drains and by the editor's timer. An
  unfinished operation past its timeout ends `failed` with `operation_timeout` (v0 FR-033).
- **FR-090 (added in review).** Automation keeps working during presentation (add. §14.4, "Parameter automation
  continues to work while presentation operations are performed" and "Parameter changes continue to update the
  visible GUI correctly"). Case `KrateDemoFixture_AutomationDuringPresentation` (FR-053), with the editor open:
  - while the issuer of FR-054 runs the mutating operations (`select` on both tabs back and forth, `open` / `close`,
    `highlight` / `clear_highlight`, `show_tooltip` / `hide_tooltip`), the host side sends `gain` changes through
    the input parameter changes of `process()` (the processor's path) and through `setParamNormalized` on the
    controller on the UI thread (the controller's path);
  - after every change the processor's applied gain equals the value sent, and, once the UI thread has drained, the
    `controls.gain_control` view's value equals the controller's normalized `gain` whenever the controls page is
    visible, and again at the end with the controls page selected;
  - no presentation operation fails because of the parameter traffic, and FR-040's equality (no parameter changed by
    presentation) holds for `bypass`, which only the test's own sends touch.

### F. Lifecycle (roadmap lines 852-855)

- **FR-042.** Before `createView`, the five editor-dependent operations fail with `editor_unavailable`. The six
  editor-independent ones answer normally (v0 FR-043).
- **FR-043.** After the editor opens (`createView`, `attached`), all eleven operations work.
- **FR-044.** Requests issued from a second thread while the editor is being destroyed (`removed`, release, controller
  `terminate`) cause no crash, no use-after-free and no leak.
  - No crash and no use-after-free: proved under MSVC AddressSanitizer in RelWithDebInfo (FR-057).
  - No leak: MSVC ASan has no leak detection (its page lists `/fsanitize=leak` among sanitizers "for the future",
    https://learn.microsoft.com/en-us/cpp/sanitizers/asan, updated 2026-07-09). So the leak half is an in-test check:
    `krate_demo_fixture_core` keeps test-visible live-object counters for the provider, the dispatcher, the overlay
    views (popup, highlight, tooltip), the plugin-side transport object and the event-sink bridge.
    `KrateDemoFixture_DestroyDuringRequests` requires every counter back to its pre-round baseline after the 200
    rounds and after controller `terminate`. It also requires the reference counts of the controller and of the
    host's test sink, read from the return value of `addRef()` / `release()` after the last round, to equal the
    values recorded before the first `queryInterface` (FR-017).
- **FR-045.** Editor destruction ends every non-terminal operation `cancelled` with `operation_cancelled` and reason
  `editor_closed`, sends no event for it, and keeps its record (v0 FR-044).
  - A new editor starts in the reset default.
  - Operation identifiers continue from the previous editor (v0 FR-032).
  - No operation, highlight, open popup or tooltip of the old editor remains.
- **FR-046.** Plugin shutdown (controller `terminate`) resolves every non-terminal operation as on editor destruction
  before the provider is destroyed. After `setPresentationEventSink(nullptr)` returns, the sink is never called
  (v0 FR-045).
- **FR-047.** The capture-and-restore round trip of `selected` (v0 FR-049; the fixture has no `expanded` property)
  works across editor destruction and recreation in the same plugin instance.

### G. Threads and audio isolation (roadmap lines 856-857, 861-862)

- **FR-048.** Every GUI mutation in the fixture passes the DS7 check: zero violations across every case. This includes
  cases whose requests entered on a thread other than the UI thread.
- **FR-049.** No presentation operation runs on the audio thread, waits for it or blocks it.
  - The fixture processor calls no presentation code (FR-003).
  - A non-timing case (FR-054) proves the presentation locks are never acquired on the audio thread, and its
    negative control proves the seam would see such an acquisition.
  - The timing case (FR-055) proves the DS9 bar in lane T.

### H. Asynchronous completion and errors (roadmap lines 858-860)

- **FR-050.** With the DS6 delay set, a mutating operation first reports `accepted` or `pending`, through its response
  and through `get_operation_status`. It reports `completed` only after the view shows the change.
- **FR-051.** Each of the failure, timeout and cancellation paths has its own case:
  - failure: an `action_execution_failed` the fixture provokes through the DS6 seam, and `element_unavailable` on a
    hidden element;
  - timeout: `operation_timeout` through the injected clock;
  - cancellation: `cancel_operation` on a pending operation, and `alreadyTerminal` on a finished one.
- **FR-052.** The state the plugin reports equals the state of the actual views. After every operation in the
  async, lifecycle and end-to-end cases, the case reads the views directly and compares field by field with
  `get_presentation_state`:
  - the visible page of the tab container;
  - whether the popup overlay is attached;
  - whether the highlight overlay is attached over the control;
  - whether the tooltip view is shown.

### I. Proof cases (one named case per "Proved by" row assigned to Phase 3)

- **FR-053.** These cases exist in `krate_demo_fixture_tests`, each named, non-hidden, and in the gate. The cases
  marked (L) also carry the tag `[lifecycle]`, which selects the ASan run (FR-057, SC-007):

| Case | Proves (v0 FR) |
|---|---|
| `KrateDemoFixture_DiscoverAndNegotiateThroughBundle` (FR-007: bundle by explicit build-tree path, `queryInterface` with the v1 IID gives `kResultOk`, negotiate gives `{1,0}`) | roadmap :850-851, discovery and version read |
| `KrateDemoFixture_AutomationDuringPresentation` (FR-090) | add. §14.4, automation and GUI update during presentation |
| `KrateDemoFixture_GatedSchemaHasFiveElements` (FR-103, SC-020) | the gated schema has the five elements of FR-004 and no `probe.` element |
| `KrateDemoFixture_SinkReentryRejected` (FR-089) | contract `presentation_contract.h:437` |
| `KrateDemoFixture_UiThreadCheckDetectsViolation` (DS7 negative case) | FR-040 (the check has teeth) |
| `KrateDemoFixture_LockSeamDetectsAudioThreadAcquisition` (FR-054 negative control) | FR-040 (the seam has teeth) |
| `KrateDemoFixture_DestroyDuringRequests` (L) (FR-057; live-object counters, FR-044) | FR-044 |
| `KrateDemoFixture_SchemaStableWithAndWithoutEditor` | FR-011 |
| `KrateDemoFixture_StateEqualsViews` (includes `unknown_element`) | FR-012 |
| `KrateDemoFixture_SetStateAllOrNothing` | FR-015 |
| `KrateDemoFixture_OperationRecords` (256 terminal records, oldest dropped) | FR-016 |
| `KrateDemoFixture_CancelPath` | FR-017 |
| `KrateDemoFixture_ResetToDefaults` | FR-019 |
| `KrateDemoFixture_CompleteState` | FR-020 |
| `KrateDemoFixture_EventEmission` | FR-028 |
| `KrateDemoFixture_ErrorPrecedence` (one row per check step the fixture can reach) | FR-029 |
| `KrateDemoFixture_CompletedAfterApplied` | FR-031 |
| `KrateDemoFixture_OperationIdsAcrossEditors` (L) | FR-032 |
| `KrateDemoFixture_TimeoutPath` | FR-033 |
| `KrateDemoFixture_PendingLimit` (257th → `too_many_pending_operations`) | FR-034 |
| `KrateDemoFixture_VisibilityAndTabSwitch` | FR-037 |
| `KrateDemoFixture_NoOpSuccess` | FR-039 |
| `KrateDemoFixture_UiThreadDispatch` and `KrateDemoFixture_AudioThreadTakesNoPresentationLock` | FR-040 (non-timing half) |
| `KrateDemoFixture_EditorUnavailable` (L) | FR-043 |
| `KrateDemoFixture_EditorDestructionCancels` (L) | FR-044 |
| `KrateDemoFixture_ShutdownResolves` (L) | FR-045 |
| `KrateDemoFixture_StateRestorationRoundTrip` (L) | FR-049 |
| `KrateDemoFixture_QueriesFromSnapshot` (a query issued while a mutation is queued answers at once and never `accepted`) | FR-093 |

- **FR-054.** `KrateDemoFixture_AudioThreadTakesNoPresentationLock` runs the fixture's process loop on its own thread
  while another thread issues 1,000 mutating operations and the test thread drains them. Every presentation lock
  records the identity of each acquiring thread (a test-build seam), and the case requires zero acquisitions by the
  audio thread and a non-zero count by the others.
  - Issuer protocol (here, in FR-055 and in FR-090): the contract caps non-terminal operations at 256
    (`presentation_contract.h:232`, `kMaxNonTerminalOperations`). The issuer keeps at most K = 64 operations in
    flight. Before issuing the next one it waits until fewer than 64 are non-terminal, read from the terminal events
    (or `get_operation_status`), with a 10 s hang guard per wait. It counts every response that is not `accepted` or
    `pending`. The case requires 1,000 operations `completed`, 0 rejected, and 0 `too_many_pending_operations`.
    The issued operations alternate between the two tabs (`select`), so every one is a real change.
  - Negative control, `KrateDemoFixture_LockSeamDetectsAudioThreadAcquisition`: a test-only call, compiled only into
    `krate_demo_fixture_tests`, acquires the snapshot lock and the dispatcher lock once each from inside the audio
    thread's loop. The seam must report at least 1 audio-thread acquisition per lock, which proves it detects the
    violation the main case rules out.
  A `node --test` file, `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs`, checks that no fixture
  processor source includes, directly or through a fixture header, any file under `presentation/`, the transport
  library or `<mutex>` / `<shared_mutex>`.
- **FR-055.** `KrateDemoFixture_PresentationDoesNotDelayProcess` (tags `[krate-demo][fixture][performance]`) measures
  the DS9 bar, as the user ruled it (N = 20,000, K = 64, bar 1.5 x the largest baseline p99.9). It is excluded from
  gates by the performance filter, and no build-stage agent runs it: the main loop runs it only in lane T, alone,
  through `tools/run-cpu-tests.js` (FR-083, SC-008). It prints, for `P3-06`:
  - the workload: sample rate, block size, N, K, the number of operations issued;
  - per baseline run: p50, p99, p99.9 and maximum; the baseline p99.9 spread (largest / smallest);
  - the bar;
  - for the measured run: p50, p99, p99.9 (gated), maximum (reported) and the count of calls above the largest
    baseline maximum (reported);
  - the operations completed (must be 1,000) and rejected (must be 0).
- **FR-056.** End to end through the transport (roadmap lines 863-864), the host-side adapter drives the fixture
  in-process, with requests on a non-UI thread:
  - `select` on each tab;
  - `open` and `close` on the popup;
  - `highlight` and `clear_highlight` on the control;
  - `show_tooltip` and `hide_tooltip`.
  Each step's state equals the views (FR-052). Case `KrateDemoFixture_EndToEndThroughTransport`.
- **FR-057.** Lifecycle under AddressSanitizer: `KrateDemoFixture_DestroyDuringRequests` (in the normal gate as well)
  runs 200 rounds of: open the editor, issue requests from two threads, destroy the editor while they run, reopen. It
  runs in the `build-asan` tree (`-DENABLE_ASAN=ON`, RelWithDebInfo; `CMakeLists.txt:141`) through
  `node tools/run-gate.js --bin build-asan/bin/RelWithDebInfo --filter '[krate-demo][lifecycle]~[.]'
  krate_demo_fixture_tests`, which selects exactly the (L) cases of FR-053. It builds only `krate_demo_fixture_tests`
  and its dependencies, the bundle included, and installs nothing. It is agent-run, alone.
- **FR-058.** Timer-driven completion, where a real run loop exists (roadmap lines 866-867). Windows only:
  `KrateDemoFixture_TimerDrivenCompletionWin32` sets no drain seam, delays one operation through the DS6 apply delay,
  opens the editor headless and pumps the test thread's message queue (the timer's creating thread,
  `wintimer.cpp:38`), so the editor's real `CVSTGUITimer` drains it. It requires `completed`, the DS7 counters
  (0 violations, at least 1 checked mutation), and the drain's recorded thread equal to the UI thread. The pump loop
  has a 10 s deadline that FAILs the case: a hang guard, not a timing bar. Main loop, in the gate.
- **FR-059.** The "not supported" check on unmodified Profundum is a hidden case, `[.][krate-demo-profundum]`
  `KrateDemoFixture_ProfundumNotSupported`. It loads `Profundum.vst3` from the phase tree
  (`build/krate-demo-probes/VST3/Release/Profundum.vst3`) by explicit path and requires `kNoInterface` and the host
  adapter's "not supported" value. Its path guard allows one root only, the phase tree `build/krate-demo-probes`; a
  path outside it, or under a system VST3 folder, fails the case before loading. It runs only in lane P (FR-105), by
  its case name.
- **FR-060.** The window lane also confirms the transport on the desktop: the spike loads the fixture by explicit
  path, then drives FR-056's sequence over stdio RPC from its RPC thread. The spike's thread log shows every GUI
  mutation on the UI thread.

### J. Popup, tooltip, highlight and capture probe (D7; roadmap lines 841-843)

- **FR-061.** Headless (`KrateDemoFixture_PopupRealisations`):
  - a native `COptionMenu::popup` in a frame with no platform frame is not called by the fixture, because
    `coptionmenu.cpp:540` dereferences the platform frame without a null check. The case proves the fixture's popup
    path never reaches `COptionMenu::popup`;
  - the in-frame overlay popup opens and closes from a non-UI request with the state equal to the views.
- **FR-062.** Window lane W (the Windows desktop, run unattended by the main loop, FR-107 and FR-108), three
  realisations opened from code on the spike's UI thread, each through the contract's own `open` action sent by
  `presentation_call`, on the probe variant bundle (FR-103):
  - (a) `probe.native_popup`: a native `COptionMenu` (`TrackPopupMenu`, `win32optionmenu.cpp:81`);
  - (b) `probe.generic_popup`: the generic in-frame menu after `setupGenericOptionMenu(true)` (`iplatformframe.h:87`,
    `win32frame.cpp:526-537`);
  - (c) `controls.mode_popup`: the fixture's overlay popup.
  Each realisation has a measurement window of 5 s that starts when the spike opens it. During the window, for each:
  - popup return: the spike records the time `popup()` returned, or "not returned" at the end of the window;
  - UI heartbeat: the lane script sends the spike's `echo_ui` RPC every 100 ms (about 50 samples) and records each
    latency; it reports the p95 and the maximum;
  - request completion: 2 s into the window the lane script sends `highlight` on `controls.gain_control`, then
    `clear_highlight`, through `presentation_call`. Each must reach a terminal status within 2 s of being sent, read
    through `get_operation_status`; pass or fail per realisation.
  Verdict per realisation, decided from the record alone: it **blocks** when `popup()` has not returned at the end of
  the window while the menu is still shown, or when the `echo_ui` p95 latency in the window exceeds 100 ms. Otherwise
  it does not block. The thresholds are this spec's probe definitions, recorded with the numbers in `P3-08`.
  How each one closes, with no input injected (Safety, "No input injection anywhere") and with no person present:
  - (a) and (b): before it opens the realisation, the spike arms a close timer on its UI thread (a Win32 `SetTimer`
    with a `TIMERPROC`, which the menu's modal loop also dispatches) due at the end of the 5 s window. The timer
    callback first records whether `popup()` had returned, then closes the menu: `EndMenu()` for (a); for (b) the spike closes the editor (`EditorSession::close`, whose `CFrame::close` ends
    the modal session; ruling 2026-12-15: VSTGUI has no public event-free close for `GenericOptionMenu`). No keyboard or mouse event is synthesised. The lane script waits at most
    60 s for `popup()` to return (a) or the generic menu to report closed (b). Past that it records "not closed" as a
    fail and ends the spike through P1-22's containment;
  - (c): the lane script sends `close` on `controls.mode_popup` through `presentation_call`; it must complete within
    2 s, else the realisation is recorded as a fail and the spike is ended through P1-22's containment.
- **FR-063.** Lane W records two tooltip realisations: the platform tooltip (`iplatformframe.h:45`) and the fixture's
  in-frame tooltip view (`controls.gain_control.tooltip`, shown by `show_tooltip`). It also records the highlight
  overlay. The platform tooltip is shown from code on the spike's UI thread through VSTGUI's own tooltip support (the
  plan names the call), with no synthesised mouse input. If VSTGUI offers no code path that shows it without input,
  "cannot be shown without input" is the recorded finding for that realisation, not a failure of the lane.
  **Ruling 2026-12-15:** the probe variant shows the platform tooltip for `controls.gain_control.tooltip` through
  `IPlatformFrame::showTooltip` (seven elements kept, SC-020); the in-frame tooltip is captured on the standard bundle
  during the FR-060 sequence.
- **FR-064.** Lane W captures the editor while each of FR-062 and FR-063 is shown. It uses FFmpeg 9.1 `ddagrab`
  (hosting.md Q12, :198-202) twice, cropped to the editor rectangle (`video_size`, `offset_x`, `offset_y`) and
  whole-monitor. Each frame is a PNG with its SHA-256 (results.md layout, :3-11). The main loop views each PNG and
  records yes or no per frame (popup / tooltip / highlight visible) with a one-line description in `P3-09`; the
  frames stay in the record directory, so the user can re-judge any of them later.
- **FR-065.** The findings of FR-061 to FR-064 go into `P3-NN` entries and a "Popups, tooltips and highlights" note in
  `presentation-api.md` that states D7's realisation rule for plugin implementers (the rule of FR-101). Expected
  finding (to confirm by the FR-062 verdict rule): (a) blocks in a modal loop and is missed by window capture (P1-18);
  (b) and (c) do not block.
- **FR-066.** The spec stops and the user rules before the freeze (FR-067 onwards) if any of:
  - lane W refutes DS8, that is an overlay is not captured;
  - lane W's verdict for (b), the generic in-frame menu, is "blocks", or its frame shows no menu (FR-102);
  - FR-014 check 5, SC-019 or lane W refutes the DS12 off-thread transport call (a crash, a deadlock, a DS7 violation,
    or an answer that waits for the host's UI thread). The DS12 fallback is then the proposal put to the user.

### K. Contract v1 freeze

- **FR-067.** `presentation_contract.h`:
  - `kApiVersion{1, 0}` and the DS10 UUID;
  - the status line (:2) reads "contract v1 (API 1.0), frozen by Krate Demo Phase 3";
  - every revision that the P3 findings require, each with a comment that cites its `P3-NN` entry;
  - still no VST3 or VSTGUI include, proved by the `presentation_contract_isolation` target
    (`plugins/shared/tests/CMakeLists.txt:121-131`).
- **FR-068.** `presentation-api.md`:
  - status v1, version text for 1.0 (:70-107 revised: the identifier rule of DS10, `negotiate` examples kept as
    examples of the rule);
  - a "Changes from v0" section, one row per change with its `P3-NN` reason;
  - the "VST3 transport" section (FR-018), with the DS12 thread rule (FR-091) and the sink re-entry rule and its
    `reentrant_call` reason (FR-089);
  - the D7 note (FR-065) with the realisation rule of FR-101;
  - the transport's operation-name dispatch over the closed set of eleven, and the rewording of line 243 that scopes
    "there is no generic dispatch by method name" to the C++ provider (FR-104);
  - "Proved by" rows assigned to Phase 3, which gain the case name of FR-053 and the evidence line.
- **FR-069.** DS9 of v0 (calls and threads) is kept, or revised with a measured reason from FR-054 / FR-055 or the
  transport checks, and the revision is written into the v1 text (v0 FR-042, presentation-api.md:470-475).
- **FR-070.** The fifteen wire schemas:
  - `$id` `urn:krate-demo:presentation:v1:<stem>`;
  - the `apiVersionV0` / `errorResponseV0` defs renamed to `V1`, requiring major 1, while
    `negotiate-presentation-version` still accepts any major;
  - the fixtures updated.
  `presentation-wire.test.mjs` and `Presentation_ContractMatchesWireSchema` pass on the v1 files.
- **FR-071.** The `Presentation_*` cases of Phase 2 (`test_presentation_contract.cpp`) pass on v1. The four negotiation
  rows (presentation-api.md:91-96) are restated for a 1.0 plugin, with an added row for host `{0,1}`..`{0,9}` and
  plugin `{1,0}`, which gives `unsupported_api_version`.
- **FR-072.** The DS11 lock manifest exists, and the node test checks it.
- **FR-073.** The transport IID equals the IID derived from `kPresentationInterfaceUuid` (DS10), checked by a
  `[presentation][vst3]` case.
- **FR-074.** No v0 identifier remains in the live trees. A node check greps `:v0:`, `V0"` and the v0 UUID bytes in
  `apps/krate-demo/`, `plugins/`, `tests/`, `tools/` and `specs/krate-demo/contracts/` only, and leaves out the
  "Changes from v0" section of `presentation-api.md`. Every `specs/krate-demo-phase*/` directory is history: the check
  never reads it and no task rewrites it. The check builds its patterns at run time, so its own source and test do not
  match. Its `node --test` self-test seeds a remnant in each of the five trees (each fails the check), inside "Changes
  from v0" and under `specs/krate-demo-phase2/` (each is ignored).
- **FR-075.** The freeze is the last build task. Nothing after it edits the header or the schemas without the DS11
  minor step.

### L. Probe records

- **FR-076.** Each finding gets a `### P3-NN — <subject>` entry in `specs/krate-demo/probes/results.md`, with the six
  fields of :3-11. Records go under `specs/krate-demo/probes/records/P3-NN/`. At minimum:
  - `P3-01`: transport choice and rejections;
  - `P3-02`: event-route thread;
  - `P3-03`: lifecycle under ASan;
  - `P3-04`: UI-thread dispatch;
  - `P3-05`: async, failure, timeout, cancel;
  - `P3-06`: audio bar;
  - `P3-07`: Profundum not supported;
  - `P3-08`: popup blocking (a, b, c);
  - `P3-09`: capture of popup, tooltip, highlight;
  - `P3-10`: timer-driven completion (Windows);
  - `P3-11`: the transport called off the host's UI thread (DS12; FR-014 check 5, SC-019, lane W).
  The plan may split entries further.
- **FR-077.** A value filled by a lane reads `pending: lane <L>` until the main loop has run the lane, where `<L>` is a
  lane registered in `specs/krate-demo-phase3/evidence/lanes.md` (T, P or W). A PENDING-CI value reads
  `pending: CI <job>`, where `<job>` is a job of `.github/workflows/ci.yml` (`build-windows`, `test-windows` or
  `presentation-windows`, the ON job of FR-116; plan R-2, ruled 2026-12-16).
- **FR-078.** `apps/krate-demo/probes/checks/check-records.mjs` reads `P3-NN` entries as well as `P1-NN` (:33, :43,
  :73) and checks the same layout. Its exit contract becomes exact; the P1 rules (:171-182) are unchanged:
  - Default mode (SC-012): exit 0 when every P3 field that is not pending is complete, and every pending P3 value is
    either `pending: lane <L>` with `<L>` registered in `specs/krate-demo-phase3/evidence/lanes.md`, or
    `pending: CI <job>` with `<job>` a job in `ci.yml` and the field a CI row (a value that records Windows CI
    evidence, SC-018). Any other pending value, an unknown lane, an unknown job, or a CI pending on a non-CI row exits
    non-zero. Every accepted pending value is printed, one per line, with its entry and field.
  - `--final`: no pending value is accepted. It closes after the lanes and CI have run, and the compliance row of
    SC-012 stays `pending-lane` until it exits 0.
  - Self-test cases: a valid P3 entry; a missing field; an out-of-order id; an accepted lane pending; an unknown lane
    name; a CI pending on a non-CI row; a CI pending naming a job that is not in `ci.yml`; and `--final` rejecting
    an otherwise accepted pending value.

### M. Tooling, CMake and CI

- **FR-079.** `tools/affected-tests.js` `SCAN_ROOTS` (:46) gains `apps/krate-demo/fixture-plugin`, and
  `plugins/shared/src/presentation/vst3` is already under `plugins`. Its `--self-test` gains a case where a change
  under the fixture reaches `krate_demo_fixture_tests`.
- **FR-080.** `tools/tidy-changed-files.js` `SCAN_ROOTS` (:38) gains `apps/krate-demo/fixture-plugin`, with a
  `--self-test` case. `apps/krate-demo/probes` stays outside both tools (Phase 1 DS3).
- **FR-081.** `tools/header-consumers.js`:
  - its git-status roots (:30) and path filter (:45) gain `apps/krate-demo/fixture-plugin`;
  - `area()` (:48-50) treats `apps/krate-demo/fixture-plugin/` as its own area. Like a plugin, it may include the
    shared areas, so the cross-area filter (:61) keeps a fixture TU's include of `plugins/shared/...`. Today that path
    maps to `shared`, which would let any shared TU "include" fixture headers;
  - it gains a `--self-test` (it has none), with cases that assert:
    - a fixture test TU is reported as a consumer of a modified fixture header;
    - a fixture test TU is reported as a consumer of a modified `plugins/shared/src/presentation/` header;
    - a `shared_tests` TU is not reported as a consumer of a fixture header.
- **FR-082.** `tools/run-clang-tidy.ps1` (`ValidateSet` :84) gains the target `krate-demo` (fixture `src` and
  `tests`). `all` includes it. `tools/run-clang-tidy.sh` is not changed: Krate Demo is Windows-only (FR-109). `shared` covers
  `plugins/shared/src/presentation/vst3`. Phase 5 adds the host to this same target (see Review notes). The compile
  database the presentation files are analysed from comes from an ON tree (R-OPT): `build/krate-demo-probes`, or
  `build/windows-ninja` configured ON only if that tree installs nothing (installs OFF, FR-112). Ruled 2026-12-16 (plan
  R-1): `build/windows-ninja`, reconfigured once ON with `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS`
  OFF, configure only (a Visual Studio tree writes no `compile_commands.json`).
- **FR-083.** `tools/run-cpu-tests.js` can time `krate_demo_fixture_tests` from an ON tree. The fixture is not built in
  `build/windows-x64-release` (FR-112), so the plan chooses one of: a `--bin build/krate-demo-probes/bin/Release` option
  on `run-cpu-tests.js`, or one case run by name through `tools/pin-perf-cores.ps1` on `build/krate-demo-probes`. A
  default run of `run-cpu-tests.js` (no suite named) neither fails nor builds for the fixture's absence from the main
  tree. The agent edits the file (it has no self-test) and may run `--check`, which runs no test (:57); only lane T, run
  by the main loop, runs the timing case.
- **FR-084.** `tools/lint-option-menu-popup.js` also scans `apps/krate-demo/fixture-plugin/src`, with a `--self-test`
  case. The popup probe's code, if any of it lives in the fixture, uses the callback form.
- **FR-085.** `tools/lint-audio-thread-allocations.js --self-test` and the lint itself pass with no new baseline
  entry and no change to its directory sets. If a presentation function lands on the audio path through an
  unresolved name, it is renamed; it is not marked `rt-alloc-ok`. **Ruling 2026-12-15 (user):** the `IBStream::write` override, whose name cannot change, is handled by the pre-sized response stream. `PresentationResponseStream` also implements `ISizeableStream` (`pluginterfaces/base/ibstream.h:72-84`); the controller adapter queries it on the response stream and calls `setStreamSize(bytes)` once before any `write` (no `ISizeableStream` = transport failure); `setStreamSize` does the one allocation (catches `std::bad_alloc`, returns `kOutOfMemory`); `write` copies into the reserved bytes and returns `kResultFalse` past the end, allocating nothing; `getStreamSize` reports the size. The lint's directory sets and baseline stay unchanged; no `presentation` exclusion.
- **FR-086.** `.github/workflows/ci.yml`:
  - the path filters (:10, :21 and the shared filter) gain `apps/krate-demo/fixture-plugin/**`;
  - (plan R-2, ruled 2026-12-16) one new job, `presentation-windows` (Windows only), configures the ON tree, builds
    `KrateDemoFixture`, `krate_demo_fixture_tests`, `krate_presentation_vst3` and `shared_tests` there, checks the
    build log with `tools/check-build-warnings.js`, and runs the tests in place (`ci-test-shard.js`, one shard), so the
    fixture bundle sits beside the test executable by construction (FR-007) and no build artifact (no executable, no
    bundle) is uploaded; the job's only upload is its shard log (`build/test-logs/`, `if: always()`), as `test-windows`
    does (plan §3.17, R-2 as ruled: "no artifact" names the alternative's binary hand-off, plan §13 R-2);
  - the job runs when the fixture, `plugins/shared` or infra changed; `build-windows` keeps its OFF target list;
  - the product legs keep `KRATE_PRESENTATION_API` OFF and the fixture and presentation tests are built and run in a
    Windows-only ON configuration (FR-116).
  The agent edits the file; only the user triggers CI. This wiring is interim: when Phase 5 adds the native build to
  `demo-ci.yml` (created by Phase 4), the fixture's legs move there and leave `ci.yml` in the same step (Review notes).
- **FR-087.** `lint-odr.js` (`plugins/*/src`, :31-35, unchanged) and the phase workflow's
  native lane run on the changed files and pass. The ODR search of FR-012 covers `apps/` by hand.
- **FR-088.** The phase's own native targets for the workflow (`native_targets` / `test_targets`,
  `krate-demo-phase.js:294-295`) are `krate_presentation_vst3`, `KrateDemoFixture`, `krate_demo_fixture_tests`,
  `shared_tests` and `krate_demo_host_spike`. All five build in the one phase tree, `build/krate-demo-probes` (DS13), configured with
  `KRATE_PRESENTATION_API=ON` (FR-112), passed as `args.build_tree`. None installs anything: the tree has `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and
  `VSTWORK_INSTALL_PRESETS=OFF`, and the fixture calls no install helper (FR-002).

### N. Requirements from the clarifications (2026-12-15)

- **FR-101.** The v1 realisation rule for popups and tooltips opened through the Presentation API (D7). It is written
  into the "Popups, tooltips and highlights" note of `presentation-api.md` (FR-065) in these words of substance:
  - every popup the API opens uses VSTGUI's generic in-frame menu: the plugin calls `setupGenericOptionMenu(true)`
    when its editor opens, as Iterum does (`plugins/iterum/src/controller/controller.cpp:855-871`), and does so for
    every menu, mouse use included, so there is no second widget per menu;
  - every tooltip the API shows is a plugin-drawn in-frame view, shown on `show_tooltip` and hidden on `hide_tooltip`;
  - a native option menu and a platform tooltip are never the realisation of an API-opened popup or tooltip.
  The fixture's own `controls.mode_popup` stays the plugin-drawn in-frame overlay (DS8), because its cases run in a
  headless frame that has no platform frame (`coptionmenu.cpp:540`); the generic menu itself is measured on the probe
  variant (FR-103) in lane W. The fixture's tooltip is the plugin-drawn view the rule names.
- **FR-102.** The freeze is gated on the generic menu. `P3-08` records lane W's verdict for realisation (b) by the
  FR-062 rule, and `P3-09` records the frame of (b). FR-101 is frozen into v1 only when the verdict is "does not block"
  and the frame shows the menu; otherwise FR-066 stops the spec for the user's ruling.
- **FR-103.** The probe variant of the fixture opens realisations (a) and (b) of FR-062 without any new wire field, and
  without a seam of DS6:
  - a second bundle target, `KrateDemoFixtureProbe` (its own class IDs), is built from the same fixture sources
    (`krate_demo_fixture_core` compiled a second time) with the compile definition `KRATE_DEMO_FIXTURE_PROBE_POPUPS`.
    The target exists only when `VSTWORK_BUILD_KRATE_DEMO_PROBES` is ON, which only the tree `build/krate-demo-probes`
    sets, and the definition is set on that target alone. It installs nothing (FR-002);
  - with the definition, the fixture schema adds two elements of type `popup`, `probe.native_popup` and
    `probe.generic_popup`, on the controls page, driven by the contract's own `open` and `close`: seven elements in
    all. `probe.native_popup` shows a native `COptionMenu` and `probe.generic_popup` the generic in-frame menu, each
    in the callback form of `popup()` (FR-084);
  - the gated `KrateDemoFixture` bundle and `krate_demo_fixture_tests` are compiled without the definition: their
    schema keeps exactly the five elements of FR-004, and no `probe.` element or code path exists in them;
  - lane W loads `KrateDemoFixtureProbe` for the popup measurements (FR-062) and the standard `KrateDemoFixture` for
    the FR-060 sequence.
- **FR-104.** The ABI of `IPresentationTransport` (FR-020) is one operation call:
  - the operation name is a NUL-terminated UTF-8 string, checked by exact comparison against the closed set of the
    eleven operation names of the contract; the request document follows (UTF-8, byte length);
  - a name outside that set (unknown, empty, null, another case, a trailing space) is a transport failure
    (FR-021): a `tresult` other than `kResultOk`, no provider call and an untouched response stream;
  - a later minor version may add an operation to the set and keeps the IID (DS10, DS11);
  - the v1 text scopes "there is no generic dispatch by method name" (`presentation-api.md:243`) to the C++ provider
    (`IPresentationProvider` has one typed method per operation) and says the transport dispatches by operation name
    over the closed set. The line is reworded accordingly (FR-068).
- **FR-105.** Lane P builds and loads its own `Profundum.vst3`, with nothing to install and nothing to unload:
  - it builds the target `Profundum` in `build/krate-demo-probes` (the phase tree, DS13, which has
    `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF`), capped (`-m:2 /nr:false`), and an
    up-to-date tree makes this a no-op;
  - it takes the SC-001 listing of the system locations before and after, and requires the two identical;
  - the main loop runs it (FR-107); it is not a user lane.
- **FR-106.** The fixture carries exactly one transport, candidate (a) only:
  - once `P3-01` is written, the minimal (b) `IMessage` and (c) plug-view candidate code is deleted from
    `apps/krate-demo/fixture-plugin/`, and nothing of it stays compiled in, behind an option or in a hidden case;
  - before the deletion, its sources are copied into `specs/krate-demo/probes/records/P3-01/candidates/`, and `P3-01`
    lists each copied file with its SHA-256;
  - `fixture-isolation.test.mjs` (FR-054) fails when a fixture source uses `IMessage`, `IConnectionPoint`, or a
    custom interface on the plug view.
- **FR-107.** Lanes T, P and W are run by the main loop, unattended, one at a time and alone. Each lane script
  (`specs/krate-demo-phase3/evidence/lane-<t|p|w>-*.mjs`) reads no stdin, asks no question, and exits 0 only when its
  record is complete and its pass rule holds. A precondition that fails (another build, gate, clang-tidy or agent run
  still executing; a missing tool; no interactive desktop for lane W) ends it non-zero with the reason named, never
  with a prompt. Only a step that physically needs the user's hands, host or account stays with the user: the CI
  triggers of SC-018.
- **FR-108.** What lane W needs to run with nobody at the machine:
  - the interactive Windows desktop of this machine; the script checks that the spike's window exists and lies inside
    the chosen monitor (`ddagrab` `output_idx`, recorded in `P3-09`) before it captures;
  - the spike opens its window topmost (the plan names the call), so a window of another application cannot cover it,
    and the crop rectangle is measured probe-side by window title with `window-rect.mjs` (Phase 1 ruling
    2026-12-14, confirmed 2026-12-15: no coordinate RPC on the spike);
  - the capture, the heartbeat, the requests and the judgement of frames (FR-064) need no input from a person, and no
    input event is synthesised (Safety).
- **FR-109.** Krate Demo is a Windows application (user ruling 2026-12-15). Every build, test, lane, CI leg and edge
  case of this phase targets Windows with MSVC: `build-windows`, `test-windows` and the ON job `presentation-windows`
  (ruling R-2, FR-077, FR-086) are the only CI legs it touches, and no macOS, Linux, WSL, X11 or run-loop-injection
  item exists in it.
- **FR-110.** The root `CMakeLists.txt` has the option `KRATE_PRESENTATION_API`, default OFF.
  - Configuring it ON on any OS but Windows is a `message(FATAL_ERROR ...)`.
  - ON adds the compile definition `KRATE_PRESENTATION_API=1` to the targets that use it (FR-111); OFF defines nothing.
  - The option replaces `VSTWORK_BUILD_KRATE_DEMO` (DS3): no option of that name exists.
- **FR-111.** Only with `KRATE_PRESENTATION_API` ON are these built: `krate_presentation_vst3`, every presentation test
  TU of `shared_tests` (Phase 2's `[presentation]` cases included) and the `presentation_contract_isolation` target,
  `KrateDemoFixture`, `KrateDemoFixtureProbe` (still also needing `VSTWORK_BUILD_KRATE_DEMO_PROBES`, FR-103),
  `krate_demo_fixture_core`, `krate_demo_fixture_tests` and the spike's presentation RPC methods (FR-027). With it OFF none
  of that code is compiled, `shared_tests` has no presentation case, and no presentation target exists in the tree.
- **FR-112.** Configured trees.
  - `build/krate-demo-probes` is configured with `-DKRATE_PRESENTATION_API=ON` (plus the DS13 flags).
  - `build/windows-x64-release`, the main tree that installs plugins, is never configured ON.
  - Every tree that is ON installs nothing: `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF`.
  - The plan states, for lane T, how the fixture case is timed from an ON tree (FR-083), and for clang-tidy, which ON
    tree supplies the compile database (FR-082).
- **FR-113.** The rule for product plugins (Phase 11 on), written into the "Threads" or "Packaging" note of
  `presentation-api.md`: a product plugin puts presentation code only in controller or editor code, inside
  `#if KRATE_PRESENTATION_API` blocks. Processor, DSP and anything `process()` reaches is never inside such a block, so
  the presentation build sounds identical to the published plugin. No product plugin changes in this phase.
- **FR-114.** A lint, `tools/lint-presentation-api-guard.js` (the plan may rename it), with `--self-test`, fails when
  `KRATE_PRESENTATION_API` appears in a processor, DSP or audio-path file: `dsp/include`, `plugins/*/src/processor` and
  every file the audio-thread lint treats as audio-capable. It is wired into the commit gate (`tools/hooks/guard-ci-gates.js`)
  and CI. Its self-test has a passing and a failing case for each of those three file classes.
- **FR-115.** A check, `tools/check-presentation-absent.js` (the plan may rename it), with `--self-test`, proves that a
  product bundle built with the option OFF contains no presentation code: the bytes of the presentation interface IID
  (derived from `kPresentationInterfaceUuid`, FR-073) are absent from the bundle's binary. Its self-test has a positive
  control (a binary containing the IID bytes fails the check) and a negative one. It runs on the `build-windows`
  bundles in CI (FR-116).
- **FR-116.** CI. `build-windows` and `test-windows` keep `KRATE_PRESENTATION_API` OFF for the product build, and
  FR-115 runs on those bundles. The fixture and presentation tests build and run in a Windows-only configuration with the
  option ON (a separate configure step or job; the plan chooses). macOS and Linux CI never configure it ON, and
  `shared_tests` there has no presentation case.
- **FR-117.** The earlier boundary sentence, that plugin-compiled presentation code stays plain portable C++ because the
  plugins ship on three OSes, is removed everywhere in this phase (spec, plan, tasks, `presentation-api.md`). Presentation
  code is Windows-only and has no portability requirement; it still uses VSTGUI abstractions where VSTGUI offers them.
- **FR-118.** The demo host loads the presentation build of a plugin by explicit path from its build tree. That build is
  never installed and keeps the plugin's real UID (it is the same plugin, not a variant with new class IDs). The fixture
  keeps its own class IDs (FR-001), because it is not a product plugin.

---

## Success Criteria

Agent-run (Windows, this machine; one heavy job at a time, capped):

- **SC-001.** With the tree configured `KRATE_PRESENTATION_API=ON` (FR-112), `KrateDemoFixture`, `krate_demo_fixture_tests`, `krate_presentation_vst3` and `shared_tests` build in
  the phase tree `build/krate-demo-probes` (DS13), together with `krate_demo_host_spike`, with zero warnings
  (`tools/check-build-warnings.js` on the build log reads 0), and no file is written outside the build tree. Checked
  by a recursive listing (path, size, modification time) of these locations, taken before the build, after the
  build, and after the SC-002 and SC-003 gate runs (where the editors open): the user VST3 folder
  (`%LOCALAPPDATA%\Programs\Common\VST3`), `%CommonProgramFiles%\VST3`, `%ProgramData%\Krate Audio` and
  `%APPDATA%\Krate Audio` (the settings location, `preset_paths.h:30`). All three listings are identical. A listing
  disturbed by other work on the machine (an install from another branch's build) is retaken as a fresh triple, the
  disturbance attributed in the record (T161 epoch 1: listings 4 to 6, `records/integration-close.md`).
- **SC-002.** `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --base 45f567b0 --filter
  '[krate-demo]~[.]~[performance]~[long]~[perf]~[benchmark]~[!benchmark]' krate_demo_fixture_tests` prints `GATE GREEN`
  (`run-gate.js:91-92` refuses a filter without the four timing exclusions; `--base` is the phase base once the phase
  is committed). Every FR-053 case is listed
  by `--list-tests`, `KrateDemoFixture_AutomationDuringPresentation` and `KrateDemoFixture_SinkReentryRejected`
  included. "Each case ran at least one assertion" is enforced by the executable itself: its own `main` builds a
  `Catch::Session` and turns on `WarnAbout::NoAssertions` in `ConfigData::warnings` (`catch_config.hpp:79`,
  `catch_interfaces_config.hpp:29`), so a case with no assertion fails its shard and the gate cannot print
  `GATE GREEN`. (`run-gate.js` passes no extra Catch2 arguments, so the setting lives in the executable.)
- **SC-003.** `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --base 45f567b0 --filter
  '[presentation]~[.]~[long]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests` prints `GATE GREEN`, including:
  - the codec round trip over every valid fixture (count equal to the fixture file count);
  - the IID case;
  - the Phase 2 cases on v1.
- **SC-004.** `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` and
  `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs` pass (v1 schemas, lock manifest, v0-remnant check,
  processor isolation).
- **SC-005.** DS7 counters, per case: run-gate.js shards cases across processes, so counters are never summed over
  the gate. Each mutating case asserts its own counter deltas (0 violations, at least 1 checked mutation), and
  `KrateDemoFixture_UiThreadCheckDetectsViolation` asserts exactly 1 violation under its guard. SC-005 is met by the
  SC-002 `GATE GREEN`, which includes those assertions.
- **SC-006.** `KrateDemoFixture_AudioThreadTakesNoPresentationLock`: 0 acquisitions on the audio thread, at least
  1,000 on the others, 1,000 operations completed and 0 rejected (FR-054 issuer protocol). Its negative control,
  `KrateDemoFixture_LockSeamDetectsAudioThreadAcquisition`, reports at least 1 audio-thread acquisition per lock.
  Both pass in the SC-002 gate.
- **SC-007.** ASan lane, agent-run, alone: `node tools/run-gate.js --bin build-asan/bin/Release --filter
  '[krate-demo][lifecycle]~[.]' krate_demo_fixture_tests` (the (L) cases of FR-053; Release with `/Zi` under
  `ENABLE_ASAN`, `tasks.md` T121 ruling 2 of 2026-12-16, because the SDK's and VSTGUI's directories offer no
  RelWithDebInfo; run by `specs/krate-demo-phase3/evidence/asan-lifecycle.mjs`) prints `GATE GREEN`, and a grep
  of its shard logs for `ERROR: AddressSanitizer` returns 0 lines. This proves no crash and no use-after-free. The
  leak half of FR-044 is the live-object and reference-count assertions of `KrateDemoFixture_DestroyDuringRequests`,
  which pass in this run and in the SC-002 gate. Ruling 2026-12-15: it stays agent-run (T091); the ASan build is a
  build, not a measurement, and the run is alone and capped.
- **SC-009.** `KrateDemoFixture_TimerDrivenCompletionWin32` passes in the SC-002 gate: a delayed operation reaches
  `completed` through the VSTGUI timer with no explicit drain, the drain ran on the UI thread, and no pump loop hit
  its 10 s deadline.
- **SC-010.** clang-tidy on the changed files (`./tools/run-clang-tidy.ps1 -Target krate-demo` and `-Target shared`,
  changed-file mode) reports 0 warnings. The self-tests of `affected-tests.js`, `tidy-changed-files.js`,
  `header-consumers.js`, `lint-option-menu-popup.js`, `lint-audio-thread-allocations.js` and `check-records.mjs` pass.
- **SC-011.** The `presentation_contract_isolation` target compiles. A grep of `presentation_contract.h` and
  `presentation_wire_codec.h` for `pluginterfaces/`, `public.sdk/`, `vstgui` and `nlohmann` returns 0 lines.
- **SC-012.** `node apps/krate-demo/probes/checks/check-records.mjs` (default mode, FR-078) exits 0, and every pending
  value it prints is `pending: lane T|P|W` or `pending: CI <job>` on a CI row. Its self-test passes, including the
  new FR-078 cases. The `--final` run closes after the lanes and CI (pending-lane until then).
- **SC-013.** `P3-01` names the chosen transport and records, for the chosen candidate, check rows 1 to 8 of FR-014
  each passing with its measured result, and for each of the two rejected candidates at least one failed check row
  with its measured result.
- **SC-019 (added in review).** Spike, headless, agent-run (installs nothing, no window: `--mode headless --transport
  stdio`, as P1-01 ran it, results.md:18-23). On the build-tree `build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3`
  loaded by explicit path, a script under `specs/krate-demo-phase3/evidence/` drives the spike's stdio RPC and
  requires:
  - `presentation_supported` answers `true`;
  - `presentation_call` returns schema-valid response documents for the six editor-independent operations
    (`negotiate_presentation_version` returning `{1,0}`, `get_presentation_capabilities`, `get_lifecycle_status`,
    `get_presentation_schema`, `get_operation_status`, `cancel_operation`);
  - `perform_presentation_action` `select` returns the `editor_unavailable` error document, because headless mode
    opens no editor (`rpc_methods.cpp:380-384`);
  - the spike's thread log shows every presentation call entering on the RPC thread, which differs from the
    spike's UI thread, with no crash, no hang (10 s per call) and an answer that does not wait for the UI thread
    (DS12). Recorded in `P3-11`. The editor-dependent half (select / open / close / highlight with GUI mutations on
    the UI thread) needs window mode and stays in lane W (SC-015).

- **SC-020 (probe variant, FR-103).** In the SC-002 gate, `KrateDemoFixture_GatedSchemaHasFiveElements` reads
  `get_presentation_schema` from `KrateDemoFixture` and requires exactly the five elements of FR-004 and no id that
  starts with `probe.`. A grep of the fixture's CMake files finds `KRATE_DEMO_FIXTURE_PROBE_POPUPS` only on the
  `KrateDemoFixtureProbe` target and its core. In the phase tree `KrateDemoFixtureProbe` builds with zero warnings, and
  lane W records its `get_presentation_schema` as exactly seven elements in `P3-08`.
- **SC-021 (transport ABI, FR-104).** A `[presentation][vst3]` case, `Presentation_TransportOperationNames`, drives a
  test provider through the plugin-side adapter: each of the eleven names reaches the provider once; an unknown, an
  empty, a null, a differently-cased and a trailing-space name each return a `tresult` other than `kResultOk`, call no
  provider method and leave the response stream untouched. It passes in the SC-003 gate. A grep of `presentation-api.md`
  finds the sentence "There is no generic dispatch by method name" only in the scoped form of FR-104.
- **SC-022 (one transport, FR-106).** `specs/krate-demo/probes/records/P3-01/candidates/` holds the copied (b) and (c)
  sources, each listed in `P3-01` with its SHA-256, and the listed hashes equal the files. `fixture-isolation.test.mjs`
  passes in the SC-004 run with its rule that no fixture source uses `IMessage`, `IConnectionPoint` or a custom
  plug-view interface.
- **SC-023 (Windows only, FR-109).** `git diff a7bcea25 -- .github/workflows/ci.yml` has hunks only in the path
  filters, `build-windows`, `test-windows` and the ON configuration of FR-116, and `git diff a7bcea25 --stat` lists no change to
  `tools/run-clang-tidy.sh` and no file under `tests/test_helpers/`.
- **SC-024 (realisation rule text, FR-101).** `presentation-api.md` carries the FR-101 rule: a grep finds
  `setupGenericOptionMenu(true)` and the sentence that an API-opened tooltip is a plugin-drawn in-frame view, in its
  "Popups, tooltips and highlights" note.
- **SC-025 (option, FR-110, FR-112).** `CMakeLists.txt` declares `option(KRATE_PRESENTATION_API ... OFF)` and a
  `FATAL_ERROR` when it is ON and `WIN32` is false (a grep finds both; a `cmake -P` script case on a non-Windows
  `CMAKE_SYSTEM_NAME` sees the error). Configuring `build/krate-demo-probes` shows `KRATE_PRESENTATION_API:BOOL=ON` in its
  `CMakeCache.txt`, and `build/windows-x64-release`'s cache shows OFF or no entry. No option `VSTWORK_BUILD_KRATE_DEMO`
  exists (grep returns 0).
- **SC-026 (nothing compiled when OFF, FR-111).** In a tree configured OFF (the plan names it; it installs nothing),
  `shared_tests` builds and `shared_tests --list-tests "[presentation]"` lists 0 cases; the targets
  `krate_presentation_vst3`, `KrateDemoFixture`, `KrateDemoFixtureProbe`, `krate_demo_fixture_tests` and
  `presentation_contract_isolation` are absent from the generated build system; the compile commands contain no
  `KRATE_PRESENTATION_API=1`. In the ON tree the same listing shows every Phase 2 and Phase 3 `[presentation]` case.
- **SC-027 (guard lint, FR-113, FR-114).** `node tools/lint-presentation-api-guard.js` exits 0 on the tree and its
  `--self-test` passes, including a failing case for each of a processor file, a DSP file and an audio-path file that
  mentions `KRATE_PRESENTATION_API`. `tools/hooks/guard-ci-gates.js` and `ci.yml` invoke it with `--self-test`.
- **SC-028 (bundle check, FR-115).** `node tools/check-presentation-absent.js --self-test` passes (positive and negative
  control). Run on a bundle built with the option OFF it exits 0 (no IID bytes). The same check on
  `KrateDemoFixture.vst3` built ON fails, which proves it can see the interface. `ci.yml` runs it on the
  `build-windows` bundles.
- **SC-029 (CI configuration, FR-116, FR-117, FR-118).** `git diff a7bcea25 -- .github/workflows/ci.yml` shows the product
  build with no `KRATE_PRESENTATION_API=ON`, one Windows-only ON configuration, and no `KRATE_PRESENTATION_API=ON` in any
  macOS or Linux job. A grep of the spec, plan, tasks and `presentation-api.md` finds no sentence that plugin-compiled
  presentation code stays portable or ships on three OSes. The spike and the plan's host-loading text name the
  presentation build by explicit build-tree path, never an install location, and the real UID.

Lanes (run by the main loop, unattended, one at a time and alone; FR-107):

- **SC-008.** Lane T, timing. `specs/krate-demo-phase3/evidence/lane-t-timing.mjs`:
  1. checks, from the process list, that no build, gate, clang-tidy or other agent run is executing, and ends non-zero
     if one is (it asks nobody);
  2. checks that the executable in the ON tree `build/krate-demo-probes/bin/Release` (FR-112) is fresh (the FR-083 form
     the plan chose). If it is stale or missing it builds `krate_demo_fixture_tests` there, capped (`-m:2 /nr:false`;
     installs OFF), and checks again. It never builds the fixture in `build/windows-x64-release`;
  3. times the case alone from that tree: `node tools/run-cpu-tests.js --no-long --base a7bcea25` with the FR-083
     `--bin` option, or, if the timing reach does not select the case (state, controller and editor work never seed it),
     that one case by name through `tools/pin-perf-cores.ps1` (ruling 2026-12-15); a case that did not run is a fail,
     never a pass;
  4. copies the case's printed numbers (FR-055) into the `P3-06` record.
  Pass: `KrateDemoFixture_PresentationDoesNotDelayProcess` passes: the measured p99.9 is at or below the DS9 bar (1.5 x
  the largest of the three baseline p99.9 values, N = 20,000, K = 64), 1,000 operations completed and 0 rejected. If
  it fails, the script re-runs it once alone after the machine idles before the result is treated as a defect (root
  `CLAUDE.md`). Until the lane runs, `P3-06` reads `pending: lane T` and the SC-008 compliance row is `pending-lane`.
- **SC-014.** Lane P, `evidence/lane-p-profundum.mjs`: builds `Profundum` in `build/krate-demo-probes` (FR-105), then
  the spike and `KrateDemoFixture_ProfundumNotSupported` on `build/krate-demo-probes/VST3/Release/Profundum.vst3`
  report `kNoInterface` and "not supported", with the plugin still processing (P1-01 checks pass). The SC-001 listing
  of the system locations is identical before and after the lane. Recorded in `P3-07`.
- **SC-015.** Lane W, `evidence/lane-w-window.mjs` (FR-108):
  - for each popup realisation (a, b, c), the FR-062 record is complete: `popup()` return time or "not returned",
    the `echo_ui` p95 and maximum in the 5 s window, the `highlight` / `clear_highlight` completion pass or fail, how
    it closed, and the blocks / does-not-block verdict by the FR-062 rule;
  - the verdict for (b) is "does not block" and its frame shows the menu (FR-102);
  - the main loop's yes / no per frame for popup, tooltip and highlight, cropped and whole-monitor, is recorded
    (FR-064);
  - the FR-060 sequence completes with every presentation call entering on the RPC thread and every GUI mutation on
    the UI thread in the spike's thread log.
  Recorded in `P3-08`, `P3-09`, `P3-11`.

Windows CI (closes when the user's CI run is green; the job is named):

- **SC-018.** Windows, the ON configuration of FR-116 (build and test legs): `KrateDemoFixture`,
  `krate_demo_fixture_tests`, `krate_presentation_vst3` and `shared_tests` build with zero warnings, and the fixture
  and `[presentation]` cases pass in CI's environment. They build and run in place in the
  `presentation-windows` job (FR-086, plan R-2 ruled 2026-12-16), where the bundle sits beside the test executable as
  FR-007's resolution rule expects.

---

## Lanes (run by the main loop)

The main loop, not the user, runs lanes T, P and W (FR-107), after the build stage's gates are green, one at a time
and alone; the build stage's implementer never runs one. Each lane is a non-interactive script under
`specs/krate-demo-phase3/evidence/` with an entry in `specs/krate-demo-phase3/evidence/lanes.md` (Phase 2's format).
Its C++ case is hidden (`[.]` plus the tag named), except lane T's, which carries `[performance]` and is kept out of
every gate by the performance filter (FR-055). Only the CI triggers stay with the user (their account).

| Lane | Script | Why a lane, not a gate | What it does | Fills |
|---|---|---|---|---|
| T, timing | `evidence/lane-t-timing.mjs` | A CPU-budget case needs an idle machine (root `CLAUDE.md`) and the CPU lane is not a build-stage step (`krate-demo-phase.js:419`, :708) | The SC-008 steps: refuse if anything else runs; the stale-or-missing check of `krate_demo_fixture_tests` in `build/krate-demo-probes/bin/Release` and a capped rebuild there if needed (never in `build/windows-x64-release`, FR-112); then the timing case alone through the FR-083 route (`run-cpu-tests.js` with `--bin build/krate-demo-probes/bin/Release`, or the one case by name through `tools/pin-perf-cores.ps1`), exactly as SC-008 steps 2 and 3 say; copies the FR-055 numbers into the record | `P3-06`, SC-008 |
| P, Profundum not supported | `evidence/lane-p-profundum.mjs` | The product plugin is built and loaded only here, never in a gate (Safety) | Builds `Profundum` in `build/krate-demo-probes` with installs OFF (FR-105), lists the system locations before and after, then runs the single hidden case by its name, `krate_demo_fixture_tests "KrateDemoFixture_ProfundumNotSupported"` (root `CLAUDE.md`: a direct run only for "a single case by name"), and the spike's `presentation_supported` on the bundle | `P3-07`, SC-014 |
| W, window, popup and capture | `evidence/lane-w-window.mjs` | A real window on the desktop, and a recording (FR-108) | Builds nothing. Runs the spike from `build/krate-demo-probes` in window mode on the build-tree `KrateDemoFixtureProbe.vst3` and `KrateDemoFixture.vst3`, then the FR-060 and FR-062 to FR-064 steps with FFmpeg 9.1 `ddagrab` (cropped and whole monitor). Writes frames, hashes and timings; the main loop judges each frame | `P3-08`, `P3-09`, SC-015 |
| CI | none (the user triggers) | Every CI trigger is the user's account | The Windows CI legs | SC-018, `pending: CI <job>` rows |

Only the ASan lane (SC-007) and the headless spike run (SC-019) are build-stage runs, each alone, because they build
and run only the fixture, its tests and the spike, which install nothing and open no window.

---

## Contracts

| Contract | Version | Writer | Reader | Where the version is checked |
|---|---|---|---|---|
| Presentation API, C++ (`presentation_contract.h`) | 1.0 (from 0.1) | Phase 3 | The fixture provider; Phase 11 (Profundum); Phase 17 (helper, conformance probe) | `negotiatePresentationVersion` (major exact, minor ≤); every response carries `apiVersion`; DS11 lock |
| Presentation API, wire (15 schemas, `urn:krate-demo:presentation:v1:<stem>`) | 1.0 | Phase 3 | Host-side adapter (codec), the spike, Phase 5 host, Phase 12 | `$id` major segment; `apiVersionV1` required on every response except negotiate; Ajv in `presentation-wire.test.mjs`; codec decode rejects another major |
| VST3 transport interface (`IPresentationTransport`, IID from the v1 UUID) | tied to API major 1 | Phase 3 (`plugins/shared/src/presentation/vst3/`) | The host-side adapter | `queryInterface` with the v1 IID: a plugin of another major answers `kNoInterface`. The IID equality case (FR-073) |
| Fixture presentation schema | `schemaRevision` 1 | The fixture | Fixture tests, the spike, Phase 5 / 12 tests | `get_presentation_schema` guards (`schema_revision_mismatch`) |
| Probe entry layout (`results.md`) | Phase 1 layout, extended to P3 | Phase 3 | `check-records.mjs` | Heading and field regexes in `check-records.mjs` |

No demo-file schema exists yet, so `FORMAT.md` is not touched.

---

## Safety

- **Never the user's real setup.**
  - The fixture and every test load a plugin from the build tree by explicit path, never from a system VST3 folder
    (FR-007).
  - No test writes to a system plug-in folder, ProgramData or the user's settings. Editors open inside
    `ScopedSettingsDirRedirect`, and the fixture never calls `enableZoom` (FR-004, FR-008).
  - Test output goes to a temporary directory the test removes (FR-009).
  - Building the fixture installs nothing (FR-002, SC-001), and SC-001 checks the system VST3 folders,
    `%ProgramData%\Krate Audio` and `%APPDATA%\Krate Audio` around the build and the gate runs.
- **Never a product-plugin bundle build in a gate.** Profundum is built and loaded only by lane P, in the phase tree
  `build/krate-demo-probes` with installs OFF (FR-105). No product plugin's code, parameters, state or `process()`
  changes, and no product plugin links `krate_presentation_vst3`.
- **Semantic, never positional.**
  - No screen coordinate appears in the fixture schema, the wire documents, the spike's presentation RPC methods or
    any record field that drives behaviour.
  - Frame crops in lane W are recorder parameters, never contract data.
  - No input injection anywhere: the spike drives the editor only through the Presentation API, and the lane-W close
    timer of FR-062 ends a menu without any synthesised keyboard or mouse event.
- **No AI inside.** No model, speech or MCP dependency. No outbound network call: the spike's existing local stdio
  channel only, and FFmpeg writes to local files.
- **Threads.**
  - Every GUI mutation runs on the UI thread (DS7, SC-005).
  - Nothing runs on, waits for or blocks the audio thread (FR-049, SC-006, SC-008).
  - The plugin is authoritative for its UI state; the host only requests.
- **Crash containment.** A transport failure is a `tresult`, and a contract failure is an error document. No exception
  crosses the module boundary (FR-020, FR-021). A malformed request document cannot crash the plugin (FR-025, codec
  fuzz rows over the invalid fixtures).
- **Bounded resources.** The limits are 256 non-terminal operations, 256 kept records, and the request-size bounds of
  `PresentationLimits`, which the transport checks before decoding (FR-021).
- **Machine load.** One heavy job at a time: builds `-m:2 /nr:false`, gates `--share 4`, the ASan lane and the
  headless spike run each alone; the lanes (T, P, W) are run by the main loop one at a time and alone, lane T with
  nothing else on the machine (FR-107).

---

## Edge cases

| Case | Expected |
|---|---|
| Request before `createView` | Five editor-dependent operations fail `editor_unavailable`; six answer (FR-042) |
| Request while the editor is being destroyed, from another thread | No crash, no ASan report; the operation ends `cancelled` / `editor_closed` or fails `editor_unavailable`, depending on which side of the destruction it lands (FR-044, SC-007) |
| Editor destroyed with operations pending | All end `cancelled`, reason `editor_closed`, no event, records kept (FR-045) |
| Editor recreated | Default state; identifiers continue; no stale highlight, popup, tooltip or operation (FR-045) |
| Controller `terminate` with operations pending, sink registered | All resolved first; the sink is not called after `setPresentationEventSink(nullptr)` returns (FR-046) |
| Host sink calls back into a mutating operation | Not allowed by the contract (presentation_contract.h:437); the plugin-side adapter rejects the call with the error document `action_execution_failed`, reason `reentrant_call`, with no deadlock and no state change (FR-089, `KrateDemoFixture_SinkReentryRejected`) |
| Transport called off the host's UI thread | Allowed by DS12; queries answer from the snapshot, mutations are queued for the UI thread (FR-014 check 5, SC-019). If refuted, the DS12 fallback and FR-066 apply |
| Popup realisation that never closes in lane W | The close timer ends the menu at the end of the 5 s window; if it is still not closed 60 s later the lane script records "not closed" as a fail and ends the spike through P1-22's containment (FR-062) |
| Pump loop of a timer-driven case never completes | The case FAILs at its 10 s deadline instead of hanging the shard (FR-058) |
| Plugin without the interface (Profundum) | `kNoInterface`; the host reports "not supported" and continues without presentation (FR-028, SC-014) |
| Plugin of another API major | Its interface has a different IID, so `kNoInterface`; if negotiated through a v0-style plugin, `unsupported_api_version` (FR-071) |
| 257th pending operation | `too_many_pending_operations` (FR-053); the FR-054 issuer keeps at most 64 in flight, so the 1,000-operation runs never hit it |
| Operation past `timeoutMs` | `failed`, `operation_timeout` (FR-041) |
| `cancel_operation` on a terminal or unknown id | `alreadyTerminal`, or the unknown-operation error of v0 (FR-051) |
| No-op (select the tab already selected) | Success, no state event, terminal event fires (FR-034) |
| Tab switch away from the page with an open popup, a highlight and a shown tooltip | Popup closed, highlight cleared, tooltip hidden, all reported `visible: false` (FR-035) |
| Highlight on a hidden element | `element_unavailable` (FR-051) |
| Malformed, oversized or wrong-major request document | Contract error document; no crash (FR-021, FR-025) |
| Request on the audio thread | Not supported by the contract; the fixture's processor never makes one (FR-003, FR-054) |
| Native option menu opened from code (lane W) | Measured on the probe variant `probe.native_popup` only; the fixture's API path never uses it (DS8, FR-061, FR-062, FR-103) |
| Generic in-frame menu blocks, or its frame shows no menu (lane W) | The freeze does not proceed; the spec stops for the user's ruling (FR-066, FR-102) |
| Operation name outside the closed set of eleven (empty, null, other case, trailing space) | Transport failure, no provider call, response stream untouched (FR-104, SC-021) |
| Fixture source still holds (b) or (c) transport code after `P3-01` | `fixture-isolation.test.mjs` fails (FR-106, SC-022) |
| Lane precondition fails (another job running, no interactive desktop) | The lane script ends non-zero naming the reason; it never prompts (FR-107) |
| Headless frame with no platform frame | The fixture's popup path never calls `COptionMenu::popup` (`coptionmenu.cpp:540`) (FR-061) |
| CI shard job without the fixture bundle | Prevented by FR-086 |
| `KRATE_PRESENTATION_API` ON on macOS or Linux | Configure `FATAL_ERROR` (FR-110) |
| Product build (option OFF) | No presentation target, no presentation `shared_tests` case, no presentation IID in the bundle (FR-111, FR-115, SC-026, SC-028) |
| `KRATE_PRESENTATION_API` in a processor, DSP or audio-path file | The guard lint fails (FR-114, SC-027) |
| `run-cpu-tests.js` default run in a tree without the fixture | No failure for the missing fixture executable (FR-083) |
| Bundle path resolves outside the build tree | The case fails before loading (FR-007) |
| Build-tree `Profundum.vst3` absent or stale | Lane P builds it itself in `build/krate-demo-probes` with installs OFF (FR-105); a path outside that tree fails before loading (FR-059) |

---

## New components

| Component | Path | Kind |
|---|---|---|
| Fixture plugin bundle `KrateDemoFixture` | `apps/krate-demo/fixture-plugin/` (`CMakeLists.txt`, `src/`, `resources/editor.uidesc`) | VST3 bundle, never installed |
| Fixture core library `krate_demo_fixture_core` | `apps/krate-demo/fixture-plugin/src/` | STATIC (DS5) |
| `FixtureUiDispatcher`, `FixtureOperationTracker`, `FixturePresentationSnapshot` (FR-030) | `apps/krate-demo/fixture-plugin/src/`, in `krate_demo_fixture_core` only; never in `krate_presentation_vst3` or `plugins/shared/` | Fixture code (the shared helper is Phase 17's) |
| Test-only seams: `ScopedExpectedUiThreadViolation` (DS7), lock-identity seam and live-object counters (FR-054, FR-044) | `apps/krate-demo/fixture-plugin/src/` (compiled for tests) and `apps/krate-demo/fixture-plugin/tests/` | C++ |
| Headless spike check (SC-019) | `specs/krate-demo-phase3/evidence/` (a Node script) | Node |
| Fixture tests `krate_demo_fixture_tests` | `apps/krate-demo/fixture-plugin/tests/` | Catch2 executable |
| Probe variant bundle `KrateDemoFixtureProbe` (FR-103) | `apps/krate-demo/fixture-plugin/` (`KRATE_DEMO_FIXTURE_PROBE_POPUPS`), built only when `VSTWORK_BUILD_KRATE_DEMO_PROBES` is ON | VST3 bundle, never installed |
| Candidate sources of `P3-01` (FR-106) | `specs/krate-demo/probes/records/P3-01/candidates/` | Copied C++ evidence, not built |
| Fixture isolation check | `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` | `node --test` |
| Transport library `krate_presentation_vst3` | `plugins/shared/src/presentation/vst3/` + `presentation_wire_codec.{h,cpp}` | STATIC (DS4) |
| `IPresentationTransport` + sink interface | `plugins/shared/src/presentation/vst3/` | VST3 FUnknown interfaces |
| Plugin-side adapter, host-side adapter | `plugins/shared/src/presentation/vst3/` | C++ |
| Transport and codec cases | `plugins/shared/tests/` (`[presentation][vst3]`) | `shared_tests` cases |
| Spike presentation RPC methods | `apps/krate-demo/probes/host-spike/src/` | Probe code |
| v1 lock manifest | `apps/krate-demo/contracts/presentation/v1.lock.json` | JSON |
| Root option `KRATE_PRESENTATION_API` (replaces `VSTWORK_BUILD_KRATE_DEMO`) | `CMakeLists.txt` | CMake |
| Guard lint and bundle check (FR-114, FR-115) | `tools/lint-presentation-api-guard.js`, `tools/check-presentation-absent.js` (names may change in the plan), each with `--self-test` | Node |
| Lane scripts and lane register | `specs/krate-demo-phase3/evidence/lane-t-timing.mjs`, `lane-p-profundum.mjs`, `lane-w-window.mjs`, `lanes.md` | Node, Markdown |
| P3 probe entries and records | `specs/krate-demo/probes/results.md`, `specs/krate-demo/probes/records/P3-NN/` | Markdown, JSON, PNG |

Working class names (the ODR search at `a7bcea25`, `grep -rl "\b<Name>\b" dsp plugins tests tools apps`, returned 0
hits each): `IPresentationTransport`, `PresentationControllerAdapter`, `PresentationHostAdapter`,
`FixtureUiDispatcher`, `FixtureOperationTracker`, `FixturePresentationSnapshot`, `ScopedExpectedUiThreadViolation`,
`FixtureController`, `FixtureProcessor`, `FixtureEditor`. The earlier working names `PresentationUiDispatcher` and `PresentationOperationTracker` are dropped: their
`Presentation` prefix read as the shared helper that Phase 17 owns.

---

## Open questions

None. The roadmap defers no decision to this spec. The DS1 to DS13 decisions above are this spec's own; the user ruled
on DS9 (the audio-bar statistic, margin, N and K) and on every clarification question (see Clarifications). The user ruled R-OPT (DS14) on 2026-12-15. Q1 / D1
is open for the user (hosting.md:216), but it is not deferred to this phase, and nothing here depends on it.

---

## Review notes

- The roadmap's D1 row (line 374) reads "Q1, ruled", while hosting.md records D1 "pending: the user's Q1 decision"
  (:216, P1-24). Phase 3 uses the dedicated spike either way. The mismatch is noted here and is not resolved by this
  phase.
- Lane W measures Windows, the only platform of Krate Demo and the one the spike runs on.
- Phase 2's comment in the header (:4-6) about `affected-tests.js` not scanning `apps/` stays true for the wire schemas
  (`apps/krate-demo/contracts`), which FR-079 does not add. The comment is updated to say the fixture is now scanned.

Review round 1 (2026-12-15), the decisions behind the revision:

- **The CPU lane is not a build-stage step (SC-008, lane T).** The first draft made the timing lane agent-run. The roadmap lists
  "the CPU lane" among the lanes no agent runs (`Krate-demo-roadmap.md:616-619`), and the workflow agrees
  (`krate-demo-phase.js:419`, :708, :366). SC-008 is lane T; `P3-06` reads `pending: lane T` until it runs. Only the
  ASan lane and the headless spike run are build-stage runs. The user's ruling of 2026-12-15 puts lane T in the main
  loop's hands (FR-107): no build-stage agent runs it, and nobody has to be at the machine.
- **Phase 3 takes the fixture half of a Phase 5 item (roadmap :977-978).** Phase 5 lists "Root `CMakeLists.txt` gains
  `apps/krate-demo/host` and `apps/krate-demo/fixture-plugin` behind an option; `tools/run-clang-tidy.ps1` and `.sh`
  gain a `demo-host` target; `demo-ci.yml` gains the native build". Phase 3 needs the fixture now, so it takes the
  fixture half: the option `KRATE_PRESENTATION_API` (DS14), the clang-tidy target (FR-082) and the CI wiring
  (FR-086). To prevent a duplicate in Phase 5:
  - Phase 5 adds `apps/krate-demo/host` under the same option, not a second one;
  - the clang-tidy target is named `krate-demo`, not the roadmap's `demo-host`, because it covers the fixture as well
    as the host. Phase 5 adds the host's directories to this target and creates no second target;
  - the fixture's CI legs sit in `ci.yml` only until Phase 5 adds the native build to `demo-ci.yml` (created by
    Phase 4); that step moves them and removes them from `ci.yml`.
- **No leak claim rests on MSVC ASan.** MSVC ASan does no leak detection (`/fsanitize=leak` is listed among
  sanitizers "for the future", https://learn.microsoft.com/en-us/cpp/sanitizers/asan, updated 2026-07-09). FR-044's leak half is therefore the in-test
  live-object counters and reference counts.
- **DS9 (ruled).** The draft's bar (2 × the largest single baseline call, gated on the single largest measured
  call) measured OS jitter. The revision gates p99.9 over a fixed, paced workload, against 1.5 × the baseline p99.9,
  and records the full baseline distribution. The statistic, the margin, N and K are this spec's choices, not roadmap
  numbers; the user ruled them as written on 2026-12-15.
- **The headless spike check (SC-019) is narrower than the review suggested.** The review asked for
  `select` / `open` / `close` / `highlight` documents and GUI mutations on the UI thread in `--mode headless`. The
  spike refuses every editor method outside window mode (`rpc_methods.cpp:380-384`), so headless the editor-dependent
  operations can only answer `editor_unavailable`. SC-019 proves what headless mode can: the six editor-independent
  operations, the `editor_unavailable` answer, and the off-thread entry. The GUI-mutation half stays in lane W.
  Changing the spike so headless mode opens an editor was not done: Phase 1 defined headless as "no window", and the
  in-process FR-056 case already proves the editor-dependent sequence through the transport.
- **The phase's build tree is `build/krate-demo-probes` (DS13).** The draft built the spike in a second tree that
  the phase workflow could not reach, since it builds in one tree (`krate-demo-phase.js:594-599`). The whole phase
  now builds there, through `args.build_tree`, so SC-001 to SC-003 name that tree and `--bin`.
- **The re-entry error is a contract document, not a `tresult` (FR-089).** Both review lenses asked for a named
  error. FR-021 keeps `tresult` for transport failures only (null pointer, unknown operation, unwritable stream). A
  re-entrant call is a host's misuse of the contract, so it is a contract failure: `action_execution_failed` with the
  reason `reentrant_call`.

---

## Clarifications

### Session 2026-12-15

The user ruled on every clarification question of the clarify scan. One line per question: the question, the decision,
and the enforcing ids.

- Q1, which bar does `KrateDemoFixture_PresentationDoesNotDelayProcess` gate on? A: DS9 as written, the measured
  p99.9 of N = 20,000 paced 128-sample `process()` calls at 48 kHz at or below 1.5 x the largest of three baseline
  p99.9 values, K = 64 operations in flight. [FR-055, SC-008]
- Q2, what realisation rule does v1 give API-opened popups and tooltips? A: popups use VSTGUI's generic in-frame menu
  (`setupGenericOptionMenu(true)` at editor open, as Iterum does) for every menu, mouse use included; tooltips use a
  plugin-drawn in-frame view on `show_tooltip`; confirmed by lane W's (b) verdict "does not block". [FR-065, FR-068,
  FR-101, FR-102, SC-015, SC-024]
- Q3, how does lane W open the native and generic menus inside the fixture? A: a probe build variant, a compile
  definition set only in `build/krate-demo-probes`, adds `probe.native_popup` and `probe.generic_popup`, opened through
  the contract's own `open` action; no new wire field; the gated headless schema keeps the five elements of FR-004.
  [FR-062, FR-103, SC-020]
- Q4, what ABI shape does `IPresentationTransport` have? A: one call taking the operation name as a UTF-8 string,
  checked against the closed set of eleven, plus the request document; an unknown name is a transport failure
  (FR-021); the v1 text scopes "no generic dispatch" to the C++ provider and rewords `presentation-api.md` line 243.
  [FR-020, FR-021, FR-068, FR-104, SC-021]
- Q5, what is the scope of the v0-remnant check? A: it scans only the live trees `apps/krate-demo/`, `plugins/`,
  `tests/`, `tools/` and `specs/krate-demo/contracts/`, minus the "Changes from v0" section; every
  `specs/krate-demo-phase*/` directory is history and is never rewritten. [FR-074, SC-004]
- Q6, which `Profundum.vst3` does lane P load? A: one built in the phase tree `build/krate-demo-probes` with
  `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` OFF: nothing installs, nothing to unload, a single
  allowed root; the main loop builds and runs it itself, it is not a user lane. [FR-059, FR-105, SC-014]
- Q7, what happens to the minimal (b) `IMessage` and (c) plug-view candidate code after `P3-01`? A: it is deleted from
  the fixture and its sources are copied into `specs/krate-demo/probes/records/P3-01/candidates/` as evidence; the
  fixture carries one transport. [FR-013, FR-106, SC-022]
- Q8, platforms. A: user ruling 2026-12-15, Krate Demo is a Windows-only application. Every macOS, Linux, WSL,
  X11 / xvfb, main-run-loop, GCC / clang, check-portability and cross-platform requirement, SC, lane, edge case, case
  and CI item is removed from this spec; SC-016 and SC-017 and their cases (the X11 and macOS timer cases, the
  `FakeX11PlugFrame` move) are deleted and their ids are not reused; SC-018 stays as Windows CI only, and the fixture
  bundle is uploaded beside the test binaries keeping the relative layout FR-007 expects (option A, Windows only).
  [FR-058, FR-082, FR-086, FR-109, SC-018, SC-023]
- LANES, who runs the lanes? A: the main loop, not the user, unless a step physically needs the user's hands, host or
  account. Lanes P (Profundum not supported) and T (timing through `run-cpu-tests`) are main-loop lanes; lane W (real
  window and `ddagrab` capture on this Windows desktop) is a main-loop lane too, described so that it runs unattended.
  [FR-062, FR-064, FR-077, FR-078, FR-107, FR-108, SC-008, SC-014, SC-015]
- R-OPT, is the Presentation API optional? A: user ruling 2026-12-15, yes, and Windows-only, so published plugins carry no
  presentation code. (1) Root option `KRATE_PRESENTATION_API`, default OFF, ON on any OS but Windows is a FATAL_ERROR, ON
  adds `KRATE_PRESENTATION_API=1`. (2) Only with ON are built `krate_presentation_vst3`, every presentation test TU of
  `shared_tests` (Phase 2's cases and `presentation_contract_isolation` included), `KrateDemoFixture`,
  `KrateDemoFixtureProbe`, `krate_demo_fixture_tests` and the spike's presentation RPC; with OFF (every product build, the
  main tree `build/windows-x64-release`, every macOS and Linux CI leg) none is compiled. (3) `build/krate-demo-probes` is
  configured ON, `build/windows-x64-release` never; the plan decides how lane T times the fixture case from an ON tree
  and which ON tree supplies clang-tidy's compile database (`build/windows-ninja` only if it installs nothing). (4) Product
  plugins (Phase 11 on) put presentation code only in controller or editor code inside `#if KRATE_PRESENTATION_API`; the
  processor, DSP and the audio path never; Phase 3 adds the guard lint and the bundle-absence check, each with
  `--self-test`. (5) CI keeps the product build OFF and runs the fixture and presentation tests in a Windows-only ON
  configuration. (6) The boundary sentence about portable plugin-compiled presentation code is removed everywhere. (7) The
  demo host loads the presentation build by explicit path from its build tree; never installed; real UID.
  [FR-110, FR-111, FR-112, FR-113, FR-114, FR-115, FR-116, FR-117, FR-118, FR-082, FR-083, FR-086, FR-088, SC-001, SC-008,
  SC-018, SC-023, SC-025, SC-026, SC-027, SC-028, SC-029]
