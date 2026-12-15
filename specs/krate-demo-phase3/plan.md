# Implementation Plan: Krate Demo Phase 3, VST3 Integration Proof of Concept and Contract v1 Freeze

**Spec:** `specs/krate-demo-phase3/spec.md` (DS1 to DS13, FR-001 to FR-109, SC-001 to SC-024, Clarifications Q1 to Q8
and LANES).
**Branch:** `feat/krate-demo`. **Base for every diff, scope and timing reach:** `a7bcea25` (the spec's verified commit;
HEAD is `83e024c3`, a docs-only commit on top).
**Status:** plan, not implemented. Windows only (FR-109). Nothing in this plan installs anything, and no agent runs a
lane that needs the user's desktop, hands or account.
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

1. **Tree and option.** Root option `VSTWORK_BUILD_KRATE_DEMO`, fixture skeleton (bundle, core library, test
   executable, editor), the phase tree configured (PD1). Tooling reach (FR-079 to FR-084) lands here, so the gates of
   every later stage see the fixture.
2. **Transport evaluation (FR-013 to FR-019).** Candidates (a), (b) and (c), each minimal, inside the fixture, the eight
   checks per candidate, `P3-01` and the per-constraint entries written. Then FR-106: the (b) and (c) sources are copied
   to `specs/krate-demo/probes/records/P3-01/candidates/` with SHA-256, and deleted from the fixture.
3. **Codec and transport library** `krate_presentation_vst3` (FR-020 to FR-026, FR-089, FR-091, FR-104), with its
   `shared_tests` cases; `PresentationLimits::kMaxRequestBytes` and `kPresentationEventReceiverUuid` are added to
   `presentation_contract.h` here (3.2); the response stream is pre-sized through `ISizeableStream` (PD5), so the audio lint
   stays unchanged.
4. **Fixture provider** (FR-030 to FR-041, FR-090) and the proof cases (FR-042 to FR-058, FR-053's table).
5. **Spike** (FR-027 to FR-029, FR-060, FR-062 helpers, FR-108 topmost, the probe-only `hold_ui`), the
   `spike-isolation.mjs` allowance (3.6), the SC-019 headless run, the probe variant (FR-103).
6. **Records checker** (FR-076 to FR-078), the lane register plus lane scripts (FR-107), and the three new roots of
   `no-input-injection.mjs` and `no-ai-no-network.mjs` (section 6), which must then scan the lane scripts clean.
7. **CI wiring** (FR-086). Edited only; the user triggers CI.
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
     **No `v1.lock.json` is written in 9a**, and `lock.mjs` / `lock.test.mjs` do not exist yet.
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
  (`specs/krate-demo-phase1/plan.md:260-266`) plus the new option, and passed to the workflow as `args.build_tree`
  (`krate-demo-phase.js:594-599`):
  ```
  "C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DVSTWORK_BUILD_KRATE_DEMO=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
  ```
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
  Security, `[18]` Profundum R11). The three new sections, "Changes from v0", "VST3 transport" and "Popups, tooltips
  and highlights", are appended after "Proved by", so the existing indexes do not move.

---

## 3. Module-by-module design

### 3.1 Root CMake

`CMakeLists.txt`, next to the probes block (:1243-1253):

```cmake
if(WIN32)
    option(VSTWORK_BUILD_KRATE_DEMO "Build Krate Demo native parts (fixture plugin; Phase 5: host)" ON)
    if(VSTWORK_BUILD_KRATE_DEMO)
        add_subdirectory(apps/krate-demo/fixture-plugin)
    endif()
endif()
```

It goes after `include(KratePlugin)` (:649) and the plugin subdirectories (:651-659), so `krate_plugin_set_warnings` and
`KratePluginsShared` exist. Default ON means `build/windows-x64-release` gains the fixture on its next configure, which
lane T needs (DS13). The probe variant is added inside the fixture's CMake when `VSTWORK_BUILD_KRATE_DEMO_PROBES` is ON.

### 3.2 `krate_presentation_vst3` (DS4)

Defined in `plugins/shared/CMakeLists.txt` after `KratePluginsShared` (:26), as its own STATIC target. It is portable
C++ (product plugins will link it from Phase 11), compiled on every OS where `shared_tests` builds, and linked by no
product plugin in this phase.

```cmake
add_library(krate_presentation_vst3 STATIC
    src/presentation/presentation_wire_codec.cpp
    src/presentation/vst3/presentation_transport.cpp
    src/presentation/vst3/presentation_controller_adapter.cpp
    src/presentation/vst3/presentation_host_adapter.cpp
    src/presentation/vst3/presentation_response_stream.cpp)
target_include_directories(krate_presentation_vst3 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(krate_presentation_vst3 PUBLIC sdk PRIVATE nlohmann_json::nlohmann_json)
target_compile_features(krate_presentation_vst3 PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(krate_presentation_vst3 PRIVATE /W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458)
else()
    target_compile_options(krate_presentation_vst3 PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-parameter)
endif()
```

The flags are written inline because `krate_plugin_set_warnings` (`cmake/KratePlugin.cmake:440-462`) does not exist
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
:87-94); every other numeric field is an integer. `krate_presentation_vst3` is portable plugin-side code compiled into
`shared_tests` on every OS, including the macOS leg's `-ffast-math`, so the decoder range-checks each double by
comparison only, written as a rejection of `!(v >= 0.0 && v <= 1.0)`, and never calls `std::isnan` / `std::isfinite`
or uses an infinity constant (root `CLAUDE.md`, fast-math rules). An overflowing literal such as `1e999` is a decode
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
    // kInvalidArgument: null name, unknown name, null request with requestBytes > 0, negative length, null response.
    // kInternalError: the response stream refused the write. No provider method is called for any non-kResultOk
    // result, and for an unknown name the stream is not touched.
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
changes with the major exactly as kPresentationInterfaceUuid (DS10)". There is no v0 receiver, so it is generated once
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
(`presentation_contract.h:150-155`) via `parseWireName`; then size bound; then decode (step 1); then, if
`delivering_` is set, the caller is on the UI thread (`std::this_thread::get_id() == uiThread_`), and the operation
is mutating, the answer is `action_execution_failed` with reason `reentrant_call` and no provider call (FR-089); then
the provider method; then encode and `response->write`. The re-entry check reads `delivering_` only on the UI thread,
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
Steinberg::IBStream` with `std::string bytes_`, `read`, `write`, `seek`, `tell` (`ibstream.h:44-60`), plain reference
counting (`DECLARE_FUNKNOWN_METHODS`-style, implemented by hand), `const std::string& bytes() const`.

**Threads.** `invokePresentationOperation`: any non-audio thread (DS12), touches no view; the provider's thread rules
(`presentation_contract.h:451-477`) are all "any non-audio thread" except `setPresentationEventSink`.
`setPresentationEventReceiver` and the event bridge: UI thread only. The host adapter's typed calls: the caller's
thread. No event is emitted on a request thread: an operation answered on a request thread whose outcome produces an
event (`cancel_operation` on a pending operation) queues that event's emission to the UI drain (3.3), so the provider
calls `onPresentationEvent` only from the UI-thread drain. Case `KrateDemoFixture_EventsOnUiThreadOnly` (7.1) proves
it per event and is `P3-02`'s evidence.

### 3.3 Fixture plugin `apps/krate-demo/fixture-plugin/`

**CMake** (`apps/krate-demo/fixture-plugin/CMakeLists.txt`), on the pattern of `plugins/membrum/CMakeLists.txt:156-230`
(static core, bundle from `entry.cpp` only, `smtg_target_add_plugin_resources`):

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

add_subdirectory(tests)
```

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
| `fixture_snapshot.{h,cpp}` | `FixturePresentationSnapshot`: an immutable `std::shared_ptr<const Snapshot>` swapped under `FixtureTrackedMutex` (lock held for the swap only) | any non-audio |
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
| (a) | `IPresentationTransport` on `FixtureController` (as 3.2/3.3) | `queryInterface` on `IEditController` |
| (b) | `fixture_candidate_message.{h,cpp}`: the controller's `notify(IMessage*)` handles message id `"krate.presentation"` with attributes `op` (string) and `req` (binary, `IAttributeList::setBinary`, `ivstattributes.h:68`); replies through its peer | a host-side `IConnectionPoint` connect to the controller (expected `kResultFalse`, `vstcomponentbase.cpp:66-77`); a message sent through `ConnectionProxy` off its thread (expected dropped, `connectionproxy.cpp:71-79`) |
| (c) | `fixture_candidate_view.{h,cpp}`: `FixtureEditor` also implements the transport interface on the view | `queryInterface` on `IPlugView` (exists only between `createView` and release, `iplugview.h:134`, :153) |

All three run the eight FR-014 checks, one non-hidden case per candidate, `KrateDemoFixture_TransportCandidateA`,
`_B`, `_C` (tags `[krate-demo][fixture][transport-eval]`). Each case prints one `P3-01-ROW {json}` line per check to
stdout, and the evaluation task copies those lines into `specs/krate-demo/probes/records/P3-01/rows.jsonl`. Check 5 uses a latch: the test thread (UI)
blocks on `std::latch` after starting a request thread; the request thread calls, records its result, then releases
the latch; a 10 s `wait_for` hang guard fails the case (FR-014 item 5). Check 8 constructs the SDK `PlugProvider`
path through `ConnectionProxy` objects as `plugprovider.cpp:226-237` does. Check 3 ("a clean 'not supported' from a
plugin without it") uses, in the gate, an in-process plain `Steinberg::Vst::EditControllerEx1` test controller that
implements no transport (the same subject as `Presentation_HostAdapterNotSupported`, 7.2): `queryInterface` with the
transport IID must return `kNoInterface` (`funknown.h:165`) and leave the out pointer null, and the host adapter's
`supported()` is `false`. That gives check 3 a measured row in the gate and in `P3-01`. The Profundum row FR-017 adds
to the (a) record is measured only in lane P (FR-059): it is entry `P3-15` (3.12), pending until lane P, filled by
`lane-p-profundum.mjs` from the same run that writes `P3-07`; the script also writes
`records/P3-01/profundum-row.json`, and `P3-01`'s Result names `P3-15` as the place of its Profundum row.

After `P3-01` is written: copy `fixture_candidate_message.*`, `fixture_candidate_view.*` and the `_B`/`_C` cases to
`specs/krate-demo/probes/records/P3-01/candidates/`, list each with SHA-256 in `P3-01`, delete them from the fixture,
and delete cases `_B` and `_C`. Case `_A` stays (renamed `KrateDemoFixture_TransportChecks`), so the eight rows of
the chosen candidate stay in the gate.

### 3.6 Spike (`apps/krate-demo/probes/host-spike/`; FR-027 to FR-029, FR-062, FR-108)

`CMakeLists.txt`: `krate_demo_host_spike` links `krate_presentation_vst3` (it already links nlohmann privately; the
library carries its own PRIVATE copy). The spike's `.cpp` files stay inside `#if defined(_WIN32)` (Phase 1 PD12).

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
| `presentation_supported` | `On::Ui` | `{}` | `{ "supported": bool }` (creates and caches `PresentationHostAdapter` after `load`) | `kWrongState` if no plugin loaded |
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
`presentation_event` with its thread. In-process, the plugin's UI thread is the spike's UI thread, so the evidence
"every GUI mutation on the UI thread" (FR-060, SC-015) is: every `action_completed` / state event of a mutation arrives
on thread `ui` (events are sent in the same UI-thread drain that applied the change, 3.3), and
`get_presentation_state` equals the expected views. `apps/krate-demo/probes/driver/probe-driver.mjs` `KNOWN_METHODS`
(:36-41) gains the four methods; its test is updated for the new count.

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
| Transport ABI | stream write fails | `kInternalError` |
| Transport ABI | `setPresentationEventReceiver` off the UI thread | `kResultFalse`, receiver unchanged |
| Transport ABI | `setPresentationEventReceiver` with an `FUnknown*` that lacks `IPresentationEventReceiver::iid` | `kNoInterface`, receiver unchanged (the event path's version check, 3.2) |
| Contract | any of the 8 check steps; codec decode failure (step 1); oversize; re-entry | `kResultOk` + error document (`errorResponseV1`), `reentrant_call` reason for FR-089 |
| Operation outcome | timeout, cancel, editor closed, apply failure | operation record + terminal event (except editor-closed cancel: no event) |
| Host adapter | `kNoInterface`; transport `tresult`; response that does not decode or has another major | `HostCallError::NotSupported` / `TransportFailed` / `MalformedResponse` |
| Spike RPC | the above | the Phase 1 `RpcError{code,message,data}` |

No exception crosses the module boundary: every `PLUGIN_API` method body is a `noexcept` call into the adapter, which
catches `std::bad_alloc` around the encode and answers `kInternalError`.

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
`lib/doc-requirements.mjs` (`DOC_STATUS_LINE` :18, `DOC_SECTIONS` :24 plus the three appended sections), the 29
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
- Versioning (:74-111): the DS10 identifier rule (name = family, UUID + major = interface); the four negotiation
  examples restated for a 1.0 plugin plus the FR-071 row (host `{0,1}`..`{0,9}`, plugin `{1,0}` →
  `unsupported_api_version`).
- :247: "There is no generic dispatch by method name." → "The C++ provider has no generic dispatch by method name:
  `IPresentationProvider` has one typed method per operation. The VST3 transport dispatches by operation name over
  this closed set of eleven (see VST3 transport)." The same scoping at :663-665 ("no method invocation by name").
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
  block" verdict with the menu in the frame).

### 3.11 Lock manifest and v0-remnant check (FR-072, FR-074)

- `apps/krate-demo/contracts/presentation/v1.lock.json`: `{ "apiVersion": {"major":1,"minor":0}, "files": [{ "path",
  "sha256" }] }` for the 15 schemas, `plugins/shared/src/presentation/presentation_contract.h` (both UUIDs,
  `kApiVersion`, `PresentationLimits` with `kMaxRequestBytes`) and
  `plugins/shared/src/presentation/vst3/presentation_transport.h` (the transport ABI: both interfaces' method
  signatures and both IID literals), hashed after CRLF → LF. Written by
  `apps/krate-demo/contracts/presentation/lib/lock.mjs --write` in 9b, as the last step of the build; checked by a new
  `lock.test.mjs`, with one case per locked file kind (a one-byte change to a schema, to the contract header and to
  the transport header each fails the check). The codec header holds no contract constant and is not locked.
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
ids the build stage adds, registered in the same list). Beyond FR-076's eleven, the plan splits four entries (FR-076:
"The plan may split entries further"):

| Entry | Subject | Source |
|---|---|---|
| `P3-02` | event-route thread (FR-019, FR-023) | `KrateDemoFixture_EventsOnUiThreadOnly` (7.1) |
| `P3-12` | Windows CI legs (SC-018) | the user's CI run (`pending: CI build-windows` / `test-windows`) |
| `P3-13` | reference counting across the boundary (FR-019) | the refcount rows of `KrateDemoFixture_DiscoverAndNegotiateThroughBundle` (controller count back to its pre-query value) and `KrateDemoFixture_DestroyDuringRequests` (controller and host-sink counts after 200 rounds), and the adapter's one `addRef` / `release` of the receiver (3.2) |
| `P3-14` | IID byte order (FR-019) | `Presentation_TransportIidMatchesUuid` and `Presentation_EventReceiverIidMatchesUuid` (7.2): `getLong1..4()` equal the PD4 longs, and the case also prints the 16 bytes of `iid.toTUID()` (`funknown.h:332`) so the record shows the `COM_COMPATIBLE` byte order (`funknown.h:36` vs :49) the Windows build uses |
| `P3-15` | transport (a) on unmodified Profundum, the FR-017 row of `P3-01` | lane P (`lane-p-profundum.mjs`, `KrateDemoFixture_ProfundumNotSupported`): `pending: lane P` until it runs |

The heading regex (~:73) becomes
`/^###\s+(P[13]-\d{2})\s*[—–-]\s*(.*?)\s*$/`; P1 rule 1 (:170-183) unchanged. New P3 rules:
- a pending value must match `/^pending: lane ([TPW])$/` with the lane present in
  `specs/krate-demo-phase3/evidence/lanes.md`'s lane table, or `/^pending: CI (build-windows|test-windows)$/` with
  the job present in `.github/workflows/ci.yml` (`^  <job>:` key) and the field a CI row. The six-field layout
  (`results.md:3-11`) is unchanged: the CI rows are the `Records` and `Result` fields of one added entry, `P3-12 —
  Windows CI legs (SC-018)`, listed in a `CI_ROWS` table in the checker (FR-076 lets the plan split entries further);
- every accepted pending is printed `ACCEPTED-PENDING <id> <field> <value>`;
- `--final` rejects any pending;
- `--lanes <file>` and `--ci <file>` override the two paths for the self-test.
The eight FR-078 self-test fixtures are added to `FIXTURES` (~:615-660) and `check-records.test.mjs`.

### 3.13 Lane scripts and register (FR-107)

`specs/krate-demo-phase3/evidence/lanes.md` in Phase 2's format (`specs/krate-demo-phase2/evidence/lanes.md`: SC, Why,
What the runner does first, Exact command, What it runs, Record, Pass, Status). Scripts reuse
`apps/krate-demo/probes/driver/probe-driver.mjs` (`RpcClient` :59, `launchSpike` :501, `makeSpikeKiller` :488,
`resolveSpikeExe` :572) and `launch-env.mjs` (`protectedRoots` :169, `listRoots` :186, `compareListings` :288,
`kratePluginProcesses` :242). Each: no stdin, no prompt, exit 0 only when the record is complete and the pass rule
holds; a busy machine (a running `cmake`, `MSBuild`, `cl`, `run-gate`, `clang-tidy`, `krate_demo_host_spike` or other
`*_tests.exe` in `tasklist`) ends it non-zero with the process named.

- `lane-t-timing.mjs`: the SC-008 steps. It also fails when the run-cpu-tests output does not name
  `KrateDemoFixture_PresentationDoesNotDelayProcess` among the cases run (risk R3), and parses the case's
  `P3-06-RESULT {json}` line into `records/P3-06/result.json`.
- `lane-p-profundum.mjs`: listing before; `cmake --build build/krate-demo-probes --config Release --target Profundum
  -- -m:2 /nr:false`; `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe
  "KrateDemoFixture_ProfundumNotSupported"`; the spike headless on the build-tree Profundum (`load`,
  `presentation_supported` = false, the P1-01 step file's process checks); listing after; `compareListings` =
  `identical`. From the same run it writes `P3-07` and `P3-15` (the FR-017 Profundum row of transport (a):
  `kNoInterface`, the adapter's `supported() == false`) and `records/P3-01/profundum-row.json`.
- `lane-w-window.mjs`: refuses without an interactive desktop (the spike's window must be found by
  `measureWindow`); spike in window mode on `KrateDemoFixtureProbe.vst3`; before the editor opens,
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
  run before 9b (FR-066).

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
| `actions/download-artifact` | v8.0.2 (`ci.yml`, test-windows) | https://github.com/actions/download-artifact |

---

## 6. Safety design

- **Never the user's setup.** Bundles load only through `findFixtureBundle` (PD7) and FR-059's one-root guard. Every
  editor-opening case holds `Krate::TestSupport::ScopedSettingsDirRedirect` (`tests/test_helpers/scoped_settings_dir.h:65`).
  `FixtureEditor` never calls `enableZoom`. Every file a case writes goes to a directory it creates under
  `std::filesystem::temp_directory_path()` and removes. SC-001's listing uses `launch-env.mjs` `protectedRoots` +
  `listRoots` (it covers the SC-001 roots and two more), through a small script
  `specs/krate-demo-phase3/evidence/system-listing.mjs --out <file>` run before the build, after it, and after the
  gates.
- **Nothing installs.** FR-002's three checks (3.3, `fixture-isolation.test.mjs`, SC-001). The phase tree has
  `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF`.
- **No product plugin touched.** No file under `plugins/<product>/` changes; `plugins/shared` gains only the new
  library and tests. Profundum is built only by lane P in the phase tree.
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
  imports `window-rect.mjs` and names no `user32` itself. The tooling lane runs
  `node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test`,
  `node apps/krate-demo/probes/checks/no-input-injection.mjs`,
  `node apps/krate-demo/probes/checks/no-ai-no-network.mjs --self-test`,
  `node apps/krate-demo/probes/checks/no-ai-no-network.mjs`, and
  `node --test apps/krate-demo/probes/checks/*.test.mjs`.
- **Threads.** DS7 check at every mutation site; the audio thread takes no presentation lock (FR-054); the processor
  includes nothing of presentation (FR-003, `fixture-isolation.test.mjs`).
- **Crash containment.** `PLUGIN_API` bodies are `noexcept` forwards; decoders catch everything; a request over
  `PresentationLimits::kMaxRequestBytes` is refused before parsing.
- **Machine load.** Builds `-m:2 /nr:false`; gates `--share 4`; ASan run and SC-019 run each alone; lanes one at a
  time in the main loop.

---

## 7. Test plan

Executables: `krate_demo_fixture_tests` (`build/krate-demo-probes/bin/Release`; CI `build/bin`), `shared_tests`.
Gate commands: SC-002 and SC-003 exactly as written in the spec. CI job proving each C++ case: `test-windows` (shard
jobs, `ci.yml:1666`), built by `build-windows`; `shared_tests` cases also run in the Linux and macOS legs that already
run `shared_tests` (no `ci.yml` change for them, SC-023).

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
  control, whether the tooltip view is shown, the gain control's value) and compares them field by field with a
  `get_presentation_state` answer for every element. It must run on the UI thread after the drain that applied the
  last operation.

Column DS7: **Δ** = the case holds `FixtureDs7DeltaGuard` in the default mode (0 new violations, at least 1 checked
mutation; a case whose subject operation is never applied, such as a timeout, a cancel or a refusal, ends with one
applied `select` so the bar is not vacuous); **0** = `Ds7Mode::ViolationsOnly` (the case applies no mutation);
**own** = the case's own exact assertion; **-** = no in-process fixture core (bundle or lane-P cases). Column FR-052:
**S** = `requireStateEqualsViews` after every operation of the case.

| Case | Spec | File | Assertion strategy | DS7 | FR-052 | Lane |
|---|---|---|---|---|---|---|
| `KrateDemoFixture_DiscoverAndNegotiateThroughBundle` | FR-007, SC-002, FR-019 | `fixture_bundle_test.cpp` | `VST3::Hosting::Module::create` (`module.h:160`) on the PD7 path; prints `FIXTURE-BUNDLE`; controller from factory; `queryInterface` = `kResultOk`; host adapter negotiate = `{1,0}`; refcount via `addRef()`/`release()` return values equal before/after (a `P3-13` row) | - | | gate, CI |
| `KrateDemoFixture_BundleLocatorRefusesSystemRoots` | FR-007 | same | locator given a path under each system root, one outside the tree and one bundle of another configuration refuses before load | - | | gate |
| `KrateDemoFixture_ProfundumNotSupported` `[.][krate-demo-profundum]` | FR-059, SC-014, FR-017 | same | one-root guard; `kNoInterface`; adapter `supported()==false`; prints `P3-15-ROW {json}` | - | | lane P only |
| `KrateDemoFixture_TransportChecks` (candidate (a), the eight rows) | FR-013, FR-014, FR-017, SC-013 | `fixture_transport_test.cpp` | one `SECTION` per check; check 3 on an in-process plain `EditControllerEx1` without the interface (`kNoInterface`, 3.5); check 5 by latch (3.5), its mutating `select` drained after the latch; check 8 through `ConnectionProxy`; prints `P3-01-ROW` lines | Δ | | gate |
| `KrateDemoFixture_TransportCandidateB`, `_C` | FR-013, FR-015, FR-016 | `fixture_candidate_*_test.cpp` (deleted after P3-01) | measured rows; at least one failed check each | Δ | | stage 2 only |
| `KrateDemoFixture_GatedSchemaHasFiveElements` | FR-103, SC-020 | `fixture_schema_test.cpp` | exactly the five ids; none starts with `probe.` | 0 | | gate |
| `KrateDemoFixture_SchemaStableWithAndWithoutEditor` | FR-039 | same | document equal with and without editor | 0 | | gate |
| `KrateDemoFixture_SchemaValidatesAgainstHelpers` | FR-005 | same | `Presentation_*` helpers accept it; capabilities equal the FR-005 set; and each element's `actions` list **equals**, in add. §4.3 order, its type's row in `presentation-api.md:184-192` minus `scroll_to`: `main.controls_tab` and `main.about_tab` {`select`, `highlight`, `clear_highlight`}; `controls.mode_popup` {`open`, `close`, `highlight`, `clear_highlight`}; `controls.gain_control` {`highlight`, `clear_highlight`}; `controls.gain_control.tooltip` {`show_tooltip`, `hide_tooltip`}. The helpers check only a subset (`isActionAllowedForType`, `presentation_contract.h:613`), so this equality is what catches a dropped action | 0 | | gate |
| `KrateDemoFixture_StateEqualsViews` | FR-052, FR-038 | `fixture_state_test.cpp` | after each op, `requireStateEqualsViews`; `unknown_element` row | Δ | S | gate |
| `KrateDemoFixture_CompleteState` | FR-038 | same | every element, `visible`, `available`, every property | 0 | | gate |
| `KrateDemoFixture_SetStateAllOrNothing` | v0 FR-015 | same | a request with one bad change applies none; a following valid request applies | Δ | S | gate |
| `KrateDemoFixture_ResetToDefaults` | FR-037 | same | defaults after reset; completed only after all applied | Δ | S | gate |
| `KrateDemoFixture_VisibilityAndTabSwitch` | FR-035, FR-036 | same | about tab closes popup, clears highlight, hides tooltip, reports `visible:false` | Δ | S | gate |
| `KrateDemoFixture_NoOpSuccess` | FR-034 | `fixture_events_test.cpp` | one real change first, then the no-op: no state event, one terminal event | Δ | | gate |
| `KrateDemoFixture_EventEmission` | FR-033, FR-034 | same | per op exactly one terminal event; state events only on change | Δ | | gate |
| `KrateDemoFixture_EventsOnUiThreadOnly` | FR-023, FR-019, P3-02 | same | the host receiver records `std::this_thread::get_id()` for every event of: `select`, `open`, `highlight`, a `cancel_operation` issued from a non-UI request thread on a pending operation, a timeout through the injected clock, and `reset_presentation_state`; `REQUIRE` each recorded id equals the UI thread's, and that the cancelled operation's terminal event arrives only after the next drain; prints `P3-02-RESULT {json}` (events seen, threads) | Δ | S | gate |
| `KrateDemoFixture_ErrorPrecedence` | FR-031 | `fixture_errors_test.cpp` | one row per reachable check step, lowest step wins | 0 | | gate |
| `KrateDemoFixture_CompletedAfterApplied` | FR-032, FR-050 | `fixture_async_test.cpp` | DS6 delay; `accepted`/`pending` first; `completed` only when views changed; query after completed shows applied | Δ | S | gate |
| `KrateDemoFixture_TimeoutPath` | FR-041, FR-051 | same | injected clock past `timeoutMs` → `operation_timeout` | Δ | S | gate |
| `KrateDemoFixture_CancelPath` | FR-051 | same | cancel pending; `alreadyTerminal` on finished; unknown id error | Δ | S | gate |
| `KrateDemoFixture_FailurePaths` | FR-051 | same | `action_execution_failed` via seam; `element_unavailable` on hidden element | Δ | S | gate |
| `KrateDemoFixture_OperationRecords` | v0 FR-016 | same | 257 terminal → oldest dropped | Δ | | gate |
| `KrateDemoFixture_PendingLimit` | v0 FR-034 | same | 257th non-terminal → `too_many_pending_operations` | Δ | | gate |
| `KrateDemoFixture_QueriesFromSnapshot` | FR-093 | same | query while a mutation is queued answers at once, never `accepted` | Δ | | gate |
| `KrateDemoFixture_NestedDrainDuringApply` | 3.3 "Drain and re-entry", FR-032, FR-033, FR-052 | same | explicit drain seam; operations A and B queued, `FixtureTestSeams::onApply` makes A's apply queue C and call `FixtureTestAccess::drain` re-entrantly on the UI thread; a 10 s hang guard (no deadlock); after the outer drain returns: `requireStateEqualsViews`, the published snapshot includes C's change, and exactly one terminal event per operation (A, B, C) | Δ | S | gate |
| `KrateDemoFixture_UiThreadDispatch` | FR-048, SC-005 | `fixture_threads_test.cpp` | requests from 2 threads | Δ | | gate |
| `KrateDemoFixture_UiThreadCheckDetectsViolation` | DS7, SC-005 | same | one mutation from another thread under `ScopedExpectedUiThreadViolation`; exactly 1 | own | | gate (every config) |
| `KrateDemoFixture_AudioThreadTakesNoPresentationLock` | FR-049, FR-054, SC-006 | same | lock-identity seam: 0 audio, ≥1,000 others; 1,000 completed, 0 rejected | Δ | | gate |
| `KrateDemoFixture_LockSeamDetectsAudioThreadAcquisition` | FR-054, SC-006 | same | ≥1 audio acquisition per lock | 0 | | gate |
| `KrateDemoFixture_AutomationDuringPresentation` | FR-090 | same | while the FR-054 issuer runs the FR-090 operations: gain sent through the processor's input parameter changes and through `setParamNormalized` on the UI thread; after every processor-path change, once `FixtureTestAccess::processCalls` has advanced past the call that carried it, `REQUIRE(FixtureTestAccess::appliedGain == the plain gain sent)` (tolerance below one gain step); slider value = normalized gain whenever the controls page is visible and again at the end; the issuer's counts: every operation `completed`, 0 rejected, 0 failed, 0 `too_many_pending_operations`; bypass unchanged except by the test's own sends | Δ | | gate |
| `KrateDemoFixture_PresentationDoesNotChangeParameters` | FR-040 | same | `gain`, `bypass` and `getState` bytes equal before/after a sweep of every advertised action | Δ | | gate |
| `KrateDemoFixture_SinkReentryRejected` | FR-089 | `fixture_transport_test.cpp` | receiver calls perform inside `onPresentationEventDocument` → `reentrant_call` doc; 10 s guard; state equal | Δ | S | gate |
| `KrateDemoFixture_EndToEndThroughTransport` | FR-056 | same | host adapter, requests on a non-UI thread, the 8 steps | Δ | S | gate |
| `KrateDemoFixture_EditorUnavailable` `[lifecycle]` | FR-042, FR-043 | `fixture_lifecycle_test.cpp` | 5 fail `editor_unavailable`, 6 answer; all 11 after open | Δ | S | gate, ASan |
| `KrateDemoFixture_EditorDestructionCancels` `[lifecycle]` | FR-045 | same | pending → `cancelled`/`editor_closed`, no event, records kept; new editor default; ids continue | Δ | S | gate, ASan |
| `KrateDemoFixture_OperationIdsAcrossEditors` `[lifecycle]` | v0 FR-032 | same | ids strictly increase across editors | Δ | S | gate, ASan |
| `KrateDemoFixture_ShutdownResolves` `[lifecycle]` | FR-046 | same | terminate resolves; receiver never called after clear (state compared up to `terminate`) | Δ | S | gate, ASan |
| `KrateDemoFixture_StateRestorationRoundTrip` `[lifecycle]` | FR-047 | same | capture `selected`, destroy, recreate, restore | Δ | S | gate, ASan |
| `KrateDemoFixture_DestroyDuringRequests` `[lifecycle]` | FR-044, FR-057, SC-007, FR-019 | same | 200 rounds; after the rounds and after `terminate`, `REQUIRE` each `FixtureLiveObjects` kind (`Provider`, `Dispatcher`, `OverlayPopup`, `HighlightOverlay`, `TooltipView`, `Transport`, `EventBridge`, 3.3) back to its pre-round baseline, one `REQUIRE` per kind; controller and sink refcounts equal (a `P3-13` row); state compared after each round's reopen | Δ | S | gate, ASan |
| `KrateDemoFixture_TimerDrivenCompletionWin32` | FR-058, SC-009 | `fixture_timer_test.cpp` | no drain seam; pump `PeekMessage`/`DispatchMessage` with 10 s deadline; `completed`, drain thread = UI | Δ | | gate, CI |
| `KrateDemoFixture_PopupRealisations` | FR-061 | `fixture_popup_test.cpp` | the fixture popup path never reaches `COptionMenu::popup` (a counter in `FixtureOverlayPopup`; no `COptionMenu` instance created); open/close from a non-UI request | Δ | S | gate |
| `KrateDemoFixture_PresentationDoesNotDelayProcess` `[performance]` | FR-055, SC-008 | `fixture_timing_test.cpp` | DS9 exactly; prints `P3-06-RESULT {json}` | Δ | | lane T only |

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
| `Presentation_TransportArgumentFailures` | FR-021, FR-020, 3.7 | through the plugin-side adapter with a counting test provider: a null response stream → `kInvalidArgument`, 0 provider calls; a negative `requestBytes` → `kInvalidArgument`, 0 calls, stream size 0; a null request with `requestBytes > 0` → `kInvalidArgument`, 0 calls, stream size 0; a test `IBStream` whose `write` returns `kResultFalse` → `kInternalError`; `setPresentationEventReceiver` from a non-UI thread → `kResultFalse` and the earlier receiver still receives the next event; `setPresentationEventReceiver` with an `FUnknown` that lacks the receiver IID → `kNoInterface`, receiver unchanged |
| `Presentation_TransportRejectsOversize` | FR-021 | a request of `PresentationLimits::kMaxRequestBytes + 1` bytes → `kResultOk` + `invalid_action_arguments` document, no provider call |
| `Presentation_TransportAnswersMaximalRequest` | FR-021, 3.2 size bound | a compact `get_presentation_state` request with 4096 distinct ids of 128 characters each (about 537 KB, under the bound) decodes, reaches the test provider once, and is answered with `kResultOk` and a response document; the request size is asserted to be ≤ `kMaxRequestBytes` and ≥ 500,000 bytes, so the case really is at the field bounds |
| `Presentation_TransportMalformedRequestIsDocument` | FR-021 | malformed JSON → `kResultOk` + `invalid_action_arguments` |
| `Presentation_HostAdapterNotSupported` | FR-026 | a controller without the interface → `supported()==false`, every call `NotSupported` |
| `Presentation_EventReceiverClearedNeverCalled` | FR-023 | after clear, a later event reaches no receiver |
| Phase 2 `Presentation_*` cases on v1, `Presentation_VersionNegotiation` with the FR-071 row | FR-071, SC-003 | `test_presentation_contract.cpp` updated |

`plugins/shared/tests/CMakeLists.txt`: the new source in `shared_tests` (:7-58), `krate_presentation_vst3` in its links
(:60-69). `presentation_contract_isolation` (:117-127) unchanged; a second OBJECT TU
`presentation_wire_codec_isolation.cpp` with the same flags includes only `presentation_wire_codec.h` (SC-011).

### 7.3 Node tests

| File | Spec | Run |
|---|---|---|
| `apps/krate-demo/contracts/presentation/presentation-wire.test.mjs` (v1, invalid fixtures, doc sections) | FR-070, FR-068, SC-004, SC-021, SC-024 | `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` |
| `.../lock.test.mjs` (written in 9b) | FR-072, DS11 | same |
| `.../v0-remnants.test.mjs` | FR-074 | same |
| `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` | FR-002, FR-003, FR-054, FR-106, SC-022 | `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs` |
| `apps/krate-demo/probes/checks/check-records.test.mjs` + `--self-test` | FR-078, SC-012 | tooling lane |
| `apps/krate-demo/probes/driver/probe-driver.test.mjs` | KNOWN_METHODS | tooling lane |
| `tools/*.js --self-test` (affected-tests, tidy-changed-files, header-consumers (new), lint-option-menu-popup, lint-audio-thread-allocations) | FR-079 to FR-085, SC-010 | tooling lane |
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

### 7.4 Agent-run runs (build stage, each alone)

- **SC-007:** configure `build-asan` (`cmake -S . -B build-asan -G "Visual Studio 17 2022" -A x64 -DENABLE_ASAN=ON
  -DVSTWORK_BUILD_KRATE_DEMO=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DVSTWORK_BUILD_TESTS=ON`),
  build `--config RelWithDebInfo --target krate_demo_fixture_tests -- -m:2 /nr:false`, run the spec's command, grep
  shard logs under `f:/tmp/gate/` for `ERROR: AddressSanitizer` (0 lines) and for `FIXTURE-BUNDLE` (every line names
  a path containing `\VST3\RelWithDebInfo\`, PD7). Record `P3-03`, with the resolved bundle path.
- **SC-019:** `specs/krate-demo-phase3/evidence/spike-headless.mjs`, `launchSpike({mode:'headless',
  transport:'stdio'})` on the build-tree fixture; record `P3-11` (headless half). Checks, in order:
  1. `load`, then `presentation_supported` answers `true` (before the UI thread is held: it is `On::Ui`).
  2. **The DS12 discriminator.** Send `hold_ui {ms: 3000}`, then, without waiting for its answer, the six
     editor-independent `presentation_call` requests (`negotiate_presentation_version`,
     `get_presentation_capabilities`, `get_lifecycle_status`, `get_presentation_schema`, `get_operation_status`,
     `cancel_operation`). Require each of the six answers to arrive **before** `hold_ui`'s answer, read from the
     order of the replies on stdout and from the client's receive timestamps; a 10 s hang guard per call fails the run.
     A call that waited for the UI thread (the DS12 fallback, or a plugin side that blocks on the UI drain) could only
     answer after `hold_ui` returned, so this check can fail, unlike the entry-thread log, which reads the RPC thread
     in both cases. Each answer must be a schema-valid response document (Ajv, the v1 schemas), and
     `negotiate_presentation_version` returns `{1,0}`. If any answer arrives after `hold_ui`'s, DS12 is refuted:
     FR-066 stops the spec and the run is recorded as such in `P3-11`.
  3. `perform_presentation_action` `select` returns the `editor_unavailable` error document (headless opens no editor,
     `rpc_methods.cpp:380-384`).
  4. The thread log shows every `presentation_call_entered` on the RPC thread, which differs from the UI thread.
  5. The window-free argument rows of the new spike methods: `popup_close_timer` with `afterMs` 0 and with 60001, and
     with `close: "other"`, each answer `kInvalidParams`; a valid `popup_close_timer` answers `kNeedsWindow`;
     `editor_open {topmost: true}` answers `kNeedsWindow` and `editor_open {topmost: "yes"}` answers `kNeedsWindow`
     too (the window check comes first, 3.6); `hold_ui {ms: 0}` answers `kInvalidParams`. The window-mode wrong-state
     row (`close_editor` with no editor → `kWrongState`) and the real `EndMenu` / `SetWindowPos` effects are lane W's.
  6. No crash, and the spike exits cleanly on `stop`.

---

## 8. Build integration

| Item | Change |
|---|---|
| `package.json` | none new: the node tests use `apps/krate-demo/contracts/package.json` (Ajv 8.20.0); `fixture-isolation.test.mjs` uses only `node:` modules |
| CMake option | `VSTWORK_BUILD_KRATE_DEMO` (3.1) |
| `plugins/shared/CMakeLists.txt` | `krate_presentation_vst3` (3.2) |
| `plugins/shared/tests/CMakeLists.txt` | source, link, isolation TU (7.2) |
| `apps/krate-demo/probes/host-spike/CMakeLists.txt` | link `krate_presentation_vst3`, add `src/presentation_methods.cpp` |
| `apps/krate-demo/probes/checks/spike-isolation.mjs` + `.test.mjs` | the named allowance for `plugins/shared/src/presentation/` includes and the single target `krate_presentation_vst3` (3.6); four new `CASES`; "real tree scans clean" unchanged and green |
| `apps/krate-demo/probes/checks/no-input-injection.mjs`, `no-ai-no-network.mjs` + their tests | `ROOTS` gain `apps/krate-demo/fixture-plugin`, `plugins/shared/src/presentation`, `specs/krate-demo-phase3/evidence`; one caught and one clean self-test fixture per new root; "real tree scans clean" over all five roots (section 6) |
| `apps/krate-demo/probes/driver/probe-driver.mjs` + test | `KNOWN_METHODS` gains `presentation_supported`, `presentation_call`, `popup_close_timer`, `hold_ui` |
| `tools/lint-audio-thread-allocations.js` | unchanged: the response stream is pre-sized (PD5, ruling 2026-12-15) |
| `.github/workflows/ci.yml` | path filters :10, :21 and the `shared` filter (:100-102) gain `apps/krate-demo/fixture-plugin/**`; `build-windows` `TARGETS` (:559-596) gains `KrateDemoFixture krate_demo_fixture_tests` when `SHARED` or `INFRA` or the fixture changed; the manifest step (:629-678) adds `krate_demo_fixture_tests` to `SUITES` under the same condition; upload paths (:688-689) gain `build/VST3/Release/KrateDemoFixture.vst3/` (least common ancestor stays `build/`, so the download into `build` restores `build/bin/` and `build/VST3/Release/`, the layout PD7 walks; the bundles land in `build/VST3/Release`, `ci.yml:637`) |
| `tools/ci-test-shard.js` | no change (unknown suites default to 60 s); a timing entry is added only if CI shows the suite is long |
| clang-tidy | `tools/run-clang-tidy.ps1` `ValidateSet` (~:84) gains `krate-demo` (fixture `src` and `tests`), `all` includes it; `shared` already covers `plugins/shared/src/presentation/vst3`; `tools/tidy-changed-files.js` `SCAN_ROOTS` (:38) and `includeCandidates` (:54-61, the `pm` regex) gain the fixture, and its `--self-test` (`selfTest`, :162-191) gains two cases (FR-080): a changed `apps/krate-demo/fixture-plugin/src/fixture_provider.cpp` is listed, and a changed fixture header `apps/krate-demo/fixture-plugin/src/fixture_snapshot.h` yields exactly one fixture includer (a fixture `.cpp`, not a `plugins/` TU with the same include tail); `.sh` unchanged (FR-082, SC-023). The fixture needs entries in `build/windows-ninja`'s compile database: the tidy run reconfigures that tree (`clang-tidy-setup` skill) before the first fixture tidy |
| `tools/affected-tests.js` | `SCAN_ROOTS` (:46) + fixture; `area()` (PD6); `--self-test` case (FR-079) |
| `tools/header-consumers.js` | roots (:30), filter (:45), `area()` (:50), `exeOf` (:75-82) maps `apps/krate-demo/fixture-plugin/tests/` → `krate_demo_fixture_tests`; new `--self-test` with FR-081's three cases on a temp tree |
| `tools/run-cpu-tests.js` | `DEFAULT_TARGETS` (:65-70) + `krate_demo_fixture_tests`; `SUITE_DIRS` (:106-111) + `krate_demo_fixture_tests: ['apps/krate-demo/fixture-plugin/tests/']` (without it the default maps to `plugins/krate_demo_fixture/tests/` and the stale check never sees the case) |
| `tools/lint-option-menu-popup.js` | `main` (:92-112) also scans `apps/krate-demo/fixture-plugin/src`; a self-test case for that root (FR-084) |
| Gate lanes | workflow `args.build_tree` = PD1; native lane runs `header-consumers --tag '[krate-demo-gate]'`, build, `check-build-warnings`, gate `--share 4 --bin build/krate-demo-probes/bin/Release`, `lint-odr`, clang-tidy `-Target krate-demo` and `-Target shared` with `-BuildDir build/windows-ninja -Jobs 4` (`krate-demo-phase.js:650-690`) |
| SCAN_ROOTS | affected-tests and tidy-changed-files: `apps/krate-demo/fixture-plugin`; `apps/krate-demo/probes` stays out (Phase 1 DS3) |

---

## 9. Plugin-side changes

- **No product plugin changes.** No file under `plugins/{iterum,disrumpo,ruinae,innexus,gradus,membrum,seraphis,vorago,profundum}/`
  changes. No product links `krate_presentation_vst3`. No uidesc of a product changes, so no XSLT.
- `plugins/shared` gains `src/presentation/presentation_wire_codec.*`, `src/presentation/vst3/*`, the header freeze,
  and tests.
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
| T, timing (SC-008) | `specs/krate-demo-phase3/evidence/lane-t-timing.mjs` | `P3-06`, `specs/krate-demo/probes/records/P3-06/` | main loop, alone, idle machine |
| P, Profundum not supported (SC-014, FR-017) | `specs/krate-demo-phase3/evidence/lane-p-profundum.mjs` | `P3-07`, `P3-15`, `records/P3-01/profundum-row.json` | main loop, alone |
| CI (SC-018) | none: the user opens the roadmap-wide PR into main | `P3-12` `Records` (`pending: CI build-windows`) and `Result` (`pending: CI test-windows`) | the user |

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | Off-thread transport call refuted (crash, deadlock, DS7 violation, or an answer that waits for the UI thread: SC-019's `hold_ui` check) | DS12 fallback: the host adapter marshals onto the host UI thread; plugin side unchanged; FR-066 stops the spec before 9b |
| R2 | Generic menu (b) blocks or is not captured in lane W | FR-102 gate: lane W runs between 9a and 9b, so the freeze has not happened; FR-066 stops for the user's ruling before 9b |
| R3 | `run-cpu-tests.js`'s timing reach (state / controller / editor work never seeds it) skips the fixture's timing case | `lane-t-timing.mjs` fails when the case is not in the run's output; the main loop then asks the user how to select it (a single case by name through `pin-perf-cores.ps1` is the candidate) |
| R4 | `build/windows-x64-release` lacks the fixture (lane T) | the option defaults ON; lane T's step 2 builds `krate_demo_fixture_tests` there, capped |
| R5 | The CI bundle layout differs from the local one | PD7 walks 1 to 3 levels; SC-018 proves it in CI |
| R6 | Basename collision makes the reach tools over-reach | PD6 area rule plus `fixture_` file prefix |
| R7 | A presentation name lands on the audio path through an unresolved call | PD5: `plugins/<p>/src/presentation/` is excluded from the lint's scan (FR-003 reason, self-test case), which covers the `IBStream` overrides whose names cannot change; distinctive names for everything else; never `rt-alloc-ok` |
| R12 | A nested timer tick inside the probe variant's `popup()` re-enters the drain | 3.3 "Drain and re-entry": no lock held across an apply, a depth counter, publish from current views; `KrateDemoFixture_NestedDrainDuringApply` |
| R13 | The build stage's resume after the lanes re-runs more than 9b | the resume carries `args.retry_tasks` for 9b only and the group's `args.retry_epochs`; per the workflow header (`krate-demo-phase.js:1-11`) no prompt text changes in between |
| R8 | Headless frame: overlay code calls something that needs a platform frame | the fixture never calls `COptionMenu::popup` or `showTooltip` outside the probe variant; `KrateDemoFixture_PopupRealisations` |
| R9 | `TrackPopupMenu` swallows `WM_TIMER` | P1-18 showed the menu loop runs; if the timer never fires the lane's 60 s fallback kills the spike (P1-22 containment) and records "not closed" |
| R10 | Closing the editor to end (b) also hides whether (b) blocked | the verdict reads `popup()` return and the heartbeat before the timer fires at 5 s; the close only ends the window |
| R11 | `windows-ninja` compile database lacks the fixture | reconfigure that tree before tidy (8) |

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
