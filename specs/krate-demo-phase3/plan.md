# Implementation Plan: Krate Demo Phase 3, VST3 Integration Proof of Concept and Contract v1 Freeze

**Spec:** `specs/krate-demo-phase3/spec.md` (DS1 to DS14, FR-001 to FR-118, SC-001 to SC-029, Clarifications Q1 to Q8,
LANES and R-OPT).
**Branch:** `feat/krate-demo`. **Base for every diff, scope and timing reach:** `a7bcea25` (the spec's verified commit;
HEAD is `a97a2f45`, docs-only commits on top).
**Status:** plan, not implemented; revised 2026-12-15 for user ruling R-OPT (the Presentation API is optional and
Windows-only, behind `KRATE_PRESENTATION_API`, default OFF), and for the second plan review (Review notes). Windows only (FR-109). Nothing in this plan installs
anything, and no agent runs a lane that needs the user's desktop, hands or account. Four decisions the ruling opens are
the user's (section 13, "Decisions needed", R-1 to R-4); the plan is written to each recommendation.
**Date:** 2026-12-15.

Read in full for this plan: the spec; `plugins/shared/src/presentation/presentation_contract.h` (1171 lines);
`specs/krate-demo/contracts/presentation-api.md` (865 lines); `specs/krate-demo/probes/results.md`; the wire schemas,
`fixtures/`, `lib/` and `presentation-wire.test.mjs`; the Phase 1 spike sources and CMake; the tools named below; the
VSTGUI and SDK files cited.

### Line citations of the spec that moved

The spec cites the roadmap and the production plan by line numbers that have moved since it was written. Every task uses
the current lines:

| Document | Spec cites | Current lines |
|---|---|---|
| Roadmap, Phase 3 | 817-869 | 813-863 (outcomes 843-861, "Does NOT" 863) |
| Roadmap, Key decisions D1 to D12 | 374, 380, 384 | 365-380 (D7 :375, D10 :378) |
| Roadmap, Workflow Hand-off, lanes no agent runs | 616-619 | 610-615 |
| Roadmap, Removed by Ruling | 2084-2124 | 2041-2080 |
| Roadmap, Cross-Cutting | 2126-2199 | 2082-2149 |
| Roadmap, Plan Coverage | 2209-2308 | 2159-2258 |
| Addendum §5, §8, §9, §14.3, §14.4, §15 Phase B, PoC | 1502, 1644, 1687, 1898, 1907, 1956, 2021 | 1484-1541, 1625-1642, 1668-1695, 1879-1886, 1888-1894, 1937-1946, 2001-2003 |
| `presentation-api.md` Versioning, Threads, Lifecycle, Errors, Proved by | 70-107, 448-475, 528-575, 580, 827-861 | 74-111, 452-478, 532-578, 580-630, 831-865 |
| `presentation-api.md` "There is no generic dispatch by method name" | 243 | 247 (the section starts at 243) |
| `plugins/shared/tests/CMakeLists.txt` wire dir, isolation target, discover | :98, :121-131, :154 | :89, :117-127, :152 |

---

## 1. Build order

The spec fixes the order: the transport evaluation runs before any adapter task (DS1), and the freeze is the last build
task (FR-075). The plan's stages, each ending in a gate in the phase tree:

1. **Tree and option.** Root option `KRATE_PRESENTATION_API` with its Windows-only guard (PD13, FR-110), the gating
   of Phase 2's presentation test TUs and `presentation_contract_isolation` in `shared_tests` (FR-111), fixture
   skeleton (bundle, core library, test executable, editor), the phase tree configured ON (PD1), `build/windows-ninja`
   reconfigured ON with installs OFF for clang-tidy (PD15, R-1). Tooling reach (FR-079 to FR-084), the `--bin` option
   of `run-cpu-tests.js` (PD14), the guard lint and the bundle check with their self-tests and commit-gate entries
   (FR-114, FR-115, 3.14, 3.15) land here, so the gates of every later stage see the fixture and the guards. The OFF
   evidence of SC-026 is taken in this stage (PD16, R-3).
2. **Transport evaluation (FR-013 to FR-019).** Candidates (a), (b) and (c), each minimal and fixture-local (3.5: a
   fixture-local interface and IID, a minimal responder with hand-built documents, no codec, no shared library, no
   host adapter), inside the fixture, the eight checks per candidate, `P3-01` and the per-constraint entries written.
   Then FR-106: the (b) and (c) sources are copied to `specs/krate-demo/probes/records/P3-01/candidates/` with
   SHA-256, and deleted from the fixture. Only the chosen candidate reaches `plugins/shared/src/presentation/vst3/`, in
   stage 3 (FR-013).
3. **Codec and transport library** `krate_presentation_vst3` (FR-020 to FR-026, FR-089, FR-091, FR-104), with its
   `shared_tests` cases; `PresentationLimits::kMaxRequestBytes` and `kPresentationEventReceiverUuid` are added to
   `presentation_contract.h` here (3.2); the response stream is pre-sized through `ISizeableStream` (PD5), so the audio lint
   stays unchanged. The fixture's stage-2 interface is replaced by the shipped `IPresentationTransport` (3.5, "Port of
   candidate (a)").
4. **Fixture provider** (FR-030 to FR-041, FR-090) and the proof cases (FR-042 to FR-058, FR-053's table). The eight
   rows of `KrateDemoFixture_TransportChecks` are re-measured on the shipped interface, host adapter and provider, and
   `P3-01`'s rows are replaced by them (3.5).
5. **Spike** (FR-027 to FR-029, FR-060, FR-062 helpers, FR-108 topmost, the probe-only `hold_ui`, the presentation
   teardown in `stop`), the `spike-isolation.mjs` allowance (3.6), the probe variant (FR-103), and a first SC-019
   headless run (7.4) against the contract version then in the tree (v0 0.1 and the v0 schemas): an early DS12 check
   (its `hold_ui` discriminator can refute DS12 before any freeze work), not SC-019's evidence. Its output goes to
   `records/P3-11/headless-stage5.json` only.
6. **Records checker** (FR-076 to FR-078), the lane register plus lane scripts (FR-107), and the three new roots of
   `no-input-injection.mjs` and `no-ai-no-network.mjs` (section 6), which must then scan the lane scripts clean.
7. **CI wiring** (FR-086, FR-116, PD19, R-2): the product legs stay OFF and gain the guard lint and the bundle check;
   one new Windows job builds and tests the ON configuration. Edited only; the user triggers CI.
8. **ASan run** (FR-057, SC-007): agent-run, alone, in `build-asan`.
9. **Freeze**, split in two because the spec makes the freeze wait for the lanes: FR-066 stops the spec *before* the
   freeze when lane W refutes DS8, the (b) verdict or DS12; FR-102 freezes FR-101 only on a "does not block" verdict;
   FR-069 revises the Threads text with a measured reason from FR-055 (lane T); FR-067 applies every revision the P3
   findings require, and P3-06, P3-08, P3-09 and P3-11 come from the lanes. FR-075 then holds because nothing edits
   the header or the schemas after 9b.
   - **9a, freeze preparation** (FR-067, FR-068, FR-070, FR-071, FR-073, FR-074): the v1 UUID, `kApiVersion{1,0}`, the
     v1 schemas and fixtures, the v0-remnant check, and the v1 text of `presentation-api.md` except its three
     lane-dependent parts, which 9a writes as drafts each marked `<!-- pending: lane W -->` or `<!-- pending: lane T
     -->`: the Threads revision (FR-069, lane T's P3-06 and lane W's P3-11), the FR-101 rule in "Popups, tooltips and
     highlights" (FR-101, FR-102, lane W's P3-08 and P3-09), and the DS12 confirmation in "VST3 transport" (P3-11).
     **No `v1.lock.json` is written in 9a**, and `lock.mjs` / `lock.test.mjs` do not exist yet. The last step of 9a's
     group, after its gate builds the v1 tree, is **the SC-019 run of record** (7.4), agent-run and alone: it
     negotiates `{1,0}` and validates every answer against the v1 schemas, and the headless half of `P3-11` is written
     from it. 9b re-runs it, before writing the lock, only if 9b changes `presentation_contract.h`, the transport, the
     codec or a schema; that run then replaces the headless half of `P3-11`.
   - **Main loop, between 9a and 9b:** lanes W, then T, then P (section 10), one at a time and alone (FR-107). The 9b
     task's section in `tasks.md` says STOP AND SURFACE until `P3-06`, `P3-08`, `P3-09` and the lane-W half of `P3-11`
     are filled, and 9b is its own task group (the last), so the build stage returns `BLOCKED` after 9a's group gate
     (`krate-demo-phase.js:739-747`: a blocked implementer stops the stage before its group's gate); the main loop runs the lanes and resumes the
     build stage with `resumeFromRunId`, `args.retry_tasks` naming the 9b task and `args.retry_epochs` for its group
     (`.claude/workflows/krate-demo-phase.js:72-80`, :724). **If lane W refutes DS8, the (b) verdict ("blocks" or no
     menu in the frame) or DS12, the run stops here (FR-066):** the main loop asks the user, and 9b is not run until
     the ruling is recorded in the spec's FR row first.
   - **9b, the freeze** (FR-067, FR-069, FR-072, FR-075, FR-101, FR-102), the last build task: replace the three drafts
     with the measured text (P3-06 for FR-069, P3-08 / P3-09 for FR-101 and FR-102, P3-11 for DS12); apply to
     `presentation_contract.h` every revision those entries require, each with its `P3-NN` comment; then write
     `lock.mjs`, `lock.test.mjs` and `v1.lock.json` (3.11) last. Its group is the build stage's last group, so the
     workflow's closing gate runs on the frozen tree.

Lanes W, T and P run between 9a and 9b, in the main loop, one at a time and alone (FR-107, section 10). The CI lane
(SC-018) is the user's and runs on the frozen tree.

---

## 2. Plan decisions (PD)

- **PD1, the phase tree.** `build/krate-demo-probes` does not exist on this machine today (`ls build` lists only
  `windows-ninja` and `windows-x64-release`). It is configured once with Phase 1's command
  (`specs/krate-demo-phase1/plan.md:260-266`) plus `KRATE_PRESENTATION_API=ON` (FR-112), and passed to the workflow as
  `args.build_tree` (`krate-demo-phase.js:594-599`):
  ```
  "C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
  ```
  `CMAKE_EXPORT_COMPILE_COMMANDS=ON` is a no-op in this tree: "This option is implemented only by Makefile Generators
  and Ninja Generators" (https://cmake.org/cmake/help/v3.31/variable/CMAKE_EXPORT_COMPILE_COMMANDS.html, CMake 3.31.3
  on this machine), and `build/windows-x64-release`, the other Visual Studio tree, has no `compile_commands.json`
  either. The tree therefore cannot feed clang-tidy (PD15).
  Builds use `--config Release --target <t> -- -m:2 /nr:false`. Executables land in `build/krate-demo-probes/bin/Release`
  (the SDK sets `CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin` on Windows,
  `extern/vst3sdk/cmake/modules/SMTG_ConfigureCmakeGenerator.cmake:7-10`), bundles in
  `build/krate-demo-probes/VST3/Release` (`SMTG_AddSMTGLibrary.cmake:273-281`, `LIBRARY_OUTPUT_DIRECTORY
  ${SMTG_PLUGIN_BINARY_LOCATION}/VST3`).
- **PD2, native targets for the workflow.** `native_targets` = `krate_presentation_vst3`, `KrateDemoFixture`,
  `KrateDemoFixtureProbe`, `krate_demo_host_spike`; `test_targets` = `krate_demo_fixture_tests`, `shared_tests`;
  `plugins_touched` = `[]`. FR-088 names five targets; `KrateDemoFixtureProbe` is added because SC-020 requires it to
  build with zero warnings in the phase tree and lane W loads it. Neither bundle is a product plugin bundle, which the
  workflow's schema forbids in `native_targets` (`krate-demo-phase.js:294`).
- **PD3, transport ABI (FR-020, FR-104).** One FUnknown interface, `IPresentationTransport`, with two methods (section
  3.2). The response goes into a host-supplied `IBStream` (`pluginterfaces/base/ibstream.h:50`, `write`). The library
  ships its own `PresentationResponseStream` (a `std::string`-backed `IBStream`) instead of the SDK's `MemoryStream`:
  `memorystream.cpp` is not in any SDK library target (`SMTG_VST3_SDK.cmake:203-215`, :344-366), and the spike already
  compiles it into its OBJECT glue (`apps/krate-demo/probes/host-spike/CMakeLists.txt`), so a second copy in a static
  library linked into the spike would define the same symbols twice.
- **PD4, IID derivation (DS10, FR-073).** `DECLARE_CLASS_IID` takes four `uint32` longs (`funknown.h:69-77`). The
  longs are the v1 UUID's bytes read big-endian in groups of four: `l1 = b0<<24|b1<<16|b2<<8|b3`, and so on. A
  `constexpr` helper `presentationIidLongs()` in `presentation_transport.h` computes them from
  `kPresentationInterfaceUuid`, and the case compares `IPresentationTransport::iid.getLong1()` to `getLong4()`
  (`funknown.h:273-276`) with it. The longs are independent of `COM_COMPATIBLE`'s byte order (`funknown.h:36` vs
  :49). The macro needs literals, so the four literals are written in the header; the case is what ties them to the
  UUID.
- **PD5, the response stream is pre-sized, and the method names stay distinctive (ruling 2026-12-15).**
  `tools/lint-audio-thread-allocations.js` scans `plugins/shared/src`; an unresolved call reaches every function of
  that name, and `write` already reaches every plugin's audio path (`filter_feedback_matrix.h:610`). The
  `IBStream::write` override cannot be renamed, so it must not allocate: the route is the pre-sized response stream. `PresentationResponseStream` also implements `ISizeableStream` (`pluginterfaces/base/ibstream.h:72-84`); the controller adapter queries it on the response stream and calls `setStreamSize(bytes)` once before any `write` (no `ISizeableStream` = transport failure); `setStreamSize` does the one allocation (catches `std::bad_alloc`, returns `kOutOfMemory`); `write` copies into the reserved bytes and returns `kResultFalse` past the end, allocating nothing; `getStreamSize` reports the size.
  The `tresult` of each response-stream failure is fixed in 3.7 (no `ISizeableStream` → `kInvalidArgument` before any
  provider call; `setStreamSize` failing → `kInternalError`), and `Presentation_ResponseStreamPreSized` (7.2) proves
  the query, the one `setStreamSize` call before the first `write`, and the refusal past the end.
  The lint, its directory sets and its baseline stay unchanged (FR-085 as written).
  The transport and codec still use distinctive names (`invokePresentationOperation`, `setPresentationEventReceiver`,
  `encodePresentation*`, `decodePresentation*`), never `call`, `process`, `notify`, `send` or `apply`, so no audio-path call elsewhere can
  name-reach them. FR-085 holds with no baseline entry and no `rt-alloc-ok` marker.
- **PD6, the fixture keeps its own code area in the reach tools.** `affected-tests.js` `graph()` (:185-218) and
  `header-consumers.js` (:48-50) map every path outside `plugins/<p>/` to the area `shared`, so a product TU's
  `#include "controller/controller.h"` would match a fixture header with that tail. Both tools gain the regex
  `^(plugins\/(?!shared\/)[^/]+|apps\/krate-demo\/fixture-plugin)\/` for a non-shared area. FR-081 asks this for
  `header-consumers.js`; the plan applies the same rule to `affected-tests.js` (FR-079 names only `SCAN_ROOTS`) because
  the same over-reach exists there. As a second guard, every fixture source file carries the `fixture_` prefix.
- **PD7, bundle locator (FR-007).** `findFixtureBundle(name)` in the fixture tests: from the directory of the running
  executable (`GetModuleFileNameW(nullptr, ...)`), walk up 1 to 3 levels and take the first
  `VST3/<config>/<name>.vst3` that exists, where `<config>` is the test executable's own configuration, the compile
  definition `KRATE_DEMO_FIXTURE_CONFIG="$<CONFIG>"` (`Release` in the phase tree and in CI's single-config Ninja tree,
  `RelWithDebInfo` in `build-asan`). Only that directory is tried: a bundle of another configuration is refused, so
  the ASan run can never load a stale, uninstrumented `VST3/Release` bundle. Locally the executable is in
  `bin/<config>` (2 levels up = the tree root); in CI's Ninja tree it is in `build/bin` (1 level up = `build`).
  Fallback: the compile definition `KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR="$<TARGET_FILE_DIR:KrateDemoFixture>/../../.."`
  resolved at build time (the same configuration by construction). Every load prints one line
  `FIXTURE-BUNDLE <canonical path>` to stdout; the SC-007 run greps its shard logs for it and requires every path to
  contain `\VST3\RelWithDebInfo\`, recorded in `P3-03`. The
  resolved path is made canonical (`std::filesystem::weakly_canonical`) and refused, before any load, when it lies
  under `%LOCALAPPDATA%\Programs\Common\VST3`, `%CommonProgramFiles%\VST3` or `%CommonProgramFiles(x86)%\VST3` (the
  roots of `apps/krate-demo/probes/driver/launch-env.mjs:169-178`), or outside the directory that holds `bin/`.
  FR-059's guard is the same function with one allowed root, `<repo>/build/krate-demo-probes`.
- **PD8, invalid wire fixtures as files.** There is no `fixtures/invalid/` today (`fixtures/` holds `valid/` with 29
  files, `addendum/` with 7, and `identifiers.json`); Phase 2's invalid documents are mutations inside
  `presentation-wire.test.mjs`. FR-025 needs a set both Ajv and the C++ codec read, so the plan adds
  `apps/krate-demo/contracts/presentation/fixtures/invalid/` with one file per rejected shape (section 3.8) and an
  `index.json` naming, per file, the schema `$defs` entry it targets and the error the codec must return. Ajv must
  reject every one (node test), and the decoder must reject every request with `invalid_action_arguments` (the step-1
  code, `presentation-api.md:610-622`) and every response with its decode error (the three `scrollFraction` responses
  of 3.8). No separate "transport shape error" exists: a document that decodes to nothing is a
  step-1 failure.
- **PD9, lane W close calls (FR-062) and tooltip (FR-063).** See section 3.6 and 3.4:
  - (a) native menu: `EndMenu()` from a `SetTimer(nullptr, 0, 5000, TimerProc)` callback on the spike's UI thread.
    `TrackPopupMenu`'s modal loop (`win32optionmenu.cpp:81`) dispatches `WM_TIMER` to the `TIMERPROC`.
  - (b) generic menu: VSTGUI offers no public call that closes a `GenericOptionMenu` without an event.
    `GenericOptionMenu::removeModalView` is private (`platform/common/genericoptionmenu.h:57-58`), and the menu
    closes only on a mouse down or up outside its items (`genericoptionmenu.cpp:646-712`), an item click (:715-719) or
    the Escape key (:194-198). The close call is therefore the spike's `EditorSession::close`, which removes the view
    and so calls `CFrame::close()`; that ends every modal view session (`cframe.cpp:188-192`,
    `clearModalViewSessions`), the generic menu's included. It synthesises no event. "Reported closed" = the spike's
    log line `editor_closed` plus `get_lifecycle_status` reporting no editor. The editor is then reopened for (c).
    Open question 2 asks whether the user prefers another close.
  - Platform tooltip: `IPlatformFrame::showTooltip(const CRect&, const char* utf8Text)` and `hideTooltip()`
    (`iplatformframe.h:45`, :47), called by the probe variant's fixture code (section 3.4).
- **PD10, lane W's crop rectangle (FR-108).** The rectangle comes from `measureWindow(title)` and
  `regionOnMonitor(info)` of `apps/krate-demo/probes/capture/window-rect.mjs` (:57, :72). That is Phase 1's ruled
  mechanism (2026-12-14, the file's header :1-5: "the spike's window_info stays free of screen coordinates"). FR-108's
  wording ("reports the editor's screen rectangle over its RPC") conflicts with that ruling. The plan keeps the ruled
  mechanism and adds no coordinate to any spike RPC. Open question 1.
- **PD11, topmost (FR-108).** `editor_open` gains an optional boolean `topmost`. When true, the spike calls
  `SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)` on its UI thread after the
  window exists (https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos). No coordinate is
  passed.
- **PD12, appended doc sections.** `presentation-wire.test.mjs` checks the sections of `presentation-api.md` in order
  against `lib/doc-requirements.mjs` `DOC_SECTIONS` (:24), and two checks address sections by index (`DOC_SECTIONS[15]`
  Security, `[18]` Profundum R11). The four new sections, "Changes from v0", "VST3 transport", "Popups, tooltips
  and highlights" and "Packaging" (FR-113, FR-118, R-OPT), are appended after "Proved by", so the existing indexes do
  not move.
- **PD13, the option and its guard (FR-110, FR-111, R-OPT).** One root option, declared next to `ENABLE_ASAN`
  (root `CMakeLists.txt:141`), which is after `project()` (:15) so `WIN32` is known, and before
  `add_subdirectory(plugins/shared)` (:641), which reads it. The Windows-only guard lives in a module the root includes,
  `cmake/KratePresentationApi.cmake`, so a `cmake -P` case can run it alone (SC-025; 3.1). The compile definition
  `KRATE_PRESENTATION_API=1` is a PUBLIC definition of `krate_presentation_vst3`, so exactly the targets that link the
  library (the fixture cores, `shared_tests` in an ON tree, the spike in an ON tree; from Phase 11 a product's
  presentation build) see it, and OFF defines it nowhere (FR-110). `VSTWORK_BUILD_KRATE_DEMO` is not created.
- **PD14, lane T's timing route (FR-083, SC-008).** `tools/run-cpu-tests.js` gains one option, `--bin <dir>`, which
  replaces its fixed `BIN` (`run-cpu-tests.js:64`) for that run; its default stays `build/windows-x64-release/bin/Release`.
  `krate_demo_fixture_tests` is added to `SUITE_DIRS` (:106-111) as `['apps/krate-demo/fixture-plugin/tests/']` and
  **not** to `DEFAULT_TARGETS` (:65-70): a default run (no suite named) never looks for the fixture executable, so it
  neither fails ("NOT BUILT", :160-168) nor builds for its absence from the main tree (FR-083). Lane T names the suite
  and passes `--bin build/krate-demo-probes/bin/Release`, so it keeps the script's stale and not-built checks
  (:116-193), its core pinning through `tools/pin-perf-cores.ps1` (:202-207) and its logs. Chosen over a bare
  `pin-perf-cores.ps1` call because that route has no stale check. The 2026-12-15 fallback stands: when the timing
  reach selects no case (the script prints `SKIP krate_demo_fixture_tests (no timing case affected`), the lane runs the
  one case by name through `pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe
  build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe -InputFile <file holding the case name>`
  (`pin-perf-cores.ps1:17-26`). The reach is expected to select it: `fixture_timing_test.cpp` is a new test TU with
  `[performance]`, which `timingVerdict` classes "a timing TU" (`affected-tests.js:534-536`) once FR-079 adds the
  fixture to `SCAN_ROOTS`.
- **PD15, clang-tidy's compile database for ON code (FR-082, FR-112; decision R-1).** The ON tree that supplies it is
  `build/windows-ninja`, reconfigured once, ON, with installs OFF:
  ```
  cmake --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
  ```
  run from a Visual Studio developer environment (the preset's description, `CMakePresets.json:50-63`). Why this tree:
  `build/krate-demo-probes` is a Visual Studio tree and writes no compile database (PD1); the phase workflow's native
  lane already passes `-BuildDir build/windows-ninja` (`krate-demo-phase.js:686`); and its cache today has
  `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=ON` and `VSTWORK_INSTALL_PRESETS:BOOL=ON`, which FR-112 forbids for an ON tree, so
  the reconfigure turns both OFF. That changes a tree the user owns, hence R-1. `VSTWORK_BUILD_KRATE_DEMO_PROBES` stays
  OFF there (root `CMakeLists.txt:1246-1247`: the probes are configured only in `build/krate-demo-probes`).
  **Vacuity guard.** `run-clang-tidy.ps1` silently drops a `.cpp` that has no compile-database entry
  (`run-clang-tidy.ps1:351-368`, "Skipping (not in compile_commands.json on this platform)"), so a tidy run on an OFF
  database would report 0 warnings on presentation code it never read. The tidy step therefore (a) first requires
  `build/windows-ninja/compile_commands.json` to contain `KRATE_PRESENTATION_API=1` and an entry for
  `plugins/shared/src/presentation/vst3/presentation_transport.cpp`, and (b) fails when its output names a skipped
  file under `plugins/shared/src/presentation/`, `plugins/shared/tests/test_presentation*` or
  `apps/krate-demo/fixture-plugin/`, with one allowed exception: `fixture_probe_popups.cpp`, which is compiled only in
  the probe core of `build/krate-demo-probes` (FR-103) and is probe code, which is not tidied (Phase 1 DS3).
- **PD16, the OFF tree for SC-026 (FR-111; decision R-3).** `build/krate-demo-off`, configured OFF with installs OFF:
  ```
  "C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-off -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DKRATE_PRESENTATION_API=OFF -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
  ```
  It builds only `shared_tests` (`-m:2 /nr:false`), alone, once, in stage 1, and is wiped after SC-026's record is
  written. A Visual Studio tree has no compile database (PD1), so "the compile commands contain no
  `KRATE_PRESENTATION_API=1`" is read from the generated project files: a search of every `*.vcxproj` under the tree
  for `KRATE_PRESENTATION_API` returns 0 lines, and none of `krate_presentation_vst3.vcxproj`,
  `KrateDemoFixture.vcxproj`, `KrateDemoFixtureProbe.vcxproj`, `krate_demo_fixture_core.vcxproj`,
  `krate_demo_fixture_tests.vcxproj`, `presentation_contract_isolation.vcxproj` exists (3.16).
- **PD17, the guard lint allows exactly FR-113's places and fails everywhere else (FR-113, FR-114).** The token is
  allowed only under `plugins/<p>/src/controller/` and `plugins/<p>/src/ui/` (`<p>` includes `shared`, so
  `plugins/shared/src/ui/` is allowed for Phase 11's editor helpers): `ALLOWED = /^plugins\/[^/]+\/src\/(?:controller|ui)\//`.
  Every other file of the audio lint's `repoFiles()` (`lint-audio-thread-allocations.js:92-98`: `dsp/include` and
  every `plugins/<p>/src`) fails, `preset/` and `update/` included. Those two trees are outside the audio lint's
  audio-capable set (`NOT_AUDIO_DIR`, :45, excludes `controller`, `ui`, `preset` and `update`), but processor code
  includes them: six processors `#include "preset/preset_state_transport.h"` (for example
  `plugins/membrum/src/processor/processor.cpp:15`, `plugins/profundum/src/processor/processor.cpp:20`), and the
  processor's `notify` / `setState` apply state through it. FR-113 allows presentation code "only in controller or
  editor code", so a `#if KRATE_PRESENTATION_API` block there must fail. The guard's failing set is therefore a strict
  superset of FR-114's three classes (`dsp/include`, `plugins/*/src/processor`, every audio-capable file), and its
  self-test proves the superset: every allowed sample path also matches the audio lint's `NOT_AUDIO_DIR` (so nothing
  the audio lint calls audio-capable is ever allowed). The audio lint's export line (:475) gains `repoFiles` and
  `NOT_AUDIO_DIR`; the guard imports both (the file walk and the superset check), so the two lints share one file set.
  Its directory sets and its baseline do not change (FR-085). The match is the whole token
  `\bKRATE_PRESENTATION_API\b` on the raw text, comments included: a file outside controller and editor code has no reason to name the
  option, and the rule stays a plain search. `KRATE_PRESENTATION_WIRE_DIR` (Phase 2's test define) is another token.
- **PD18, what the bundle check searches for (FR-115).** The 16 bytes of `kPresentationInterfaceUuid`, parsed from
  `presentation_contract.h` at run time (so the check follows the v1 freeze), in the two byte orders a Windows binary
  can hold: the UUID order (the raw array, and `INLINE_UID` without `COM_COMPATIBLE`, `funknown.h:48-59`) and the
  `COM_COMPATIBLE` order of `INLINE_UID` (`funknown.h:36-47`: `b3 b2 b1 b0 b5 b4 b7 b6 b8 ... b15`). An optimiser may
  emit the 16 bytes as two 8-byte immediates instead of one constant, so a hit is the whole 16 bytes in either order,
  or both 8-byte halves of one order anywhere in the same file. The positive control on the real
  `KrateDemoFixture.vst3` (SC-028), locally and in CI, is what proves the search sees the interface as MSVC emits it.
- **PD19, CI's ON configuration (FR-116; decision R-2).** One new job in `.github/workflows/ci.yml`,
  `presentation-windows`, that configures with `KRATE_PRESENTATION_API=ON`, builds the presentation targets and runs
  their tests in its own build tree on the same runner (3.17). The product jobs keep the option OFF (no change to
  their configure lines, :552 and the macOS / Linux equivalents) and gain the guard lint and the bundle check in
  `build-windows`. Running the tests in the job that built them keeps the bundle beside the test executable by
  construction, so FR-086's upload of the bundle for the shard jobs is not needed (R-2 names the alternative). The
  spec rows FR-077, FR-086 (bullets 2 to 4) and SC-018 still describe the alternative; they are "pending R-2" in this
  plan, and the ruling is encoded in them before `tasks.md` is generated (13).

---

## 3. Module-by-module design

### 3.1 Root CMake

Three edits (PD13, FR-110, FR-111). First, after `option(ENABLE_ASAN ...)` (`CMakeLists.txt:141`):

```cmake
# Krate Demo (user ruling R-OPT, 2026-12-15): the Presentation API, its VST3 transport, the Krate Demo fixture and
# their tests are built only in a Windows presentation build. Every product build, the main tree and every macOS and
# Linux CI leg keep it OFF, so a published plugin carries no presentation code.
option(KRATE_PRESENTATION_API "Build the Krate Presentation API and the Krate Demo fixture (Windows only; never a product build)" OFF)
include(${CMAKE_SOURCE_DIR}/cmake/KratePresentationApi.cmake)
```

Second, the new module `cmake/KratePresentationApi.cmake`, written so `cmake -P` can run it alone:

```cmake
# Included by the root CMakeLists.txt. Runnable alone for the SC-025 case:
#   cmake -DKRATE_PRESENTATION_API=ON -DWIN32=OFF -DCMAKE_SYSTEM_NAME=Linux -P cmake/KratePresentationApi.cmake
if(KRATE_PRESENTATION_API AND NOT WIN32)
    message(FATAL_ERROR "KRATE_PRESENTATION_API=ON is Windows-only (user ruling R-OPT, 2026-12-15); "
                        "configure it OFF on ${CMAKE_SYSTEM_NAME}.")
endif()
```

`WIN32` is "set to True when the target system is Windows, including Win64"
(https://cmake.org/cmake/help/v3.31/variable/WIN32.html); that page does not say whether script mode sets it, so the
`-P` case passes `-DWIN32=OFF` / `-DWIN32=ON` itself and never depends on script-mode defaults. SC-025's grep for
the `FATAL_ERROR` reads this module, which the root includes; the grep for the option reads `CMakeLists.txt`.

Third, after the plugin subdirectories (:651-659), so `krate_plugin_set_warnings` (`include(KratePlugin)`, :649),
`KratePluginsShared` and `krate_presentation_vst3` exist:

```cmake
if(KRATE_PRESENTATION_API)
    add_subdirectory(apps/krate-demo/fixture-plugin)
endif()
```

No `if(WIN32)` is needed around it: the module has already refused ON elsewhere. The probe variant is added inside
the fixture's CMake when `VSTWORK_BUILD_KRATE_DEMO_PROBES` is also ON (FR-103, FR-111). `build/windows-x64-release`
never gains the fixture (FR-112); on its next configure its `shared_tests` loses Phase 2's `[presentation]` cases,
which from now on run only in an ON tree (7.2). How Phase 5 adds the host is Phase 5's plan (DS3 as revised).

### 3.2 `krate_presentation_vst3` (DS4)

Defined in `plugins/shared/CMakeLists.txt` inside `if(KRATE_PRESENTATION_API)`, after the `KratePluginsShared` block
and before `add_subdirectory(tests)` (:185-187), so `shared_tests` can link it, as its own STATIC target (FR-111). It is
Windows-only code with no portability requirement (FR-117); it still uses only the SDK's `pluginterfaces` and the
standard library, and VSTGUI nowhere. No product plugin links it in this phase; from Phase 11 a product's presentation
build links it only when the option is ON (FR-113).

```cmake
if(KRATE_PRESENTATION_API)
    add_library(krate_presentation_vst3 STATIC
        src/presentation/presentation_wire_codec.cpp
        src/presentation/vst3/presentation_transport.cpp
        src/presentation/vst3/presentation_controller_adapter.cpp
        src/presentation/vst3/presentation_host_adapter.cpp
        src/presentation/vst3/presentation_response_stream.cpp)
    target_include_directories(krate_presentation_vst3 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(krate_presentation_vst3 PUBLIC sdk PRIVATE nlohmann_json::nlohmann_json)
    target_compile_features(krate_presentation_vst3 PUBLIC cxx_std_20)
    target_compile_definitions(krate_presentation_vst3 PUBLIC KRATE_PRESENTATION_API=1)   # PD13
    target_compile_options(krate_presentation_vst3 PRIVATE /W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458)
endif()
```

MSVC flags only, without an `if(MSVC)` branch: the option cannot be ON anywhere but Windows (3.1), and Windows builds
here are MSVC (FR-109). The flags are written inline because `krate_plugin_set_warnings` (`cmake/KratePlugin.cmake:440-462`) does not exist
yet when `plugins/shared` is added: `add_subdirectory(plugins/shared)` (root `CMakeLists.txt:641`) runs before
`include(KratePlugin)` (:649). They are the same flags `shared_tests` uses (`plugins/shared/tests/CMakeLists.txt`).

Files and signatures:

**`presentation/presentation_wire_codec.h`** (std only; nlohmann only in the `.cpp`, FR-024, SC-011):

```cpp
namespace Krate::Presentation::Wire {
// Result of a decode: the value, or the step-1 error (code invalid_action_arguments, a static field name).
template <typename T> struct Decoded { std::optional<T> value; std::optional<PresentationError> error; };

// Requests: host encodes, plugin decodes.
[[nodiscard]] std::string encodePresentationRequest(const VersionRange&);                // negotiate
[[nodiscard]] std::string encodePresentationRequest(const StateQuery&);                  // get_presentation_state
[[nodiscard]] std::string encodePresentationRequest(const ActionRequest&);               // perform
[[nodiscard]] std::string encodePresentationRequest(const StateChangeRequest&);          // set_presentation_state
[[nodiscard]] std::string encodePresentationRequest(const OperationOptions&);            // clear_all / reset
[[nodiscard]] std::string encodeOperationIdRequest(OperationId);                         // get_operation_status, cancel
[[nodiscard]] std::string encodeEmptyRequest();                                          // capabilities, lifecycle, schema
[[nodiscard]] Decoded<VersionRange>       decodeNegotiateRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<StateQuery>         decodeStateQueryRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<ActionRequest>      decodeActionRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<StateChangeRequest> decodeStateChangeRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<OperationOptions>   decodeOperationOptionsRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<OperationId>        decodeOperationIdRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<std::monostate>     decodeEmptyRequest(std::string_view json) noexcept;

// Responses and events: plugin encodes, host decodes. A response whose apiVersion.major is not kApiVersion.major
// fails to decode (Contracts table: "codec decode rejects another major"). Event documents carry no apiVersion
// (event.schema.json requires only type and sequence, additionalProperties false); the event path's version is the
// IPresentationEventReceiver IID (section 4).
[[nodiscard]] std::string encodePresentationResponse(const NegotiateResponse&);   // ... one overload per response type
[[nodiscard]] std::string encodePresentationEvent(const PresentationEvent&);
[[nodiscard]] std::string encodePresentationError(const PresentationError&);      // errorResponseV1 document
[[nodiscard]] Decoded<NegotiateResponse> decodeNegotiateResponse(std::string_view json) noexcept;
// ... one decode per response type, and decodePresentationEvent.
}
```

The decoders catch every nlohmann exception inside the `.cpp` and return `error`; nothing throws out of a `noexcept`
function (`presentation_contract.h:447-448`). Every key that a schema's `additionalProperties: false` forbids is a
step-1 error, matching the schemas.

**Request size bound.** FR-021 needs an oversized request to get the contract's error document, so a byte bound
exists, but it is derived from the per-field bounds and lives with them: `PresentationLimits::kMaxRequestBytes =
1048576` (1 MiB) is added to `presentation_contract.h` (:215-240) in stage 3, so the DS11 lock covers it (3.11). It is
not a codec-header constant. Derivation: the largest schema-valid request in compact encoding is
`get_presentation_state` with `kMaxStateQueryElements` (4096) ids of `kMaxElementIdLength` (128) ASCII characters:
4096 x (128 + 3 bytes for the quotes and comma) = 536,576 bytes plus an envelope under 64 bytes, about 537 KB; every
other request is smaller (`set_presentation_state`: 64 changes). 1 MiB is that maximum with a margin of almost 2, so no
compact schema-valid request is refused; only a request padded with more than ~500 KB of insignificant whitespace is.
The bound is checked before parsing, as step 1 (`invalid_action_arguments`). A byte length is not a JSON Schema
keyword, so the schemas carry no counterpart; the bound is written in `presentation-api.md` "VST3 transport" and in its
Limits text, and its header comment cites `P3-01` (FR-067). Case `Presentation_TransportAnswersMaximalRequest` (7.2)
proves that a maximal valid request decodes and is answered.

**Non-finite and out-of-range numbers.** The contract has two `double` fields, `ScrollFraction::vertical` /
`horizontal` (`presentation_contract.h:275-277`), typed `"number"` in [0, 1] by `common.schema.json` (`scrollFraction`,
:87-94); every other numeric field is an integer. The SDK's MSVC flags carry `/fp:fast` (root `CMakeLists.txt:117`),
and `tools/lint-nonfinite-symbols.js` scans all of `plugins/` (`SCAN_DIRS`, :113), so the decoder range-checks each
double by comparison only, written as a rejection of `!(v >= 0.0 && v <= 1.0)`, and never calls `std::isnan` /
`std::isfinite` or uses an infinity constant (root `CLAUDE.md`, fast-math rules). An overflowing literal such as `1e999` is a decode
error either way: if nlohmann's parser refuses it, the caught parse error answers; if it yields an out-of-range value,
the comparison rejects it without classifying it. The invalid fixtures of 3.8 carry 1.5, -0.1 and 1e999.

**`presentation/vst3/presentation_transport.h`** (SDK `pluginterfaces` only):

```cpp
namespace Krate::Presentation {
// Host-implemented. Called on the plugin's UI thread only (FR-023).
class IPresentationEventReceiver : public Steinberg::FUnknown {
public:
    virtual void PLUGIN_API onPresentationEventDocument(const Steinberg::char8* json, Steinberg::int32 bytes) = 0;
    static const Steinberg::FUID iid;
};
DECLARE_CLASS_IID(IPresentationEventReceiver, <4 longs = presentationReceiverIidLongs(), PD4 rule>)

// Plugin-implemented on the edit controller (candidate (a)). Callable from any non-audio thread (DS12).
class IPresentationTransport : public Steinberg::FUnknown {
public:
    // operationName: NUL-terminated UTF-8, exactly one of the eleven wire names (FR-104).
    // request: UTF-8 JSON, requestBytes long (not NUL-terminated). response: written from position 0.
    // kResultOk: a response document was written (it may be a contract error document).
    // kInvalidArgument: null name, unknown name, null request with requestBytes > 0, negative length, null response,
    // a response stream without ISizeableStream (checked before the provider is called; FR-085).
    // kInternalError: the response cannot be written: setStreamSize failed, write refused, or the encode ran out of
    // memory (3.7). No provider method is called for any kInvalidArgument result, and for every kInvalidArgument
    // result the stream is not touched.
    virtual Steinberg::tresult PLUGIN_API invokePresentationOperation(const Steinberg::char8* operationName,
                                                                      const Steinberg::char8* request,
                                                                      Steinberg::int32 requestBytes,
                                                                      Steinberg::IBStream* response) = 0;
    // receiver == nullptr clears. Must be called on the plugin's UI thread (presentation_contract.h:476);
    // a call from another thread returns kResultFalse and changes nothing. A receiver that does not implement
    // IPresentationEventReceiver::iid (another major's receiver) returns kNoInterface and changes nothing.
    virtual Steinberg::tresult PLUGIN_API setPresentationEventReceiver(Steinberg::FUnknown* receiver) = 0;
    static const Steinberg::FUID iid;
};
DECLARE_CLASS_IID(IPresentationTransport, <4 longs = presentationIidLongs(), PD4>)

[[nodiscard]] constexpr std::array<std::uint32_t, 4> presentationIidLongs() noexcept;           // PD4
[[nodiscard]] constexpr std::array<std::uint32_t, 4> presentationReceiverIidLongs() noexcept;   // PD4 rule
}
```

`presentation_transport.cpp` holds `DEF_CLASS_IID` for both (`funknown.h:77`). The receiver interface is queried from the
`FUnknown*` the host passes (`queryInterface` with `IPresentationEventReceiver::iid`); the adapter holds one reference
(`addRef`) and releases it on clear or on `terminate`.

**The event path's version.** Event documents carry no `apiVersion` (`event.schema.json`: `required` = `type`,
`sequence`; `additionalProperties: false`), so the version check where an event is read is the receiver's IID: the
plugin queries the host's `FUnknown*` for `IPresentationEventReceiver::iid` and refuses any other (`kNoInterface`
above). The receiver's UUID is a second 16-byte constant, `kPresentationEventReceiverUuid`, in
`presentation_contract.h` next to `kPresentationInterfaceUuid` (:26-27), with the comment "fixed for API major 1;
changes with the major exactly as kPresentationInterfaceUuid (DS10). Krate Demo P3-01 (check 6, the event route:
the host-implemented receiver interface and its IID); IID byte order P3-14" (FR-067: every revision cites its
`P3-NN` entry). The "Changes from v0" row for it (FR-068) cites the same two entries, as the `kMaxRequestBytes` row
cites `P3-01`. There is no v0 receiver, so it is generated once
in stage 3 (16 random bytes, the same `node -e` command as 3.9) and kept through the freeze; the ODR record lists it.
`presentationReceiverIidLongs()` derives its four longs by the PD4 rule, and case
`Presentation_EventReceiverIidMatchesUuid` (7.2) ties the `DECLARE_CLASS_IID` literals to it, as FR-073's case does
for the transport. Both constants sit in the locked header (3.11), and the transport header with both IID literals is
locked too.

**`presentation/vst3/presentation_controller_adapter.h`** (plugin side; not an FUnknown):

```cpp
class PresentationControllerAdapter final : private IPresentationEventSink {
public:
    explicit PresentationControllerAdapter(IPresentationProvider& provider) noexcept;
    ~PresentationControllerAdapter();      // clears the receiver
    // The body of IPresentationTransport::invokePresentationOperation (the controller forwards to it).
    Steinberg::tresult invokePresentationOperation(const Steinberg::char8* name, const Steinberg::char8* request,
                                                   Steinberg::int32 bytes, Steinberg::IBStream* response) noexcept;
    Steinberg::tresult setPresentationEventReceiver(Steinberg::FUnknown* receiver) noexcept;   // UI thread
    void setUiThread(std::thread::id) noexcept;   // the thread that called IEditController::initialize (DS7)
private:
    void onPresentationEvent(const PresentationEvent&) noexcept override;   // encode, forward on the UI thread
    IPresentationProvider& provider_;
    Steinberg::IPtr<IPresentationEventReceiver> receiver_;   // touched on the UI thread only
    bool delivering_ = false;                                // UI thread only: FR-089 re-entry flag
    std::thread::id uiThread_;
};
```

Per request (FR-021): name check by exact comparison against `WireNameTable<PresentationOperation>::kNames`
(`presentation_contract.h:150-155`) via `parseWireName`; then the argument checks (null request with bytes, negative
length, null response); then `response->queryInterface(ISizeableStream::iid, ...)` (FR-085; no `ISizeableStream` →
`kInvalidArgument`, stream untouched, no provider call); then size bound; then decode (step 1); then, if
`delivering_` is set, the caller is on the UI thread (`std::this_thread::get_id() == uiThread_`), and the operation
is mutating, the answer is `action_execution_failed` with reason `reentrant_call` and no provider call (FR-089); then
the provider method; then encode into a `std::string`; then `setStreamSize(size)` exactly once on the queried
`ISizeableStream`; then one `response->write` of the whole document. The re-entry check reads `delivering_` only on the UI thread,
so it needs no lock and holds none while the receiver runs. The provider registers the adapter as its sink once
(`setPresentationEventSink(&adapter)` on the UI thread in `initialize`) and clears it in `terminate`.

**`presentation/vst3/presentation_host_adapter.h`** (host side; FR-026; no plugin-specific name):

```cpp
class PresentationHostAdapter {
public:
    // queryInterface on the controller; never throws. supported() == false for kNoInterface.
    explicit PresentationHostAdapter(Steinberg::Vst::IEditController* controller) noexcept;
    ~PresentationHostAdapter();   // clears the receiver (must run on the plugin's UI thread)
    [[nodiscard]] bool supported() const noexcept;
    // Typed calls: encode, invoke, decode. HostCallError says why no contract response exists.
    enum class HostCallError : std::uint8_t { NotSupported, TransportFailed, MalformedResponse };
    template <typename R> struct HostResult { std::optional<R> response; std::optional<HostCallError> failure;
                                              Steinberg::tresult transportResult = Steinberg::kResultOk; };
    HostResult<NegotiateResponse> negotiatePresentationVersion(const VersionRange&) noexcept;
    // ... the other ten operations, same shape.
    // The raw form the spike uses: a name and a request document in, the response document out.
    HostResult<std::string> invokeRaw(std::string_view operationName, std::string_view requestJson) noexcept;
    // Registers a receiver that forwards each event document to the callback (UI thread). nullptr clears.
    Steinberg::tresult setEventCallback(std::function<void(std::string_view eventJson)> callback) noexcept;
};
```

**`presentation/vst3/presentation_response_stream.h`**: `class PresentationResponseStream final : public
Steinberg::IBStream, public Steinberg::ISizeableStream` with `std::string bytes_`, `read`, `write`, `seek`, `tell`
(`ibstream.h:44-60`), `getStreamSize` / `setStreamSize` (`ibstream.h:72-84`), plain reference counting
(`DECLARE_FUNKNOWN_METHODS`-style, implemented by hand), `const std::string& bytes() const`. The pre-size rule of PD5
(ruling 2026-12-15) holds as written: `setStreamSize` is the one allocation, `write` copies into reserved bytes only.

**Threads.** `invokePresentationOperation`: any non-audio thread (DS12), touches no view; the provider's thread rules
(`presentation_contract.h:451-477`) are all "any non-audio thread" except `setPresentationEventSink`.
`setPresentationEventReceiver` and the event bridge: UI thread only. The host adapter's typed calls: the caller's
thread. No event is emitted on a request thread: an operation answered on a request thread whose outcome produces an
event (`cancel_operation` on a pending operation) queues that event's emission to the UI drain (3.3), so the provider
calls `onPresentationEvent` only from the UI-thread drain. Case `KrateDemoFixture_EventsOnUiThreadOnly` (7.1) proves
it per event and is `P3-02`'s evidence.

### 3.3 Fixture plugin `apps/krate-demo/fixture-plugin/`

**CMake** (`apps/krate-demo/fixture-plugin/CMakeLists.txt`), on the pattern of `plugins/membrum/CMakeLists.txt:156-230`
(static core, bundle from `entry.cpp` only, `smtg_target_add_plugin_resources`). The whole directory is added only
when `KRATE_PRESENTATION_API` is ON (3.1), so every target below exists only in an ON tree (FR-111); the cores get
`KRATE_PRESENTATION_API=1` through their link to `krate_presentation_vst3` (PD13), and no fixture source tests it:

```cmake
foreach(_opt SMTG_CREATE_PLUGIN_LINK SMTG_RUN_VST_VALIDATOR)
    if(${_opt})
        message(FATAL_ERROR "KrateDemoFixture: ${_opt} is ON; it writes outside the build tree (FR-002)")
    endif()
endforeach()

set(_fixture_core_sources src/fixture_processor.cpp src/fixture_controller.cpp src/fixture_editor.cpp
    src/fixture_provider.cpp src/fixture_ui_dispatcher.cpp src/fixture_operation_tracker.cpp
    src/fixture_snapshot.cpp src/fixture_overlays.cpp src/fixture_ui_thread_check.cpp src/fixture_test_seams.cpp
    src/fixture_live_objects.cpp)

function(krate_demo_fixture_core target)          # the core, compiled once per bundle variant (FR-103)
    add_library(${target} STATIC ${_fixture_core_sources})
    target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(${target} PUBLIC sdk vstgui_support KratePluginsShared krate_presentation_vst3)
    krate_plugin_set_warnings(${target})
endfunction()

krate_demo_fixture_core(krate_demo_fixture_core)
smtg_add_vst3plugin(KrateDemoFixture src/fixture_entry.cpp)
target_link_libraries(KrateDemoFixture PRIVATE krate_demo_fixture_core)
smtg_target_add_plugin_resources(KrateDemoFixture RESOURCES resources/editor.uidesc)
krate_plugin_set_warnings(KrateDemoFixture)

if(VSTWORK_BUILD_KRATE_DEMO_PROBES)
    krate_demo_fixture_core(krate_demo_fixture_probe_core)
    target_sources(krate_demo_fixture_probe_core PRIVATE src/fixture_probe_popups.cpp)   # FR-103 (a), (b), tooltip
    target_compile_definitions(krate_demo_fixture_probe_core PUBLIC KRATE_DEMO_FIXTURE_PROBE_POPUPS)
    smtg_add_vst3plugin(KrateDemoFixtureProbe src/fixture_entry.cpp)
    target_link_libraries(KrateDemoFixtureProbe PRIVATE krate_demo_fixture_probe_core)
    smtg_target_add_plugin_resources(KrateDemoFixtureProbe RESOURCES resources/editor.uidesc)
    krate_plugin_set_warnings(KrateDemoFixtureProbe)
endif()

if(VSTWORK_BUILD_TESTS)            # Catch2 and test_helpers exist only then (root CMakeLists.txt:428-465)
    add_subdirectory(tests)
endif()
```

A presentation build configured with `-DVSTWORK_BUILD_TESTS=OFF` (a later product presentation build, PD13, 3.10)
therefore still builds the cores and both bundles; `krate_demo_fixture_tests` links `Catch2::Catch2` and
`test_helpers`, which the root creates only inside `if(VSTWORK_BUILD_TESTS)` (`add_subdirectory(tests/test_helpers)`,
root `CMakeLists.txt:464`). Every tree this plan configures has tests ON (PD1, PD15's preset, `build-asan`, CI's
`presentation-windows`); `presentation-option.test.mjs` (7.3) adds a grep case that the fixture's
`add_subdirectory(tests)` sits inside `if(VSTWORK_BUILD_TESTS)`.

No `install(`, no `POST_BUILD`, no `add_custom_command`, no `krate_plugin_install_` (FR-002); the probe definition
appears only on `krate_demo_fixture_probe_core` (SC-020; `PUBLIC` carries it to `KrateDemoFixtureProbe` through the link).
`fixture_probe_popups.cpp` is added to the probe core only (the `target_sources` line above), never to
`_fixture_core_sources`, so `krate_demo_fixture_core`, `KrateDemoFixture` and `krate_demo_fixture_tests` contain none
of its code; its header is included only inside `#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS` blocks of the shared sources.
SC-020's grep (the definition only on the probe target and its core) stays true, since `target_sources` adds no
definition.
The SDK still runs `smtg_target_create_module_info_file` (`SMTG_AddVST3Library.cmake:198-205`), which writes inside
the bundle.

**Sources** (`src/`, every file `fixture_`-prefixed, PD6):

| File | Class / content | Thread |
|---|---|---|
| `fixture_ids.h` | class IDs of both variants (`#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS`, distinct FUIDs, names "KrateDemoFixture" / "KrateDemoFixtureProbe"); parameter IDs `kGainId = 0`, `kBypassId = 1` | - |
| `fixture_entry.cpp` | `BEGIN_FACTORY_DEF` ... processor and controller classes | - |
| `fixture_processor.{h,cpp}` | `FixtureProcessor : AudioEffect`; `process()` applies gain (smoothing-free: a per-block gain, the fixture is not a product) and bypass, and stores the gain it applied in `std::atomic<float> appliedGain_` plus a `std::atomic<std::uint64_t> processCalls_` (relaxed stores; read only by `FixtureTestAccess`, FR-090); `getState` writes the two values; `setState` reads them. Includes no presentation header, no `<mutex>` (FR-003) | audio (process), host (state) |
| `fixture_controller.{h,cpp}` | `FixtureController : EditControllerEx1, IPresentationTransport, VST3EditorDelegate`; `DEFINE_INTERFACES DEF_INTERFACE(IPresentationTransport) END_DEFINE_INTERFACES(EditControllerEx1) DELEGATE_REFCOUNT(EditControllerEx1)` as `plugins/vorago/src/controller/controller.h:110-114`; owns `FixtureProvider` and a `std::unique_ptr<FixtureAdapterHolder>` (a fixture struct whose members are the `PresentationControllerAdapter` and a live-object token, so the shared bridge is counted without fixture code in `plugins/shared`); `createView` returns `FixtureEditor`; `createCustomView` builds the five custom views the uidesc names in the standard bundle (the four element views `main.controls_tab`, `main.about_tab`, `controls.mode_popup`, `controls.gain_control`, and the page host `fixture.pages`; the probe bundle adds two probe triggers) and registers the fifth element `controls.gain_control.tooltip` as a run-time overlay bound to the `controls.gain_control` view; `didOpen` / `willClose` tell the provider | UI |
| `fixture_editor.{h,cpp}` | `FixtureEditor : Krate::Plugins::KrateVST3Editor` (`krate_vst3_editor.h:38`); never calls `enableZoom` (:44-49); creates the drain `CVSTGUITimer` in its open hook and stops it in close (DS6) | UI |
| `fixture_provider.{h,cpp}` | `FixtureProvider : IPresentationProvider`: the eight check steps, element table, schema document, event emission | any non-audio (requests), UI (apply) |
| `fixture_snapshot.{h,cpp}` | `FixturePresentationSnapshot`: an immutable `std::shared_ptr<const Snapshot>` swapped under `FixtureTrackedMutex` (lock held for the swap only). It holds only `elementState` fields (`common.schema.json:96-108`) and holds no parameter value: the gain and bypass live only in the host's parameter path (one parameter path) | any non-audio |
| `fixture_operation_tracker.{h,cpp}` | `FixtureOperationTracker`: ids strictly increasing per instance; at most 256 non-terminal; ring of 256 terminal records (`PresentationLimits` :232-233) | any non-audio, guarded |
| `fixture_ui_dispatcher.{h,cpp}` | `FixtureUiDispatcher`: bounded queue under `FixtureTrackedMutex`, capacity 512 = the non-terminal cap (256) plus up to 256 entries cancelled but not yet drained (a cancelled entry is terminal, so it no longer counts against the cap, yet keeps its slot until the drain sends its event; a push that finds all 512 slots taken, possible only when 256 cancelled entries wait for a drain that has not run, is answered `too_many_pending_operations`); `push` from any thread; `markCancelled(id)` from any thread (in place, no new slot); `drain()` on the UI thread only, re-entrant (see "Drain and re-entry") | push / cancel any, drain UI |
| `fixture_overlays.{h,cpp}` | `FixtureOverlayPopup : CViewContainer` (in-frame popup, option rows clickable by mouse, DS8), `FixtureHighlightOverlay : CView`, `FixtureTooltipView : CView`, `FixtureTabPage : CViewContainer` | UI |
| `fixture_ui_thread_check.{h,cpp}` | `FixtureUiThreadCheck`: `checkMutation(const char* site)` counts checked mutations and violations (atomics), asserts in Debug unless a `ScopedExpectedUiThreadViolation` is held (DS7) | any |
| `fixture_test_seams.{h,cpp}` | `FixtureTestSeams` (clock, drain trigger, per-action apply delay, DS6; and a test-only per-apply hook `onApply`, default empty, used only by `KrateDemoFixture_NestedDrainDuringApply`), `FixtureTrackedMutex` + `FixtureLockProbe` (lock-identity seam, FR-054), `ScopedExpectedUiThreadViolation`, `FixtureTestAccess` (declared friend; defined only in the tests) | test code sets them |
| `fixture_live_objects.{h,cpp}` | `FixtureLiveObjects` (FR-044): one `std::atomic<int>` per kind, and `FixtureLiveToken<Kind>`, a member whose constructor increments and destructor decrements its kind. Counted kinds, each by a token member: `Provider` (`FixtureProvider`), `Dispatcher` (`FixtureUiDispatcher`), `OverlayPopup` (`FixtureOverlayPopup`), `HighlightOverlay` (`FixtureHighlightOverlay`), `TooltipView` (`FixtureTooltipView`), `Transport` (`FixtureController`, the plugin-side transport object of candidate (a)) and `EventBridge` (`FixtureAdapterHolder`, which owns the shared `PresentationControllerAdapter`; the shared library holds no counter) | any |
| `fixture_probe_popups.{h,cpp}` | in the probe core only (`target_sources`, above): `FixtureProbePopups`, the native `COptionMenu` and generic menu for `probe.native_popup` / `probe.generic_popup`, and the platform-tooltip realisation (PD9, 3.4) | UI |

**Editor.** `resources/editor.uidesc` is a new file written whole (no XSLT: the XSLT rule is for changing an existing
uidesc). One template `editor`, 600 x 400, holding custom views by `custom-view-name`: `main.controls_tab`,
`main.about_tab` (two tab buttons), `fixture.pages` (the page host), and on the controls page
`controls.gain_control` (a `CSlider` with `control-tag` = `kGainId`) and `controls.mode_popup` (the popup's trigger, a
button that opens `FixtureOverlayPopup` on a mouse click and reports the popup's open state; DS8: "the fixture's popup
still offers its options to a mouse user through the same in-frame view"), and in the probe build two buttons for the
probe popups. The semantic id of each view is the custom-view name; the controller keeps
`std::unordered_map<std::string, VSTGUI::CView*>` filled in `createCustomView` and cleared in `willClose`. The popup
element `controls.mode_popup` is realised by the trigger plus the `FixtureOverlayPopup` it attaches to the frame; the
tooltip element `controls.gain_control.tooltip` has no uidesc view of its own: `createCustomView` registers it, when
it builds `controls.gain_control`, as a `FixtureTooltipView` overlay bound to that view. Tooltip, highlight and popup
overlays are added to the frame at run time (DS8). The trigger's mouse handling is the override `onMouseDown`
(a definition), and an overlay that forwards to its base calls `CViewContainer::onMouseDown(...)` qualified, never
`->onMouseDown(` / `.onMouseDown(` (the call form `no-input-injection.mjs` flags, section 6). No `VersionLabel`,
update banner or zoom view (FR-010).

**UI thread and timer (DS6, DS7).** `FixtureController::initialize` records `std::this_thread::get_id()` as the UI
thread. `FixtureEditor` creates `VSTGUI::SharedPointer<CVSTGUITimer>` with a 10 ms interval in its open hook on the UI
thread (`cvstguitimer.h:53-58` creates it on the calling thread; `wintimer.cpp:33-41` delivers it there); each tick
calls `provider.onUiTick()`, which drains the dispatcher, applies, publishes the snapshot, records `completed`, sends
events, and checks timeouts (FR-041). With `FixtureTestSeams::DrainTrigger::Explicit`, the editor creates no timer and
the test calls `FixtureTestAccess::drain(controller)` on the UI thread.

**Order of apply (FR-032).** For each queued operation on the UI thread: apply to the views (each mutation through
`FixtureUiThreadCheck::checkMutation`), publish the new snapshot, mark the record terminal, send state events (only
for a real change, FR-034), then the one terminal event (FR-033). An entry that `cancel_operation` marked cancelled
(`markCancelled`, on the request thread, under the dispatcher lock: the tracker record becomes terminal `cancelled`
there, so the response can say so) is not applied; the drain sends its one terminal event on the UI thread. A timeout
is found by the drain or the timer tick, both on the UI thread (FR-041), so its terminal event is sent there too. No
event of any kind is sent from a request thread (FR-023).

**Drain and re-entry.** A UI-thread apply can re-enter the drain: on Win32 the editor's timer is a thread timer
(`SetTimer(nullptr, 0, ...)`, `vstgui4/vstgui/lib/platform/win32/wintimer.cpp:38`), and the probe variant's
`COptionMenu::popup` runs `TrackPopupMenu`'s modal loop (`win32optionmenu.cpp:81`), which dispatches `WM_TIMER`, so
`provider.onUiTick()` runs nested while the outer apply is inside `popup()`. Lane W depends on this: its
`highlight` / `clear_highlight` during the 5 s window completes only through nested ticks. Rules:
- `drain()` moves the queued entries out under the dispatcher lock into a UI-thread-local batch, releases the lock,
  and then applies the batch with **no fixture lock held**. No `FixtureTrackedMutex` is ever held across a view
  mutation, a `popup()` call or a receiver call, so a nested tick can never re-lock a `std::mutex` its own thread holds.
- A UI-thread-only depth counter `inDrain_` (no atomic needed) counts nesting. A nested tick **does drain**: it moves
  out the entries queued since the outer move and applies them in full (apply, publish, terminal, events) before it
  returns. The outer batch's remaining entries continue after `popup()` returns.
- Every publish builds the snapshot from the **current view state at publish time**, never from a copy taken before
  the apply, so the outer apply's publish after `popup()` returns includes the nested changes and is never stale.
- Event sequence numbers follow the real order: the nested operations' events precede the outer operation's terminal
  event. Each operation still gets exactly one terminal event.
Case `KrateDemoFixture_NestedDrainDuringApply` (7.1) proves it headless through the explicit drain seam.

**Seams compiled for tests only.** The seam setters are free functions in `fixture_test_seams.h` declared in the core
and reachable only through `FixtureTestAccess`, whose definition exists only in `apps/krate-demo/fixture-plugin/tests/`
(DS6: no parameter, environment variable, interface or wire field reaches them). In the bundle they hold their
defaults (system clock, timer drain, zero delay).

### 3.4 Probe variant (FR-103)

With `KRATE_DEMO_FIXTURE_PROBE_POPUPS`, `FixtureProvider` adds two elements of type `popup` on the controls page,
`probe.native_popup` and `probe.generic_popup` (seven elements in all), and three changes of realisation, all in
`fixture_probe_popups.cpp`:

- `open` on `probe.native_popup`: during the UI-thread apply, a `COptionMenu` is built and
  `popup(frame, where, [](COptionMenu*) {...})` called in the callback form (`coptionmenu.h:292`, :294). `where` is the
  probe button's own position, an internal value never on the wire. The frame has a platform frame here (window mode),
  so `coptionmenu.cpp:527-540` is safe. The operation is marked `completed` only after `popup()` returns, so the spike
  sees the time `popup()` returned as the arrival of `action_completed`.
- `open` on `probe.generic_popup`: the same, after `frame->getPlatformFrame()->setupGenericOptionMenu(true)`
  (`iplatformframe.h:87`, `win32frame.cpp:620`, :526-537), as `plugins/iterum/src/controller/controller.cpp:855-871`
  does.
- `show_tooltip` on `controls.gain_control.tooltip`: the probe variant shows the platform tooltip,
  `frame->getPlatformFrame()->showTooltip(rect, text)` (`iplatformframe.h:45`), and `hide_tooltip` calls
  `hideTooltip()` (:47). `rect` is the gain control's frame rectangle. This keeps the probe variant at exactly seven
  elements (SC-020); the plugin-drawn in-frame tooltip is captured on the standard bundle during the FR-060 sequence,
  which includes `show_tooltip`.

`close` on either probe popup is accepted and completes at once (the menus close only by the lane-W close timer).
Lane W reads `get_presentation_schema` from this bundle and records seven elements in `P3-08`.

### 3.5 Transport candidates for the evaluation (FR-013 to FR-017; temporary)

| Candidate | Code (fixture only, deleted after `P3-01`) | Host side in the evaluation cases |
|---|---|---|
| (a) | stage 2: `fixture_candidate_transport.h`, a fixture-local FUnknown interface `IFixtureCandidateTransport` with its own fixture-local IID (16 random bytes, never `kPresentationInterfaceUuid`), the same two-method shape as 3.2, implemented on `FixtureController` (the one class `fixture-isolation.test.mjs` allows to list a `*Transport` base); a minimal responder answers the three FR-013 operations with hand-built documents. No codec, no `krate_presentation_vst3`, no host adapter. Replaced in stage 3 by the shipped `IPresentationTransport` ("Port of candidate (a)", below) | `queryInterface` on `IEditController` |
| (b) | `fixture_candidate_message.{h,cpp}`: the controller's `notify(IMessage*)` handles message id `"krate.presentation"` with attributes `op` (string) and `req` (binary, `IAttributeList::setBinary`, `ivstattributes.h:68`); replies through its peer | a host-side `IConnectionPoint` connect to the controller (expected `kResultFalse`, `vstcomponentbase.cpp:66-77`); a message sent through `ConnectionProxy` off its thread (expected dropped, `connectionproxy.cpp:71-79`) |
| (c) | `fixture_candidate_view.{h,cpp}`: `FixtureEditor` also implements the stage-2 transport interface on the view | `queryInterface` on `IPlugView` (exists only between `createView` and release, `iplugview.h:134`, :153) |

All three run the eight FR-014 checks, one non-hidden case per candidate, `KrateDemoFixture_TransportCandidateA`,
`_B`, `_C` (tags `[krate-demo][fixture][transport-eval]`). Each case prints one `P3-01-ROW {json}` line per check to
stdout, and the evaluation task copies those lines into `specs/krate-demo/probes/records/P3-01/rows.jsonl`. Check 5 uses a latch: the test thread (UI)
blocks on `std::latch` after starting a request thread; the request thread calls, records its result, then releases
the latch; a 10 s `wait_for` hang guard fails the case (FR-014 item 5). Check 8 constructs the SDK `PlugProvider`
path through `ConnectionProxy` objects as `plugprovider.cpp:226-237` does. Check 3 ("a clean 'not supported' from a
plugin without it") uses, in the gate, an in-process plain `Steinberg::Vst::EditControllerEx1` test controller that
implements no transport (the same subject as `Presentation_HostAdapterNotSupported`, 7.2): `queryInterface` with the
transport IID must return `kNoInterface` (`funknown.h:165`) and leave the out pointer null. In stage 2 that is all
check 3 asserts (no host adapter exists yet); from the port on, it also asserts the host adapter's `supported()` is
`false`. That gives check 3 a measured row in the gate and in `P3-01`.

**Per-call fields (FR-017).** Every `P3-01-ROW` line of `_A` (later `TransportChecks`) carries `arrivalThread`, one of
`ui`, `request` or `other`, classified from the `std::this_thread::get_id()` the candidate's entry point (stage 2) or
the counting provider seam (after the port) recorded on every call of that row, compared with the UI thread id and
the request thread id the case created; a row whose calls arrived on more than one class lists each. `_A`'s refcount
row records the controller's count after the host's release (FR-017's second bullet) from the `addRef()` / `release()`
return values.

**View lifetime (FR-016).** `_C` adds four measured rows: `queryInterface` for the transport IID on the `IPlugView`
before `attached`, after `attached`, and after `removed()` (`iplugview.h:153`), each result recorded; then, holding
only the transport reference obtained after `attached`, the host releases its `IPlugView` reference and calls
`get_lifecycle_status` through the held interface pointer, recording the result and the reference count the last
`release()` returns. The case never calls through a pointer whose last reference it has dropped. Each row prints as a
`P3-01-ROW` line.

**Port of candidate (a) (stage 3 and 4).** In stage 3, after `P3-01` names (a), the fixture-local interface, its IID
and the minimal responder are deleted; `FixtureController` implements the shipped `IPresentationTransport` of
`krate_presentation_vst3` (3.2) through `PresentationControllerAdapter`; `_A` is renamed
`KrateDemoFixture_TransportChecks`, its host side uses `PresentationHostAdapter`, and stage 3's gate runs it on the
minimal responder behind the shipped adapter. At stage 4's gate, with `FixtureProvider` in place, the eight rows are
re-measured and their `P3-01-ROW` lines replace `records/P3-01/rows.jsonl`; the stage-2 lines are kept as
`records/P3-01/rows-stage2.jsonl`, and `P3-01`'s Records field states that its rows come from the shipped interface,
host adapter and provider at stage 4, with the stage-2 file as the evaluation's measurement of the minimal candidate.
The (a) stage-2 sources are not copied to `candidates/` (FR-106 names (b) and (c) only); the port is the commit diff.

The Profundum row FR-017 adds
to the (a) record is measured only in lane P (FR-059): it is entry `P3-15` (3.12), pending until lane P, filled by
`lane-p-profundum.mjs` from the same run that writes `P3-07`; the script also writes
`records/P3-01/profundum-row.json`, and `P3-01`'s Result names `P3-15` as the place of its Profundum row.

After `P3-01` is written: copy `fixture_candidate_message.*`, `fixture_candidate_view.*` and the `_B`/`_C` cases to
`specs/krate-demo/probes/records/P3-01/candidates/`, list each with SHA-256 in `P3-01`, delete them from the fixture,
and delete cases `_B` and `_C`. Case `_A` stays (renamed `KrateDemoFixture_TransportChecks`), so the eight rows of
the chosen candidate stay in the gate.

### 3.6 Spike (`apps/krate-demo/probes/host-spike/`; FR-027 to FR-029, FR-062, FR-108)

`CMakeLists.txt`: the presentation part of the spike is compiled only with `KRATE_PRESENTATION_API` ON (FR-027,
FR-111); with it OFF the spike builds exactly as Phase 1 left it:

```cmake
if(KRATE_PRESENTATION_API)
    target_sources(krate_demo_host_spike PRIVATE src/presentation_methods.cpp)
    target_link_libraries(krate_demo_host_spike PRIVATE krate_presentation_vst3)   # brings KRATE_PRESENTATION_API=1
endif()
```

and `registerRpcMethods` (`rpc_methods.cpp:657`) calls `registerPresentationMethods(server, context)` inside
`#if KRATE_PRESENTATION_API` / `#endif`. The spike already links nlohmann privately; the library carries its own
PRIVATE copy. The spike's `.cpp` files stay inside `#if defined(_WIN32)` (Phase 1 PD12). The spike is probe code under
`apps/`, outside the guard lint's set (PD17).

**Phase 1's isolation guard.** Both changes are hits of `apps/krate-demo/probes/checks/spike-isolation.mjs` as it
stands: rule 1 (`include`, :22-51) flags an `#include` under `host-spike/` that resolves through
`LIBRARY_INCLUDE_ROOTS = ['dsp/include', 'plugins/shared/src']` (:30), so `presentation/vst3/presentation_host_adapter.h`
is a hit; rule 2 (`cmake-target`, :53-76) collects every `add_library(` name of every `plugins/<x>/CMakeLists.txt`,
and `targetNames` (:65-76) skips only the directory name `shared`, not its CMake file, so the new
`add_library(krate_presentation_vst3` becomes a forbidden name. The checker gains one narrow, named allowance with the
reason "the plugin-neutral Presentation API contract and its VST3 transport (Phase 3 FR-026); no plugin knowledge":
- rule 1: an include that resolves under `plugins/shared/src/presentation/` is not a hit; every other
  `plugins/shared/src` and `dsp/include` header stays a hit;
- rule 2: the single target name `krate_presentation_vst3` is removed from the forbidden set after `targetNames`
  collects it; `KratePluginsShared`, `KrateDSP` and every plugin target stay forbidden.
Its `CASES` table (:192) and `spike-isolation.test.mjs` gain four cases: a caught include of
`plugins/shared/src/preset/...`, a clean include of `presentation/vst3/presentation_host_adapter.h`, a caught
`target_link_libraries(... KratePluginsShared)` and a clean `target_link_libraries(... krate_presentation_vst3)`. The
test "real tree scans clean" (`spike-isolation.test.mjs:60`) stays as it is and must pass on the changed spike, so
Phase 1's SC-007 ("the spike carries no plugin knowledge") still holds. Run in the tooling lane (8).

New file `src/presentation_methods.cpp` (registered from `registerRpcMethods`, `rpc_methods.cpp:657`), JSON-RPC
methods on the existing `RpcServer::addMethod(name, On::Ipc|On::Ui, Handler)`:

| Method | Thread | Params | Result | Errors |
|---|---|---|---|---|
| `presentation_supported` | `On::Ui` | `{}` | `{ "supported": bool }` (creates and caches `PresentationHostAdapter` after `load`, on the UI thread; the pointer is published with a release store that `presentation_call` reads with an acquire load; destroyed only by the teardown below) | `kWrongState` if no plugin loaded, or once `stop` has begun |
| `presentation_call` | `On::Ipc` (DS12, FR-029) | `{ "operation": string, "request": object }` | `{ "response": object, "entryThread": string }`; or `{ "transportResult": int }` when the transport refused | `kWrongState` (not loaded / not supported) |
| `presentation_events` notification | sent on the existing notification channel (`RpcServer::notify`) from the UI thread | - | `{ "event": object, "thread": string, "tNs": int }` | - |
| `popup_close_timer` | `On::Ui` | `{ "afterMs": int (1..60000), "close": "end_menu" \| "close_editor" }` | `{ "armed": true }`; when it fires, a log line `popup_close_timer_fired` with `{ "popupReturned": bool, "close": ... }` | checked in this order: `kInvalidParams` (-32602, `rpc_methods.cpp:61`) for `afterMs` outside 1..60000, not an integer, or an unknown `close`; then `kNeedsWindow` (-32013, :65) in headless mode (`requireWindowMode`, :380-384); then `kWrongState` (-32010) when `close` is `close_editor` and no editor is open |
| `hold_ui` (probe-only, SC-019) | `On::Ui` | `{ "ms": int (1..10000) }` | `{ "held": ms, "thread": "ui" }` after the UI thread has slept `ms` (`::Sleep`), so the UI thread runs nothing else meanwhile | `kInvalidParams` outside 1..10000 |
| `editor_open` | `On::Ui` (existing, :1074) | gains optional `"topmost": bool` (PD11), read after the existing `requireWindowMode` (:1075), so headless still answers `kNeedsWindow`; a non-boolean `topmost` is `kInvalidParams` | unchanged | unchanged, plus that `kInvalidParams` |

No method takes or returns a coordinate (`window_info` stays coordinate-free, :1105); none synthesises input.
`popup_close_timer` uses `SetTimer(nullptr, 0, afterMs, TimerProc)`
(https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-settimer); `end_menu` calls `EndMenu()`
(https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-endmenu), `close_editor` calls
`EditorSession::close` (PD9). `popupReturned` = whether the spike has seen `action_completed` for the open operation.

`presentation_call` logs `presentation_call_entered` with `threadName()` (`thread_log.h`), and the event receiver logs
`presentation_event` with its thread. `apps/krate-demo/probes/driver/probe-driver.mjs` `KNOWN_METHODS` (:36-41) gains
the four methods; its test is updated for the new count.

**What the spike's thread log can and cannot show (FR-029, FR-060, SC-015): a stated substitution.** FR-029 and
SC-015 ask the spike's thread log for "the thread of every GUI mutation". The spike loads the bundle, so the
mutation sites (`FixtureUiThreadCheck`, DS7) live in the bundle's own copy of the core, which the spike cannot read
and which no wire field may expose (DS6). The spike's log therefore records two things directly: the entry thread of
every presentation call (`presentation_call_entered`) and the arrival thread of every event (`presentation_event`).
The thread of each GUI mutation is **not** logged by the spike; it is proved in the gate, in-process, where the DS7
counters are readable: `KrateDemoFixture_EndToEndThroughTransport` (FR-056) drives the same host adapter, requests on
a non-UI thread and the eight steps under `FixtureDs7DeltaGuard` (0 violations, at least one checked mutation,
FR-048), and `KrateDemoFixture_UiThreadDispatch` and `KrateDemoFixture_UiThreadCheckDetectsViolation` prove the
counter itself. Lane W's evidence for GUI-mutation threads is thus inferred: every `action_completed` and state event
of a mutation arrives on thread `ui`, which is necessary but not sufficient (a fixture that applied on the RPC thread
and still queued its event to the UI drain would pass the lane). Lane W's pass rule (3.13) and `P3-11`'s Result say so
in these words: "GUI-mutation threads: proved in-process by the FR-048 gate cases (Δ guard); the spike log shows call
entry and event threads only".

**Teardown (cross-thread lifetime).** `presentation_methods.cpp` owns the cached `PresentationHostAdapter` and an
`std::atomic<int> inFlight_` with an `std::atomic<bool> stopping_`. `presentation_call` (ipc thread) increments
`inFlight_`, then reads `stopping_`; if set, it decrements and answers `kWrongState` without touching the adapter;
otherwise it calls the adapter and decrements when the call returns (an RAII guard, so an exception path decrements
too). `runStopSequence` (`rpc_methods.cpp:540`) gains, under `#if KRATE_PRESENTATION_API`, a call to
`presentationStop(SpikeContext&)` **before its step 1**, so before the editor close (step 5) and the controller's
terminate and release (step 6, `c.session->terminate()`):
1. set `stopping_`: every later `presentation_call` answers `kWrongState`;
2. wait until `inFlight_` reads 0, polling with a 10 s hang guard (a call blocked longer is a defect: the log line
   `presentation_stop_timeout` with the count, and the adapter is then deliberately leaked, never destroyed under a
   running call);
3. if the current thread is the UI thread, destroy the cached `PresentationHostAdapter` there: its destructor clears
   the receiver on the plugin's UI thread (3.2), so the plugin holds no receiver that points at a destroyed adapter.
   If `runStopSequence` is entered on another thread (an exit path, `spike_app.cpp:318`), the adapter is leaked, not
   destroyed, and `presentation_adapter_abandoned` is logged; the receiver it registered stays alive with it, so the
   plugin can never call into freed memory;
4. log `presentation_stopped` (its own log line; Phase 1's `stop_step` entries 1 to 6 are unchanged).
`runStopSequence` is idempotent (`st.stopRan`, :543-545), so the hook runs once. 7.4's SC-019 run adds the row that
proves the order.

**Why `hold_ui`.** `presentation_call` is `On::Ipc`, so its entry thread is the RPC thread whether or not the call
then waits for the UI thread; the entry log alone cannot tell DS12 from its fallback (a host adapter that marshals to
the UI thread) or from a plugin side that blocks on the UI drain. No existing method holds the UI thread busy
(`echo_ui`, :1149, answers at once; `simulate_hang`, :1157, hangs the ipc thread). `hold_ui` makes the difference
measurable at the stdio level, mirroring FR-014 check 5's latch: while the UI thread sleeps inside `hold_ui`, an
answer to `presentation_call` can arrive only if the call does not wait for the UI thread (7.4). The ipc thread keeps
reading while an `On::Ui` handler is pending: `RpcServer::dispatch` posts an `On::Ui` handler through `UiDispatcher`
and returns, and invokes an `On::Ipc` handler on the ipc thread at once (`rpc_server.cpp:222-235`).

### 3.7 Error model

| Layer | Failure | Form |
|---|---|---|
| Transport ABI | null / unknown / empty / wrong-case / trailing-space name; null stream; negative length; null request with `requestBytes > 0` | `tresult` `kInvalidArgument`, no provider call, stream untouched (FR-104) |
| Transport ABI | response stream does not implement `ISizeableStream` (`queryInterface` ≠ `kResultOk`) | `kInvalidArgument`, no provider call, stream untouched (FR-085: "no `ISizeableStream` = transport failure"; FR-021's third class, an output stream that cannot be written, detected before the provider runs) |
| Transport ABI | `setStreamSize` returns anything but `kResultOk` (the library's stream returns `kOutOfMemory` on `bad_alloc`, FR-085) | `kInternalError`; the provider has run, the stream holds no document (FR-021's third class) |
| Transport ABI | `write` refuses or writes fewer bytes than the document | `kInternalError` (FR-021's third class) |
| Transport ABI | `std::bad_alloc` while encoding the response | `kInternalError`, stream untouched. Justified under FR-021's third class: the output cannot be written because its bytes cannot be produced. It is not recast as a contract error document: the ten codes (`presentation-api.md:582-585`) have no resource-failure code, `action_execution_failed` would misreport a change that may have been applied, and writing any document needs the same allocation (`setStreamSize`) that has just failed. Written in "VST3 transport" (3.10) |
| Transport ABI | `setPresentationEventReceiver` off the UI thread | `kResultFalse`, receiver unchanged |
| Transport ABI | `setPresentationEventReceiver` with an `FUnknown*` that lacks `IPresentationEventReceiver::iid` | `kNoInterface`, receiver unchanged (the event path's version check, 3.2) |
| Contract | any of the 8 check steps; codec decode failure (step 1); oversize; re-entry | `kResultOk` + error document (`errorResponseV1`), `reentrant_call` reason for FR-089 |
| Operation outcome | timeout, cancel, editor closed, apply failure | operation record + terminal event (except editor-closed cancel: no event) |
| Host adapter | `kNoInterface`; transport `tresult`; response that does not decode or has another major | `HostCallError::NotSupported` / `TransportFailed` / `MalformedResponse` |
| Spike RPC | the above | the Phase 1 `RpcError{code,message,data}` |

No exception crosses the module boundary: every `PLUGIN_API` method body is a `noexcept` call into the adapter, which
catches `std::bad_alloc` around the encode and answers `kInternalError` (the row above).

### 3.8 Wire schemas v1 (FR-070) and invalid fixtures (FR-025, PD8)

Each of the 15 `*.schema.json`: `$id` `urn:krate-demo:presentation:v1:<stem>` and every `$ref` URN updated. In
`common.schema.json`:

```json
"apiVersionV1": { "type": "object", "required": ["major", "minor"], "additionalProperties": false,
  "properties": { "major": { "type": "integer", "const": 1 }, "minor": { "type": "integer", "minimum": 0 } } },
"errorResponseV1": { "type": "object", "required": ["apiVersion", "error"], "additionalProperties": false,
  "properties": { "apiVersion": { "$ref": "#/$defs/apiVersionV1" }, "error": { "$ref": "#/$defs/error" } } }
```

(v0: :24-32 and :142-150.) `negotiate-presentation-version` keeps `apiVersion` (any major). `reason` stays
`segmentId` (:121), so `reentrant_call` needs no schema change. Updated with the schemas: `presentation-wire.test.mjs`
(URN :38, `SCHEMA_STEMS` :43-48), `lib/wire-checks.mjs` (:26, :355), `lib/bound-table.mjs` (:70),
`lib/doc-requirements.mjs` (`DOC_STATUS_LINE` :18, `DOC_SECTIONS` :24 plus the four appended sections of PD12), the 29
`fixtures/valid/` documents (apiVersion major 1).

New `fixtures/invalid/` (one document per rejected shape), listed in `fixtures/invalid/index.json` as
`[{ "file", "schema": "<stem>#/$defs/request|response", "codecError": "invalid_action_arguments" | "decode" }]`
(`invalid_action_arguments` for a request the plugin decodes, `decode` for a response the host decodes). Requests:
`perform-presentation-action.request.unknown-key.json`, `.missing-action.json`, `.bad-element-id.json` (grammar),
`.element-id-too-long.json` (129 characters), `.duration-too-large.json` (600001), `.timeout-zero.json`,
`set-presentation-state.request.no-changes.json`, `.too-many-changes.json` (65),
`get-presentation-state.request.too-many-elements.json` (4097), `get-operation-status.request.negative-id.json`,
`negotiate-presentation-version.request.min-above-max.json`, `not-json.request.json` (truncated text, schema
`perform-presentation-action#/$defs/request`). Every bound is the `PresentationLimits` value
(`presentation_contract.h:215-240`).

Three response fixtures cover the two `double` fields (3.2, "Non-finite and out-of-range numbers"), each a copy of
`fixtures/valid/get-presentation-state.response.json` with one `scrollFraction` value changed:
`get-presentation-state.response.scroll-above-one.json` (`vertical` 1.5), `.scroll-below-zero.json` (`horizontal`
-0.1) and `.scroll-overflow.json` (`vertical` written as the literal `1e999`; the file is text, so the literal
survives). Their `index.json` rows name `"schema": "get-presentation-state#/$defs/response"` and
`"codecError": "decode"`: the host-side decoder returns its decode error (the host adapter's `MalformedResponse`).
Ajv rejects all three (`maximum` / `minimum`; `JSON.parse` reads `1e999` as `Infinity`, which fails `maximum: 1`).

### 3.9 `presentation_contract.h` freeze (FR-067)

Status line :2 → `contract v1 (API 1.0), frozen by Krate Demo Phase 3`; :4-7 test-reach comment updated (the fixture
is scanned, the wire schemas still are not); :25 comment → "fixed for API major 1"; :26-27 new 16 random bytes
(generated once with `node -e "console.log(require('crypto').randomBytes(16).toString('hex'))"`, recorded in the ODR
record); :34 `kApiVersion{1, 0}`; `IPresentationTransport`'s IID literals are rewritten in the same step (9a). The
receiver UUID `kPresentationEventReceiverUuid` and `PresentationLimits::kMaxRequestBytes` were added in stage 3
(3.2) and are not regenerated. The revisions that `P3-06`, `P3-08`, `P3-09` and `P3-11` require are applied in 9b,
after the lanes (section 1), each with a comment citing its entry; those from the gate entries (`P3-01` .. `P3-05`,
`P3-10`, `P3-13`, `P3-14`) are applied in 9a.

### 3.10 `presentation-api.md` v1 (FR-068, FR-069, FR-101, FR-104)

- Status line: `**Status:** v1 (API 1.0), frozen by Krate Demo Phase 3.`
- Design principle 8, "Framework independence" (:58-60): its second sentence (the claim, written for v0, that
  the header is compiled into the product plugins on every operating system they ship on) is deleted (FR-117). The principle keeps its
  first sentence (C++20 standard library only) and gains: "It is compiled only in a Windows presentation build
  (`KRATE_PRESENTATION_API` ON, see Packaging)." The phrase `Framework independence` that `DOC_SECTIONS[1]` checks
  (`lib/doc-requirements.mjs:24-45`) is kept. The same deletion is made wherever this phase's spec, plan and tasks
  carry the sentence (FR-117, SC-029).
- Wire form (:725-731): the covering command for a schema change gains `--bin build/krate-demo-probes/bin/Release`,
  because the default tree `build/windows-x64-release` is OFF and its `shared_tests` has no `[presentation]` case
  (FR-111). `FR066_COMMAND_TEXT` (`lib/doc-requirements.mjs:21-22`) and its copy in `lib/wire-checks.mjs:31` change in
  the same step, and the FR-066 test (`presentation-wire.test.mjs:357`) still passes (it reads only the timing
  exclusions).
- Versioning (:74-111): the DS10 identifier rule (name = family, UUID + major = interface); the four negotiation
  examples restated for a 1.0 plugin plus the FR-071 row (host `{0,1}`..`{0,9}`, plugin `{1,0}` →
  `unsupported_api_version`).
- :247: "There is no generic dispatch by method name." → "The C++ provider has no generic dispatch by method name:
  `IPresentationProvider` has one typed method per operation. The VST3 transport dispatches by operation name over
  this closed set of eleven (see VST3 transport)." The same scoping at :663-665 ("no method invocation by name").
  `presentation-wire.test.mjs` gains a check (SC-021, FR-104): the exact unscoped sentence `There is no generic
  dispatch by method name.` occurs 0 times in `presentation-api.md`, and the scoped sentence `The C++ provider has no
  generic dispatch by method name` occurs exactly once. Neither phrase list of `DOC_SECTIONS` can express "absent", so
  this is its own test case, with the two strings held as constants in `lib/doc-requirements.mjs`
  (`UNSCOPED_DISPATCH_SENTENCE`, `SCOPED_DISPATCH_SENTENCE`).
- Threads (:452-478): DS9 of v0 kept or revised with the FR-054 / FR-055 measurements (FR-069). Drafted in 9a with
  the FR-054 result, finished in 9b with lane T's `P3-06` and lane W's half of `P3-11`.
- Errors (:580-630): reason `reentrant_call` listed with FR-089's rule.
- Proved by (:831-865): each Phase 3 row gains its FR-053 case name and the evidence line.
- Appended (PD12): "Changes from v0" (one row per change with its `P3-NN`), "VST3 transport" (choice, rejections,
  ABI, `PresentationLimits::kMaxRequestBytes` and its derivation, the receiver IID as the event path's version check,
  DS12 thread rule, re-entry rule; a change to `presentation/vst3/presentation_transport.h` or to either UUID is a
  version step under DS11), "Popups, tooltips and highlights" (D7, the FR-101 rule with `setupGenericOptionMenu(true)`
  and "an API-opened tooltip is a plugin-drawn in-frame view", SC-024). The FR-101 rule and the DS12 confirmation are
  9a drafts finished in 9b from `P3-08`, `P3-09` and `P3-11` (FR-102: written as the v1 rule only on a "does not
  block" verdict with the menu in the frame). "Packaging" (FR-113, FR-118, R-OPT), written whole in 9a (it depends on
  no lane): the option `KRATE_PRESENTATION_API`, default OFF, Windows-only (`FATAL_ERROR` elsewhere); published
  plugins are built OFF and carry no presentation code, which `tools/check-presentation-absent.js` proves on the CI
  bundles; a product plugin (Phase 11 on) puts presentation code only in controller or editor code, inside
  `#if KRATE_PRESENTATION_API` blocks, never in the processor, the DSP, the preset and update code processors include,
  or anything `process()` reaches, so the presentation build sounds identical to the published plugin;
  `tools/lint-presentation-api-guard.js` enforces the placement (the token only under `src/controller/` and `src/ui/`,
  PD17);
  the presentation build of a plugin is never installed, the demo host loads it by explicit path from its build tree,
  and it keeps the plugin's real UID (it is the same plugin, not a variant); the fixture keeps its own class IDs
  (FR-001). The four appended `DOC_SECTIONS` entries, in this order (PD12):
  ```js
  { heading: 'Changes from v0', phrases: ['P3-01', 'kApiVersion', 'reentrant_call', 'kMaxRequestBytes',
      'kPresentationEventReceiverUuid'] },
  { heading: 'VST3 transport', phrases: ['IPresentationTransport', 'IPresentationEventReceiver',
      'invokePresentationOperation', 'closed set of eleven', 'ISizeableStream', 'kMaxRequestBytes', 'reentrant_call',
      'any non-audio thread', 'version step'] },
  { heading: 'Popups, tooltips and highlights', phrases: ['setupGenericOptionMenu(true)',
      'an API-opened tooltip is a plugin-drawn in-frame view', 'native option menu', 'platform tooltip',
      'mouse use included'] },
  { heading: 'Packaging', phrases: ['KRATE_PRESENTATION_API', '#if KRATE_PRESENTATION_API', 'controller or editor',
      'by explicit path', 'real UID'] },
  ```
  The "Popups" phrases are SC-024's two greps (`setupGenericOptionMenu(true)` and the plugin-drawn tooltip sentence)
  plus FR-101's third bullet and its "mouse use included"; the "VST3 transport" phrases are FR-018's choice, FR-104's
  dispatch, FR-085's stream rule, FR-089's reason, FR-091's thread rule and DS11's version step.
  **Pending drafts fail the freeze test.** `lock.test.mjs` (3.11, written in 9b, so it does not exist while the 9a
  drafts are legitimately in the tree) gains a case that fails while `presentation-api.md` contains any
  `<!-- pending: lane` marker, naming each marker's section. 9b replaces the drafts before it writes `lock.test.mjs`,
  and the workflow's closing gate runs `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` on the frozen
  tree, so the final text of FR-069, FR-101 and the DS12 confirmation, not a draft, is what the phrase checks above
  prove.

### 3.11 Lock manifest and v0-remnant check (FR-072, FR-074)

- `apps/krate-demo/contracts/presentation/v1.lock.json`: `{ "apiVersion": {"major":1,"minor":0}, "files": [{ "path",
  "sha256" }] }` for the 15 schemas, `plugins/shared/src/presentation/presentation_contract.h` (both UUIDs,
  `kApiVersion`, `PresentationLimits` with `kMaxRequestBytes`) and
  `plugins/shared/src/presentation/vst3/presentation_transport.h` (the transport ABI: both interfaces' method
  signatures and both IID literals), hashed after CRLF → LF. Written by
  `apps/krate-demo/contracts/presentation/lib/lock.mjs --write` in 9b, as the last step of the build; checked by a new
  `lock.test.mjs`, with one case per locked file kind (a one-byte change to a schema, to the contract header and to
  the transport header each fails the check), plus the no-pending-marker case of 3.10 over `presentation-api.md`. The
  codec header holds no contract constant and is not locked.
- `apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs` + `v0-remnants.test.mjs`: patterns built at run time
  (`[':v', '0:'].join('')`, `'V' + '0"'`, and the v0 UUID in two forms built from its 16 bytes held as numbers in the
  script: the C++ form as a case-insensitive regex `bytes.map((b) => '0x' + hex2(b)).join('\\s*,\\s*')`, which matches
  `0xad, 0xf8, 0x62, 0xa8, ...` as `presentation_contract.h:26-27` writes it, across a line break, and the contiguous
  form `adf862a8f90a001f1fab80479edf6357` (case-insensitive, optionally with UUID hyphens) for text documents); scans
  `apps/krate-demo/`, `plugins/`, `tests/`, `tools/`, `specs/krate-demo/contracts/` (skipping `node_modules`,
  `build`), skips the "Changes from v0" section of `presentation-api.md` and never reads `specs/krate-demo-phase*/`.
  Self-test cases: one seeded remnant per tree (fails), one inside "Changes from v0" and one under
  `specs/krate-demo-phase2/` (ignored), in a temp copy; plus three cases built from the byte array at run time: the
  exact header line of `presentation_contract.h:27` (`    0xad, 0xf8, ..., 0x57};`) in a `.h` file (fails), the same
  bytes split across two lines (fails), and the contiguous form in a `.md` file (fails).

### 3.12 Records checker (FR-076 to FR-078)

`apps/krate-demo/probes/checks/check-records.mjs`: `ENTRY_IDS` (:33) gains `P3-01` .. `P3-15` (and any further split
ids the build stage adds, registered in the same list). Beyond FR-076's eleven, the plan splits four entries
(`P3-12` to `P3-15`; FR-076: "The plan may split entries further"). The table names the source of every entry whose
source is a gate case or a split; `P3-03` (7.4, SC-007), `P3-06` (lane T), `P3-07` (lane P), `P3-08` / `P3-09` (lane
W) and `P3-11` (7.4 SC-019, lane W) are named where those runs are designed:

| Entry | Subject | Source |
|---|---|---|
| `P3-01` | transport choice and rejections (FR-013 to FR-018), including check 6's event route, which is where the need for a host-implemented receiver interface with its own IID (`kPresentationEventReceiverUuid`, 3.2) is recorded | the `P3-01-ROW` lines of `_A` / `TransportChecks`, `_B`, `_C` (3.5); `records/P3-01/rows.jsonl`, `rows-stage2.jsonl`, `candidates/` |
| `P3-02` | event-route thread (FR-019, FR-023) | `KrateDemoFixture_EventsOnUiThreadOnly` (7.1) |
| `P3-04` | UI-thread dispatch (FR-048, SC-005) | `KrateDemoFixture_UiThreadDispatch`, `KrateDemoFixture_UiThreadCheckDetectsViolation` and the Δ results of every DS7 case: each prints `P3-04-RESULT {json}` (case, checked-mutation delta, violation delta, mode); the build task copies the lines into `records/P3-04/ds7.jsonl` and the entry's Result states the totals |
| `P3-05` | async, failure, timeout, cancel (FR-032, FR-041, FR-050, FR-051) | `KrateDemoFixture_CompletedAfterApplied`, `_FailurePaths`, `_TimeoutPath`, `_CancelPath`: each prints `P3-05-RESULT {json}` (case, operation, status sequence seen, terminal status and reason, terminal events counted); copied into `records/P3-05/results.jsonl` |
| `P3-10` | timer-driven completion on Windows (FR-058, SC-009) | `KrateDemoFixture_TimerDrivenCompletionWin32`: prints `P3-10-RESULT {json}` (completion within the deadline, drain thread = UI, the timer-path timeout row's status and reason); copied into `records/P3-10/result.json` |
| `P3-12` | Windows CI legs (SC-018, and the CI halves of SC-027 / SC-028) | the user's CI run: `Records` = `pending: CI presentation-windows` (the ON job of PD19: build, warnings, positive bundle control, fixture and `shared_tests` cases), `Result` = `pending: CI build-windows` (the product leg, OFF: guard lint, bundle check on the built bundles). **Pending R-2:** the job name `presentation-windows` holds only once R-2 is ruled and encoded in FR-077 (13) |
| `P3-13` | reference counting across the boundary (FR-019) | the refcount rows of `KrateDemoFixture_DiscoverAndNegotiateThroughBundle` (controller count back to its pre-query value) and `KrateDemoFixture_DestroyDuringRequests` (controller and host-sink counts after 200 rounds), and the adapter's one `addRef` / `release` of the receiver (3.2) |
| `P3-14` | IID byte order (FR-019) | `Presentation_TransportIidMatchesUuid` and `Presentation_EventReceiverIidMatchesUuid` (7.2): `getLong1..4()` equal the PD4 longs, and the case also prints the 16 bytes of `iid.toTUID()` (`funknown.h:332`) so the record shows the `COM_COMPATIBLE` byte order (`funknown.h:36` vs :49) the Windows build uses |
| `P3-15` | transport (a) on unmodified Profundum, the FR-017 row of `P3-01` | lane P (`lane-p-profundum.mjs`, `KrateDemoFixture_ProfundumNotSupported`): `pending: lane P` until it runs |

The heading regex (~:73) becomes
`/^###\s+(P[13]-\d{2})\s*[—–-]\s*(.*?)\s*$/`; P1 rule 1 (:170-183) unchanged. New P3 rules:
- a pending value must match `/^pending: lane ([TPW])$/` with the lane present in
  `specs/krate-demo-phase3/evidence/lanes.md`'s lane table, or `/^pending: CI ([a-z][a-z0-9-]*)$/` with
  the job present in `.github/workflows/ci.yml` (`^  <job>:` key) and the field a CI row. FR-077's parenthesis names
  `build-windows` and `test-windows`; the checker implements the rule FR-077 states ("a job of ci.yml"), so it
  accepts whatever job R-2's ruling creates. Whether `pending: CI presentation-windows` is a compliant value is
  **pending R-2**: until the user rules R-2 and the ruling is written into FR-077's row, the plan claims no
  compliance for it (13). The self-test's "job not in ci.yml" case uses an invented name. The six-field layout
  (`results.md:3-11`) is unchanged: the CI rows are the `Records` and `Result` fields of one added entry, `P3-12 —
  Windows CI legs (SC-018)`, listed in a `CI_ROWS` table in the checker (FR-076 lets the plan split entries further);
- every accepted pending is printed `ACCEPTED-PENDING <id> <field> <value>`;
- `--final` rejects any pending;
- `--lanes <file>` and `--ci <file>` override the two paths for the self-test.
Every `P3-0x-RESULT` / `P3-0x-ROW` line named in the table is printed by its case to stdout as one line of JSON; the
build task that runs the gate copies the lines from the shard logs into the entry's `records/` file, and the entry's
six fields cite that file (FR-076). An entry whose source case did not print its line is incomplete, and
`check-records.mjs` rejects it.
The eight FR-078 self-test fixtures are added to `FIXTURES` (~:615-660) and `check-records.test.mjs`.

### 3.13 Lane scripts and register (FR-107)

`specs/krate-demo-phase3/evidence/lanes.md` in Phase 2's format (`specs/krate-demo-phase2/evidence/lanes.md`: SC, Why,
What the runner does first, Exact command, What it runs, Record, Pass, Status). Scripts reuse
`apps/krate-demo/probes/driver/probe-driver.mjs` (`RpcClient` :59, `launchSpike` :501, `makeSpikeKiller` :488,
`resolveSpikeExe` :572) and `launch-env.mjs` (`protectedRoots` :169, `listRoots` :186, `compareListings` :288,
`kratePluginProcesses` :242). Each: no stdin, no prompt, exit 0 only when the record is complete and the pass rule
holds; a busy machine (a running `cmake`, `MSBuild`, `cl`, `run-gate`, `clang-tidy`, `krate_demo_host_spike` or other
`*_tests.exe` in `tasklist`) ends it non-zero with the process named, and so does a missing tool, checked before
anything is launched and named in the message (FR-107): `C:/Program Files/CMake/bin/cmake.exe` for lanes T and P,
`pwsh` for lane T's fallback, FFmpeg with `ddagrab` for lane W (below).

- `lane-t-timing.mjs`: the SC-008 steps through PD14's route, from the ON tree only (FR-112):
  1. the busy-machine refusal above;
  2. `node tools/run-cpu-tests.js --check --no-long --bin build/krate-demo-probes/bin/Release --base a7bcea25
     krate_demo_fixture_tests`; on `STALE` or `NOT BUILT`, `"C:/Program Files/CMake/bin/cmake.exe" --build
     build/krate-demo-probes --config Release --target krate_demo_fixture_tests -- -m:2 /nr:false` (installs OFF), then
     `--check` again; a second failure ends the lane non-zero. It never builds anything in `build/windows-x64-release`;
  3. `node tools/run-cpu-tests.js --no-long --bin build/krate-demo-probes/bin/Release --base a7bcea25
     krate_demo_fixture_tests`, alone; if its output says `SKIP krate_demo_fixture_tests (no timing case affected`, the
     ruled fallback: the one case by name through `tools/pin-perf-cores.ps1 -Exe ... -InputFile <case file>` (PD14);
  4. it fails when neither run's output names `KrateDemoFixture_PresentationDoesNotDelayProcess` among the cases run
     (risk R3: a case that did not run is a fail, never a pass), and parses the case's `P3-06-RESULT {json}` line into
     `records/P3-06/result.json`.
- `lane-p-profundum.mjs`: listing before; `cmake --build build/krate-demo-probes --config Release --target Profundum
  -- -m:2 /nr:false`; `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe
  "KrateDemoFixture_ProfundumNotSupported"`; the spike headless on the build-tree Profundum (`load`,
  `presentation_supported` = false, the P1-01 step file's process checks); listing after; `compareListings` =
  `identical`. From the same run it writes `P3-07` and `P3-15` (the FR-017 Profundum row of transport (a):
  `kNoInterface`, the adapter's `supported() == false`) and `records/P3-01/profundum-row.json`.
- `lane-w-window.mjs`: preconditions, all checked before the spike is launched or any timer is armed (FR-107: "a
  missing tool ... ends it non-zero with the reason named"): the busy-machine refusal; then the tool check, `ffmpeg
  -hide_banner -h filter=ddagrab` (`-h filter=<name>` "Print detailed information about the filter named
  filter_name", `-hide_banner` "Suppress printing banner", https://ffmpeg.org/ffmpeg.html "Generic options"), which
  must exit 0 and print a line starting `Filter ddagrab`; otherwise the lane exits non-zero with `ffmpeg/ddagrab
  missing` (the command may answer an unknown filter with a message and still exit 0, so the printed line is the
  test, not the exit code alone); then `ffmpeg -hide_banner -version`, whose first line is recorded in `P3-09`
  (expected `9.1`, P1-15); then the interactive-desktop check (the spike's window must be found by
  `measureWindow`). Then: spike in window mode on `KrateDemoFixtureProbe.vst3`; before the editor opens,
  `popup_close_timer {afterMs: 5000, close: "close_editor"}` must answer `kWrongState` (the window-mode wrong-state
  row that the headless run cannot reach, 7.4); then `editor_open {topmost:true}`; `output_idx`
  from `regionOnMonitor`; per realisation (a), (b), (c): arm the close timer (a: `end_menu`, b: `close_editor`), send
  `open`, heartbeat `echo_ui` every 100 ms for 5 s, at 2 s `highlight` then `clear_highlight` on
  `controls.gain_control` (terminal within 2 s through `get_operation_status`), two `ddagrab` captures (cropped and
  whole monitor, `ffmpeg-probe.mjs` `captureArgs` :91-104) mid-window, PNG + SHA-256 per frame; at most 60 s for the
  close, else "not closed" and the P1-22 containment kill. Then the platform tooltip (probe bundle), then the standard
  bundle for the FR-060 sequence with in-frame tooltip and highlight frames. Frames and timings go to
  `records/P3-08/`, `records/P3-09/`; the main loop then views each PNG and writes the yes / no column. Lane W runs
  first of the three lanes, between 9a and 9b (section 1): a refutation of DS8, of the (b) verdict or of DS12 stops the
  run before 9b (FR-066). Pass rule, thread part (3.6, stated substitution): every `presentation_call_entered` on the
  RPC thread and every event on thread `ui`; GUI-mutation threads are not read from the spike's log but cited from the
  FR-048 gate cases, and `P3-11`'s Result records that the lane's mutation-thread evidence is inferred.

Lane P builds `Profundum` in `build/krate-demo-probes`, an ON tree. That is still the unmodified Profundum FR-028 and
FR-059 need: no product plugin links `krate_presentation_vst3` or names the option in this phase (section 9), so the
option changes nothing in its build, and the tree installs nothing (FR-105, FR-112).

### 3.14 Guard lint `tools/lint-presentation-api-guard.js` (FR-113, FR-114, SC-027)

```js
// Fails when KRATE_PRESENTATION_API appears anywhere but controller or editor code (FR-113; user ruling R-OPT, 2026-12-15).
const { repoFiles, NOT_AUDIO_DIR } = require('./lint-audio-thread-allocations.js');   // PD17: one file set
const TOKEN = /\bKRATE_PRESENTATION_API\b/;
const ALLOWED = /^plugins\/[^/]+\/src\/(?:controller|ui)\//;   // FR-113's places, nothing else
/** [{ file, line, text }] for every hit in files ({ path: text }), paths repo-relative with '/'. */
function findHits(files) { /* each file not matching ALLOWED, each line matching TOKEN */ }
function selfTest() { /* the cases below, in memory */ }
function main() { /* --self-test, else findHits(repoFiles()); exit 0 clean, 1 hits, 2 internal error */ }
module.exports = { findHits };
```

No baseline: the tree has no hit today (`plugins/shared/src/presentation/presentation_contract.h` and the Phase 2 test
TUs name only `KRATE_PRESENTATION_WIRE_DIR`), and the presentation sources this phase adds under
`plugins/shared/src/presentation/` (audio-capable by the audio lint's rule, PD17) never name the option: the library is
gated in CMake, not in source. Each hit prints `file:line: KRATE_PRESENTATION_API outside controller or editor code
(FR-113)`. `--self-test` cases (FR-114: a passing and a failing case per class, plus the allowed places and the
`preset` / `update` trees that processors include):

| Case | File | Text | Expected |
|---|---|---|---|
| dsp, hit | `dsp/include/krate/dsp/core/x.h` | `#if KRATE_PRESENTATION_API` | fail |
| dsp, clean | same | `#if KRATE_SOMETHING_ELSE` | pass |
| processor, hit | `plugins/p/src/processor/processor.cpp` | `#ifdef KRATE_PRESENTATION_API` | fail |
| processor, clean | same | no token | pass |
| audio-capable, hit | `plugins/p/src/engine/voice.h` (not processor, not excluded) | `// KRATE_PRESENTATION_API` (a comment counts, PD17) | fail |
| audio-capable, clean | same | no token | pass |
| shared, hit | `plugins/shared/src/presentation/x.cpp` | `KRATE_PRESENTATION_API` | fail |
| preset, hit | `plugins/shared/src/preset/preset_state_transport.h` (included by processors) | `#if KRATE_PRESENTATION_API` | fail |
| preset, clean | same | no token | pass |
| update, hit | `plugins/p/src/update/p_update_config.h` | `#if KRATE_PRESENTATION_API` | fail |
| controller allowed | `plugins/p/src/controller/controller.cpp` | `#if KRATE_PRESENTATION_API` | pass |
| editor allowed | `plugins/p/src/ui/editor.cpp` | `#if KRATE_PRESENTATION_API` | pass |
| shared editor allowed | `plugins/shared/src/ui/x.h` | `#if KRATE_PRESENTATION_API` | pass |
| other token | `plugins/p/src/processor/processor.cpp` | `KRATE_PRESENTATION_WIRE_DIR`, `KRATE_PRESENTATION_APIX` | pass |
| superset of the audio lint | - | every allowed sample path above also matches the imported `NOT_AUDIO_DIR` (nothing audio-capable is allowed), and `NOT_AUDIO_DIR` is the audio lint's own object (identity check) | pass |

Wiring: `tools/hooks/guard-ci-gates.js` `LINTS` gains `{ script: 'lint-presentation-api-guard.js', args:
['--self-test'], ... }` and `{ script: 'lint-presentation-api-guard.js', ... }` (the gate's list, :39-101), and
`ci.yml` runs both forms in `build-windows` (3.17), which `tools/lint-gate-mirrors-ci.js` then finds mirrored
(`workflowChecks` :37, `gateMirrors` :66, `missing` :79). The audio lint's export line (:475) becomes `module.exports = { scan, compare, repoFiles,
NOT_AUDIO_DIR };`; its `--self-test` and its run stay green with no baseline change (FR-085).

### 3.15 Bundle check `tools/check-presentation-absent.js` (FR-115, SC-028)

```js
// Proves a bundle carries no Presentation API code: the transport interface's IID bytes are absent (PD18).
/** The 16 bytes of kPresentationInterfaceUuid, parsed from presentation_contract.h (exit 2 unless exactly 16). */
function interfaceUuidBytes(headerText) {}
/** The search patterns: { uuidOrder, comOrder } (16 bytes each), halves derived by the caller. */
function iidPatterns(uuid) {}   // comOrder = [u3,u2,u1,u0, u5,u4, u7,u6, u8..u15] (funknown.h:36-47)
/** [{ file, order, offset }]: whole-16 hits, or both 8-byte halves of one order in one file. */
function findIid(buffer, patterns) {}
function main() {}   // node tools/check-presentation-absent.js <bundle.vst3> [...] | --self-test
```

Every regular file under each bundle directory is read (the PE under `Contents/x86_64-win/` and the resources); a
bundle path that does not exist, or a bundle with no file under `Contents/x86_64-win/`, is exit 2, never a pass. Exit
0: no hit in any bundle; 1: a hit, printed `file: presentation interface IID (<order>) at offset <n>`. `--self-test`
builds fake bundles in a directory under `os.tmpdir()` it removes afterwards: random bytes only (0); the COM order
embedded (1); the UUID order embedded (1); the two COM halves separated by 7 other bytes, as two `mov r64, imm64`
would lay them out (1); only the first half (0); a missing path (2); a bundle without `Contents/x86_64-win/` (2); and
the real header parses to 16 bytes. Wiring: `guard-ci-gates.js` `LINTS` gains `{ script: 'check-presentation-absent.js',
args: ['--self-test'], ... }` (the gate already runs a `check-` self-test, `check-build-warnings.js`, :91);
`lint-gate-mirrors-ci.js` mirrors only `lint-` and `gen-` scripts (`workflowChecks`, :37-49), so the bundle run itself stays CI-only,
like `check-bundle.js` (`CI_ONLY`, :32-34). Agent-run evidence (SC-028, 7.4): the self-test; exit 0 on the existing OFF bundles
`build/windows-x64-release/VST3/Release/*.vst3` (read only, nothing built); exit 1 on
`build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3`. CI evidence: 3.17.

### 3.16 Phase 2's presentation tests behind the option (FR-111, SC-026)

`plugins/shared/tests/CMakeLists.txt`: `test_presentation_contract.cpp` leaves the `add_executable(shared_tests ...)`
list (:40); `KRATE_PRESENTATION_WIRE_DIR` leaves the shared `target_compile_definitions` (:95-99); and the isolation
target (:117-131) moves; all into one block after the existing link and option lines:

```cmake
# Krate Demo (FR-111, user ruling R-OPT): presentation cases exist only in a Windows presentation build.
if(KRATE_PRESENTATION_API)
    target_sources(shared_tests PRIVATE
        test_presentation_contract.cpp   # Krate Demo Phase 2 (FR-060)
        test_presentation_vst3.cpp)      # Phase 3 (7.2)
    target_link_libraries(shared_tests PRIVATE krate_presentation_vst3)
    target_compile_definitions(shared_tests PRIVATE
        KRATE_PRESENTATION_WIRE_DIR="${CMAKE_SOURCE_DIR}/apps/krate-demo/contracts/presentation")
    foreach(_iso presentation_contract_isolation presentation_wire_codec_isolation)   # SC-011
        add_library(${_iso} OBJECT ${_iso}.cpp)
        target_include_directories(${_iso} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
        target_compile_features(${_iso} PRIVATE cxx_std_20)
        target_compile_options(${_iso} PRIVATE /W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458)   # shared_tests' flags
        add_dependencies(shared_tests ${_iso})
    endforeach()
endif()
```

With OFF, `shared_tests` builds without them on every OS, Windows included; macOS and Linux never configure ON
(FR-110), so their `shared_tests` has no presentation case (FR-116). SC-026 is checked in `build/krate-demo-off` (PD16,
R-3): `shared_tests --list-tests "[presentation]"` lists 0 cases, no presentation project file exists, and no
`*.vcxproj` names `KRATE_PRESENTATION_API`; the same listing in `build/krate-demo-probes` shows every Phase 2 and
Phase 3 `[presentation]` case. The record goes to `specs/krate-demo-phase3/evidence/sc-026-off-tree.txt`.

### 3.17 CI (FR-086, FR-115, FR-116; R-2)

`.github/workflows/ci.yml`, edited only (the user triggers CI):

- **Paths.** The push and pull-request `paths` (:6-14, :17-25) and the `shared` change filter (:100-102) gain
  `apps/krate-demo/fixture-plugin/**` (FR-086).
- **`build-windows` stays OFF** (configure :552 unchanged; no fixture target joins `TARGETS`, :559-596, since no
  fixture target exists in an OFF tree; the manifest and upload steps, :631-692, unchanged). **Pending R-2:** FR-086's
  bullets 2 to 4 (the `build-windows` `TARGETS`, the manifest selection, the bundle upload for the `test-windows`
  shards), FR-077's job list and SC-018's "uploaded beside the test binaries ... runs in the shard jobs" describe the
  R-2 alternative, not this design. The plan claims no compliance for those rows until the user rules R-2 and the
  ruling is written into FR-077, FR-086 and SC-018 first (13). Two additions:
  - a step before "Configure CMake", `Presentation API guard lint (KRATE_PRESENTATION_API never on the audio path)`,
    running `node tools/lint-presentation-api-guard.js --self-test` and `node tools/lint-presentation-api-guard.js`.
    It sits in `build-windows`, not in the lint job, because SC-023 allows `ci.yml` hunks only in the path filters,
    `build-windows`, `test-windows` and the ON configuration; `build-windows` runs on every non-sanitizer,
    non-long-tests trigger (:482), so the lint runs on every push and pull request;
  - in "Validate + resource-check built bundles" (:694-742): `node tools/check-presentation-absent.js --self-test`
    before the "No bundles built" exit (:733), and `node tools/check-presentation-absent.js "${BUNDLES[@]}"` after
    `check-bundle.js` (:735), on exactly the product bundles this run built (FR-115).
- **New job `presentation-windows`** (PD19), the Windows-only ON configuration (FR-116):
  - `runs-on: windows-2022` (the pin of `build-windows`, :473-480), `needs: detect-changes`, `if: ${{
    !inputs.sanitize && !inputs.long-tests && (needs.detect-changes.outputs.shared == 'true' ||
    needs.detect-changes.outputs.infra == 'true') }}` (a release call for one plugin sets both false, :140-142),
    `timeout-minutes: 60`; the same `env` block as `build-windows` (:488-493);
  - steps copied from `build-windows`: Checkout with submodules, Cache FetchContent (same path `build/_deps` and key,
    so no new cache entry; its `cache-budget:` comment kept), Setup MSVC, Install ccache, Restore ccache (restore only;
    this job never saves, so the Actions cache budget does not grow, `lint-actions-cache-budget.js`);
  - Configure: `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=${{ env.BUILD_TYPE }} -DKRATE_TEST_PCH=ON
    -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF` plus the two
    launcher arguments of :552 (its own runner, so `build/` is free and the layout equals CI's product tree: executables
    in `build/bin`, bundles in `build/VST3/Release`, :635-637, the layout PD7 walks);
  - Build: `set -o pipefail; cmake --build build --config ${{ env.BUILD_TYPE }} --parallel --target
    krate_presentation_vst3 KrateDemoFixture krate_demo_fixture_tests shared_tests 2>&1 | tee build-output.log`. The
    target list is written inline, never as `TARGETS="$TARGETS ..."` or a quoted `key:Target:extras` triple, so
    `tools/pre-pr-check.js`'s reader of `ci.yml` (`readCi`, :67-99) sees nothing new and its self-test (:212-240) holds;
  - `node tools/check-build-warnings.js build-output.log` (zero warnings, FR-109);
  - positive control: `if node tools/check-presentation-absent.js build/VST3/Release/KrateDemoFixture.vst3; then echo
    "::error::the bundle check cannot see the presentation interface"; exit 1; fi` (SC-028 in CI's compiler output);
  - tests: `printf 'krate_demo_fixture_tests\nshared_tests\n' > build/test-manifest.txt` and `node
    tools/ci-test-shard.js --os windows --bin build/bin --manifest build/test-manifest.txt --shard 0 --count 1 --long
    false --log-dir build/test-logs` (the per-push filter `~[performance]~[perf]~[benchmark]~[!benchmark]~[long]`,
    `ci-test-shard.js:129-131`, so the hidden lane cases and the timing case stay out). `shared_tests` runs whole here
    (about 80 s on CI, `tools/ci-test-times.json` `per_push`), because `ci-test-shard.js` has no per-suite filter;
    its non-presentation cases also run OFF in `test-windows`;
  - Upload shard log (`if: always()`), as `test-windows` does.
- **`test-windows`** unchanged. macOS and Linux jobs unchanged; they never configure ON (FR-116), so their
  `shared_tests` drop Phase 2's presentation cases through 3.16 alone.

The fixture's legs leave `ci.yml` when Phase 5 moves the native build to `demo-ci.yml` (FR-086, Review notes).

---

## 4. Contracts and versions

| Contract | Version | Checked where |
|---|---|---|
| `presentation_contract.h` | 0.1 → 1.0 | `negotiatePresentationVersion` (major exact, minor ≤); `Presentation_VersionNegotiation`; DS11 lock (`lock.test.mjs`) |
| Wire schemas (15) | v0 → v1 (`urn:krate-demo:presentation:v1:<stem>`) | `$id`; `apiVersionV1` const major 1; Ajv in `presentation-wire.test.mjs`; the codec's response decode rejects another major (`Presentation_CodecRejectsOtherMajor`); `Presentation_ContractMatchesWireSchema`; lock |
| Event documents | no `apiVersion` field (`event.schema.json`) | versioned by the receiver IID (next row), not by the codec |
| `IPresentationTransport` | IID from the v1 UUID (PD4) | `queryInterface`; `Presentation_TransportIidMatchesUuid` (FR-073); the transport header is locked |
| `IPresentationEventReceiver` | IID from `kPresentationEventReceiverUuid`, fixed for major 1 (3.2) | the adapter's `queryInterface` on the host's `FUnknown*` (`kNoInterface` refused); `Presentation_EventReceiverIidMatchesUuid`; UUID and literals locked |
| Request size bound | `PresentationLimits::kMaxRequestBytes` = 1048576, derived from the per-field bounds (3.2) | step 1 in the adapter; `Presentation_TransportRejectsOversize`, `Presentation_TransportAnswersMaximalRequest`; locked with the header |
| Fixture presentation schema | `schemaRevision` 1 | `schema_revision_mismatch` guards |
| Probe entry layout | Phase 1 layout + `P3-NN` | `check-records.mjs` |
| Lock manifest | `v1.lock.json` (15 schemas, `presentation_contract.h`, `presentation/vst3/presentation_transport.h`) | `lock.test.mjs` |
| Build option `KRATE_PRESENTATION_API` | OFF by default; ON only on Windows (R-OPT) | configure: `cmake/KratePresentationApi.cmake` (`FATAL_ERROR` when ON and not `WIN32`); source: the guard lint (3.14) allows it only in controller and editor code (PD17); binary: the bundle check (3.15) keeps the interface out of OFF bundles |

---

## 5. Dependencies (no model, speech or MCP library; no network call)

| Dependency | Version | Source |
|---|---|---|
| VST3 SDK | 3.8.1, vendored | `extern/vst3sdk/` (files cited inline) |
| VSTGUI | vendored with the SDK | `extern/vst3sdk/vstgui4/` |
| Catch2 | v3.16.1 | root `CMakeLists.txt:438`; `WarnAbout::NoAssertions` (`catch_interfaces_config.hpp:29`), `ConfigData::warnings` (`catch_config.hpp:79`) |
| nlohmann_json | v3.12.0, PRIVATE to `krate_presentation_vst3` | root `CMakeLists.txt:545-552` |
| Ajv | 8.20.0 (devDependency) | `apps/krate-demo/contracts/package.json` |
| Node.js | v24.23.0 (Phase 1 environment record) | `node --test` |
| FFmpeg | 9.1 (`9.1-full_build-www.gyan.dev`), `ddagrab` | https://ffmpeg.org/ffmpeg-filters.html#ddagrab; results.md P1-15, P1-18 |
| MSVC ASan | `/fsanitize=address` | https://learn.microsoft.com/en-us/cpp/sanitizers/asan; root `CMakeLists.txt:141` |
| Win32 `SetWindowPos`, `SetTimer`, `EndMenu`, `GetModuleFileNameW` | user32 / kernel32 | https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos, .../nf-winuser-settimer, .../nf-winuser-endmenu, https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-getmodulefilenamew |
| `actions/upload-artifact` | v7.0.2 (pinned `cf430e03`, `ci.yml:685`) | https://github.com/actions/upload-artifact ("If multiple paths are provided as input, the least common ancestor of all the search paths will be used as the root directory of the artifact") |
| `actions/download-artifact` | v8.0.2 (`ci.yml`, test-windows; the R-2 alternative only) | https://github.com/actions/download-artifact |
| CMake | 3.31.3 on this machine (`cmake --version`); `CMAKE_EXPORT_COMPILE_COMMANDS` "implemented only by Makefile Generators and Ninja Generators"; `WIN32` "set to True when the target system is Windows, including Win64" | https://cmake.org/cmake/help/v3.31/variable/CMAKE_EXPORT_COMPILE_COMMANDS.html, https://cmake.org/cmake/help/v3.31/variable/WIN32.html |
| ccache (CI, `presentation-windows`) | 4.14.3, the pinned zip and SHA-256 of `build-windows` (`ci.yml:492-493`, :519-528) | https://github.com/ccache/ccache/releases |

---

## 6. Safety design

- **Never the user's setup.** Bundles load only through `findFixtureBundle` (PD7) and FR-059's one-root guard. Every
  editor-opening case holds `Krate::TestSupport::ScopedSettingsDirRedirect` (`tests/test_helpers/scoped_settings_dir.h:65`).
  `FixtureEditor` never calls `enableZoom`. Every file a case writes goes to a directory it creates under
  `std::filesystem::temp_directory_path()` and removes. SC-001's listing uses `launch-env.mjs` `protectedRoots` +
  `listRoots` (it covers the SC-001 roots and two more), through a small script
  `specs/krate-demo-phase3/evidence/system-listing.mjs --out <file>` run before the build, after it, and after the
  gates.
- **Nothing installs.** FR-002's three checks (3.3, `fixture-isolation.test.mjs`, SC-001). Every tree this phase
  configures has `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF`: the ON trees
  `build/krate-demo-probes` (PD1), `build/windows-ninja` after its reconfigure (PD15), `build-asan` (7.4) and CI's
  `presentation-windows` (3.17) (FR-112), and the OFF tree `build/krate-demo-off` (PD16). `build/windows-x64-release`
  is never configured ON and never builds the fixture (FR-112); the only use of it is the read-only bundle check of
  SC-028 (3.15).
- **No product plugin touched.** No file under `plugins/<product>/` changes; `plugins/shared` gains only the new
  library, its tests and the option gating of Phase 2's tests. Profundum is built only by lane P in the phase tree.
- **Published plugins carry no presentation code (R-OPT).** The option is OFF by default and refused off Windows
  (3.1); OFF compiles no presentation target and no presentation test (FR-111, SC-026); the guard lint allows
  `KRATE_PRESENTATION_API` only in controller and editor code (`src/controller/`, `src/ui/`) and fails it in every
  other source file, the processor, the DSP and the `preset/` / `update/` code processors include among them (3.14,
  PD17, SC-027). What it proves is placement: no presentation block can sit in code the processor compiles. Code
  inside an allowed block still has to keep the one parameter path (no presentation operation changes a parameter,
  FR-040); the guard does not prove that, and this phase proves it only for the fixture
  (`KrateDemoFixture_PresentationDoesNotChangeParameters`); the bundle check proves the interface absent from every product bundle CI builds
  (3.15, SC-028).
- **Presentation builds are loaded, never installed (FR-118).** The spike loads the fixture, and from Phase 5 the demo
  host loads a plugin's presentation build, by explicit path from the build tree, behind the same one-root guard
  (PD7, FR-059). A presentation build keeps the plugin's real UID (it is the same plugin); the fixture keeps its own
  class IDs (FR-001). No tree that builds one installs anything (FR-112).
- **Semantic, never positional.** No coordinate in the fixture schema, the wire, the spike's RPC (PD10). Internal
  rectangles (overlay placement, the tooltip rect, the menu's `where`) never leave the plugin.
- **No input injection.** PD9's close calls are `EndMenu()` and `CFrame::close()`; no `SendInput`, no synthesised
  VSTGUI event.
- **Both Phase 1 checkers cover the new code.** `apps/krate-demo/probes/checks/no-input-injection.mjs` and
  `no-ai-no-network.mjs` have fixed `ROOTS` (`no-input-injection.mjs:12-15`, `no-ai-no-network.mjs:18-21`: the probe
  tree and `specs/krate-demo-phase1/evidence`) and no option to add one (`--self-test`, `--repo` only), so as they stand
  they never see the fixture, the transport or the Phase 3 lane scripts, including `lane-w-window.mjs`, the one
  script that drives a real desktop window unattended. Both gain three roots:
  `apps/krate-demo/fixture-plugin` (`.cpp`, `.h`, `.mjs`, `CMakeLists.txt`), `plugins/shared/src/presentation`
  (`.cpp`, `.h`) and `specs/krate-demo-phase3/evidence` (`.js`, `.mjs`, `.json`). Each checker's self-test gains, per
  new root, one caught fixture (for input injection: a `SendInput(` call in a fixture `.cpp`, a `->onMouseDown(` call
  in a presentation `.cpp`, a `'user32'` FFI string in an evidence `.mjs`; for AI / network: a model-package name in
  an evidence `.mjs` (`name:` rule), a non-local URL string in a fixture `.mjs` (`url-non-local`), a `0.0.0.0` bind
  string in a presentation `.cpp` (`bind-any-v4`); `no-ai-no-network.mjs:126-139`)
  and one clean fixture, and each `.test.mjs` "real tree scans clean" case (`no-input-injection.test.mjs:163`,
  `no-ai-no-network.test.mjs:234`) runs over all five roots and must stay clean. The existing one-file exemption
  (`window-rect.mjs`, `node-user32-ffi`, `no-input-injection.mjs` `EXEMPTIONS`) is unchanged; `lane-w-window.mjs`
  imports `window-rect.mjs` and names no `user32` itself.
  **VSTGUI's current event API.** The checker's two VSTGUI patterns know only the legacy calls
  (`vstgui-view-event-call`, `no-input-injection.mjs:29`: `onMouseDown|onMouseMoved|onMouseUp|onKeyDown|onKeyUp`;
  `vstgui-platform-mouse-call`, :30: `platformOnMouse\w*`). The vendored VSTGUI delivers input through
  `CView::dispatchEvent(Event&)` (`vstgui4/vstgui/lib/cview.h:96`), `onMouseDownEvent` / `onMouseMoveEvent` /
  `onMouseUpEvent` / `onMouseWheelEvent` (:105, :107, :109, :119), `onKeyboardEvent` (:220), `CFrame::dispatchEvent`
  (`cframe.h:227`, :288), `dispatchEventToChildren` (:289), `CViewContainer::dispatchEventToSubViews`
  (`cviewcontainer.h:300`), the frame hooks `onMouseEvent` / `onKeyboardEvent(event, frame)` (`cframe.h:326`, :353)
  and `IPlatformFrameCallback::platformOnEvent(Event&)` (`platform/iplatformframecallback.h:39`). Open question 2's
  forbidden Escape, written `frame->getModalView()->onKeyboardEvent(e)` or `frame->dispatchEvent(e)`, matches neither
  legacy pattern, and Phase 3 is the first phase whose VSTGUI view code (overlays, popup trigger, `[lifecycle]` cases)
  these roots scan. `PATTERNS` (:22) therefore gains two rules:
  - `vstgui-event-dispatch-call`: `/(?:\.|->)\s*(?:dispatchEvent|dispatchEventToChildren|dispatchEventToSubViews|onMouseDownEvent|onMouseUpEvent|onMouseMoveEvent|onMouseWheelEvent|onKeyboardEvent|onMouseEvent)\s*\(/g`,
    a member call through `.` or `->`; a qualified base call (`CViewContainer::onMouseDownEvent (event);`) and an
    override definition (`void onMouseDownEvent (MouseDownEvent& event) override`) stay clean, as the existing rule
    already treats the legacy names;
  - `vstgui-platform-event-call`: `/\bplatformOnEvent\s*\(/g`, as the existing `platformOnMouse\w*` rule.
  `SELF_TEST_CASES` (:76) gains, built with the file's `j(...)` splitting so the table never matches itself (:4):
  caught `frame->getModalView ()->onKeyboardEvent (e);` (lang `cpp`, as a fixture `.cpp`), caught
  `frame->dispatchEvent (ev);` (as a presentation `.cpp`), caught `view.onMouseDownEvent (down);`, caught
  `container->dispatchEventToChildren (ev);`, caught `frame->onMouseEvent (ev, frame);`, caught
  `callback->platformOnEvent (ev);`; clean `CViewContainer::onMouseDownEvent (event);` and clean
  `void onKeyboardEvent (KeyboardEvent& event) override;`. A grep of the roots that exist today
  (all of `apps/krate-demo`, `specs/krate-demo-phase1/evidence`, `plugins/shared/src/presentation`; the Phase 3
  evidence directory does not exist yet) finds no hit of either new rule, so "real tree scans clean" stays green and binds the new code from its first line. The fixture forwards
  input to a base only by a qualified call (3.3).
  The tooling lane runs
  `node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test`,
  `node apps/krate-demo/probes/checks/no-input-injection.mjs`,
  `node apps/krate-demo/probes/checks/no-ai-no-network.mjs --self-test`,
  `node apps/krate-demo/probes/checks/no-ai-no-network.mjs`, and
  `node --test apps/krate-demo/probes/checks/*.test.mjs`.
- **Threads.** DS7 check at every mutation site; the audio thread takes no presentation lock (FR-054); the processor
  includes nothing of presentation (FR-003, `fixture-isolation.test.mjs`).
- **Crash containment.** `PLUGIN_API` bodies are `noexcept` forwards; decoders catch everything; a request over
  `PresentationLimits::kMaxRequestBytes` is refused before parsing.
- **Machine load.** Builds `-m:2 /nr:false`; gates `--share 4`; ASan run, SC-019 run and the `build/krate-demo-off`
  build (PD16) each alone; the `build/windows-ninja` reconfigure (PD15) is a configure only, never a build; lanes one at
  a time in the main loop.

---

## 7. Test plan

Executables: `krate_demo_fixture_tests` (`build/krate-demo-probes/bin/Release`; CI `build/bin` of
`presentation-windows`), `shared_tests` (its `[presentation]` cases exist only in an ON tree, 3.16). Gate commands:
SC-002 and SC-003 exactly as written in the spec (both pass `--bin build/krate-demo-probes/bin/Release`, an ON tree).
CI job proving each C++ case of 7.1 and 7.2: `presentation-windows` (3.17, R-2), the Windows-only ON configuration.
The Linux and macOS legs and `test-windows` run `shared_tests` OFF, with no presentation case (FR-116); no
`ci.yml` change for the macOS and Linux jobs (SC-023).

### 7.1 `krate_demo_fixture_tests` (tags `[krate-demo][fixture]` + topic)

`tests/fixture_test_main.cpp`: `Catch::Session session; session.configData().warnings =
Catch::WarnAbout::NoAssertions` (or-ed with the parsed value after `applyCommandLine`), `enableFTZDAZ()`,
`Krate::DSP::pinSimdDispatchForTests()`, `void* moduleHandle = nullptr;` as `plugins/shared/tests/test_main.cpp`.
`tests/CMakeLists.txt`: sources below, `module_win32.cpp` from the SDK (as the spike), links
`krate_demo_fixture_core sdk_hosting Catch2::Catch2 test_helpers`, compile definitions
`KRATE_DEMO_FIXTURE_UIDESC="${CMAKE_CURRENT_SOURCE_DIR}/../resources/editor.uidesc"` and
`KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR`, `add_dependencies(krate_demo_fixture_tests KrateDemoFixture)` (the bundle must
exist for FR-007), `catch_discover_tests`. No allocation-override TU.

**Shared test support** (`apps/krate-demo/fixture-plugin/tests/fixture_test_support.{h,cpp}`; not under
`tests/test_helpers/`, which SC-023 keeps unchanged):
- `FixtureDs7DeltaGuard` (FR-048, SC-005): an RAII object constructed at the top of a case. It reads
  `FixtureUiThreadCheck`'s two counters (violations, checked mutations) through `FixtureTestAccess` and
  `std::uncaught_exceptions()`. `requireClean()`, called as the case's last statement, does
  `REQUIRE(violations delta == 0)` and, in the default mode, `REQUIRE(checked delta >= 1)`; the destructor repeats
  the two checks with `CHECK` (which never throws) when `requireClean()` was not reached and no exception is in
  flight, so a case that returns early still asserts. Mode `Ds7Mode::ViolationsOnly` drops the `>= 1` bar for a case
  that by design applies no mutation. The counters are plain atomics, counted in every configuration, so the Release
  gate asserts what DS7's Debug `assert` alone would only check in Debug. The counters live in the test executable's
  `krate_demo_fixture_core`; a case that loads the bundle module (its own copy of the core) cannot read them, so the
  bundle cases have no DS7 column entry.
- `requireStateEqualsViews(FixtureController&)` (FR-052): reads the views through `FixtureTestAccess` (the visible
  page of the tab container, whether the popup overlay is attached, whether the highlight overlay is attached over the
  control, whether the tooltip view is shown: exactly FR-052's four fields) and compares them field by field with a
  `get_presentation_state` answer for every element. It reads no control value: `elementState` has no value field
  (`common.schema.json:96-108`, `additionalProperties: false`), and a control's value is parameter state, which the
  Presentation API never holds (one parameter path). The slider-versus-parameter comparison stays in
  `KrateDemoFixture_AutomationDuringPresentation`, against `getParamNormalized`. It must run on the UI thread after
  the drain that applied the last operation.

Column DS7: **Δ** = the case holds `FixtureDs7DeltaGuard` in the default mode (0 new violations, at least 1 checked
mutation; a case whose subject operation is never applied, such as a timeout, a cancel or a refusal, ends with one
applied `select` so the bar is not vacuous); **0** = `Ds7Mode::ViolationsOnly` (the case applies no mutation);
**own** = the case's own exact assertion; **-** = no in-process fixture core (bundle or lane-P cases). Column FR-052:
**S** = `requireStateEqualsViews` after every operation of the case, where "after an operation" means after the
drain that applied it (or, for an operation that is never applied, after the drain that made it terminal); a row's
text names a narrower point where the case's subject forbids a drain per operation. FR-052's "async, lifecycle and
end-to-end cases" are, by file: every case of `fixture_async_test.cpp`, every `[lifecycle]` case of
`fixture_lifecycle_test.cpp`, `KrateDemoFixture_EndToEndThroughTransport`, `KrateDemoFixture_SinkReentryRejected`
and `KrateDemoFixture_TimerDrivenCompletionWin32` (the one case whose apply comes from the real timer). Each carries
S. Cases outside that set carry S where they mutate the views; the bundle, schema, error-precedence, event-counting,
thread and timing cases do not (their subject is not view state, and the FR-052 comparison is in the set above).

| Case | Spec | File | Assertion strategy | DS7 | FR-052 | Lane |
|---|---|---|---|---|---|---|
| `KrateDemoFixture_DiscoverAndNegotiateThroughBundle` | FR-007, SC-002, FR-019 | `fixture_bundle_test.cpp` | `VST3::Hosting::Module::create` (`module.h:160`) on the PD7 path; prints `FIXTURE-BUNDLE`; controller from factory; `queryInterface` = `kResultOk`; host adapter negotiate = `Krate::Presentation::kApiVersion` (symbolic, from the header in the tree: 0.1 until 9a, 1.0 from 9a, so the case is green in every gate); refcount via `addRef()`/`release()` return values equal before/after (a `P3-13` row) | - | | gate, CI |
| `KrateDemoFixture_BundleLocatorRefusesSystemRoots` | FR-007 | same | locator given a path under each system root, one outside the tree and one bundle of another configuration refuses before load | - | | gate |
| `KrateDemoFixture_ProfundumNotSupported` `[.][krate-demo-profundum]` | FR-059, SC-014, FR-017 | same | one-root guard; `kNoInterface`; adapter `supported()==false`; prints `P3-15-ROW {json}` | - | | lane P only |
| `KrateDemoFixture_TransportChecks` (candidate (a), the eight rows) | FR-013, FR-014, FR-017, SC-013 | `fixture_transport_test.cpp` | named `KrateDemoFixture_TransportCandidateA` in stage 2 on the fixture-local interface, renamed and ported in stage 3, rows re-measured at stage 4 (3.5); one `SECTION` per check; check 3 on an in-process plain `EditControllerEx1` without the interface (`kNoInterface` and a null out pointer; from the port also `supported()==false`, 3.5); check 5 by latch (3.5), its mutating `select` drained after the latch; check 8 through `ConnectionProxy`; prints `P3-01-ROW` lines, each with `arrivalThread` (FR-017, 3.5) | Δ | | gate |
| `KrateDemoFixture_TransportCandidateB`, `_C` | FR-013, FR-015, FR-016 | `fixture_candidate_*_test.cpp` (deleted after P3-01) | measured rows; at least one failed check each; `_C` adds the four view-lifetime rows of 3.5 (FR-016) | Δ | | stage 2 only |
| `KrateDemoFixture_GatedSchemaHasFiveElements` | FR-103, SC-020 | `fixture_schema_test.cpp` | exactly the five ids; none starts with `probe.` | 0 | | gate |
| `KrateDemoFixture_SchemaStableWithAndWithoutEditor` | FR-039 | same | document equal with and without editor | 0 | | gate |
| `KrateDemoFixture_SchemaValidatesAgainstHelpers` | FR-005 | same | `Presentation_*` helpers accept it; capabilities equal the FR-005 set; and each element's `actions` list **equals**, in add. §4.3 order, its type's row in `presentation-api.md:184-192` minus `scroll_to`: `main.controls_tab` and `main.about_tab` {`select`, `highlight`, `clear_highlight`}; `controls.mode_popup` {`open`, `close`, `highlight`, `clear_highlight`}; `controls.gain_control` {`highlight`, `clear_highlight`}; `controls.gain_control.tooltip` {`show_tooltip`, `hide_tooltip`}. The helpers check only a subset (`isActionAllowedForType`, `presentation_contract.h:613`), so this equality is what catches a dropped action | 0 | | gate |
| `KrateDemoFixture_StateEqualsViews` | FR-052, FR-038 | `fixture_state_test.cpp` | after each op, `requireStateEqualsViews`; `unknown_element` row | Δ | S | gate |
| `KrateDemoFixture_CompleteState` | FR-038 | same | every element, `visible`, `available`, every property | 0 | | gate |
| `KrateDemoFixture_SetStateAllOrNothing` | v0 FR-015 | same | a request with one bad change applies none; a following valid request applies | Δ | S | gate |
| `KrateDemoFixture_ResetToDefaults` | FR-037 | same | defaults after reset; completed only after all applied | Δ | S | gate |
| `KrateDemoFixture_VisibilityAndTabSwitch` | FR-035, FR-036 | same | FR-036 first, on the controls page: `open` on `controls.mode_popup` twice and `show_tooltip` on `controls.gain_control.tooltip` twice, each drained; `REQUIRE` exactly one `FixtureOverlayPopup` and exactly one shown `FixtureTooltipView` attached to the frame (counted over the frame's children through `FixtureTestAccess`, and the `OverlayPopup` / `TooltipView` live counts each 1); then FR-035: about tab closes popup, clears highlight, hides tooltip, reports `visible:false` | Δ | S | gate |
| `KrateDemoFixture_NoOpSuccess` | FR-034 | `fixture_events_test.cpp` | one real change first, then the no-op: no state event, one terminal event | Δ | | gate |
| `KrateDemoFixture_EventEmission` | FR-033, FR-034 | same | per op exactly one terminal event; state events only on change | Δ | | gate |
| `KrateDemoFixture_EventsOnUiThreadOnly` | FR-023, FR-019, P3-02 | same | the host receiver records `std::this_thread::get_id()` for every event of: `select`, `open`, `highlight`, a `cancel_operation` issued from a non-UI request thread on a pending operation, a timeout through the injected clock, and `reset_presentation_state`; `REQUIRE` each recorded id equals the UI thread's, and that the cancelled operation's terminal event arrives only after the next drain; prints `P3-02-RESULT {json}` (events seen, threads) | Δ | S | gate |
| `KrateDemoFixture_ErrorPrecedence` | FR-031 | `fixture_errors_test.cpp` | one row per reachable check step, lowest step wins. Each row is issued from a non-UI request thread while the UI thread is held on a `std::latch` (as FR-014 check 5, 3.5); the row's error response must be returned while the latch is still held, so the error came at once on the calling thread with no UI drain in between ("return the error at once"); a 10 s hang guard per row fails the case | 0 | | gate |
| `KrateDemoFixture_CompletedAfterApplied` | FR-032, FR-050 | `fixture_async_test.cpp` | DS6 delay; `accepted`/`pending` first; `completed` only when views changed; query after completed shows applied | Δ | S | gate |
| `KrateDemoFixture_TimeoutPath` | FR-041, FR-051 | same | injected clock past `timeoutMs` → `operation_timeout` | Δ | S | gate |
| `KrateDemoFixture_CancelPath` | FR-051 | same | cancel pending; `alreadyTerminal` on finished; unknown id error | Δ | S | gate |
| `KrateDemoFixture_FailurePaths` | FR-051 | same | `action_execution_failed` via seam; `element_unavailable` on hidden element | Δ | S | gate |
| `KrateDemoFixture_OperationRecords` | v0 FR-016 | same | 257 terminal → oldest dropped; S after every drain (the case drains in batches of at most 32) and after the final drain | Δ | S | gate |
| `KrateDemoFixture_PendingLimit` | v0 FR-034 | same | 257th non-terminal → `too_many_pending_operations`; no drain may run while the 256 are pending, so S runs once with all 256 queued (nothing applied: the snapshot must still equal the unchanged views) and once after the final drain | Δ | S | gate |
| `KrateDemoFixture_QueriesFromSnapshot` | FR-093 | same | query while a mutation is queued answers at once, never `accepted`; S before the drain (the snapshot equals the not-yet-changed views) and after it | Δ | S | gate |
| `KrateDemoFixture_NestedDrainDuringApply` | 3.3 "Drain and re-entry", FR-032, FR-033, FR-052 | same | explicit drain seam; operations A and B queued, `FixtureTestSeams::onApply` makes A's apply queue C and call `FixtureTestAccess::drain` re-entrantly on the UI thread; a 10 s hang guard (no deadlock); after the outer drain returns: `requireStateEqualsViews`, the published snapshot includes C's change, and exactly one terminal event per operation (A, B, C) | Δ | S | gate |
| `KrateDemoFixture_UiThreadDispatch` | FR-048, SC-005 | `fixture_threads_test.cpp` | requests from 2 threads | Δ | | gate |
| `KrateDemoFixture_UiThreadCheckDetectsViolation` | DS7, SC-005 | same | one mutation from another thread under `ScopedExpectedUiThreadViolation`; exactly 1 | own | | gate (every config) |
| `KrateDemoFixture_AudioThreadTakesNoPresentationLock` | FR-049, FR-054, SC-006 | same | lock-identity seam: 0 audio, ≥1,000 others; 1,000 completed, 0 rejected | Δ | | gate |
| `KrateDemoFixture_LockSeamDetectsAudioThreadAcquisition` | FR-054, SC-006 | same | ≥1 audio acquisition per lock | 0 | | gate |
| `KrateDemoFixture_AutomationDuringPresentation` | FR-090 | same | while the FR-054 issuer runs the FR-090 operations: gain sent through the processor's input parameter changes and through `setParamNormalized` on the UI thread; after every processor-path change, once `FixtureTestAccess::processCalls` has advanced past the call that carried it, `REQUIRE(FixtureTestAccess::appliedGain == the plain gain sent)` (tolerance below one gain step); slider value = normalized gain whenever the controls page is visible and again at the end; the issuer's counts: every operation `completed`, 0 rejected, 0 failed, 0 `too_many_pending_operations`; bypass unchanged except by the test's own sends | Δ | | gate |
| `KrateDemoFixture_PresentationDoesNotChangeParameters` | FR-040 | same | `gain`, `bypass` and `getState` bytes equal before/after a sweep of every advertised action | Δ | | gate |
| `KrateDemoFixture_SinkReentryRejected` | FR-089 | `fixture_transport_test.cpp` | inside `onPresentationEventDocument` the receiver calls `perform_presentation_action` → `reentrant_call` doc; it also calls `get_presentation_state` and `get_operation_status` (for the operation whose event is being delivered) and each must return a normal, schema-shaped response document (never `reentrant_call`) answered from the snapshot (FR-089: "Queries from inside the sink answer normally"); all three calls inside the same 10 s hang guard (no deadlock); state equal | Δ | S | gate |
| `KrateDemoFixture_EndToEndThroughTransport` | FR-056 | same | host adapter, requests on a non-UI thread, the 8 steps | Δ | S | gate |
| `KrateDemoFixture_EditorUnavailable` `[lifecycle]` | FR-042, FR-043 | `fixture_lifecycle_test.cpp` | 5 fail `editor_unavailable`, 6 answer; all 11 after open | Δ | S | gate, ASan |
| `KrateDemoFixture_EditorDestructionCancels` `[lifecycle]` | FR-045 | same | pending → `cancelled`/`editor_closed`, no event, records kept; new editor default; ids continue | Δ | S | gate, ASan |
| `KrateDemoFixture_OperationIdsAcrossEditors` `[lifecycle]` | v0 FR-032 | same | ids strictly increase across editors | Δ | S | gate, ASan |
| `KrateDemoFixture_ShutdownResolves` `[lifecycle]` | FR-046 | same | terminate resolves; receiver never called after clear (state compared up to `terminate`) | Δ | S | gate, ASan |
| `KrateDemoFixture_StateRestorationRoundTrip` `[lifecycle]` | FR-047 | same | capture `selected`, destroy, recreate, restore | Δ | S | gate, ASan |
| `KrateDemoFixture_DestroyDuringRequests` `[lifecycle]` | FR-044, FR-057, SC-007, FR-019 | same | 200 rounds; after the rounds and after `terminate`, `REQUIRE` each `FixtureLiveObjects` kind (`Provider`, `Dispatcher`, `OverlayPopup`, `HighlightOverlay`, `TooltipView`, `Transport`, `EventBridge`, 3.3) back to its pre-round baseline, one `REQUIRE` per kind; controller and sink refcounts equal (a `P3-13` row); state compared after each round's reopen | Δ | S | gate, ASan |
| `KrateDemoFixture_TimerDrivenCompletionWin32` | FR-058, SC-009 | `fixture_timer_test.cpp` | no drain seam; pump `PeekMessage`/`DispatchMessage` with 10 s deadline; `completed`, drain thread = UI; S after the timer-driven completion. Timeout row (FR-041, "and by the editor's timer"): an operation with `timeoutMs` = 50 under an apply delay longer than 50 ms; the injected clock is advanced past `timeoutMs`; nothing but the message pump runs (no explicit drain, no further request), and the case requires the record to end `failed` with `operation_timeout` and its terminal event on the UI thread within the 10 s deadline; S after it | Δ | S | gate, CI |
| `KrateDemoFixture_PopupRealisations` | FR-061 | `fixture_popup_test.cpp` | positive evidence at run time: open/close of `controls.mode_popup` from a non-UI request, counted by `FixtureOverlayPopup`'s open/close counter (1 open, 1 close). The negative half ("never reaches `COptionMenu::popup`") is static, because a runtime counter in the fixture's overlay cannot see a `COptionMenu` built elsewhere and `COptionMenu::popup` on an empty menu returns before the platform-frame dereference (`coptionmenu.cpp:536-540`), so not even a crash would show it: `fixture-isolation.test.mjs` fails on any `COptionMenu` token in fixture `src/` outside `fixture_probe_popups.{h,cpp}` (7.3), and this row's compliance cites both | Δ | S | gate |
| `KrateDemoFixture_PresentationDoesNotDelayProcess` `[performance]` | FR-055, SC-008 | `fixture_timing_test.cpp` | DS9 exactly; prints `P3-06-RESULT {json}` | Δ | | lane T only |

Record lines (3.12): besides the `P3-01-ROW`, `P3-02-RESULT`, `P3-06-RESULT`, `P3-14-ROW` and `P3-15-ROW` lines named
in the rows, every case with a Δ or 0 column prints `P3-04-RESULT` (from `FixtureDs7DeltaGuard::requireClean()`, so no
case can forget it); `CompletedAfterApplied`, `FailurePaths`, `TimeoutPath`
and `CancelPath` print `P3-05-RESULT`; `TimerDrivenCompletionWin32` prints `P3-10-RESULT`.

Every editor-opening case holds `ScopedSettingsDirRedirect` and opens the editor with `attached(nullptr,
nativePlatformType())` (`editor_lifecycle_harness.h:87-96`, :102-126), calling `ensureVstguiInitialized()` (:63-77).

### 7.2 `shared_tests` (tags `[presentation][vst3]`), file `plugins/shared/tests/test_presentation_vst3.cpp`

| Case | Spec | Assertion |
|---|---|---|
| `Presentation_CodecRoundTripsValidFixtures` | FR-025, SC-003 | every file in `fixtures/valid/` decodes and re-encodes to an equal `nlohmann::json`; the count equals the directory's file count |
| `Presentation_CodecRejectsInvalidFixtures` | FR-025 | every `fixtures/invalid/index.json` entry → its `codecError`: each request → `invalid_action_arguments`; each `scrollFraction` response (1.5, -0.1, `1e999`) → the response decoder's error |
| `Presentation_CodecRejectsOtherMajor` | Contracts | a response with `major` 0 or 2 → decode error |
| `Presentation_TransportIidMatchesUuid` | FR-073, FR-019 | `iid.getLong1..4()` equal `presentationIidLongs()`; prints `P3-14-ROW {json}` with the 16 bytes of `iid.toTUID()` |
| `Presentation_EventReceiverIidMatchesUuid` | Contracts (event path), FR-019 | `IPresentationEventReceiver::iid.getLong1..4()` equal `presentationReceiverIidLongs()`, derived from `kPresentationEventReceiverUuid`; the two UUIDs differ; prints `P3-14-ROW {json}` |
| `Presentation_TransportOperationNames` | FR-104, SC-021 | the 11 names reach a counting test provider once each; unknown, empty, null, `Negotiate_presentation_version`, `"cancel_operation "` → not `kResultOk`, 0 calls, stream size 0 |
| `Presentation_TransportArgumentFailures` | FR-021, FR-020, 3.7 | through the plugin-side adapter with a counting test provider: a null response stream → `kInvalidArgument`, 0 provider calls; a negative `requestBytes` → `kInvalidArgument`, 0 calls, stream size 0; a null request with `requestBytes > 0` → `kInvalidArgument`, 0 calls, stream size 0; a test stream that implements both `IBStream` and `ISizeableStream` (so the adapter passes the `ISizeableStream` query and reaches the write) whose `write` returns `kResultFalse` → `kInternalError`; `setPresentationEventReceiver` from a non-UI thread → `kResultFalse` and the earlier receiver still receives the next event; `setPresentationEventReceiver` with an `FUnknown` that lacks the receiver IID → `kNoInterface`, receiver unchanged |
| `Presentation_ResponseStreamPreSized` | FR-085, FR-021, 3.7 | through the plugin-side adapter with a counting test provider: (a) a counting test stream that implements `IBStream` only (its `queryInterface` answers `kNoInterface` for `ISizeableStream::iid`) → `kInvalidArgument`, 0 provider calls, 0 `write` calls; (b) `PresentationResponseStream` after `setStreamSize(n)`: a `write` that would pass byte `n` returns `kResultFalse`, writes nothing, and `getStreamSize` still reports `n` (no growth); (c) a counting test stream that implements both interfaces records its calls in order: exactly one `setStreamSize`, with the document's length, before the first `write`, and the document arrives whole; (d) the same stream with `setStreamSize` answering `kOutOfMemory` → `kInternalError`, 0 `write` calls |
| `Presentation_TransportRejectsOversize` | FR-021 | a request of `PresentationLimits::kMaxRequestBytes + 1` bytes → `kResultOk` + `invalid_action_arguments` document, no provider call |
| `Presentation_TransportAnswersMaximalRequest` | FR-021, 3.2 size bound | a compact `get_presentation_state` request with 4096 distinct ids of 128 characters each (about 537 KB, under the bound) decodes, reaches the test provider once, and is answered with `kResultOk` and a response document; the request size is asserted to be ≤ `kMaxRequestBytes` and ≥ 500,000 bytes, so the case really is at the field bounds |
| `Presentation_TransportMalformedRequestIsDocument` | FR-021 | malformed JSON → `kResultOk` + `invalid_action_arguments` |
| `Presentation_HostAdapterNotSupported` | FR-026 | a controller without the interface → `supported()==false`, every call `NotSupported` |
| `Presentation_EventReceiverClearedNeverCalled` | FR-023 | after clear, a later event reaches no receiver |
| Phase 2 `Presentation_*` cases on v1, `Presentation_VersionNegotiation` with the FR-071 row | FR-071, SC-003 | `test_presentation_contract.cpp` updated |

`plugins/shared/tests/CMakeLists.txt`: the new source, the link to `krate_presentation_vst3`, Phase 2's
`test_presentation_contract.cpp`, `presentation_contract_isolation` and a second OBJECT TU
`presentation_wire_codec_isolation.cpp` (same flags, includes only `presentation_wire_codec.h`, SC-011) all sit in the
`if(KRATE_PRESENTATION_API)` block of 3.16 (FR-111). Every case of this table therefore exists only in an ON tree, and
SC-003's gate runs in `build/krate-demo-probes`.

### 7.3 Node tests

| File | Spec | Run |
|---|---|---|
| `apps/krate-demo/contracts/presentation/presentation-wire.test.mjs` (v1, invalid fixtures, doc sections with the four appended `DOC_SECTIONS` entries of 3.10, the unscoped-dispatch sentence 0 times and the scoped one once) | FR-070, FR-068, FR-101, FR-104, SC-004, SC-021, SC-024 | `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` |
| `.../lock.test.mjs` (written in 9b) | FR-072, DS11; FR-102 / SC-024 (no `<!-- pending: lane` marker left in `presentation-api.md`, 3.10) | same |
| `.../v0-remnants.test.mjs` | FR-074 | same |
| `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` | FR-002, FR-003, FR-054, FR-061, FR-106, SC-020 (CMake grep), SC-022 | `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs` |
| `specs/krate-demo-phase3/evidence/check-case-list-and-hashes.mjs` + `--self-test` (7.4) | SC-002 (every FR-053 case listed), SC-022 (hashes equal the files) | 7.4, agent-run |
| `apps/krate-demo/probes/checks/check-records.test.mjs` + `--self-test` | FR-078, SC-012 | tooling lane |
| `apps/krate-demo/probes/driver/probe-driver.test.mjs` | KNOWN_METHODS | tooling lane |
| `tools/*.js --self-test` (affected-tests, tidy-changed-files, header-consumers (new), lint-option-menu-popup, lint-audio-thread-allocations) | FR-079 to FR-085, SC-010 | tooling lane |
| `node tools/lint-presentation-api-guard.js --self-test` and the plain run (3.14) | FR-113, FR-114, SC-027 | tooling lane; commit gate; CI `build-windows` |
| `node tools/check-presentation-absent.js --self-test` (3.15) | FR-115, SC-028 | tooling lane; commit gate; CI `build-windows` |
| `node tools/lint-gate-mirrors-ci.js` (stays green with the two new `ci.yml` runs mirrored), `node tools/pre-pr-check.js --self-test` (its `readCi` sees nothing new, 3.17), `node tools/lint-actions-cache-budget.js`, `node tools/lint-ci-runner-pins.js`, `node tools/lint-workflow-triggers.js` | FR-114, FR-116, SC-029 | tooling lane |
| `apps/krate-demo/fixture-plugin/tests/presentation-option.test.mjs` (new): runs `"C:/Program Files/CMake/bin/cmake.exe" -DKRATE_PRESENTATION_API=ON -DWIN32=OFF -DCMAKE_SYSTEM_NAME=Linux -P cmake/KratePresentationApi.cmake` (non-zero exit, stderr names "Windows-only"), the same with `-DWIN32=ON` (exit 0) and with `-DKRATE_PRESENTATION_API=OFF -DWIN32=OFF` (exit 0); greps `CMakeLists.txt` for `option(KRATE_PRESENTATION_API` with `OFF`, the module for `FATAL_ERROR`, and the repo's CMake files for `VSTWORK_BUILD_KRATE_DEMO` not followed by `_PROBES` (0 hits); and checks that `apps/krate-demo/fixture-plugin/CMakeLists.txt`'s `add_subdirectory(tests)` sits inside `if(VSTWORK_BUILD_TESTS)` (3.3) | FR-110, SC-025 | `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs` (SC-004) |
| `apps/krate-demo/probes/checks/spike-isolation.test.mjs` + `--self-test` (four new cases, 3.6) | Phase 1 SC-007 kept | tooling lane |
| `apps/krate-demo/probes/checks/no-input-injection.test.mjs`, `no-ai-no-network.test.mjs` + `--self-test` (three new roots, section 6) | Safety (spec.md:1075-1078) | tooling lane |

`fixture-isolation.test.mjs` resolves the processor's includes transitively through `src/` and fails on any
`presentation/` path, `krate_presentation_vst3`, `<mutex>` or `<shared_mutex>`; fails on `IMessage` or
`IConnectionPoint` in `src/`; fails on `krate_plugin_install_`, `install(`, `POST_BUILD`, `add_custom_command` in the
fixture's CMake files. For FR-106's "custom interface on the plug view" it targets candidate (c) as it would be
written: `FixtureEditor` derives from `KrateVST3Editor` and never names `IPlugView` in its source, so a textual
`IPlugView` base rule could never fire, and a transitive one would fire on every editor. The rules instead (comments
stripped):
- a class or struct in fixture `src/` other than `FixtureController` that lists `IPresentationTransport`, or any base
  matching `\bI\w*Transport\b`, in its base clause;
- `DEF_INTERFACE(IPresentationTransport)` or `DEF_INTERFACE(I\w*Transport)` in any fixture source other than
  `fixture_controller.{h,cpp}`;
- `IPresentationTransport::iid` (or `I\w*Transport::iid`) in fixture `src/` outside `fixture_controller.{h,cpp}`, and,
  in fixture `src/` or `tests/`, a `queryInterface` call with a transport IID whose receiver expression names a view
  (`/\b\w*(?:[Vv]iew|[Ee]ditor)\w*\s*(?:->|\.)\s*queryInterface\s*\([^)]*Transport::iid/`).
Its self-check seeds each pattern once (a `class FixtureEditor : public Krate::Plugins::KrateVST3Editor, public
IPresentationTransport` in `fixture_editor.h`, a `DEF_INTERFACE(IPresentationTransport)` in `fixture_editor.cpp`, a
`plugView->queryInterface(IPresentationTransport::iid, &p)` in a test file) and requires each to fail, and requires
the real `FixtureController` declaration to pass.

Two more rules, each with a seeded self-check:
- **No `COptionMenu` outside the probe popups (FR-061).** The token `\bCOptionMenu\b` (comments stripped) in any file
  of fixture `src/` other than `fixture_probe_popups.{h,cpp}` fails. This is the negative half of
  `KrateDemoFixture_PopupRealisations`: no runtime counter can see a `COptionMenu` built outside the fixture's
  overlay. Self-check: `auto* m = new VSTGUI::COptionMenu (r, nullptr, -1);` seeded into a temp copy's
  `fixture_overlays.cpp` fails; the same line in `fixture_probe_popups.cpp` passes; the token inside a `//` comment in
  `fixture_overlays.cpp` passes.
- **The probe define only on the probe core (SC-020).** Every occurrence of `KRATE_DEMO_FIXTURE_PROBE_POPUPS` in the
  fixture's CMake files (`CMakeLists.txt`, `tests/CMakeLists.txt`) must sit in a `target_compile_definitions(` call
  whose first argument is `krate_demo_fixture_probe_core` (the bundle `KrateDemoFixtureProbe` receives it through the
  `PUBLIC` link, 3.3); any other occurrence fails. Self-check: the define added to
  `target_compile_definitions(krate_demo_fixture_core ...)` in a temp copy fails, and to
  `target_compile_definitions(KrateDemoFixture ...)` fails; the real file passes.

### 7.4 Agent-run runs (build stage, each alone)

- **SC-025, SC-026 (stage 1, PD13, PD16):** configure `build/krate-demo-probes` (PD1) and record the
  `KRATE_PRESENTATION_API:BOOL=ON` line of its `CMakeCache.txt`; read `build/windows-x64-release/CMakeCache.txt`
  (no entry, or OFF; read only, never configured ON); run `presentation-option.test.mjs` (7.3). Then, alone: configure
  `build/krate-demo-off` (PD16), build `shared_tests` there (`-m:2 /nr:false`), run `shared_tests.exe --list-tests
  "[presentation]"` (0 cases; a single listing, no test runs), list the missing presentation project files and grep
  every `*.vcxproj` for `KRATE_PRESENTATION_API` (0 lines); the same listing in `build/krate-demo-probes` after its
  first `shared_tests` build shows the Phase 2 cases (and, from stage 3, the Phase 3 ones). Record
  `specs/krate-demo-phase3/evidence/sc-026-off-tree.txt`; delete `build/krate-demo-off` afterwards.
- **SC-002 case list and SC-022 hashes:** `specs/krate-demo-phase3/evidence/check-case-list-and-hashes.mjs`
  (Node, `node:` modules only, no stdin; `--self-test` runs both checks on seeded temp inputs and requires a missing
  case name and a changed candidate byte each to fail):
  (a) runs `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe --list-tests` and again with the spec
  `"[.]"` (listings only, no case runs; the second listing covers the hidden lane cases whatever the default spec
  includes), takes the union, and requires every FR-053 case name to appear, against a list held in the script that
  is the 7.1 table's case names (without the stage-2-only `_B` / `_C`), `KrateDemoFixture_AutomationDuringPresentation` and `KrateDemoFixture_SinkReentryRejected` named explicitly; run at
  every gate from stage 4 on, and in the closing gate;
  (b) reads `P3-01`'s file list from `specs/krate-demo/probes/results.md`, recomputes the SHA-256 of each file under
  `specs/krate-demo/probes/records/P3-01/candidates/` (CRLF kept as is, the hash of the bytes on disk), and requires
  equality for every listed file and no unlisted file in the directory; run once after stage 2 and in the closing
  gate. Output appended to `specs/krate-demo-phase3/evidence/sc-002-022-checks.txt`.
- **SC-027, SC-028 (stage 1 and after stage 4):** `node tools/lint-presentation-api-guard.js --self-test` and the plain
  run; `node tools/check-presentation-absent.js --self-test`; `node tools/check-presentation-absent.js
  build/windows-x64-release/VST3/Release/*.vst3` (exit 0; read only) and, once the fixture bundle exists,
  `node tools/check-presentation-absent.js build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3` (exit 1, the
  positive control). If the positive control exits 0, PD18's search does not see MSVC's emission and the build stage
  stops and surfaces (risk R15). Record `specs/krate-demo-phase3/evidence/sc-027-028-guards.txt`.
- **SC-010 tidy precondition (PD15):** before the first tidy of the phase, reconfigure `build/windows-ninja` ON with
  installs OFF (configure only), then the vacuity guard of PD15 on its `compile_commands.json` and on each tidy run's
  output.
- **SC-007:** configure `build-asan` (`cmake -S . -B build-asan -G "Visual Studio 17 2022" -A x64 -DENABLE_ASAN=ON
  -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DVSTWORK_BUILD_TESTS=ON`),
  build `--config RelWithDebInfo --target krate_demo_fixture_tests -- -m:2 /nr:false`, run the spec's command, grep
  shard logs under `f:/tmp/gate/` for `ERROR: AddressSanitizer` (0 lines) and for `FIXTURE-BUNDLE` (every line names
  a path containing `\VST3\RelWithDebInfo\`, PD7). Record `P3-03`, with the resolved bundle path.
- **SC-019:** `specs/krate-demo-phase3/evidence/spike-headless.mjs`, `launchSpike({mode:'headless',
  transport:'stdio'})` on the build-tree fixture. The script is version-neutral: it reads the expected version from
  `kApiVersion` in `plugins/shared/src/presentation/presentation_contract.h` at run time (parsed like PD18's UUID) and
  validates against the schema set in the tree (`apps/krate-demo/contracts/presentation/*.schema.json`), and prints
  the version and the schema `$id` prefix it used. It runs twice (section 1): in stage 5, as the early DS12 check, its
  output going to `records/P3-11/headless-stage5.json` only (v0 0.1, v0 schemas; never SC-019's evidence); and **as
  SC-019's run of record at the end of 9a's group** (re-run in 9b only if 9b changes the header, transport, codec or a
  schema), where the script also fails unless it read `{1,0}` and `urn:krate-demo:presentation:v1:`. The headless
  half of `P3-11` is written from the run of record. Checks, in order:
  1. `load`, then `presentation_supported` answers `true` (before the UI thread is held: it is `On::Ui`).
  2. **The DS12 discriminator.** Send `hold_ui {ms: 3000}`, then, without waiting for its answer, the six
     editor-independent `presentation_call` requests (`negotiate_presentation_version`,
     `get_presentation_capabilities`, `get_lifecycle_status`, `get_presentation_schema`, `get_operation_status`,
     `cancel_operation`). Require each of the six answers to arrive **before** `hold_ui`'s answer, read from the
     order of the replies on stdout and from the client's receive timestamps; a 10 s hang guard per call fails the run.
     A call that waited for the UI thread (the DS12 fallback, or a plugin side that blocks on the UI drain) could only
     answer after `hold_ui` returned, so this check can fail, unlike the entry-thread log, which reads the RPC thread
     in both cases. Each answer must be a schema-valid response document (Ajv, the schema set in the tree: v1 in the
     run of record), and `negotiate_presentation_version` returns `kApiVersion` as parsed (`{1,0}` in the run of
     record, SC-019). If any answer arrives after `hold_ui`'s, DS12 is refuted:
     FR-066 stops the spec and the run is recorded as such in `P3-11`.
  3. `perform_presentation_action` `select` returns the `editor_unavailable` error document (headless opens no editor,
     `rpc_methods.cpp:380-384`).
  4. The thread log shows every `presentation_call_entered` on the RPC thread, which differs from the UI thread.
  5. The window-free argument rows of the new spike methods: `popup_close_timer` with `afterMs` 0 and with 60001, and
     with `close: "other"`, each answer `kInvalidParams`; a valid `popup_close_timer` answers `kNeedsWindow`;
     `editor_open {topmost: true}` answers `kNeedsWindow` and `editor_open {topmost: "yes"}` answers `kNeedsWindow`
     too (the window check comes first, 3.6); `hold_ui {ms: 0}` answers `kInvalidParams`. The window-mode wrong-state
     row (`close_editor` with no editor → `kWrongState`) and the real `EndMenu` / `SetWindowPos` effects are lane W's.
  6. **Stop during calls (3.6 teardown).** Without waiting for answers, the script sends 50 `presentation_call`
     `get_presentation_schema` requests and then `stop`. Pass: the spike exits with code 0 and leaves no crash dump;
     the log holds `presentation_stopped` before the first `stop_step` and no `presentation_stop_timeout`; every one
     of the 50 calls was answered either with a response document or with `kWrongState`, or was unanswered only
     because the stream closed after `stop`'s reply; and no `presentation_call_entered` line follows
     `presentation_stopped` without a `kWrongState` answer.
  7. No crash, and the spike exits cleanly on `stop` (checked by row 6's `stop`).

---

## 8. Build integration

| Item | Change |
|---|---|
| `package.json` | none new: the node tests use `apps/krate-demo/contracts/package.json` (Ajv 8.20.0); `fixture-isolation.test.mjs` uses only `node:` modules |
| CMake option | `KRATE_PRESENTATION_API`, default OFF, declared after `ENABLE_ASAN` (`CMakeLists.txt:141`); guard module `cmake/KratePresentationApi.cmake`; `add_subdirectory(apps/krate-demo/fixture-plugin)` only when ON (3.1, PD13). No `VSTWORK_BUILD_KRATE_DEMO` |
| `plugins/shared/CMakeLists.txt` | `krate_presentation_vst3` inside `if(KRATE_PRESENTATION_API)`, before `add_subdirectory(tests)` (:185-187), PUBLIC `KRATE_PRESENTATION_API=1` (3.2) |
| `plugins/shared/tests/CMakeLists.txt` | Phase 2's TU, the new TU, the link, `KRATE_PRESENTATION_WIRE_DIR` and both isolation TUs in one `if(KRATE_PRESENTATION_API)` block (3.16) |
| `apps/krate-demo/probes/host-spike/CMakeLists.txt` | inside `if(KRATE_PRESENTATION_API)`: link `krate_presentation_vst3`, add `src/presentation_methods.cpp`; `rpc_methods.cpp` registers them under `#if KRATE_PRESENTATION_API` (3.6) |
| Configured trees | `build/krate-demo-probes` ON (PD1); `build/windows-ninja` reconfigured ON, installs OFF (PD15, R-1); `build-asan` ON (7.4); `build/krate-demo-off` OFF, temporary (PD16, R-3); `build/windows-x64-release` never ON (FR-112) |
| `tools/lint-presentation-api-guard.js` (new) | 3.14; `tools/lint-audio-thread-allocations.js` exports `repoFiles`, `NOT_AUDIO_DIR` (:475) |
| `tools/check-presentation-absent.js` (new) | 3.15 |
| `tools/hooks/guard-ci-gates.js` | `LINTS` gains the guard lint (`--self-test` and plain) and the bundle check's `--self-test` (3.14, 3.15) |
| `apps/krate-demo/probes/checks/spike-isolation.mjs` + `.test.mjs` | the named allowance for `plugins/shared/src/presentation/` includes and the single target `krate_presentation_vst3` (3.6); four new `CASES`; "real tree scans clean" unchanged and green |
| `apps/krate-demo/probes/checks/no-input-injection.mjs`, `no-ai-no-network.mjs` + their tests | `ROOTS` gain `apps/krate-demo/fixture-plugin`, `plugins/shared/src/presentation`, `specs/krate-demo-phase3/evidence`; one caught and one clean self-test fixture per new root; `no-input-injection.mjs` `PATTERNS` gains `vstgui-event-dispatch-call` and `vstgui-platform-event-call` (VSTGUI's `Event` API: `dispatchEvent`, `dispatchEventToChildren`, `dispatchEventToSubViews`, `on*Event`, `onMouseEvent`, `platformOnEvent`) with six caught and two clean self-test cases; "real tree scans clean" over all five roots (section 6) |
| `apps/krate-demo/probes/driver/probe-driver.mjs` + test | `KNOWN_METHODS` gains `presentation_supported`, `presentation_call`, `popup_close_timer`, `hold_ui` |
| `tools/lint-audio-thread-allocations.js` | unchanged: the response stream is pre-sized (PD5, ruling 2026-12-15) |
| `.github/workflows/ci.yml` | 3.17: path filters (:6-14, :17-25) and the `shared` filter (:100-102) gain `apps/krate-demo/fixture-plugin/**`; `build-windows` stays OFF and gains the guard lint step and the bundle check in its bundle-validation step; new job `presentation-windows` (ON, build, warnings, positive bundle control, tests in place); no fixture target in `build-windows` `TARGETS`, no fixture upload (R-2) |
| `tools/ci-test-shard.js` | no change (unknown suites default to 60 s); a timing entry is added only if CI shows the suite is long |
| `tools/pre-pr-check.js` | no change (R-4): its `readCi` (:67-99) reads only `TARGETS="$TARGETS ..."` and quoted `key:Target:extras` lines, which the new job does not use, and the fixture joins the existing `shared` filter area, so its self-test's area list (:230-231) holds |
| clang-tidy | `tools/run-clang-tidy.ps1` `ValidateSet` (~:84) gains `krate-demo` (fixture `src` and `tests`), `all` includes it; `shared` already covers `plugins/shared/src/presentation/vst3`; the compile database is `build/windows-ninja` reconfigured ON with installs OFF, with PD15's vacuity guard (R-1); `tools/tidy-changed-files.js` `SCAN_ROOTS` (:38) and `includeCandidates` (:54-61, the `pm` regex) gain the fixture, and its `--self-test` (`selfTest`, :162-191) gains two cases (FR-080): a changed `apps/krate-demo/fixture-plugin/src/fixture_provider.cpp` is listed, and a changed fixture header `apps/krate-demo/fixture-plugin/src/fixture_snapshot.h` yields exactly one fixture includer (a fixture `.cpp`, not a `plugins/` TU with the same include tail); `.sh` unchanged (FR-082, SC-023). The fixture and the presentation TUs need entries in `build/windows-ninja`'s compile database: the build stage reconfigures that tree once, ON with installs OFF (PD15, `clang-tidy-setup` skill), before the first tidy |
| `tools/affected-tests.js` | `SCAN_ROOTS` (:46) + fixture; `area()` (PD6); `--self-test` case (FR-079) |
| `tools/header-consumers.js` | roots (:30), filter (:45), `area()` (:50), `exeOf` (:75-82) maps `apps/krate-demo/fixture-plugin/tests/` → `krate_demo_fixture_tests`; new `--self-test` with FR-081's three cases on a temp tree |
| `tools/run-cpu-tests.js` | PD14: new option `--bin <dir>` replacing `BIN` (:64) for one run (default unchanged), documented in the header's Usage lines (:37-40); `SUITE_DIRS` (:106-111) + `krate_demo_fixture_tests: ['apps/krate-demo/fixture-plugin/tests/']` (without it the default maps to `plugins/krate_demo_fixture/tests/` and the stale check never sees the case); `DEFAULT_TARGETS` (:65-70) unchanged, so a default run never looks for the fixture (FR-083); the "Build them in this tree" message (:222) prints the `--bin` tree. No self-test exists; the agent may run `--check` (FR-083) |
| `tools/lint-option-menu-popup.js` | `main` (:92-112) also scans `apps/krate-demo/fixture-plugin/src`; a self-test case for that root (FR-084) |
| Gate lanes | workflow `args.build_tree` = PD1 (with `-DKRATE_PRESENTATION_API=ON`); native lane runs `header-consumers --tag '[krate-demo-gate]'`, build, `check-build-warnings`, gate `--share 4 --bin build/krate-demo-probes/bin/Release`, `lint-odr`, clang-tidy `-Target krate-demo` and `-Target shared` with `-BuildDir build/windows-ninja -Jobs 4` (`krate-demo-phase.js:650-690`) |
| SCAN_ROOTS | affected-tests and tidy-changed-files: `apps/krate-demo/fixture-plugin`; `apps/krate-demo/probes` stays out (Phase 1 DS3) |

---

## 9. Plugin-side changes

- **No product plugin changes.** No file under `plugins/{iterum,disrumpo,ruinae,innexus,gradus,membrum,seraphis,vorago,profundum}/`
  changes. No product links `krate_presentation_vst3` or names `KRATE_PRESENTATION_API`. No uidesc of a product
  changes, so no XSLT. The rule for Phase 11 (presentation code only in controller or editor code inside
  `#if KRATE_PRESENTATION_API`, FR-113) is written into `presentation-api.md` "Packaging" (3.10) and enforced from now
  on by the guard lint (3.14).
- `plugins/shared` gains `src/presentation/presentation_wire_codec.*`, `src/presentation/vst3/*`, the header freeze,
  and tests, all compiled only with the option ON (FR-111). This code is Windows-only and has no portability
  requirement (FR-117). The library touches no UI (SDK `pluginterfaces` and std only); the fixture's UI code uses
  VSTGUI abstractions only.
- `lint-plugin-roster.js` and the other `plugins/` walkers need no entry for the fixture: it lives under `apps/`.
- The fixture's `resources/editor.uidesc` is a new file (no XSLT needed).
- Lints that must stay green: `lint-audio-thread-allocations.js` (unchanged: no directory change and no
  baseline entry, PD5), `lint-odr.js`,
  `lint-option-menu-popup.js`, `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`,
  `check-build-warnings.js`, `lint-finite-bitmask.js` / `lint-nonfinite-symbols.js` (the codec classifies nothing as
  non-finite: its only doubles, the two `scrollFraction` fields, are range-checked by comparison, 3.2; every other
  number is an integer), `lint-unordered-serialization.js` (the codec writes JSON objects with `nlohmann::json`
  keyed in schema order; the fixture writes component state as two values, no map). The `plugins/` walkers
  (`lint-plugin-editor-baseline`, `lint-plugin-state-paths`, `lint-block-rate-probe`, `lint-process-allocation-probe`,
  `lint-plugin-roster`) never see `apps/` (FR-010).

---

## 10. Lanes

None of the lanes below is run by a build-stage agent. Lanes T, P and W are run by the main loop, unattended, one at a
time and alone (FR-107), **between stages 9a and 9b** (section 1), in the order W, T, P: W first, because its
refutation stops the run before the freeze (FR-066). Only the CI trigger needs the user.

| Lane | Script | Record | Who |
|---|---|---|---|
| W, window, popups, capture (SC-015) | `specs/krate-demo-phase3/evidence/lane-w-window.mjs` | `P3-08`, `P3-09`, `P3-11` (window half) | main loop, alone, interactive desktop; first |
| T, timing (SC-008) | `specs/krate-demo-phase3/evidence/lane-t-timing.mjs`: `run-cpu-tests.js --bin build/krate-demo-probes/bin/Release ... krate_demo_fixture_tests`, the ruled by-name fallback through `pin-perf-cores.ps1` (PD14, 3.13); never `build/windows-x64-release` | `P3-06`, `specs/krate-demo/probes/records/P3-06/` | main loop, alone, idle machine |
| P, Profundum not supported (SC-014, FR-017) | `specs/krate-demo-phase3/evidence/lane-p-profundum.mjs` | `P3-07`, `P3-15`, `records/P3-01/profundum-row.json` | main loop, alone |
| CI (SC-018, CI halves of SC-027 / SC-028) | none: the user opens the roadmap-wide PR into main | `P3-12` `Records` (`pending: CI presentation-windows`) and `Result` (`pending: CI build-windows`) | the user |

**PENDING-CI** (each closes only on the user's CI run of the roadmap pull request; nothing triggers CI from this
phase):

| SC | Job | What it proves |
|---|---|---|
| SC-018 | `presentation-windows` | the ON configuration builds `krate_presentation_vst3`, `KrateDemoFixture`, `krate_demo_fixture_tests`, `shared_tests` with zero warnings on the CI runner, and every non-hidden fixture and `[presentation]` case passes there, with the bundle in the CI layout PD7 walks. Pending R-2: SC-018's upload and shard-job text matches this job only after R-2 is ruled and encoded in the spec row (13) |
| SC-027 (CI half) | `build-windows` | the guard lint and its self-test run on every push and pull request |
| SC-028 (CI half) | `build-windows`, `presentation-windows` | no product bundle built OFF carries the interface IID; the ON fixture bundle does (positive control) |
| SC-029 (CI half) | `build-windows`, `build-macos`, `build-linux`, `presentation-windows` | only `presentation-windows` configures ON; the product legs and the macOS and Linux legs keep it OFF (the diff check of SC-029 is agent-run; the run shows it holds) |

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | Off-thread transport call refuted (crash, deadlock, DS7 violation, or an answer that waits for the UI thread: SC-019's `hold_ui` check) | DS12 fallback: the host adapter marshals onto the host UI thread; plugin side unchanged; FR-066 stops the spec before 9b |
| R2 | Generic menu (b) blocks or is not captured in lane W | FR-102 gate: lane W runs between 9a and 9b, so the freeze has not happened; FR-066 stops for the user's ruling before 9b |
| R3 | `run-cpu-tests.js`'s timing reach (state / controller / editor work never seeds it) skips the fixture's timing case | the ruled fallback (2026-12-15): lane T runs the one case by name through `pin-perf-cores.ps1` on the ON tree (PD14); a case that ran in neither route is a fail, never a pass |
| R4 | The fixture is absent from `build/windows-x64-release` (it is never ON, FR-112), and a default `run-cpu-tests.js` run would report it "NOT BUILT" | the fixture is not in `DEFAULT_TARGETS`; lane T names it and passes `--bin build/krate-demo-probes/bin/Release` (PD14), rebuilding there if stale |
| R5 | The CI bundle layout differs from the local one | PD7 walks 1 to 3 levels; `presentation-windows` runs the cases in its own `build/` (bin in `build/bin`, bundles in `build/VST3/Release`); SC-018 proves it in CI |
| R6 | Basename collision makes the reach tools over-reach | PD6 area rule plus `fixture_` file prefix |
| R7 | A presentation name lands on the audio path through an unresolved call | PD5 (ruling 2026-12-15): the response stream is pre-sized through `ISizeableStream`, so the `IBStream::write` override, whose name cannot change, allocates nothing; distinctive names for everything else; no exclusion, no baseline entry, never `rt-alloc-ok` (FR-085) |
| R14 | clang-tidy reads an OFF compile database and silently skips every presentation and fixture TU (`run-clang-tidy.ps1:351-368`), reporting a vacuous 0 | PD15: `build/windows-ninja` reconfigured ON; the vacuity guard requires the define and the transport TU in the database and fails on a skipped presentation or fixture TU other than `fixture_probe_popups.cpp` |
| R15 | The bundle check misses the IID as MSVC emits it (split immediates, another layout), so an OFF pass proves nothing | PD18 searches both byte orders, whole and in 8-byte halves; the positive control on the ON `KrateDemoFixture.vst3` must fail the check locally (7.4) and in CI (3.17); if it passes, the build stage stops and surfaces |
| R16 | A fixture-only change sets the `shared` change area (FR-086), so every product plugin rebuilds on Windows, macOS and Linux CI | accepted as interim cost: the fixture's legs leave `ci.yml` for `demo-ci.yml` in Phase 5 (FR-086); a separate change area would also change `pre-pr-check.js`'s self-test (:230-231) |
| R17 | Phase 2's covering command for a schema change (`presentation-api.md:731`) runs against the OFF main tree and prints a vacuous result | the v1 text, `FR066_COMMAND_TEXT` and `wire-checks.mjs:31` gain `--bin build/krate-demo-probes/bin/Release` (3.10) |
| R18 | Warnings in ON-only code are first seen by CI, because `pre-pr-check.js` builds only the OFF main tree (R-4) | every phase gate builds the ON tree with `check-build-warnings.js` on its log (SC-001); `presentation-windows` checks its own log |
| R12 | A nested timer tick inside the probe variant's `popup()` re-enters the drain | 3.3 "Drain and re-entry": no lock held across an apply, a depth counter, publish from current views; `KrateDemoFixture_NestedDrainDuringApply` |
| R13 | The build stage's resume after the lanes re-runs more than 9b | the resume carries `args.retry_tasks` for 9b only and the group's `args.retry_epochs`; per the workflow header (`krate-demo-phase.js:1-11`) no prompt text changes in between |
| R8 | Headless frame: overlay code calls something that needs a platform frame | the fixture never calls `COptionMenu::popup` or `showTooltip` outside the probe variant; `KrateDemoFixture_PopupRealisations` |
| R9 | `TrackPopupMenu` swallows `WM_TIMER` | P1-18 showed the menu loop runs; if the timer never fires the lane's 60 s fallback kills the spike (P1-22 containment) and records "not closed" |
| R10 | Closing the editor to end (b) also hides whether (b) blocked | the verdict reads `popup()` return and the heartbeat before the timer fires at 5 s; the close only ends the window |
| R11 | `windows-ninja` compile database lacks the fixture | reconfigure that tree ON with installs OFF before the first tidy (PD15, 8) |

---

## 12. ODR record

Search, at HEAD `83e024c3`, `grep -rlw "<Name>" dsp plugins tests tools apps` (and the same through ripgrep with
`build`, `extern`, `node_modules`, `specs` excluded), 0 hits each: `IPresentationTransport`,
`IPresentationEventReceiver`, `PresentationControllerAdapter`, `PresentationHostAdapter`, `PresentationResponseStream`,
`PresentationEventBridge`, `FixtureUiDispatcher`, `FixtureOperationTracker`, `FixturePresentationSnapshot`,
`ScopedExpectedUiThreadViolation`, `FixtureController`, `FixtureProcessor`, `FixtureEditor`, `FixtureProvider`,
`FixtureOverlayPopup`, `FixtureHighlightOverlay`, `FixtureTooltipView`, `FixtureTabPage`, `FixtureTrackedMutex`,
`FixtureLockProbe`, `FixtureLiveObjects`, `FixtureTestSeams`, `FixtureTestAccess`, `FixtureUiThreadCheck`,
`FixtureProbePopups`, `FixtureBundleLocator`; added in the review revision, searched the same way at `83e024c3`
(`grep -rlw`, 0 files each): `FixtureDs7DeltaGuard`, `FixtureAdapterHolder`, `FixtureLiveToken`,
`kPresentationEventReceiverUuid`, `presentationReceiverIidLongs`, `requireStateEqualsViews`. The build stage repeats
the search before creating each class and adds the v1 UUID, the receiver UUID (stage 3) and the two fixture class-ID
sets to this record.

---

## 13. Open questions

All four were ruled on 2026-12-15 (spec FR-108, FR-062, FR-063; roadmap updated): the plan's answer holds for 1 to 3.

1. **FR-108 crop rectangle.** The spec says the spike reports the editor's screen rectangle over its RPC; Phase 1's
   ruling (2026-12-14, `window-rect.mjs:1-5`) keeps every spike RPC free of screen coordinates and measures the window
   by title probe-side. The plan follows the ruling (PD10). Confirm, or rule that the spike gains a coordinate RPC.
2. **Close of the generic menu (b).** VSTGUI has no public, event-free close for `GenericOptionMenu`
   (`removeModalView` is private). The plan closes it by closing the editor (`CFrame::close` ends the modal session,
   PD9). The alternative, dispatching a VSTGUI Escape `KeyboardEvent` to `frame->getModalView()` in-process, is a
   synthesised keyboard event, which FR-062 forbids. Confirm the editor close.
3. **Platform tooltip realisation (FR-063).** The probe variant shows the platform tooltip for
   `controls.gain_control.tooltip` (seven elements kept, SC-020); the in-frame tooltip is captured on the standard
   bundle. Confirm.
4. **Roadmap line 610-615** still lists "clang-tidy on the changed files" and "the CPU lane" among lanes no agent runs,
   while the clarifications made lane T a main-loop lane and clang-tidy runs in the workflow's native lane. A roadmap
   text update is outside this phase; noted for the user.

### Decisions needed (opened by ruling R-OPT, 2026-12-15)

**Ruled 2026-12-16 by the main loop (technical, overnight): R-1 to R-4 take the recommendation as written.** R-2 is
encoded in spec FR-077, FR-086 and SC-018; R-1 in FR-082; R-3 and R-4 need no spec change. T001 may proceed.

The ruling leaves these to the plan or to setup the user owns. The plan is written to each recommendation; a different
answer changes only the sections named.

| # | Decision | Recommendation (the plan as written) | Alternatives | Sections |
|---|---|---|---|---|
| R-1 | Which ON tree supplies clang-tidy's compile database (FR-082, FR-112) | `build/windows-ninja`, reconfigured once with `-DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF` (configure only). `build/krate-demo-probes` cannot: it is a Visual Studio tree, and CMake writes `compile_commands.json` only for Makefile and Ninja generators (CMake 3.31 docs). The workflow's tidy step already uses `build/windows-ninja` (`krate-demo-phase.js:686`). Cost to you: that tree stops copying bundles and presets to the system folders when it is built (its cache has both ON today), and it compiles presentation code in an ON configuration | (a) a new Ninja tree `build/krate-demo-tidy`, ON, installs OFF, configure only: leaves `windows-ninja` untouched, but needs a spec change (FR-082 names only the two trees) and a second `-BuildDir` in the workflow's tidy step; (b) regenerate `build/krate-demo-probes` with Ninja: one tree for everything, but every Phase 1 command (`bin/Release`, `-m:2 /nr:false`) and the spike's tree change | PD15, 7.4, 8, R11, R14 |
| R-2 | The shape of CI's ON configuration (FR-116) | One job, `presentation-windows`, that builds and runs the tests in place (ci-test-shard.js, one shard): no artifact, the bundle sits beside the test executable by construction, `shared_tests` (~80 s) runs whole because the shard runner has no per-suite filter. `P3-12` names `pending: CI presentation-windows`. **Until R-2 is ruled, FR-077, FR-086 bullets 2 to 4 and SC-018 are "pending R-2", not met:** their text describes the alternative. If the recommendation is ruled, the ruling is written into those three spec rows (FR-077's job list gains `presentation-windows`; FR-086's bullets 2 to 4 and SC-018's upload sentence are replaced by the in-place job) **before `tasks.md` is generated**, so every compliance row cites spec text that matches the design; if the alternative is ruled, the plan's PD19, 3.12, 3.17, 7 and 10 change instead | A build job that uploads `build/bin/*_tests.exe` plus `build/VST3/Release/KrateDemoFixture.vst3/` (least common ancestor `build/`) and a separate shard test job that downloads them: the spec's FR-086 / SC-018 text literally, at the cost of a second runner, an artifact and a download per run | PD19, 3.12, 3.17, 7, 10 |
| R-3 | The OFF tree for SC-026's evidence (FR-111) | `build/krate-demo-off`: Visual Studio, OFF, installs OFF; `shared_tests` built once there, capped and alone, then the tree is deleted. Honours "it installs nothing" literally. Cost: one from-scratch build of `shared_tests` with KrateDSP, the shared library, the SDK and VSTGUI | the main tree `build/windows-x64-release` (already OFF, `shared_tests` an incremental build, no new tree); building `shared_tests` installs nothing, but the tree itself is configured with installs ON | PD16, 3.16, 7.4 |
| R-4 | Whether `tools/pre-pr-check.js` (your PR gate) also builds the ON configuration | No change in Phase 3: the phase gates build the ON tree with `check-build-warnings.js` on every log (SC-001) and `presentation-windows` checks its own; `pre-pr-check.js` keeps building CI's OFF target set in the main tree, and the new job is written so its `ci.yml` reader sees nothing new | `pre-pr-check.js` gains a step that builds the ON targets incrementally in `build/krate-demo-probes` and adds that log to its warning ledger: catches an ON-only warning before a push, at the cost of a second build per check and a change to a tool you run | 3.17, 8, R18 |

---

## Review notes

Plan review of 2026-12-15, 27 issues (spec-coverage, contract-safety, dep-reality lenses). All were applied; none was
rejected. Where the plan took a different route than the issue suggested, the reason is here:

- **Stage 9 split (major).** Applied as suggested: 9a, lanes W / T / P, 9b (section 1). The lanes sit inside the build
  stage through the workflow's existing stop-and-resume (`BLOCKED` on the 9b task, then `args.retry_tasks`), because
  `krate-demo-phase.js` has no "build part 2" stage and a fresh build run would re-implement (its header, :26-27).
- **Event path version (minor).** Neither suggested option was taken whole. Adding `apiVersion` to every event changes
  the event wire format for no reader that needs it; deriving the receiver IID from the transport UUID by a fixed
  transform gives a UUID that is not random. Instead the receiver UUID is its own 16-byte constant in the locked
  contract header, tied to major 1 by its comment and DS10, its IID literals tied to it by
  `Presentation_EventReceiverIidMatchesUuid`, and a non-matching receiver refused with `kNoInterface` (3.2, 3.7, 4).
- **`kMaxRequestBytes` (major).** Kept, because FR-021 requires an oversized request to get the error document, but
  moved into `PresentationLimits` (locked) and raised from 64 KiB to 1 MiB, derived from the largest compact
  schema-valid request (about 537 KB). The bound still refuses a request padded with more than about 500 KB of
  whitespace; JSON whitespace is unbounded, so no byte bound can accept every schema-valid text, and the plan states
  the bound and its derivation in "VST3 transport" (3.2).
- **The Profundum row of `P3-01` (major).** A `pending` value in `results.md` is a whole field
  (`check-records.mjs` reads it per field, :170-183), and `P3-01`'s fields are measured in stage 2, so the row became
  its own entry `P3-15` (`pending: lane P`), with `P3-01`'s Result pointing to it and the lane writing
  `records/P3-01/profundum-row.json` (3.5, 3.12).
- **`FixtureDs7DeltaGuard` location (major).** Placed in `apps/krate-demo/fixture-plugin/tests/`, not the repo's
  `tests/test_helpers/`, because SC-023 requires `git diff a7bcea25 --stat` to list no file under `tests/test_helpers/`.
  The destructor uses `CHECK` and an explicit `requireClean()` uses `REQUIRE`, so no assertion throws from a
  destructor during unwinding.
- **Headless `editor_open {topmost}` (minor).** Defined as `kNeedsWindow`, the existing first check of `editor_open`
  (`rpc_methods.cpp:1075`), rather than a headless no-op, so Phase 1's behaviour of that method does not change; the
  new `popup_close_timer` validates its arguments before the window check, so its range rows are testable headless.
- **Nested drain (minor).** The issue left open whether a nested tick drains; the plan rules that it does, because
  lane W's highlight completion inside the modal menu needs it (3.3).

Revision for user ruling R-OPT (2026-12-15), the decisions behind it:

- **Every earlier 2026-12-15 ruling stands.** PD5's pre-sized response stream (3.2 now names `ISizeableStream` on
  `PresentationResponseStream`, and risk R7 no longer claims a lint exclusion, which contradicted the ruling); FR-108's
  topmost window and probe-side crop (PD10, PD11); FR-062's editor close for (b) (PD9); FR-063's platform tooltip on
  the probe variant (3.4); SC-007 agent-run in `build-asan` (now configured ON); SC-008's by-name fallback (PD14).
- **Lane T's route (FR-083): `--bin`, not a bare `pin-perf-cores.ps1` call.** The `--bin` route keeps the stale and
  not-built checks that once caught an 85-minute timing run on old executables (`run-cpu-tests.js:50-57`); the bare
  call is kept only as the ruled fallback.
- **The guard lint reuses the audio lint's file walk** (`repoFiles`, PD17). Its first form also reused
  `NOT_AUDIO_DIR` as the allowed set; the second review (below) narrowed the allowed set to FR-113's controller and
  editor code.
- **The guard lint runs in `build-windows`, not in the lint job**, because SC-023 limits the `ci.yml` hunks; the cost
  is nil, since `build-windows` runs on every push and pull request.
- **The `FATAL_ERROR` sits in an included module** so SC-025's `cmake -P` case can run it; the root keeps the
  `option(...)`.
- **The portability sentence (FR-117)** was removed from this plan (3.2, the non-finite paragraph, section 7's preamble)
  and is scheduled for removal from `presentation-api.md` principle 8 (3.10). `tasks.md:87` still carries the same v0 claim for
  `plugins/shared/**` (DS4); the tasks step regenerates it from this plan.
- **DS13's "an OFF tree for SC-029"** reads as SC-026 (SC-026 is the criterion with an OFF tree; SC-029 is a diff
  and grep check); the plan's OFF tree serves SC-026 (PD16).

Second plan review (2026-12-15), 20 issues (spec-coverage, contract-safety, dep-reality). All were applied; none was
rejected. Where the plan took a different route than the issue suggested, the reason is here:

- **SC-019 against v1 (major).** Both suggestions were taken. The bundle case and the headless script compare with
  `kApiVersion` symbolically and validate against the schema set in the tree. SC-019's run of record moved to the end
  of 9a's group; 9b re-runs it only if 9b touches the header, the transport, the codec or a schema. The stage-5 run
  stays as an early DS12 check, and its output never fills `P3-11` (section 1, 7.4).
- **Encode `bad_alloc` (major, part).** Kept as `kInternalError` rather than recast as a contract error document. The
  ten error codes have no resource-failure code, `action_execution_failed` would misreport a change that may have been
  applied, and writing any document needs the allocation that just failed. It is filed under FR-021's third transport
  failure ("an output stream that cannot be written") and stated in "VST3 transport" (3.7).
- **Pending drafts and the doc test (major, part).** The issue suggested that `presentation-wire.test.mjs` fail while a
  `<!-- pending: lane` marker remains. That would turn 9a's own gate red by design. The check went into
  `lock.test.mjs` instead. That file first exists in 9b, after the drafts are replaced, so the closing gate proves the
  final text and no gate runs an expected-red case (3.10, 3.11).
- **Candidate (a) port (minor).** The eight rows are re-measured at stage 4, not at stage 3 as suggested. Checks 4 and
  7 (the six editor-independent operations, editor destroy and recreate) need `FixtureProvider`, which stage 4 builds.
  Stage 3 already runs the renamed case on the shipped interface behind the minimal responder (3.5).
- **Spike teardown (minor).** The suggested order was applied, with one addition. When `runStopSequence` runs off the
  UI thread (an exit path), the host adapter is leaked on purpose rather than destroyed: its destructor must run on the
  plugin's UI thread, and a leaked receiver can never become a dangling one (3.6).
- **Guard lint scope (major).** The first suggestion was applied: the allowed set is exactly FR-113's controller and
  editor code, so the `preset/` and `update/` trees that processors include now fail. The "sounds identical" claims in
  3.10 and section 6 were also narrowed to what the lint proves, which is placement (PD17, 3.14).
- **FR-029 / SC-015 mutation threads (minor).** No spike-side mutation log was added. The mutation sites live in the
  bundle's own copy of the core, and exposing their counters would take a wire field, which DS6 forbids. The
  substitution is stated in 3.6, in lane W's pass rule and in `P3-11` (inferred evidence; the FR-048 gate cases are the
  proof).
- **R-2 (minor).** The spec rows are not edited here. The plan marks FR-077, FR-086 bullets 2 to 4 and SC-018 as
  "pending R-2" and requires the ruling to be written into those rows before `tasks.md` is generated, as the issue
  suggested. The spec is the record of the user's rulings, and a ruling goes into its FR/SC row first.
