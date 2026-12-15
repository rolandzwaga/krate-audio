# Tasks: Krate Demo Phase 3, VST3 Integration Proof of Concept and Contract v1 Freeze

**Spec:** `specs/krate-demo-phase3/spec.md` (DS1 to DS13, FR-001 to FR-109, SC-001 to SC-024, Clarifications Q1 to Q8
and LANES) · **Plan:** `specs/krate-demo-phase3/plan.md` (PD1 to PD12, §1 to §13, Review notes)
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 3 (lines 813-863; outcomes 843-861, "Does NOT" 863); Cross-Cutting
Constraints (2082-2149); Removed by Ruling (2041-2080).
**Base for every diff, scope and timing reach:** `a7bcea25`. HEAD at writing: `83e024c3` (docs only on top).
Untracked at start: `specs/krate-demo-phase3/`.
**Status:** DRAFT task list, 2026-12-15. Nothing implemented. Platform: Windows only (FR-109, user ruling 2026-12-15).

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks in parallel: every task in it creates or edits only files
  that this phase created and that no other task of the group touches. Every other group is **sequential**: its tasks
  run one after another, in the order listed.
- Each task section is the executor's binding instruction: files, the failing test to write first (file, case name,
  assertions), the implementation, and the lane that verifies it. Where `plan.md` already holds a table, a signature
  block or a JSON shape, the task names that section and the section binds the task as if copied here. A task never
  changes an FR or an SC.
- Canonical order: **failing test → implement → zero warnings → tests pass.** The scaffold (Group 1) freezes every
  header so that tests (Group 4) and implementations (Groups 5 and 6) can be written in parallel. Each red-test task
  carries an **EXPECTED RED** line naming the cases that stay red and the task that turns each green; the gate
  reporter counts exactly those as green. A red test fails by an assertion, never by a crash: every pointer a test
  dereferences is first checked with `REQUIRE(p != nullptr)`, and every stub returns a safe value.
- **Probe exemption.** The transport evaluation (Groups 1 to 3: T005, T010 to T012, T020) is the measurement the spec
  calls the transport evaluation (FR-013 to FR-019); its tasks state the question, the procedure and the entry they
  write (`P3-01`). They are still zero-warning code and their cases still assert.
- Never commit, never push, never trigger CI. Those are the user's steps.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `krate_presentation_vst3`, `KrateDemoFixture`, `KrateDemoFixtureProbe`, `krate_demo_host_spike`
  (plan PD2). **`test_targets`:** `krate_demo_fixture_tests`, `shared_tests`. **`plugins_touched`:** EMPTY (no product
  plugin changes, plan §9; `plugins/shared/` is shared code, never a plugin). `Profundum` is never a native target: only
  lane P builds it (FR-105).
- **Build tree.** The main loop passes `args.build_tree` = `{ dir: "build/krate-demo-probes", configure: <PD1 command> }`
  (plan PD1, quoted in rule 7 below). Every build, gate and single-case run of this phase uses that tree (DS13), except
  T091 (`build-asan`) and lane T (`build/windows-x64-release`).
- **The orchestrator lane skips this phase:** `apps/krate-demo/package.json` does not exist and this phase creates none
  (`.claude/workflows/krate-demo-phase.js` ORCH_LANE). Every task that writes `.mjs` or JSON under `apps/krate-demo/` or
  `specs/` runs its own node checks (the node lane, below); T131 runs all of them once at the close.
- **This phase adds the first C++ test executable under `apps/krate-demo/`** (`krate_demo_fixture_tests`, FR-006), so
  T006 extends the scan roots of `tools/affected-tests.js`, `tools/tidy-changed-files.js` and `tools/header-consumers.js`
  (each with its self-test) and T007 adds the native target `krate-demo` to `tools/run-clang-tidy.ps1`.
  `tools/run-clang-tidy.sh` is **not** changed: FR-082 and SC-023 (Windows-only ruling, FR-109) forbid it; that ruling
  overrides the generic "both scripts" instruction.
- **The build stage stops at T132 by design** (plan §1, stage 9): T132's section says STOP AND SURFACE until the main
  loop has run lanes W, T and P. The main loop then resumes with `resumeFromRunId`, `args.retry_tasks: ["T132"]` and
  `args.retry_epochs` set to 2 for Group 13's key as the dispatch names it (`krate-demo-phase.js:72-81`). The closing gate of Group 13 then runs on the
  frozen tree.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change: `CMakeLists.txt` (root, the option block only), `plugins/shared/CMakeLists.txt`,
   `plugins/shared/src/presentation/**`, `plugins/shared/tests/CMakeLists.txt`, `plugins/shared/tests/test_presentation_vst3.cpp`,
   `plugins/shared/tests/presentation_wire_codec_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp`,
   `apps/krate-demo/fixture-plugin/**`, `apps/krate-demo/contracts/presentation/**`, `apps/krate-demo/probes/host-spike/**`,
   `apps/krate-demo/probes/checks/**`, `apps/krate-demo/probes/driver/probe-driver.mjs` and its test,
   `specs/krate-demo/contracts/presentation-api.md`, `specs/krate-demo/probes/results.md`, `specs/krate-demo/probes/records/P3-*/**`,
   `specs/krate-demo-phase3/**`, `.github/workflows/ci.yml`, and the tools named in T006 to T008. Never a file under
   `plugins/<product>/`, `tests/test_helpers/` (SC-023), `extern/`, `dsp/`, or `tools/run-clang-tidy.sh`. Every
   `specs/krate-demo-phase1/` and `specs/krate-demo-phase2/` file is history and is never edited (FR-074).
2. **Never the user's real setup.** A plugin is loaded only from the build tree by explicit path (PD7, FR-059). Every
   editor-opening case holds `Krate::TestSupport::ScopedSettingsDirRedirect` (`tests/test_helpers/scoped_settings_dir.h:65`)
   and opens headless with `attached(nullptr, nativePlatformType())` (`tests/test_helpers/editor_lifecycle_harness.h:87`,
   :109-111). `FixtureEditor` never calls `enableZoom` (`plugins/shared/src/ui/krate_vst3_editor.h:44`). Test output
   goes to a directory under `std::filesystem::temp_directory_path()` that the case creates and removes (FR-009). Agent
   scratch output goes under `F:/tmp/krate-demo-phase3/`, gate output under `F:/tmp/gate/`.
3. **Never a lane that needs the user or the main loop.** No agent builds a product plugin bundle (`Profundum`, ...),
   runs pluginval, `tools/gen-screenshots.js`, `tools/run-cpu-tests.js` (except `--check` in T007), a desktop window or
   a recorder, lane W, T or P, or a CI trigger. Those are main-loop steps listed in
   `specs/krate-demo-phase3/evidence/lanes.md` (T103, T131).
4. **No AI inside, no network.** Nothing added calls a model, a speech service or an MCP library; no C++ or `.mjs`
   file opens a socket other than the spike's existing stdio channel; no `fetch`, no `node:http(s)`, `node:net`,
   `node:tls`, `node:dgram` import. The only network-capable step is `npm ci --prefix apps/krate-demo/contracts`
   (Phase 2's lockfile, already on disk), outside every gate.
5. **Semantic, never positional; no input injection.** No coordinate in the fixture schema, a wire document, a spike RPC
   method (plan PD10) or a record field that drives behaviour. Internal rectangles (overlay placement, the tooltip
   rect, the menu's `where`) never leave the plugin. No `SendInput`, no synthesised VSTGUI event, no
   `->onMouseDown(` / `.onMouseDown(` call form (an override definition and a qualified
   `CViewContainer::onMouseDown(...)` base call are fine, plan §3.3 "Editor").
6. **Zero warnings.** C++: `krate_plugin_set_warnings` for the fixture (`cmake/KratePlugin.cmake:435`), the inline
   `/W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458` set for `krate_presentation_vst3` (plan §3.2). `node
   tools/check-build-warnings.js <log>` exits 0 on a log that compiled the changed TUs. Never a suppression without a
   one-line reason on the same line. Plugin-side code (`plugins/shared/**`) stays portable C++20 (DS4): no Win32 call,
   no `std::isnan` / `std::isfinite` / infinity constant (root `CLAUDE.md` fast-math rules; plan §3.2 "Non-finite").
   Fixture and spike code is Windows-only and may call Win32.
7. **One heavy job at a time.** The phase tree is configured once (T003) with plan PD1's command, verbatim:
   `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DVSTWORK_BUILD_KRATE_DEMO=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF`.
   Builds: `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target <t> -- -m:2 /nr:false`.
   Gates: `--share 4`. A command that can pass 270 s runs detached with its output in a log under `F:/tmp/gate/`; the
   task waits in calls of at most 270 s and reads only the log's last line between waits. Tasks of a [P] group never
   build; a sequential task may run one capped build of its own target.
8. **C++ test discipline.** Fixture cases are tagged `[krate-demo][fixture]` plus the topic tag the task names; shared
   cases `[presentation][vst3]`. Never `[long]`. A case that needs a real product bundle is hidden
   (`[.][krate-demo-profundum]`); the timing case carries `[performance]`. A multi-case run goes through
   `node tools/run-gate.js`; the only direct run is one case by name:
   `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe "<CaseName>"` (or `shared_tests.exe`). Never a
   bit-exact digest over float samples.
9. **ODR.** Before writing any new class, struct, enum, alias or free-function name, run
   `grep -rnw "<Name>" dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp` (excluding
   `node_modules`). Plan §12 and T001's record hold the empty results for every planned name; a name not in T001's
   record is searched first and the result goes in the task's notes.
10. **Namespaces.** The contract lives in `Krate::Plugins::Presentation` (`plugins/shared/src/presentation/presentation_contract.h:18`).
    Plan §3.2's code blocks write `Krate::Presentation`; that is a slip: all new shared code goes in
    `Krate::Plugins::Presentation`, the codec in `Krate::Plugins::Presentation::Wire`. Fixture code goes in
    `Krate::DemoFixture` (0 hits, T001), fixture test support in `Krate::DemoFixture::Test`.
11. **The demo-file format does not exist yet** (Phase 7): no task touches `FORMAT.md` or a demo-file example
    (spec "Contracts").

### Lanes (referenced by every task)

- **Native lane** (the workflow's gate agent runs it after each group; plan §8 "Gate lanes"): `node tools/header-consumers.js
  --tag '[krate-demo-gate]'`; one capped build of every native and test target; `node tools/check-build-warnings.js`;
  `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' <test exes>`;
  plugin lints (this phase touches `plugins/shared`); at the close `node tools/lint-odr.js` and
  `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo` / `-Target shared` with
  `-BuildDir build/windows-ninja -Jobs 4` (the tidy run reconfigures `build/windows-ninja` first when its compile
  database lacks the fixture, plan R11).
- **Single-task native check** (sequential tasks only): one capped build of the task's own target to
  `F:/tmp/gate/krate-demo-phase3-<task>-build.log`, then `node tools/check-build-warnings.js` on it, then the task's own
  cases by name.
- **Node lane** (each task that writes `.mjs` / JSON runs it itself): `node --check <file>` for every `.mjs` written;
  `npm ci --prefix apps/krate-demo/contracts` once if `node_modules` is missing; then the task's `node --test <files>`
  command; read the `# pass` / `# fail` lines.
- **Tooling lane** (the workflow runs it for groups that touch `tools/*.js` or `.github/`): `node --check`, each tool's
  `--self-test` or test, `npx --yes yaml@2.6.1 valid < .github/workflows/ci.yml`, `node tools/lint-serial-test-runs.js`,
  `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`.
- **Main-loop lanes** (never an agent): W (window, popups, capture; SC-015), T (timing; SC-008), P (Profundum not
  supported; SC-014), run in the order W, T, P between Group 12 and T132 (plan §1, §10); CI (SC-018; the user).

### Deviations from the plan's text, with reasons (binding on every task)

- **Evaluation layout (DS1, plan §1 stage 2 before stages 3 and 4).** The evaluation runs before the codec, the
  provider and both adapters exist, so the three candidates share one minimal, evaluation-only responder
  (`fixture_candidate_responder.{h,cpp}`, T005) that answers the eleven names with minimal documents. Candidate (a)'s
  forwarding code lives in `fixture_candidate_a.{h,cpp}`, (b) in `fixture_candidate_message.{h,cpp}`, (c) in
  `fixture_candidate_view.{h,cpp}`, each reached through a one-line hook that the scaffold (T003) writes into
  `FixtureController` / `FixtureEditor`, so T010 to T012 are file-disjoint. (b) and (c) are copied and deleted in T020
  (FR-106); (a) and the responder are deleted in T070, once the controller forwards to the shared adapter (T061).
- **Case file of the transport checks.** The candidate (a) case is written as `KrateDemoFixture_TransportCandidateA` in
  `tests/fixture_candidate_a_test.cpp`; T070 renames it to `KrateDemoFixture_TransportChecks` and the file to
  `tests/fixture_transport_checks_test.cpp` (plan §3.5 keeps the case; the plan's file `fixture_transport_test.cpp`
  holds FR-089 and FR-056, written in parallel by T041).
- **`fixture_view_host.h` (new, T003).** The provider applies changes through an abstract `FixtureViewHost` that the
  controller implements over its views, so the provider (T060) and the controller (T061) can be written in parallel.
- **`fixture_test_access.cpp` (new, T004).** The test-only definition of `FixtureTestAccess` (plan §3.3 "Seams compiled
  for tests only") gets its own file.
- **Invalid wire fixtures' Ajv check** goes in a new `apps/krate-demo/contracts/presentation/invalid-fixtures.test.mjs`
  (T031), so Phase 2's `presentation-wire.test.mjs` is edited only once, in T122.
- **P3 entries.** Measuring tasks write their numbers under `specs/krate-demo/probes/records/P3-NN/`; the entries in
  `results.md` are written by T020 (`P3-01`), T112 (all other P3 entries) and later only filled by the lanes and T132.

---

## Dependency overview

```
G1  (seq)  T001 ODR + listing script + listing 1 · T002 shared library scaffold · T003 fixture scaffold + phase tree
           T004 fixture test scaffold · T005 evaluation responder · T006 reach tools · T007 tidy/cpu/popup tools
           T008 audio-thread lint check (PD5: unchanged lint)
G2  [P]    T010 candidate (a) · T011 candidate (b) · T012 candidate (c)                     (transport evaluation)
G3  (seq)  T020 P3-01, copy + delete (b)/(c), hooks out          (STOP if (a) is refuted: DS1)
G4  [P]    T030 shared [presentation][vst3] cases · T031 invalid wire fixtures · T032..T041 fixture cases (red)
           T042 fixture-isolation.test.mjs
G5  [P]    T050 codec · T051 response stream + IID derivation · T052 processor · T053 tracker + snapshot
           T054 dispatcher · T055 UI-thread check, seams, tracked mutex, live objects · T056 overlays · T057 test support
G6  [P]    T060 provider · T061 controller · T062 editor · T063 probe popups · T064 controller adapter · T065 host adapter
G7  (seq)  T070 one transport: delete candidate (a) + responder, TransportChecks
G8  (seq)  T080 spike checks + driver methods · T081 spike presentation RPC
G9  (seq)  T090 SC-019 headless spike run (P3-11 headless) · T091 SC-007 ASan run (P3-03)
G10 [P]    T100 lane-w-window.mjs · T101 lane-t-timing.mjs · T102 lane-p-profundum.mjs · T103 lanes.md
G11 (seq)  T110 checkers' new roots · T111 check-records P3 rules · T112 P3 entries in results.md
G12 (seq)  T120 v0-remnant check · T121 C++ v1 identity · T122 wire schemas v1 · T123 presentation-api.md v1 (drafts)
           ── main loop: lanes W, T, P (alone, in that order); FR-066 stop on a refutation ──
G13 (seq)  T130 ci.yml · T131 integration close, PENDING-CI, lanes.md · T132 9b freeze + lock (last build task)
```

---

## G1 — Foundation (sequential)

### T001 — ODR record, system-location listing script, SC-001 listing 1

**Files:** `specs/krate-demo-phase3/evidence/records/odr-search.md` (new), `specs/krate-demo-phase3/evidence/system-listing.mjs`
(new), `specs/krate-demo-phase3/evidence/records/sc001-listing-1.json` (new).

**FR / SC:** FR-012, SC-001 (first of three listings). Plan §6 "Never the user's setup", §12.

**Failing check first.** `node specs/krate-demo-phase3/evidence/system-listing.mjs --out F:/tmp/krate-demo-phase3/x.json`
fails (file does not exist). Record the line in notes.

**Implement.**
1. ODR search (rule 9) at HEAD (`git rev-parse HEAD`) for every name of plan §12 and these additions: `FixtureViewHost`,
   `FixtureViewState`, `FixtureCandidateResponder`, `FixtureSession`, `FixtureRecordingReceiver`, `FixtureBundleLocation`,
   `FixtureIssuerResult`, `FixtureIssuerOptions`, `FixtureTransportReply`, `FixtureQueuedOperation`, `FixtureSnapshotData`,
   `FixtureLockStats`, `FixtureLiveKind`, `Ds7Mode`, `DemoFixture`, `PresentationHostEventReceiver`, `Decoded`,
   `encodePresentationRequest`, `decodeActionRequest`, `invokePresentationOperation`, `setPresentationEventReceiver`,
   `presentationIidLongs`, `kMaxRequestBytes`. Expected: 0 hits each (checked 2026-12-15 for the first fifteen
   additions; `Decoded` may hit an unrelated identifier: quote every hit and its namespace). Write the commands and
   results to `odr-search.md`, with a section "UUIDs and class IDs" that T002, T003 and T121 append to.
2. `system-listing.mjs --out <file>`: imports `protectedRoots` and `listRoots` from
   `apps/krate-demo/probes/driver/launch-env.mjs` (:169, :186) and `compareListings` (:288); writes a recursive listing
   (path, size, mtime) of every protected root, which covers the SC-001 locations (`%LOCALAPPDATA%\Programs\Common\VST3`,
   `%CommonProgramFiles%\VST3`, `%ProgramData%\Krate Audio`, `%APPDATA%\Krate Audio`) and two more. Flag
   `--compare <a.json> <b.json>` prints `identical` or the differing paths and exits 0 only on `identical`. Reads no
   stdin; writes only the `--out` file.
3. Run it once now, before any build of this phase: `--out specs/krate-demo-phase3/evidence/records/sc001-listing-1.json`.

**Verify.** `node --check` on the script; the listing file exists and names every protected root; `--compare` of the
file with itself prints `identical`.

**Lane.** Node lane (this task only).

### T002 — `krate_presentation_vst3` scaffold: CMake, frozen headers, stub bodies, contract additions

**Files:**
- `plugins/shared/CMakeLists.txt` (edit), `plugins/shared/tests/CMakeLists.txt` (edit)
- `plugins/shared/src/presentation/presentation_contract.h` (edit: two additions only)
- new: `plugins/shared/src/presentation/presentation_wire_codec.{h,cpp}`,
  `plugins/shared/src/presentation/vst3/presentation_transport.{h,cpp}`,
  `plugins/shared/src/presentation/vst3/presentation_controller_adapter.{h,cpp}`,
  `plugins/shared/src/presentation/vst3/presentation_host_adapter.{h,cpp}`,
  `plugins/shared/src/presentation/vst3/presentation_response_stream.{h,cpp}`,
  `plugins/shared/tests/test_presentation_vst3.cpp` (placeholder), `plugins/shared/tests/presentation_wire_codec_isolation.cpp`
- `specs/krate-demo-phase3/evidence/records/odr-search.md` (append)

**FR / SC:** FR-020, FR-024, FR-026 (declarations), FR-021 (bound constant), SC-011 (isolation TU). Plan §3.2 (binding:
CMake block, every signature block), §7.2 last paragraph, PD3, PD4.

**Failing check first.** `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target krate_presentation_vst3 -- -m:2 /nr:false`
reports the target unknown (do not configure anything for this; the phase tree does not exist until T003). Record it.

**Implement.**
1. `plugins/shared/CMakeLists.txt`: plan §3.2's `add_library(krate_presentation_vst3 STATIC ...)` block, verbatim, after
   the `KratePluginsShared` definition (:26). Not part of `KratePluginsShared`; linked by no product plugin.
2. `plugins/shared/tests/CMakeLists.txt`: add `test_presentation_vst3.cpp   # Krate Demo Phase 3: the VST3 transport and codec`
   after `test_presentation_contract.cpp` (:40); add `krate_presentation_vst3` to `target_link_libraries(shared_tests ...)`
   (:63); add an OBJECT library `presentation_wire_codec_isolation` built from `presentation_wire_codec_isolation.cpp`
   exactly like `presentation_contract_isolation` (:121-131: one include directory `${CMAKE_CURRENT_SOURCE_DIR}/../src`,
   C++20, the same warning flags, no link) plus `add_dependencies(shared_tests presentation_wire_codec_isolation)`.
3. `presentation_contract.h`, two additions, nothing else (the freeze edits are T121's):
   - after `kPresentationInterfaceUuid` (:26-27): a comment "Event receiver of the VST3 transport
     (IPresentationEventReceiver). Fixed for API major 1; changes with the major exactly as kPresentationInterfaceUuid
     (DS10)." and `inline constexpr std::array<std::uint8_t, 16> kPresentationEventReceiverUuid = {...};` with 16 bytes
     from `node -e "console.log([...require('crypto').randomBytes(16)].map(b=>'0x'+b.toString(16).padStart(2,'0')).join(', '))"`,
     generated once and appended to `odr-search.md` "UUIDs and class IDs";
   - in `namespace PresentationLimits` (:215-240): `inline constexpr std::size_t kMaxRequestBytes = 1048576;   // P3-01: transport request bound; derivation in presentation-api.md "VST3 transport"`.
4. `presentation_wire_codec.h`: plan §3.2's codec block in namespace `Krate::Plugins::Presentation::Wire`, complete:
   `Decoded<T>`; the seven request encoders and seven request decoders as listed; one `encodePresentationResponse`
   overload and one `decode<Name>Response` per response type of `presentation_contract.h:411-431`
   (`NegotiateResponse`, `CapabilitiesResponse`, `LifecycleResponse`, `SchemaResponse`, `StateResponse`,
   `OperationStatusResponse`, `CancelResponse`, `ActionResponse`, `StateChangeResponse`); `encodePresentationEvent` /
   `decodePresentationEvent`; `encodePresentationError` (the `errorResponseV1` document; until T121 the major is
   `kApiVersion.major`). Includes only `presentation_contract.h` and std headers (SC-011). Every function
   `[[nodiscard]]`; decoders `noexcept`.
5. `vst3/presentation_transport.h`: plan §3.2's transport block in `Krate::Plugins::Presentation`: both interfaces with
   their comments, `DECLARE_CLASS_IID` for each, and the two `constexpr` helpers declared and defined in the header with
   a stub body returning `{}` (`// T002 stub: replaced by T051`). The IID literals follow PD4 (bytes read big-endian in
   groups of four): for `IPresentationTransport` from the current `kPresentationInterfaceUuid`
   (`0xadf862a8, 0xf90a001f, 0x1fab8047, 0x9edf6357`; T121 rewrites them with the v1 UUID), for
   `IPresentationEventReceiver` from the bytes generated in step 3. `presentation_transport.cpp`: the two
   `DEF_CLASS_IID` lines (`pluginterfaces/base/funknown.h:77`).
6. `vst3/presentation_controller_adapter.h`, `vst3/presentation_host_adapter.h`, `vst3/presentation_response_stream.h`:
   plan §3.2's blocks, complete (the host adapter's "... the other ten operations, same shape" written out:
   `negotiatePresentationVersion`, `getPresentationCapabilities`, `getLifecycleStatus`, `getPresentationSchema`,
   `getPresentationState`, `performPresentationAction`, `setPresentationState`, `getOperationStatus`,
   `cancelOperation`, `clearAllHighlights`, `resetPresentationState`). Private members may be declared as each
   implementation task needs; the public declarations written here are frozen (T064, T065, T051 may add private
   members only). The host adapter's internal receiver class is `PresentationHostEventReceiver` (declared in the
   `.cpp` by T065, not here).
7. Stub `.cpp` bodies (each line `// T002 stub: replaced by T0NN`): every encoder returns `{}`; every decoder returns
   `Decoded<T>{std::nullopt, PresentationError{...InvalidActionArguments...}}`; adapters return `kNotImplemented`,
   `supported()` returns `false`, `HostResult` carries `failure = HostCallError::TransportFailed`; the response stream's
   `write` returns `kResultFalse` and touches nothing (no allocation, so the audio lint sees no hit).
8. `test_presentation_vst3.cpp`: a file comment and `#include "presentation/vst3/presentation_transport.h"`, no case.
   `presentation_wire_codec_isolation.cpp`: `#include "presentation/presentation_wire_codec.h"` and one function
   `void presentationWireCodecIsolationProbe() {}` (ODR: search the name first).

**Verify (single-task native check, in the main tree, because the phase tree does not exist yet).** Build
`shared_tests` in `build/windows-x64-release` (capped; it installs nothing), `check-build-warnings` exits 0, then
`node tools/run-gate.js --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests`
prints `GATE GREEN` (the Phase 2 cases still pass with the two additions). Then
`node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` still passes (the wire test reads the header).
`grep -nE "pluginterfaces/|public.sdk/|vstgui|nlohmann" plugins/shared/src/presentation/presentation_contract.h plugins/shared/src/presentation/presentation_wire_codec.h`
returns 0 lines (SC-011).

### T003 — Fixture plugin scaffold, root option, phase tree, SC-001 listing 2

**Files:** `CMakeLists.txt` (edit), new under `apps/krate-demo/fixture-plugin/`: `CMakeLists.txt`, `resources/editor.uidesc`,
`src/fixture_ids.h`, `src/fixture_entry.cpp`, `src/fixture_view_host.h`, and `.h` + `.cpp` for `fixture_processor`,
`fixture_controller`, `fixture_editor`, `fixture_provider`, `fixture_ui_dispatcher`, `fixture_operation_tracker`,
`fixture_snapshot`, `fixture_overlays`, `fixture_ui_thread_check`, `fixture_test_seams`, `fixture_live_objects`,
`fixture_probe_popups`, `fixture_candidate_responder`, `fixture_candidate_a`, `fixture_candidate_message`,
`fixture_candidate_view`; `specs/krate-demo-phase3/evidence/records/odr-search.md` (append),
`specs/krate-demo-phase3/evidence/records/sc001-listing-2.json` (new).

**FR / SC:** FR-001 to FR-005 (structure), FR-010, FR-011, FR-103 (targets), DS3, DS5, DS6, DS13; SC-020 (definition
placement). Plan §3.1, §3.3 (CMake block and Sources table, binding), §3.4.

**Failing check first.** Configure the phase tree (rule 7's PD1 command) before any edit: it succeeds, and
`--target KrateDemoFixture` then fails as an unknown target. Record it.

**Implement.**
1. Root `CMakeLists.txt`: plan §3.1's block, verbatim, directly before the probes block (`option(VSTWORK_BUILD_KRATE_DEMO_PROBES`, :1249).
2. `apps/krate-demo/fixture-plugin/CMakeLists.txt`: plan §3.3's CMake block, verbatim, with these source-list additions:
   `src/fixture_candidate_responder.cpp src/fixture_candidate_a.cpp src/fixture_candidate_message.cpp src/fixture_candidate_view.cpp`
   appended to `_fixture_core_sources` with the comment `# transport evaluation (P3-01); (b)/(c) removed by T020, (a) and the responder by T070`.
   Plus `add_subdirectory(tests)` stays last (T004 writes it). No `install(`, `POST_BUILD`, `add_custom_command`,
   `krate_plugin_install_` (FR-002); the `FATAL_ERROR` guard first. `KRATE_DEMO_FIXTURE_PROBE_POPUPS` appears only on
   `krate_demo_fixture_probe_core` (SC-020).
3. `fixture_ids.h`: class IDs for both variants (four FUIDs: processor and controller per variant, each from
   `node -e "console.log(require('crypto').randomBytes(16).toString('hex'))"`, appended to `odr-search.md`), names
   "KrateDemoFixture" / "KrateDemoFixtureProbe" under `#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS`, `kGainId = 0`,
   `kBypassId = 1`, `inline constexpr std::int64_t kFixtureSchemaRevision = 1;`. `fixture_entry.cpp`: complete factory
   (`BEGIN_FACTORY_DEF` ... both classes, `kVstAudioEffectClass` with category `Fx`, version "0.1.0").
4. `fixture_view_host.h` (frozen): `struct FixtureViewState { std::string selectedTab; bool editorOpen = false; bool
   controlsPageVisible = false; bool modePopupOpen = false; std::vector<std::string> highlighted; bool tooltipShown =
   false; double gainSliderValue = 0.0; bool probeNativePopupOpen = false; bool probeGenericPopupOpen = false; };` and
   `class FixtureViewHost` with pure virtual `noexcept` methods `bool viewsExist() const`, `void selectTab(std::string_view tabId)`,
   `void openModePopup()`, `void closeModePopup()`, `void showHighlight(std::string_view elementId, std::string_view style)`,
   `void clearHighlight(std::string_view elementId)`, `void showTooltip()`, `void hideTooltip()`,
   `bool openProbePopup(std::string_view elementId)` (returns false in the standard build; may block inside `popup()` in the
   probe build), `void closeProbePopup(std::string_view elementId)`, `FixtureViewState readViews() const`; protected
   non-virtual destructor.
5. Frozen public declarations (the implementation tasks may add private members and private helpers to their own
   files only; the names below never change):
   - `fixture_processor.h`: `class FixtureProcessor : public Steinberg::Vst::AudioEffect` with `static Steinberg::FUnknown* createInstance(void*)`,
     `initialize`, `setBusArrangements`, `setupProcessing`, `setActive`, `process`, `getState`, `setState` overrides;
     private `std::atomic<float> appliedGain_{1.0f}`, `std::atomic<std::uint64_t> processCalls_{0}`,
     `float gain_ = 1.0f`, `bool bypass_ = false`; `friend struct FixtureTestAccess;`. Includes no presentation header
     and no `<mutex>` (FR-003).
   - `fixture_controller.h`: `struct FixtureAdapterHolder { Krate::Plugins::Presentation::PresentationControllerAdapter adapter;
     FixtureLiveToken<FixtureLiveKind::EventBridge> live; explicit FixtureAdapterHolder(IPresentationProvider& p) noexcept : adapter(p) {} };`
     and `class FixtureController : public Steinberg::Vst::EditControllerEx1, public Krate::Plugins::Presentation::IPresentationTransport,
     public VSTGUI::VST3EditorDelegate, private FixtureViewHost` with `DEFINE_INTERFACES DEF_INTERFACE(Krate::Plugins::Presentation::IPresentationTransport)
     END_DEFINE_INTERFACES(EditControllerEx1) DELEGATE_REFCOUNT(EditControllerEx1)` (as `plugins/vorago/src/controller/controller.h:110-114`);
     public `static Steinberg::FUnknown* createInstance(void*)`, `initialize`, `terminate`, `setComponentState`,
     `createView`, `createCustomView`, `didOpen`, `willClose`, `notify` (candidate (b) hook), `invokePresentationOperation`,
     `setPresentationEventReceiver`, `void onUiTick() noexcept`, `std::thread::id uiThread() const noexcept`;
     private `std::thread::id uiThread_`, `std::string uidescPath_ = "editor.uidesc"`, `std::unordered_map<std::string, VSTGUI::CView*> views_`,
     `VSTGUI::VST3Editor* editor_ = nullptr`, `FixtureUiThreadCheck uiCheck_`, `std::unique_ptr<FixtureProvider> provider_`,
     `std::unique_ptr<FixtureAdapterHolder> adapterHolder_`, `FixtureLiveToken<FixtureLiveKind::Transport> live_`, and
     the evaluation members `std::unique_ptr<FixtureCandidateResponder> candidateResponder_` and
     `Steinberg::IPtr<Steinberg::FUnknown> candidateReceiver_` (`// transport evaluation; removed by T070`);
     `friend struct FixtureTestAccess;`.
   - `fixture_editor.h`: `class FixtureEditor : public Krate::Plugins::KrateVST3Editor` with constructor
     `(Steinberg::Vst::EditController*, VSTGUI::UTF8StringPtr templateName, VSTGUI::UTF8StringPtr uidescPath)`, the
     `open` and `close` overrides of `VSTGUI::VST3Editor` (copy their exact signatures from
     `extern/vst3sdk/vstgui4/vstgui/plugin-bindings/vst3editor.h`), a `queryInterface` override (candidate (c) hook,
     removed by T020), private `VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_`,
     `Steinberg::IPtr<Steinberg::FUnknown> candidateViewTransport_` (removed by T020).
   - `fixture_provider.h`: `class FixtureProvider final : public Krate::Plugins::Presentation::IPresentationProvider`
     with constructor `(FixtureViewHost& views, std::thread::id uiThread) noexcept`, the 13 overrides of
     `presentation_contract.h:449-477` each `noexcept override` with the header's `// Thread:` comment copied above it,
     and `void onUiTick() noexcept`, `void onEditorOpened() noexcept`, `void onEditorClosing() noexcept`,
     `void shutdown() noexcept`; private members `FixtureTestSeams seams_`, `FixtureUiDispatcher dispatcher_`,
     `FixtureOperationTracker tracker_`, `FixturePresentationSnapshot snapshot_`, `std::thread::id lastDrainThread_`,
     `int inDrain_ = 0`, `FixtureLiveToken<FixtureLiveKind::Provider> live_`; `friend struct FixtureTestAccess;`.
   - `fixture_ui_dispatcher.h`: `struct FixtureQueuedOperation { OperationId id; PresentationOperation operation;
     std::variant<ActionRequest, StateChangeRequest, OperationOptions> request; std::chrono::steady_clock::time_point
     enqueued; std::chrono::steady_clock::time_point deadline; bool cancelled = false; };` and `class FixtureUiDispatcher`
     with `static constexpr std::size_t kCapacity = 512;`, `enum class PushResult : std::uint8_t { Queued, Full };`,
     `PushResult push(FixtureQueuedOperation&&) noexcept`, `bool markCancelled(OperationId) noexcept`,
     `std::vector<FixtureQueuedOperation> takeAll() noexcept` (UI thread), `std::size_t size() const noexcept`,
     `FixtureTrackedMutex& mutexForTests() noexcept`; private `FixtureLiveToken<FixtureLiveKind::Dispatcher> live_`.
   - `fixture_operation_tracker.h`: `class FixtureOperationTracker` with `std::optional<OperationId> begin(OperationKind,
     OperationStatus initial) noexcept` (nullopt at 256 non-terminal), `void setStatus(OperationId, OperationStatus,
     std::optional<PresentationError>) noexcept`, `std::optional<OperationRecord> find(OperationId) const noexcept`,
     `std::size_t nonTerminalCount() const noexcept`, `std::vector<OperationId> nonTerminalIds() const noexcept`.
   - `fixture_snapshot.h`: `struct FixtureSnapshotData { PresentationState state; bool editorOpen = false; };` and
     `class FixturePresentationSnapshot` with `std::shared_ptr<const FixtureSnapshotData> current() const noexcept`,
     `void publish(FixtureSnapshotData) noexcept`, `FixtureTrackedMutex& mutexForTests() noexcept`.
   - `fixture_ui_thread_check.h`: `class FixtureUiThreadCheck` with `explicit FixtureUiThreadCheck(std::thread::id ui = {}) noexcept`,
     `void setUiThread(std::thread::id) noexcept`, `void checkMutation(const char* site) const noexcept`,
     `static std::uint64_t violations() noexcept`, `static std::uint64_t checkedMutations() noexcept`.
   - `fixture_test_seams.h`: `enum class DrainTrigger : std::uint8_t { Timer, Explicit };`, `struct FixtureTestSeams
     { std::function<std::chrono::steady_clock::time_point()> clock; DrainTrigger drain = DrainTrigger::Timer;
     std::chrono::milliseconds applyDelay{0}; std::optional<std::string> failApplyOn; std::function<void()> onApply; };`,
     `struct FixtureLockStats { std::uint64_t audioAcquisitions = 0; std::uint64_t otherAcquisitions = 0; };`,
     `class FixtureTrackedMutex` (`lock`, `unlock`, `try_lock`, `FixtureLockStats stats() const noexcept`),
     `class FixtureLockProbe` (`static void setAudioThread(std::thread::id) noexcept`, `static void clear() noexcept`),
     `class ScopedExpectedUiThreadViolation` (DS7), and `struct FixtureTestAccess;` (declared only; defined in
     `tests/fixture_test_access.cpp`).
   - `fixture_live_objects.h`: `enum class FixtureLiveKind : std::uint8_t { Provider, Dispatcher, OverlayPopup,
     HighlightOverlay, TooltipView, Transport, EventBridge, Count };`, `struct FixtureLiveObjects { static int
     count(FixtureLiveKind) noexcept; };`, `template <FixtureLiveKind K> class FixtureLiveToken` (constructor, copy
     constructor and destructor declared; the `.cpp` defines the counters).
   - `fixture_overlays.h`: plan §3.3's four classes (`FixtureOverlayPopup : CViewContainer` with constructor
     `(const VSTGUI::CRect&, std::vector<std::string> options, std::function<void(int)> onPick)` and
     `static int optionMenuInstances() noexcept`; `FixtureHighlightOverlay : CView` `(const CRect&, std::string style)`;
     `FixtureTooltipView : CView` `(const CRect&, std::string text)`; `FixtureTabPage : CViewContainer` `(const CRect&)`),
     each popup / highlight / tooltip with its `FixtureLiveToken` member.
   - `fixture_probe_popups.h`: `class FixtureProbePopups` with `static bool openNative(VSTGUI::CFrame*, const VSTGUI::CRect& anchor) noexcept`,
     `static bool openGeneric(VSTGUI::CFrame*, const VSTGUI::CRect& anchor) noexcept`,
     `static void showPlatformTooltip(VSTGUI::CFrame*, const VSTGUI::CRect&, const char* utf8) noexcept`,
     `static void hidePlatformTooltip(VSTGUI::CFrame*) noexcept` (compiled into the probe core only).
   - Evaluation hooks (removed later): `fixture_candidate_responder.h` (T005 writes the class; here a declaration-only
     header with the class name and the public surface listed in T005); `fixture_candidate_a.h`:
     `Steinberg::tresult fixtureCandidateAInvoke(FixtureCandidateResponder&, const Steinberg::char8* name, const Steinberg::char8* request, Steinberg::int32 bytes, Steinberg::IBStream* response) noexcept;`
     `Steinberg::tresult fixtureCandidateASetReceiver(FixtureCandidateResponder&, Steinberg::IPtr<Steinberg::FUnknown>& slot, Steinberg::FUnknown* receiver) noexcept;`;
     `fixture_candidate_message.h`: `Steinberg::tresult fixtureCandidateBNotify(Steinberg::Vst::ComponentBase& self, FixtureCandidateResponder&, Steinberg::Vst::IMessage*) noexcept;`;
     `fixture_candidate_view.h`: `Steinberg::tresult fixtureCandidateCQueryInterface(FixtureCandidateResponder*, Steinberg::IPtr<Steinberg::FUnknown>& cache, const Steinberg::TUID iid, void** obj) noexcept;`.
6. Scaffold bodies (each with `// T003 scaffold: replaced by T0NN`), enough for the evaluation in Group 2:
   - processor: valid `AudioEffect`, one stereo input and output bus, `process` copies input to output, state empty;
   - controller: `initialize` calls the base, registers `gain` (`RangeParameter` 0..1, default 1, plain = normalized)
     and `bypass` (toggle), records `uiThread_ = std::this_thread::get_id()`, `uiCheck_.setUiThread(uiThread_)`, creates
     `candidateResponder_`; `terminate` destroys it and calls the base; `createView("editor")` returns
     `new FixtureEditor(this, "editor", uidescPath_.c_str())`; `createCustomView` returns `nullptr`; `didOpen` /
     `willClose` call `candidateResponder_->setEditorOpen(true/false)`; `onUiTick` calls
     `candidateResponder_->drainOnUiThread()`; `invokePresentationOperation` and `setPresentationEventReceiver` forward
     to `fixtureCandidateAInvoke` / `fixtureCandidateASetReceiver`; `notify` forwards to `fixtureCandidateBNotify` and
     falls back to the base on `kResultFalse`; the `FixtureViewHost` methods are empty / return defaults;
   - editor: `open` calls the base, then (when the seams say `Timer`, i.e. always in the scaffold) creates a 10 ms
     `CVSTGUITimer` on the calling thread whose callback calls `controller->onUiTick()` (`cvstguitimer.h:53-58`); `close`
     stops and releases the timer, then calls the base; `queryInterface` tries `fixtureCandidateCQueryInterface` first;
   - candidate hook functions and every other class: compiling stubs returning `kNotImplemented`, `false`, empty values;
     `FixtureTrackedMutex` already a working wrapper around `std::mutex` (the dispatcher and snapshot need a lock that
     works in the evaluation); live-object counters already working.
7. `resources/editor.uidesc`, a new file written whole (no XSLT: plan §3.3 "Editor"): one template `editor`, 600 x 400,
   custom views by `custom-view-name` `main.controls_tab`, `main.about_tab`, `fixture.pages`, and on the controls page
   `controls.gain_control` (`control-tag` bound to `kGainId`) and `controls.mode_popup`; in the probe build the two
   probe buttons are created by `createCustomView` (T061) from two further custom-view names `probe.native_popup` and
   `probe.generic_popup`, placed in the uidesc and ignored (`nullptr`) in the standard build. No `VersionLabel`, update
   banner or zoom view (FR-010).
8. Configure the phase tree once (rule 7), build `KrateDemoFixture` capped, `check-build-warnings` exits 0. Then run
   `node specs/krate-demo-phase3/evidence/system-listing.mjs --out specs/krate-demo-phase3/evidence/records/sc001-listing-2.json`
   and `--compare` it with `sc001-listing-1.json`: `identical` (SC-001, "after the build").

**Verify.** The build above; `ls build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3` exists; nothing was
written to the system VST3 folders (the compare). `grep -n KRATE_DEMO_FIXTURE_PROBE_POPUPS apps/krate-demo/fixture-plugin/CMakeLists.txt`
shows only `krate_demo_fixture_probe_core` lines (SC-020).

### T004 — Fixture test scaffold: test CMake, main, support and access declarations, placeholders

**Files:** new under `apps/krate-demo/fixture-plugin/tests/`: `CMakeLists.txt`, `fixture_test_main.cpp`,
`fixture_test_support.{h,cpp}`, `fixture_test_access.cpp`, and placeholders `fixture_bundle_test.cpp`,
`fixture_schema_test.cpp`, `fixture_state_test.cpp`, `fixture_events_test.cpp`, `fixture_errors_test.cpp`,
`fixture_async_test.cpp`, `fixture_threads_test.cpp`, `fixture_lifecycle_test.cpp`, `fixture_timer_test.cpp`,
`fixture_popup_test.cpp`, `fixture_timing_test.cpp`, `fixture_transport_test.cpp`, `fixture_candidate_a_test.cpp`,
`fixture_candidate_b_test.cpp`, `fixture_candidate_c_test.cpp`.

**FR / SC:** FR-006, FR-008, SC-002 (NoAssertions in `main`). Plan §7 (main, CMake, "Shared test support"), PD7.

**Failing check first.** `--target krate_demo_fixture_tests` is unknown in the phase tree. Record it.

**Implement.**
1. `tests/CMakeLists.txt` (plan §7 "tests/CMakeLists.txt", binding): `add_executable(krate_demo_fixture_tests ...)` with
   every file above plus `${SDK_ROOT}`'s `public.sdk/source/vst/hosting/module_win32.cpp` (as the spike does,
   `apps/krate-demo/probes/host-spike/CMakeLists.txt:6-13`); links `krate_demo_fixture_core sdk_hosting Catch2::Catch2
   test_helpers nlohmann_json::nlohmann_json`; compile definitions
   `KRATE_DEMO_FIXTURE_UIDESC="${CMAKE_CURRENT_SOURCE_DIR}/../resources/editor.uidesc"`,
   `KRATE_DEMO_FIXTURE_CONFIG="$<CONFIG>"`, `KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR="$<TARGET_FILE_DIR:KrateDemoFixture>/../../.."`
   (PD7) and `KRATE_DEMO_REPO_ROOT="${CMAKE_SOURCE_DIR}"`; `add_dependencies(krate_demo_fixture_tests KrateDemoFixture)`;
   `krate_plugin_set_warnings(krate_demo_fixture_tests)`; `catch_discover_tests(krate_demo_fixture_tests REPORTER console)`.
   No allocation-override TU.
2. `fixture_test_main.cpp`: plan §7.1's main, verbatim in substance (`Catch::Session`, `WarnAbout::NoAssertions` or-ed
   after `applyCommandLine`, `enableFTZDAZ()`, `Krate::DSP::pinSimdDispatchForTests()`, `void* moduleHandle = nullptr;`
   as `plugins/shared/tests/test_main.cpp`).
3. `fixture_test_support.h` (frozen; namespace `Krate::DemoFixture::Test`):
   - PD7: `struct FixtureBundleLocation { std::filesystem::path path; std::string refusal; };`,
     `FixtureBundleLocation findFixtureBundle(std::string_view bundleName);`,
     `FixtureBundleLocation checkBundlePath(const std::filesystem::path& candidate, const std::filesystem::path& allowedRoot);`
     (refusal text non-empty when refused; prints `FIXTURE-BUNDLE <canonical path>` on success);
   - `class FixtureRecordingReceiver final : public Krate::Plugins::Presentation::IPresentationEventReceiver` (hand-written
     refcount; records each document, its `std::thread::id` and the decoded event; `std::function<void(std::string_view)> onEvent`
     for the re-entry case);
   - `struct FixtureTransportReply { Steinberg::tresult result; std::string document; };`
   - `class FixtureSession` (DS5): constructor creates `FixtureProcessor` and `FixtureController` from the core on the
     calling thread (the UI thread), sets the uidesc path to `KRATE_DEMO_FIXTURE_UIDESC`, sets
     `DrainTrigger::Explicit` unless constructed with `FixtureSession(Drain::Timer)`, calls `initialize`, holds a
     `ScopedSettingsDirRedirect`; destructor closes the editor and calls `terminate`. Members:
     `controller()`, `processor()`, `openEditor()`, `closeEditor()`, `editorOpen()`, `drain()`,
     `FixtureTransportReply call(std::string_view operation, std::string_view requestJson)` (queryInterface for
     `IPresentationTransport::iid`, `invokePresentationOperation` into a `PresentationResponseStream`), the eleven typed
     calls `negotiate`, `capabilities`, `lifecycle`, `schema`, `state(StateQuery = {})`, `status(OperationId)`,
     `perform(ActionRequest)`, `setState(StateChangeRequest)`, `cancel(OperationId)`, `clearAll(OperationOptions = {})`,
     `reset(OperationOptions = {})` (encode, call, `REQUIRE` the decode succeeded), `FixtureRecordingReceiver& receiver()`
     (registered on the UI thread at construction), `OperationRecord waitTerminal(OperationId, std::chrono::seconds guard = 10s)`
     (drains until terminal; `FAIL` at the guard);
   - `enum class Ds7Mode : std::uint8_t { Default, ViolationsOnly };` and `class FixtureDs7DeltaGuard` (plan §7.1
     "Shared test support", binding);
   - `void requireStateEqualsViews(FixtureSession&);` (plan §7.1, binding);
   - `struct FixtureIssuerOptions { int operations = 1000; int maxInFlight = 64; std::chrono::seconds hangGuard{10}; };`,
     `struct FixtureIssuerResult { int completed = 0; int rejected = 0; int failed = 0; int tooManyPending = 0; };`,
     `FixtureIssuerResult runIssuerWhileDraining(FixtureSession&, FixtureIssuerOptions, std::function<void()> onEachDrain = {});`
     (FR-054 issuer protocol: a non-UI thread issues `select` alternating between the two tabs; the calling thread is the
     UI thread and drains).
4. `fixture_test_support.cpp` and `fixture_test_access.cpp`: compiling stubs (`// T004 scaffold: replaced by T057`),
   except what the evaluation (Group 2) needs, which is real now and needs neither the codec nor the response stream:
   `FixtureTestAccess::drain(FixtureController& c)` (calls `c.onUiTick()`), `FixtureTestAccess::setUidescPath`,
   `FixtureRecordingReceiver` (stores each raw document and its thread id; decoding is added by T057), and
   `FixtureSession`'s constructor, destructor, `controller()`, `processor()`, `openEditor()`, `closeEditor()`,
   `editorOpen()`, `drain()` and `receiver()`. The constructor registers the receiver through
   `setPresentationEventReceiver` and ignores the result (the scaffold answers `kNotImplemented` until T010); it sets
   `DrainTrigger::Explicit` through `FixtureTestAccess::seams` only when the controller has a provider (from T061 on;
   in the scaffold no message is pumped, so the editor's timer never fires).
   `FixtureTestAccess` is a `struct` with static members only, frozen here: `drain`, `views(FixtureController&) ->
   FixtureViewState`, `setUidescPath`, `seams(FixtureController&) -> FixtureTestSeams&`, `lastDrainThread`,
   `appliedGain(FixtureProcessor&)`, `processCalls(FixtureProcessor&)`, `uiThreadViolations()`, `checkedMutations()`,
   `mutateFromThisThread(FixtureController&)` (one view mutation on the calling thread, for the DS7 negative case),
   `snapshotLock(FixtureController&)`, `dispatcherLock(FixtureController&)` (the two `FixtureTrackedMutex&`),
   `liveObjects(FixtureLiveKind)`, `optionMenuInstances()`, `uiThread(FixtureController&)`.
5. Each placeholder test file: a file comment naming the task that fills it and `#include "fixture_test_support.h"`; no case.
6. Configure is already done (T003); build `krate_demo_fixture_tests` capped; `check-build-warnings` exits 0;
   `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe --list-tests` lists 0 cases and exits 0.

**Verify.** The build and the listing above.

### T005 — The evaluation responder (probe code for P3-01)

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_candidate_responder.{h,cpp}` (replace the T003 scaffold).

**FR / SC:** FR-013 (minimal candidates: "enough for negotiate, get_lifecycle_status and perform select"), FR-014.
Plan §1 stage 2, §3.5.

**Question.** The responder is not a candidate; it is the common minimal plugin behind (a), (b) and (c), so the eight
FR-014 checks measure the transports and nothing else. Its behaviour is proved by the candidate cases of T010 to T012.

**Implement** (`class FixtureCandidateResponder`, public surface frozen for T010 to T012):
- `explicit FixtureCandidateResponder(std::thread::id uiThread)`;
- `std::string respond(std::string_view operationName, std::string_view requestJson) noexcept` (any non-audio thread):
  for the eleven wire names of `WireNameTable<PresentationOperation>` (`presentation_contract.h:150-155`), a minimal
  JSON document built with string concatenation (no nlohmann in the core): `negotiate_presentation_version` →
  `{"apiVersion":{"major":M,"minor":m},"result":{"major":M,"minor":m}}` from `kApiVersion`; the five other
  editor-independent operations (`get_presentation_capabilities`, `get_lifecycle_status`, `get_presentation_schema`,
  `get_operation_status`, `cancel_operation`) → `{"apiVersion":...,"result":{...}}` with a minimal payload
  (`get_lifecycle_status` reports `"editorOpen":true|false`); `perform_presentation_action` with `"action":"select"`
  and an `elementId` of `main.controls_tab` / `main.about_tab` → `editor_unavailable` error document when no editor is
  open, else pushes onto a `FixtureTrackedMutex`-guarded queue and answers `{"apiVersion":...,"operationId":N,"status":"accepted"}`
  (ids strictly increasing); `get_presentation_state` → the selected tab from an atomic-published string; every other
  name → an `action_execution_failed` error document. Never blocks on the UI thread.
- `void drainOnUiThread() noexcept` (UI thread): takes the queue under the lock, applies (stores the selected tab),
  releases the lock, then for each entry calls the event-out callback with
  `{"type":"action_completed","sequence":S,"operationId":N}` and records `std::this_thread::get_id()` of the drain.
- `void setEditorOpen(bool) noexcept`, `void setEventOut(std::function<void(const std::string&)>) noexcept`,
  `std::thread::id lastDrainThread() const noexcept`, `std::uint64_t answered() const noexcept` (count of `respond` calls).
- Zero warnings; no `<mutex>` include outside the tracked mutex header; nothing here is reachable from the processor.

**Verify.** Single-task native check: build `krate_demo_fixture_tests` capped, 0 warnings. Its cases come in Group 2.

### T006 — Reach tools: `affected-tests.js`, `tidy-changed-files.js`, `header-consumers.js`

**Files:** `tools/affected-tests.js`, `tools/tidy-changed-files.js`, `tools/header-consumers.js` (edits).

**FR / SC:** FR-079, FR-080, FR-081, SC-010 (self-tests). Plan PD6, §8 rows "clang-tidy", "affected-tests", "header-consumers".

**Failing tests first.** Add the new self-test cases before changing the logic and run each `--self-test`: the new
cases fail.
- `affected-tests.js` `selfTest()` (:580): a changed `apps/krate-demo/fixture-plugin/src/fixture_provider.cpp` reaches
  `krate_demo_fixture_tests`; a changed fixture header `src/fixture_snapshot.h` does not reach any `plugins/<p>/tests`
  TU that includes a different `fixture_snapshot.h`-tailed or `controller/controller.h` path (PD6 area rule).
- `tidy-changed-files.js` `selfTest()` (:162): the two FR-080 cases of plan §8 "clang-tidy" row.
- `header-consumers.js`: a new `--self-test` on a temp tree (it has none) with FR-081's three cases: a fixture test TU is
  a consumer of a modified fixture header; a fixture test TU is a consumer of a modified
  `plugins/shared/src/presentation/` header; a `plugins/shared/tests/` TU is not a consumer of a fixture header. The
  self-test builds its tree under `os.tmpdir()`, passes it as the scan root, and removes it.

**Implement.**
- `affected-tests.js`: `SCAN_ROOTS` (:46) gains `'apps/krate-demo/fixture-plugin'`; the `area()` at :198 becomes the PD6
  rule `^(plugins\/(?!shared\/)[^/]+|apps\/krate-demo\/fixture-plugin)\/` for a non-shared area; the suite mapping maps
  `apps/krate-demo/fixture-plugin/tests/` to `krate_demo_fixture_tests`. Read :279-281 and :497-538 and apply the same
  area rule wherever `plugins/<p>/` ownership is decided, so a fixture path never reads as `shared`.
- `tidy-changed-files.js`: `SCAN_ROOTS` (:38) and `includeCandidates` (:54) gain the fixture root (an include from a
  fixture file resolves first under `apps/krate-demo/fixture-plugin/src` and `.../tests`).
- `header-consumers.js`: the git-status roots (:30) and the path filter (:45) gain `apps/krate-demo/fixture-plugin`;
  `area()` (:50) uses the PD6 rule; `exeOf` (:75-82) maps `apps/krate-demo/fixture-plugin/tests/` to
  `krate_demo_fixture_tests`; the walk root becomes injectable for the self-test. `apps/krate-demo/probes` stays outside
  all three (Phase 1 DS3).

**Verify.** `node --check` and `--self-test` of each tool exit 0; `node tools/affected-tests.js` (dry run, uncommitted
tree) names `krate_demo_fixture_tests` among the reached suites.

**Lane.** Tooling lane.

### T007 — `run-clang-tidy.ps1`, `run-cpu-tests.js`, `lint-option-menu-popup.js`

**Files:** `tools/run-clang-tidy.ps1`, `tools/run-cpu-tests.js`, `tools/lint-option-menu-popup.js` (edits).

**FR / SC:** FR-082, FR-083, FR-084, SC-010, SC-023. Plan §8 rows.

**Failing tests first.** `lint-option-menu-popup.js` `selfTest()` gains a case that writes a fixture source under a temp
copy of `apps/krate-demo/fixture-plugin/src` with `menu->popup(frame, where);` and requires a failure from the new
root; run `--self-test`: fails until the root exists.

**Implement.**
- `run-clang-tidy.ps1`: `ValidateSet` (:84) gains `"krate-demo"`; a `"krate-demo"` case adds `apps/krate-demo/fixture-plugin/src`
  and `apps/krate-demo/fixture-plugin/tests` to `$SourceDirs` and their include directories; `all` includes it; the
  output filter (:458-461) also keeps paths under `apps[/\\]krate-demo[/\\]fixture-plugin`; the help text (:26-33) lists
  it. `tools/run-clang-tidy.sh` is not touched (FR-082, SC-023).
- `run-cpu-tests.js`: `DEFAULT_TARGETS` (:65-70) gains `'krate_demo_fixture_tests'`; `SUITE_DIRS` (:106-111) gains
  `krate_demo_fixture_tests: ['apps/krate-demo/fixture-plugin/tests/']`. Then `node tools/run-cpu-tests.js --check
  --base a7bcea25 krate_demo_fixture_tests` (runs no test, :57) and quote its output.
- `lint-option-menu-popup.js` `main()` (:92-112) also scans `apps/krate-demo/fixture-plugin/src`.

**Verify.** `pwsh -NoProfile -Command "(Get-Command ./tools/run-clang-tidy.ps1).Parameters['Target'].Attributes.ValidValues"`
lists `krate-demo` (no tidy run here; the closing gate runs it). `node --check` and `--self-test` of
`lint-option-menu-popup.js`; `node tools/lint-option-menu-popup.js` exits 0 on the tree; `node --check tools/run-cpu-tests.js`.

**Lane.** Tooling lane.

### T008 — `lint-audio-thread-allocations.js`: stays unchanged (PD5)

**Files:** none edited (`tools/lint-audio-thread-allocations.js` is read and run only).

**FR / SC:** FR-085, SC-010. Plan PD5, R7.

**Ruled 2026-12-15 (spec FR-085 row):** no directory change, no baseline entry, no `rt-alloc-ok`. The
`IBStream::write` override is pre-sized through `ISizeableStream` (T051, T064), so it allocates nothing.

**Verify.** `node tools/lint-audio-thread-allocations.js --self-test` exits 0 and the lint exits 0 on the tree now and
again in the integration group after T051 and T064 land; `node tools/lint-audio-thread-allocations.js --why write`
is read to confirm no presentation function is listed as a hit; `git diff --quiet tools/lint-audio-thread-allocations.js
tools/lint-audio-thread-allocations-baseline.json` exits 0. A hit is fixed in the presentation code (rename, or no
allocation), never in the lint.

**Lane.** Tooling lane.

**Group 1 gate expectation:** everything builds with zero warnings; `krate_demo_fixture_tests` has no case yet
("no affected case"); the Phase 2 `[presentation]` cases stay green.

---

## G2 — Transport evaluation [P] (probe tasks, P3-01)

Each task writes its candidate case first (against the scaffold, where it fails: the hook returns `kNotImplemented`),
then the candidate. No task here builds (parallel group); the Group 2 gate builds and runs the three cases. Each case
is tagged `[krate-demo][fixture][transport-eval]`, holds a `FixtureDs7DeltaGuard` (mode `ViolationsOnly`: the responder
mutates no view), and prints one line per check: `P3-01-ROW {"candidate":"a|b|c","check":N,"pass":bool,"measured":"<text>"}`.
Check numbering is FR-014's. Each case is built on the `FixtureSession` members T004 made real (constructor,
`controller()`, `processor()`, `openEditor()`, `closeEditor()`, `drain()`, `receiver()`); it never uses the typed calls
or `call()` (they need the codec and `PresentationResponseStream`, stubs until T050 / T051). Each case file defines its
own `std::string`-backed `IBStream` in an anonymous namespace for the response documents and parses them with
`nlohmann::json` itself.

### T010 [P] — Candidate (a): custom interface on the edit controller

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_candidate_a.cpp`, `apps/krate-demo/fixture-plugin/tests/fixture_candidate_a_test.cpp`.

**FR / SC:** FR-013, FR-014, FR-017 (fixture half), SC-013. Plan §3.5 row (a).

**Case first:** `KrateDemoFixture_TransportCandidateA`, one `SECTION` per check:
1. `controller->queryInterface(IPresentationTransport::iid, &p)` on the `IEditController*` → `kResultOk`, non-null;
2. `negotiate_presentation_version` with `{"min":{"major":0,"minor":0},"max":{"major":9,"minor":9}}` → `kResultOk` and a
   document whose `result.major == kApiVersion.major`;
3. a plain in-process `Steinberg::Vst::EditControllerEx1` (no transport) → `queryInterface` = `kNoInterface`
   (`funknown.h:165`) and the out pointer stays null;
4. with no editor, the six editor-independent names each → `kResultOk` and a parseable document with `apiVersion`;
5. the UI thread (the test thread) blocks on a `std::latch`; a request thread calls `perform_presentation_action`
   `select main.about_tab` and `get_presentation_state`, records both results, releases the latch; pass when the
   mutating call returned `accepted`/`pending` with an id and the query returned, both while the latch was held; a 10 s
   `wait_for` hang guard fails the case (plan §3.5); then `drain()` applies it;
6. a `FixtureRecordingReceiver` registered through `setPresentationEventReceiver` on the UI thread receives
   `action_completed` for that id on the UI thread after `drain()`;
7. close the editor with an operation queued: the next request answers (no crash), a reopened editor accepts `select`
   again, ids continue;
8. a processor and the controller connected through two `Steinberg::Vst::ConnectionProxy` objects as
   `plugprovider.cpp:226-237` does: checks 1 and 2 still pass.
Each check prints its row; the case `REQUIRE`s all eight pass (DS1's assumption). Also print the controller's reference
count before the first `queryInterface` and after the last `release` (FR-017) and the thread id of every call
(`P3-01-ROW` `measured` text).

**Implement.** `fixtureCandidateAInvoke`: null name / null stream / negative length / null request with bytes > 0 →
`kInvalidArgument`; a name not equal to one of the eleven wire names → `kInvalidArgument`, stream untouched; else
`response->write(doc.data(), size, &written)` of `responder.respond(name, request)`, `kInternalError` when the write
fails. `fixtureCandidateASetReceiver`: refuses off the responder's UI thread (`kResultFalse`); queries the receiver for
`IPresentationEventReceiver::iid` (`kNoInterface` if absent), stores it in `slot`, and sets the responder's event-out to
a lambda that calls `onPresentationEventDocument` on it; `nullptr` clears.

**EXPECTED after the Group 2 gate:** green.

### T011 [P] — Candidate (b): `IMessage` / `IConnectionPoint`

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_candidate_message.cpp`, `apps/krate-demo/fixture-plugin/tests/fixture_candidate_b_test.cpp`.

**FR / SC:** FR-013, FR-014, FR-015, SC-013. Plan §3.5 row (b).

**Case first:** `KrateDemoFixture_TransportCandidateB`, the eight checks for (b) plus FR-015's three measurements:
the result of a host-side `connect` to a controller already connected to its component (expected `kResultFalse`,
`vstcomponentbase.cpp:66-77`); a message sent through a `ConnectionProxy` from a thread other than its creating thread
(expected dropped, `connectionproxy.cpp:71-79`); whether `IAttributeList::setBinary` (`ivstattributes.h:68`) carries one
whole wire document (a round trip of a 4 KiB document). Each row prints its measured result; the case `REQUIRE`s that
every row was measured and that at least one row failed (SC-013); if no row fails, the assertion message reads
"NOT A CODE DEFECT: STOP AND SURFACE (candidate (b) passed every check; DS1 needs the user)".

**Implement.** `fixtureCandidateBNotify`: handles message id `"krate.presentation"` with attributes `op` (string) and
`req` (binary); answers through `self.allocateMessage()` / `self.sendMessage()` with id `"krate.presentation.reply"` and
attribute `resp` (binary) from `responder.respond`; other ids → `kResultFalse` (the controller falls back to its base).

### T012 [P] — Candidate (c): custom interface on the plug view

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_candidate_view.cpp`, `apps/krate-demo/fixture-plugin/tests/fixture_candidate_c_test.cpp`.

**FR / SC:** FR-013, FR-014, FR-016, SC-013. Plan §3.5 row (c).

**Case first:** `KrateDemoFixture_TransportCandidateC`, the eight checks for (c) plus FR-016's measurements: each
editor-independent operation with no view (no route: recorded as failed), and the lifetime of the interface across
`removed()` (`iplugview.h:153`) and the view's release (a pointer obtained before `removed()` is used after it under
the case's own guard only if the interface object is still owned; record "owned by view: invalid after release").
Same `REQUIRE`s and STOP message as T011.

**Implement.** A file-local class `FixtureCandidateViewTransport : public IPresentationTransport` (hand-written refcount;
search the name first) forwarding to `fixtureCandidateAInvoke`-equivalent logic over the responder (copy the few lines;
the files are deleted in T020). `fixtureCandidateCQueryInterface` answers `IPresentationTransport::iid` with the cached
object (created on first query) when `responder != nullptr`, else `kNoInterface`.

**Group 2 gate expectation:** the three cases green (B and C green because they assert "measured, at least one row
failed").

---

## G3 — Evaluation record and one transport (sequential)

### T020 — `P3-01`, candidate evidence copy, delete (b) and (c)

**Files:** `specs/krate-demo/probes/results.md` (edit: append `P3-01`), new `specs/krate-demo/probes/records/P3-01/rows.jsonl`,
`specs/krate-demo/probes/records/P3-01/candidates/*` (copies), `apps/krate-demo/fixture-plugin/CMakeLists.txt`,
`apps/krate-demo/fixture-plugin/tests/CMakeLists.txt`, `apps/krate-demo/fixture-plugin/src/fixture_controller.{h,cpp}`,
`apps/krate-demo/fixture-plugin/src/fixture_editor.{h,cpp}`; deleted: `src/fixture_candidate_message.{h,cpp}`,
`src/fixture_candidate_view.{h,cpp}`, `tests/fixture_candidate_b_test.cpp`, `tests/fixture_candidate_c_test.cpp`.

**FR / SC:** FR-013, FR-014 to FR-019 (record), FR-106, SC-013, SC-022 (copy half). Plan §3.5 last paragraph.

**STOP AND SURFACE (DS1).** If any of candidate (a)'s eight rows fails, write `rows.jsonl` and the `P3-01` entry with
the measured rows, change nothing else, and return "blocked": DS1 says the plan is revised before any adapter is
written.

**Procedure.**
1. Run each case by name in the phase tree (rule 8), output to `F:/tmp/krate-demo-phase3/T020-<a|b|c>.log`; copy every
   `P3-01-ROW` line into `rows.jsonl` (one JSON object per line).
2. Copy `fixture_candidate_message.{h,cpp}`, `fixture_candidate_view.{h,cpp}`, `fixture_candidate_b_test.cpp`,
   `fixture_candidate_c_test.cpp` into `records/P3-01/candidates/` byte for byte; compute each SHA-256
   (`node -e` with `crypto.createHash('sha256')`).
3. Append `### P3-01 — VST3 transport choice and rejections (FR-013 to FR-019)` to `results.md` with the six fields of
   `results.md:3-11`: Question; Procedure (the three verbatim commands); Environment (`commit SHA:` HEAD plus "with the
   uncommitted Phase 3 tree", `module:` path / size / mtime of `krate_demo_fixture_tests.exe`, `class ID:` the fixture
   controller's 32 hex digits, `plugin version:` 0.1.0, `Windows build:` from `cmd /c ver`, `tools:` MSVC and CMake
   versions); Records (`rows.jsonl`, each copied file with its SHA-256); Result (the 24 rows, the refcounts, the threads,
   FR-015 / FR-016 / FR-017 measurements); Answer (the chosen transport (a) and each rejection with its failed check
   rows; the Profundum row of FR-017 is entry `P3-15`, filled by lane P).
4. Delete the four (b)/(c) files; remove them from both CMake lists; remove the `notify` override and the
   `candidateViewTransport_` / `queryInterface` hook from controller and editor (and the two includes).
5. Single-task native check: build `krate_demo_fixture_tests` capped, 0 warnings; `--list-tests` lists only
   `KrateDemoFixture_TransportCandidateA`; run it by name: passes.

**Verify.** `node apps/krate-demo/probes/checks/check-records.mjs` exits as it did before the edit (it still knows only
P1 ids; T111 adds P3). The SHA-256 listed for each copy equals a fresh hash of the file.

---

## G4 — Failing tests and test data [P]

Every task here writes cases against the headers frozen in T002 to T004. The cases compile. They fail by assertion
until the tasks named in each EXPECTED RED line land. No task here builds.

### T030 [P] — `shared_tests`: the `[presentation][vst3]` cases

**Files:** `plugins/shared/tests/test_presentation_vst3.cpp`.

**FR / SC:** FR-020, FR-021, FR-023, FR-024, FR-025, FR-026, FR-073, FR-104, SC-003, SC-021. Plan §7.2 (every row binding).

**Cases** (each tagged `[presentation][vst3]`), exactly plan §7.2's rows: `Presentation_CodecRoundTripsValidFixtures`
(reads `KRATE_PRESENTATION_WIRE_DIR "/fixtures/valid"`, decodes each file with the decoder its file name names,
re-encodes, compares as `nlohmann::json`; `REQUIRE(count == number of files in the directory)`),
`Presentation_CodecRejectsInvalidFixtures` (reads `fixtures/invalid/index.json` from T031), `Presentation_CodecRejectsOtherMajor`
(a response with `major = kApiVersion.major + 1`, and, when `kApiVersion.major > 0`, `major = kApiVersion.major - 1`,
each → decode error; written this way so it holds before and after T121), `Presentation_TransportIidMatchesUuid`,
`Presentation_EventReceiverIidMatchesUuid` (both print `P3-14-ROW {json}` with the 16 bytes of `iid.toTUID()`),
`Presentation_TransportOperationNames`, `Presentation_TransportArgumentFailures`, `Presentation_TransportRejectsOversize`,
`Presentation_TransportAnswersMaximalRequest`, `Presentation_TransportMalformedRequestIsDocument`,
`Presentation_HostAdapterNotSupported`, `Presentation_EventReceiverClearedNeverCalled`. The counting test provider, the
failing test `IBStream`, the plain `EditControllerEx1` and the test receivers are file-local classes in an anonymous
namespace (search their names first). Every case runs at least one assertion. Pure ASCII.

**EXPECTED RED:** the three codec cases until T050; the two IID cases until T051; the six transport cases and
`EventReceiverClearedNeverCalled` until T064 (with T051's stream); `HostAdapterNotSupported` until T065.

### T031 [P] — Invalid wire fixtures and their Ajv test

**Files:** new `apps/krate-demo/contracts/presentation/fixtures/invalid/*.json` (the fifteen files of plan §3.8),
`apps/krate-demo/contracts/presentation/fixtures/invalid/index.json`, `apps/krate-demo/contracts/presentation/invalid-fixtures.test.mjs`.

**FR / SC:** FR-025, SC-004. Plan PD8, §3.8 (file list and the three `scrollFraction` responses, binding).

**Test first:** `invalid-fixtures.test.mjs` (node:test, Ajv 8.20.0 as Phase 2's test loads it; schemas loaded by file
stem and compiled with the `$id` each file declares, so no `:v0:` / `:v1:` literal appears in the test or the index):
for every `index.json` row, the file exists, Ajv rejects it against `<stem>#/$defs/request|response`, and `codecError`
is `invalid_action_arguments` (request) or `decode` (response); every file in the directory except `index.json` has a
row. Run it before the fixtures exist: fails.

**Implement.** The fifteen documents, each one rejected shape, every bound from `PresentationLimits`
(`presentation_contract.h:215-240`); `get-presentation-state.response.scroll-overflow.json` holds the literal `1e999`
as text. Response fixtures copy `fixtures/valid/get-presentation-state.response.json` (its current `apiVersion`; T122
moves it to major 1).

**Verify.** Node lane: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` passes (Phase 2's test and the
new one).

### T032 [P] — `fixture_bundle_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_bundle_test.cpp`.

**FR / SC:** FR-007, FR-017, FR-019, FR-059, SC-002, SC-014. Plan §7.1 rows `KrateDemoFixture_DiscoverAndNegotiateThroughBundle`,
`KrateDemoFixture_BundleLocatorRefusesSystemRoots`, `KrateDemoFixture_ProfundumNotSupported` (binding), PD7.

**Cases.** `KrateDemoFixture_DiscoverAndNegotiateThroughBundle` `[krate-demo][fixture][bundle]`: `findFixtureBundle("KrateDemoFixture")`
(refusal empty), `VST3::Hosting::Module::create` (`module.h:160`), controller from the factory, `initialize` with a
`Steinberg::Vst::HostApplication`, reference count read by `addRef()` / `release()` before the query, `queryInterface`
= `kResultOk`, `PresentationHostAdapter(controller).negotiatePresentationVersion({{0,0},{9,9}})` returns
`kApiVersion`, release, count equal to the pre-query value (prints `P3-13-ROW {json}`), `terminate`.
`KrateDemoFixture_BundleLocatorRefusesSystemRoots`: `checkBundlePath` refuses a path under each of
`%LOCALAPPDATA%\Programs\Common\VST3`, `%CommonProgramFiles%\VST3`, `%CommonProgramFiles(x86)%\VST3`, one outside the
tree, and a `VST3/<other config>/` bundle; accepts the real one; no path is loaded.
`KrateDemoFixture_ProfundumNotSupported` `[.][krate-demo-profundum]`: allowed root `<repo>/build/krate-demo-probes`
only; loads `build/krate-demo-probes/VST3/Release/Profundum.vst3`; `kNoInterface`; host adapter `supported() == false`;
prints `P3-15-ROW {json}`. Never run by an agent (lane P).

**EXPECTED RED:** `BundleLocatorRefusesSystemRoots` until T057; `DiscoverAndNegotiateThroughBundle` until T061, T064, T065.

### T033 [P] — `fixture_schema_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_schema_test.cpp`.

**FR / SC:** FR-005, FR-039, FR-103, SC-020. Plan §7.1 rows `GatedSchemaHasFiveElements`, `SchemaStableWithAndWithoutEditor`,
`SchemaValidatesAgainstHelpers` (binding, including the exact per-element `actions` lists and the capability set).

**Cases** `[krate-demo][fixture][schema]`, each with `FixtureDs7DeltaGuard(Ds7Mode::ViolationsOnly)`, all through
`FixtureSession` typed calls.

**EXPECTED RED** until T060, T061 (and T050, T051, T057 underneath).

### T034 [P] — `fixture_state_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_state_test.cpp`.

**FR / SC:** FR-035 to FR-038, FR-052, v0 FR-015. Plan §7.1 rows `StateEqualsViews` (with the `unknown_element` row),
`CompleteState`, `SetStateAllOrNothing`, `ResetToDefaults`, `VisibilityAndTabSwitch` (binding: DS7 and FR-052 columns).

**Cases** `[krate-demo][fixture][state]`. **EXPECTED RED** until T060, T061, T062.

### T035 [P] — `fixture_events_test.cpp` and `fixture_errors_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_events_test.cpp`, `apps/krate-demo/fixture-plugin/tests/fixture_errors_test.cpp`.

**FR / SC:** FR-023, FR-031, FR-033, FR-034, FR-019 (`P3-02`). Plan §7.1 rows `NoOpSuccess`, `EventEmission`,
`EventsOnUiThreadOnly` (prints `P3-02-RESULT {json}`), `ErrorPrecedence` (binding).

**Cases** `[krate-demo][fixture][events]` and `[krate-demo][fixture][errors]`. `ErrorPrecedence`: one row per
reachable check step of `presentation-api.md` "Errors" (:580-630), each a request that fails two steps; the lowest step's
code wins. **EXPECTED RED** until T060, T061, T062.

### T036 [P] — `fixture_async_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_async_test.cpp`.

**FR / SC:** FR-032, FR-041, FR-050, FR-051, FR-093, v0 FR-016, v0 FR-034, `P3-05`. Plan §7.1 rows `CompletedAfterApplied`,
`TimeoutPath`, `CancelPath`, `FailurePaths`, `OperationRecords`, `PendingLimit`, `QueriesFromSnapshot`,
`NestedDrainDuringApply` (binding), §3.3 "Drain and re-entry".

**Cases** `[krate-demo][fixture][async]`. Seams through `FixtureTestAccess::seams(controller)`: an injected clock
(a test-owned `steady_clock::time_point` advanced by hand), `applyDelay`, `failApplyOn`, `onApply`. `CancelPath`
prints `P3-05-ROW` lines for its three paths. **EXPECTED RED** until T060, T061.

### T037 [P] — `fixture_threads_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_threads_test.cpp`.

**FR / SC:** FR-040, FR-048, FR-049, FR-054, FR-090, DS7, SC-005, SC-006, `P3-04`. Plan §7.1 rows `UiThreadDispatch`,
`UiThreadCheckDetectsViolation`, `AudioThreadTakesNoPresentationLock`, `LockSeamDetectsAudioThreadAcquisition`,
`AutomationDuringPresentation`, `PresentationDoesNotChangeParameters` (binding).

**Cases** `[krate-demo][fixture][threads]`. The audio thread is a `std::thread` running the processor's `process()` on a
preallocated `ProcessData` (48 kHz, 128-sample stereo) in a loop; `FixtureLockProbe::setAudioThread` names it. The
negative control calls `FixtureTestAccess::snapshotLock(...).lock()/unlock()` and `dispatcherLock(...)` once each from
inside that loop and requires `stats().audioAcquisitions >= 1` per lock. `UiThreadCheckDetectsViolation` holds
`ScopedExpectedUiThreadViolation` around `FixtureTestAccess::mutateFromThisThread` on a second thread and requires
exactly one new violation. `UiThreadDispatch` prints `P3-04-ROW` lines. **EXPECTED RED** until T052, T055, T060, T061.

### T038 [P] — `fixture_lifecycle_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_lifecycle_test.cpp`.

**FR / SC:** FR-042 to FR-047, FR-057 (cases), v0 FR-032, SC-007 (cases). Plan §7.1 rows `EditorUnavailable`,
`EditorDestructionCancels`, `OperationIdsAcrossEditors`, `ShutdownResolves`, `StateRestorationRoundTrip`,
`DestroyDuringRequests` (binding, including one `REQUIRE` per `FixtureLiveKind` and the `P3-13` refcount row).

**Cases** `[krate-demo][fixture][lifecycle]` (the (L) cases of FR-053; T091 selects them with `[krate-demo][lifecycle]`).
`DestroyDuringRequests`: 200 rounds; two request threads issue mixed operations through `FixtureSession::call` while the
UI thread closes the editor (`removed()` and release), reopens it, and in the last round calls `terminate`; every
request returns (no hang, 10 s guard per join); after the rounds and after `terminate`, every live-object kind equals its
pre-round baseline and the controller and sink refcounts equal their pre-query values; prints `P3-13-ROW {json}`.
**EXPECTED RED** until T060, T061, T062, T064.

### T039 [P] — `fixture_timer_test.cpp` and `fixture_popup_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_timer_test.cpp`, `apps/krate-demo/fixture-plugin/tests/fixture_popup_test.cpp`.

**FR / SC:** FR-058, FR-061, SC-009, `P3-10`. Plan §7.1 rows `TimerDrivenCompletionWin32`, `PopupRealisations` (binding).

**Cases.** `KrateDemoFixture_TimerDrivenCompletionWin32` `[krate-demo][fixture][timer]`: `FixtureSession(Drain::Timer)`,
`applyDelay` 50 ms, editor open headless, pump `PeekMessageW` / `TranslateMessage` / `DispatchMessageW` on the test
thread until `completed` or a 10 s deadline (`FAIL` at the deadline); require `completed`, the drain thread equal to the
UI thread, the DS7 delta (0 violations, ≥ 1 checked); prints `P3-10-RESULT {json}` (time to completion, drain thread).
`KrateDemoFixture_PopupRealisations` `[krate-demo][fixture][popup]`: `open` / `close` of `controls.mode_popup` from a
request thread; after each drain the frame holds / does not hold a `FixtureOverlayPopup`;
`FixtureTestAccess::optionMenuInstances() == 0`; `requireStateEqualsViews`. **EXPECTED RED** until T056, T060, T061, T062.

### T040 [P] — `fixture_timing_test.cpp` (lane T only)

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_timing_test.cpp`.

**FR / SC:** FR-055, DS9, SC-008. Plan §7.1 row `PresentationDoesNotDelayProcess`.

**Case** `KrateDemoFixture_PresentationDoesNotDelayProcess` `[krate-demo][fixture][performance]`, DS9 exactly: 48 kHz,
128-sample stereo, process thread paced by spinning on `steady_clock` to each 2.667 ms deadline, N = 20,000 calls,
durations into a preallocated `std::vector<std::chrono::nanoseconds>` reserved before the run; three baseline runs (editor
open, no operation), one measured run with the FR-054 issuer (K = 64) issuing 1,000 `select` spread over the first
16,000 calls while the UI thread drains; bar = 1.5 x the largest baseline p99.9; `REQUIRE(measured p99.9 <= bar)`,
`REQUIRE(completed == 1000)`, `REQUIRE(rejected == 0)`; prints `P3-06-RESULT {json}` with every number FR-055 lists.
Never run by an agent: the `[performance]` tag keeps it out of every gate (lane T, T101).

**EXPECTED:** compiled only; never in a gate.

### T041 [P] — `fixture_transport_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_transport_test.cpp`.

**FR / SC:** FR-056, FR-089. Plan §7.1 rows `SinkReentryRejected`, `EndToEndThroughTransport` (binding).

**Cases** `[krate-demo][fixture][transport]`. `SinkReentryRejected`: the session receiver's `onEvent` calls
`perform_presentation_action` through the transport from inside `onPresentationEventDocument`; require the response
`action_execution_failed` with reason `reentrant_call`, a return within a 10 s guard, and `get_presentation_state` equal
before and after. `EndToEndThroughTransport`: a `PresentationHostAdapter` on the in-process controller; every request on
a non-UI thread; FR-056's eight steps; after each drain `requireStateEqualsViews`. **EXPECTED RED** until T060 to T065.

### T042 [P] — `fixture-isolation.test.mjs`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs`.

**FR / SC:** FR-002, FR-003, FR-054 (static half), FR-106, SC-004, SC-022. Plan §7.3 last paragraph (every rule and the
self-check seeds, binding).

**Test** (node:test, `node:` modules only): the processor-include rule (transitive through fixture `src/`), the CMake
rules, the `IMessage` / `IConnectionPoint` rule, the three plug-view-transport rules with comments stripped, and the
self-check that seeds each pattern in a temp copy and requires each to fail while the real `FixtureController`
declaration passes.

**EXPECTED:** passes on the tree as it stands after T020 ((b) and (c) are gone). Not run by the gate (no orchestrator
lane); the task runs `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs` itself.

**Group 4 gate expectation:** every case above is red exactly as its EXPECTED RED line says;
`KrateDemoFixture_TransportCandidateA` stays green.

---

## G5 — Building blocks [P]

Each task implements its own files to the frozen declarations and may add private members to its own headers. It names
the cases it turns green. No build in this group.

### T050 [P] — The wire codec

**Files:** `plugins/shared/src/presentation/presentation_wire_codec.cpp` (and private additions to its `.h` only if a
helper must be declared; the public functions stay as T002 froze them).

**FR / SC:** FR-024, FR-025, SC-011. Plan §3.2 codec block, "Request size bound" (the bound itself is checked by the
adapter, T064), "Non-finite and out-of-range numbers" (binding), PD8.

**Turns green:** `Presentation_CodecRoundTripsValidFixtures`, `Presentation_CodecRejectsInvalidFixtures`,
`Presentation_CodecRejectsOtherMajor`.

**Implement.** `nlohmann::json` in the `.cpp` only; every decoder catches every exception and returns `error` with
`ErrorCode::InvalidActionArguments` and a static field name; a key that `additionalProperties: false` forbids is a
decode error; the two `scrollFraction` doubles are range-checked by `!(v >= 0.0 && v <= 1.0)` only; enum strings go
through `toWireName` / `parseWireName`; every bound from `PresentationLimits`; a response whose `apiVersion.major` is
not `kApiVersion.major` fails to decode (except the negotiate response's own `result`, which may be any version); event
documents carry no `apiVersion`. Objects are written key by key in schema order (no `unordered_map` iteration).

### T051 [P] — Response stream and the IID derivation

**Files:** `plugins/shared/src/presentation/vst3/presentation_response_stream.cpp`,
`plugins/shared/src/presentation/vst3/presentation_transport.h` (helper bodies only), `plugins/shared/src/presentation/vst3/presentation_transport.cpp`.

**FR / SC:** FR-020, FR-073, FR-019 (`P3-14`). Plan PD3, PD4.

**Turns green:** `Presentation_TransportIidMatchesUuid`, `Presentation_EventReceiverIidMatchesUuid`.

**Implement.** `presentationIidLongs()` / `presentationReceiverIidLongs()`: the four big-endian longs of
`kPresentationInterfaceUuid` / `kPresentationEventReceiverUuid` (`l1 = b0<<24|b1<<16|b2<<8|b3`, ...), `constexpr`, plus a
`static_assert` in the `.cpp` that each equals the `DECLARE_CLASS_IID` literals. `PresentationResponseStream`: a
`std::string`-backed `IBStream` (`ibstream.h:44-60`): `read`, `write` (appends at the position, extends the string;
catches `std::bad_alloc` and returns `kOutOfMemory`), `seek` (`kIBSeekSet` / `Cur` / `End`, refuses negative),
`tell`, hand-written `queryInterface` / `addRef` / `release` (atomic count), `const std::string& bytes() const noexcept`.
Pre-sized (PD5, ruling 2026-12-15): it also implements `ISizeableStream`; `setStreamSize` does the one allocation
(catches `std::bad_alloc`, returns `kOutOfMemory`), `getStreamSize` reports it, and `write` copies into the reserved
bytes and returns `kResultFalse` past the end, allocating nothing. `queryInterface` answers `IBStream` and
`ISizeableStream`. The controller adapter (T064) calls `setStreamSize` once before writing; a response stream without
`ISizeableStream` is a transport failure. No `rt-alloc-ok`, no lint change.

### T052 [P] — Fixture processor

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_processor.{h,cpp}`.

**FR / SC:** FR-003, FR-040, FR-090. Plan §3.3 Sources row `fixture_processor`.

**Implement.** `process()` reads `gain` / `bypass` from `inputParameterChanges` (last point of each queue), applies a
per-block gain (bypass passes input through), stores `appliedGain_` and increments `processCalls_` with relaxed stores;
`getState` writes `gain` (float) and `bypass` (int32) through `IBStreamer` little-endian; `setState` reads them. No
presentation include, no `<mutex>`, no allocation in `process()` (FR-003). **Part of** the green of
`AutomationDuringPresentation` and `PresentationDoesNotChangeParameters` (with T060, T061).

### T053 [P] — Operation tracker and snapshot

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_operation_tracker.{h,cpp}`, `apps/krate-demo/fixture-plugin/src/fixture_snapshot.{h,cpp}`.

**FR / SC:** FR-030, v0 FR-016, v0 FR-034, DS9 of v0. Plan §3.3 rows `fixture_operation_tracker`, `fixture_snapshot`.

**Implement.** Tracker: ids strictly increasing per instance (never reused across editors); at most 256 non-terminal
(`kMaxNonTerminalOperations`); a ring of 256 terminal records (`kMaxKeptOperationRecords`), the oldest dropped; status
changes validated with `isValidStatusTransition`; guarded by one `FixtureTrackedMutex`, held for the update only.
Snapshot: `std::shared_ptr<const FixtureSnapshotData>` swapped under its `FixtureTrackedMutex`, held for the swap only;
`current()` copies the pointer under the lock.

### T054 [P] — UI dispatcher

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_ui_dispatcher.{h,cpp}`.

**FR / SC:** FR-030, DS6. Plan §3.3 row `fixture_ui_dispatcher` (capacity rule, binding), "Drain and re-entry".

**Implement.** A bounded queue under one `FixtureTrackedMutex`; `push` from any thread (`Full` at 512 slots);
`markCancelled` in place; `takeAll` moves every entry out under the lock and returns with the lock released (the provider
applies with no lock held). No timer, no `Call::later`.

### T055 [P] — UI-thread check, test seams, tracked mutex, live objects

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_ui_thread_check.{h,cpp}`, `apps/krate-demo/fixture-plugin/src/fixture_test_seams.{h,cpp}`,
`apps/krate-demo/fixture-plugin/src/fixture_live_objects.{h,cpp}`.

**FR / SC:** DS6, DS7, FR-044 (counters), FR-048, FR-054 (lock-identity seam), SC-005, SC-006. Plan §3.3 rows
`fixture_ui_thread_check`, `fixture_test_seams`, `fixture_live_objects`.

**Implement.** `checkMutation`: counts every check (static atomic) and every off-UI-thread call (static atomic); in
Debug `assert`s on a violation unless a `ScopedExpectedUiThreadViolation` is alive (a static atomic depth);
`ScopedExpectedUiThreadViolation`'s destructor asserts exactly one violation was counted while it lived.
`FixtureTrackedMutex`: wraps `std::mutex`; on each acquisition compares `std::this_thread::get_id()` with the probe's
audio thread (an `std::atomic<std::thread::id>` set by `FixtureLockProbe::setAudioThread`) and increments its own
`audio` or `other` counter. Live objects: one `std::atomic<int>` per kind.

### T056 [P] — Overlay views

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_overlays.{h,cpp}`.

**FR / SC:** DS8, FR-035, FR-036, FR-061. Plan §3.3 rows `fixture_overlays`, "Editor".

**Implement.** `FixtureOverlayPopup`: an in-frame `CViewContainer` drawing its option rows; a mouse click on a row calls
`onPick` (an `onMouseDown` override definition; any base call is the qualified `CViewContainer::onMouseDown(...)`); it
never creates a `COptionMenu` (`optionMenuInstances()` stays 0: the counter exists so the case can prove it).
`FixtureHighlightOverlay`: a transparent `CView` drawing a frame in the style's colour, mouse-transparent.
`FixtureTooltipView`: a plugin-drawn `CView` with text. `FixtureTabPage`: a `CViewContainer`. Each counted by its token.
No platform call (works in a headless frame).

### T057 [P] — Fixture test support and test access

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_test_support.cpp`, `apps/krate-demo/fixture-plugin/tests/fixture_test_access.cpp`.

**FR / SC:** FR-007 (PD7 locator), FR-008, FR-048, FR-052, FR-054 (issuer). Plan PD7 (binding), §7.1 "Shared test support".

**Turns green:** `KrateDemoFixture_BundleLocatorRefusesSystemRoots`; supports every other fixture case.

**Implement.** Every declaration T004 froze. `findFixtureBundle`: `GetModuleFileNameW(nullptr, ...)`, walk up 1 to 3
levels for `VST3/<KRATE_DEMO_FIXTURE_CONFIG>/<name>.vst3`, fallback `KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR`;
`weakly_canonical`; refuse under the three system roots (read from `%LOCALAPPDATA%`, `%CommonProgramFiles%`,
`%CommonProgramFiles(x86)%`) or outside the directory that holds `bin/`; print `FIXTURE-BUNDLE <path>` on success.
`FixtureSession` typed calls use the codec (T050) and `PresentationResponseStream` (T051). `FixtureTestAccess` reads
the frozen private members of the controller, provider, processor, dispatcher and snapshot; `views()` asks the
controller's `FixtureViewHost::readViews()`.

**Group 5 gate expectation:** the codec, IID and locator cases green; every other case still red as its G4 line says.

---

## G6 — Provider, controller, editor, probe popups, adapters [P]

### T060 [P] — Fixture provider

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_provider.{h,cpp}`.

**FR / SC:** FR-005, FR-030 to FR-041, FR-045, FR-046, FR-050, FR-051, FR-093, FR-103 (schema half), DS6. Plan §3.3
"UI thread and timer", "Order of apply", "Drain and re-entry" (binding), §3.4 first paragraph.

**Turns green (with T061, T062):** every case of T033 to T039 except the timing case, and with T064 the lifecycle cases.

**Implement.** The element table of FR-004 (five elements, defaults, `actions` lists exactly as plan §7.1's
`SchemaValidatesAgainstHelpers` row), `schemaRevision` 1, the FR-005 capabilities; under
`KRATE_DEMO_FIXTURE_PROBE_POPUPS` the two `probe.` popup elements (seven in all). Requests: the eight check steps in
order on the calling thread from the snapshot (FR-031); a passing mutation gets an id from the tracker and is pushed
(`too_many_pending_operations` when the tracker or the dispatcher is full); queries answer from the snapshot at once,
never `accepted` (FR-093); `cancel_operation` marks the record `cancelled` under the dispatcher lock and the entry in
place; no event is ever sent on a request thread (FR-023). `onUiTick` (UI thread): `takeAll`, then per entry with no
lock held: apply through `FixtureViewHost` (honouring `applyDelay` against the injected clock, `failApplyOn`, `onApply`),
publish the snapshot built from `readViews()` at publish time, mark terminal, send state events only for a real change,
then the one terminal event; a cancelled entry sends its terminal event only; timeouts checked here; nested ticks drain
(`inDrain_` depth counter). `onEditorClosing`: every non-terminal operation → `cancelled` / `operation_cancelled` reason
`editor_closed`, no event, records kept. `shutdown`: the same, then the sink is cleared and never called again. A
tab switch to `main.about_tab` closes the popup, clears highlights and hides the tooltip of the hidden subtree (FR-035).

### T061 [P] — Fixture controller

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_controller.{h,cpp}`.

**FR / SC:** FR-004, FR-022, FR-023, FR-042, FR-043, FR-047, FR-048, FR-090, DS7. Plan §3.3 rows `fixture_controller`,
"Editor", "UI thread and timer".

**Implement.** `initialize`: base, the two parameters, UI thread recorded, `uiCheck_` set, `provider_ =
std::make_unique<FixtureProvider>(*this, uiThread_)`, `adapterHolder_ = std::make_unique<FixtureAdapterHolder>(*provider_)`,
`adapter.setUiThread(uiThread_)`, `provider_->setPresentationEventSink(&adapter)` (the adapter is the sink, plan §3.2).
`invokePresentationOperation` / `setPresentationEventReceiver` forward to `adapterHolder_->adapter` (no longer to the
candidate (a) hook; keep `candidateResponder_`, `candidateReceiver_` and the two candidate includes compiling but unused
until T070). `terminate`: `provider_->shutdown()`, clear the receiver, destroy holder then provider, base.
`setComponentState` reads the processor's two values into the parameters. `createCustomView` builds the custom views of
the uidesc by name (two tab buttons, the page host with two `FixtureTabPage`s, the gain `CSlider`, the mode-popup
trigger; in the probe build the two probe buttons) and fills `views_`; registers `controls.gain_control.tooltip` as a
`FixtureTooltipView` overlay bound to the gain control. `didOpen` / `willClose` call `provider_->onEditorOpened()` /
`onEditorClosing()` and clear `views_` on close. `onUiTick` calls `provider_->onUiTick()`. `FixtureViewHost` methods
mutate the views, each mutation first calling `uiCheck_.checkMutation("<site>")`; `openProbePopup` calls
`FixtureProbePopups::openNative` / `openGeneric` (probe build only). The tab selection is controller UI state, never a
parameter (FR-004).

### T062 [P] — Fixture editor

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_editor.{h,cpp}`.

**FR / SC:** DS6, FR-058, FR-004 (no zoom). Plan §3.3 row `fixture_editor`.

**Implement.** `open`: base, then a 10 ms `CVSTGUITimer` on the calling thread when the provider's seams say `Timer`
(none with `Explicit`), callback `controller->onUiTick()`; `close`: stop and release the timer first, then the base.
Never calls `enableZoom`.

### T063 [P] — Probe popups (probe variant only)

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_probe_popups.{h,cpp}`.

**FR / SC:** FR-062 (a), (b), FR-063 (platform tooltip), FR-084, FR-103. Plan §3.4 (binding), PD9.

**Implement.** `openNative`: build a `COptionMenu`, `popup(frame, where, [](COptionMenu*) {...})` in the callback form
(`coptionmenu.h:292-294`), return after `popup()` returns. `openGeneric`: `frame->getPlatformFrame()->setupGenericOptionMenu(true)`
(`iplatformframe.h:87`) as `plugins/iterum/src/controller/controller.cpp:855-871`, then the same call. Tooltip:
`getPlatformFrame()->showTooltip(rect, text)` / `hideTooltip()` (`iplatformframe.h:45`, :47). `where` is internal only.
Every call guards a null platform frame (returns false). `node tools/lint-option-menu-popup.js` must stay clean (T007
scans this directory).

### T064 [P] — Plugin-side controller adapter

**Files:** `plugins/shared/src/presentation/vst3/presentation_controller_adapter.{h,cpp}`.

**FR / SC:** FR-020 to FR-023, FR-089, FR-091, FR-104, SC-021. Plan §3.2 controller adapter (per-request order,
binding), §3.7 (error model rows, binding).

**Turns green:** `Presentation_TransportOperationNames`, `Presentation_TransportArgumentFailures`,
`Presentation_TransportRejectsOversize`, `Presentation_TransportAnswersMaximalRequest`,
`Presentation_TransportMalformedRequestIsDocument`, `Presentation_EventReceiverClearedNeverCalled`, and with T060 / T061
`KrateDemoFixture_SinkReentryRejected`.

**Implement.** Per request: name by exact comparison with `WireNameTable<PresentationOperation>::kNames`
(`kInvalidArgument`, stream untouched); argument checks (3.7); `requestBytes > PresentationLimits::kMaxRequestBytes` →
`kResultOk` + `invalid_action_arguments` document before parsing; decode (step 1); re-entry rule (FR-089: `delivering_`
read on the UI thread only, mutating operation → `action_execution_failed` reason `reentrant_call`, no provider call);
the provider method; encode; `ISizeableStream::setStreamSize` on the response stream (PD5; absent = transport failure), then `response->write` (`kInternalError` on failure); `std::bad_alloc` caught around
encode → `kInternalError`. Event bridge: `onPresentationEvent` (UI thread) encodes and calls the receiver with
`delivering_ = true`, no lock held. `setPresentationEventReceiver`: off the UI thread → `kResultFalse`; an `FUnknown`
without `IPresentationEventReceiver::iid` → `kNoInterface`; one `addRef`, released on clear and in the destructor.
Distinctive names only (PD5).

### T065 [P] — Host-side adapter

**Files:** `plugins/shared/src/presentation/vst3/presentation_host_adapter.{h,cpp}`.

**FR / SC:** FR-026. Plan §3.2 host adapter block, §3.7 "Host adapter" row.

**Turns green:** `Presentation_HostAdapterNotSupported`; with T061, T064 `KrateDemoFixture_EndToEndThroughTransport`
and `KrateDemoFixture_DiscoverAndNegotiateThroughBundle`.

**Implement.** `queryInterface` on the controller (never throws); `supported() == false` on `kNoInterface`; typed calls
encode, `invokePresentationOperation` into a `PresentationResponseStream`, decode (`MalformedResponse` on a decode
failure or another major); `invokeRaw`; `setEventCallback` registers a file-local `PresentationHostEventReceiver`
(implements `IPresentationEventReceiver`, hand-written refcount) that forwards each document. No plugin-specific name,
element id or schema.

**Group 6 gate expectation:** every non-hidden, non-performance case of `krate_demo_fixture_tests` and every
`[presentation]` case of `shared_tests` green; zero warnings for all four native targets.

---

## G7 — One transport (sequential)

### T070 — Delete candidate (a) and the responder; `KrateDemoFixture_TransportChecks`

**Files:** `apps/krate-demo/fixture-plugin/CMakeLists.txt`, `apps/krate-demo/fixture-plugin/tests/CMakeLists.txt`,
`apps/krate-demo/fixture-plugin/src/fixture_controller.{h,cpp}`; deleted `src/fixture_candidate_a.{h,cpp}`,
`src/fixture_candidate_responder.{h,cpp}`, `tests/fixture_candidate_a_test.cpp`; new `tests/fixture_transport_checks_test.cpp`.

**FR / SC:** FR-013, FR-106 ("the fixture carries one transport"), FR-014, FR-017, SC-013. Plan §3.5 last paragraph.

**Failing test first.** Create `fixture_transport_checks_test.cpp` with the case `KrateDemoFixture_TransportChecks`
`[krate-demo][fixture][transport]`: the body of `KrateDemoFixture_TransportCandidateA` moved over, with
`FixtureDs7DeltaGuard` in the default mode (check 5's `select` is applied, so the guard is not vacuous) and check 3 also
requiring `PresentationHostAdapter(plainController).supported() == false`. Register it in the test CMake list before
deleting the old file; build; run it by name: it passes (the controller already forwards to the adapter since T061).
Then delete the old file and the candidate (a) / responder sources, their CMake entries, the controller's evaluation
members and includes. Build capped, 0 warnings; `--list-tests` no longer lists any `TransportCandidate` case; run
`KrateDemoFixture_TransportChecks` by name: passes. Run `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs`:
passes (no `IMessage`, no plug-view transport).

---

## G8 — Spike (sequential)

### T080 — Spike isolation allowance and the driver's method list

**Files:** `apps/krate-demo/probes/checks/spike-isolation.mjs`, `apps/krate-demo/probes/checks/spike-isolation.test.mjs`,
`apps/krate-demo/probes/driver/probe-driver.mjs`, `apps/krate-demo/probes/driver/probe-driver.test.mjs`.

**FR / SC:** FR-026, FR-027 (Phase 1 SC-007 kept). Plan §3.6 "Phase 1's isolation guard" (binding), §8 row
`probe-driver.mjs`.

**Failing tests first.** Add the four `CASES` of plan §3.6 (`spike-isolation.mjs` `CASES`, :166-192, and its test) and
the driver test's expected method count 30 with the four new names; run both tests: the clean presentation include and
the clean `krate_presentation_vst3` link fail, and the count fails.

**Implement.** Rule 1: an include resolving under `plugins/shared/src/presentation/` is not a hit; rule 2: remove the
single name `krate_presentation_vst3` from the forbidden set after `targetNames` (:63-76) collects it; both with the
reason "the plugin-neutral Presentation API contract and its VST3 transport (Phase 3 FR-026); no plugin knowledge".
`KNOWN_METHODS` (:36-41) gains `presentation_supported`, `presentation_call`, `popup_close_timer`, `hold_ui` (the
comment's count becomes 30).

**Verify.** Node lane: `node --test apps/krate-demo/probes/checks/spike-isolation.test.mjs apps/krate-demo/probes/driver/probe-driver.test.mjs`
and `node apps/krate-demo/probes/checks/spike-isolation.mjs --self-test` pass; "real tree scans clean" stays green
(the spike has not changed yet).

### T081 — Spike presentation RPC methods

**Files:** `apps/krate-demo/probes/host-spike/CMakeLists.txt`, `apps/krate-demo/probes/host-spike/src/rpc_methods.cpp`,
new `apps/krate-demo/probes/host-spike/src/presentation_methods.cpp`.

**FR / SC:** FR-027, FR-028, FR-029, FR-062 (close timer), FR-108 (topmost), SC-019 (methods). Plan §3.6 method table
(binding, including every error row and the order of checks), PD9, PD10, PD11.

**Failing check first.** `node apps/krate-demo/probes/checks/spike-isolation.mjs` on the tree after adding the
`#include "presentation/vst3/presentation_host_adapter.h"` line: clean (T080's allowance). Build `krate_demo_host_spike`
capped before the methods exist and send `presentation_supported` through `apps/krate-demo/probes/driver/probe-driver.mjs`
headless: method not found. Record it.

**Implement.** CMake: link `krate_presentation_vst3`, add `src/presentation_methods.cpp` (inside `#if defined(_WIN32)`,
Phase 1 PD12). `presentation_methods.cpp`: `registerPresentationMethods(RpcServer&, SpikeContext&)` called from
`registerRpcMethods` (`rpc_methods.cpp:657`); the five methods of the table: `presentation_supported` (`On::Ui`,
creates and caches the host adapter after `load`), `presentation_call` (`On::Ipc`, logs `presentation_call_entered`
with `threadName()`; `{ "response": object, "entryThread": string }` or `{ "transportResult": int }`), the
`presentation_events` notification from the UI thread through `RpcServer::notify` with `thread` and `tNs`,
`popup_close_timer` (`SetTimer(nullptr, 0, afterMs, TimerProc)`; `end_menu` → `EndMenu()`, `close_editor` →
`EditorSession::close`; log `popup_close_timer_fired` with `popupReturned`), `hold_ui` (`::Sleep(ms)` on the UI thread).
`editor_open` (:1074): optional boolean `topmost` read after `requireWindowMode`; `SetWindowPos(hwnd, HWND_TOPMOST, 0, 0,
0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)` on the UI thread; a non-boolean → `kInvalidParams`. No method takes or
returns a coordinate; `window_info` (:1105) unchanged; no input synthesised. Spike code is not tidied (Phase 1 DS3).

**Verify.** Single-task native check: build `krate_demo_host_spike` capped, 0 warnings. `node
apps/krate-demo/probes/checks/spike-isolation.mjs` and `--self-test`, `node --test apps/krate-demo/probes/checks/spike-isolation.test.mjs`
pass ("real tree scans clean" on the changed spike).

---

## G9 — Agent-run measurements (sequential; each alone, nothing else running)

### T090 — SC-019: the headless spike run (`P3-11`, headless half)

**Files:** new `specs/krate-demo-phase3/evidence/lane-common.mjs`, `specs/krate-demo-phase3/evidence/spike-headless.mjs`,
`specs/krate-demo/probes/records/P3-11/headless.json`, `specs/krate-demo/probes/records/P3-11/headless.log`.

**FR / SC:** FR-027 to FR-029, DS12, SC-019. Plan §7.4 "SC-019" (the six checks in order, binding), §3.6 "Why `hold_ui`".

**Implement.** `lane-common.mjs` (used by every lane script of G10 too): `busyMachine()` (scans `tasklist /fo csv` for
`cmake.exe`, `MSBuild.exe`, `cl.exe`, `clang-tidy.exe`, `krate_demo_host_spike.exe`, any `*_tests.exe`, and a `node`
process whose command line names `run-gate.js`; returns the first one found), `sha256File(path)`, `writeJson(path, obj)`,
`ajvForV1Schemas()` (loads Ajv from `apps/krate-demo/contracts/node_modules`, compiles the schemas by file stem).
`spike-headless.mjs`: refuses when `busyMachine()` names a process (exit 2, the name printed); `launchSpike({mode:
'headless', transport: 'stdio'})` (`probe-driver.mjs:501`) on `build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3`
by explicit path; the six checks of plan §7.4 SC-019 in order (the `hold_ui {ms: 3000}` discriminator: the six
editor-independent `presentation_call` answers must arrive before `hold_ui`'s, by reply order and receive timestamps,
each schema-valid, negotiate `{kApiVersion}`; the `editor_unavailable` select; every `presentation_call_entered` on the
RPC thread, which differs from the UI thread; the argument rows of `popup_close_timer`, `editor_open {topmost}` and
`hold_ui`; clean `stop`); 10 s hang guard per call; `makeSpikeKiller` (:488) containment; writes `headless.json` (every
answer, order, timestamps, threads) and the spike log; exits 0 only when every check passes. No stdin, no prompt.

**STOP AND SURFACE (FR-066).** If check 2 shows any answer after `hold_ui`'s, or a crash, or a hang: DS12 is refuted.
Write the record with the finding and return "blocked" naming the DS12 fallback as the proposal for the user.

**Run** it once (it builds nothing; the spike was built by the Group 8 gate). Quote the last line in notes.

### T091 — SC-007: lifecycle under AddressSanitizer (`P3-03`)

**Files:** new `specs/krate-demo-phase3/evidence/asan-lifecycle.mjs`, `specs/krate-demo/probes/records/P3-03/asan.json`.

**FR / SC:** FR-044, FR-057, SC-007. Plan §7.4 "SC-007" (binding), PD7 (`FIXTURE-BUNDLE` grep).

**Implement** the script: refuses on `busyMachine()`; configures `build-asan` with plan §7.4's command if
`build-asan/CMakeCache.txt` is missing; builds `--config RelWithDebInfo --target krate_demo_fixture_tests -- -m:2 /nr:false`
to a log (detached waits); runs `node tools/run-gate.js --bin build-asan/bin/RelWithDebInfo --filter '[krate-demo][lifecycle]~[.]' --out F:/tmp/gate/krate-demo-phase3-asan krate_demo_fixture_tests`;
greps every shard log under the `--out` directory for `ERROR: AddressSanitizer` (0 lines required) and for
`FIXTURE-BUNDLE` (every line must contain `\VST3\RelWithDebInfo\`); writes `asan.json` (the GATE line, the case list,
both grep results, the resolved bundle paths, wall clocks); exits 0 only when all hold. It installs nothing (the
fixture has no install step; `build-asan` is configured with installs OFF).

**Run** it once, alone (detached, waits of at most 270 s, the log's last line only). A red here is a real red: fix the
defect in the owning file and re-run only this task's run.

---

## G10 — Lane scripts and the lane register [P]

Each script imports `lane-common.mjs` (T090), reads no stdin, asks nothing, and exits 0 only when its record is complete
and its pass rule holds; a failed precondition ends it non-zero with the reason (FR-107). No agent runs any of them.
Each task returns done with notes "deferred to the main loop at close: run <script>".

### T100 [P] — `lane-w-window.mjs` (SC-015)

**Files:** `specs/krate-demo-phase3/evidence/lane-w-window.mjs`.

**FR / SC:** FR-060, FR-062 to FR-065, FR-102, FR-108, SC-015, SC-020 (seven elements). Plan §3.13 `lane-w-window.mjs`
(every step, binding), PD9, PD10, PD11.

**Implement** plan §3.13's steps: refuse without an interactive desktop (`measureWindow` of
`apps/krate-demo/probes/capture/window-rect.mjs:57` finds no spike window) or on `busyMachine()`; spike in window mode on
`build/krate-demo-probes/VST3/Release/KrateDemoFixtureProbe.vst3`; `popup_close_timer {afterMs: 5000, close:
"close_editor"}` before the editor opens must answer `kWrongState`; `get_presentation_schema` = seven elements (record
for `P3-08`); `editor_open {topmost: true}`; `output_idx` and crop from `regionOnMonitor` (:72); per realisation (a)
`probe.native_popup` (close `end_menu`), (b) `probe.generic_popup` (close `close_editor`, then reopen), (c)
`controls.mode_popup` (close by the contract's `close`, terminal within 2 s): arm, `open`, `echo_ui` every 100 ms for
5 s (p95, max), at 2 s `highlight` then `clear_highlight` on `controls.gain_control` (terminal within 2 s each, via
`get_operation_status`), two `ddagrab` captures mid-window (cropped and whole monitor; `ffmpeg-probe.mjs` `captureArgs`
:91-104), PNG + SHA-256 per frame; the verdict per FR-062's rule computed from the record; at most 60 s for a close,
else "not closed" and P1-22's containment kill. Then the platform tooltip on the probe bundle, then the standard bundle
for FR-060's sequence with in-frame tooltip and highlight frames, every presentation call entering on the RPC thread and
every mutation event on the UI thread. Writes `specs/krate-demo/probes/records/P3-08/`, `P3-09/` (frames, hashes,
timings, a `judgement.md` table with an empty yes / no column the main loop fills) and `P3-11/lane-w.json`. The script
imports `window-rect.mjs` and names no `user32` itself (Phase 1's one-file exemption stays the only one).
Exit 0 needs: every record complete, the (b) verdict "does not block", DS12 not refuted.

### T101 [P] — `lane-t-timing.mjs` (SC-008)

**Files:** `specs/krate-demo-phase3/evidence/lane-t-timing.mjs`.

**FR / SC:** FR-055, FR-083, SC-008. Spec SC-008 steps 1 to 4 (binding), plan §3.13 `lane-t-timing.mjs`, R3, R4.

**Implement** SC-008's four steps: refuse on `busyMachine()`; `node tools/run-cpu-tests.js --check --base a7bcea25
krate_demo_fixture_tests`; if stale or missing, build `krate_demo_fixture_tests` in `build/windows-x64-release`
(`--config Release -- -m:2 /nr:false`; configure that tree with its preset only if the target is unknown); `--check`
again; then `node tools/run-cpu-tests.js --no-long --base a7bcea25 krate_demo_fixture_tests` alone; fail when its output
does not name `KrateDemoFixture_PresentationDoesNotDelayProcess` among the cases run (R3, printing "ask the user how to
select it"); parse `P3-06-RESULT {json}` into `specs/krate-demo/probes/records/P3-06/result.json`; on a fail, wait
until the machine is idle (`busyMachine()` empty for 60 s) and re-run once before reporting a defect.

### T102 [P] — `lane-p-profundum.mjs` (SC-014)

**Files:** `specs/krate-demo-phase3/evidence/lane-p-profundum.mjs`.

**FR / SC:** FR-017 (Profundum row), FR-028, FR-059, FR-105, SC-014. Plan §3.13 `lane-p-profundum.mjs` (binding).

**Implement:** listing before (`system-listing.mjs`); `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum -- -m:2 /nr:false`
(installs nothing in this tree); `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe "KrateDemoFixture_ProfundumNotSupported"`
(a single case by name) and capture its `P3-15-ROW`; the spike headless on the build-tree `Profundum.vst3`: `load`,
`presentation_supported` = false, P1-01's process checks (process runs, parameters answer, editor open / close in
window mode is not required headless); listing after; `compareListings` = `identical`. Writes
`specs/krate-demo/probes/records/P3-07/`, `records/P3-15/`, `records/P3-01/profundum-row.json`.

### T103 [P] — `evidence/lanes.md`, the lane register

**Files:** `specs/krate-demo-phase3/evidence/lanes.md`.

**FR / SC:** FR-077, FR-107, SC-008, SC-014, SC-015, SC-018. Plan §3.13 first paragraph; Phase 2's format
(`specs/krate-demo-phase2/evidence/lanes.md`).

**Write** one section per lane, each headed exactly `## Lane <L>: <title>` with `<L>` in `W`, `T`, `P`, `CI` (T111's
checker reads these headings), in the order W, T, P, CI, each a table with: SC ids; Why a lane; What the runner does
first (W: an unlocked interactive desktop, nothing else running, FFmpeg 9.1 on PATH; T: nothing else running, the
machine idle; P: nothing else running; CI: the user opens the roadmap-wide pull request into `main`); Exact command
(`node specs/krate-demo-phase3/evidence/lane-<w-window|t-timing|p-profundum>.mjs`); What it runs; Record (the `P3-NN`
entries and `records/` paths); Pass; Status (`not run`). A section "Order and stop rule": W, then T, then P, between
Group 12 and T132; a refutation of DS8, the (b) verdict or DS12 stops before T132 (FR-066). A section "Agent-run, not
lanes": SC-007 (T091) and SC-019 (T090).

---

## G11 — Records and checkers (sequential)

### T110 — `no-input-injection.mjs` and `no-ai-no-network.mjs`: three new roots

**Files:** `apps/krate-demo/probes/checks/no-input-injection.mjs`, `apps/krate-demo/probes/checks/no-input-injection.test.mjs`,
`apps/krate-demo/probes/checks/no-ai-no-network.mjs`, `apps/krate-demo/probes/checks/no-ai-no-network.test.mjs`.

**FR / SC:** Safety ("No input injection anywhere", "No AI inside"). Plan §6 "Both Phase 1 checkers cover the new code"
(roots, extensions and the six caught + clean self-test fixtures, binding).

**Failing tests first.** Add the per-root caught and clean fixtures to each checker's self-test and test file; run:
the caught fixtures under the new roots are not caught yet (fail).

**Implement.** `ROOTS` (`no-input-injection.mjs:12-15`, `no-ai-no-network.mjs:18-21`) gain
`apps/krate-demo/fixture-plugin` (`.cpp`, `.h`, `.mjs`, `CMakeLists.txt`), `plugins/shared/src/presentation` (`.cpp`,
`.h`) and `specs/krate-demo-phase3/evidence` (`.js`, `.mjs`, `.json`). `EXEMPTIONS` unchanged.

**Verify.** Node lane: both `--self-test`, both real-tree runs, and `node --test apps/krate-demo/probes/checks/*.test.mjs`
pass (the real tree, lane scripts included, scans clean over all five roots).

### T111 — `check-records.mjs`: P3 entries, pending rules, `--final`

**Files:** `apps/krate-demo/probes/checks/check-records.mjs`, `apps/krate-demo/probes/checks/check-records.test.mjs`.

**FR / SC:** FR-076 to FR-078, SC-012 (self-test half). Plan §3.12 (entry table, regex, rules, binding).

**Failing tests first.** The eight FR-078 self-test fixtures added to `FIXTURES` (:487 onward) and to the test file
(valid P3 entry; missing field; out-of-order id; accepted lane pending; unknown lane; CI pending on a non-CI row; CI
pending naming a job not in `ci.yml`; `--final` rejecting an accepted pending). Run: they fail.

**Implement.** `ENTRY_IDS` (:33) gains `P3-01` .. `P3-15`; the heading regex (:73) becomes
`/^###\s+(P[13]-\d{2})\s*[—–-]\s*(.*?)\s*$/`; P1 rule 1 unchanged for P1 ids. P3 rules: a field value
`pending: lane ([TPW])` is accepted when `lanes.md` (`--lanes <file>`, default `specs/krate-demo-phase3/evidence/lanes.md`)
has the heading `## Lane <L>:`; `pending: CI (build-windows|test-windows)` is accepted when the job is a top-level job
of `ci.yml` (`--ci <file>`, `^  <job>:`) and the field is a row of `CI_ROWS = { 'P3-12': ['Records', 'Result'] }`;
an accepted pending prints `ACCEPTED-PENDING <id> <field> <value>`; P1 rule 2 (Environment sub-fields) applies to a P3
entry whose Environment is not pending; P3 ids appear in order after P1-25; `--final` accepts no pending.

**Verify.** `--self-test` and `node --test apps/krate-demo/probes/checks/check-records.test.mjs` pass. **EXPECTED RED:**
the real-tree default run fails (P3-02 .. P3-15 missing) until T112.

### T112 — The P3 entries in `results.md`

**Files:** `specs/krate-demo/probes/results.md`, new `specs/krate-demo/probes/records/P3-02/`, `P3-04/`, `P3-05/`, `P3-10/`,
`P3-13/`, `P3-14/` (JSON files of the rows).

**FR / SC:** FR-019, FR-076, FR-077, SC-012. Plan §3.12 table.

**Procedure.** Run each case by name once in the phase tree (rule 8), each output to `F:/tmp/krate-demo-phase3/T112-<case>.log`:
`KrateDemoFixture_EventsOnUiThreadOnly` (`P3-02`), `KrateDemoFixture_UiThreadDispatch` and
`KrateDemoFixture_UiThreadCheckDetectsViolation` (`P3-04`), `KrateDemoFixture_CompletedAfterApplied`,
`KrateDemoFixture_TimeoutPath`, `KrateDemoFixture_CancelPath`, `KrateDemoFixture_FailurePaths` (`P3-05`),
`KrateDemoFixture_TimerDrivenCompletionWin32` (`P3-10`), `KrateDemoFixture_DiscoverAndNegotiateThroughBundle` and
`KrateDemoFixture_DestroyDuringRequests` (`P3-13`), `shared_tests.exe "Presentation_TransportIidMatchesUuid"` and
`"Presentation_EventReceiverIidMatchesUuid"` (`P3-14`); copy each printed row into the records.

**Write** after `P3-01`, in id order, entries `P3-02` to `P3-15` with the six fields: `P3-02`, `P3-04`, `P3-05`,
`P3-10`, `P3-13`, `P3-14` complete from those records; `P3-03` from `records/P3-03/asan.json`; `P3-11` with Records and
Result from `records/P3-11/headless.json` and `Answer: pending: lane W`; `P3-06` (lane T), `P3-07` (lane P), `P3-08`,
`P3-09` (lane W) and `P3-15` (lane P) with Question and Procedure filled and the other four fields `pending: lane <L>`;
`P3-12 — Windows CI legs (SC-018)` with Question, Procedure, Environment and Answer filled ("closes when the user's CI
run is green") and `Records: pending: CI build-windows`, `Result: pending: CI test-windows`.

**Verify.** `node apps/krate-demo/probes/checks/check-records.mjs` exits 0 and every line it prints as
`ACCEPTED-PENDING` is a lane or CI pending on a CI row (SC-012).

---

## G12 — Freeze preparation, stage 9a (sequential)

No `v1.lock.json`, `lock.mjs` or `lock.test.mjs` is written in this group (plan §1, 9a).

### T120 — The v0-remnant check

**Files:** new `apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs`, `apps/krate-demo/contracts/presentation/v0-remnants.test.mjs`.

**FR / SC:** FR-074, SC-004. Plan §3.11 second bullet (patterns built at run time, trees, the skipped section, every
self-test case, binding).

**Test first.** `v0-remnants.test.mjs`: the self-test cases of plan §3.11 in a temp copy (one seeded remnant per tree
fails; inside "Changes from v0" and under `specs/krate-demo-phase2/` ignored; the exact header line of
`presentation_contract.h:27` in a `.h` fails; the same bytes split across two lines fail; the contiguous form in a `.md`
fails), plus a real-tree case. Run: the self-test cases fail (no module yet).

**Implement** `v0-remnants.mjs` (exported `scan(repoRoot) -> hits[]`, CLI exits 1 with each hit). No literal `:v0:`,
`V0"` or v0 UUID byte string in either file. **EXPECTED RED:** the real-tree case until T123 (the v0 tree is still in
place). Node lane on the self-test cases.

### T121 — C++ v1 identity

**Files:** `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/src/presentation/vst3/presentation_transport.h`,
`plugins/shared/tests/test_presentation_contract.cpp`, `specs/krate-demo-phase3/evidence/records/odr-search.md` (append),
`specs/krate-demo/probes/records/P3-14/` (refresh), `specs/krate-demo/probes/results.md` (`P3-14` only).

**FR / SC:** FR-067 (gate-entry revisions), FR-071, FR-073, DS10. Plan §3.9 (binding).

**Failing test first.** In `test_presentation_contract.cpp` `Presentation_VersionNegotiation`, restate the four rows for a
1.0 plugin and add the FR-071 row (host `{0,1}`..`{0,9}`, plugin `{1,0}` → `unsupported_api_version`); run the case by
name: red at `kApiVersion{0,1}`.

**Implement.** Plan §3.9: status line (:2) `contract v1 (API 1.0), frozen by Krate Demo Phase 3`; the test-reach comment
(:4-7) says the fixture is now scanned and the wire schemas still are not; the UUID comment (:25) "fixed for API major
1"; 16 new random bytes for `kPresentationInterfaceUuid` (appended to `odr-search.md`); `kApiVersion{1, 0}`; every
revision `P3-01`, `P3-02`, `P3-03`, `P3-04`, `P3-05`, `P3-10`, `P3-13`, `P3-14` require, each with a comment citing its
entry (none may be needed: say so in notes per entry). `presentation_transport.h`: the transport's four IID literals
rewritten by PD4 from the new UUID. Re-run the two IID cases by name and refresh `records/P3-14/` and `P3-14`'s Records
and Result. The receiver UUID and `kMaxRequestBytes` are not touched.

**Verify.** Single-task native check on `shared_tests`; then the cases by name: `Presentation_VersionNegotiation`,
`Presentation_TransportIidMatchesUuid`. **EXPECTED RED until T122:** `Presentation_ContractMatchesWireSchema` (row 29 of
Phase 2's bound table compares `kApiVersion.major` with the v0 schema const) and `Presentation_CodecRoundTripsValidFixtures`
(valid fixtures still carry major 0).

### T122 — Wire schemas v1

**Files:** the 15 `apps/krate-demo/contracts/presentation/*.schema.json`, the 29 `fixtures/valid/*.json`, the three
response files of `fixtures/invalid/`, `apps/krate-demo/contracts/presentation/presentation-wire.test.mjs`,
`apps/krate-demo/contracts/presentation/lib/wire-checks.mjs`, `apps/krate-demo/contracts/presentation/lib/bound-table.mjs`.

**FR / SC:** FR-070, SC-003, SC-004. Plan §3.8 first paragraph (binding).

**Failing test first.** In `presentation-wire.test.mjs` change the URN (:38) to `urn:krate-demo:presentation:v1:` and
`SCHEMA_STEMS` (:43-48) as plan §3.8 says; run: red against the v0 files.

**Implement.** Every `$id` and `$ref` URN to `v1`; `apiVersionV1` / `errorResponseV1` (plan §3.8 JSON, binding) replacing
the V0 defs; `negotiate-presentation-version` keeps `apiVersion` of any major; `wire-checks.mjs` (:26, :355) and
`bound-table.mjs` (:70, the row-29 pointer `common#/$defs/apiVersionV1/properties/major/const`); every valid and invalid
response fixture `apiVersion.major` 1.

**Verify.** Node lane: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` passes except the doc-section
subtests (T123) and the v0-remnant real-tree case (T123). Single-task native check on `shared_tests`, then run
`Presentation_ContractMatchesWireSchema` and `Presentation_CodecRoundTripsValidFixtures` by name: both pass.

### T123 — `presentation-api.md` v1 with the three lane drafts

**Files:** `specs/krate-demo/contracts/presentation-api.md`, `apps/krate-demo/contracts/presentation/lib/doc-requirements.mjs`.

**FR / SC:** FR-018, FR-065, FR-068, FR-069 (draft), FR-091, FR-101 (draft), FR-104, SC-021, SC-024 (draft). Plan §3.10
(binding), PD12.

**Failing test first.** `doc-requirements.mjs`: `DOC_STATUS_LINE` (:18) to the v1 status line, `DOC_SECTIONS` (:24) plus
the three appended sections "Changes from v0", "VST3 transport", "Popups, tooltips and highlights" after "Proved by";
run the wire test: the doc subtests fail.

**Implement** plan §3.10: status; Versioning (:74-111) with the DS10 identifier rule and the restated negotiation rows
plus FR-071's; :247 and :663-665 reworded (FR-104); Errors (:580-630) gains `reentrant_call`; Proved by (:831-865) gains
each Phase 3 case name and evidence line; "Changes from v0" (one row per change with its `P3-NN`); "VST3 transport"
(choice and rejections from `P3-01`, ABI, `kMaxRequestBytes` and its derivation, the receiver IID as the event path's
version check, the DS12 thread rule, the re-entry rule; "a change to `presentation/vst3/presentation_transport.h` or to
either UUID is a version step under DS11"); "Popups, tooltips and highlights" (D7). Three drafts, each marked on its own
line: the Threads revision `<!-- pending: lane T -->` and `<!-- pending: lane W -->` (FR-069 with FR-054's result), the
FR-101 rule `<!-- pending: lane W -->` (with `setupGenericOptionMenu(true)` and "an API-opened tooltip is a plugin-drawn
in-frame view"), the DS12 confirmation in "VST3 transport" `<!-- pending: lane W -->`.

**Verify.** Node lane: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` fully green (the v0-remnant
real-tree case included); `node apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs` exits 0;
`grep -n "There is no generic dispatch by method name" specs/krate-demo/contracts/presentation-api.md` finds only the
scoped form (SC-021).

**Group 12 gate expectation:** all green on the v1 tree. **The main loop then runs lanes W, T, P** (lanes.md), one at a
time and alone, and judges lane W's frames; a refutation stops the run for the user (FR-066).

---

## G13 — Integration and freeze (sequential; the last group)

### T130 — `.github/workflows/ci.yml`: the fixture's Windows legs (written, NOT pushed)

**Files:** `.github/workflows/ci.yml`.

**FR / SC:** FR-086, SC-018, SC-023. Plan §8 row `.github/workflows/ci.yml` (binding).

**Implement.** Path filters (:10, :21) and the `shared` area filter (:100-102) gain `'apps/krate-demo/fixture-plugin/**'`;
`build-windows` `TARGETS` (:559-596) gains `KrateDemoFixture krate_demo_fixture_tests` when `SHARED` or `INFRA` is true
(the fixture path sets `shared`); the manifest step (:629-681) adds `krate_demo_fixture_tests` to `SUITES` under the same
condition; the upload paths (:687-690) gain `build/VST3/Release/KrateDemoFixture.vst3/` (least common ancestor stays
`build/`, so the download into `build` restores `build/bin/` and `build/VST3/Release/`, the layout PD7 walks). Nothing in
`build-macos`, `build-linux`, `test-macos`, `test-linux`. Never commit, push or trigger.

**Verify.** Tooling lane: `npx --yes yaml@2.6.1 valid < .github/workflows/ci.yml`; `git diff a7bcea25 -- .github/workflows/ci.yml`
has hunks only in the path filters, `build-windows` and `test-windows` (SC-023; the `test-windows` job itself needs no
change when the manifest carries the suite: then its hunk count is zero, which also satisfies SC-023).

### T131 — Integration close: lints, SC-001 listing 3, greps, lanes.md with the PENDING-CI list

**Files:** `specs/krate-demo-phase3/evidence/lanes.md` (edit), new `specs/krate-demo-phase3/evidence/records/sc001-listing-3.json`,
`specs/krate-demo-phase3/evidence/records/integration-close.md`.

**FR / SC:** SC-001, SC-004, SC-010, SC-011, SC-020, SC-022, SC-023; the PENDING-CI list. Plan §6, §9 last paragraph.

**Run and record** (each quoted by its last line in `integration-close.md`):
- `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`,
  `node tools/lint-odr.js`, `node tools/lint-plugin-editor-baseline.js`, `node tools/lint-plugin-state-paths.js`,
  `node tools/lint-audio-thread-allocations.js` and its `--self-test`, `node tools/lint-option-menu-popup.js`,
  `node tools/lint-finite-bitmask.js`, `node tools/lint-nonfinite-symbols.js`, `node tools/lint-unordered-serialization.js`;
- `node apps/krate-demo/probes/checks/no-input-injection.mjs`, `no-ai-no-network.mjs` (each plus `--self-test`),
  `node --test apps/krate-demo/probes/checks/*.test.mjs`, `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`,
  `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs` (SC-004), `node apps/krate-demo/probes/checks/check-records.mjs`;
- SC-011: `grep -nE "pluginterfaces/|public.sdk/|vstgui|nlohmann" plugins/shared/src/presentation/presentation_contract.h plugins/shared/src/presentation/presentation_wire_codec.h` → 0 lines;
- SC-020: `grep -rn KRATE_DEMO_FIXTURE_PROBE_POPUPS apps/krate-demo/fixture-plugin --include=CMakeLists.txt` → only the probe core;
- SC-022: each SHA-256 in `P3-01` equals a fresh hash of its file under `records/P3-01/candidates/`;
- SC-023: `git diff a7bcea25 --stat` lists no `tools/run-clang-tidy.sh` and no `tests/test_helpers/` file;
- SC-001: `system-listing.mjs --out .../sc001-listing-3.json`, then `--compare` with listing 1 and with listing 2: both
  `identical` (all gates have run by now).

**lanes.md:** add "PENDING-CI list" (the only SC the Windows CI run alone proves):

| SC | Job(s) | Assertion that proves it |
|---|---|---|
| SC-018 | `build-windows` (`ci.yml:471`) | the "Compiler warning check" step is green on a log that compiled `krate_presentation_vst3`, `KrateDemoFixture`, `krate_demo_fixture_tests` and `shared_tests`; `KrateDemoFixture.vst3` is in the uploaded artifact |
| SC-018 | `test-windows` (`ci.yml:1666`) | the shard logs list every `[krate-demo][fixture]` non-hidden case and every `[presentation]` case as passed, each fixture case's `FIXTURE-BUNDLE` line naming `build\VST3\Release\` |

and `P3-12`'s two CI rows (`pending: CI build-windows`, `pending: CI test-windows`). Lane statuses stay as the main loop
set them. Any red line above is fixed in its owning file before this task returns.

### T132 — Stage 9b: the freeze and the lock (the last build task)

**Files:** `specs/krate-demo/contracts/presentation-api.md`, `plugins/shared/src/presentation/presentation_contract.h`,
`apps/krate-demo/contracts/presentation/lib/doc-requirements.mjs` (only if a draft marker is checked there), new
`apps/krate-demo/contracts/presentation/lib/lock.mjs`, `apps/krate-demo/contracts/presentation/lock.test.mjs`,
`apps/krate-demo/contracts/presentation/v1.lock.json`.

**FR / SC:** FR-066, FR-067, FR-069, FR-072, FR-075, FR-101, FR-102, DS11, SC-004, SC-024. Plan §1 9b, §3.10, §3.11 first
bullet (binding).

**STOP AND SURFACE until the lanes have run.** Read `specs/krate-demo/probes/results.md`: if any field of `P3-06`,
`P3-08` or `P3-09`, or `P3-11`'s Answer, still reads `pending: lane ...`, return "blocked": "run lanes W, T, P
(specs/krate-demo-phase3/evidence/lanes.md), then resume with args.retry_tasks [\"T132\"]". Also return "blocked" with the
finding when `P3-08` gives realisation (b) "blocks", or `P3-09` shows no menu in (b)'s frame, or `P3-09` shows an overlay
not captured (DS8 refuted), or `P3-11` refutes DS12 (FR-066, FR-102): the user rules first, and the ruling goes into the
spec's FR row before this task is retried.

**Failing test first.** `lock.test.mjs`: the manifest exists with `apiVersion {1,0}` and one row per locked file (the 15
schemas, `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/src/presentation/vst3/presentation_transport.h`);
every hash equals the file's SHA-256 after CRLF → LF; three cases with a one-byte change in a temp copy (a schema, the
contract header, the transport header) each fail the check. Run: red (no manifest).

**Implement.** Replace the three drafts in `presentation-api.md` with the measured text (FR-069 from `P3-06` and lane W's
half of `P3-11`; FR-101's rule from `P3-08` / `P3-09`, written as the v1 rule only on "does not block" with the menu in
the frame; the DS12 confirmation from `P3-11`), removing every `<!-- pending: lane ... -->` marker; apply to
`presentation_contract.h` every revision `P3-06`, `P3-08`, `P3-09`, `P3-11` require, each with its `P3-NN` comment (none
may be needed: say so per entry). Then, last: `lock.mjs --write` writes `v1.lock.json`; `lock.mjs` (no flag) checks.
Nothing edits the header or a schema after this (FR-075).

**Verify.** Node lane: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` green (lock, v0-remnants, wire,
invalid fixtures); `grep -n "setupGenericOptionMenu(true)" specs/krate-demo/contracts/presentation-api.md` and the
plugin-drawn tooltip sentence are in "Popups, tooltips and highlights" (SC-024); `node apps/krate-demo/probes/checks/check-records.mjs`
exits 0 (only `P3-12`'s CI rows still pending; `--final` closes after CI). The Group 13 closing gate then runs the
native lane (with `lint-odr` and clang-tidy `-Target krate-demo` / `-Target shared`) and the tooling lane on the frozen
tree.

---

## Coverage map (FR / SC → task)

| Id | Task(s) |
|---|---|
| FR-001 to FR-005, FR-010, FR-011 | T003, T060, T061, T062, T033 |
| FR-006, FR-008, FR-009 | T004, T057 |
| FR-007 | T032, T057, T065 |
| FR-012 | T001 (and each task's ODR search) |
| FR-013 to FR-019 | T005, T010 to T012, T020, T070, T112 (`P3-02`, `P3-13`, `P3-14`), T102 (FR-017 Profundum row, `P3-15`) |
| FR-020 to FR-025, FR-089, FR-091, FR-104 | T002, T030, T031, T050, T051, T064, T041, T123 |
| FR-026 to FR-029 | T002, T065, T080, T081, T090 |
| FR-030 to FR-041, FR-090, FR-093 | T053 to T056, T060, T061, T033 to T037 |
| FR-042 to FR-047 | T038, T060, T061 |
| FR-048, FR-049, FR-054 | T037, T042, T055 |
| FR-050 to FR-052 | T036, T057 |
| FR-053 | T032 to T041, T070 |
| FR-055 | T040, T101 (lane T) |
| FR-056 | T041 |
| FR-057 | T038, T091 |
| FR-058 | T039, T062 |
| FR-059, FR-105 | T032, T102 (lane P) |
| FR-060, FR-062 to FR-065, FR-108 | T063, T081, T100 (lane W), T123, T132 |
| FR-061 | T039, T056 |
| FR-066 | T020, T090, T132 |
| FR-067 to FR-075 | T121, T122, T123, T120, T132 |
| FR-076 to FR-078 | T020, T111, T112 |
| FR-079 to FR-081 | T006 |
| FR-082 to FR-084 | T007 |
| FR-085 | T008, T051, T064 |
| FR-086 | T130 |
| FR-087, FR-088 | the native lane of every group; T131 |
| FR-101, FR-102 | T123 (draft), T132 |
| FR-103 | T003, T060, T063, T033, T100 |
| FR-106 | T020, T042, T070 |
| FR-107 | T100 to T103 |
| FR-109 | every task (rule 1, rule 6) |
| SC-001 | T001, T003, T131 |
| SC-002, SC-005, SC-006, SC-009, SC-020 | the native lane of Groups 6 to 13 over T032 to T041; T131 (SC-020 grep) |
| SC-003, SC-021 | the native lane over T030; T123 (SC-021 grep) |
| SC-004, SC-022 | T031, T042, T120, T122, T123, T132, T131 |
| SC-007 | T091 |
| SC-008 | T101 (lane T, main loop) |
| SC-010 | T006, T007, T008, T111; the closing native lane (clang-tidy) |
| SC-011 | T002, T131 |
| SC-012 | T111, T112, T132 (`--final` after CI) |
| SC-013 | T010 to T012, T020 |
| SC-014 | T102 (lane P, main loop) |
| SC-015 | T100 (lane W, main loop) |
| SC-018 | T130; PENDING-CI (T131) |
| SC-019 | T090 |
| SC-023 | T007, T130, T131 |
| SC-024 | T123, T132 |
