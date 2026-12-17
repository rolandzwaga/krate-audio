# Tasks: Krate Demo Phase 3, VST3 Integration Proof of Concept and Contract v1 Freeze

**Spec:** `specs/krate-demo-phase3/spec.md` (DS1 to DS14, FR-001 to FR-118, SC-001 to SC-029, Clarifications Q1 to Q8,
LANES, R-OPT) · **Plan:** `specs/krate-demo-phase3/plan.md` (PD1 to PD19, §1 to §13, "Decisions needed" R-1 to R-4,
Review notes; revised 2026-12-15 for R-OPT and the second review)
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 3 (lines 813-863; outcomes 843-861, "Does NOT" 863); Cross-Cutting
Constraints (2082-2149); Removed by Ruling (2041-2080).
**Base for every diff, scope and timing reach:** `a7bcea25`. HEAD at writing: `a97a2f45` (docs only on top; `spec.md`
and `plan.md` modified, uncommitted).
**Status:** DRAFT task list, regenerated 2026-12-16 from the revised plan; it replaces the 2026-12-15 list, which was
written before R-OPT. Nothing implemented. Platform: Windows only (FR-109). The user discussed the Presentation API and
cleared the build (2026-12-16); R-1 to R-4 were ruled by the main loop under the user's overnight authority, each as
the plan recommends (plan §13).

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks in parallel: every task in it creates or edits only files
  that no other task of the group touches, and none of them builds. Every other group is **sequential**: its tasks run
  one after another, in the order listed.
- Each task section is the executor's binding instruction: files, the failing test to write first (file, case name,
  assertions), the implementation, and the lane that verifies it. Where `plan.md` holds a table, a signature block or
  a JSON shape, the task names that section, and the section binds the task as if copied here. A task never changes an
  FR or an SC.
- Canonical order: **failing test → implement → zero warnings → tests pass.** Scaffold tasks (T003, T004, T050) freeze
  every header, so tests (G7) and implementations (G8, G9) can be written in parallel. Each red-test task carries an
  **EXPECTED RED** line naming the cases that stay red and the task that turns each green; the gate reporter counts
  exactly those as green. A red test fails by an assertion, never by a crash: every pointer a test dereferences is
  first checked with `REQUIRE(p != nullptr)`, and every stub returns a safe value.
- **Probe exemption.** The transport evaluation (G4, T040) is the measurement the spec calls the transport evaluation
  (FR-013 to FR-019); its tasks state the question, the procedure and the entry they write (`P3-01`). They are still
  zero-warning code, and their cases still assert.
- Never commit, never push, never trigger CI. Those are the user's steps.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `krate_presentation_vst3`, `KrateDemoFixture`, `KrateDemoFixtureProbe`, `krate_demo_host_spike`
  (plan PD2). **`test_targets`:** `krate_demo_fixture_tests`, `shared_tests`. **`plugins_touched`:** EMPTY (no product
  plugin changes, plan §9; `plugins/shared/` is shared code, never a plugin). `Profundum` is never a native target:
  only lane P builds it (FR-105). `krate_presentation_vst3` first exists after T050 (G6): the gates of G1 to G5 report
  it as "not yet created (later group)".
- **Build tree.** The main loop passes `args.build_tree` = `{ dir: "build/krate-demo-probes", configure: <PD1
  command> }`, the command quoted verbatim in rule 7. Every build, gate and single-case run of this phase uses that
  tree, except T005 (`build/krate-demo-off`, temporary), T121 (`build-asan`) and the `build/windows-ninja` reconfigure
  in T161 (configure only).
- **The orchestrator lane skips this phase:** `apps/krate-demo/package.json` does not exist and this phase creates none.
  Every task that writes `.mjs` or JSON runs its own node checks (the node lane, below); T161 runs all of them once.
- **This phase adds the first C++ test executable under `apps/krate-demo/`** (`krate_demo_fixture_tests`, FR-006).
  T010 extends the scan roots of `tools/affected-tests.js`, `tools/tidy-changed-files.js` and
  `tools/header-consumers.js` (each with its self-test), and T011 adds the native target `krate-demo` to
  `tools/run-clang-tidy.ps1`. `tools/run-clang-tidy.sh` is **not** changed: FR-082 and SC-023 (Windows-only ruling,
  FR-109) forbid it, and that ruling overrides the generic "both scripts" instruction.
- **Planned stops.** T001 (rulings R-1 to R-3 not recorded), T040 (DS1: candidate (a) refuted), T120 and T154 (DS12
  refuted, FR-066), T122 (bundle check blind, risk R15), T170 (until lanes W, T, P have run). T170 is the only task of
  G17, the last group, so the stage returns BLOCKED after G16's gate. The main loop runs lanes W, T, P (in that order,
  alone; `specs/krate-demo-phase3/evidence/lanes.md`), then resumes the build stage with `resumeFromRunId`,
  `args.retry_tasks: ["T170"]` and `args.retry_epochs: {"G17": 2}` (`.claude/workflows/krate-demo-phase.js:75-81`;
  `groupKey` takes the text before " — "). G17's gate is the workflow's closing gate on the frozen tree.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change: root `CMakeLists.txt` (the option block and the fixture
   `add_subdirectory` only), `cmake/KratePresentationApi.cmake` (new), `plugins/shared/CMakeLists.txt`,
   `plugins/shared/src/presentation/**`, `plugins/shared/tests/CMakeLists.txt`,
   `plugins/shared/tests/test_presentation_vst3.cpp`, `plugins/shared/tests/presentation_wire_codec_isolation.cpp`,
   `plugins/shared/tests/test_presentation_contract.cpp`, `apps/krate-demo/fixture-plugin/**`,
   `apps/krate-demo/contracts/presentation/**`, `apps/krate-demo/probes/host-spike/**`,
   `apps/krate-demo/probes/checks/**`, `apps/krate-demo/probes/driver/probe-driver.mjs` and its test,
   `specs/krate-demo/contracts/presentation-api.md`, `specs/krate-demo/probes/results.md`,
   `specs/krate-demo/probes/records/P3-*/**`, `specs/krate-demo-phase3/**`, `.github/workflows/ci.yml`, and the tools
   named in T010 to T013 and T041. Never a file under `plugins/<product>/`, `tests/test_helpers/` (SC-023), `extern/`,
   `dsp/`, or `tools/run-clang-tidy.sh`. Every `specs/krate-demo-phase1/` and `specs/krate-demo-phase2/` file is history
   and is never edited (FR-074).
2. **Never the user's real setup.** A plugin is loaded only from the build tree by explicit path (PD7, FR-059). Every
   editor-opening case holds `Krate::TestSupport::ScopedSettingsDirRedirect` (`tests/test_helpers/scoped_settings_dir.h:65`)
   and opens headless with `attached(nullptr, nativePlatformType())` (`tests/test_helpers/editor_lifecycle_harness.h:87`,
   :109), after `ensureVstguiInitialized()` (:63). `FixtureEditor` never calls `enableZoom`
   (`plugins/shared/src/ui/krate_vst3_editor.h:44`). Test output goes to a directory under
   `std::filesystem::temp_directory_path()` that the case creates and removes (FR-009). Agent scratch output goes under
   `F:/tmp/krate-demo-phase3/`, gate output under `F:/tmp/gate/`. Every tree configured in this phase has
   `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF` (FR-112); `build/windows-x64-release` is never
   configured, and it is never configured ON.
3. **Never a lane that needs the user or the main loop.** No agent builds a product plugin bundle (`Profundum`, ...),
   runs pluginval, `tools/gen-screenshots.js`, `tools/run-cpu-tests.js` without `--check` (T011 only), a desktop window
   or a recorder, lane W, T or P, or a CI trigger. Those are main-loop steps in
   `specs/krate-demo-phase3/evidence/lanes.md` (T133, T161).
4. **No AI inside, no network.** Nothing added calls a model, a speech service or an MCP library; no C++ or `.mjs` file
   opens a socket other than the spike's existing stdio channel; no `fetch`, no `node:http(s)`, `node:net`, `node:tls`,
   `node:dgram` import; no `http://` or `https://` string in any `.mjs` or `.json` under `specs/krate-demo-phase3/evidence`
   or the fixture (the `url-non-local` rule of `apps/krate-demo/probes/checks/no-ai-no-network.mjs` scans them from
   T014 on): a document URL goes in `lanes.md` or a task note, never in a script. The only network-capable step is
   `npm ci --prefix apps/krate-demo/contracts` (Phase 2's lockfile, already on disk), outside every gate.
5. **Semantic, never positional; no input injection.** No coordinate in the fixture schema, a wire document, a spike RPC
   method (PD10) or a record field that drives behaviour. Internal rectangles (overlay placement, the tooltip rect, the
   menu's `where`) never leave the plugin. No `SendInput`, no synthesised VSTGUI event: no member call of
   `onMouseDown(` / `onMouseUp(` / `onMouseMoved(` / `onKeyDown(` / `onKeyUp(`, of `dispatchEvent(`,
   `dispatchEventToChildren(`, `dispatchEventToSubViews(`, `on*Event(` or `onMouseEvent(`, and no `platformOnEvent(` /
   `platformOnMouse*(` call (plan §6; an override definition and a qualified base call such as
   `CViewContainer::onMouseDown(...)` are fine).
6. **Zero warnings.** C++: `krate_plugin_set_warnings` for the fixture targets (`cmake/KratePlugin.cmake:435`); the
   inline `/W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458` set for `krate_presentation_vst3` and the isolation TUs
   (plan §3.2, §3.16). `node tools/check-build-warnings.js <log>` exits 0 on a log that compiled the changed TUs. Never a
   suppression without a one-line reason on the same line. Presentation code is Windows-only and has no portability
   requirement (FR-117); `plugins/shared/src/presentation/**` still uses only the SDK's `pluginterfaces` and the
   standard library (plan §3.2), and, because `tools/lint-nonfinite-symbols.js` scans `plugins/` and the SDK flags carry
   `/fp:fast`, never `std::isnan` / `std::isfinite` / an infinity constant (plan §3.2 "Non-finite"). Fixture and spike
   code may call Win32.
7. **One heavy job at a time.** The phase tree is configured once (T002) with plan PD1's command, verbatim:
   `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF`.
   Builds: `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target <t> -- -m:2 /nr:false`.
   Gates: `--share 4`. A command that can pass 270 s runs detached with its output in a log under `F:/tmp/gate/`; the
   task waits in calls of at most 270 s and reads only the log's last line between waits. Tasks of a [P] group never
   build; a sequential task may run one capped build of its own targets.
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
10. **Namespaces.** The contract lives in `Krate::Plugins::Presentation`
    (`plugins/shared/src/presentation/presentation_contract.h:18`). Plan §3.2's code blocks write
    `Krate::Presentation`; that is a slip: all new shared code goes in `Krate::Plugins::Presentation`, the codec in
    `Krate::Plugins::Presentation::Wire`. Fixture code goes in `Krate::DemoFixture`, fixture test support in
    `Krate::DemoFixture::Test`.
11. **The demo-file format does not exist yet** (Phase 7): no task touches `FORMAT.md` or a demo-file example (spec
    "Contracts", :1150).
12. **The Presentation API adds nothing to the audio path.** No processor `process()` of any product changes; the fixture
    processor includes no presentation header and no `<mutex>` (FR-003); no presentation operation changes a parameter
    (FR-040); the Presentation API holds no parameter state (the snapshot holds only `elementState` fields,
    `common.schema.json:96-108`).

### Lanes (referenced by every task)

- **Native lane** (the workflow's gate agent runs it after each group whose files reach it; `krate-demo-phase.js:639-689`):
  `node tools/header-consumers.js --tag '[krate-demo-gate]'`; one capped build of every native and test target;
  `node tools/check-build-warnings.js`; `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' <test exes>`;
  the plugin lints (this phase touches `plugins/shared`); at the close `node tools/lint-odr.js` and
  `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo` / `-Target shared` with
  `-BuildDir build/windows-ninja -Jobs 4`, on the database T161 prepared (PD15).
- **Single-task native check** (sequential tasks only): one capped build of the task's own targets to
  `F:/tmp/gate/krate-demo-phase3-<task>-build.log`, then `node tools/check-build-warnings.js` on it, then the task's own
  cases by name.
- **Node lane** (each task that writes `.mjs` / JSON runs it itself): `node --check <file>` for every `.mjs` written;
  `npm ci --prefix apps/krate-demo/contracts` once if `node_modules` is missing; then the task's `node --test <files>`
  command; read the `# pass` / `# fail` lines.
- **Tooling lane** (the workflow runs it for groups that touch `tools/*.js` or `.github/`): `node --check`, each tool's
  `--self-test` or test, `npx --yes yaml@2.6.1 valid < .github/workflows/ci.yml`, `node tools/lint-serial-test-runs.js`,
  `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`.
- **Main-loop lanes** (never an agent): W (window, popups, capture; SC-015), T (timing; SC-008), P (Profundum not
  supported; SC-014), run in the order W, T, P between G16 and T170 (plan §1, §10); CI (SC-018, the CI halves of SC-027 /
  SC-028 / SC-029; the user).

### Deviations from the plan's text, with reasons (binding on every task)

- **Evaluation layout (DS1, FR-013).** FR-013 lets only the chosen candidate reach `plugins/shared/src/presentation/vst3/`,
  so the fixture scaffold (T003) does not link `krate_presentation_vst3` and the shared library is scaffolded only after
  `P3-01` (T050). The three candidates share one evaluation-only responder (`fixture_candidate_responder.{h,cpp}`) and
  one fixture-local interface pair, `IFixtureCandidateTransport` / `IFixtureCandidateEventReceiver`
  (`fixture_candidate_transport.{h,cpp}`, fixture-local IIDs, never `kPresentationInterfaceUuid`; plan §3.5 row (a)).
  The candidate methods are named `invokeCandidateOperation` / `setCandidateEventReceiver` /
  `onCandidateEventDocument` (the same shape as plan §3.2, distinct names), so `FixtureController` can implement the
  candidate interface and the shipped `IPresentationTransport` side by side from T050 to T100 without one override
  serving both. Candidate (a)'s forwarding code lives in `fixture_candidate_a.{h,cpp}`, (b) in
  `fixture_candidate_message.{h,cpp}`, (c) in `fixture_candidate_view.{h,cpp}`, each reached through a one-line hook
  T003 writes into `FixtureController` / `FixtureEditor`, so T031 to T033 are file-disjoint. (c)'s interface object is
  answered by `FixtureEditor::queryInterface` through that hook: the interface is queried on the `IPlugView` and lives
  with the view, which is what plan §3.5 row (c) measures.
- **Port of candidate (a) (plan §3.5 "Port of candidate (a)").** The plan ports in stage 3 and re-measures at stage 4.
  Here the port and the re-measure are one task, T100, after the provider and both adapters exist (G9): before them the
  shipped interface has no provider to answer the eight checks, and the candidate case must stay green in every gate
  between. The result is the same record: `rows.jsonl` from the shipped interface, host adapter and provider, and the
  stage-2 rows kept as `rows-stage2.jsonl`.
- **Case files.** The candidate (a) case is written as `KrateDemoFixture_TransportCandidateA` in
  `tests/fixture_transport_checks_test.cpp`; T100 renames the case to `KrateDemoFixture_TransportChecks` in the same
  file (plan §7.1 puts it in `fixture_transport_test.cpp`, which holds FR-089 and FR-056, written in parallel by T071).
- **`fixture_view_host.h` (new, T003).** The provider applies changes through an abstract `FixtureViewHost` that the
  controller implements over its views, so the provider (T090) and the controller (T091) are written in parallel.
- **`fixture_test_access.cpp` (new, T004).** The test-only definition of `FixtureTestAccess` (plan §3.3 "Seams compiled
  for tests only") gets its own file.
- **Invalid wire fixtures' Ajv check** goes in a new `apps/krate-demo/contracts/presentation/invalid-fixtures.test.mjs`
  (T061), so Phase 2's `presentation-wire.test.mjs` is edited only in G15.
- **Phase 1 checkers (plan stage 5 and 6) move to G2** (T014, T015): the new roots and the isolation allowance then
  bind the fixture, the transport and the lane scripts from their first line.
- **Record files.** Plan §7.4 names one `sc-027-028-guards.txt`; it is written by T041 and appended by T122 and T161.
  The SC-019 script is version-neutral and runs twice (T120, early; T154, the run of record), as plan §7.4 says.
- **The integration group (G16) precedes the freeze (G17).** FR-075 makes the freeze the last build task, and plan §1
  makes it its own last group. The lints of the integration group are repeated by G17's closing gate on the frozen tree.

---

## Dependency overview

```
G1  (seq)  T001 rulings check + ODR + listing script + listing 1 · T002 option, guard module, Phase 2 tests behind the
           option, phase tree · T003 fixture scaffold (stage-2 shape) · T004 fixture test scaffold · T005 SC-026 OFF tree
G2  [P]    T010 reach tools · T011 tidy .ps1 / run-cpu-tests --bin / popup lint · T012 guard lint · T013 bundle check
           T014 input-injection + no-AI checkers · T015 spike isolation + driver methods · T016 evidence helper scripts
G4  [P]    T030 evaluation responder · T031 candidate (a) · T032 candidate (b) · T033 candidate (c)
G5  (seq)  T040 P3-01, copy + delete (b)/(c)  (STOP if (a) is refuted: DS1) · T041 commit-gate wiring, SC-027/028 record
G6  (seq)  T050 shared library scaffold, contract additions, fixture link, shipped interface beside the candidate
G7  [P]    T060 shared [presentation][vst3] cases · T061 invalid wire fixtures · T062..T071 fixture cases (red)
           T072 fixture-isolation.test.mjs
G8  [P]    T080 codec · T081 response stream + IID derivation · T082 processor · T083 tracker + snapshot · T084 dispatcher
           T085 UI-thread check, seams, tracked mutex, live objects · T086 overlays · T087 test support
G9  [P]    T090 provider · T091 controller · T092 editor · T093 probe popups · T094 controller adapter · T095 host adapter
G10 (seq)  T100 port of candidate (a): TransportChecks, delete the candidate interface and responder, re-measure P3-01
G11 (seq)  T110 spike presentation RPC, teardown, CMake gating
G12 (seq)  T120 spike-headless.mjs + early DS12 check · T121 SC-007 ASan · T122 SC-028 positive control, SC-002 list
G13 [P]    T130 lane-w-window.mjs · T131 lane-t-timing.mjs · T132 lane-p-profundum.mjs · T133 lanes.md
G14 (seq)  T140 check-records P3 rules · T141 P3 entries in results.md
G15 (seq)  9a: T150 v0-remnant check · T151 C++ v1 identity · T152 wire schemas v1 · T153 presentation-api.md v1 (drafts)
           T154 SC-019 run of record (P3-11 headless half)
G16 (seq)  T160 ci.yml (written, NOT pushed) · T161 integration close, PENDING-CI, lanes.md
           ── stage returns BLOCKED at T170; main loop: lanes W, T, P (alone, in that order); FR-066 stop on a refutation ──
G17 (seq)  T170 9b: the freeze and the lock (the last build task)
```

(There is no G3: the numbering keeps task ids stable against the 2026-12-15 list where the content survived.)

---

## G1 — Foundation (sequential)

### T001 — Rulings check, ODR record, system-location listing script, SC-001 listing 1

**Files:** `specs/krate-demo-phase3/evidence/records/odr-search.md` (new),
`specs/krate-demo-phase3/evidence/system-listing.mjs` (new), `specs/krate-demo-phase3/evidence/records/sc001-listing-1.json`
(new).

**FR / SC:** FR-012, SC-001 (first of three listings). Plan §6 "Never the user's setup", §12, §13 "Decisions needed".

**STOP AND SURFACE first.** Read the spec's FR rows and Clarifications. Proceed only if all hold:
1. R-1 (the ON tree for clang-tidy's compile database), R-2 (the shape of CI's ON configuration) and R-3 (the OFF tree
   for SC-026) are recorded as rulings in plan §13 "Decisions needed" (the main loop's 2026-12-16 rulings count).
2. R-2 is encoded in the spec rows FR-077, FR-086 (bullets 2 to 4) and SC-018 (plan PD19, §13 R-2: "the ruling is
   written into those three spec rows before `tasks.md` is generated"). With the recommendation ruled, FR-077's job
   list names `presentation-windows`, and FR-086 / SC-018 describe the in-place ON job instead of the bundle upload.
3. Every ruling equals the plan's recommendation. A different ruling changes these tasks, which the main loop rewrites
   first: R-1 → T016 (`tidy-vacuity-check.mjs`), T161; R-2 → T133, T140, T141, T160, T161; R-3 → T005.
Otherwise return "blocked", naming each missing ruling or row. R-4 changes no task (plan §13: no change to
`tools/pre-pr-check.js` in Phase 3).

**Failing check first.** `node specs/krate-demo-phase3/evidence/system-listing.mjs --out F:/tmp/krate-demo-phase3/x.json`
fails (the file does not exist). Record the line in notes.

**Implement.**
1. ODR search (rule 9) at HEAD (`git rev-parse HEAD`) for every name of plan §12 and these additions:
   `IFixtureCandidateTransport`, `IFixtureCandidateEventReceiver`, `invokeCandidateOperation`,
   `setCandidateEventReceiver`, `onCandidateEventDocument`, `FixtureCandidateResponder`, `FixtureViewHost`,
   `FixtureViewState`, `FixtureSession`, `FixtureRecordingReceiver`, `FixtureBundleLocation`, `FixtureIssuerResult`,
   `FixtureIssuerOptions`, `FixtureTransportReply`, `FixtureQueuedOperation`, `FixtureSnapshotData`, `FixtureLockStats`,
   `FixtureLiveKind`, `Ds7Mode`, `DemoFixture`, `PresentationHostEventReceiver`, `Decoded`,
   `encodePresentationRequest`, `decodeActionRequest`, `invokePresentationOperation`, `setPresentationEventReceiver`,
   `presentationIidLongs`, `presentationReceiverIidLongs`, `kMaxRequestBytes`, `kPresentationEventReceiverUuid`,
   `registerPresentationMethods`, `presentationStop`, `presentationWireCodecIsolationProbe`. Expected: 0 hits each
   (`Decoded` may hit an unrelated identifier: quote every hit and its namespace). Write the commands and results to
   `odr-search.md`, with a section "UUIDs and class IDs" that T003, T050 and T151 append to.
2. `system-listing.mjs --out <file>`: imports `protectedRoots` and `listRoots` from
   `apps/krate-demo/probes/driver/launch-env.mjs` (:169, :186) and `compareListings` (:288); writes a recursive listing
   (path, size, mtime) of every protected root, which covers the SC-001 locations (`%LOCALAPPDATA%\Programs\Common\VST3`,
   `%CommonProgramFiles%\VST3`, `%ProgramData%\Krate Audio`, `%APPDATA%\Krate Audio`) and two more. Flag
   `--compare <a.json> <b.json>` prints `identical` or the differing paths and exits 0 only on `identical`. Reads no
   stdin; writes only the `--out` file.
3. Run it once now, before any build of this phase:
   `--out specs/krate-demo-phase3/evidence/records/sc001-listing-1.json`.

**Verify.** `node --check` on the script; the listing file exists and names every protected root; `--compare` of the
file with itself prints `identical`.

**Lane.** Node lane (this task only).

### T002 — Root option, Windows-only guard module, Phase 2's presentation tests behind the option, phase tree

**Files:** `CMakeLists.txt` (edit), `cmake/KratePresentationApi.cmake` (new), `plugins/shared/tests/CMakeLists.txt`
(edit), `apps/krate-demo/fixture-plugin/tests/presentation-option.test.mjs` (new),
`specs/krate-demo-phase3/evidence/records/sc-025-option.txt` (new).

**FR / SC:** FR-110, FR-111 (Phase 2 half), FR-112, SC-025, SC-026 (ON half). Plan PD1, PD13, §3.1 (first and second
blocks, binding), §3.16 (binding), §7.3 row `presentation-option.test.mjs` (binding).

**Failing test first.** `presentation-option.test.mjs` (node:test, `node:` modules only; `spawnSync` of
`"C:/Program Files/CMake/bin/cmake.exe"` with an argument array, no shell). Cases:
1. `-DKRATE_PRESENTATION_API=ON -DWIN32=OFF -DCMAKE_SYSTEM_NAME=Linux -P cmake/KratePresentationApi.cmake` exits non-zero
   and its stderr contains `Windows-only`;
2. the same with `-DWIN32=ON` exits 0;
3. `-DKRATE_PRESENTATION_API=OFF -DWIN32=OFF -DCMAKE_SYSTEM_NAME=Linux -P ...` exits 0;
4. root `CMakeLists.txt` has a line starting `option(KRATE_PRESENTATION_API ` whose last word before `)` is `OFF`;
5. the module contains `FATAL_ERROR`;
6. no root or nested `CMakeLists.txt` or `*.cmake` file (walk from the repo root, skipping `build*`, `extern`,
   `node_modules`, `.git`) contains the token `VSTWORK_BUILD_KRATE_DEMO` not followed by `_PROBES`: 0 hits;
7. in `apps/krate-demo/fixture-plugin/CMakeLists.txt`, the line `add_subdirectory(tests)` lies between an
   `if(VSTWORK_BUILD_TESTS)` line and its `endif()`.
Run `node --test apps/krate-demo/fixture-plugin/tests/presentation-option.test.mjs`: cases 1 to 5 and 7 fail.
**EXPECTED RED:** case 7 until T003.

**Implement.**
1. Root `CMakeLists.txt`: plan §3.1's first block, verbatim, directly after `option(ENABLE_ASAN ...)` (:141): the
   comment, `option(KRATE_PRESENTATION_API ... OFF)`, `include(${CMAKE_SOURCE_DIR}/cmake/KratePresentationApi.cmake)`.
   Not the `add_subdirectory` block (T003).
2. `cmake/KratePresentationApi.cmake`: plan §3.1's second block, verbatim (runnable alone with `cmake -P`).
3. `plugins/shared/tests/CMakeLists.txt` (plan §3.16, Phase 2's half): remove `test_presentation_contract.cpp` from the
   `add_executable(shared_tests ...)` list (:40); remove `KRATE_PRESENTATION_WIRE_DIR=...` from the shared
   `target_compile_definitions` (:98, keep the rest of that call); remove the isolation target block (:121-131). Add,
   after the existing link and option lines and before `catch_discover_tests` (:154), this block (plan §3.16 without
   the Phase 3 items, which T050 adds):
   ```cmake
   # Krate Demo (FR-111, user ruling R-OPT): presentation cases exist only in a Windows presentation build.
   if(KRATE_PRESENTATION_API)
       target_sources(shared_tests PRIVATE
           test_presentation_contract.cpp)   # Krate Demo Phase 2 (FR-060)
       target_compile_definitions(shared_tests PRIVATE
           KRATE_PRESENTATION_WIRE_DIR="${CMAKE_SOURCE_DIR}/apps/krate-demo/contracts/presentation")
       foreach(_iso presentation_contract_isolation)   # SC-011; T050 adds presentation_wire_codec_isolation
           add_library(${_iso} OBJECT ${_iso}.cpp)
           target_include_directories(${_iso} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
           target_compile_features(${_iso} PRIVATE cxx_std_20)
           target_compile_options(${_iso} PRIVATE /W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458)   # shared_tests' flags
           add_dependencies(shared_tests ${_iso})
       endforeach()
   endif()
   ```
4. Configure the phase tree once with rule 7's command. Build `shared_tests` capped; `check-build-warnings` exits 0.
   `build/krate-demo-probes/bin/Release/shared_tests.exe --list-tests "[presentation]"` (a listing, no case runs) lists
   the Phase 2 cases: record the count.
5. `sc-025-option.txt`: the `KRATE_PRESENTATION_API:BOOL=ON` line of `build/krate-demo-probes/CMakeCache.txt`; the
   result of reading `build/windows-x64-release/CMakeCache.txt` for `KRATE_PRESENTATION_API` (no entry, or OFF; read
   only, never configured); the T002 listing count of step 4 ("ON tree: Phase 2 `[presentation]` cases present").

**Verify.** `node --test apps/krate-demo/fixture-plugin/tests/presentation-option.test.mjs`: cases 1 to 6 pass, case 7
red as documented. `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` still passes. Single-task native
check of step 4.

### T003 — Fixture plugin scaffold (stage-2 shape), root `add_subdirectory`, SC-001 listing 2

**Files:** `CMakeLists.txt` (edit: plan §3.1's third block), new under `apps/krate-demo/fixture-plugin/`:
`CMakeLists.txt`, `tests/CMakeLists.txt` (a one-line placeholder comment; T004 fills it), `resources/editor.uidesc`,
`src/fixture_ids.h`, `src/fixture_entry.cpp`, `src/fixture_view_host.h`, `src/fixture_candidate_transport.{h,cpp}`, and
`.h` + `.cpp` for `fixture_processor`, `fixture_controller`, `fixture_editor`, `fixture_provider`,
`fixture_ui_dispatcher`, `fixture_operation_tracker`, `fixture_snapshot`, `fixture_overlays`,
`fixture_ui_thread_check`, `fixture_test_seams`, `fixture_live_objects`, `fixture_probe_popups`,
`fixture_candidate_responder`, `fixture_candidate_a`, `fixture_candidate_message`, `fixture_candidate_view`;
`specs/krate-demo-phase3/evidence/records/odr-search.md` (append),
`specs/krate-demo-phase3/evidence/records/sc001-listing-2.json` (new).

**FR / SC:** FR-001 to FR-005 (structure), FR-010, FR-011, FR-103 (targets), FR-111, DS5, DS6, DS13; SC-020 (definition
placement). Plan §3.1 (third block), §3.3 (CMake block and Sources table, binding), §3.4, §3.5 row (a).

**Failing check first.** `--target KrateDemoFixture` in the phase tree fails as an unknown target. Record it.

**Implement.**
1. Root `CMakeLists.txt`: plan §3.1's third block (`if(KRATE_PRESENTATION_API) add_subdirectory(apps/krate-demo/fixture-plugin) endif()`),
   after the plugin subdirectories (:651-659).
2. `apps/krate-demo/fixture-plugin/CMakeLists.txt`: plan §3.3's CMake block, verbatim, with two stage-2 changes, each
   carried by a comment naming the task that reverts it:
   - the core's link line is `PUBLIC sdk vstgui_support KratePluginsShared` (no `krate_presentation_vst3` until T050:
     FR-013, `# T050 adds krate_presentation_vst3 after P3-01`);
   - `_fixture_core_sources` also lists `src/fixture_candidate_transport.cpp src/fixture_candidate_responder.cpp
     src/fixture_candidate_a.cpp src/fixture_candidate_message.cpp src/fixture_candidate_view.cpp` with
     `# transport evaluation (P3-01); (b)/(c) removed by T040, the rest by T100`.
   The `FATAL_ERROR` guard comes first; no `install(`, `POST_BUILD`, `add_custom_command`, `krate_plugin_install_`
   (FR-002); `KRATE_DEMO_FIXTURE_PROBE_POPUPS` appears only in `target_compile_definitions(krate_demo_fixture_probe_core ...)`
   (SC-020); `fixture_probe_popups.cpp` only in the probe core's `target_sources`; `add_subdirectory(tests)` inside
   `if(VSTWORK_BUILD_TESTS)`.
3. `fixture_ids.h`: class IDs for both variants (four FUIDs: processor and controller per variant, each from
   `node -e "console.log(require('crypto').randomBytes(16).toString('hex'))"`, appended to `odr-search.md`), names
   "KrateDemoFixture" / "KrateDemoFixtureProbe" under `#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS`, `kGainId = 0`,
   `kBypassId = 1`, `inline constexpr std::int64_t kFixtureSchemaRevision = 1;`. `fixture_entry.cpp`: complete factory
   (`BEGIN_FACTORY_DEF` ... both classes, `kVstAudioEffectClass` with category `Fx`, version "0.1.0").
4. `fixture_candidate_transport.h` (frozen until T100 deletes it): in `Krate::DemoFixture`,
   `class IFixtureCandidateEventReceiver : public Steinberg::FUnknown` with
   `virtual void PLUGIN_API onCandidateEventDocument(const Steinberg::char8* json, Steinberg::int32 bytes) = 0;` and
   `class IFixtureCandidateTransport : public Steinberg::FUnknown` with
   `virtual Steinberg::tresult PLUGIN_API invokeCandidateOperation(const Steinberg::char8* operationName, const Steinberg::char8* request, Steinberg::int32 requestBytes, Steinberg::IBStream* response) = 0;`
   and `virtual Steinberg::tresult PLUGIN_API setCandidateEventReceiver(Steinberg::FUnknown* receiver) = 0;`, each with
   `static const Steinberg::FUID iid;` and `DECLARE_CLASS_IID` (`pluginterfaces/base/funknown.h:69-77`) from 16 fresh
   random bytes per interface (read big-endian in groups of four, plan PD4's rule; appended to `odr-search.md`; never
   the bytes of `kPresentationInterfaceUuid`). `fixture_candidate_transport.cpp`: the two `DEF_CLASS_IID` lines (:77).
5. `fixture_view_host.h` (frozen): `struct FixtureViewState { std::string selectedTab; bool editorOpen = false; bool
   controlsPageVisible = false; bool modePopupOpen = false; std::vector<std::string> highlighted; bool tooltipShown =
   false; double gainSliderValue = 0.0; bool probeNativePopupOpen = false; bool probeGenericPopupOpen = false; };`
   (`gainSliderValue` is read only by `KrateDemoFixture_AutomationDuringPresentation`; no state comparison reads it) and
   `class FixtureViewHost` with pure virtual `noexcept` methods `bool viewsExist() const`,
   `void selectTab(std::string_view tabId)`, `void openModePopup()`, `void closeModePopup()`,
   `void showHighlight(std::string_view elementId, std::string_view style)`, `void clearHighlight(std::string_view elementId)`,
   `void showTooltip()`, `void hideTooltip()`, `bool openProbePopup(std::string_view elementId)` (false in the standard
   build; may block inside `popup()` in the probe build), `void closeProbePopup(std::string_view elementId)`,
   `FixtureViewState readViews() const`; protected non-virtual destructor.
6. Frozen public declarations (the implementation tasks may add private members and private helpers to their own files
   only; the names below never change, except where T050 or T100 changes them as written there):
   - `fixture_processor.h`: `class FixtureProcessor : public Steinberg::Vst::AudioEffect` with
     `static Steinberg::FUnknown* createInstance(void*)`, `initialize`, `setBusArrangements`, `setupProcessing`,
     `setActive`, `process`, `getState`, `setState` overrides; private `std::atomic<float> appliedGain_{1.0f}`,
     `std::atomic<std::uint64_t> processCalls_{0}`, `float gain_ = 1.0f`, `bool bypass_ = false`;
     `friend struct FixtureTestAccess;`. Includes no presentation header and no `<mutex>` (FR-003).
   - `fixture_controller.h` (stage-2 shape): `class FixtureController : public Steinberg::Vst::EditControllerEx1,
     public IFixtureCandidateTransport, public VSTGUI::VST3EditorDelegate, private FixtureViewHost` with
     `DEFINE_INTERFACES DEF_INTERFACE(IFixtureCandidateTransport) END_DEFINE_INTERFACES(EditControllerEx1)
     DELEGATE_REFCOUNT(EditControllerEx1)` (as `plugins/vorago/src/controller/controller.h:110-114`); public
     `static Steinberg::FUnknown* createInstance(void*)`, `initialize`, `terminate`, `setComponentState`, `createView`,
     `createCustomView`, `didOpen`, `willClose`, `notify` (candidate (b) hook), `invokeCandidateOperation`,
     `setCandidateEventReceiver`, `void onUiTick() noexcept`, `std::thread::id uiThread() const noexcept`; private
     `std::thread::id uiThread_`, `std::string uidescPath_ = "editor.uidesc"`,
     `std::unordered_map<std::string, VSTGUI::CView*> views_`, `VSTGUI::VST3Editor* editor_ = nullptr`,
     `FixtureUiThreadCheck uiCheck_`, `std::unique_ptr<FixtureProvider> provider_`,
     `FixtureLiveToken<FixtureLiveKind::Transport> live_`, and the evaluation members
     `std::unique_ptr<FixtureCandidateResponder> candidateResponder_` and
     `Steinberg::IPtr<Steinberg::FUnknown> candidateReceiver_` (`// transport evaluation; removed by T100`);
     `friend struct FixtureTestAccess;`.
   - `fixture_editor.h`: `class FixtureEditor : public Krate::Plugins::KrateVST3Editor` with constructor
     `(Steinberg::Vst::EditController*, VSTGUI::UTF8StringPtr templateName, VSTGUI::UTF8StringPtr uidescPath)`, the
     `open` and `close` overrides of `VSTGUI::VST3Editor` (copy their exact signatures from
     `extern/vst3sdk/vstgui4/vstgui/plugin-bindings/vst3editor.h`), a `queryInterface` override (candidate (c) hook,
     removed by T040), private `VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_`,
     `Steinberg::IPtr<Steinberg::FUnknown> candidateViewTransport_` (removed by T040).
   - `fixture_provider.h`: `class FixtureProvider final : public Krate::Plugins::Presentation::IPresentationProvider`
     with constructor `(FixtureViewHost& views, std::thread::id uiThread) noexcept`, the overrides of
     `presentation_contract.h:449-477`, each `noexcept override` with the header's `// Thread:` comment copied above it,
     and `void onUiTick() noexcept`, `void onEditorOpened() noexcept`, `void onEditorClosing() noexcept`,
     `void shutdown() noexcept`; private members `FixtureTestSeams seams_`, `FixtureUiDispatcher dispatcher_`,
     `FixtureOperationTracker tracker_`, `FixturePresentationSnapshot snapshot_`, `std::thread::id lastDrainThread_`,
     `int inDrain_ = 0`, `FixtureLiveToken<FixtureLiveKind::Provider> live_`; `friend struct FixtureTestAccess;`.
   - `fixture_ui_dispatcher.h`: `struct FixtureQueuedOperation { OperationId id; PresentationOperation operation;
     std::variant<ActionRequest, StateChangeRequest, OperationOptions> request; std::chrono::steady_clock::time_point
     enqueued; std::chrono::steady_clock::time_point deadline; bool cancelled = false; };` and
     `class FixtureUiDispatcher` with `static constexpr std::size_t kCapacity = 512;`,
     `enum class PushResult : std::uint8_t { Queued, Full };`, `PushResult push(FixtureQueuedOperation&&) noexcept`,
     `bool markCancelled(OperationId) noexcept`, `std::vector<FixtureQueuedOperation> takeAll() noexcept` (UI thread),
     `std::size_t size() const noexcept`, `FixtureTrackedMutex& mutexForTests() noexcept`; private
     `FixtureLiveToken<FixtureLiveKind::Dispatcher> live_`.
   - `fixture_operation_tracker.h`: `class FixtureOperationTracker` with `std::optional<OperationId> begin(OperationKind,
     OperationStatus initial) noexcept` (nullopt at 256 non-terminal), `void setStatus(OperationId, OperationStatus,
     std::optional<PresentationError>) noexcept`, `std::optional<OperationRecord> find(OperationId) const noexcept`,
     `std::size_t nonTerminalCount() const noexcept`, `std::vector<OperationId> nonTerminalIds() const noexcept`.
   - `fixture_snapshot.h`: `struct FixtureSnapshotData { PresentationState state; bool editorOpen = false; };` (no
     parameter value: one parameter path) and `class FixturePresentationSnapshot` with
     `std::shared_ptr<const FixtureSnapshotData> current() const noexcept`, `void publish(FixtureSnapshotData) noexcept`,
     `FixtureTrackedMutex& mutexForTests() noexcept`.
   - `fixture_ui_thread_check.h`: `class FixtureUiThreadCheck` with
     `explicit FixtureUiThreadCheck(std::thread::id ui = {}) noexcept`, `void setUiThread(std::thread::id) noexcept`,
     `void checkMutation(const char* site) const noexcept`, `static std::uint64_t violations() noexcept`,
     `static std::uint64_t checkedMutations() noexcept`.
   - `fixture_test_seams.h`: `enum class DrainTrigger : std::uint8_t { Timer, Explicit };`,
     `struct FixtureTestSeams { std::function<std::chrono::steady_clock::time_point()> clock; DrainTrigger drain =
     DrainTrigger::Timer; std::chrono::milliseconds applyDelay{0}; std::optional<std::string> failApplyOn;
     std::function<void()> onApply; };`, `struct FixtureLockStats { std::uint64_t audioAcquisitions = 0;
     std::uint64_t otherAcquisitions = 0; };`, `class FixtureTrackedMutex` (`lock`, `unlock`, `try_lock`,
     `FixtureLockStats stats() const noexcept`), `class FixtureLockProbe`
     (`static void setAudioThread(std::thread::id) noexcept`, `static void clear() noexcept`),
     `class ScopedExpectedUiThreadViolation` (DS7), and `struct FixtureTestAccess;` (declared only; defined in
     `tests/fixture_test_access.cpp`).
   - `fixture_live_objects.h`: `enum class FixtureLiveKind : std::uint8_t { Provider, Dispatcher, OverlayPopup,
     HighlightOverlay, TooltipView, Transport, EventBridge, Count };`, `struct FixtureLiveObjects { static int
     count(FixtureLiveKind) noexcept; };`, `template <FixtureLiveKind K> class FixtureLiveToken` (constructor, copy
     constructor and destructor declared; the `.cpp` defines the counters).
   - `fixture_overlays.h`: plan §3.3's four classes (`FixtureOverlayPopup : CViewContainer` with constructor
     `(const VSTGUI::CRect&, std::vector<std::string> options, std::function<void(int)> onPick)` and
     `static int openCount() noexcept` / `static int closeCount() noexcept` (FR-061's positive evidence);
     `FixtureHighlightOverlay : CView` `(const CRect&, std::string style)`; `FixtureTooltipView : CView`
     `(const CRect&, std::string text)`; `FixtureTabPage : CViewContainer` `(const CRect&)`), each popup / highlight /
     tooltip with its `FixtureLiveToken` member.
   - `fixture_probe_popups.h`: `class FixtureProbePopups` with
     `static bool openNative(VSTGUI::CFrame*, const VSTGUI::CRect& anchor) noexcept`,
     `static bool openGeneric(VSTGUI::CFrame*, const VSTGUI::CRect& anchor) noexcept`,
     `static void showPlatformTooltip(VSTGUI::CFrame*, const VSTGUI::CRect&, const char* utf8) noexcept`,
     `static void hidePlatformTooltip(VSTGUI::CFrame*) noexcept` (compiled into the probe core only; included only
     inside `#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS` blocks).
   - Evaluation (frozen for G4, removed later): `fixture_candidate_responder.h`: `class FixtureCandidateResponder` with
     `explicit FixtureCandidateResponder(std::thread::id uiThread)`,
     `std::string respond(std::string_view operationName, std::string_view requestJson) noexcept`,
     `void drainOnUiThread() noexcept`, `void setEditorOpen(bool) noexcept`,
     `void setEventOut(std::function<void(const std::string&)>) noexcept`,
     `std::thread::id lastDrainThread() const noexcept`, `std::uint64_t answered() const noexcept`;
     `fixture_candidate_a.h`:
     `Steinberg::tresult fixtureCandidateAInvoke(FixtureCandidateResponder&, const Steinberg::char8* name, const Steinberg::char8* request, Steinberg::int32 bytes, Steinberg::IBStream* response) noexcept;`
     `Steinberg::tresult fixtureCandidateASetReceiver(FixtureCandidateResponder&, Steinberg::IPtr<Steinberg::FUnknown>& slot, Steinberg::FUnknown* receiver) noexcept;`;
     `fixture_candidate_message.h`:
     `Steinberg::tresult fixtureCandidateBNotify(Steinberg::Vst::ComponentBase& self, FixtureCandidateResponder&, Steinberg::Vst::IMessage*) noexcept;`;
     `fixture_candidate_view.h`:
     `Steinberg::tresult fixtureCandidateCQueryInterface(FixtureCandidateResponder*, Steinberg::IPtr<Steinberg::FUnknown>& cache, const Steinberg::TUID iid, void** obj) noexcept;`.
7. Scaffold bodies (each with `// T003 scaffold: replaced by T0NN`), enough for the evaluation in G4:
   - processor: valid `AudioEffect`, one stereo input and output bus, `process` copies input to output, state empty;
   - controller: `initialize` calls the base, registers `gain` (`RangeParameter` 0..1, default 1) and `bypass` (toggle),
     records `uiThread_ = std::this_thread::get_id()`, `uiCheck_.setUiThread(uiThread_)`, creates
     `candidateResponder_`; `terminate` destroys it and calls the base; `createView("editor")` returns
     `new FixtureEditor(this, "editor", uidescPath_.c_str())`; `createCustomView` returns `nullptr`; `didOpen` /
     `willClose` call `candidateResponder_->setEditorOpen(true/false)`; `onUiTick` calls
     `candidateResponder_->drainOnUiThread()`; `invokeCandidateOperation` and `setCandidateEventReceiver` forward to
     `fixtureCandidateAInvoke` / `fixtureCandidateASetReceiver`; `notify` forwards to `fixtureCandidateBNotify` and
     falls back to the base on `kResultFalse`; the `FixtureViewHost` methods are empty / return defaults;
   - editor: `open` calls the base, then creates a 10 ms `CVSTGUITimer` on the calling thread whose callback calls
     `controller->onUiTick()` (`vstgui4/vstgui/lib/cvstguitimer.h:53-58`); `close` stops and releases the timer, then
     calls the base; `queryInterface` tries `fixtureCandidateCQueryInterface` first;
   - candidate hook functions, the responder and every other class: compiling stubs returning `kNotImplemented`,
     `false`, empty values; `FixtureTrackedMutex` already a working wrapper around `std::mutex`; live-object counters
     already working.
8. `resources/editor.uidesc`, a new file written whole (no XSLT: plan §3.3 "Editor"): one template `editor`, 600 x 400,
   custom views by `custom-view-name` `main.controls_tab`, `main.about_tab`, `fixture.pages`, and on the controls page
   `controls.gain_control` (`control-tag` bound to `kGainId`) and `controls.mode_popup`; two further custom-view names
   `probe.native_popup` and `probe.generic_popup` placed for the probe build (`createCustomView` answers `nullptr` for
   them in the standard build). No `VersionLabel`, update banner or zoom view (FR-010).
9. Configure is not needed (the tree reconfigures itself on the next build). Build `KrateDemoFixture` and
   `KrateDemoFixtureProbe` capped; `check-build-warnings` exits 0. Then run
   `node specs/krate-demo-phase3/evidence/system-listing.mjs --out specs/krate-demo-phase3/evidence/records/sc001-listing-2.json`
   and `--compare` it with `sc001-listing-1.json`: `identical` (SC-001, "after the build").

**Verify.** The build above; `build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3` and
`KrateDemoFixtureProbe.vst3` exist; the compare reads `identical`; `grep -n KRATE_DEMO_FIXTURE_PROBE_POPUPS
apps/krate-demo/fixture-plugin/CMakeLists.txt` shows only the probe-core line (SC-020);
`node --test apps/krate-demo/fixture-plugin/tests/presentation-option.test.mjs` fully green (case 7 now passes).

### T004 — Fixture test scaffold: test CMake, main, support and access declarations, placeholders

**Files:** `apps/krate-demo/fixture-plugin/tests/CMakeLists.txt` (replace T003's placeholder), new under
`apps/krate-demo/fixture-plugin/tests/`: `fixture_test_main.cpp`, `fixture_test_support.{h,cpp}`,
`fixture_test_access.cpp`, and placeholders `fixture_bundle_test.cpp`, `fixture_schema_test.cpp`,
`fixture_state_test.cpp`, `fixture_events_test.cpp`, `fixture_errors_test.cpp`, `fixture_async_test.cpp`,
`fixture_threads_test.cpp`, `fixture_lifecycle_test.cpp`, `fixture_timer_test.cpp`, `fixture_popup_test.cpp`,
`fixture_timing_test.cpp`, `fixture_transport_test.cpp`, `fixture_transport_checks_test.cpp`,
`fixture_candidate_b_test.cpp`, `fixture_candidate_c_test.cpp`.

**FR / SC:** FR-006, FR-008, SC-002 (NoAssertions in `main`). Plan §7.1 (main, CMake, "Shared test support"), PD7.

**Failing check first.** `--target krate_demo_fixture_tests` is unknown in the phase tree. Record it.

**Implement.**
1. `tests/CMakeLists.txt` (plan §7.1 "tests/CMakeLists.txt", binding): `add_executable(krate_demo_fixture_tests ...)`
   with every `.cpp` above plus the SDK's `public.sdk/source/vst/hosting/module_win32.cpp` (as the spike does,
   `apps/krate-demo/probes/host-spike/CMakeLists.txt`); links `krate_demo_fixture_core sdk_hosting Catch2::Catch2
   test_helpers nlohmann_json::nlohmann_json` (nlohmann for the candidate cases, which parse response documents
   themselves; `krate_presentation_vst3` arrives through the core from T050); compile definitions
   `KRATE_DEMO_FIXTURE_UIDESC="${CMAKE_CURRENT_SOURCE_DIR}/../resources/editor.uidesc"`,
   `KRATE_DEMO_FIXTURE_CONFIG="$<CONFIG>"`,
   `KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR="$<TARGET_FILE_DIR:KrateDemoFixture>/../../.."` (PD7) and
   `KRATE_DEMO_REPO_ROOT="${CMAKE_SOURCE_DIR}"`; `add_dependencies(krate_demo_fixture_tests KrateDemoFixture)`;
   `krate_plugin_set_warnings(krate_demo_fixture_tests)`; `catch_discover_tests(krate_demo_fixture_tests REPORTER console)`.
   No allocation-override TU.
2. `fixture_test_main.cpp`: plan §7.1's main (`Catch::Session`, `WarnAbout::NoAssertions` or-ed into
   `configData().warnings` after `applyCommandLine`, `enableFTZDAZ()`, `Krate::DSP::pinSimdDispatchForTests()`,
   `void* moduleHandle = nullptr;` as `plugins/shared/tests/test_main.cpp`).
3. `fixture_test_support.h` (frozen except where T050 and T100 change it; namespace `Krate::DemoFixture::Test`):
   - PD7: `struct FixtureBundleLocation { std::filesystem::path path; std::string refusal; };`,
     `FixtureBundleLocation findFixtureBundle(std::string_view bundleName);`,
     `FixtureBundleLocation checkBundlePath(const std::filesystem::path& candidate, const std::filesystem::path& allowedRoot);`
     (refusal text non-empty when refused; prints `FIXTURE-BUNDLE <canonical path>` on success);
   - `class FixtureRecordingReceiver final : public IFixtureCandidateEventReceiver` (hand-written refcount; records
     each document, its `std::thread::id`, and, from T087, the decoded event;
     `std::function<void(std::string_view)> onEvent` for the re-entry case). T050 adds the base
     `Krate::Plugins::Presentation::IPresentationEventReceiver`; T100 removes the candidate base;
   - `struct FixtureTransportReply { Steinberg::tresult result; std::string document; };`
   - `class FixtureSession` (DS5): the constructor creates `FixtureProcessor` and `FixtureController` from the core on
     the calling thread (the UI thread), sets the uidesc path to `KRATE_DEMO_FIXTURE_UIDESC`, sets
     `DrainTrigger::Explicit` unless constructed with `FixtureSession(Drain::Timer)`, calls `initialize`, holds a
     `ScopedSettingsDirRedirect`; the destructor closes the editor and calls `terminate`. Members: `controller()`,
     `processor()`, `openEditor()`, `closeEditor()`, `editorOpen()`, `drain()`,
     `FixtureTransportReply call(std::string_view operation, std::string_view requestJson)` (from T087: `queryInterface`
     for `IPresentationTransport::iid`, `invokePresentationOperation` into a `PresentationResponseStream`), the eleven
     typed calls `negotiate`, `capabilities`, `lifecycle`, `schema`, `state(StateQuery = {})`, `status(OperationId)`,
     `perform(ActionRequest)`, `setState(StateChangeRequest)`, `cancel(OperationId)`, `clearAll(OperationOptions = {})`,
     `reset(OperationOptions = {})` (encode, call, `REQUIRE` the decode succeeded), `FixtureRecordingReceiver& receiver()`
     (registered on the UI thread at construction), `OperationRecord waitTerminal(OperationId, std::chrono::seconds
     guard = std::chrono::seconds{10})` (drains until terminal; `FAIL` at the guard). The `.h` names no codec or VST3
     presentation type except through the contract header;
   - `enum class Ds7Mode : std::uint8_t { Default, ViolationsOnly };` and `class FixtureDs7DeltaGuard` (plan §7.1
     "Shared test support", binding: `requireClean()` with `REQUIRE`s, the destructor with `CHECK`s when
     `requireClean()` was not reached and no exception is in flight; `requireClean()` also prints
     `P3-04-RESULT {"case":...,"checkedDelta":N,"violationDelta":N,"mode":"default|violationsOnly"}`, plan §7.1
     "Record lines");
   - `void requireStateEqualsViews(FixtureSession&);` (plan §7.1, binding: exactly FR-052's four view fields, no
     control value);
   - `struct FixtureIssuerOptions { int operations = 1000; int maxInFlight = 64; std::chrono::seconds hangGuard{10}; };`,
     `struct FixtureIssuerResult { int completed = 0; int rejected = 0; int failed = 0; int tooManyPending = 0; };`,
     `FixtureIssuerResult runIssuerWhileDraining(FixtureSession&, FixtureIssuerOptions, std::function<void()> onEachDrain = {});`
     (FR-054 issuer protocol: a non-UI thread issues `select` alternating between the two tabs; the calling thread is
     the UI thread and drains).
4. `fixture_test_support.cpp` and `fixture_test_access.cpp`: compiling stubs (`// T004 scaffold: replaced by T087`),
   except what the evaluation (G4) needs, which is real now and uses neither the codec nor the response stream:
   `FixtureTestAccess::drain(FixtureController& c)` (calls `c.onUiTick()`), `FixtureTestAccess::setUidescPath`,
   `FixtureRecordingReceiver` (stores each raw document and its thread id), and `FixtureSession`'s constructor,
   destructor, `controller()`, `processor()`, `openEditor()`, `closeEditor()`, `editorOpen()`, `drain()` and
   `receiver()`. The constructor registers the receiver through `setCandidateEventReceiver` and ignores the result
   (the scaffold answers `kNotImplemented` until T031). `FixtureTestAccess` is a `struct` with static members only,
   frozen here: `drain`, `views(FixtureController&) -> FixtureViewState`, `setUidescPath`,
   `seams(FixtureController&) -> FixtureTestSeams&`, `lastDrainThread`, `appliedGain(FixtureProcessor&)`,
   `processCalls(FixtureProcessor&)`, `uiThreadViolations()`, `checkedMutations()`,
   `mutateFromThisThread(FixtureController&)` (one view mutation on the calling thread, for the DS7 negative case),
   `snapshotLock(FixtureController&)`, `dispatcherLock(FixtureController&)` (the two `FixtureTrackedMutex&`),
   `liveObjects(FixtureLiveKind)`, `overlayPopupOpens()`, `overlayPopupCloses()`, `frameOverlayCount<T>(FixtureController&)`
   (attached frame children of overlay type `T`), `uiThread(FixtureController&)`.
5. Each placeholder test file: a file comment naming the task that fills it and `#include "fixture_test_support.h"`; no
   case.
6. Build `krate_demo_fixture_tests` capped; `check-build-warnings` exits 0;
   `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe --list-tests` lists 0 cases and exits 0.

**Verify.** The build and the listing above.

### T005 — SC-026: the OFF tree (alone)

**Files:** `specs/krate-demo-phase3/evidence/sc-026-off-tree.txt` (new).

**FR / SC:** FR-111, SC-026. Plan PD16 (binding), §3.16 last paragraph, §7.4 first bullet. Decision R-3 (T001 checked
it is ruled as recommended).

**Procedure** (nothing else running; detached waits of at most 270 s, the log's last line between waits):
1. Configure with PD16's command, verbatim:
   `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-off -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DKRATE_PRESENTATION_API=OFF -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF`.
2. Build only `shared_tests` there: `--build build/krate-demo-off --config Release --target shared_tests -- -m:2 /nr:false`
   to `F:/tmp/gate/krate-demo-phase3-T005-off-build.log`; `check-build-warnings` on it exits 0.
3. `build/krate-demo-off/bin/Release/shared_tests.exe --list-tests "[presentation]"` (a listing, no case runs): 0 cases.
4. None of `krate_presentation_vst3.vcxproj`, `KrateDemoFixture.vcxproj`, `KrateDemoFixtureProbe.vcxproj`,
   `krate_demo_fixture_core.vcxproj`, `krate_demo_fixture_tests.vcxproj`, `presentation_contract_isolation.vcxproj`
   exists anywhere under `build/krate-demo-off` (Glob over that tree only); a content search of every `*.vcxproj` under
   that tree for `KRATE_PRESENTATION_API` returns 0 lines (Grep tool, that tree only; never a disk-wide walk).
5. Write `sc-026-off-tree.txt`: the configure line, the build log's last line and the warning check, the listing
   output, both searches with their counts, and a pointer to `records/sc-025-option.txt` for the ON listing (T002; T161
   appends the final ON listing with the Phase 3 cases).
6. Delete `build/krate-demo-off`.

**Verify.** The record holds every item; the tree is gone.

**Group 1 gate expectation:** everything builds with zero warnings; `krate_demo_fixture_tests` has no case yet ("no
affected case"); the Phase 2 `[presentation]` cases stay green in the ON tree.

---

## G2 — Tooling and evidence helpers [P]

Each task edits files no other task of this phase edits (none is a barrel, a list or a shared config; the commit-gate
list `tools/hooks/guard-ci-gates.js` is T041's alone), and builds nothing.

### T010 [P] — Reach tools: `affected-tests.js`, `tidy-changed-files.js`, `header-consumers.js`

**Files:** `tools/affected-tests.js`, `tools/tidy-changed-files.js`, `tools/header-consumers.js` (edits).

**FR / SC:** FR-079, FR-080, FR-081, SC-010 (self-tests). Plan PD6, §8 rows "clang-tidy", "affected-tests",
"header-consumers", "SCAN_ROOTS".

**Failing tests first.** Add the new self-test cases before changing the logic, and run each `--self-test`: the new
cases fail.
- `affected-tests.js` `selfTest()`: a changed `apps/krate-demo/fixture-plugin/src/fixture_provider.cpp` reaches
  `krate_demo_fixture_tests`; a changed fixture header `src/fixture_snapshot.h` reaches no `plugins/<p>/tests` TU that
  includes a different path with the same tail, nor one including `controller/controller.h` (PD6 area rule); a new
  `apps/krate-demo/fixture-plugin/tests/fixture_timing_test.cpp` with `[performance]` is classed a timing TU by
  `timingVerdict` (:534-536; PD14 relies on it).
- `tidy-changed-files.js` `selfTest()` (:162-191): a changed `apps/krate-demo/fixture-plugin/src/fixture_provider.cpp`
  is listed; a changed `apps/krate-demo/fixture-plugin/src/fixture_snapshot.h` yields exactly one fixture includer (a
  fixture `.cpp`, not a `plugins/` TU with the same include tail).
- `header-consumers.js`: a new `--self-test` (it has none) on a temp tree under `os.tmpdir()`, passed as the scan root
  and removed afterwards, with FR-081's three cases: a fixture test TU is a consumer of a modified fixture header; a
  fixture test TU is a consumer of a modified `plugins/shared/src/presentation/` header; a `plugins/shared/tests/` TU is
  not a consumer of a fixture header.

**Implement.**
- `affected-tests.js`: `SCAN_ROOTS` (:46) gains `'apps/krate-demo/fixture-plugin'`; the area rule of `graph()`
  (:185-218) becomes PD6's `^(plugins\/(?!shared\/)[^/]+|apps\/krate-demo\/fixture-plugin)\/` for a non-shared area,
  applied wherever `plugins/<p>/` ownership is decided (read :279-281 and :497-538), so a fixture path never reads as
  `shared`; the suite mapping maps `apps/krate-demo/fixture-plugin/tests/` to `krate_demo_fixture_tests`.
- `tidy-changed-files.js`: `SCAN_ROOTS` (:38) and `includeCandidates` (:54-61, the `pm` regex) gain the fixture root
  (an include from a fixture file resolves first under `apps/krate-demo/fixture-plugin/src` and `.../tests`).
- `header-consumers.js`: the git-status roots (:30) and the path filter (:45) gain `apps/krate-demo/fixture-plugin`;
  `area()` (:48-50) uses PD6's rule (the fixture may include the shared areas, so the cross-area filter keeps a fixture
  TU's include of `plugins/shared/...`); `exeOf` (:75-82) maps `apps/krate-demo/fixture-plugin/tests/` to
  `krate_demo_fixture_tests`; the walk root becomes injectable for the self-test. `apps/krate-demo/probes` stays outside
  all three (Phase 1 DS3).

**Verify.** `node --check` and `--self-test` of each tool exit 0; `node tools/affected-tests.js --base a7bcea25` (dry
run) names `krate_demo_fixture_tests` among the reached suites.

**Lane.** Tooling lane.

### T011 [P] — `run-clang-tidy.ps1`, `run-cpu-tests.js --bin`, `lint-option-menu-popup.js`

**Files:** `tools/run-clang-tidy.ps1`, `tools/run-cpu-tests.js`, `tools/lint-option-menu-popup.js` (edits).

**FR / SC:** FR-082, FR-083, FR-084, SC-010, SC-023. Plan PD14 (binding), §8 rows "clang-tidy", "run-cpu-tests",
"lint-option-menu-popup".

**Failing test first.** `lint-option-menu-popup.js` `selfTest()` gains a case that writes a fixture source under a temp
copy of `apps/krate-demo/fixture-plugin/src` with `menu->popup(frame, where);` and requires a failure from the new root;
run `--self-test`: it fails until the root exists.

**Implement.**
- `run-clang-tidy.ps1`: `ValidateSet` (:84) gains `"krate-demo"`; a `"krate-demo"` case adds
  `apps/krate-demo/fixture-plugin/src` and `apps/krate-demo/fixture-plugin/tests` to `$SourceDirs` and their include
  directories; `all` includes it; the output filter keeps paths under `apps[/\\]krate-demo[/\\]fixture-plugin`; the help
  text lists it. `shared` already covers `plugins/shared/src/presentation/vst3`. `tools/run-clang-tidy.sh` is not
  touched (FR-082, SC-023).
- `run-cpu-tests.js` (PD14): a new option `--bin <dir>` replaces `BIN` (:64) for that run (default unchanged,
  `build/windows-x64-release/bin/Release`), documented in the header's Usage lines (:37-40); `SUITE_DIRS` (:106-111)
  gains `krate_demo_fixture_tests: ['apps/krate-demo/fixture-plugin/tests/']`; `DEFAULT_TARGETS` (:65-70) is **not**
  changed, so a default run never looks for the fixture (FR-083); the "Build them in this tree" message (:222) prints
  the `--bin` tree. Then run (no test runs in `--check` mode, :57)
  `node tools/run-cpu-tests.js --check --bin build/krate-demo-probes/bin/Release --base a7bcea25 krate_demo_fixture_tests`
  and `node tools/run-cpu-tests.js --check --base a7bcea25`, and quote both outputs: the second names no
  `krate_demo_fixture_tests` and reports no "NOT BUILT" for it.
- `lint-option-menu-popup.js` `main()` (:92-112) also scans `apps/krate-demo/fixture-plugin/src`.

**Verify.** `pwsh -NoProfile -Command "(Get-Command ./tools/run-clang-tidy.ps1).Parameters['Target'].Attributes.ValidValues"`
lists `krate-demo` (no tidy run here); `node --check` and `--self-test` of `lint-option-menu-popup.js`;
`node tools/lint-option-menu-popup.js` exits 0 on the tree; `node --check tools/run-cpu-tests.js`.

**Lane.** Tooling lane.

### T012 [P] — Guard lint `tools/lint-presentation-api-guard.js` and the audio lint's export line

**Files:** `tools/lint-presentation-api-guard.js` (new), `tools/lint-audio-thread-allocations.js` (the export line only).

**FR / SC:** FR-113, FR-114, FR-085, SC-027. Plan PD17 (binding), §3.14 (signature block and every self-test row,
binding).

**Failing test first.** Write the file with plan §3.14's skeleton, its `selfTest()` holding every row of the §3.14 table
(15 rows: dsp hit/clean, processor hit/clean, audio-capable hit/clean, shared hit, preset hit/clean, update hit,
controller allowed, editor allowed, shared editor allowed, other token, superset of the audio lint), and a `findHits`
stub returning `[]`. Change the audio lint's export line (:475) to `module.exports = { scan, compare, repoFiles,
NOT_AUDIO_DIR };`. Run `node tools/lint-presentation-api-guard.js --self-test`: every "fail" row fails.

**Implement.** `findHits(files)`: for each `{ path: text }` whose path does not match
`ALLOWED = /^plugins\/[^/]+\/src\/(?:controller|ui)\//`, each line matching `/\bKRATE_PRESENTATION_API\b/` on the raw text
(comments count, PD17) is a hit `{ file, line, text }`. `main()`: `--self-test`, else `findHits` over the audio lint's
`repoFiles()` (`lint-audio-thread-allocations.js:93`; read each file once); prints each hit as
`file:line: KRATE_PRESENTATION_API outside controller or editor code (FR-113)`; exit 0 clean, 1 hits, 2 internal error.
The superset row checks that every allowed sample path also matches the imported `NOT_AUDIO_DIR` (:45) and that the
imported object is the audio lint's own (identity). No baseline: the tree has no hit today.

**Verify.** `node --check`; `--self-test` exits 0; `node tools/lint-presentation-api-guard.js` exits 0 on the tree;
`node tools/lint-audio-thread-allocations.js --self-test` and the plain run exit 0; `git diff --stat
tools/lint-audio-thread-allocations.js` shows one changed line; `git diff --quiet
tools/lint-audio-thread-allocations-baseline.json` exits 0 (FR-085).

**Lane.** Tooling lane.

### T013 [P] — Bundle check `tools/check-presentation-absent.js`

**Files:** `tools/check-presentation-absent.js` (new).

**FR / SC:** FR-115, SC-028. Plan PD18 (binding), §3.15 (signatures, exit codes, every self-test case, binding).

**Failing test first.** Write the file with §3.15's skeleton and a `--self-test` holding every case of §3.15 (random
bytes only → 0; the COM order embedded → 1; the UUID order embedded → 1; the two COM halves separated by 7 other bytes →
1; only the first half → 0; a missing path → 2; a bundle without `Contents/x86_64-win/` → 2; the real header parses to
16 bytes), with stub search functions; run `--self-test`: the hit cases fail.

**Implement.** `interfaceUuidBytes(headerText)` parses `kPresentationInterfaceUuid` from
`plugins/shared/src/presentation/presentation_contract.h` at run time (exit 2 unless exactly 16 bytes; so the check
follows the v1 freeze); `iidPatterns(uuid)` returns the UUID order and the `COM_COMPATIBLE` order
`[u3,u2,u1,u0, u5,u4, u7,u6, u8..u15]` (`pluginterfaces/base/funknown.h:36-47`); `findIid(buffer, patterns)` reports a
whole-16 hit in either order, or both 8-byte halves of one order anywhere in the same file. `main()` reads every
regular file under each bundle directory; a missing bundle, or one with no file under `Contents/x86_64-win/`, is exit 2;
a hit prints `file: presentation interface IID (<order>) at offset <n>` and exits 1. The self-test builds its fake
bundles under `os.tmpdir()` and removes them.

**Verify.** `node --check`; `--self-test` exits 0. If `build/windows-x64-release/VST3/Release/` holds bundles, run the
check on them read-only and quote the exit (expected 0; nothing is built). The positive control on the fixture bundle is
T122's.

**Lane.** Tooling lane.

### T014 [P] — `no-input-injection.mjs` and `no-ai-no-network.mjs`: three new roots, VSTGUI event patterns

**Files:** `apps/krate-demo/probes/checks/no-input-injection.mjs`, `apps/krate-demo/probes/checks/no-input-injection.test.mjs`,
`apps/krate-demo/probes/checks/no-ai-no-network.mjs`, `apps/krate-demo/probes/checks/no-ai-no-network.test.mjs`.

**FR / SC:** Safety ("No input injection anywhere", "No AI inside"; spec :1154 onward). Plan §6 "Both Phase 1 checkers
cover the new code" and "VSTGUI's current event API" (roots, extensions, patterns, every self-test case, binding).

**Failing tests first.** Add to each checker's self-test and test file: per new root one caught and one clean fixture
(input injection: a `SendInput(` call in a fixture `.cpp`, a `->onMouseDown(` call in a presentation `.cpp`, a
`'user32'` FFI string in an evidence `.mjs`; AI / network: a model-package name in an evidence `.mjs` (`name:` rule), a
non-local URL string in a fixture `.mjs` (`url-non-local`), a `0.0.0.0` bind string in a presentation `.cpp`
(`bind-any-v4`)); and to `no-input-injection.mjs` `SELF_TEST_CASES` (:76), built with the file's `j(...)` splitting so
the table never matches itself, the six caught and two clean VSTGUI cases of plan §6. Run: the new cases fail.

**Implement.** `ROOTS` (`no-input-injection.mjs:12`, `no-ai-no-network.mjs:19`) gain `apps/krate-demo/fixture-plugin`
(`.cpp`, `.h`, `.mjs`, `CMakeLists.txt`), `plugins/shared/src/presentation` (`.cpp`, `.h`) and
`specs/krate-demo-phase3/evidence` (`.js`, `.mjs`, `.json`). `no-input-injection.mjs` `PATTERNS` (:22) gains
`vstgui-event-dispatch-call` and `vstgui-platform-event-call`, exactly the two regexes of plan §6. `EXEMPTIONS` (:40)
unchanged.

**Verify.** Node lane: both `--self-test`, both real-tree runs, and `node --test apps/krate-demo/probes/checks/*.test.mjs`
pass ("real tree scans clean" over all five roots).

### T015 [P] — Spike isolation allowance and the driver's method list

**Files:** `apps/krate-demo/probes/checks/spike-isolation.mjs`, `apps/krate-demo/probes/checks/spike-isolation.test.mjs`,
`apps/krate-demo/probes/driver/probe-driver.mjs`, `apps/krate-demo/probes/driver/probe-driver.test.mjs`.

**FR / SC:** FR-026, FR-027 (Phase 1 SC-007 kept). Plan §3.6 "Phase 1's isolation guard" (binding), §8 row
`probe-driver.mjs`.

**Failing tests first.** Add the four `CASES` of plan §3.6 (`spike-isolation.mjs` `CASES`, :192, and its test: a caught
include of `plugins/shared/src/preset/...`, a clean include of `presentation/vst3/presentation_host_adapter.h`, a caught
`target_link_libraries(... KratePluginsShared)`, a clean `target_link_libraries(... krate_presentation_vst3)`); in
`probe-driver.test.mjs` (:59) the expected count 30 with the four new names. Run both tests: the two clean cases and the
count fail.

**Implement.** Rule 1: an include resolving under `plugins/shared/src/presentation/` is not a hit; every other
`plugins/shared/src` and `dsp/include` header stays a hit (`LIBRARY_INCLUDE_ROOTS`, :30). Rule 2: the single name
`krate_presentation_vst3` is removed from the forbidden set after `targetNames` collects it. Both carry the reason "the
plugin-neutral Presentation API contract and its VST3 transport (Phase 3 FR-026); no plugin knowledge".
`KNOWN_METHODS` (:36) gains `presentation_supported`, `presentation_call`, `popup_close_timer`, `hold_ui`.

**Verify.** Node lane: `node --test apps/krate-demo/probes/checks/spike-isolation.test.mjs apps/krate-demo/probes/driver/probe-driver.test.mjs`
and `node apps/krate-demo/probes/checks/spike-isolation.mjs --self-test` pass; "real tree scans clean"
(`spike-isolation.test.mjs:60`) stays green.

### T016 [P] — Evidence helper scripts

**Files:** new under `specs/krate-demo-phase3/evidence/`: `lane-common.mjs`, `check-case-list-and-hashes.mjs`,
`tidy-vacuity-check.mjs`, `fr117-sentence-check.mjs`.

**FR / SC:** FR-107 (refusals), SC-002 (case list), SC-022 (hashes), SC-010 (tidy not vacuous, PD15), SC-029 (sentence
grep). Plan §3.13 first paragraph, §7.4 "SC-002 case list and SC-022 hashes" (binding), PD15 "Vacuity guard"
(binding), §3.10 first bullet.

**Failing test first.** Each of the three checking scripts gets a `--self-test` written before its logic, on seeded
inputs in a directory under `os.tmpdir()` it removes; run each: fails.

**Implement** (Node, `node:` modules only, no stdin, no prompt, no URL string, rule 4):
- `lane-common.mjs` (exports, no CLI): `busyMachine()` scans `tasklist /fo csv /v` for `cmake.exe`, `MSBuild.exe`,
  `cl.exe`, `clang-tidy.exe`, `krate_demo_host_spike.exe`, any `*_tests.exe`, and a `node` process whose window or
  command line names `run-gate.js` (the fallback: `wmic` is not assumed; use `Get-CimInstance Win32_Process` through
  `pwsh -NoProfile -Command` for command lines) and returns the first found, or `null`; `requireTool(label, argv,
  linePrefix)` runs a tool and returns its output only when it exits 0 and a line starts with `linePrefix`, else throws
  `Error('<label> missing')`; `sha256File(path)`; `writeJson(path, obj)`; `ajvForSchemasInTree()` (Ajv from
  `apps/krate-demo/contracts/node_modules`, schemas compiled by file stem with the `$id` each declares, so it serves v0
  and v1 alike); `readApiVersionFromHeader()` (parses `kApiVersion{M, m}` from `presentation_contract.h`).
- `check-case-list-and-hashes.mjs` (plan §7.4, binding): `--cases` runs
  `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe --list-tests` and again with the spec `"[.]"`
  (listings only), takes the union, and requires every name of a list held in the script: the plan §7.1 table's case
  names without `KrateDemoFixture_TransportCandidateB` / `_C`, with `KrateDemoFixture_TransportChecks`,
  `KrateDemoFixture_AutomationDuringPresentation` and `KrateDemoFixture_SinkReentryRejected` named explicitly;
  `--hashes` reads `P3-01`'s file list (path and SHA-256) from `specs/krate-demo/probes/results.md`, recomputes each
  file's SHA-256 under `specs/krate-demo/probes/records/P3-01/candidates/` (bytes on disk, CRLF kept), and requires
  equality for every listed file and no unlisted file; each mode appends its result lines to
  `specs/krate-demo-phase3/evidence/sc-002-022-checks.txt`; exit 0 only when all hold. `--self-test`: a missing case
  name fails and a changed candidate byte fails.
- `tidy-vacuity-check.mjs` (PD15): `--db <compile_commands.json>` requires an entry whose command holds
  `KRATE_PRESENTATION_API=1` and an entry for `plugins/shared/src/presentation/vst3/presentation_transport.cpp`;
  `--log <tidy log>` fails on any `Skipping (not in compile_commands.json on this platform): <path>` line
  (`tools/run-clang-tidy.ps1:362`) whose path lies under `plugins/shared/src/presentation/`, matches
  `plugins/shared/tests/test_presentation*`, or lies under `apps/krate-demo/fixture-plugin/`, except
  `apps/krate-demo/fixture-plugin/src/fixture_probe_popups.cpp` (probe code, not tidied). `--self-test` seeds a
  database without the define, one without the transport TU, a log with a skipped presentation TU and a log with only
  the allowed skip.
- `fr117-sentence-check.mjs` (SC-029, FR-117): scans `specs/krate-demo-phase3/spec.md`, `plan.md`, `tasks.md` and
  `specs/krate-demo/contracts/presentation-api.md`, split into paragraphs and list items; its patterns are built at run
  time from fragments (as plan §3.11 does for v0 remnants), so neither this script nor this task text matches: the verb
  "stay"/"stays" followed within three words by "portable", and the word for the number after two followed by "OS" plus
  a plural ending, both case-insensitive. A hit is allowed only in a paragraph that names `FR-117` or `SC-029` (the rule
  text itself); any other hit prints `file:line` and exits 1. `--self-test` seeds one allowed and one forbidden
  paragraph.

**Verify.** Node lane: `node --check` on all four; each `--self-test` exits 0. Nothing here is run on the real tree yet.

**Group 2 gate expectation:** tooling lane green (every tool's self-test, the serial / scope / tidy-scope lints).

---

## G4 — Transport evaluation [P] (probe tasks, `P3-01`)

Each task writes its candidate case first (against the scaffold, where it fails: the hook returns `kNotImplemented`),
then the candidate. No task here builds; the G4 gate builds and runs the cases. Each case is tagged
`[krate-demo][fixture][transport-eval]`, holds a `FixtureDs7DeltaGuard` (mode `ViolationsOnly`: the responder mutates
no view), and prints one line per check: `P3-01-ROW {"candidate":"a|b|c","check":N,"pass":bool,"measured":"<text>",
"arrivalThread":["ui"|"request"|"other", ...]}`. Check numbering is FR-014's. Each case uses only the `FixtureSession`
members T004 made real; it never uses the typed calls or `call()` (they need the codec and the response stream, stubs
until G8). Each case file defines its own `std::string`-backed `IBStream` in an anonymous namespace for the response
documents and parses them with `nlohmann::json`.

### T030 [P] — The evaluation responder

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_candidate_responder.cpp`.

**FR / SC:** FR-013 ("enough for negotiate, get_lifecycle_status and perform select"), FR-014. Plan §1 stage 2, §3.5.

**Question.** The responder is not a candidate: it is the common minimal plugin behind (a), (b) and (c), so the eight
FR-014 checks measure the transports and nothing else. Its behaviour is proved by the cases of T031 to T033.

**Implement** (to T003's frozen header):
- `respond(name, request)` (any non-audio thread): for the eleven wire names of `WireNameTable<PresentationOperation>`
  (`presentation_contract.h:150-155`), a minimal JSON document built by hand (no nlohmann in the core):
  `negotiate_presentation_version` → `{"apiVersion":{"major":M,"minor":m},"result":{"major":M,"minor":m}}` from
  `kApiVersion`; the five other editor-independent operations → `{"apiVersion":...,"result":{...}}` with a minimal
  payload (`get_lifecycle_status` reports `"editorOpen":true|false`); `perform_presentation_action` with
  `"action":"select"` and an `elementId` of `main.controls_tab` / `main.about_tab` → the `editor_unavailable` error
  document when no editor is open, else pushes onto a `FixtureTrackedMutex`-guarded queue and answers
  `{"apiVersion":...,"operationId":N,"status":"accepted"}` (ids strictly increasing); `get_presentation_state` → the
  selected tab from an atomically published string; every other name → an `action_execution_failed` error document.
  Never blocks on the UI thread.
- `drainOnUiThread()` (UI thread): takes the queue under the lock, releases it, applies (stores the selected tab), then
  for each entry calls the event-out callback with `{"type":"action_completed","sequence":S,"operationId":N}` and
  records the drain's `std::this_thread::get_id()`.
- the remaining members as frozen. No `<mutex>` include outside the tracked mutex header; nothing here is reachable
  from the processor.

### T031 [P] — Candidate (a): custom interface on the edit controller

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_candidate_a.cpp`,
`apps/krate-demo/fixture-plugin/tests/fixture_transport_checks_test.cpp`.

**FR / SC:** FR-013, FR-014, FR-017 (fixture half), SC-013. Plan §3.5 row (a), "Per-call fields".

**Case first:** `KrateDemoFixture_TransportCandidateA`, one `SECTION` per check:
1. `controller->queryInterface(IFixtureCandidateTransport::iid, &p)` on the `IEditController*` → `kResultOk`, non-null;
2. `negotiate_presentation_version` with `{"min":{"major":0,"minor":0},"max":{"major":9,"minor":9}}` → `kResultOk`
   and a document whose `result.major == kApiVersion.major`;
3. a plain in-process `Steinberg::Vst::EditControllerEx1` (no transport) → `queryInterface` with
   `IFixtureCandidateTransport::iid` = `kNoInterface` (`funknown.h:165`) and the out pointer stays null;
4. with no editor, the six editor-independent names each → `kResultOk` and a parseable document with `apiVersion`;
5. the UI thread (the test thread) blocks on a `std::latch`; a request thread calls `perform_presentation_action`
   `select main.about_tab` and `get_presentation_state`, records both results, releases the latch; pass when the
   mutating call returned `accepted`/`pending` with an id and the query returned, both while the latch was held; a 10 s
   `wait_for` hang guard fails the case; then `drain()` applies it;
6. a `FixtureRecordingReceiver` registered through `setCandidateEventReceiver` on the UI thread receives
   `action_completed` for that id on the UI thread after `drain()`;
7. close the editor with an operation queued: the next request answers (no crash), a reopened editor accepts `select`
   again, ids continue;
8. a processor and the controller connected through two `Steinberg::Vst::ConnectionProxy` objects as
   `plugprovider.cpp:226-237` does: checks 1 and 2 still pass.
Each row prints its `P3-01-ROW` line with `arrivalThread` classified from the thread id the candidate's entry point
recorded on every call of that row (plan §3.5 "Per-call fields"). A refcount row records the controller's count before
the first `queryInterface` and after the host's last `release()` from the `addRef()` / `release()` return values
(FR-017). The case `REQUIRE`s all eight checks pass (DS1's assumption).

**Implement.** `fixtureCandidateAInvoke`: null name, null stream, negative length, null request with bytes > 0 →
`kInvalidArgument`; a name not equal to one of the eleven wire names → `kInvalidArgument`, stream untouched; else one
`response->write(doc.data(), size, &written)` of `responder.respond(name, request)`, `kInternalError` when the write
fails; records the calling thread id per call for the case. `fixtureCandidateASetReceiver`: refuses off the
responder's UI thread (`kResultFalse`); queries the receiver for `IFixtureCandidateEventReceiver::iid` (`kNoInterface`
if absent), stores it in `slot`, and sets the responder's event-out to a lambda that calls `onCandidateEventDocument`
on it; `nullptr` clears.

**EXPECTED after the G4 gate:** green.

### T032 [P] — Candidate (b): `IMessage` / `IConnectionPoint`

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_candidate_message.cpp`,
`apps/krate-demo/fixture-plugin/tests/fixture_candidate_b_test.cpp`.

**FR / SC:** FR-013, FR-014, FR-015, SC-013. Plan §3.5 row (b).

**Case first:** `KrateDemoFixture_TransportCandidateB`, the eight checks for (b) plus FR-015's three measurements: the
result of a host-side `connect` to a controller already connected to its component (expected `kResultFalse`,
`vstcomponentbase.cpp:66-77`); a message sent through a `ConnectionProxy` from a thread other than its creating thread
(expected dropped, `connectionproxy.cpp:71-79`); whether `IAttributeList::setBinary` (`ivstattributes.h:68`) carries one
whole wire document (a round trip of a 4 KiB document). Each row prints its measured result; the case `REQUIRE`s that
every row was measured and at least one row failed (SC-013). If no row fails, the assertion message reads "NOT A CODE
DEFECT: STOP AND SURFACE (candidate (b) passed every check; DS1 needs the user)".

**Implement.** `fixtureCandidateBNotify`: handles message id `"krate.presentation"` with attributes `op` (string) and
`req` (binary); answers through `self.allocateMessage()` / `self.sendMessage()` with id `"krate.presentation.reply"`
and attribute `resp` (binary) from `responder.respond`; other ids → `kResultFalse` (the controller falls back to its
base).

### T033 [P] — Candidate (c): custom interface on the plug view

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_candidate_view.cpp`,
`apps/krate-demo/fixture-plugin/tests/fixture_candidate_c_test.cpp`.

**FR / SC:** FR-013, FR-014, FR-016, SC-013. Plan §3.5 row (c), "View lifetime (FR-016)" (binding).

**Case first:** `KrateDemoFixture_TransportCandidateC`, the eight checks for (c), plus FR-016: each editor-independent
operation with no view (no route: recorded as failed), and plan §3.5's four view-lifetime rows: `queryInterface` for
`IFixtureCandidateTransport::iid` on the `IPlugView` before `attached`, after `attached` and after `removed()`
(`iplugview.h:153`), each result recorded; then, holding only the interface reference obtained after `attached`, the
host releases its `IPlugView` reference and calls `get_lifecycle_status` through the held pointer, recording the result
and the count the last `release()` returns. The case never calls through a pointer whose last reference it dropped.
Same `REQUIRE`s and STOP message as T032.

**Implement.** A file-local class `FixtureCandidateViewTransport : public IFixtureCandidateTransport` (hand-written
refcount; search the name first) forwarding to the same logic as `fixtureCandidateAInvoke` over the responder (copy
the few lines; the file is deleted in T040). `fixtureCandidateCQueryInterface` answers `IFixtureCandidateTransport::iid`
with the cached object (created on first query) when `responder != nullptr`, else `kNoInterface`.

**Group 4 gate expectation:** the three candidate cases green (B and C green because they assert "measured, at least
one row failed").

---

## G5 — Evaluation record, one transport, commit-gate wiring (sequential)

### T040 — `P3-01`, candidate evidence copy, delete (b) and (c)

**Files:** `specs/krate-demo/probes/results.md` (append `P3-01`), new `specs/krate-demo/probes/records/P3-01/rows.jsonl`,
`specs/krate-demo/probes/records/P3-01/candidates/*` (copies), `apps/krate-demo/fixture-plugin/CMakeLists.txt`,
`apps/krate-demo/fixture-plugin/tests/CMakeLists.txt`, `apps/krate-demo/fixture-plugin/src/fixture_controller.{h,cpp}`,
`apps/krate-demo/fixture-plugin/src/fixture_editor.{h,cpp}`; deleted: `src/fixture_candidate_message.{h,cpp}`,
`src/fixture_candidate_view.{h,cpp}`, `tests/fixture_candidate_b_test.cpp`, `tests/fixture_candidate_c_test.cpp`.

**FR / SC:** FR-013 to FR-019 (record), FR-106, SC-013, SC-022 (copy half). Plan §3.5 last paragraphs, §3.12 row
`P3-01`.

**STOP AND SURFACE (DS1).** If any of candidate (a)'s eight rows fails, write `rows.jsonl` and the `P3-01` entry with
the measured rows, change nothing else, and return "blocked": DS1 says the plan is revised before any adapter is
written.

**Procedure.**
1. Run each case by name in the phase tree (rule 8), output to `F:/tmp/krate-demo-phase3/T040-<a|b|c>.log`; copy every
   `P3-01-ROW` line into `rows.jsonl` (one JSON object per line).
2. Copy `fixture_candidate_message.{h,cpp}`, `fixture_candidate_view.{h,cpp}`, `fixture_candidate_b_test.cpp`,
   `fixture_candidate_c_test.cpp` into `records/P3-01/candidates/` byte for byte; compute each SHA-256.
3. Append `### P3-01 — VST3 transport choice and rejections (FR-013 to FR-019)` to `results.md` with the six fields of
   `results.md:3-11`: Question; Procedure (the three verbatim commands); Environment (`commit SHA:` HEAD plus "with the
   uncommitted Phase 3 tree", `module:` path / size / mtime of `krate_demo_fixture_tests.exe`, `class ID:` the fixture
   controller's 32 hex digits, `plugin version:` 0.1.0, `Windows build:` from `cmd /c ver`, `tools:` MSVC and CMake
   versions); Records (`rows.jsonl`, each copied file with its SHA-256); Result (the 24 rows, the refcounts, the
   threads, the FR-015 / FR-016 / FR-017 measurements; check 6's event route recorded as "needs a host-implemented
   receiver interface with its own IID", which `kPresentationEventReceiverUuid` answers in T050); Answer (the chosen
   transport (a) and each rejection with its failed check rows; "the rows are the stage-2 measurement on the minimal
   candidate; T100 replaces `rows.jsonl` with the rows of the shipped interface, host adapter and provider and keeps
   these as `rows-stage2.jsonl`"; "the Profundum row of FR-017 is entry `P3-15`, filled by lane P").
4. Delete the four (b)/(c) files; remove them from both CMake lists; remove the `notify` override and the
   `candidateViewTransport_` / `queryInterface` hook from controller and editor (and their includes).
5. `node specs/krate-demo-phase3/evidence/check-case-list-and-hashes.mjs --hashes` exits 0 (SC-022).
6. Single-task native check: build `krate_demo_fixture_tests` capped, 0 warnings; `--list-tests` lists only
   `KrateDemoFixture_TransportCandidateA`; run it by name: passes.

**Verify.** `node apps/krate-demo/probes/checks/check-records.mjs` exits as it did before the edit (it still knows only
P1 ids; T140 adds P3). The SHA-256 listed for each copy equals a fresh hash of the file.

### T041 — Commit-gate wiring and the SC-027 / SC-028 record (stage-1 half)

**Files:** `tools/hooks/guard-ci-gates.js` (edit), `specs/krate-demo-phase3/evidence/sc-027-028-guards.txt` (new).

**FR / SC:** FR-114, FR-115, SC-027, SC-028 (local halves). Plan §3.14 "Wiring", §3.15 "Wiring", §7.4 "SC-027, SC-028".

**Failing check first.** `node tools/hooks/guard-ci-gates.js --list` (or, if it has no list flag, a `node -e` that
`require`s it and prints the `script` field of every `LINTS` entry, :39) shows no `lint-presentation-api-guard.js`.
Record it.

**Implement.** `LINTS` (:39-101) gains, next to the `lint-option-menu-popup.js` pair (:69-70):
`{ script: 'lint-presentation-api-guard.js', args: ['--self-test'], what: 'presentation guard lint self-test' }`,
`{ script: 'lint-presentation-api-guard.js', what: 'KRATE_PRESENTATION_API outside controller or editor code (FR-113)' }`,
and next to the `check-build-warnings.js` self-test (:91):
`{ script: 'check-presentation-absent.js', args: ['--self-test'], what: 'presentation bundle check self-test (ci.yml runs it on the build-windows bundles)' }`.
Match the existing entries' fields exactly (read one entry first).

**Run and record** in `sc-027-028-guards.txt` (each command and its last line and exit code):
`node tools/lint-presentation-api-guard.js --self-test`; `node tools/lint-presentation-api-guard.js`;
`node tools/check-presentation-absent.js --self-test`; `node tools/check-presentation-absent.js
build/windows-x64-release/VST3/Release/<each>.vst3` (read only; exit 0 expected; if the directory holds no bundle,
record that and leave the OFF half to CI).

**Verify.** `node --check tools/hooks/guard-ci-gates.js`; `node tools/lint-gate-mirrors-ci.js` is run and quoted (it
goes green only after T160 mirrors the guard lint in `ci.yml`: **EXPECTED RED until T160**, recorded in the file).

**Lane.** Tooling lane.

**Group 5 gate expectation:** `KrateDemoFixture_TransportCandidateA` green; tooling lane green.

---

## G6 — Stage 3 scaffold (sequential)

### T050 — `krate_presentation_vst3` scaffold, contract additions, fixture link, the shipped interface beside the candidate

**Files:**
- `plugins/shared/CMakeLists.txt` (edit), `plugins/shared/tests/CMakeLists.txt` (edit)
- `plugins/shared/src/presentation/presentation_contract.h` (edit: two additions only)
- new: `plugins/shared/src/presentation/presentation_wire_codec.{h,cpp}`,
  `plugins/shared/src/presentation/vst3/presentation_transport.{h,cpp}`,
  `plugins/shared/src/presentation/vst3/presentation_controller_adapter.{h,cpp}`,
  `plugins/shared/src/presentation/vst3/presentation_host_adapter.{h,cpp}`,
  `plugins/shared/src/presentation/vst3/presentation_response_stream.{h,cpp}`,
  `plugins/shared/tests/test_presentation_vst3.cpp` (placeholder), `plugins/shared/tests/presentation_wire_codec_isolation.cpp`
- `apps/krate-demo/fixture-plugin/CMakeLists.txt`, `apps/krate-demo/fixture-plugin/src/fixture_controller.{h,cpp}`,
  `apps/krate-demo/fixture-plugin/tests/fixture_test_support.{h,cpp}` (edits)
- `specs/krate-demo-phase3/evidence/records/odr-search.md` (append)

**FR / SC:** FR-020, FR-024, FR-026 (declarations), FR-021 (bound constant), FR-111 (Phase 3 half), SC-011. Plan §3.2
(CMake block, every signature block, "Request size bound", "The event path's version", binding), §3.16 (binding), PD3,
PD4, PD5, PD13.

**Failing check first.** `--target krate_presentation_vst3` in the phase tree is unknown. Record it.

**Implement.**
1. `plugins/shared/CMakeLists.txt`: plan §3.2's `if(KRATE_PRESENTATION_API) add_library(krate_presentation_vst3 STATIC ...) ... endif()`
   block verbatim (PUBLIC `KRATE_PRESENTATION_API=1`, PRIVATE nlohmann, inline MSVC flags), after the
   `KratePluginsShared` block and before `add_subdirectory(tests)` (:186). Not part of `KratePluginsShared`; linked by no
   product plugin.
2. `plugins/shared/tests/CMakeLists.txt`: complete T002's block to plan §3.16 exactly: `test_presentation_vst3.cpp`
   (`# Phase 3 (7.2)`) in its `target_sources`, `target_link_libraries(shared_tests PRIVATE krate_presentation_vst3)`,
   and `presentation_wire_codec_isolation` in the `foreach`.
3. `presentation_contract.h`, two additions, nothing else (the freeze edits are T151's):
   - after `kPresentationInterfaceUuid` (:26-27): the comment of plan §3.2 "The event path's version" ("fixed for API
     major 1; changes with the major exactly as kPresentationInterfaceUuid (DS10). Krate Demo P3-01 (check 6, the event
     route: the host-implemented receiver interface and its IID); IID byte order P3-14") and
     `inline constexpr std::array<std::uint8_t, 16> kPresentationEventReceiverUuid = {...};` from
     `node -e "console.log([...require('crypto').randomBytes(16)].map(b=>'0x'+b.toString(16).padStart(2,'0')).join(', '))"`,
     generated once and appended to `odr-search.md` "UUIDs and class IDs";
   - in `namespace PresentationLimits` (:215-240):
     `inline constexpr std::size_t kMaxRequestBytes = 1048576;   // P3-01: transport request bound; derivation in presentation-api.md "VST3 transport"`.
4. `presentation_wire_codec.h`: plan §3.2's codec block in `Krate::Plugins::Presentation::Wire`, complete: `Decoded<T>`;
   the seven request encoders and seven request decoders as listed; one `encodePresentationResponse` overload and one
   `decode<Name>Response` per response type of `presentation_contract.h:411-431`; `encodePresentationEvent` /
   `decodePresentationEvent`; `encodePresentationError` (the `errorResponseV1` document; its major is
   `kApiVersion.major`). Includes only `presentation_contract.h` and std headers (SC-011). Every function
   `[[nodiscard]]`; decoders `noexcept`.
5. `vst3/presentation_transport.h`: plan §3.2's transport block in `Krate::Plugins::Presentation`: both interfaces with
   their comments, `DECLARE_CLASS_IID` for each, and the two `constexpr` helpers declared and defined in the header with
   a stub body returning `{}` (`// T050 stub: replaced by T081`). The IID literals follow PD4 (bytes read big-endian in
   groups of four): for `IPresentationTransport` from the current `kPresentationInterfaceUuid` (T151 rewrites them with
   the v1 UUID), for `IPresentationEventReceiver` from step 3's bytes. `presentation_transport.cpp`: the two
   `DEF_CLASS_IID` lines (`funknown.h:77`).
6. `vst3/presentation_controller_adapter.h`, `vst3/presentation_host_adapter.h`, `vst3/presentation_response_stream.h`:
   plan §3.2's blocks, complete (the host adapter's "... the other ten operations, same shape" written out:
   `negotiatePresentationVersion`, `getPresentationCapabilities`, `getLifecycleStatus`, `getPresentationSchema`,
   `getPresentationState`, `performPresentationAction`, `setPresentationState`, `getOperationStatus`,
   `cancelOperation`, `clearAllHighlights`, `resetPresentationState`). `PresentationResponseStream` derives from
   `IBStream` and `ISizeableStream` (PD5). Private members may be added by the implementing tasks; the public
   declarations written here are frozen (T081, T094, T095 add private members only). The host adapter's internal
   receiver class `PresentationHostEventReceiver` is declared in its `.cpp` by T095.
7. Stub `.cpp` bodies (each line `// T050 stub: replaced by T0NN`): every encoder returns `{}`; every decoder returns
   `Decoded<T>{std::nullopt, PresentationError{...InvalidActionArguments...}}`; adapters return `kNotImplemented`;
   `supported()` returns `false`; `HostResult` carries `failure = HostCallError::TransportFailed`; the response
   stream's `write` returns `kResultFalse` and touches nothing, `setStreamSize` returns `kNotImplemented`.
8. `test_presentation_vst3.cpp`: a file comment and `#include "presentation/vst3/presentation_transport.h"`, no case.
   `presentation_wire_codec_isolation.cpp`: `#include "presentation/presentation_wire_codec.h"` and one function
   `void presentationWireCodecIsolationProbe() {}`.
9. Fixture: the core's link line becomes plan §3.3's `PUBLIC sdk vstgui_support KratePluginsShared krate_presentation_vst3`
   (remove T003's comment). `fixture_controller.h` gains, frozen from here: `struct FixtureAdapterHolder {
   Krate::Plugins::Presentation::PresentationControllerAdapter adapter; FixtureLiveToken<FixtureLiveKind::EventBridge>
   live; explicit FixtureAdapterHolder(Krate::Plugins::Presentation::IPresentationProvider& p) noexcept : adapter(p) {} };`;
   the base `public Krate::Plugins::Presentation::IPresentationTransport` beside `IFixtureCandidateTransport`;
   `DEF_INTERFACE(Krate::Plugins::Presentation::IPresentationTransport)` beside the candidate's; public
   `invokePresentationOperation` and `setPresentationEventReceiver` overrides; private
   `std::unique_ptr<FixtureAdapterHolder> adapterHolder_`. `fixture_controller.cpp`: the two new methods answer
   `kNotImplemented` (`// T050 scaffold: replaced by T091`); the candidate methods are unchanged.
   `fixture_test_support.h`: `FixtureRecordingReceiver` also derives from
   `Krate::Plugins::Presentation::IPresentationEventReceiver` (both `onCandidateEventDocument` and
   `onPresentationEventDocument` record); `fixture_test_support.cpp` gains the second override and answers both IIDs
   in `queryInterface`.

**Verify (single-task native check).** Build `krate_presentation_vst3 shared_tests KrateDemoFixture KrateDemoFixtureProbe
krate_demo_fixture_tests` capped in one command, `check-build-warnings` exits 0;
`shared_tests.exe --list-tests "[presentation]"` still lists the Phase 2 cases;
`krate_demo_fixture_tests.exe "KrateDemoFixture_TransportCandidateA"` passes;
`node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` still passes (the wire test reads the header);
`grep -nE "pluginterfaces/|public.sdk/|vstgui|nlohmann" plugins/shared/src/presentation/presentation_contract.h plugins/shared/src/presentation/presentation_wire_codec.h`
returns 0 lines (SC-011); `node tools/lint-presentation-api-guard.js` and `node tools/lint-audio-thread-allocations.js`
exit 0 (the library is gated in CMake, never in source).

---

## G7 — Failing tests and test data [P]

Every task here writes cases against the headers frozen in T003, T004 and T050. The cases compile. They fail by
assertion until the tasks named in each EXPECTED RED line land. No task here builds. Every case with a DS7 column Δ or 0
in plan §7.1 holds `FixtureDs7DeltaGuard` in that mode and ends with `requireClean()` (which prints `P3-04-RESULT`);
every case with an S column calls `requireStateEqualsViews` at the points plan §7.1 names.

### T060 [P] — `shared_tests`: the `[presentation][vst3]` cases

**Files:** `plugins/shared/tests/test_presentation_vst3.cpp`.

**FR / SC:** FR-020, FR-021, FR-023, FR-024, FR-025, FR-026, FR-073, FR-085, FR-104, SC-003, SC-021. Plan §7.2 (every
row binding).

**Cases** (each tagged `[presentation][vst3]`), exactly plan §7.2's rows: `Presentation_CodecRoundTripsValidFixtures`
(reads `KRATE_PRESENTATION_WIRE_DIR "/fixtures/valid"`, decodes each file with the decoder its file name names,
re-encodes, compares as `nlohmann::json`; `REQUIRE(count == number of files in the directory)`),
`Presentation_CodecRejectsInvalidFixtures` (reads `fixtures/invalid/index.json` from T061),
`Presentation_CodecRejectsOtherMajor` (a response with `major = kApiVersion.major + 1`, and, when
`kApiVersion.major > 0`, `major = kApiVersion.major - 1`, each → decode error; written so it holds before and after
T151), `Presentation_TransportIidMatchesUuid`, `Presentation_EventReceiverIidMatchesUuid` (both print
`P3-14-ROW {json}` with the 16 bytes of `iid.toTUID()`, `funknown.h:332`; the receiver case also requires the two UUIDs
to differ), `Presentation_TransportOperationNames`, `Presentation_TransportArgumentFailures`,
`Presentation_ResponseStreamPreSized` (rows (a) to (d) of §7.2), `Presentation_TransportRejectsOversize`,
`Presentation_TransportAnswersMaximalRequest` (4096 distinct 128-character ids; asserts the request size is ≥ 500,000
and ≤ `kMaxRequestBytes`), `Presentation_TransportMalformedRequestIsDocument`, `Presentation_HostAdapterNotSupported`,
`Presentation_EventReceiverClearedNeverCalled`. The counting test provider, the counting test streams (one `IBStream`
only, one with both interfaces recording its calls in order), the plain `EditControllerEx1` and the test receivers are
file-local classes in an anonymous namespace (search their names first). Pure ASCII.

**EXPECTED RED:** the three codec cases until T080; the two IID cases until T081; `ResponseStreamPreSized` until T081
and T094; the other transport cases and `EventReceiverClearedNeverCalled` until T094 (with T081's stream);
`HostAdapterNotSupported` until T095.

### T061 [P] — Invalid wire fixtures and their Ajv test

**Files:** new `apps/krate-demo/contracts/presentation/fixtures/invalid/*.json` (the fifteen files of plan §3.8),
`apps/krate-demo/contracts/presentation/fixtures/invalid/index.json`,
`apps/krate-demo/contracts/presentation/invalid-fixtures.test.mjs`.

**FR / SC:** FR-025, SC-004. Plan PD8, §3.8 (file list and the three `scrollFraction` responses, binding).

**Test first:** `invalid-fixtures.test.mjs` (node:test, Ajv 8.20.0 as Phase 2's test loads it; schemas loaded by file
stem and compiled with the `$id` each declares, so no version URN literal appears in the test or the index): for every
`index.json` row the file exists, Ajv rejects it against `<stem>#/$defs/request|response`, and `codecError` is
`invalid_action_arguments` (request) or `decode` (response); every file in the directory except `index.json` has a row.
Run it before the fixtures exist: fails.

**Implement.** The fifteen documents, one rejected shape each, every bound from `PresentationLimits`
(`presentation_contract.h:215-240`); `get-presentation-state.response.scroll-overflow.json` holds the literal `1e999` as
text. Response fixtures copy `fixtures/valid/get-presentation-state.response.json` (its current `apiVersion`; T152
moves it to major 1).

**Verify.** Node lane: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` passes (Phase 2's test and the
new one).

### T062 [P] — `fixture_bundle_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_bundle_test.cpp`.

**FR / SC:** FR-007, FR-017, FR-019, FR-059, SC-002, SC-014. Plan §7.1 rows `DiscoverAndNegotiateThroughBundle`,
`BundleLocatorRefusesSystemRoots`, `ProfundumNotSupported` (binding), PD7.

**Cases.** `KrateDemoFixture_DiscoverAndNegotiateThroughBundle` `[krate-demo][fixture][bundle]`:
`findFixtureBundle("KrateDemoFixture")` (refusal empty), `VST3::Hosting::Module::create` (`module.h:160`), controller
from the factory, `initialize` with a `Steinberg::Vst::HostApplication`, reference count read by `addRef()` /
`release()` before the query, `queryInterface(IPresentationTransport::iid)` = `kResultOk`,
`PresentationHostAdapter(controller).negotiatePresentationVersion({{0,0},{9,9}})` returns
`Krate::Plugins::Presentation::kApiVersion` (symbolic: 0.1 until T151, 1.0 after), release, count equal to the
pre-query value (prints `P3-13-ROW {json}`), `terminate`. `KrateDemoFixture_BundleLocatorRefusesSystemRoots`:
`checkBundlePath` refuses a path under each of `%LOCALAPPDATA%\Programs\Common\VST3`, `%CommonProgramFiles%\VST3`,
`%CommonProgramFiles(x86)%\VST3`, one outside the tree and a `VST3/<other config>/` bundle; accepts the real one; no
path is loaded. `KrateDemoFixture_ProfundumNotSupported` `[.][krate-demo-profundum]`: allowed root
`<repo>/build/krate-demo-probes` only; loads `build/krate-demo-probes/VST3/Release/Profundum.vst3`; `kNoInterface`;
host adapter `supported() == false`; prints `P3-15-ROW {json}`. Never run by an agent (lane P).

**EXPECTED RED:** `BundleLocatorRefusesSystemRoots` until T087; `DiscoverAndNegotiateThroughBundle` until T091, T094,
T095.

### T063 [P] — `fixture_schema_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_schema_test.cpp`.

**FR / SC:** FR-005, FR-039, FR-103, SC-020. Plan §7.1 rows `GatedSchemaHasFiveElements`,
`SchemaStableWithAndWithoutEditor`, `SchemaValidatesAgainstHelpers` (binding, including the exact per-element
`actions` lists in add. §4.3 order and the capability set).

**Cases** `[krate-demo][fixture][schema]`, each with `FixtureDs7DeltaGuard(Ds7Mode::ViolationsOnly)`, all through
`FixtureSession` typed calls. **EXPECTED RED** until T090, T091 (and T080, T081, T087 underneath).

### T064 [P] — `fixture_state_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_state_test.cpp`.

**FR / SC:** FR-035 to FR-038, FR-052, v0 FR-015. Plan §7.1 rows `StateEqualsViews` (with the `unknown_element` row),
`CompleteState`, `SetStateAllOrNothing`, `ResetToDefaults`, `VisibilityAndTabSwitch` (binding: FR-036 first, exactly
one `FixtureOverlayPopup` and one shown `FixtureTooltipView` after two `open` and two `show_tooltip`, counted through
`FixtureTestAccess::frameOverlayCount` and the live counts; then FR-035).

**Cases** `[krate-demo][fixture][state]`. **EXPECTED RED** until T090, T091, T092.

### T065 [P] — `fixture_events_test.cpp` and `fixture_errors_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_events_test.cpp`,
`apps/krate-demo/fixture-plugin/tests/fixture_errors_test.cpp`.

**FR / SC:** FR-023, FR-031, FR-033, FR-034, FR-019 (`P3-02`). Plan §7.1 rows `NoOpSuccess`, `EventEmission`,
`EventsOnUiThreadOnly`, `ErrorPrecedence` (binding).

**Cases** `[krate-demo][fixture][events]` and `[krate-demo][fixture][errors]`. `EventsOnUiThreadOnly`: the receiver
records the thread of every event of `select`, `open`, `highlight`, a `cancel_operation` issued from a non-UI request
thread on a pending operation, a timeout through the injected clock, and `reset_presentation_state`; each equals the UI
thread, and the cancelled operation's terminal event arrives only after the next drain; prints `P3-02-RESULT {json}`.
`ErrorPrecedence`: one row per reachable check step of `presentation-api.md` "Errors" (:580-630), each a request that
fails two steps; the lowest step's code wins; each row is issued from a non-UI request thread while the UI thread is held
on a `std::latch`, and its error response must return while the latch is held (10 s hang guard per row). **EXPECTED
RED** until T090, T091, T092.

### T066 [P] — `fixture_async_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_async_test.cpp`.

**FR / SC:** FR-032, FR-041, FR-050, FR-051, FR-093, v0 FR-016, v0 FR-034, `P3-05`. Plan §7.1 rows
`CompletedAfterApplied`, `TimeoutPath`, `CancelPath`, `FailurePaths`, `OperationRecords`, `PendingLimit`,
`QueriesFromSnapshot`, `NestedDrainDuringApply` (binding), §3.3 "Drain and re-entry".

**Cases** `[krate-demo][fixture][async]`. Seams through `FixtureTestAccess::seams(controller)`: an injected clock (a
test-owned `steady_clock::time_point` advanced by hand), `applyDelay`, `failApplyOn`, `onApply`. A case whose subject
operation is never applied ends with one applied `select` (the Δ bar is not vacuous). `CompletedAfterApplied`,
`FailurePaths`, `TimeoutPath` and `CancelPath` print `P3-05-RESULT {json}` (case, operation, status sequence seen,
terminal status and reason, terminal events counted). `NestedDrainDuringApply`: A and B queued; `onApply` makes A's
apply queue C and call `FixtureTestAccess::drain` re-entrantly; 10 s hang guard; after the outer drain: state equals
views, the published snapshot includes C's change, exactly one terminal event per operation, and C's events precede
A's terminal event. **EXPECTED RED** until T090, T091.

### T067 [P] — `fixture_threads_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_threads_test.cpp`.

**FR / SC:** FR-040, FR-048, FR-049, FR-054, FR-090, DS7, SC-005, SC-006, `P3-04`. Plan §7.1 rows `UiThreadDispatch`,
`UiThreadCheckDetectsViolation`, `AudioThreadTakesNoPresentationLock`, `LockSeamDetectsAudioThreadAcquisition`,
`AutomationDuringPresentation`, `PresentationDoesNotChangeParameters` (binding).

**Cases** `[krate-demo][fixture][threads]`. The audio thread is a `std::thread` running the processor's `process()` on a
preallocated `ProcessData` (48 kHz, 128-sample stereo) in a loop; `FixtureLockProbe::setAudioThread` names it. The
negative control calls `FixtureTestAccess::snapshotLock(...).lock()/unlock()` and `dispatcherLock(...)` once each from
inside that loop and requires `stats().audioAcquisitions >= 1` per lock. `UiThreadCheckDetectsViolation` holds
`ScopedExpectedUiThreadViolation` around `FixtureTestAccess::mutateFromThisThread` on a second thread and requires
exactly one new violation. `AutomationDuringPresentation`: plan §7.1's row exactly (processor-path gain changes checked
through `appliedGain` once `processCalls` advanced, `setParamNormalized` on the UI thread, the slider equals the
normalized gain whenever the controls page is visible and at the end, the issuer's counts). **EXPECTED RED** until T082,
T085, T090, T091.

### T068 [P] — `fixture_lifecycle_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_lifecycle_test.cpp`.

**FR / SC:** FR-042 to FR-047, FR-057 (cases), v0 FR-032, SC-007 (cases). Plan §7.1 rows `EditorUnavailable`,
`EditorDestructionCancels`, `OperationIdsAcrossEditors`, `ShutdownResolves`, `StateRestorationRoundTrip`,
`DestroyDuringRequests` (binding, including one `REQUIRE` per `FixtureLiveKind` and the `P3-13` refcount row).

**Cases** `[krate-demo][fixture][lifecycle]` (the (L) cases of FR-053; T121 selects them with
`[krate-demo][lifecycle]`). `DestroyDuringRequests`: 200 rounds; two request threads issue mixed operations through
`FixtureSession::call` while the UI thread closes the editor (`removed()` and release), reopens it, and in the last
round calls `terminate`; every request returns (10 s guard per join); after the rounds and after `terminate`, every
live-object kind equals its pre-round baseline and the controller and sink refcounts equal their pre-query values;
prints `P3-13-ROW {json}`. **EXPECTED RED** until T090, T091, T092, T094.

### T069 [P] — `fixture_timer_test.cpp` and `fixture_popup_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_timer_test.cpp`,
`apps/krate-demo/fixture-plugin/tests/fixture_popup_test.cpp`.

**FR / SC:** FR-041, FR-058, FR-061, SC-009, `P3-10`. Plan §7.1 rows `TimerDrivenCompletionWin32` (with its timeout
row), `PopupRealisations` (binding).

**Cases.** `KrateDemoFixture_TimerDrivenCompletionWin32` `[krate-demo][fixture][timer]`: `FixtureSession(Drain::Timer)`,
`applyDelay` 50 ms, editor open headless, pump `PeekMessageW` / `TranslateMessage` / `DispatchMessageW` on the test thread
until `completed` or a 10 s deadline (`FAIL` at the deadline); require `completed` and the drain thread equal to the UI
thread; S after it. Timeout row: `timeoutMs` = 50 under a longer apply delay, the injected clock advanced past it,
nothing but the pump runs; the record ends `failed` with `operation_timeout` and its terminal event arrives on the UI
thread within the deadline; S after it. Prints `P3-10-RESULT {json}` (completion within the deadline, drain thread =
UI, the timeout row's status and reason). `KrateDemoFixture_PopupRealisations` `[krate-demo][fixture][popup]`: `open`
then `close` of `controls.mode_popup` from a request thread; after each drain the frame holds / does not hold a
`FixtureOverlayPopup`; `FixtureTestAccess::overlayPopupOpens() == 1` and `overlayPopupCloses() == 1` (deltas);
`requireStateEqualsViews`. The negative half of FR-061 is T072's static `COptionMenu` rule. **EXPECTED RED** until T086,
T090, T091, T092.

### T070 [P] — `fixture_timing_test.cpp` (lane T only)

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_timing_test.cpp`.

**FR / SC:** FR-055, DS9, SC-008. Plan §7.1 row `PresentationDoesNotDelayProcess`.

**Case** `KrateDemoFixture_PresentationDoesNotDelayProcess` `[krate-demo][fixture][performance]`, DS9 exactly: 48 kHz,
128-sample stereo, process thread paced by spinning on `steady_clock` to each 2.667 ms deadline, N = 20,000 calls,
durations into a preallocated `std::vector<std::chrono::nanoseconds>` reserved before the run; three baseline runs
(editor open, no operation), one measured run with the FR-054 issuer (K = 64) issuing 1,000 `select` spread over the
first 16,000 calls while the UI thread drains; bar = 1.5 x the largest baseline p99.9;
`REQUIRE(measured p99.9 <= bar)`, `REQUIRE(completed == 1000)`, `REQUIRE(rejected == 0)`; prints `P3-06-RESULT {json}`
with every number FR-055 lists. Never run by an agent: the `[performance]` tag keeps it out of every gate (lane T).

**EXPECTED:** compiled only; never in a gate.

### T071 [P] — `fixture_transport_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_transport_test.cpp`.

**FR / SC:** FR-056, FR-089. Plan §7.1 rows `SinkReentryRejected`, `EndToEndThroughTransport` (binding).

**Cases** `[krate-demo][fixture][transport]`. `SinkReentryRejected`: from inside `onPresentationEventDocument`, the
session receiver's `onEvent` calls `perform_presentation_action` through the transport and requires the
`action_execution_failed` document with reason `reentrant_call`; it also calls `get_presentation_state` and
`get_operation_status` (for the operation being delivered), each a normal, schema-shaped response, never
`reentrant_call`; all inside one 10 s hang guard; state equal before and after. `EndToEndThroughTransport`: a
`PresentationHostAdapter` on the in-process controller; every request on a non-UI thread; FR-056's steps; after each
drain `requireStateEqualsViews`. **EXPECTED RED** until T090 to T095.

### T072 [P] — `fixture-isolation.test.mjs`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs`.

**FR / SC:** FR-002, FR-003, FR-054 (static half), FR-061 (negative half), FR-106, SC-004, SC-020 (CMake grep), SC-022.
Plan §7.3 last paragraphs (every rule and every self-check seed, binding).

**Test** (node:test, `node:` modules only), with comments stripped where the plan says: the processor-include rule
(transitive through fixture `src/`: no `presentation/` path, `krate_presentation_vst3`, `<mutex>`, `<shared_mutex>`); no
`IMessage` / `IConnectionPoint` in `src/`; the CMake rules (no `krate_plugin_install_`, `install(`, `POST_BUILD`,
`add_custom_command`); the three plug-view-transport rules (a class other than `FixtureController` listing a
`\bI\w*Transport\b` base; `DEF_INTERFACE(I\w*Transport)` outside `fixture_controller.{h,cpp}`; `I\w*Transport::iid` in
`src/` outside the controller, and a view- or editor-named receiver calling `queryInterface` with a transport IID in
`src/` or `tests/`); no `\bCOptionMenu\b` in fixture `src/` outside `fixture_probe_popups.{h,cpp}`; every
`KRATE_DEMO_FIXTURE_PROBE_POPUPS` in the fixture's CMake files inside a `target_compile_definitions(` whose first
argument is `krate_demo_fixture_probe_core`. Each rule has the self-check of plan §7.3 that seeds it in a temp copy and
requires a failure, and requires the real `FixtureController` declaration and the real CMake file to pass.

**EXPECTED:** passes on the tree as it stands after T050 ((b) and (c) are gone). Not run by the gate (no orchestrator
lane); the task runs `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs` itself.

**Group 7 gate expectation:** every case above red exactly as its EXPECTED RED line says;
`KrateDemoFixture_TransportCandidateA` and the Phase 2 `[presentation]` cases stay green.

---

## G8 — Building blocks [P]

Each task implements its own files to the frozen declarations and may add private members to its own headers. It names
the cases it turns green. No build in this group.

### T080 [P] — The wire codec

**Files:** `plugins/shared/src/presentation/presentation_wire_codec.cpp` (and private additions to its `.h` only if a
helper must be declared; the public functions stay as T050 froze them).

**FR / SC:** FR-024, FR-025, SC-011. Plan §3.2 codec block, "Non-finite and out-of-range numbers" (binding), PD8.

**Turns green:** `Presentation_CodecRoundTripsValidFixtures`, `Presentation_CodecRejectsInvalidFixtures`,
`Presentation_CodecRejectsOtherMajor`.

**Implement.** `nlohmann::json` in the `.cpp` only; every decoder catches every exception and returns `error` with
`ErrorCode::InvalidActionArguments` and a static field name; a key that `additionalProperties: false` forbids is a decode
error; the two `scrollFraction` doubles are range-checked by `!(v >= 0.0 && v <= 1.0)` only; enum strings go through
`toWireName` / `parseWireName`; every bound from `PresentationLimits`; a response whose `apiVersion.major` is not
`kApiVersion.major` fails to decode (the negotiate response's own `result` may be any version); event documents carry no
`apiVersion`. Objects are written key by key in schema order (no `unordered_map` iteration). The request byte bound is
the adapter's (T094), not the codec's.

### T081 [P] — Response stream and the IID derivation

**Files:** `plugins/shared/src/presentation/vst3/presentation_response_stream.cpp`,
`plugins/shared/src/presentation/vst3/presentation_transport.h` (helper bodies only),
`plugins/shared/src/presentation/vst3/presentation_transport.cpp`.

**FR / SC:** FR-020, FR-073, FR-085, FR-019 (`P3-14`). Plan PD3, PD4, PD5 (binding).

**Turns green:** `Presentation_TransportIidMatchesUuid`, `Presentation_EventReceiverIidMatchesUuid`; with T094
`Presentation_ResponseStreamPreSized`.

**Implement.** `presentationIidLongs()` / `presentationReceiverIidLongs()`: the four big-endian longs of
`kPresentationInterfaceUuid` / `kPresentationEventReceiverUuid` (`l1 = b0<<24|b1<<16|b2<<8|b3`, ...), `constexpr`, plus a
`static_assert` in the `.cpp` that each equals the `DECLARE_CLASS_IID` literals. `PresentationResponseStream`
(`ibstream.h:44-60`, :72-84): `setStreamSize` does the one allocation (catches `std::bad_alloc`, returns
`kOutOfMemory`); `getStreamSize` reports it; `write` copies into the reserved bytes at the position and returns
`kResultFalse` past the end, writing nothing and allocating nothing; `read`; `seek` (`kIBSeekSet` / `Cur` / `End`,
refuses negative); `tell`; hand-written `queryInterface` (answers `IBStream` and `ISizeableStream`) / `addRef` /
`release` (atomic count); `const std::string& bytes() const noexcept`. No `rt-alloc-ok`, no lint change.

### T082 [P] — Fixture processor

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_processor.{h,cpp}`.

**FR / SC:** FR-003, FR-040, FR-090. Plan §3.3 Sources row `fixture_processor`.

**Implement.** `process()` reads `gain` / `bypass` from `inputParameterChanges` (last point of each queue), applies a
per-block gain (bypass passes input through), stores `appliedGain_` and increments `processCalls_` with relaxed stores;
`getState` writes `gain` (float) and `bypass` (int32) through `IBStreamer` little-endian; `setState` reads them. No
presentation include, no `<mutex>`, no allocation in `process()` (FR-003). **Part of** the green of
`AutomationDuringPresentation` and `PresentationDoesNotChangeParameters` (with T090, T091).

### T083 [P] — Operation tracker and snapshot

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_operation_tracker.{h,cpp}`,
`apps/krate-demo/fixture-plugin/src/fixture_snapshot.{h,cpp}`.

**FR / SC:** FR-030, v0 FR-016, v0 FR-034. Plan §3.3 rows `fixture_operation_tracker`, `fixture_snapshot`.

**Implement.** Tracker: ids strictly increasing per instance (never reused across editors); at most 256 non-terminal
(`kMaxNonTerminalOperations`); a ring of 256 terminal records (`kMaxKeptOperationRecords`), the oldest dropped; status
changes validated with `isValidStatusTransition`; guarded by one `FixtureTrackedMutex`, held for the update only.
Snapshot: `std::shared_ptr<const FixtureSnapshotData>` swapped under its `FixtureTrackedMutex`, held for the swap only;
`current()` copies the pointer under the lock.

### T084 [P] — UI dispatcher

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_ui_dispatcher.{h,cpp}`.

**FR / SC:** FR-030, DS6. Plan §3.3 row `fixture_ui_dispatcher` (capacity rule, binding), "Drain and re-entry".

**Implement.** A bounded queue under one `FixtureTrackedMutex`; `push` from any thread (`Full` when all 512 slots are
taken); `markCancelled` in place (no new slot); `takeAll` moves every entry out under the lock and returns with the lock
released (the provider applies with no lock held). No timer, no `Call::later`.

### T085 [P] — UI-thread check, test seams, tracked mutex, live objects

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_ui_thread_check.{h,cpp}`,
`apps/krate-demo/fixture-plugin/src/fixture_test_seams.{h,cpp}`, `apps/krate-demo/fixture-plugin/src/fixture_live_objects.{h,cpp}`.

**FR / SC:** DS6, DS7, FR-044 (counters), FR-048, FR-054 (lock-identity seam), SC-005, SC-006. Plan §3.3 rows
`fixture_ui_thread_check`, `fixture_test_seams`, `fixture_live_objects`.

**Implement.** `checkMutation`: counts every check (static atomic) and every off-UI-thread call (static atomic), in every
configuration; in Debug `assert`s on a violation unless a `ScopedExpectedUiThreadViolation` is alive (a static atomic
depth); `ScopedExpectedUiThreadViolation`'s destructor asserts exactly one violation was counted while it lived.
`FixtureTrackedMutex`: wraps `std::mutex`; on each acquisition compares `std::this_thread::get_id()` with the probe's
audio thread (an `std::atomic<std::thread::id>` set by `FixtureLockProbe::setAudioThread`) and increments its own
`audio` or `other` counter. Live objects: one `std::atomic<int>` per kind.

### T086 [P] — Overlay views

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_overlays.{h,cpp}`.

**FR / SC:** DS8, FR-035, FR-036, FR-061. Plan §3.3 rows `fixture_overlays`, "Editor".

**Implement.** `FixtureOverlayPopup`: an in-frame `CViewContainer` drawing its option rows; a mouse click on a row calls
`onPick` (an `onMouseDown` override definition; any base call is the qualified `CViewContainer::onMouseDown(...)`, rule
5); its constructor and `removed` count opens and closes (`openCount()` / `closeCount()`); it never creates a
`COptionMenu`. `FixtureHighlightOverlay`: a transparent `CView` drawing a frame in the style's colour, mouse-transparent.
`FixtureTooltipView`: a plugin-drawn `CView` with text. `FixtureTabPage`: a `CViewContainer`. Each counted by its token.
No platform call (works in a headless frame).

### T087 [P] — Fixture test support and test access

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_test_support.cpp`,
`apps/krate-demo/fixture-plugin/tests/fixture_test_access.cpp`.

**FR / SC:** FR-007 (PD7 locator), FR-008, FR-048, FR-052, FR-054 (issuer). Plan PD7 (binding), §7.1 "Shared test
support".

**Turns green:** `KrateDemoFixture_BundleLocatorRefusesSystemRoots`; supports every other fixture case.

**Implement.** Every declaration T004 froze (as T050 extended it). `findFixtureBundle`: `GetModuleFileNameW(nullptr,
...)`, walk up 1 to 3 levels for `VST3/<KRATE_DEMO_FIXTURE_CONFIG>/<name>.vst3` (only that configuration),
fallback `KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR`; `weakly_canonical`; refuse under the three system roots (read from
`%LOCALAPPDATA%`, `%CommonProgramFiles%`, `%CommonProgramFiles(x86)%`) or outside the directory that holds `bin/`;
print `FIXTURE-BUNDLE <path>` on success. `FixtureSession::call` and the typed calls use the codec (T080) and
`PresentationResponseStream` (T081) through `IPresentationTransport`; the receiver decodes each document with
`decodePresentationEvent`. `FixtureDs7DeltaGuard` and `requireStateEqualsViews` as plan §7.1 binds them.
`FixtureTestAccess` reads the frozen private members of the controller, provider, processor, dispatcher and snapshot;
`views()` asks the controller's `FixtureViewHost::readViews()`.

**Group 8 gate expectation:** the codec, IID and locator cases green; every other case still red as its G7 line says.

---

## G9 — Provider, controller, editor, probe popups, adapters [P]

### T090 [P] — Fixture provider

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_provider.{h,cpp}`.

**FR / SC:** FR-005, FR-030 to FR-041, FR-045, FR-046, FR-050, FR-051, FR-093, FR-103 (schema half), DS6. Plan §3.3 "UI
thread and timer", "Order of apply", "Drain and re-entry" (binding), §3.4 first paragraph.

**Turns green (with T091, T092):** every case of T063 to T069 and T071 except the timing case; with T094 the lifecycle
cases.

**Implement.** The element table of FR-004 (five elements, defaults, `actions` lists exactly as plan §7.1's
`SchemaValidatesAgainstHelpers` row), `schemaRevision` 1, the FR-005 capabilities; under
`KRATE_DEMO_FIXTURE_PROBE_POPUPS` the two `probe.` popup elements (seven in all). Requests: the eight check steps in order
on the calling thread from the snapshot (FR-031); a passing mutation gets an id from the tracker and is pushed
(`too_many_pending_operations` when the tracker or the dispatcher is full); queries answer from the snapshot at once,
never `accepted` (FR-093); `cancel_operation` marks the record `cancelled` under the dispatcher lock and the entry in
place; no event is ever sent on a request thread (FR-023). `onUiTick` (UI thread): `takeAll`, then per entry with no
lock held: apply through `FixtureViewHost` (honouring `applyDelay` against the injected clock, `failApplyOn`,
`onApply`), publish the snapshot built from `readViews()` at publish time, mark terminal, send state events only for a
real change, then the one terminal event; a cancelled entry sends its terminal event only; timeouts checked here; nested
ticks drain (`inDrain_` depth counter). `onEditorClosing`: every non-terminal operation → `cancelled` /
`operation_cancelled` reason `editor_closed`, no event, records kept. `shutdown`: the same, then the sink is cleared and
never called again. A tab switch to `main.about_tab` closes the popup, clears highlights and hides the tooltip of the
hidden subtree (FR-035). No parameter is read or written (FR-040).

### T091 [P] — Fixture controller

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_controller.{h,cpp}`.

**FR / SC:** FR-004, FR-022, FR-023, FR-042, FR-043, FR-047, FR-048, FR-090, DS7. Plan §3.3 rows `fixture_controller`,
"Editor", "UI thread and timer".

**Implement.** `initialize`: base, the two parameters, UI thread recorded, `uiCheck_` set,
`provider_ = std::make_unique<FixtureProvider>(*this, uiThread_)`,
`adapterHolder_ = std::make_unique<FixtureAdapterHolder>(*provider_)`, `adapter.setUiThread(uiThread_)`,
`provider_->setPresentationEventSink(&adapter)` (the adapter is the sink, plan §3.2). `invokePresentationOperation` /
`setPresentationEventReceiver` forward to `adapterHolder_->adapter`. The candidate members and methods stay as they are
until T100 (`TransportCandidateA` stays green). `terminate`: `provider_->shutdown()`, clear the receiver, destroy holder
then provider, base. `setComponentState` reads the processor's two values into the parameters. `createCustomView`
builds the custom views of the uidesc by name (two tab buttons, the page host with two `FixtureTabPage`s, the gain
`CSlider`, the mode-popup trigger; in the probe build the two probe buttons) and fills `views_`; registers
`controls.gain_control.tooltip` as a `FixtureTooltipView` overlay bound to the gain control. `didOpen` / `willClose`
call `provider_->onEditorOpened()` / `onEditorClosing()` and clear `views_` on close. `onUiTick` calls
`provider_->onUiTick()` (and the responder's drain until T100). `FixtureViewHost` methods mutate the views, each
mutation first calling `uiCheck_.checkMutation("<site>")`; `openProbePopup` calls `FixtureProbePopups::openNative` /
`openGeneric` (probe build only). The tab selection is controller UI state, never a parameter (FR-004).

### T092 [P] — Fixture editor

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_editor.{h,cpp}`.

**FR / SC:** DS6, FR-058, FR-004 (no zoom). Plan §3.3 row `fixture_editor`.

**Implement.** `open`: base, then a 10 ms `CVSTGUITimer` on the calling thread when the provider's seams say `Timer`
(none with `Explicit`), callback `controller->onUiTick()`; `close`: stop and release the timer first, then the base.
Never calls `enableZoom`.

**Ruling (main loop, 2026-12-16).** The editor reads the trigger through two private-access lines:
`friend class FixtureEditor;` in `fixture_controller.h` and `fixture_provider.h`, beside `friend struct
FixtureTestAccess;` (no public declaration changes). `open` reads `controller->provider_->seams_.drain` after the base
succeeds. Implemented by the main loop; the build resumed with `unblock: ["T092"]`.

### T093 [P] — Probe popups (probe variant only)

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_probe_popups.{h,cpp}`.

**FR / SC:** FR-062 (a), (b), FR-063 (platform tooltip), FR-084, FR-103. Plan §3.4 (binding), PD9.

**Implement.** `openNative`: build a `COptionMenu`, `popup(frame, where, [](COptionMenu*) {...})` in the callback form
(`vstgui4/vstgui/lib/controls/coptionmenu.h:292-294`), return after `popup()` returns. `openGeneric`:
`frame->getPlatformFrame()->setupGenericOptionMenu(true)` (`iplatformframe.h:87`) as
`plugins/iterum/src/controller/controller.cpp:855-871`, then the same call. Tooltip:
`getPlatformFrame()->showTooltip(rect, text)` / `hideTooltip()` (`iplatformframe.h:45`, :47). `where` is internal only.
Every call guards a null platform frame (returns false). `node tools/lint-option-menu-popup.js` stays clean (T011 scans
this directory).

### T094 [P] — Plugin-side controller adapter

**Files:** `plugins/shared/src/presentation/vst3/presentation_controller_adapter.{h,cpp}`.

**FR / SC:** FR-020 to FR-023, FR-085, FR-089, FR-091, FR-104, SC-021. Plan §3.2 controller adapter (per-request order,
binding), §3.7 (every row, binding), PD5.

**Turns green:** `Presentation_TransportOperationNames`, `Presentation_TransportArgumentFailures`,
`Presentation_ResponseStreamPreSized` (with T081), `Presentation_TransportRejectsOversize`,
`Presentation_TransportAnswersMaximalRequest`, `Presentation_TransportMalformedRequestIsDocument`,
`Presentation_EventReceiverClearedNeverCalled`, and with T090 / T091 `KrateDemoFixture_SinkReentryRejected`.

**Implement.** Per request, in this order: name by exact comparison with `WireNameTable<PresentationOperation>::kNames`
(`kInvalidArgument`, stream untouched); argument checks (null request with bytes, negative length, null response →
`kInvalidArgument`); `response->queryInterface(ISizeableStream::iid, ...)` (absent → `kInvalidArgument`, no provider
call, stream untouched); `requestBytes > PresentationLimits::kMaxRequestBytes` → the `invalid_action_arguments` document
before parsing; decode (step 1); re-entry (FR-089: `delivering_` read on the UI thread only, a mutating operation →
`action_execution_failed` reason `reentrant_call`, no provider call); the provider method; encode into a `std::string`
(`std::bad_alloc` → `kInternalError`, stream untouched); `setStreamSize(size)` exactly once (not `kResultOk` →
`kInternalError`); one `write` of the whole document (refused or short → `kInternalError`). Event bridge:
`onPresentationEvent` (UI thread) encodes and calls the receiver with `delivering_ = true`, no lock held.
`setPresentationEventReceiver`: off the UI thread → `kResultFalse`; an `FUnknown` without
`IPresentationEventReceiver::iid` → `kNoInterface`; one `addRef`, released on clear and in the destructor. Distinctive
names only (PD5).

### T095 [P] — Host-side adapter

**Files:** `plugins/shared/src/presentation/vst3/presentation_host_adapter.{h,cpp}`.

**FR / SC:** FR-026. Plan §3.2 host adapter block, §3.7 "Host adapter" row.

**Turns green:** `Presentation_HostAdapterNotSupported`; with T091, T094 `KrateDemoFixture_EndToEndThroughTransport` and
`KrateDemoFixture_DiscoverAndNegotiateThroughBundle`.

**Implement.** `queryInterface` on the controller (never throws); `supported() == false` on `kNoInterface`; typed calls
encode, `invokePresentationOperation` into a `PresentationResponseStream`, decode (`MalformedResponse` on a decode
failure or another major); `invokeRaw`; `setEventCallback` registers a file-local `PresentationHostEventReceiver`
(implements `IPresentationEventReceiver`, hand-written refcount) that forwards each document; the destructor clears the
receiver. No plugin-specific name, element id or schema.

**Group 9 gate expectation:** every non-hidden, non-performance case of `krate_demo_fixture_tests` and every
`[presentation]` case of `shared_tests` green; zero warnings for all native targets.

---

## G10 — One transport (sequential)

### T100 — Port of candidate (a): `KrateDemoFixture_TransportChecks`, delete the candidate interface and responder, re-measure `P3-01`

**Files:** `apps/krate-demo/fixture-plugin/CMakeLists.txt`, `apps/krate-demo/fixture-plugin/src/fixture_controller.{h,cpp}`,
`apps/krate-demo/fixture-plugin/tests/fixture_transport_checks_test.cpp`,
`apps/krate-demo/fixture-plugin/tests/fixture_test_support.{h,cpp}`; deleted
`src/fixture_candidate_transport.{h,cpp}`, `src/fixture_candidate_a.{h,cpp}`, `src/fixture_candidate_responder.{h,cpp}`;
`specs/krate-demo/probes/records/P3-01/rows.jsonl` (replaced), new `specs/krate-demo/probes/records/P3-01/rows-stage2.jsonl`,
`specs/krate-demo/probes/results.md` (`P3-01` only).

**FR / SC:** FR-013, FR-014, FR-017, FR-106 ("the fixture carries one transport"), SC-002 (case list), SC-013. Plan §3.5
"Port of candidate (a)", "Per-call fields".

**Failing test first.** In `fixture_transport_checks_test.cpp`, rename the case to `KrateDemoFixture_TransportChecks`
`[krate-demo][fixture][transport]` and port its body: `IPresentationTransport::iid`, its host side through
`PresentationHostAdapter`, the eight checks as before; check 3 also requires
`PresentationHostAdapter(plainController).supported() == false`; check 5's mutating `select` is drained after the latch,
so `FixtureDs7DeltaGuard` runs in the default mode; `arrivalThread` per row from a counting provider seam
(`FixtureTestAccess`), and the refcount row from `addRef()` / `release()` return values. Build capped; run it by name: it
passes (the controller forwards to the adapter since T091). Record the run.

**Implement.** Delete the candidate interface, (a) and the responder sources, their CMake entries, the controller's
evaluation members, base, `DEF_INTERFACE`, methods and includes, and the receiver's candidate base and override in test
support. Build `krate_demo_fixture_tests KrateDemoFixture KrateDemoFixtureProbe` capped, 0 warnings.

**Re-measure (plan §3.5).** Rename `records/P3-01/rows.jsonl` to `rows-stage2.jsonl`; run `KrateDemoFixture_TransportChecks`
by name and write its `P3-01-ROW` lines to a new `rows.jsonl`. Update `P3-01`'s Records (both files) and Result ("rows
from the shipped interface, host adapter and provider at stage 4; `rows-stage2.jsonl` is the evaluation's measurement
of the minimal candidate"); the Answer is unchanged.

**Verify.** `--list-tests` lists no `TransportCandidate` case; `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs`
passes (one transport, no `IMessage`, no plug-view transport); `node specs/krate-demo-phase3/evidence/check-case-list-and-hashes.mjs --cases`
exits 0.

---

## G11 — Spike (sequential)

### T110 — Spike presentation RPC methods, teardown, CMake gating

**Files:** `apps/krate-demo/probes/host-spike/CMakeLists.txt`, `apps/krate-demo/probes/host-spike/src/rpc_methods.cpp`,
new `apps/krate-demo/probes/host-spike/src/presentation_methods.cpp`.

**FR / SC:** FR-027, FR-028, FR-029, FR-062 (close timer), FR-108 (topmost), FR-111, SC-019 (methods). Plan §3.6 (method
table with every error row and the order of checks, "Teardown", "Why `hold_ui`", binding), PD9, PD10, PD11.

**Failing check first.** Build `krate_demo_host_spike` capped before the methods exist, then send
`presentation_supported` headless through `apps/krate-demo/probes/driver/probe-driver.mjs`: method not found. Record it.

**Implement.**
- CMake: plan §3.6's `if(KRATE_PRESENTATION_API) target_sources(... src/presentation_methods.cpp)
  target_link_libraries(... krate_presentation_vst3) endif()`; with the option OFF the spike builds as Phase 1 left it.
- `rpc_methods.cpp`: `registerRpcMethods` (:657) calls `registerPresentationMethods(server, context)` inside
  `#if KRATE_PRESENTATION_API` / `#endif`; `runStopSequence` (:540) calls `presentationStop(c)` before its step 1, under
  the same guard; `editor_open` (:1074) reads an optional boolean `topmost` after `requireWindowMode` (:1075) and calls
  `SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)` on the UI thread; a
  non-boolean `topmost` → `kInvalidParams`.
- `presentation_methods.cpp` (inside `#if defined(_WIN32)`, Phase 1 PD12): `presentation_supported` (`On::Ui`; creates
  and caches the `PresentationHostAdapter` after `load`, published with a release store; `kWrongState` when nothing is
  loaded or once `stop` began), `presentation_call` (`On::Ipc`; logs `presentation_call_entered` with `threadName()`;
  `inFlight_` / `stopping_` exactly as plan §3.6 "Teardown"; answers `{ "response": object, "entryThread": string }` or
  `{ "transportResult": int }`), the `presentation_events` notification through `RpcServer::notify` from the UI thread
  with `thread` and `tNs` (the receiver logs `presentation_event`), `popup_close_timer` (checks in the order
  `kInvalidParams` → `kNeedsWindow` → `kWrongState`; `SetTimer(nullptr, 0, afterMs, TimerProc)`; `end_menu` →
  `EndMenu()`, `close_editor` → `EditorSession::close`; logs `popup_close_timer_fired` with `popupReturned` and
  `close`), `hold_ui` (`On::Ui`, `::Sleep(ms)` for 1..10000, else `kInvalidParams`; answers `{ "held": ms, "thread":
  "ui" }`), and `presentationStop(SpikeContext&)` with the four teardown steps of plan §3.6 (`stopping_`, wait for
  `inFlight_ == 0` with a 10 s guard and `presentation_stop_timeout`, destroy the adapter only on the UI thread else
  leak it and log `presentation_adapter_abandoned`, log `presentation_stopped`). No method takes or returns a
  coordinate; `window_info` (:1105) unchanged; no input synthesised. Spike code is not tidied (Phase 1 DS3).

**Verify.** Single-task native check: build `krate_demo_host_spike` capped, 0 warnings.
`node apps/krate-demo/probes/checks/spike-isolation.mjs` and `--self-test`,
`node --test apps/krate-demo/probes/checks/spike-isolation.test.mjs` pass ("real tree scans clean" on the changed spike);
`node apps/krate-demo/probes/checks/no-input-injection.mjs` and `no-ai-no-network.mjs` exit 0.

---

## G12 — Agent-run measurements (sequential; each alone, nothing else running)

### T120 — `spike-headless.mjs` and the early DS12 check (not SC-019's evidence)

**Files:** new `specs/krate-demo-phase3/evidence/spike-headless.mjs`,
`specs/krate-demo/probes/records/P3-11/headless-stage5.json`, `specs/krate-demo/probes/records/P3-11/headless-stage5.log`.

**FR / SC:** FR-027 to FR-029, DS12, FR-066. Plan §1 stage 5, §7.4 "SC-019" (the seven checks in order, binding), §3.6
"Why `hold_ui`".

**Implement** `spike-headless.mjs --out <json> [--of-record]`: refuses when `busyMachine()` (`lane-common.mjs`) names a
process (exit 2, the name printed); `launchSpike({mode: 'headless', transport: 'stdio'})`
(`apps/krate-demo/probes/driver/probe-driver.mjs:501`) on `build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3`
by explicit path; reads the expected version with `readApiVersionFromHeader()` and validates with
`ajvForSchemasInTree()`, printing the version and the schema `$id` prefix used; runs plan §7.4's checks 1 to 7 in order
(the `hold_ui {ms: 3000}` discriminator: the six editor-independent `presentation_call` answers arrive before
`hold_ui`'s, by reply order and receive timestamps, each schema-valid, negotiate equal to the header's `kApiVersion`;
the `editor_unavailable` select; every `presentation_call_entered` on the RPC thread, which differs from the UI thread;
the argument rows of `popup_close_timer`, `editor_open {topmost}` and `hold_ui`; the 50-call stop row with
`presentation_stopped` before the first `stop_step` and no `presentation_stop_timeout`; a clean exit); 10 s hang guard
per call; `makeSpikeKiller` (:488) containment; writes the JSON (every answer, order, timestamps, threads) and the
spike log; exits 0 only when every check passes. With `--of-record` it also fails unless it read `{1,0}` and the prefix
`urn:krate-demo:presentation:v1:` (T154). No stdin, no prompt.

**Run** it once, without `--of-record`, to `records/P3-11/headless-stage5.json` (it builds nothing; the G11 gate built
the spike and the bundle). Quote the last line in notes. This output never fills `P3-11`.

**STOP AND SURFACE (FR-066).** If check 2 shows any answer after `hold_ui`'s, or a crash, or a hang: DS12 is refuted.
Keep the record and return "blocked", naming the DS12 fallback (the host adapter marshals onto the host UI thread) as
the proposal for the user.

### T121 — SC-007: lifecycle under AddressSanitizer (`P3-03`)

**Files:** new `specs/krate-demo-phase3/evidence/asan-lifecycle.mjs`, `specs/krate-demo/probes/records/P3-03/asan.json`.

**FR / SC:** FR-044, FR-057, SC-007. Plan §7.4 "SC-007" (binding), PD7 (`FIXTURE-BUNDLE` grep).

**Implement** the script: refuses on `busyMachine()`; runs plan §7.4's configure command for `build-asan` every time
(it updates an existing cache: `-DENABLE_ASAN=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF
-DVSTWORK_INSTALL_PRESETS=OFF -DVSTWORK_BUILD_TESTS=ON`) and checks the cache lines it set; builds
`--config RelWithDebInfo --target krate_demo_fixture_tests -- -m:2 /nr:false` to a log (detached waits); runs
`node tools/run-gate.js --bin build-asan/bin/RelWithDebInfo --filter '[krate-demo][lifecycle]~[.]' --out F:/tmp/gate/krate-demo-phase3-asan krate_demo_fixture_tests`;
greps every shard log under the `--out` directory for `ERROR: AddressSanitizer` (0 lines required) and for
`FIXTURE-BUNDLE` (every line contains `\VST3\RelWithDebInfo\`); writes `asan.json` (the GATE line, the case list, both
grep results, the resolved bundle paths, wall clocks); exits 0 only when all hold. It installs nothing.

**Run** it once, alone (detached, waits of at most 270 s, the log's last line only). A red here is a real red: fix the
defect in the owning file, rebuild, and re-run only this script.

**Ruling (main loop, 2026-12-16, option A).** The VST3 SDK limited a Visual Studio tree to Debug;Release, so the first
run stopped at its configuration check. The root `CMakeLists.txt` now appends RelWithDebInfo to
`CMAKE_CONFIGURATION_TYPES` after `smtg_enable_vst3_sdk()` when `ENABLE_ASAN` is ON (verified: `build-asan` reconfigured,
exit 0; `krate_demo_fixture_tests.vcxproj` offers `RelWithDebInfo|x64`). SC-007, FR-057 and PD7 stand as written. Two
clarifications: the `[lifecycle]` cases build the fixture in process and print no `FIXTURE-BUNDLE` line, so zero lines is
the expected result of that grep (record it as such); and the SDK's VST3 bundle paths name only Debug and Release, so
the script does NOT require `build-asan/VST3/RelWithDebInfo/KrateDemoFixture.vst3` to exist. Re-run the existing script
with those two changes; `build-asan` is already configured.

**Ruling 2 (main loop, 2026-12-16; replaces option A).** Option A reached only the directories after the SDK: the VST3
SDK and VSTGUI reset the configurations to Debug;Release inside their own directories, so `base`, `pluginterfaces` and
`vstgui` still lacked RelWithDebInfo (MSB8013). The append is removed. Under `ENABLE_ASAN` (MSVC) the root
`CMakeLists.txt` now adds `/Zi` to Release (`add_compile_options($<$<CONFIG:Release>:/Zi>)`, before the SDK, so every
project gets it), and the ASan run builds and runs **Release** (`build-asan/bin/Release`): optimised, with symbols, no
`/RTC` or checked iterators, the intent of CLAUDE.md's RelWithDebInfo rule. The build is capped with `_CL_=/MP6` beside
`-m:2`: the SDK adds an unbounded `/MP`, and two projects at 32 compilers each ran `hwy_contrib` out of heap (C1002).
`asan-lifecycle.mjs` is patched to match (CONFIG `Release`, step 3 requires Release debug info, `_CL_` in the build env);
the main loop built `krate_demo_fixture_tests` in `build-asan` Release before the resume. Re-run the script only.

### T122 — SC-028 positive control, SC-027 re-run, SC-002 case list

**Files:** `specs/krate-demo-phase3/evidence/sc-027-028-guards.txt` (append), `specs/krate-demo-phase3/evidence/sc-002-022-checks.txt`
(appended by the script).

**FR / SC:** FR-114, FR-115, SC-002, SC-027, SC-028. Plan §7.4 "SC-027, SC-028", "SC-002 case list", risk R15.

**Run and record:** `node tools/check-presentation-absent.js build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3`
(exit 1 required: the positive control); `node tools/lint-presentation-api-guard.js` (exit 0);
`node specs/krate-demo-phase3/evidence/check-case-list-and-hashes.mjs --cases` (exit 0).

**STOP AND SURFACE (R15).** If the positive control exits 0, the bundle check cannot see the interface as MSVC emits it
(PD18): record the bytes searched and return "blocked".

---

## G13 — Lane scripts and the lane register [P]

Each script imports `lane-common.mjs` (T016), reads no stdin, asks nothing, holds no URL string (rule 4), and exits 0
only when its record is complete and its pass rule holds; a failed precondition (another heavy job running, a missing
tool, no interactive desktop) ends it non-zero with the reason named, checked before anything is launched (FR-107). No
agent runs any of them. Each task returns done with notes "deferred to the main loop at close: run <script>".

### T130 [P] — `lane-w-window.mjs` (SC-015)

**Files:** `specs/krate-demo-phase3/evidence/lane-w-window.mjs`.

**FR / SC:** FR-060, FR-062 to FR-065, FR-102, FR-108, SC-015, SC-020 (seven elements). Plan §3.13 `lane-w-window.mjs`
(every step and precondition, binding), §3.6 (the stated substitution), PD9, PD10, PD11.

**Implement** plan §3.13's steps: preconditions before the spike starts: `busyMachine()`; `requireTool('ffmpeg/ddagrab',
['ffmpeg','-hide_banner','-h','filter=ddagrab'], 'Filter ddagrab')`; the first line of `ffmpeg -hide_banner -version`
kept for `P3-09`; then the spike in window mode on `build/krate-demo-probes/VST3/Release/KrateDemoFixtureProbe.vst3`
and the interactive-desktop check (`measureWindow` of `apps/krate-demo/probes/capture/window-rect.mjs:57` finds the
spike's window). Before the editor opens, `popup_close_timer {afterMs: 5000, close: "close_editor"}` must answer
`kWrongState`; `get_presentation_schema` = seven elements (for `P3-08`); `editor_open {topmost: true}`; `output_idx` and
crop from `regionOnMonitor` (:72). Per realisation (a) `probe.native_popup` (close `end_menu`), (b)
`probe.generic_popup` (close `close_editor`, then reopen), (c) `controls.mode_popup` (close by the contract's `close`,
terminal within 2 s): arm, `open`, `echo_ui` every 100 ms for 5 s (p95, max), at 2 s `highlight` then
`clear_highlight` on `controls.gain_control` (terminal within 2 s each, read with `get_operation_status`), two
`ddagrab` captures mid-window (cropped and whole monitor; `apps/krate-demo/probes/capture/ffmpeg-probe.mjs`
`captureArgs` :91-104), PNG + SHA-256 per frame; the verdict per FR-062's rule computed from the record; at most 60 s
for a close, else "not closed" and P1-22's containment kill. Then the platform tooltip on the probe bundle, then the
standard bundle for FR-060's sequence with in-frame tooltip and highlight frames. Thread pass rule (plan §3.6): every
`presentation_call_entered` on the RPC thread and every event on thread `ui`; GUI-mutation threads are cited from the
FR-048 gate cases, and the record says "GUI-mutation threads: proved in-process by the FR-048 gate cases (Δ guard); the
spike log shows call entry and event threads only". Writes `specs/krate-demo/probes/records/P3-08/`, `P3-09/` (frames,
hashes, timings, a `judgement.md` table with an empty yes / no column the main loop fills) and `P3-11/lane-w.json`.
The script imports `window-rect.mjs` and names no `user32` itself. Exit 0 needs every record complete, the (b) verdict
"does not block", and DS12 not refuted.

### T131 [P] — `lane-t-timing.mjs` (SC-008)

**Files:** `specs/krate-demo-phase3/evidence/lane-t-timing.mjs`.

**FR / SC:** FR-055, FR-083, FR-112, SC-008. Spec SC-008 steps 1 to 4 (binding), plan §3.13 `lane-t-timing.mjs`, PD14,
R3, R4.

**Implement** plan §3.13's four steps, from the ON tree only: `busyMachine()`; `requireTool` for
`C:/Program Files/CMake/bin/cmake.exe` and `pwsh`; `node tools/run-cpu-tests.js --check --no-long --bin
build/krate-demo-probes/bin/Release --base a7bcea25 krate_demo_fixture_tests`; on `STALE` or `NOT BUILT`,
`"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_fixture_tests -- -m:2 /nr:false`,
then `--check` again (a second failure ends the lane non-zero); never anything in `build/windows-x64-release`; then
`node tools/run-cpu-tests.js --no-long --bin build/krate-demo-probes/bin/Release --base a7bcea25 krate_demo_fixture_tests`
alone; if its output says `SKIP krate_demo_fixture_tests (no timing case affected`, the ruled fallback:
`pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe -InputFile <file holding the case name>`
(`pin-perf-cores.ps1:17-26`); it fails when neither run's output names `KrateDemoFixture_PresentationDoesNotDelayProcess`
among the cases run (R3); parses `P3-06-RESULT {json}` into `specs/krate-demo/probes/records/P3-06/result.json`; on a
fail, waits until `busyMachine()` has been empty for 60 s and re-runs once before reporting a defect.

### T132 [P] — `lane-p-profundum.mjs` (SC-014)

**Files:** `specs/krate-demo-phase3/evidence/lane-p-profundum.mjs`.

**FR / SC:** FR-017 (Profundum row), FR-028, FR-059, FR-105, SC-014. Plan §3.13 `lane-p-profundum.mjs` (binding).

**Implement:** `busyMachine()`; `requireTool` for CMake; listing before (`system-listing.mjs`);
`"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum -- -m:2 /nr:false`
(this tree installs nothing); `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe "KrateDemoFixture_ProfundumNotSupported"`
(one case by name) and its `P3-15-ROW`; the spike headless on the build-tree `Profundum.vst3`: `load`,
`presentation_supported` = false, P1-01's process checks; listing after; `compareListings` = `identical`. Writes
`specs/krate-demo/probes/records/P3-07/`, `records/P3-15/` and `records/P3-01/profundum-row.json` from the same run.

### T133 [P] — `evidence/lanes.md`, the lane register

**Files:** `specs/krate-demo-phase3/evidence/lanes.md`.

**FR / SC:** FR-077, FR-107, SC-008, SC-014, SC-015, SC-018. Plan §3.13 first paragraph, §10; Phase 2's format
(`specs/krate-demo-phase2/evidence/lanes.md`: one `## Lane <L>: <title>` section per lane with a Field / Value table).

**Write** one section per lane, each headed exactly `## Lane <L>: <title>` with `<L>` in `W`, `T`, `P`, `CI` (T140's
checker reads these headings), in the order W, T, P, CI, each with rows: SC; Why a lane; What the runner does first (W:
an unlocked interactive desktop, nothing else running, FFmpeg 9.1 with `ddagrab` on PATH; T: nothing else running, the
machine idle; P: nothing else running; CI: the user opens the roadmap-wide pull request into `main`); Exact command
(`node specs/krate-demo-phase3/evidence/lane-<w-window|t-timing|p-profundum>.mjs`); What it runs; Record (the `P3-NN`
entries and `records/` paths); Pass; Status (`not run`). The CI section names the jobs `presentation-windows` and
`build-windows` (R-2 as ruled). The FFmpeg `ddagrab` documentation is cited here (https://ffmpeg.org/ffmpeg-filters.html#ddagrab)
and not in the script. A section "Order and stop rule": W, then T, then P, between G16 and T170; a refutation of DS8,
of the (b) verdict or of DS12 stops before T170 (FR-066). A section "Agent-run, not lanes": SC-007 (T121) and SC-019
(T120 early, T154 of record).

---

## G14 — Records and the records checker (sequential)

### T140 — `check-records.mjs`: P3 entries, pending rules, `--final`

**Files:** `apps/krate-demo/probes/checks/check-records.mjs`, `apps/krate-demo/probes/checks/check-records.test.mjs`.

**FR / SC:** FR-076 to FR-078, SC-012 (self-test half). Plan §3.12 (entry table, regex, rules, binding).

**Failing tests first.** The eight FR-078 self-test fixtures added to `FIXTURES` and the test file (a valid P3 entry; a
missing field; an out-of-order id; an accepted lane pending; an unknown lane; a CI pending on a non-CI row; a CI pending
naming a job not in `ci.yml` (an invented name); `--final` rejecting an accepted pending). Run: they fail.

**Implement.** `ENTRY_IDS` (:33) gains `P3-01` .. `P3-15`; the heading regex (:73) becomes
`/^###\s+(P[13]-\d{2})\s*[—–-]\s*(.*?)\s*$/`; the P1 rules unchanged for P1 ids. P3 rules: a field value
`pending: lane ([TPW])` is accepted when `lanes.md` (`--lanes <file>`, default
`specs/krate-demo-phase3/evidence/lanes.md`) has the heading `## Lane <L>:`; `pending: CI ([a-z][a-z0-9-]*)` is
accepted when the job is a top-level job of `ci.yml` (`--ci <file>`, `^  <job>:`) and the field is a row of
`CI_ROWS = { 'P3-12': ['Records', 'Result'] }`; an accepted pending prints `ACCEPTED-PENDING <id> <field> <value>`; the
P1 Environment sub-field rule applies to a P3 entry whose Environment is not pending; P3 ids appear in order after
P1-25; `--final` accepts no pending.

**Verify.** `--self-test` and `node --test apps/krate-demo/probes/checks/check-records.test.mjs` pass. **EXPECTED RED:**
the real-tree default run fails (P3-02 .. P3-15 missing) until T141.

### T141 — The P3 entries in `results.md`

**Files:** `specs/krate-demo/probes/results.md`, new `specs/krate-demo/probes/records/P3-02/`, `P3-04/ds7.jsonl`,
`P3-05/results.jsonl`, `P3-10/result.json`, `P3-13/`, `P3-14/` (row files).

**FR / SC:** FR-019, FR-076, FR-077, SC-012. Plan §3.12 table (binding).

**Procedure.** Run each case by name once in the phase tree (rule 8), each output to
`F:/tmp/krate-demo-phase3/T141-<case>.log`: `KrateDemoFixture_EventsOnUiThreadOnly` (`P3-02`),
`KrateDemoFixture_UiThreadDispatch` and `KrateDemoFixture_UiThreadCheckDetectsViolation` (`P3-04`; also collect the
`P3-04-RESULT` lines of every DS7 case from the G10 gate's shard logs under `F:/tmp/gate/`, never by re-running the
gate), `KrateDemoFixture_CompletedAfterApplied`, `KrateDemoFixture_TimeoutPath`, `KrateDemoFixture_CancelPath`,
`KrateDemoFixture_FailurePaths` (`P3-05`), `KrateDemoFixture_TimerDrivenCompletionWin32` (`P3-10`),
`KrateDemoFixture_DiscoverAndNegotiateThroughBundle` and `KrateDemoFixture_DestroyDuringRequests` (`P3-13`),
`shared_tests.exe "Presentation_TransportIidMatchesUuid"` and `"Presentation_EventReceiverIidMatchesUuid"` (`P3-14`);
copy each printed line into its record file.

**Write**, after `P3-01`, in id order, entries `P3-02` to `P3-15` with the six fields: `P3-02`, `P3-04`, `P3-05`,
`P3-10`, `P3-13`, `P3-14` complete from those records; `P3-03` from `records/P3-03/asan.json`; `P3-11` with Question
and Procedure filled and Environment, Records, Result and Answer `pending: lane W` (T154 fills the headless half);
`P3-06` (lane T), `P3-07` (lane P), `P3-08`, `P3-09` (lane W) and `P3-15` (lane P) with Question and Procedure filled and
the other four fields `pending: lane <L>`; `P3-12 — Windows CI legs (SC-018)` with Question, Procedure, Environment and
Answer filled ("closes when the user's CI run is green") and `Records: pending: CI presentation-windows`,
`Result: pending: CI build-windows`.

**Verify.** `node apps/krate-demo/probes/checks/check-records.mjs` exits 0 and every `ACCEPTED-PENDING` line is a lane
pending or a CI pending on a CI row (SC-012).

---

## G15 — Freeze preparation, stage 9a (sequential)

No `v1.lock.json`, `lock.mjs` or `lock.test.mjs` is written in this group (plan §1, 9a).

### T150 — The v0-remnant check

**Files:** new `apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs`,
`apps/krate-demo/contracts/presentation/v0-remnants.test.mjs`.

**FR / SC:** FR-074, SC-004. Plan §3.11 second bullet (patterns built at run time, trees, the skipped section, every
self-test case, binding).

**Test first.** `v0-remnants.test.mjs`: plan §3.11's self-test cases in a temp copy (one seeded remnant per tree fails;
one inside "Changes from v0" and one under `specs/krate-demo-phase2/` ignored; the exact header line of
`presentation_contract.h:27` in a `.h` fails; the same bytes split across two lines fail; the contiguous form in a `.md`
fails), plus a real-tree case. Run: the self-test cases fail (no module yet).

**Implement** `v0-remnants.mjs` (exported `scan(repoRoot) -> hits[]`; CLI exits 1 with each hit). No literal v0 URN, V0
def name or v0 UUID byte string in either file. **EXPECTED RED:** the real-tree case until T153 (the v0 tree is still in
place). Node lane on the self-test cases.

### T151 — C++ v1 identity

**Files:** `plugins/shared/src/presentation/presentation_contract.h`,
`plugins/shared/src/presentation/vst3/presentation_transport.h`, `plugins/shared/tests/test_presentation_contract.cpp`,
`apps/krate-demo/contracts/presentation/lib/wire-checks.mjs` (`HEADER_FIRST_COMMENT` :25-27 and `FR066_COMMAND` :30-31
only), `specs/krate-demo-phase3/evidence/records/odr-search.md` (append), `specs/krate-demo/probes/records/P3-14/`
(refresh), `specs/krate-demo/probes/results.md` (`P3-14` only).

**FR / SC:** FR-067 (gate-entry revisions), FR-071, FR-073, DS10. Plan §3.9 (binding), §3.10 "Wire form", R17.

**Failing test first.** In `test_presentation_contract.cpp` `Presentation_VersionNegotiation`, restate the four rows for
a 1.0 plugin and add the FR-071 row (host `{0,1}`..`{0,9}`, plugin `{1,0}` → `unsupported_api_version`); run the case by
name: red at `kApiVersion{0,1}`.

**Implement.** Plan §3.9: status line (:2) `contract v1 (API 1.0), frozen by Krate Demo Phase 3`; the test-reach comment
(:4-7): the fixture is scanned, the wire schemas still are not, and its command gains
`--bin build/krate-demo-probes/bin/Release` (the default tree is OFF and has no `[presentation]` case, FR-111); the UUID
comment (:25) "fixed for API major 1"; 16 new random bytes for `kPresentationInterfaceUuid` (appended to
`odr-search.md`); `kApiVersion{1, 0}`; every revision `P3-01` to `P3-05`, `P3-10`, `P3-13`, `P3-14` require, each with
a comment citing its entry (none may be needed: say so in notes per entry). `presentation_transport.h`: the transport's
four IID literals rewritten by PD4 from the new UUID. `wire-checks.mjs`: `HEADER_FIRST_COMMENT` to the new first comment
and `FR066_COMMAND` to the command with `--bin` exactly as the header now carries it (`wire-checks.mjs:264` checks the
header's second comment holds it). The receiver UUID and `kMaxRequestBytes` are not touched. Re-run the two IID cases
by name and refresh `records/P3-14/` and `P3-14`'s Records and Result.

**Verify.** Single-task native check on `shared_tests`; then by name: `Presentation_VersionNegotiation`,
`Presentation_TransportIidMatchesUuid`. **EXPECTED RED until T152:** `Presentation_ContractMatchesWireSchema` (Phase 2's
bound-table row compares `kApiVersion.major` with the v0 schema const) and `Presentation_CodecRoundTripsValidFixtures`
(valid fixtures still carry major 0); the doc-phrase subtest for `FR066_COMMAND_TEXT` stays green (T153 moves the doc
and `doc-requirements.mjs` together).

### T152 — Wire schemas v1

**Files:** the 15 `apps/krate-demo/contracts/presentation/*.schema.json`, the 29 `fixtures/valid/*.json`, the three
response files of `fixtures/invalid/`, `apps/krate-demo/contracts/presentation/presentation-wire.test.mjs` (URN and
`SCHEMA_STEMS` only), `apps/krate-demo/contracts/presentation/lib/wire-checks.mjs` (:355 only),
`apps/krate-demo/contracts/presentation/lib/bound-table.mjs`.

**FR / SC:** FR-070, SC-003, SC-004. Plan §3.8 first paragraph (binding).

**Failing test first.** In `presentation-wire.test.mjs` change the URN (:38) to `urn:krate-demo:presentation:v1:` and
`SCHEMA_STEMS` (:43-48) as plan §3.8 says; run: red against the v0 files.

**Implement.** Every `$id` and `$ref` URN to `v1`; `apiVersionV1` / `errorResponseV1` (plan §3.8 JSON, binding) replacing
the V0 defs; `negotiate-presentation-version` keeps `apiVersion` of any major; `wire-checks.mjs` URN (:355);
`bound-table.mjs` (:70, the row's pointer to `common#/$defs/apiVersionV1/...`); every valid and invalid response
fixture's `apiVersion.major` 1.

**Verify.** Node lane: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` passes except the doc-section
subtests (T153) and the v0-remnant real-tree case (T153). Single-task native check on `shared_tests`, then
`Presentation_ContractMatchesWireSchema` and `Presentation_CodecRoundTripsValidFixtures` by name: both pass.

### T153 — `presentation-api.md` v1 with the three lane drafts and "Packaging"

**Files:** `specs/krate-demo/contracts/presentation-api.md`, `apps/krate-demo/contracts/presentation/lib/doc-requirements.mjs`,
`apps/krate-demo/contracts/presentation/presentation-wire.test.mjs` (the dispatch-sentence case only).

**FR / SC:** FR-018, FR-065, FR-068, FR-069 (draft), FR-089, FR-091, FR-101 (draft), FR-104, FR-113, FR-117, FR-118,
SC-021, SC-024 (draft), SC-029 (doc half). Plan §3.10 (every bullet and the four `DOC_SECTIONS` entries, binding), PD12.

**Failing test first.** `doc-requirements.mjs`: `DOC_STATUS_LINE` (:18) to `**Status:** v1 (API 1.0), frozen by Krate
Demo Phase 3.`; `FR066_COMMAND_TEXT` (:21-22) with `--bin build/krate-demo-probes/bin/Release`; `DOC_SECTIONS` (:24)
plus plan §3.10's four appended entries after "Proved by", in that order; new exports `UNSCOPED_DISPATCH_SENTENCE` and
`SCOPED_DISPATCH_SENTENCE`. `presentation-wire.test.mjs` gains the case: the unscoped sentence occurs 0 times and the
scoped one exactly once in `presentation-api.md`. Run the wire test: the doc subtests fail.

**Implement** plan §3.10: the status line; design principle 8 (:58-60) keeps its first sentence and the phrase
`Framework independence`, loses its second sentence (FR-117) and gains "It is compiled only in a Windows presentation
build (`KRATE_PRESENTATION_API` ON, see Packaging)."; Wire form (:725-731): the covering command with `--bin`;
Versioning (:74-111) with the DS10 identifier rule and the four negotiation rows restated plus FR-071's; :247 and
:663-665 reworded (FR-104); Threads (:452-478) drafted with FR-054's result; Errors (:580-630) gains `reentrant_call`
with FR-089's rule; Proved by (:831-865) gains each Phase 3 case name and evidence line; the appended sections "Changes
from v0" (one row per change with its `P3-NN`, including `kApiVersion`, `reentrant_call`, `kMaxRequestBytes` and
`kPresentationEventReceiverUuid`, the last citing `P3-01` and `P3-14`), "VST3 transport" (choice and rejections from
`P3-01`, ABI, `kMaxRequestBytes` and its derivation, the receiver IID as the event path's version check, the DS12 thread
rule, the re-entry rule, `kInternalError` on an encode `bad_alloc` with plan §3.7's reason, "a change to
`presentation/vst3/presentation_transport.h` or to either UUID is a version step under DS11"), "Popups, tooltips and
highlights" (D7) and "Packaging" (written whole: plan §3.10's "Packaging" bullet). Three drafts, each marked on its own
line: the Threads revision `<!-- pending: lane T -->` and `<!-- pending: lane W -->` (FR-069), the FR-101 rule
`<!-- pending: lane W -->` (already carrying `setupGenericOptionMenu(true)` and "an API-opened tooltip is a plugin-drawn
in-frame view"), and the DS12 confirmation in "VST3 transport" `<!-- pending: lane W -->`.

**Verify.** Node lane: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` fully green (the v0-remnant
real-tree case included); `node apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs` exits 0;
`node specs/krate-demo-phase3/evidence/fr117-sentence-check.mjs` exits 0.

### T154 — SC-019: the run of record (`P3-11`, headless half)

**Files:** `specs/krate-demo/probes/records/P3-11/headless.json`, `specs/krate-demo/probes/records/P3-11/headless.log`,
`specs/krate-demo/probes/results.md` (`P3-11` only).

**FR / SC:** FR-027 to FR-029, DS12, SC-019. Plan §1 9a (last step), §7.4 "SC-019".

**Procedure** (alone): build `KrateDemoFixture krate_demo_host_spike` capped in the phase tree (the v1 tree; nothing
else running), `check-build-warnings` 0; run `node specs/krate-demo-phase3/evidence/spike-headless.mjs --of-record --out
specs/krate-demo/probes/records/P3-11/headless.json` once. Fill `P3-11`'s Environment, Records (`headless.json`, the
log) and Result ("headless half: <the seven checks with their numbers>; the lane-W half follows") from it; Answer stays
`pending: lane W`. `node apps/krate-demo/probes/checks/check-records.mjs` exits 0.

**STOP AND SURFACE (FR-066)** as T120.

**Group 15 gate expectation:** all green on the v1 tree. **The build stage then continues into G16; it stops at T170,
and the main loop runs lanes W, T, P** (lanes.md), one at a time and alone, and judges lane W's frames; a refutation
stops the run for the user (FR-066).

---

## G16 — Integration (sequential)

### T160 — `.github/workflows/ci.yml`: the guards on the product leg, the ON job (written, NOT pushed)

**Files:** `.github/workflows/ci.yml`.

**FR / SC:** FR-086 (as R-2 encoded it), FR-109, FR-115, FR-116, SC-018, SC-023, SC-027 / SC-028 / SC-029 (CI halves).
Plan PD19, §3.17 (every bullet, binding).

**Implement** plan §3.17 exactly:
- path filters (:6-14, :17-25) and the `shared` change filter (:100) gain `apps/krate-demo/fixture-plugin/**`;
- `build-windows` (:471): configure (:552) unchanged (OFF); no fixture target in `TARGETS`; a step before "Configure
  CMake", `Presentation API guard lint (KRATE_PRESENTATION_API never on the audio path)`, running
  `node tools/lint-presentation-api-guard.js --self-test` and `node tools/lint-presentation-api-guard.js`; in "Validate +
  resource-check built bundles" (:694): `node tools/check-presentation-absent.js --self-test` before the "No bundles
  built" exit (:733) and `node tools/check-presentation-absent.js "${BUNDLES[@]}"` after `check-bundle.js` (:735);
- new job `presentation-windows`: `runs-on: windows-2022`, `needs: detect-changes`, the `if:` of §3.17, `timeout-minutes:
  60`, the `env` block of `build-windows`; steps copied from `build-windows` (Checkout with submodules, Cache
  FetchContent with the same path and key and its `cache-budget:` comment, Setup MSVC, Install ccache, Restore ccache
  only); Configure with `-DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF` plus
  the two launcher arguments of :552; Build with the target list inline (`krate_presentation_vst3 KrateDemoFixture
  krate_demo_fixture_tests shared_tests`, never as `TARGETS="$TARGETS ..."` nor a quoted `key:Target:extras` triple),
  piped to `build-output.log`; `node tools/check-build-warnings.js build-output.log`; the positive bundle control
  (`if node tools/check-presentation-absent.js build/VST3/Release/KrateDemoFixture.vst3; then echo "::error::..."; exit 1; fi`);
  the tests through `tools/ci-test-shard.js` with the manifest `krate_demo_fixture_tests` / `shared_tests`, `--shard 0
  --count 1 --long false`; upload of the shard log `if: always()`, as `test-windows` does;
- nothing in `test-windows`, `build-macos`, `build-linux`, `test-macos`, `test-linux`. Never commit, push or trigger.

**Verify.** Tooling lane: `npx --yes yaml@2.6.1 valid < .github/workflows/ci.yml`; `node tools/lint-gate-mirrors-ci.js`
exits 0 (the guard lint now mirrored; T041's expected red closes); `node tools/pre-pr-check.js --self-test`;
`node tools/lint-actions-cache-budget.js`; `node tools/lint-ci-runner-pins.js`; `node tools/lint-workflow-triggers.js`;
`git diff a7bcea25 -- .github/workflows/ci.yml` has hunks only in the path filters, `build-windows`, `test-windows` (none
expected) and the ON job (SC-023); no `KRATE_PRESENTATION_API=ON` outside `presentation-windows` (SC-029).

### T161 — Integration close: tidy database, lints, SC-001 listing 3, greps, the PENDING-CI list

**Files:** `specs/krate-demo-phase3/evidence/lanes.md` (edit), new `specs/krate-demo-phase3/evidence/records/sc001-listing-3.json`,
`specs/krate-demo-phase3/evidence/records/integration-close.md`, `specs/krate-demo-phase3/evidence/records/tidy.md`,
`specs/krate-demo-phase3/evidence/sc-026-off-tree.txt` (append), `specs/krate-demo-phase3/evidence/sc-027-028-guards.txt`
(append).

**FR / SC:** SC-001, SC-002, SC-003, SC-004, SC-010, SC-011, SC-012, SC-020, SC-022, SC-023, SC-026 (ON half), SC-027,
SC-028, SC-029; the PENDING-CI list. Plan PD15 (R-1), §6, §7.4, §9 last bullet, §10.

**Run and record** (each quoted by its last line in `integration-close.md`; any red line is fixed in its owning file
before this task returns):
1. **Tidy database (PD15, R-1).** From a shell with the MSVC environment (as Phase 2's tidy lane ran,
   `specs/krate-demo-phase2/evidence/lane-t-tidy.js:6-7`), configure only:
   `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF`
   (if it reports no compiler, return "blocked" naming the missing environment); then
   `node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json` exits 0.
   Then `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4 -Base 45f567b0`
   and `-Target shared` with the same `-Base` (changed files, no `-Quiet`, no `-Full`), each to a log. `-Base 45f567b0`,
   the phase base: groups 1 to 16 were committed at 3498ba8d (the user's pause, 2026-12-16), so "since HEAD" no longer
   holds the phase's files; `tidy-vacuity-check.mjs --log <log>`
   exits 0 on both; each "Warnings:" line reads 0 (SC-010). Write `records/tidy.md`.
2. Lints: `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`,
   `node tools/lint-odr.js`, `node tools/lint-plugin-editor-baseline.js`, `node tools/lint-plugin-state-paths.js`,
   `node tools/lint-audio-thread-allocations.js` and its `--self-test`, `node tools/lint-option-menu-popup.js`,
   `node tools/lint-finite-bitmask.js`, `node tools/lint-nonfinite-symbols.js`, `node tools/lint-unordered-serialization.js`,
   `node tools/lint-presentation-api-guard.js` and `--self-test`, `node tools/check-presentation-absent.js --self-test`.
3. Node checks: `no-input-injection.mjs` and `no-ai-no-network.mjs` (each plus `--self-test`),
   `node --test apps/krate-demo/probes/checks/*.test.mjs`, `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`,
   `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs` (SC-004), `node apps/krate-demo/probes/checks/check-records.mjs`
   (SC-012), `node specs/krate-demo-phase3/evidence/check-case-list-and-hashes.mjs --cases --hashes` (SC-002, SC-022),
   `node specs/krate-demo-phase3/evidence/fr117-sentence-check.mjs` (SC-029).
4. Gates of record, exactly as the spec writes them, one after the other: SC-002
   `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --base 45f567b0 --filter '[krate-demo]~[.]~[performance]~[long]~[perf]~[benchmark]~[!benchmark]' krate_demo_fixture_tests`
   and SC-003 `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --base 45f567b0 --filter '[presentation]~[.]~[long]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests`;
   each `GATE GREEN` line quoted. `shared_tests.exe --list-tests "[presentation]"` in the phase tree appended to
   `sc-026-off-tree.txt` (every Phase 2 and Phase 3 case).
5. SC-028 positive control on the v1 bundle: `node tools/check-presentation-absent.js build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3`
   exits 1 (appended to `sc-027-028-guards.txt`).
6. Greps: SC-011 `grep -nE "pluginterfaces/|public.sdk/|vstgui|nlohmann" plugins/shared/src/presentation/presentation_contract.h plugins/shared/src/presentation/presentation_wire_codec.h`
   → 0 lines; SC-020 `grep -rn KRATE_DEMO_FIXTURE_PROBE_POPUPS apps/krate-demo/fixture-plugin --include=CMakeLists.txt`
   → only the probe core; SC-023 `git diff a7bcea25 --stat` lists no `tools/run-clang-tidy.sh` and no
   `tests/test_helpers/` file; SC-025 `grep -rn "VSTWORK_BUILD_KRATE_DEMO\b" --include=CMakeLists.txt --include=*.cmake .`
   (outside `build*`, `extern`) → only `_PROBES` hits; SC-029 the spike and plan name the presentation build by explicit
   build-tree path and the real UID (quote the lines).
7. SC-001: `system-listing.mjs --out .../sc001-listing-3.json`, then `--compare` with listing 1 and with listing 2: both
   `identical` (every gate has run by now).

**lanes.md:** add "PENDING-CI list" (the SCs only the Windows CI run on the roadmap pull request proves):

| SC | Job(s) | Assertion that proves it |
|---|---|---|
| SC-018 | `presentation-windows` | `krate_presentation_vst3`, `KrateDemoFixture`, `krate_demo_fixture_tests`, `shared_tests` build with `check-build-warnings.js` at 0 on the CI runner, and every non-hidden fixture and `[presentation]` case passes there, each fixture case's `FIXTURE-BUNDLE` line naming `build\VST3\Release\` |
| SC-027 (CI half) | `build-windows` | the guard lint step and its self-test run green on every push and pull request |
| SC-028 (CI half) | `build-windows`, `presentation-windows` | `check-presentation-absent.js` exits 0 on every product bundle built OFF; the positive control on the ON fixture bundle exits 1 |
| SC-029 (CI half) | `build-windows`, `build-macos`, `build-linux`, `presentation-windows` | only `presentation-windows` configures ON; the product legs and the macOS and Linux legs configure OFF |

and `P3-12`'s two CI rows (`pending: CI presentation-windows`, `pending: CI build-windows`). Lane statuses stay as the
main loop set them.

**Group 16 gate expectation:** green (tooling lane for `ci.yml`; native lane for the reach of the group).

---

## G17 — Stage 9b, the freeze (sequential; the last group)

### T170 — The freeze and the lock (the last build task)

**Files:** `specs/krate-demo/contracts/presentation-api.md`, `plugins/shared/src/presentation/presentation_contract.h`,
new `apps/krate-demo/contracts/presentation/lib/lock.mjs`, `apps/krate-demo/contracts/presentation/lock.test.mjs`,
`apps/krate-demo/contracts/presentation/v1.lock.json`; `specs/krate-demo/probes/records/P3-11/` and
`specs/krate-demo/probes/results.md` only if the SC-019 run is repeated (below).

**FR / SC:** FR-066, FR-067, FR-069, FR-072, FR-075, FR-101, FR-102, DS11, SC-004, SC-024. Plan §1 9b, §3.10 "Pending
drafts fail the freeze test", §3.11 first bullet (binding).

**STOP AND SURFACE until the lanes have run.** Read `specs/krate-demo/probes/results.md`: if any field of `P3-06`,
`P3-08` or `P3-09`, or `P3-11`'s Answer, still reads `pending: lane ...`, return "blocked": "run lanes W, T, P
(specs/krate-demo-phase3/evidence/lanes.md), then resume with args.retry_tasks [\"T170\"] and args.retry_epochs
{\"G17\": 2}". Also return "blocked" with the finding when `P3-08` gives realisation (b) "blocks", or `P3-09` shows no
menu in (b)'s frame, or `P3-09` shows an overlay not captured (DS8 refuted), or `P3-11` refutes DS12 (FR-066, FR-102):
the user rules first, and the ruling goes into the spec's FR row before this task is retried.

**Failing test first.** `lock.test.mjs`: the manifest exists with `apiVersion {1,0}` and one row per locked file (the 15
schemas, `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/src/presentation/vst3/presentation_transport.h`);
every hash equals the file's SHA-256 after CRLF → LF; three cases with a one-byte change in a temp copy (a schema, the
contract header, the transport header) each fail the check; one case fails while `presentation-api.md` contains any
`<!-- pending: lane` marker, naming each marker's section. Run: red (no manifest, three markers).

**Implement.** Replace the three drafts in `presentation-api.md` with the measured text (FR-069 from `P3-06` and lane W's
half of `P3-11`; FR-101's rule from `P3-08` / `P3-09`, written as the v1 rule only on "does not block" with the menu in
the frame; the DS12 confirmation from `P3-11`), removing every `<!-- pending: lane ... -->` marker; apply to
`presentation_contract.h` every revision `P3-06`, `P3-08`, `P3-09`, `P3-11` require, each with its `P3-NN` comment (none
may be needed: say so per entry). If the header, the transport, the codec or a schema changed here, build `KrateDemoFixture
krate_demo_host_spike` capped and re-run `spike-headless.mjs --of-record` alone; its output then replaces the headless half
of `P3-11` (plan §1 9a). Then, last: `lock.mjs --write` writes `v1.lock.json`; `lock.mjs` (no flag) checks. Nothing edits
the header or a schema after this (FR-075).

**Verify.** Node lane: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` green (lock, v0-remnants, wire,
invalid fixtures); `grep -n "setupGenericOptionMenu(true)" specs/krate-demo/contracts/presentation-api.md` and the
plugin-drawn tooltip sentence are in "Popups, tooltips and highlights" (SC-024);
`node apps/krate-demo/probes/checks/check-records.mjs` exits 0 (only `P3-12`'s CI rows still pending; `--final` closes
after CI). The G17 gate is the workflow's closing gate: the native lane (with `lint-odr` and clang-tidy `-Target
krate-demo` / `-Target shared` on the database T161 prepared) and the tooling lane, on the frozen tree.

---

## Coverage map (FR / SC → task)

| Id | Task(s) |
|---|---|
| FR-001 to FR-005, FR-010, FR-011 | T003, T090, T091, T092, T063 |
| FR-006, FR-008, FR-009 | T004, T087 |
| FR-007 | T062, T087, T095 |
| FR-012 | T001 (and each task's ODR search) |
| FR-013 to FR-019 | T003, T030 to T033, T040, T100, T141 (`P3-02`, `P3-13`, `P3-14`), T132 (FR-017 Profundum row, `P3-15`) |
| FR-020 to FR-025, FR-089, FR-091, FR-104 | T050, T060, T061, T080, T081, T094, T071, T153 |
| FR-026 to FR-029 | T050, T095, T015, T110, T120, T154 |
| FR-030 to FR-041, FR-090, FR-093 | T083 to T086, T090, T091, T063 to T067 |
| FR-042 to FR-047 | T068, T090, T091 |
| FR-048, FR-049, FR-054 | T067, T072, T085 |
| FR-050 to FR-052 | T066, T087 |
| FR-053 | T062 to T071, T100; the case list T016 / T122 / T161 |
| FR-055 | T070, T131 (lane T) |
| FR-056 | T071 |
| FR-057 | T068, T121 |
| FR-058 | T069, T092 |
| FR-059, FR-105 | T062, T132 (lane P) |
| FR-060, FR-062 to FR-065, FR-108 | T093, T110, T130 (lane W), T153, T170 |
| FR-061 | T069, T072, T086 |
| FR-066 | T040, T120, T154, T170 |
| FR-067 to FR-075 | T150, T151, T152, T153, T170 |
| FR-076 to FR-078 | T040, T100, T140, T141 |
| FR-079 to FR-081 | T010 |
| FR-082 to FR-084 | T011, T161 (tidy) |
| FR-085 | T012 (unchanged lint), T081, T094 |
| FR-086 | T160 (as R-2 encodes it) |
| FR-087, FR-088 | the native lane of every group; T161 |
| FR-101, FR-102 | T153 (draft), T170 |
| FR-103 | T003, T090, T093, T063, T130 |
| FR-106 | T040, T072, T100 |
| FR-107 | T016, T130 to T133 |
| FR-109 | every task (rules 1, 6); T160 |
| FR-110 | T002 |
| FR-111 | T002, T003, T005, T050, T110 |
| FR-112 | T002 (phase tree), T121, T131, T161 (rule 2) |
| FR-113, FR-114 | T012, T041, T153 ("Packaging"), T160 |
| FR-115 | T013, T041, T122, T160, T161 |
| FR-116 | T160 |
| FR-117 | T153 (principle 8), T016 / T161 (`fr117-sentence-check.mjs`); this file carries no such sentence |
| FR-118 | T153 ("Packaging"), T062 / T087 (explicit path), T161 (grep) |
| SC-001 | T001, T003, T161 |
| SC-002, SC-005, SC-006, SC-009, SC-020 | the native lane of G9 to G17 over T062 to T071; T122, T161 (gate of record, SC-020 grep) |
| SC-003, SC-021 | the native lane over T060; T153 (SC-021 sentence check); T161 (gate of record) |
| SC-004, SC-022 | T061, T072, T150, T152, T153, T170, T040, T100, T161 |
| SC-007 | T121 |
| SC-008 | T131 (lane T, main loop) |
| SC-010 | T010, T011, T012, T140; T161 (tidy with the vacuity guard) |
| SC-011 | T050, T161 |
| SC-012 | T140, T141, T170 (`--final` after CI) |
| SC-013 | T031 to T033, T040, T100 |
| SC-014 | T132 (lane P, main loop) |
| SC-015 | T130 (lane W, main loop) |
| SC-018 | T160; PENDING-CI (T161) |
| SC-019 | T120 (early), T154 (of record), T170 (re-run only if needed) |
| SC-023 | T011, T160, T161 |
| SC-024 | T153, T170 |
| SC-025 | T002, T161 |
| SC-026 | T002 (ON half), T005 (OFF tree), T161 (final ON listing) |
| SC-027 | T012, T041, T122, T161; CI half T160 |
| SC-028 | T013, T041, T122, T161; CI half T160 |
| SC-029 | T016, T153, T160, T161 |
