# Tasks: Krate Demo Phase 5, Demo Host v1 and the Host Control Protocol

**Spec:** `specs/krate-demo-phase5/spec.md` (DS1 to DS15, FR-001 to FR-150, SC-001 to SC-051, Clarifications Q1 to Q8,
DS6, DS9, DS14 of 2026-12-17). **Plan:** `specs/krate-demo-phase5/plan.md` (§1 build order G1 to G12, PD1 to PD20, §3
module design, §4 contracts, §6 safety, §7 test plan, §8 build integration, §10 lanes, §11 risks, §12 ODR names, §13
decisions D-1 to D-6).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 5 (:940-999); Decisions log (:46-99, binding); Cross-Cutting Constraints
(:2097-2168); Removed or Moved by Ruling (:2056-2095).
**Date:** 2026-12-17. **Branch:** `feat/krate-demo`. HEAD at writing: `309fec997` (spec draft; `spec.md` and
`hosting.md` modified, `plan.md` untracked).
**Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15): nothing here is
planned, built, tested, hosted or captured on macOS, Linux or WSL.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks in parallel: every task in it creates or edits only files
  that no other task of the whole group touches, and none of them builds or installs anything. Every other group is
  **sequential**: its tasks run one after another, in the order listed.
- Each task section is the executor's binding instruction: files, the failing test to write first (file, case name,
  assertions), the implementation, and the lane that verifies it. Where `plan.md` holds a signature block, a table or a
  JSON shape, the task names that section and **the section binds the task as if copied here**. A task never changes an
  FR or an SC.
- **Canonical order: failing test → implement → zero warnings → tests pass.** The scaffold group (G2) freezes every
  C++ header, every TypeScript module signature and every shared build / package file with compiling placeholders, so
  the failing tests (G4) and the implementations (G5, G6) are written in parallel. A red test fails by an assertion,
  never by a crash: every pointer a test dereferences is first checked with `REQUIRE(p != nullptr)`, every C++ stub
  returns a safe value, every TypeScript placeholder throws `notImplemented('<owning task>')`.
- **Probe exemption.** This phase has one measurement the roadmap calls a probe: `P5-01` (SC-019, the pacing bound). It
  is written only by lane T5 (main loop); the task that writes its case (T031) still writes zero-warning code whose
  case asserts the bars.
- Never commit, never push, never trigger CI. The main loop commits; the user pushes and opens the roadmap-wide pull
  request.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `krate_demo_host`, `KrateDemoFixture` (the fixture plugin, not a product; it installs nothing in
  the phase tree). **`test_targets`:** `krate_demo_host_tests`, `krate_demo_fixture_tests`. **`plugins_touched`:**
  EMPTY (no product plugin changes, spec Non-goals; `apps/krate-demo/fixture-plugin` is not under `plugins/`).
  `Profundum` is never a native target: only lane P5 (main loop) builds it.
- **Build tree** (plan PD1): `args.build_tree = { dir: "build/krate-demo-probes", configure: <the command below> }`.
  Configure command, verbatim (Phase 3's, `specs/krate-demo-phase3/tasks.md` rule 7):
  `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF`.
  `build/windows-x64-release` is never configured or built in this phase. `build/windows-ninja` is reconfigured once
  (configure only, T082) so clang-tidy sees the host TUs.
- **`krate_demo_host` and `krate_demo_host_tests` first exist after T002 / T003 (G2).** Until then the gate reports them
  "not yet created (later group)".
- **This phase adds a second C++ test executable under `apps/krate-demo/`** (`krate_demo_host_tests`). T013 to T015
  extend the scan roots of `tools/affected-tests.js`, `tools/tidy-changed-files.js` and `tools/header-consumers.js`
  (each with its self-test) and T016 adds the host to `tools/run-clang-tidy.ps1`'s `krate-demo` target, in G3, **before**
  the first host case exists (G4), so every gate from G4 on reaches the host cases. `tools/run-clang-tidy.sh` is **not**
  changed: spec DS14 / FR-133 / SC-032 (ruled 2026-12-17 from the Windows-only ruling) override the generic "both
  scripts" instruction.
- **Planned stops.** T001 (phase tree not installs-OFF, or an ODR hit in the host's namespace), T031 (the Profundum ID
  derivation does not give 95), any task that needs a frozen signature changed (STOP AND SURFACE; see rule 9).

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change: root `CMakeLists.txt` (one `add_subdirectory` line), `apps/krate-demo/host/**`
   (new), `apps/krate-demo/fixture-plugin/src/{fixture_processor.h,fixture_processor.cpp,fixture_received_record.h}`,
   `apps/krate-demo/fixture-plugin/tests/{fixture_test_support.h,fixture_test_access.cpp,fixture_voice_test.cpp,CMakeLists.txt}`,
   `apps/krate-demo/{package.json,tsconfig.json,vitest.host.config.ts}`, `apps/krate-demo/src/host/**`,
   `apps/krate-demo/src/presentation/index.ts`, `apps/krate-demo/tests/{unit,helpers,host-real}/**` (new files, plus
   the edits T005 makes to `tests/unit/interfaces.test.ts` and `tests/unit/source-scan.test.ts`),
   `apps/krate-demo/contracts/{host-protocol,host-session}/**` (new), `tools/{affected-tests.js,tidy-changed-files.js,header-consumers.js,run-clang-tidy.ps1,lint-demo-plugin-names.js,lint-plugin-roster.js}`,
   `tools/hooks/guard-ci-gates.js`, `.github/workflows/{demo-ci.yml,ci.yml}`, `specs/krate-demo/decisions/hosting.md`,
   `specs/krate-demo/probes/results.md` (P3-12's Records line only), `specs/krate-demo-phase5/**`. Never a file under
   `plugins/` (spec Non-goals: no product plugin and no `plugins/shared/src/` change), `dsp/`, `tests/test_helpers/`,
   `extern/`, `apps/krate-demo/probes/` (FR-001; read and imported, never edited), `apps/krate-demo/authoring/`,
   `apps/krate-demo/contracts/{project,presentation}/`, `tools/run-clang-tidy.sh`, `tools/lint-demo-no-ai.js` (FR-135:
   unchanged), or any `specs/krate-demo-phase{1,2,3,4}/` file.
2. **Never the user's real setup.** A plugin is loaded only from the build tree by explicit path: the fixture through
   `KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR` (its tests' PD7 pattern), Profundum only through the environment variable
   `KRATE_DEMO_PROFUNDUM_VST3` that lane P5 / W5 / T5 set. Every host process a test starts runs with `APPDATA` and
   `USERPROFILE` set to one marked temporary session directory (plan PD16, FR-148). Every in-process C++ case that loads
   a product plugin or opens an editor holds `Krate::TestSupport::ScopedSettingsDirRedirect`
   (`tests/test_helpers/scoped_settings_dir.h:65`) and `ScopedUserProfile` (T003) before `plugin.load` (plan §6 rules 1
   to 3). Test output lives under `std::filesystem::temp_directory_path()` (C++) or `os.tmpdir()` (TypeScript) in a
   directory the case creates and removes. Agent scratch output under `F:/tmp/krate-demo-phase5/`, gate output under
   `F:/tmp/gate/`. Nothing writes to a system VST3 folder, `%PROGRAMDATA%`, the real `%APPDATA%\Krate Audio`, the real
   `%USERPROFILE%\Documents\Krate Audio` or the repo tree (except the files this task list names).
3. **Never a lane that needs the user or the main loop.** No agent builds a product plugin bundle (`Profundum`, ...),
   runs pluginval, `tools/gen-screenshots.js`, `tools/run-cpu-tests.js` (any form), a hidden `[.]` case, a
   `[performance]` case, a desktop window, a recorder, lane P5, W5 or T5, or a CI trigger. Those are main-loop steps in
   `specs/krate-demo-phase5/evidence/lanes.md` (T081). A task whose work is such a lane writes its script and returns
   done with notes "deferred to the main loop at close: run <script>".
4. **No AI inside, no network.** No model, speech or MCP package or call; no socket or HTTP header
   (`winsock2.h`, `ws2tcpip.h`, `winhttp.h`, `wininet.h`, ...) or call (`WSAStartup`, `WinHttpOpen`, ...) in
   `apps/krate-demo/host/` (`tools/lint-demo-no-ai.js:63-65`); no `ws2_32` link (the spike's, plan §3.1); no `fetch`,
   `node:http(s)`, `node:net`, `node:tls`, `node:dgram`, `node:dns` in any TypeScript or `.mjs` file; no `http://` or
   `https://` string literal in host C++ code (a doc URL goes in a comment). The only child process the orchestrator
   starts is the host, from `src/host/launcher.ts` only (FR-110).
5. **Semantic, never positional; no input injection.** No screen coordinate or window position in a protocol message,
   a schema, the session record, a host log field or an adapter type (DS12; plan §4 "No open object anywhere"). No
   `SendInput`, `mouse_event`, `keybd_event`, no `PostMessage` / `SendMessage` of a mouse or key message, no call of an
   `IPlugView`'s `onKeyDown` / `onKeyUp` / `onWheel` (FR-088). The only window messages a test hook sends are `WM_CLOSE`
   and `WM_DPICHANGED` (FR-078), and only from test code.
6. **No plugin-specific knowledge in the host or the orchestrator `src/`.** No plugin name (`profundum`, `membrum`,
   `iterum`, ... in any case, comments included) in `apps/krate-demo/host/src`, `apps/krate-demo/src`, or a
   `*.schema.json` under `apps/krate-demo/contracts` (`tools/lint-demo-plugin-names.js`, FR-136). Plugin-specific facts
   (Profundum's IDs, preset paths, zoom seed, control rects) are test data or lane data only.
7. **Zero warnings.** C++: the host's own sources and tests build with `krate_plugin_set_warnings`
   (`cmake/KratePlugin.cmake:440-450`); the SDK sample sources build in their own glue targets (plan PD2).
   `node tools/check-build-warnings.js <log>` exits 0 on a log that compiled the changed TUs. TypeScript: `tsc` strict
   (`apps/krate-demo/tsconfig.json`), `eslint . --max-warnings 0` (`strictTypeChecked`). Never a suppression without a
   one-line reason on the same line (`// NOLINT(<check>): <reason>`, `// eslint-disable-next-line <rule> -- <reason>`).
   Never `std::isnan` / `std::isfinite` / an infinity constant in host code that a value check needs; compare against
   `[0, 1]` with `!(v >= 0.0 && v <= 1.0)` so NaN is refused.
8. **One heavy job at a time.** Tasks in a [P] group never build and never install dependencies; they may type-check
   their own TypeScript (`npx tsc --noEmit -p tsconfig.json`) and run `node --check` / `node --test` on their own `.mjs`.
   A sequential task may run ONE capped build of its own targets:
   `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target <t> -- -m:2 /nr:false > F:/tmp/gate/krate-demo-phase5-<task>-build.log 2>&1`,
   then `node tools/check-build-warnings.js <that log>`. A command that can pass 270 s runs detached with its output in
   a log; the task waits in calls of at most 270 s and reads only the log's last line between waits. Gates use
   `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '<filter>' <exes>`, the filter
   always ending `~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]`. The only direct test run is one case by
   name: `build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe "<CaseName>"`.
9. **Frozen signatures.** After G2, every header under `apps/krate-demo/host/src/` and `apps/krate-demo/host/tests/`
   (`host_test_support.h`, `test_double_plugin.h`, `scoped_user_profile.h`, `null_depth.h`), `fixture_received_record.h`,
   the `FixtureTestAccess` declaration, and every exported TypeScript signature under `src/host/`,
   `src/presentation/index.ts` and `tests/helpers/fake-host-*.ts` is frozen. A task adds private members, private
   helpers and file-local functions in its own files freely; a change to a frozen public signature is STOP AND SURFACE
   (return blocked, name the signature and the reason), never an edit of another task's file.
10. **C++ test discipline.** Host cases are tagged `[krate-demo][host]` plus the topic tag the task names; fixture cases
    `[krate-demo][fixture][voice]`. Never `[long]`. A case that needs a real product bundle is hidden
    `[.][krate-demo-host-profundum]`; a window case is hidden `[.][krate-demo-host-window]`; the two timing cases carry
    `[performance]` (FR-120). Every case that creates a host session does so through `HostSessionFixture` (FR-124), whose
    teardown `CHECK`s the seam counters. Never a bit-exact digest over float samples: null depth through
    `null_depth.h` (`20·log10(rms(a−b)/rms(a))`, worst channel).
11. **ODR.** Before writing a new class, struct, enum or alias name, run
    `grep -rnw "<Name>" dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp` (excluding
    `node_modules`). T001 records the result for every name of plan §12 and of this file's G2 section; a name not in
    that record is searched first and the result goes in the task's notes. Host names live in `Krate::DemoHost`
    (`Krate::DemoHost::sync`, `Krate::DemoHost::Test` for test support), fixture names in `Krate::DemoFixture`.
12. **The demo-file format does not exist yet** (Phase 7): no task touches `FORMAT.md`, a demo-file schema or an
    authoring example (spec "Contracts"). The schemas this phase adds (host protocol, session record, session marker)
    are not the demo-file schema.
13. **One parameter path.** The host changes parameters only through `IParameterChanges` in `process()` and mirrors to
    the controller with `setParamNormalized` on the UI thread; it adds no parameter, no state byte and no `process()`
    change to any product plugin. The fixture's parameter list, class IDs, controller, editor and state format do not
    change (DS5).

### Lanes (referenced by every task)

- **Native lane** (the workflow's gate agent, after each group whose files reach it; `krate-demo-phase.js:646-698`):
  `node tools/header-consumers.js --tag '[krate-demo-gate]'`; one capped build of `krate_demo_host KrateDemoFixture
  krate_demo_host_tests krate_demo_fixture_tests`; `node tools/check-build-warnings.js`; the run-gate command of rule 8
  over `krate_demo_host_tests krate_demo_fixture_tests`; at the close `node tools/lint-odr.js` and
  `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4`.
- **Orchestrator lane** (after each group touching `apps/krate-demo/` non-C++ files; `krate-demo-phase.js:633-645`),
  from `apps/krate-demo`: `npm ci`, `npm run typecheck`, `npm run lint`, `npx vitest run`, `npm run test:contracts`,
  `npm run check:no-ai`, `npm run check:plugin-names`. Opt-in cases (`tests/host-real/`) are never collected here
  (plan PD17).
- **Tooling lane** (groups touching `tools/*.js` or `.github/`): `node --check`, each tool's `--self-test` or test,
  `npx --yes yaml@2.6.1 valid < <workflow>`, `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`,
  `node tools/lint-tidy-scope.js`.
- **Node checks a task runs itself** (`.mjs` / `.json` it writes): `node --check <file>` for every `.mjs`; JSON parses;
  its own `node --test <file>`.
- **Main-loop lanes** (never an agent): P5 (Profundum integration), W5 (window, desktop), T5 (CPU, alone), CI (the
  user). Order P5, W5, T5, then CI (spec "Lanes", plan §10).

### Decisions this task list assumes (plan §13, the user's to rule)

The plan is written to its recommendations D-1 to D-6; so are these tasks. A different ruling re-opens the named tasks.

| # | Assumed (the plan's recommendation) | Tasks it reaches |
|---|---|---|
| D-1 | `check-records.mjs` stays untouched as Phase 1 / 3 history; `hosting.md` and `results.md` P3-12 record that it predates these rulings; P3-12's Records line becomes `pending: CI native-windows (demo-ci.yml)` | T018 |
| D-2 | The host tests link `krate_demo_fixture_core`, compile the fixture's `fixture_test_access.cpp` / `fixture_test_support.cpp`, and read the bundle's received record through a checked cast (PD13); the reach tools allow host tests → fixture includes, one way | T003, T013 to T015, T058 |
| D-3 | SC-031's reading: no `PluginControl`, `PresentationAdapter` or `HostAdapter` operation (except `listParameters`) takes or returns the branded `VstParamId`; `ParameterIdMap` and `ParameterDumpEntry` are the named exceptions | T005, T039 |
| D-4 | `ci.yml`'s `shared` filter and triggers drop `apps/krate-demo/contracts/presentation/**` and `apps/krate-demo/fixture-plugin/**` | T080 |
| D-5 | `tools/lint-plugin-roster.js` also reads `demo-ci.yml` and expects one FetchContent `hashFiles` key there | T080 |
| D-6 | A schema-invalid host message: the adapter kills the host and records outcome `version_mismatch` with `endReason` `protocol_violation: <instance path> <Ajv message>` (PD14); the session record carries `endReason` for every outcome the adapter caused | T012, T037, T062, T077, T078 |

D-3 and D-6 each also need a one-line spec change (SC-031's row; FR-091's `version_mismatch` sentence and FR-090's
field list) that the main loop makes after the ruling; no task edits the spec.

### Corrections to the plan made in this task list (binding)

1. **`HostAdapter` is declared in `src/host/index.ts`**, not re-exported from `types.ts` (plan §3.21 `index.ts` block).
   Phase 4's `tests/unit/interfaces.test.ts` requires `^export interface HostAdapter\b` in `src/host/index.ts` and its
   doc comment there (`interfaces.test.ts:55-71`). Every other type stays in `types.ts`; `adapter.ts` uses
   `import type { HostAdapter } from './index.ts'`. The two Phase 4 assertions that encode "Phase 5 defines its
   operations" (`'%s is the only export of src/%s/index.ts'` :61 and `'the nine have exactly the component member'` :75)
   leave the `host` and `presentation` rows (T005), because this phase is the one that defines those operations; the
   other seven rows and every other assertion stay unchanged.
2. **`demo-ci.yml` path filters gain `dsp/**`, `cmake/**`, `CMakeLists.txt`, `CMakePresets.json` and `extern/**`**
   (T080). The moved native job builds the fixture, which links `KratePluginsShared` and KrateDSP; in `ci.yml` its
   predecessor ran on the `shared` / `infra` filters. Without them a DSP-only or CMake-only change would skip the job.
3. **No `P5-01` placeholder** in `results.md`: plan §3.24 says lane T5 alone writes it (the §1 G11 row's "P5-01
   placeholder" contradicts it). T018 edits only P3-12's Records line.
4. **`HostApp` startup is split in two** (plan §3.20): `checkStartup(args)` (the `--log` argument, stdin is a pipe, the
   session-directory check; returns the exit code) and `start(const StartOptions&)` (dispatcher, log, server, writer,
   `host.ready`). `IApplication::init` calls both; `HostSessionFixture` calls only `start` through `HostTestAccess`,
   because a test process's own `APPDATA` is not a marked session directory. The startup checks are proved by
   `session_env_test.cpp`, `pipe_transport_test.cpp` and `host-real.test.ts` (SC-025 (3), SC-049 native).
5. **The Common Controls v6 manifest** is the spike's `#pragma comment(linker, "/manifestdependency:...")` in
   `app_main.cpp` (`spike_app.cpp:32`), the route plan §3.1 allows; there is no `krate_demo_host.manifest` file. SC-039
   reads the embedded XML either way.
6. **Unit cases added** so the building-block groups gate on something of their own: `KrateDemoHost_ProtocolLineCodec`,
   `KrateDemoHost_PathGuardResolvesSevenCases`, `KrateDemoHost_WavWriterFormat`, `KrateDemoHost_CapacityLedgerWindows`,
   `KrateDemoHost_MirrorCoalescesWhenFull` (plan §1 lists `mirror_test.cpp` without a case). Each derives from the FR
   its file already proves; no SC changes.
7. **`param_test.cpp`** is in the host test list (plan §7.1 uses it; plan §1 G5's file list omits it).
8. **`demo-ci.yml`'s contract step** keeps its `node --test` command and gains the two new globs on the same line;
   `tools/lint-gate-mirrors-ci.js` reads only the first quoted glob of a line (`:50`), and the commit-gate entry holds
   all three (T080).

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red (fails by assertion or `not implemented yet (T0xx)`) | Green from |
|---|---|---|
| G2 | `npm run test:contracts`: the two placeholder files `contracts/host-protocol/host-protocol-contract.test.mjs` and `contracts/host-session/host-session-contract.test.mjs` (T005) | G3 (T010, T012) |
| G3 | none | |
| G4 | every case of `apps/krate-demo/host/tests/*.cpp` (except the hidden and `[performance]` ones, which no gate runs); `KrateDemoFixture_HasEventInput`, `KrateDemoFixture_NoteGatesTone`, `KrateDemoFixture_RecordsReceivedPoints`; every case of `tests/unit/host-transitions.test.ts`, `host-midi.test.ts`, `host-adapter.test.ts`, `host-session-dir.test.ts`, `host-module-path.test.ts`, `presentation-adapter.test.ts`, `host-fake-spawn.test.ts`; the runtime cases of `host-api-types.test.ts` (its `expectTypeOf` lines type-check green) | see the next two rows |
| G5 | every host session case (anything through `HostSessionFixture`), and `host-adapter.test.ts`, `host-module-path.test.ts`, `presentation-adapter.test.ts`, the `openHostSession` cases of `host-session-dir.test.ts` | G6 |
| G5 green | `sync_test.cpp` (T050); `KrateDemoHost_ProtocolLineCodec` (T051); `pipe_transport_test.cpp` (T052); `KrateDemoHost_PathGuardResolvesSevenCases`, `session_env_test.cpp` (T053); `KrateDemoHost_WavWriterFormat` (T054); `KrateDemoHost_CapacityLedgerWindows` (T056); `mirror_test.cpp` (T057); the three fixture voice cases (T059); `host-transitions.test.ts` (T060); `host-midi.test.ts` (T061); `host-fake-spawn.test.ts` and the `createSessionDir` / `checkSeedPath` / marker cases of `host-session-dir.test.ts` (T063); `host-api-types.test.ts` except its runtime unknown-ID case (`openHostSession`, T078: green from G6) | |
| G6 and G7 | none | |

`host-source-rules.test.mjs` (T032) and the contract tests are green from the group that writes them. Any other red is
a real red.

---

## Dependency overview

```
G1 (seq)  T001 phase base, ODR record, native listing before
G2 (seq)  T002 host native scaffold (root CMake line, host CMake, every src header, stubs, app_main)
          T003 host test scaffold (test CMake, main, overrides, support / access / test-double headers, placeholders)
          T004 fixture DS5 scaffold (received record, processor members, FixtureTestAccess, voice test placeholder)
          T005 orchestrator scaffold (package.json, tsconfig, vitest.host.config.ts, src/host/*.ts and presentation
               placeholders, fake-host API, real-host env helper, interfaces / source-scan tests, contract placeholders)
G3 [P]    T010 protocol common + methods + lock + contract test · T011 protocol notifications · T012 session record + marker
          T013 affected-tests.js · T014 tidy-changed-files.js · T015 header-consumers.js · T016 run-clang-tidy.ps1
          T017 lint-demo-plugin-names.js · T018 hosting.md + results.md P3-12 · T019 lane-common + lane P5
          T020 lane W5 + control rects · T021 lane T5
G4 [P]    failing tests: T022..T031 host C++ cases · T032 host source rules · T033 fixture voice cases
          T034..T039 orchestrator vitest cases · T040..T043 opt-in real-host vitest files
G5 [P]    building blocks: T050..T057 host leaves · T058 test support + test double · T059 fixture processor
          T060..T063 orchestrator leaves
G6 [P]    T070..T076 host session, loop, handler, state, server, window, app · T077 client · T078 adapter
          T079 presentation adapter
G7 (seq)  T080 CI workflows, commit-gate mirror, roster lint (written, NOT pushed) · T081 lanes.md + PENDING-CI
          T082 closing checks (placeholder removal, ninja reconfigure, message-log gate, real-host opt-in run,
               listings, repo lints)
          ── main loop: lanes P5, W5, T5 (alone, in that order), then lane CI (the user) ──
```

### SC → task map

| SC | Gate / lane task(s) | SC | Gate / lane task(s) |
|---|---|---|---|
| SC-001 | T024; P5: T031, T019 | SC-027 | T001, T082 (native); P5 T019, W5 T020 |
| SC-002 | T023, T039 | SC-028 | T038; W5: T020 |
| SC-003 | T024; P5: T031 | SC-029 | T005, T032, T082 |
| SC-004 | T025, T040; P5: T031, T043 | SC-030 | T017 |
| SC-005 | T025, T034; P5: T031 | SC-031 | T039 |
| SC-006 | T028, T034; P5: T043 | SC-032 | T013 to T016, T082 |
| SC-007 | T028, T034 | SC-033 | T080; lane CI |
| SC-008 | T028, T035 | SC-034 | T024 |
| SC-009 | T028 | SC-035 | T027 |
| SC-010 | T027; P5: T031 | SC-036 | T027 |
| SC-011 | T028, T037; P5: T031 | SC-037 | T024 |
| SC-012 | T026; P5: T031, T043 | SC-038 | T026 |
| SC-013 | T026; P5: T031 | SC-039 | T040 (run by T082) |
| SC-014 | T026; P5: T031 | SC-040 | T038 |
| SC-015 | T029, T032, T058 (fixture teardown) | SC-041 | T037 |
| SC-016 | T029, T037 | SC-042 | T037 |
| SC-017 | T029, T032 | SC-043 | T004, T059, T082; CI T080 |
| SC-018 | T027 | SC-044 | T027, T037 |
| SC-019 | T031; T5: T021 | SC-045 | T027 |
| SC-020 | T025 | SC-046 | T025, T037, T040 |
| SC-021 | T030, T039; W5: T031, T042 | SC-047 | T037, T040; P5: T043 |
| SC-022 | W5: T020 | SC-048 | T034 |
| SC-023 | T027, T037, T040 | SC-049 | T024, T038, T040; W5: T042 |
| SC-024 | T022, T037 | SC-050 | W5: T031 |
| SC-025 | T040 (1)(3); W5: T042 (2) | SC-051 | T018 |
| SC-026 | T010 to T012, T040, T041 (run by T082) | | |

---

## G1 — Phase start (sequential)

### T001 — Phase base, ODR record, native-lane listing before

**Files:** `specs/krate-demo-phase5/evidence/records/start.md`, `specs/krate-demo-phase5/evidence/odr.md`,
`specs/krate-demo-phase5/evidence/records/native/listing-before.json`
**Proves:** the phase base lane T5 and SC-032 diff against (FR-134, plan §10); FR-140's ODR record (plan §12); SC-027's
native-lane "before" listing.

No test (records, not code). From the repository root, before any other task:

1. `git rev-parse HEAD` → the phase base (the parent of Phase 5's first code commit; the main loop commits after this
   stage). `git status --porcelain=v1 --untracked-files=all` → the starting lines, verbatim. `node --version`,
   `npm --version`, `"C:/Program Files/CMake/bin/cmake.exe" --version`.
2. The phase tree (plan PD1): read `build/krate-demo-probes/CMakeCache.txt` and confirm the four lines
   `KRATE_PRESENTATION_API:BOOL=ON`, `VSTWORK_BUILD_TESTS:BOOL=ON`, `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF`,
   `VSTWORK_INSTALL_PRESETS:BOOL=OFF` (plan PD1 found them at :779, :985, :988, :991). A missing cache or any other
   value: STOP AND SURFACE ("phase tree not installs-OFF"); never configure a tree with installs ON.
3. ODR (rule 11): run the grep for every name of plan §12 and for `StartOptions`, `HostReply`, `InMemoryTransport`,
   `TestUiThread`, `HostSessionFixture`, `HostTestAccess`, `ScopedUserProfile`, `TestDoubleOptions`, `TestDoubleParam`,
   `TestDoubleBlockRecord`, `TestDoubleHandle`, `WavInfo`, `PendingReply`, `DumpSnapshot`, `FixtureVoice`. Write
   `odr.md`: one row per name with the hit list (file:line) or `none`. A hit under `apps/krate-demo/probes/` is the
   spike's own namespace, never linked into a phase 5 binary (plan §12): record it as such. A hit anywhere else in
   `Krate::DemoHost` or `Krate::DemoFixture`: STOP AND SURFACE.
4. `node specs/krate-demo-phase3/evidence/system-listing.mjs --out specs/krate-demo-phase5/evidence/records/native/listing-before.json`
   (the six SC-027 roots of `apps/krate-demo/probes/driver/launch-env.mjs:169-178`: the three system VST3 folders,
   `%PROGRAMDATA%\Krate Audio`, the real `%APPDATA%\Krate Audio`, `%USERPROFILE%\Documents\Krate Audio`; path, size,
   mtime, SHA-256 per file, `:187-201`). Run it with the real environment.

Write `start.md` with sections `Phase base: <sha>`, `Starting status` (fenced, step 1's output or `(clean)`), `Tools`,
`Phase tree` (the four cache lines quoted with their line numbers), `Date`.
**Gate:** none (files under `specs/` only).

---

## G2 — Scaffold (sequential)

### T002 — Host native scaffold: root CMake line, host CMake, every source header, compiling stubs, `app_main.cpp`

**Files:** `CMakeLists.txt` (root; one line), `apps/krate-demo/host/CMakeLists.txt`, new under
`apps/krate-demo/host/src/`: `host_sync.{h,cpp}`, `spsc_ring.h`, `audio_ring.h`, `host_clock.h`, `host_log.{h,cpp}`,
`writer_thread.{h,cpp}`, `errors.{h,cpp}`, `protocol.{h,cpp}`, `rpc_server.{h,cpp}`, `pipe_transport.{h,cpp}`,
`module_path_guard.{h,cpp}`, `session_env.{h,cpp}`, `wav_writer.{h,cpp}`, `ui_dispatcher.{h,cpp}`,
`plugin_session.{h,cpp}`, `parameter_dump.{h,cpp}`, `plugin_ui_calls.{h,cpp}`, `component_handler.{h,cpp}`,
`state_blob.{h,cpp}`, `preset_loader.{h,cpp}`, `process_config.{h,cpp}`, `fixed_param_changes.h`, `schedule.{h,cpp}`,
`capacity_ledger.{h,cpp}`, `note_tracker.h`, `mirror.{h,cpp}`, `process_loop.{h,cpp}`, `editor_window.{h,cpp}`,
`host_methods.{h,cpp}`, `host_app.{h,cpp}`, `test_seams.h`, `app_main.cpp`.
**FR / SC:** FR-001, FR-077 (pragma), FR-130, FR-131; plan PD2, §3.1 to §3.20; correction 4 and 5.

**Failing check first.** `--target krate_demo_host` is unknown in `build/krate-demo-probes`. Record the line.

**Implement.**
1. Root `CMakeLists.txt`: inside the existing block at :686-689 (`if(KRATE_PRESENTATION_API)` /
   `add_subdirectory(apps/krate-demo/fixture-plugin)` / `endif()`), after the fixture line, add
   `    add_subdirectory(apps/krate-demo/host)          # Krate Demo host (specs/krate-demo-phase5 FR-130)`. Nothing else.
2. `apps/krate-demo/host/CMakeLists.txt`: plan §3.1's block (binding), with these resolutions of its open points:
   - R1 resolved this session: `sdk_hosting` already compiles `connectionproxy`, `eventlist`, `hostclasses`, `module`,
     `parameterchanges`, `pluginterfacesupport`, `processdata`, `stringconvert`, `vstinitiids`
     (`extern/vst3sdk/cmake/modules/SMTG_VST3_SDK.cmake:344-366`), and `sdk_common` compiles `vstpresetfile.cpp` (:218);
     so `krate_demo_host_sdk_glue` holds exactly `plugprovider.cpp`, `module_win32.cpp`, `memorystream.cpp` and the
     editorhost `platform/win32/window.cpp`, and `krate_demo_host_platform_glue` (OBJECT) holds `platform.cpp` only.
   - The core's source list enumerates every `.cpp` of the file list above except `app_main.cpp` (plan §3.1's list).
   - `add_executable(krate_demo_host WIN32 src/app_main.cpp)` (no `.manifest` source, correction 5).
   - `if(VSTWORK_BUILD_TESTS) add_subdirectory(tests) endif()` — T003 creates `tests/CMakeLists.txt`; until then
     write a one-line `tests/CMakeLists.txt` placeholder comment `# T003 replaces this` so the configure succeeds.
   - No `install()`, no copy, no `ws2_32`.
3. Headers (frozen from here, rule 9): plan §3.2 to §3.20, every signature as written, namespace `Krate::DemoHost`
   (`Krate::DemoHost::sync` for `host_sync.h`), each with `#pragma once` and a file comment naming its plan section.
   Additions the plan leaves to this task, binding:
   - `host_clock.h`: `[[nodiscard]] std::int64_t steadyNowNs() noexcept;` (inline, `std::chrono::steady_clock`).
   - `plugin_session.h`: `struct DumpSnapshot { std::unordered_map<Steinberg::Vst::ParamID, std::int32_t> indexOf;
     std::vector<std::int32_t> flags; bool hasEventBus = false; };` (plan §3.12), and `ParameterDump` (in
     `parameter_dump.h`) with `rebuild(PluginUiCalls&)`, `markStale()`, `stale()`, `toJson()`, `publish()`,
     `snapshot() -> std::shared_ptr<const DumpSnapshot>`, `publishNull()`.
   - `rpc_server.h`: `struct PendingReply { nlohmann::json id; std::string method; std::int64_t startedNs; };` and
     `RpcServer::addPending(PendingReply)`, `completePending(const nlohmann::json& id, Outcome<nlohmann::json>)`,
     `pendingCount() const noexcept`, `answerAllPending(const RpcError&)` (plan §11 R13).
   - `host_app.h` (correction 4): `struct StartOptions { std::filesystem::path logPath; };`
     `class HostApp final : public Steinberg::Vst::EditorHost::IApplication { public: using TransportFactory =
     std::function<std::unique_ptr<LineTransport>()>; using QuitFn = std::function<void()>; HostApp(TransportFactory,
     QuitFn); [[nodiscard]] int checkStartup(const std::vector<std::string>& args, StartOptions& out);
     [[nodiscard]] bool start(const StartOptions&); void init(const Steinberg::Vst::EditorHost::IApplication::CommandLine&) override;
     void terminate() override; void beginShutdown(std::string_view reason); private: friend struct HostTestAccess; ... };`
     with the exit-code constants of plan §3.9 (`kExitOk = 0`, `kExitUsage = 2`, `kExitInternal = 5`,
     `kExitSessionDir = 6`). Check the `IApplication` signatures against
     `extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/platform/iapplication.h:30-37` and use them exactly.
   - Every class with test access declares `friend struct HostTestAccess;` (declared, defined only in `tests/`, PD12).
   - `test_seams.h`: plan §3.20's `TestSeams` plus `std::atomic<void (*)()> onUiTick{nullptr};` (the `holdUi` hook
     runs from the dispatcher's pump) and `TestSeams& testSeams() noexcept;`.
4. Stubs: every `.cpp` defines every declared function; a body returns a safe value (`Outcome` holding
   `HostError{HostErrorName::Unsupported, "not implemented yet (T0xx)"}`, `false`, `0`, an empty container, `nullptr`)
   and carries `// T002 scaffold: replaced by T0xx` naming the owning task of G5 / G6 (the owner map is in each task's
   file list). Header-only templates (`SpscRing`, `AudioRing`, `FixedParameterChanges`, `NoteTracker`) get compiling
   stub bodies the same way. No stub starts a thread, opens a file or allocates beyond what the declaration needs.
5. `app_main.cpp` (real, plan §3.20): `static Steinberg::Vst::EditorHost::AppInit gInit(std::make_unique<HostApp>(...))`
   (`appinit.h:29-35`) with a `PipeTransport` factory over `GetStdHandle(STD_INPUT_HANDLE)` /
   `GetStdHandle(STD_OUTPUT_HANDLE)` and `[] { Steinberg::Vst::EditorHost::IPlatform::instance().quit(); }`;
   the spike's manifest pragma verbatim (`apps/krate-demo/probes/host-spike/src/spike_app.cpp:32`); `SetErrorMode(
   SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX)` at static init. `IPlatform` is named only here (PD2).
6. Configure the phase tree once (the dispatch command, a new subdirectory), then one capped build of
   `krate_demo_host`; `check-build-warnings` exits 0. Do not run the executable.

**Verify.** The configure log's last line, the build log's last line, `check-build-warnings` exit 0.
**Gate:** native lane (G2).

### T003 — Host test scaffold: test CMake, main, allocation overrides, frozen support / access / test-double headers, placeholders

**Files:** `apps/krate-demo/host/tests/CMakeLists.txt` (replaces T002's placeholder), new under
`apps/krate-demo/host/tests/`: `host_test_main.cpp`, `host_alloc_overrides.cpp`, `host_test_support.{h,cpp}`,
`host_test_access.cpp`, `test_double_plugin.{h,cpp}`, `scoped_user_profile.h`, `null_depth.h`, and placeholders
`protocol_test.cpp`, `pipe_transport_test.cpp`, `sync_test.cpp`, `path_guard_test.cpp`, `session_env_test.cpp`,
`load_test.cpp`, `dump_test.cpp`, `settings_test.cpp`, `param_test.cpp`, `handler_test.cpp`, `state_test.cpp`,
`preset_test.cpp`, `process_test.cpp`, `stop_test.cpp`, `cycles_test.cpp`, `wav_test.cpp`, `render_test.cpp`,
`schedule_test.cpp`, `midi_test.cpp`, `threads_test.cpp`, `alloc_test.cpp`, `mirror_test.cpp`, `ipc_test.cpp`,
`window_headless_test.cpp`, `window_test.cpp`, `profundum_test.cpp`, `pacing_test.cpp`.
**FR / SC:** FR-120, FR-124 (fixture), FR-125 (one override TU), FR-127; plan §7.1 "Executable rules", §8 "CMake",
PD12, PD13, §6 rules 1 to 3.

**Failing check first.** `--target krate_demo_host_tests` is unknown. Record it.

**Implement.**
1. `tests/CMakeLists.txt`: `add_executable(krate_demo_host_tests ...)` with an ENUMERATED list of every `.cpp` above
   plus `${CMAKE_SOURCE_DIR}/apps/krate-demo/fixture-plugin/tests/fixture_test_access.cpp` and
   `.../fixture_test_support.cpp` (PD13); `target_include_directories(... PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
   ${CMAKE_SOURCE_DIR}/apps/krate-demo/fixture-plugin/tests)`; links `krate_demo_host_core krate_demo_fixture_core
   sdk_hosting Catch2::Catch2 test_helpers nlohmann_json::nlohmann_json` (the fixture tests' set,
   `fixture-plugin/tests/CMakeLists.txt`); compile definitions the fixture test TUs need, copied from that file
   (`KRATE_DEMO_FIXTURE_UIDESC="${CMAKE_SOURCE_DIR}/apps/krate-demo/fixture-plugin/resources/editor.uidesc"`,
   `KRATE_DEMO_FIXTURE_CONFIG="$<CONFIG>"`, `KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR="$<TARGET_FILE_DIR:KrateDemoFixture>/../../.."`,
   `KRATE_DEMO_REPO_ROOT="${CMAKE_SOURCE_DIR}"`); `add_dependencies(krate_demo_host_tests KrateDemoFixture
   krate_demo_host)`; `target_compile_features(... cxx_std_20)`; `krate_plugin_set_warnings(krate_demo_host_tests)`;
   `catch_discover_tests(krate_demo_host_tests REPORTER console)`. If the two fixture test TUs need a symbol that only
   another fixture test TU defines, STOP AND SURFACE (do not copy fixture test code).
2. `host_test_main.cpp`: the fixture tests' main (`fixture-plugin/tests/fixture_test_main.cpp`, binding):
   `void* moduleHandle = nullptr;` with its NOLINT reason, `enableFTZDAZ()`, `Krate::DSP::pinSimdDispatchForTests()`
   (`<krate/dsp/core/simd_dispatch.h>`), `WarnAbout::NoAssertions` or-ed after `applyCommandLine`; plus
   `SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)` before the session runs (plan §7.1).
3. `host_alloc_overrides.cpp`: the ONLY TU that includes `allocation_operator_overrides.h` (`dsp/CLAUDE.md:230`), with a
   comment saying so.
4. `host_test_support.h` (frozen; namespace `Krate::DemoHost::Test`; `HostTestAccess` in `Krate::DemoHost`):
   - `struct HostTestAccess` (static members only; PD12): `TestSeams& seams()`; `void resetSeamCounts()`;
     `std::vector<AudioLogRecord> deliveryRecords(HostApp&)`; `std::vector<nlohmann::json> transitionRecords(HostApp&)`;
     `Outcome<nlohmann::json> loadFromFactory(HostApp&, const VST3::Hosting::PluginFactory&, std::optional<std::string> classId)`
     (runs on the UI thread, waits); `Steinberg::Vst::IComponent* component(HostApp&)`;
     `PluginUiCalls* uiCalls(HostApp&)`; `PluginUiCalls::ScaleCalls scaleCalls(HostApp&)`; `HWND editorHwnd(HostApp&)`;
     `Steinberg::IPlugFrame* editorFrame(HostApp&)`; `Steinberg::IPlugView* editorView(HostApp&)` (spec B-2, added after T031);
     `std::size_t pendingCount(HostApp&)`; `void postToUi(HostApp&, std::function<void()>)`;
     `bool start(HostApp&, const StartOptions&)`.
   - `class InMemoryTransport final : public LineTransport` (plan §3.6): test side `pushLine(std::string)`,
     `closeInput()`, `std::vector<std::string> written() const`, `bool waitFor(std::function<bool(const nlohmann::json&)>,
     std::chrono::milliseconds guard)`; when `KRATE_DEMO_HOST_MESSAGE_DIR` is set, appends every line in either
     direction to `<dir>/<case>-<pid>-<n>.jsonl` as `{"dir":"out"|"in","line":...}` (plan §7.1 "Message log").
   - `class TestUiThread`: owns a `std::thread` running a `GetMessage` loop; `start()`, `post(std::function<void()>)`,
     `quit()` (the `QuitFn`), `std::thread::id id() const`, `bool loopReturned() const`.
   - `struct HostReply { std::optional<nlohmann::json> result; std::optional<nlohmann::json> error; };`
   - `class HostSessionFixture` (FR-124: every gate case that creates a session goes through it):
     `explicit HostSessionFixture(std::string caseName)` (temp dir `temp_directory_path()/"krate-demo-host-<pid>-<case>"`,
     `sync::resetSeamCounts()`, transport, UI thread, `HostApp` started through `HostTestAccess::start` with
     `logPath = <temp>/host.log`); `~HostSessionFixture()` (graceful shutdown when alive; `CHECK`s `offUiCalls`,
     `audioWaits`, `ipcWaits`, `handlerCallsOnAudio`, `handlerCallsOffUi` all 0 and `pendingCount == 0`, never
     `REQUIRE`; removes the temp dir); `HostReply request(std::string_view method, nlohmann::json params = object,
     std::chrono::seconds guard = 30s)`; `nlohmann::json call(...)` (`REQUIRE`s a result); `nlohmann::json
     loadFixture()`; `TestDoubleHandle& loadDouble(const TestDoubleOptions&)`; `nlohmann::json loadProfundum()`
     (hidden cases only; `FAIL`s when `KRATE_DEMO_PROFUNDUM_VST3` is unset); `std::vector<nlohmann::json>
     notifications(std::string_view method) const`; `std::vector<std::string> hostLogEvents(std::string_view event) const`
     (reads the `--log` JSONL); `std::filesystem::path path(std::string_view name) const`; `void closeInput()`;
     `void sendRawLine(std::string_view)`; `HostApp& app()`; `Krate::DemoFixture::FixtureProcessor* fixtureProcessor()`
     (PD13: checks the loaded class ID equals `kFixtureProcessorUID`, `fixture_ids.h:19`, and the record's magic and
     layout before returning the cast pointer, else `nullptr`); `std::uint64_t audioBlock()`.
   - `std::filesystem::path fixtureBundlePath();` (`KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR` + `/KrateDemoFixture.vst3`).
   - `struct WavInfo { std::uint16_t formatTag; std::uint16_t bits; std::uint32_t sampleRate; std::uint16_t channels;
     std::uint64_t frames; std::vector<float> interleaved; }; WavInfo readWav(const std::filesystem::path&);`
   - `void seedProductSettings(const std::filesystem::path& root, std::string_view plugin, std::optional<int> zoomPercent);`
     (plan §6 rule 1: `Krate Audio/<plugin>/update_state.json` with `last_check_epoch` = now, `ui_state.json` with
     `zoom_percent` when given; `<plugin>` comes from the calling case, never from host code).
5. `test_double_plugin.h` (frozen; DS15): `struct TestDoubleParam { Steinberg::Vst::ParamID id; std::u16string title;
   std::int32_t stepCount = 0; double defaultValue = 0.0; std::int32_t flags = Steinberg::Vst::ParameterInfo::kCanAutomate; };`
   `struct TestDoubleOptions { bool eventInput = true; bool audioInput = false; int classCount = 1;
   std::vector<TestDoubleParam> params = defaultTestDoubleParams(); std::uint32_t tailSamples = 0;
   std::uint32_t latencySamples = 0; };` where `defaultTestDoubleParams()` returns IDs 10 (continuous, `kCanAutomate`),
   11 (flags 0: not automatable), 12 (`kIsReadOnly`), 13 (`stepCount` 256, `kCanAutomate`), 14 (`stepCount` 300,
   `kCanAutomate`), 15 (`kCanAutomate | kIsHidden`);
   `struct TestDoubleBlockRecord { Steinberg::Vst::ProcessContext context; std::uint32_t inputSilenceFlags;
   float inputMaxAbs; std::int32_t pointCount; std::int32_t eventCount; };` (fixed capacity 16384 blocks, filled without
   allocation); `class TestDoubleHandle { blocks(), block(std::size_t), points(), events(), performEditFromProcessOnce(ParamID, double),
   performEditFromOwnThread(ParamID, double), restart(Steinberg::int32 flags), renameParameter(ParamID, std::u16string),
   setLatency(std::uint32_t), setValue(ParamID, double) };` and
   `VST3::Hosting::PluginFactory makeTestDoubleFactory(const TestDoubleOptions&, std::shared_ptr<TestDoubleHandle>& out);`
   (an in-process `Steinberg::CPluginFactory`, `public.sdk/source/main/pluginfactory.h:41`, wrapped by
   `VST3::Hosting::PluginFactory`'s `explicit PluginFactory (const PluginFactoryPtr&)`, `module.h:118`).
6. `scoped_user_profile.h` (real): `class ScopedUserProfile` setting `USERPROFILE` to a given directory with
   `readEnv` / `writeEnv` (`tests/test_helpers/scoped_settings_dir.h:29`, :51) and restoring it in its destructor.
7. `null_depth.h` (real, pure): `double nullDepthDb(const WavInfo& a, const WavInfo& b)` (per channel over the
   overlapping frames, worst channel; `rms(a) == 0` gives `+inf`-free `-400.0` only when `rms(a−b) == 0` too, else
   a defined large value; no infinity constant, rule 7).
8. `host_test_support.cpp`, `host_test_access.cpp`, `test_double_plugin.cpp`: compiling stubs
   (`// T003 scaffold: replaced by T058`); stubs that a case would call return a safe value.
9. Each placeholder test file: a file comment naming the task that fills it and `#include "host_test_support.h"`; no case.
10. One capped build of `krate_demo_host_tests`; `check-build-warnings` exits 0;
    `build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe --list-tests` lists 0 test cases and exits 0.

**Verify.** The build, the warnings check and the listing above.
**Gate:** native lane (G2).

### T004 — Fixture DS5 scaffold: received record, processor members, `FixtureTestAccess` accessors, voice test placeholder

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_received_record.h` (new),
`apps/krate-demo/fixture-plugin/src/fixture_processor.h`, `apps/krate-demo/fixture-plugin/tests/fixture_test_support.h`,
`apps/krate-demo/fixture-plugin/tests/fixture_test_access.cpp`, `apps/krate-demo/fixture-plugin/tests/CMakeLists.txt`,
`apps/krate-demo/fixture-plugin/tests/fixture_voice_test.cpp` (new placeholder).
**FR / SC:** FR-128, DS5, SC-043 (static half); plan §3.23, PD13.

**Failing check first.** `grep -n "received" apps/krate-demo/fixture-plugin/tests/fixture_test_support.h` finds no
accessor. Record it.

**Implement.**
1. `fixture_received_record.h`: plan §3.23's block verbatim (includes only `<array>`, `<atomic>`, `<cstdint>`; namespace
   `Krate::DemoFixture`).
2. `fixture_processor.h`: `#include "fixture_received_record.h"`; private members `FixtureReceivedRecord received_;`,
   `struct FixtureVoice { std::int16_t channel = -1; std::int16_t pitch = -1; double phase = 0.0; float velocity = 0.0f; };`
   `std::array<FixtureVoice, 16> voices_{};`, `double sampleRate_ = 48000.0;`. No other change: the existing
   `friend struct FixtureTestAccess;` (:31) stays; no `<mutex>` and no presentation include (FR-003).
3. `fixture_test_support.h`: in `struct FixtureTestAccess` (:41) add
   `static const FixtureReceivedRecord& received(FixtureProcessor& processor);` and
   `static void clearReceived(FixtureProcessor& processor);` (call only while not processing).
4. `fixture_test_access.cpp`: real definitions (return `processor.received_`; clear stores 0 into the three counters
   and value-initialises the arrays).
5. `tests/CMakeLists.txt`: add `fixture_voice_test.cpp` to the enumerated list after `fixture_transport_checks_test.cpp`.
6. `fixture_voice_test.cpp`: placeholder (file comment naming T033, `#include "fixture_test_support.h"`, no case).
7. One capped build of `krate_demo_fixture_tests` and `KrateDemoFixture`; `check-build-warnings` 0;
   `node --test apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` passes (read the `# pass` / `# fail`
   lines).

**Verify.** Build, warnings, the isolation test. The fixture's existing cases are the G2 gate's.
**Gate:** native lane (G2): every Phase 3 fixture case green.

### T005 — Orchestrator scaffold: package files, every `src/host` module signature, presentation, fake-host API, real-host env, two Phase 4 tests

**Files:** `apps/krate-demo/package.json`, `apps/krate-demo/tsconfig.json`, `apps/krate-demo/vitest.host.config.ts` (new),
new under `apps/krate-demo/src/host/`: `types.ts`, `protocol.ts`, `schemas.ts`, `launcher.ts`, `clock.ts`, `client.ts`,
`session-dir.ts`, `session-record.ts`, `adapter.ts`, `errors.ts`, `transitions.ts`, `midi.ts`, `not-implemented.ts`;
`apps/krate-demo/src/host/index.ts` and `apps/krate-demo/src/presentation/index.ts` (rewritten);
new `apps/krate-demo/tests/helpers/{fake-host-core.ts,fake-host-process.ts,fake-host.ts}`,
new `apps/krate-demo/tests/host-real/real-host-env.ts`; `apps/krate-demo/tests/unit/interfaces.test.ts`,
`apps/krate-demo/tests/unit/source-scan.test.ts` (edits); new placeholders
`apps/krate-demo/contracts/host-protocol/host-protocol-contract.test.mjs`,
`apps/krate-demo/contracts/host-session/host-session-contract.test.mjs`.
**FR / SC:** FR-110, FR-137, SC-029 (scan half); plan §3.21, §3.22, §8 "package.json scripts", PD17; corrections 1 and 8.

**Failing tests first.**
1. `tests/unit/source-scan.test.ts`, in `describe('SC-024 no process start in src')` (:221): add the case
   `it("child_process is allowed only under src/host/", ...)` asserting, over the scan's own helpers, that a text
   `import { spawn } from 'node:child_process';` attributed to `src/host/launcher.ts` is NOT a hit, the same text
   attributed to `src/project/x.ts` IS a hit, and `import { Worker } from 'node:worker_threads';` attributed to
   `src/host/launcher.ts` IS a hit. Run `npx vitest run tests/unit/source-scan.test.ts`: red (the scan has no path rule).
2. Implement FR-137 in the same file: the SC-024 scan takes the file's `src`-relative path; `child_process` /
   `node:child_process` is allowed when the path starts `host/`, `worker_threads` never. The existing two cases keep
   their assertions. Re-run: green.

**Implement.**
3. `package.json` scripts: `test:contracts` → `node --test --test-reporter=tap "contracts/project/*.test.mjs"
   "contracts/host-protocol/*.test.mjs" "contracts/host-session/*.test.mjs"`; add `"test:host": "vitest run --config
   vitest.host.config.ts"`. No dependency change (plan §5).
4. `tsconfig.json` `include` → `["src", "tests", "vitest.config.ts", "vitest.host.config.ts"]`.
5. `vitest.host.config.ts`: `defineConfig({ test: { include: ["tests/host-real/**/*.test.ts"], environment: "node",
   testTimeout: 180_000 } })` with a comment citing PD17 (opt-in, never collected by `vitest.config.ts`, whose include is
   `tests/unit/**/*.test.ts`).
6. `src/host/*.ts`: every export of plan §3.21 with its exact signature (binding), bodies
   `return notImplemented('<owning task>', <every parameter>)` (or `throw` for constructors) through
   `not-implemented.ts` (`export function notImplemented(task: string, ...args: unknown[]): never`), so
   `noUnusedParameters` holds. Correction 1: `index.ts` keeps the doc comment of today's `src/host/index.ts:1-4`
   verbatim and declares `export interface HostAdapter extends PluginControl { ... }` there (the member list of plan
   §3.21's `HostAdapter`), re-exporting everything else of plan §3.21's `index.ts` block. Types plan §3.21 names without
   a body, defined here (binding shape): `ProcessConfiguration` (the `process.configure` fields of plan §3.5, all
   optional on input), `ProcessStats` (the `process.stats` result), `StopSummary` (the `process.stop` result),
   `UploadSummary` (`{uploadId, accepted, firstSample, lastSample, transitions}`), `NoteRef` (`{channel, note}`),
   `StateBlob` (`{component, controller}` each `{base64, sha256, bytes}`), `ParameterDumpEntry` (the
   `plugin.listParameters` entry with `id: VstParamId`), `HostCapabilities` (the `host.capabilities` result),
   `EditorSize` (`{width, height, contentScale}`), `EditorInfo` (the `window.info` result), `HostEvent` (a union keyed by
   `method` over the notifications of plan §3.5), `HostPresentationPort` (`openEditor(title)`, `closeEditor()`,
   `focus()`, `setContentScale(f)`, `setSize(w, h)`, `info()`, `setTheme(theme)`), `HostOutcome`
   (`{outcome, recordPath, record}`), `HostSessionRecord` (the session schema's fields, plan §4), `WireParamEntry`,
   `WireNoteEntry` (the `schedule.upload` entries), `HostErrorName`. `launcher.ts` does not import `child_process` yet.
7. `src/presentation/index.ts`: keep today's doc comment (`:1-4`) verbatim; plan §3.22's `PresentationAdapter` and
   `createHostPresentationAdapter` (placeholder body).
8. `tests/helpers/fake-host-core.ts`, `fake-host-process.ts`, `fake-host.ts`: the frozen API, bodies `notImplemented`:
   `export interface FakeHostOptions { protocol?: number; heartbeatMs?: number | null; dump?: readonly unknown[];
   clock?: Clock }`; `export class FakeHostCore { constructor(options?: FakeHostOptions); readonly received: { method:
   string; params: unknown; id: unknown }[]; attach(write: (line: string) => void): void /* emits host.ready */;
   handleLine(line: string): void; on(method: string, handler: (params: unknown, id: unknown) => 'auto' | 'none' |
   void): void; reply(id: unknown, result: unknown): void; replyError(id: unknown, code: number, name: string,
   extra?: Record<string, unknown>): void; notify(method: string, params: unknown): void; stopHeartbeats(): void;
   freezeUiPump(): void; setUiBusy(busy: { method: string; id: unknown; startedNs: string } | null): void }`;
   `export function createFakeHostProcess(core: FakeHostCore): HostProcessLike & { exitWith(code: number | null,
   signal?: NodeJS.Signals | null): void; closeStdout(): void }`; `export function fakeLauncher(make?: () => FakeHostCore):
   { launcher: HostLauncher; spawns: { exe: string; args: readonly string[]; env: NodeJS.ProcessEnv }[];
   last(): ReturnType<typeof createFakeHostProcess> }`. `fake-host.ts`: a script entry (`node tests/helpers/fake-host.ts
   [--protocol <n>] [--exit-on <method> <code>]`) over stdin / stdout through `FakeHostCore`.
9. `tests/host-real/real-host-env.ts` (real, small): `requireRealHostEnv(names: readonly string[]): Record<string,
   string>` throwing at collection with the list of missing variables (PD17); `fixtureParameterMap()` returning
   `{ entries: [{semanticId: 'gain', vstId: 0}, {semanticId: 'bypass', vstId: 1}] }` (`fixture_ids.h`: `kGainId = 0`,
   `kBypassId = 1`); `useRealHostTempDir()` (a per-test `os.tmpdir()` directory removed in `afterEach`).
10. `tests/unit/interfaces.test.ts` (correction 1): add `const MARKER_ONLY = NINE.filter((e) => e.dir !== 'host' &&
    e.dir !== 'presentation');` and use it in the `'%s is the only export ...'` case (:61); in `'the nine have exactly the
    component member'` (:75) remove the two `keyof HostAdapter` / `keyof PresentationAdapter` lines and keep the two
    `['component']` lines; rename the case `'the marker-only interfaces have exactly the component member'`. Nothing
    else changes; state the change and its reason in your notes.
11. Contract placeholders: each file holds one `node:test` case named `placeholder until T010` (resp. `T012`) that
    fails with `assert.fail('not implemented yet (T010)')`. EXPECTED RED until G3.

**Verify (from `apps/krate-demo`):** `npm run typecheck`; `npx eslint . --max-warnings 0`; `npx vitest run
tests/unit/source-scan.test.ts tests/unit/interfaces.test.ts tests/unit/package.test.ts
tests/unit/contract-globs.test.ts` (all green); `npm run test:contracts` (exactly the two placeholder cases red).
**Gate:** orchestrator lane (G2), with the expected red of the table above.

---

## G3 — Contracts, tools, records and lane scripts [P]

Twelve tasks; each touches only its own files. No task builds C++.

### T010 [P] — Host protocol v1: common schema, the 26 method schemas, the lock file, the contract test

**Files:** new under `apps/krate-demo/contracts/host-protocol/`: `common.schema.json`, one `<stem>.schema.json` per
method of plan PD3 (`host-capabilities`, `host-ping`, `plugin-load`, `plugin-unload`, `plugin-listParameters`,
`process-configure`, `process-start`, `process-stop`, `process-stats`, `param-set`, `param-get`, `schedule-upload`,
`schedule-clear`, `transport-panic`, `preset-load`, `state-capture`, `state-apply`, `state-reset`, `editor-open`,
`editor-close`, `window-focus`, `window-setContentScale`, `window-setSize`, `window-info`, `window-setTheme`,
`host-shutdown`), `host-protocol.lock.json`, `fixtures/valid/<stem>/*.json` and `fixtures/invalid/<stem>/*.json` for
those stems and for `error`, and `host-protocol-contract.test.mjs` (replaces T005's placeholder).
**FR / SC:** FR-080 to FR-089, FR-139, SC-026 (schema half), SC-005 (missing `transition` fixture); plan §3.5, §4, PD3.

**Failing test first.** `host-protocol-contract.test.mjs` (`node:test`, `node:assert/strict`, `ajv/dist/2020.js`
`Ajv2020` strict, as `contracts/project/project-contract.test.mjs` uses it), cases:
- `every schema compiles and its $id is urn:krate-demo:host-protocol:v1:<stem>` (every `*.schema.json` in the directory,
  including T011's).
- `the lock file lists exactly the 26 methods and 9 notifications of PD3`, and every lock entry has its schema file and
  every schema file is in the lock.
- `every valid fixture validates` / `every invalid fixture is rejected` (each fixture names its `$defs` target in a
  top-level `"$target"` key: `request`, `response`, `notification` or `error`; the test removes the key before
  validating).
- `no object without additionalProperties: false and no positional property` (walk every schema: every `type: object`
  has `additionalProperties: false`; no property named `x`, `y`, `left`, `top`, `right`, `bottom`, `rect`,
  `position`).
- `every message carries jsonrpc 2.0 and protocol 1` (the common envelope).
Run `npm run test:contracts` from `apps/krate-demo`: red before the schemas exist.

**Implement.** Plan §3.5's two tables and §4 (binding): `common.schema.json` (`$defs`: envelope, `protocol` const 1,
`jsonrpc` const `"2.0"`, `sampleCount` (integer ≥ 0 or `^[0-9]{1,19}$`), `decimalString`, the error object with `data`
as a `oneOf` keyed on `data.name`, one closed branch per FR-084 name with exactly the extras of plan §3.3's table, `data`
optional and `{path}`-closed for -32700 to -32603). Each method file `$defs.request` and `$defs.response` per plan §3.5;
`schedule-upload.schema.json` per plan §4's fragment (velocity of `noteOn` 1..127 is checked by the host, plan §3.12;
the schema keeps 0..127). Fixtures, at least: one valid request and response per method; invalid `unknown-method`
(a request whose `method` names none of the 26), `missing-protocol`, `schedule-upload/control-change.json`,
`schedule-upload/value-1.5.json`, `schedule-upload/param-without-transition.json`, `process-start/negative-start.json`,
`window-info/position.json`, `error/position.json` (an `editor_unavailable` error whose `data` adds `rect`). No plugin
name anywhere (rule 6). FR-089: no method outside the 26.
**Verify:** `npm run test:contracts` (this file green; T012's file is T012's); `node --check` the test.
**Gate:** orchestrator lane (G3).

### T011 [P] — Host protocol v1: the nine notification schemas and their fixtures

**Files:** new under `apps/krate-demo/contracts/host-protocol/`: `host-ready.schema.json`, `host-heartbeat.schema.json`,
`host-log.schema.json`, `schedule-applied.schema.json`, `plugin-edit.schema.json`, `plugin-restart.schema.json`,
`editor-closed.schema.json`, `host-error.schema.json`, `host-exiting.schema.json`, and
`fixtures/{valid,invalid}/<those stems>/*.json`.
**FR / SC:** FR-081, FR-085, DS11, SC-026; plan §3.5 notification table, §4 "No open object anywhere".

**Failing test first.** T010's contract test enumerates every schema and fixture directory; until this task lands the
lock entries for the nine notifications have no schema file, so that case is red. (No file of T010 is edited.)

**Implement.** Each file `$defs.notification` per plan §3.5 (binding): `host.heartbeat` with `seq`, `nowNs`,
`audioBlock`, `uiPumpNs` as decimal strings and `uiBusyWith` `{method, id, startedNs}` or null; `host.log` a `oneOf`
keyed on `event` (`const`), one closed branch per event of plan §3.5's `host.log` row (`load`, `unload`, `start`,
`stop`, `restart`, `editor_open`, `editor_close`, `monitor_scale_offer`, `resize_view`, `dump_reread`, `shutdown`, plus
`transition`, plan §3.10) with exactly its `fields`; `plugin.edit` `phase` enum `begin|perform|end`, `origin` const
`plugin`; `host.exiting` reason enum `shutdown|stdin_closed|framing_error`; `host.error` closed `{name, message}`.
Fixtures: one valid per notification; invalid `host-log/position.json` (a `monitor_scale_offer` whose `fields` add
`left` and `top`), `host-log/unknown-event.json`, `host-error/position.json`, `plugin-edit/drag-phase.json`
(`phase: "drag"`, used by T037), `host-ready/protocol-2.json`. The `$id`s are `urn:krate-demo:host-protocol:v1:<stem>`.
**Verify:** JSON parses (`node -e "JSON.parse(...)"` per file); T010's test after both tasks (the group gate).
**Gate:** orchestrator lane (G3).

### T012 [P] — Session record and session marker contracts

**Files:** new under `apps/krate-demo/contracts/host-session/`: `host-session.schema.json`,
`session-marker.schema.json`, `fixtures/valid/*.json`, `fixtures/invalid/*.json`, `host-session-contract.test.mjs`
(replaces T005's placeholder).
**FR / SC:** FR-090, FR-091, FR-148, SC-026 (session half); plan §4 rows "Session record" and "Session marker", PD15,
PD16, D-6.

**Failing test first.** `host-session-contract.test.mjs` (Ajv2020 strict): both schemas compile with `$id`
`urn:krate-demo:host-session:v1` / `urn:krate-demo:session-marker:v1`; every valid fixture validates; every invalid one
is rejected; cases named: `six outcomes only` (an `outcome: "aborted"` record rejected), `ok and failures required`,
`ok true only with stopped and no failures`, `endReason required for version_mismatch, hung and killed`, `marker:
wrong version, missing field, extra key, string pid rejected`. Red before the schemas exist.

**Implement.** Plan §4's session-record schema (binding; `additionalProperties: false` on every object, `runs[]` items
`{wavPath, frames}` closed, `seeds[]` items closed, `exit` closed); the marker schema per plan §4. Fixtures: valid
`stopped-ok.json`, `crashed.json` (with `wavMayBeTruncated: true`), `version-mismatch-protocol-violation.json`
(`endReason` `protocol_violation: /params/phase must be equal to one of the allowed values`), `killed-abort.json`,
`marker-valid.json`; invalid `version-mismatch-no-reason.json`, `hung-no-reason.json`, `ok-with-failure.json`,
`no-failures-key.json`, `outcome-aborted.json`, `marker-v2.json`, `marker-missing-pid.json`, `marker-extra-key.json`,
`marker-string-pid.json`. The `marker-*` fixtures are also read by the C++ `session_env_test.cpp` (T023) from
`KRATE_DEMO_REPO_ROOT`; keep their names exactly as listed.
**Verify:** `npm run test:contracts` from `apps/krate-demo` (this file green).
**Gate:** orchestrator lane (G3).

### T013 [P] — `tools/affected-tests.js`: the host as its own code area

**Files:** `tools/affected-tests.js`
**FR / SC:** FR-132, FR-134, SC-032; plan §8 "Reach tools"; D-2.

**Failing test first.** In `selfTest()`, add case (e) mirroring (d) (`:642-679`): on an in-memory tree holding
`apps/krate-demo/host/src/x.h`, `apps/krate-demo/host/src/x.cpp`, `apps/krate-demo/host/tests/x_test.cpp` (includes
`x.h` and `fixture_test_support.h`), `apps/krate-demo/host/tests/pacing_test.cpp` (tag `[performance]`),
`apps/krate-demo/fixture-plugin/tests/fixture_test_support.h`, `apps/krate-demo/fixture-plugin/src/f.h` and
`apps/krate-demo/probes/host-spike/src/y.cpp`: the host is scanned and the probes are not; a change of `x.h` reaches
`krate_demo_host_tests`; a change of `fixture_test_support.h` reaches both `krate_demo_fixture_tests` and
`krate_demo_host_tests`; a fixture source never resolves an include into the host (one way); a host header never
resolves into a product TU (`plugins/<p>/...`); `timingVerdict` of the changed `pacing_test.cpp` is timing true and a
changed `x.cpp` reaches the timing TU. Run `node tools/affected-tests.js --self-test`: red.

**Implement.** `SCAN_ROOTS` (:48) gains `'apps/krate-demo/host'`; `OWN_AREA` (:51) gains `apps\/krate-demo\/host`;
`includeGraph` (:209-226): an includer under `apps/krate-demo/host/tests/` may resolve into
`apps/krate-demo/fixture-plugin/` (never the reverse); `suiteOf` (:230-237) maps `apps/krate-demo/host/tests/` to
`krate_demo_host_tests`; the comments at :20 and :47 name the host. `apps/krate-demo/probes` stays out.
**Verify:** `node --check tools/affected-tests.js`; `node tools/affected-tests.js --self-test` (every case OK).
**Gate:** tooling lane (G3).

### T014 [P] — `tools/tidy-changed-files.js`: the host as its own code area

**Files:** `tools/tidy-changed-files.js`
**FR / SC:** FR-132, SC-032; plan §8.

**Failing test first.** In its self-test (`:188-216`), add a case mirroring the fixture's (`FIX` at :188): a changed
`apps/krate-demo/host/src/x.h` selects one host includer `.cpp`; a changed `apps/krate-demo/host/tests/x_test.cpp` selects
itself; `apps/krate-demo/probes/...` selects nothing. Run `node tools/tidy-changed-files.js --self-test`: red.
**Implement.** `SCAN_ROOTS` (:39) and the area regex (:58) gain `apps/krate-demo/host`; the host-tests → fixture include
allowance as in T013; comment at :38.
**Verify:** `node --check`; `node tools/tidy-changed-files.js --self-test`.
**Gate:** tooling lane (G3).

### T015 [P] — `tools/header-consumers.js`: the host as its own code area

**Files:** `tools/header-consumers.js`
**FR / SC:** FR-132, SC-032; plan §8.

**Failing test first.** In its self-test (the fixture case at :88-118), add: a modified
`apps/krate-demo/fixture-plugin/tests/fixture_test_support.h` lists the host test TU that includes it under
`krate_demo_host_tests`; a host test TU never counts as a consumer of a product plugin's header. Run its self-test: red.
**Implement.** The file filter (:40), `area` (:47), the suite map (:83: `apps/krate-demo/host/tests/` →
`krate_demo_host_tests`), the allowance, and the `git status` paths (:134) gain `apps/krate-demo/host`; comments at :14
and :28.
**Verify:** `node --check`; `node tools/header-consumers.js --self-test`.
**Gate:** tooling lane (G3).

### T016 [P] — `tools/run-clang-tidy.ps1`: the host joins the `krate-demo` target

**Files:** `tools/run-clang-tidy.ps1`
**FR / SC:** FR-133, DS14, SC-032 (the `.sh` stays unchanged); plan §8 "clang-tidy".

**Failing check first.** `grep -n "krate-demo/host" tools/run-clang-tidy.ps1` finds nothing.
**Implement.** Target `krate-demo` (:307-319) and `all` (:337-353) gain `$SourceDirs += "apps/krate-demo/host/src"`,
`"apps/krate-demo/host/tests"` and `$IncludeDirs += "apps/krate-demo/host/src"`, `"apps/krate-demo/host/tests"`,
`"extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source"`; the help text (:33-35) names the host; the filter
(:494-499) adds `-or $_ -match "apps[/\\]krate-demo[/\\]host[/\\]"` and its comment names the host. Never
`tools/run-clang-tidy.sh` (DS14).
**Verify:** `pwsh -NoProfile -Command "$null = [System.Management.Automation.Language.Parser]::ParseFile('tools/run-clang-tidy.ps1', [ref]$null, [ref]$e); if ($e) { $e; exit 1 }"`
(parses with 0 errors). No tidy run here (no host TU exists yet; T082 / the closing gate runs it).
**Gate:** tooling lane (G3).

### T017 [P] — `tools/lint-demo-plugin-names.js` scans `apps/krate-demo/host/src`

**Files:** `tools/lint-demo-plugin-names.js`
**FR / SC:** FR-136, SC-030; plan §8.

**Failing test first.** In `selfTest()` (:89), two cases: a planted `profundum` in `apps/krate-demo/host/src/x.cpp`
is one hit naming `profundum`; one in `apps/krate-demo/host/tests/x.cpp` is none. Run `--self-test`: the first is red.
**Implement.** `targetFiles` (:58-67) adds `walk(repoRoot, \`${APP}/host/src\`, any, out)`; the header comment (:9-12)
says `host/src` is scanned and `host/tests` is not.
**Verify:** `node --check`; `node tools/lint-demo-plugin-names.js --self-test`; `node tools/lint-demo-plugin-names.js`
(exit 0 on the tree: host stubs hold no plugin name).
**Gate:** tooling lane (G3).

### T018 [P] — `hosting.md` Q1 / D1 closed; `results.md` P3-12's Records line

**Files:** `specs/krate-demo/decisions/hosting.md`, `specs/krate-demo/probes/results.md` (P3-12 only)
**FR / SC:** FR-149, SC-051; plan §3.24, D-1, correction 3.

**Failing check first.** `grep -n "open for the user\|pending: the user's Q1" specs/krate-demo/decisions/hosting.md`
prints hits (today :10, :48).
**Implement.** Plan §3.24 (binding): rewrite :10 (the layout note: Q1 was ruled on 2026-12-13 in the roadmap Decisions
log and held on 2026-12-17; `**Mechanism:**` described as historical), :15 ("D1 decided per the Q1 ruling"), :48
("ruled, below"); add one sentence after :10 that `apps/krate-demo/probes/checks/check-records.mjs` predates this ruling
and is not re-run (D-1). Q1's verdict (:143) and D1 (:217) already read ruled / decided: keep them. In `results.md`
P3-12 (:1006) the Records line becomes `pending: CI native-windows (demo-ci.yml; the presentation-windows job moved there
in Krate Demo Phase 5, check-records.mjs predates the move)`. Nothing else in either file.
**Verify:** the grep above finds nothing; `grep -n "pending: CI native-windows" specs/krate-demo/probes/results.md` one hit.
**Gate:** none (specs only).

### T019 [P] — `lane-common.mjs` and lane P5 (Profundum integration)

**Files:** new `specs/krate-demo-phase5/evidence/lane-common.mjs`, `specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs`
**FR / SC:** SC-001, SC-003 to SC-006, SC-010 to SC-014, SC-047 on Profundum, SC-027 (lane P5); spec "Lane P5"; plan §10.

No gate test (lane code; rule 3). Write:
- `lane-common.mjs` exports (frozen for T020 / T021): `REPO_ROOT`, `PHASE_TREE = 'build/krate-demo-probes'`,
  `RECORDS_DIR = 'specs/krate-demo-phase5/evidence/records'`; `busyMachine` and `requireTool` re-exported from
  `specs/krate-demo-phase3/evidence/lane-common.mjs` (:32, :67); `sha256File(file)`; `writeJson(file, obj)`;
  `headCommit()`; `phaseBase()` (parses `records/start.md`'s `Phase base:` line); `listing(outFile)` and
  `compareListings(a, b)` (spawn `specs/krate-demo-phase3/evidence/system-listing.mjs --out` / `--compare`; `compare`
  returns `{identical, lines}`); `checkInstallsOff(cacheFile)` (the two `...:BOOL=OFF` lines present, else throw);
  `runCaseByName(exe, caseName, env, logFile)` (spawns `<exe> "<caseName>"`, returns `{code, log}`; one case per run);
  `sampleSockets(pid, { periodMs = 100, until })` (PowerShell `Get-NetTCPConnection -OwningProcess <pid>` and
  `Get-NetUDPEndpoint -OwningProcess <pid>` every period until `until()` is true; returns the samples and the count of
  non-loopback rows; the sampling period recorded with them).
- `lane-p5-profundum.mjs`: plan §10 row P5 (binding): refuse when `busyMachine()` is non-null; listing before; check
  the cache's install lines; one capped build `cmake --build build/krate-demo-probes --config Release --target Profundum
  krate_demo_host krate_demo_host_tests -- -m:2 /nr:false` to a log; `check-build-warnings` on it; set
  `KRATE_DEMO_PROFUNDUM_VST3=<tree>/VST3/Release/Profundum.vst3`; each hidden `[.][krate-demo-host-profundum]` case of
  plan §7.1's hidden table except `KrateDemoHostProfundum_RealtimePacingBound`, by name, while sampling the test exe's
  sockets (any non-loopback row fails the lane); `npm run test:host -- tests/host-real/host-profundum.adapter.test.ts`
  from `apps/krate-demo` with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_PROFUNDUM_VST3`; listing after and compare
  (identical required); record under `records/lane-p5/` (case logs, null depths, listings, HEAD, SHA-256 of the
  `Profundum.vst3` binary, `krate_demo_host.exe`, `krate_demo_host_tests.exe`, `result.json` with pass / fail per SC).
- Both files: Node built-ins and the named repo modules only; no network module, no URL string (rule 4).
**Verify:** `node --check` both. Do NOT run the lane.
**Notes to return:** "deferred to the main loop at close: run `node specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs`".
**Gate:** none (specs only).

### T020 [P] — Lane W5 (window, desktop) and the SC-022 control rects

**Files:** new `specs/krate-demo-phase5/evidence/lane-w5-window.mjs`,
`specs/krate-demo-phase5/evidence/lane-w5-control-rects.json`
**FR / SC:** SC-021, SC-022, SC-025 (2), SC-027 (W5), SC-028, SC-049 (preset-folder half), SC-050; spec "Lane W5";
plan §7.1 SC-022 row, §10 row W5.

No gate test (lane code). Write:
- `lane-w5-control-rects.json`: `{schemaVersion: 1, source: "plugins/profundum/resources/editor.uidesc", controls:
  [...]}` with the four controls of plan §7.1's SC-022 row: each `{name, parameterId, changeValue, rect: {x, y, width,
  height}, uidescLines: [{line, text}]}`. Re-read `plugins/profundum/resources/editor.uidesc` at :135, :138, :148,
  :149, :166, :174, :184, :191, :193 this session and record each line's `origin` / `size` text verbatim; sum the
  origins as plan §7.1 does (VoiceMode 170, 24, 120 × 24; MacroWeight 648, 110, 40 × 40; slider 344, 458, 476 × 24;
  read-out 848, 460, 96 × 20). If a re-read line differs from the plan's sum, recompute from the lines you read and say
  so in your notes. These rects are lane data only (DS12).
- `lane-w5-window.mjs`: plan §10 row W5 (binding): preconditions (unlocked interactive desktop: the lane asks
  `query user` / a foreground-window probe and refuses when locked; `busyMachine()` null; the three binaries exist and
  `records/lane-p5/result.json` names the current HEAD and the same SHA-256s, else "run lane P5 first"; FFmpeg's
  `ddagrab` present (`ffmpeg -hide_banner -h filter=ddagrab` exits 0 and prints `Filter ddagrab`, else
  "ffmpeg/ddagrab missing"); every `uidescLines` entry still reads as recorded, else "control rects stale"); listing
  before; the hidden `[.][krate-demo-host-window]` cases by name with the test exe's sockets sampled; `npm run test:host
  -- tests/host-real/host-window.test.ts` with `KRATE_DEMO_WINDOW_LANE=1`; the exported function
  `sc022HostOriginatedChanges()` (plan §7.1 SC-022 row, binding: `openHostSession` imported from
  `apps/krate-demo/src/host/index.ts`, captures through `measureWindow` / `regionOnMonitor`
  (`apps/krate-demo/probes/capture/window-rect.mjs:57`, :72) and `captureArgs` with `ddagrab`
  (`apps/krate-demo/probes/capture/ffmpeg-probe.mjs:91`), pixel counts per control); host socket sampling (SC-028) from
  the `host.ready` PID; listing after and compare; record under `records/lane-w5/` including an empty `judgement.md`
  template the main loop fills.
**Verify:** `node --check lane-w5-window.mjs`; the JSON parses. Do NOT run the lane.
**Notes:** "deferred to the main loop at close: run `node specs/krate-demo-phase5/evidence/lane-w5-window.mjs`".
**Gate:** none.

### T021 [P] — Lane T5 (CPU lane, pacing bound)

**Files:** new `specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs`
**FR / SC:** SC-019, FR-134, DS7; spec "Lane T5"; plan §10 row T5.

No gate test (lane code). Plan §10 row T5 and spec "Lane T5" steps (1) to (3) (binding): preconditions (`busyMachine()`
null; `records/lane-p5/result.json` for HEAD); `node tools/run-cpu-tests.js --check --no-long --bin
build/krate-demo-probes/bin/Release --base <phaseBase()> krate_demo_host_tests` (on `STALE` / `NOT BUILT` one capped build
of `krate_demo_host_tests` only, then `--check` again; a second failure ends the lane non-zero; never anything in
`build/windows-x64-release`); the run without `--check`, alone; on a line starting `SKIP krate_demo_host_tests (no timing
case affected` the fallback `pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe <tree>/bin/Release/krate_demo_host_tests.exe
-InputFile <file holding KrateDemoHost_RealtimePacingBound>` (`specs/krate-demo-phase3/evidence/lanes.md:40`); a 20 s
settle; the Profundum case through the same route with `KRATE_DEMO_PROFUNDUM_VST3`; the lane fails unless its output
names both cases among the cases run; a fail waits for 60 s of `busyMachine()` null and re-runs once; never relax a bar.
It parses the `P5-01-RESULT {json}` lines both cases print (T031) and writes `records/lane-t5/result.json` and the `P5-01`
entry in `specs/krate-demo/probes/results.md` (Question, Procedure, Environment, Records, Result, Answer, the form of the
P3 entries).
**Verify:** `node --check`. Do NOT run it.
**Notes:** "deferred to the main loop at close: run `node specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs`".
**Gate:** none.

---

## G4 — Failing tests [P]

Twenty-two tasks, each writing only its own test files (the C++ placeholders T003 created, or new TypeScript files).
None builds. Every C++ case compiles against the frozen headers of G2 (rule 9) and is EXPECTED RED until the task the
table at the top names; every TypeScript case likewise. A case's assertions are binding as written here and in the
plan §7 row it names.

### T022 [P] — `protocol_test.cpp`, `pipe_transport_test.cpp`, `sync_test.cpp`

**Files:** `apps/krate-demo/host/tests/{protocol_test.cpp,pipe_transport_test.cpp,sync_test.cpp}`
**FR / SC:** FR-080, FR-082, FR-083, SC-024, PD9, plan §3.11 rings.

Cases (tags `[krate-demo][host][protocol]`, `[ipc]`, `[sync]`):
- `KrateDemoHost_ProtocolLineCodec` `[protocol]` (correction 6; green from T051): `parseRequestLine` of a valid line
  returns a `Request`; a line without `jsonrpc`, with `"jsonrpc":"1.0"`, with an `id` of type object → -32600; a
  non-JSON line → -32700; `"protocol": 2` → -32001 with `data.expected == 1`, `data.got == 2`; a trailing `\r` is
  dropped; `responseLine` / `errorLine` / `notificationLine` each hold `"jsonrpc":"2.0"` and `"protocol":1` and end in
  exactly one `\n`; `methodTable()` has 26 entries in PD3's order and `host.capabilities`, `host.ping`,
  `process.stats`, `schedule.upload`, `schedule.clear` are `On::Ipc`.
- `KrateDemoHost_RefusesOtherProtocolMajor` `[protocol]` (SC-024; G6): through `HostSessionFixture`, a `host.ping`
  with `"protocol": 2` → error -32001 `protocol_version_mismatch`; the next valid `host.ping` succeeds.
- `KrateDemoHost_MessagesMatchContractFixtures` `[protocol]` (smoke; G6): plan §7.1 row (binding).
- `KrateDemoHost_PipeTransportReadsLines` `[ipc]` (PD9; green from T052): plan §7.1 row (binding).
- `KrateDemoHost_RingsHoldExactCapacity` `[sync]` (green from T050): plan §3.11 (binding).
- `KrateDemoHost_SyncWrappersCountByRole` `[sync]` (green from T050): on a thread with role `Audio`, one
  `sync::Mutex::lock` → `audioWaits == 1`; on role `Ipc`, one `Event::waitFor(1ms)` → `ipcWaits == 1`, one
  `Mutex::lock` → `ipcWaits` unchanged; `PacingTimer::waitUntil` on the audio role → `audioWaits` unchanged;
  `resetSeamCounts()` zeroes all.
**Gate:** native lane (G4), expected red.

### T023 [P] — `path_guard_test.cpp`, `session_env_test.cpp`

**Files:** `apps/krate-demo/host/tests/{path_guard_test.cpp,session_env_test.cpp}`
**FR / SC:** FR-002, FR-148, SC-002, PD16; plan §3.8, §3.9.

- `KrateDemoHost_PathGuardResolvesSevenCases` `[load]` (correction 6; green from T053): `checkModulePath` against
  `SystemRoots` built from three stub root directories under the case's temp dir: the seven P1-01 cases
  (`specs/krate-demo/probes/results.md:20-26`: each of the three roots, upper case, forward slashes, `..`, a junction
  made with `DeviceIoControl(FSCTL_SET_REPARSE_POINT)`) are refused naming the root; a bundle under the temp dir outside
  the roots is accepted; a relative path is refused; a missing environment variable in `systemRootsFromEnvironment`
  (set and restored by the case) fails closed.
- `KrateDemoHost_RefusesSystemVst3Folders` `[load]` (SC-002; G6): plan §7.1 row (binding): through `HostSessionFixture`,
  with `LOCALAPPDATA`, `CommonProgramFiles`, `CommonProgramFiles(x86)` pointed at the stubs for the case (restored at
  its end), `plugin.load` of each of the seven answers `module_path_refused` (`data.root` set) and
  `hostLogEvents("Module::create")` is empty.
- `KrateDemoHost_RefusesInvalidSessionMarker`, `KrateDemoHost_SessionDirThroughShortNameAndJunction` `[session]`
  (green from T053): plan §3.9 paragraph (binding), reading the `marker-*` fixtures of
  `apps/krate-demo/contracts/host-session/fixtures/{valid,invalid}/` through `KRATE_DEMO_REPO_ROOT` (T012's names).
**Gate:** native lane (G4), expected red.

### T024 [P] — `load_test.cpp`, `dump_test.cpp`, `settings_test.cpp`

**Files:** `apps/krate-demo/host/tests/{load_test.cpp,dump_test.cpp,settings_test.cpp}`
**FR / SC:** FR-003 to FR-006, FR-030, FR-061, DS13, SC-001, SC-003 (gate), SC-034, SC-037, SC-049 (gate clause),
FR-127; plan §7.1 rows SC-001, FR-003, SC-003, DS13, SC-037, SC-034, SC-049 gate clause; §6 rule 3.

Cases (all G6): `KrateDemoHost_LoadsFixtureByExplicitPath`, `KrateDemoHost_PicksClassById`,
`KrateDemoHost_HoldsOneInstance` `[load]`; `KrateDemoHost_DumpsFixtureParameters`, `KrateDemoHost_DumpReportsDoubleFlags`,
`KrateDemoHost_DumpBoundsValueStrings`, `KrateDemoHost_RereadsDumpOnRestart` `[dump]`;
`KrateDemoHost_InProcessEditorRedirectsProfile` `[settings]`. Each row's assertion binds. Specifics:
`LoadsFixtureByExplicitPath` asserts class ID `E6E4FE57C136AA06A827A45704697E0B`, `parameterCount == 2`, every
`setupCalls[i].thread == "ui"`, every result `kResultOk` except `setProcessing` which may be `kNotImplemented`
(`0x80004001`), then `plugin.unload` and a second `plugin.load` succeed. `DumpsFixtureParameters`: entries for
`kGainId = 0` and `kBypassId = 1` with the fixture's titles and flags (`kCanAutomate`; bypass also `kIsBypass`,
`fixture_controller.cpp:234-237`), bypass `stepCount 1` with exactly two `valueStrings`. `InProcessEditorRedirectsProfile`
holds `ScopedSettingsDirRedirect` and `ScopedUserProfile` on one temp dir, opens the fixture editor headless through
`HostTestAccess::uiCalls(...)->createEditorView()` and `attached(nullptr, ...)` as
`fixture-plugin/tests/fixture_test_support.cpp:526-531` does, and asserts the three conditions of plan §6 rule 3.
**Gate:** native lane (G4), expected red.

### T025 [P] — `param_test.cpp`, `handler_test.cpp`

**Files:** `apps/krate-demo/host/tests/{param_test.cpp,handler_test.cpp}`
**FR / SC:** FR-031, FR-032, FR-036, FR-060, FR-061, FR-147, PD6, SC-004 (gate), SC-005, SC-020, SC-046 (C++); plan
§7.1 rows SC-004, SC-005, SC-020, SC-046 C++, FR-061/PD6; §3.17.

Cases (all G6): `KrateDemoHost_SetsAndReadsFixtureParameters`, `KrateDemoHost_RefusesQ15AndBadSets`,
`KrateDemoHost_SetReplyFollowsController`, `KrateDemoHost_RampCompletionFollowsMirror`,
`KrateDemoHost_SetReplyNamesTheCarryingBlock` (spec B-7) `[param]`;
`KrateDemoHost_ForwardsPluginEdits`, `KrateDemoHost_ReportsRestartFlags`, `KrateDemoHost_HandlerCallsFromOtherThreads`
`[handler]`. Each row binds. `RefusesQ15AndBadSets` uses the default test double (DS15; IDs 11 not automatable, 12
read-only): an instant `param.set` of 11 to 0.6 is applied (delivery record) and `param.get` reads 0.6; a
`schedule.upload` with two `param` entries of 11 in one `transition` → `ramp_not_automatable` and 0 delivery records of
that upload; `param.set` of 12 → `parameter_read_only`; value 1.5 → `value_out_of_range`; ID 999 →
`unknown_parameter`; an upload whose entry 0 lacks `transition` → -32602 with `data.path ==
"/params/entries/0/transition"` and 0 applied. `ReportsRestartFlags` calls `restartComponent(kParamValuesChanged |
kLatencyChanged | (1 << 30))` through the double's controller and asserts one `plugin.restart` with
`named == ["kParamValuesChanged","kLatencyChanged"]` (order as the enum) and `unhandled == [1073741824]`.
**Gate:** native lane (G4), expected red.

### T026 [P] — `state_test.cpp`, `preset_test.cpp`

**Files:** `apps/krate-demo/host/tests/{state_test.cpp,preset_test.cpp}`
**FR / SC:** FR-062 to FR-066, SC-012 (gate), SC-013, SC-014, SC-038; plan §7.1 rows SC-012, SC-013, SC-014, SC-038; §3.18.

Cases (G6): `KrateDemoHost_ResetRestoresDefaults`, `KrateDemoHost_ApplyRestoresState`,
`KrateDemoHost_RefusesStateWhileProcessing` `[state]`; `KrateDemoHost_LoadsFixturePreset`,
`KrateDemoHost_RefusesForeignPreset` `[preset]`. Each row binds. The renders are `unpaced`, 2 s at 48 kHz / 256, with a
schedule of a gain ramp and two notes (the fixture voice, DS5), and the null depth through `null_depth.h` ≤ −80 dB. The
fixture preset is written with `Steinberg::Vst::PresetFile::savePreset` (`vstpresetfile.h:177`) into the case's temp
dir; the foreign one with the test double's class ID. The `unreadable` case holds the file open with
`CreateFileW(..., 0 /* share mode */ ...)` while `preset.load` runs.
**Gate:** native lane (G4), expected red.

### T027 [P] — `process_test.cpp`, `stop_test.cpp`, `cycles_test.cpp`, `wav_test.cpp`, `render_test.cpp`

**Files:** `apps/krate-demo/host/tests/{process_test.cpp,stop_test.cpp,cycles_test.cpp,wav_test.cpp,render_test.cpp}`
**FR / SC:** FR-020 to FR-028, FR-141 to FR-144, SC-010 (gate), SC-018, SC-023 (C++), SC-035, SC-036, SC-044, SC-045;
plan §7.1 rows FR-020, SC-035, SC-036, SC-044, SC-045, SC-023, SC-010, SC-018.

Cases: `KrateDemoHost_PassesProcessContextAndSilentInput`, `KrateDemoHost_RefusesConfigurationOutsideSets`
`[process]`; `KrateDemoHost_StopRunsStepsInOrder` `[process]`; `KrateDemoHost_RunsSeveralCycles`,
`KrateDemoHost_StartSampleSetsTransport` `[process]`; `KrateDemoHost_WavWriterFormat` `[wav]` (correction 6, green
from T054: `WavWriter` writes 3 blocks of 256 stereo frames of known values at 48000; `readWav` gives format tag 3,
32 bit, 48000, 2 channels, 768 frames and the same samples; `finalize` patches the RIFF and data sizes, checked from the
raw bytes); `KrateDemoHost_CountsWavRingOverflow` `[wav]`; `KrateDemoHost_WavFormatPerConfiguration`,
`KrateDemoHost_PacingModesRenderAlike`, `KrateDemoHost_FixtureRendersRepeatably` `[render]`. All others G6. Each plan
row binds; `StartSampleSetsTransport` asserts the entry at absolute sample 97000 lands in run block 3 at offset 232
(`97000 − 96000 = 1000 = 3·256 + 232`). `PacingModesRenderAlike` runs 2 s `realtime` (it holds a shard about 2 s; no
wall-clock assertion, so no `[wallclock]` tag).
**Gate:** native lane (G4), expected red.

### T028 [P] — `schedule_test.cpp`, `midi_test.cpp`, `data/midi-expected.json`

**Files:** `apps/krate-demo/host/tests/{schedule_test.cpp,midi_test.cpp}`, new
`apps/krate-demo/host/tests/data/midi-expected.json`
**FR / SC:** FR-033 to FR-038, FR-050 to FR-054, PD5, SC-006 (C++), SC-007, SC-008, SC-009, SC-011; plan §3.12 "Capacity
tests", §7.1 rows SC-006, PD5, FR-038, SC-007, SC-008, SC-009, SC-011.

Cases: `KrateDemoHost_CapacityLedgerWindows` `[schedule]` (correction 6, green from T056: `CapacityLedger::firstOverflow`
on 31 points of one parameter inside 256 samples with limit 31 → none; 32 → index 31; the same 32 split over two
windows → none; 257 note entries in one window with event limit 256 → index 256); `KrateDemoHost_RampDeliveredAtOffsets`,
`KrateDemoHost_RefusesUploadOverCapacity`, `KrateDemoHost_RefusesUploadTooCloseDuringRun`,
`KrateDemoHost_ConfigureRevalidatesQueue`, `KrateDemoHost_UploadDuringResetNeverReadsFreedDump`,
`KrateDemoHost_ClearReportsDropped`, `KrateDemoHost_SameSampleEntriesOneBlock`, `KrateDemoHost_UnpacedRunsDeliverIdentically`,
`KrateDemoHost_RealtimeRunsDeliverIdentically` `[schedule]`; `KrateDemoHost_DeliversNotes`,
`KrateDemoHost_RefusesNotesWithoutEventBus`, `KrateDemoHost_ReleasesNotesOnEveryEnd` `[midi]` (all G6). Each plan row
and plan §3.12's capacity-test bullets bind. `data/midi-expected.json`: `{schemaVersion: 1, sampleRate: 48000, forms:
[...], entries: [...]}`. Every `atMs` and duration is chosen so `ms · 48000 / 1000` is an exact integer (no rounding
ambiguity in the oracle). It holds: one note (60, velocity 100) at `atMs` 125 → sample 6000, duration 250 ms → note off
at sample 18000; a 3-note chord (60, 64, 67) at `atMs` 500 → sample 24000, and the P1-07-shaped 26-entry
sequence spanning ≥ 7000 blocks of 256 (≥ 37.4 s) with waits; the `entries` are computed by hand with
`llround(ms · 48000 / 1000)` and written as integers. `DeliversNotes` uploads exactly these entries (read through
`KRATE_DEMO_REPO_ROOT`) and asserts each lands at `sample − blockStart` in its block; T035's vitest compares
`expandMidi(forms)` with the same `entries`. The file is read only, by both.
**Gate:** native lane (G4), expected red.

### T029 [P] — `threads_test.cpp`, `alloc_test.cpp`, `mirror_test.cpp`

**Files:** `apps/krate-demo/host/tests/{threads_test.cpp,alloc_test.cpp,mirror_test.cpp}`
**FR / SC:** FR-004, FR-029, FR-039, FR-124, FR-125, SC-015, SC-016, SC-017; plan §7.1 rows SC-015, SC-016, SC-017.

Cases: `KrateDemoHost_ThreadSeamCatchesViolation`, `KrateDemoHost_WaitSeamCatchesAudioWait`,
`KrateDemoHost_WaitSeamCatchesIpcWait`, `KrateDemoHost_LoopNeverWaitsOnUi_CapacityHolds`,
`KrateDemoHost_LoopNeverWaitsOnUi_Overflow` `[threads]` (G6); `KrateDemoHost_AudioThreadAllocatesNothing`,
`KrateDemoHost_AllocationProbeSeesAudioThreadNew` `[alloc]` (G6); `KrateDemoHost_MirrorCoalescesWhenFull` `[mirror]`
(correction 6, green from T057: `Mirror` configured with capacity 4 and 2 parameters; from a thread with role `Audio`
push 10 entries alternating the two parameters; `overflows() == 6`; `drainOnUi` on a role-`Ui` thread over a recording
`PluginUiCalls` double applies the first 4 in sample order, then each parameter's last pushed value; a seqlock reader
never reads a torn entry over 100000 concurrent pushes). Plan rows bind. `AudioThreadAllocatesNothing`: the
`TestSeams::onAudioThreadStart` hook sets `tAllocationTrackThisThread = true` (`allocation_detector.h:41`) and the case
enables `setThreadFilterEnabled(true)` (:74-77); 10000 unpaced blocks over the default test double with a ramp, 16
notes and live sets; allocation count 0 and `seams().audioThreadOptedIn == true`. The positive control seeds one
`TestHelpers::allocateObservably()` (`allocation_detector.h:191`) through `onAudioBlock` and asserts ≥ 1. Seeded-
violation cases reset the counters before their fixture's teardown (FR-124).
**Gate:** native lane (G4), expected red.

### T030 [P] — `ipc_test.cpp`, `window_headless_test.cpp`

**Files:** `apps/krate-demo/host/tests/{ipc_test.cpp,window_headless_test.cpp}`
**FR / SC:** FR-054, FR-076, FR-086, FR-087, DS11, PD8, SC-021 (headless); plan §7.1 rows DS11/PD8, FR-087/FR-054,
SC-021 headless.

Cases (G6): `KrateDemoHost_HeartbeatContinuesDuringLongStop` `[ipc][wallclock]`, `KrateDemoHost_StartAndPanicNeverBlockIpc`,
`KrateDemoHost_EofShutsDownOnUiThread`, `KrateDemoHost_FramingErrorShutsDownOnUiThread` `[ipc]`;
`KrateDemoHost_WindowOpsNeedEditor` `[window]` (every one of `window.focus`, `window.setContentScale`, `window.setSize`,
`window.info`, `window.setTheme`, `editor.close` without an editor → `editor_unavailable`, -32018). Plan rows bind;
the `[wallclock]` tag sends the first case to run-gate's quiet pass.
**Gate:** native lane (G4), expected red.

### T031 [P] — Hidden and timing cases: `profundum_test.cpp`, `pacing_test.cpp`, `window_test.cpp`, the Profundum ID list

**Files:** `apps/krate-demo/host/tests/{profundum_test.cpp,pacing_test.cpp,window_test.cpp}`, new
`apps/krate-demo/host/tests/data/profundum-parameter-ids.json`, `apps/krate-demo/host/tests/data/profundum-parameter-ids.md`
**FR / SC:** FR-120, FR-122, FR-123, FR-150, SC-001/003/004/005/010/011/012/013/014 on Profundum, SC-019, SC-021,
SC-050, DS7; plan §7.1 "Hidden and timing cases".

- `profundum-parameter-ids.json` / `.md` (SC-003 oracle): derive the `ParamID` list from the `ParameterIDs` enum,
  `plugins/profundum/src/plugin_ids.h:132-250`, without its `*ParamRangeEnd` sentinels (:141, :149, :162, :171, :192,
  ...) and `kNumRoutedIds`, counting implicit enumerators by C++ rules; write `{schemaVersion: 1, source:
  "plugins/profundum/src/plugin_ids.h:132-250", ids: [...]}` and the derivation in the `.md` (each band, its first
  value, its count). If the count is not 95 (P1-01, results.md:32), read the controller's registrations and resolve;
  if still not 95, STOP AND SURFACE (spec SC-003: never by copying a dump).
- `profundum_test.cpp`: the nine `KrateDemoHostProfundum_*` cases of plan §7.1's hidden table, tags
  `[.][krate-demo-host-profundum]`, each holding plan §6 rule 1 (redirect, `ScopedUserProfile`, `seedProductSettings(root,
  "Profundum", ...)` with the plugin name as test data) and a teardown `CHECK` that the seeded `update_state.json` has
  the same SHA-256 and `last_check_epoch`. Profundum is loaded only from `KRATE_DEMO_PROFUNDUM_VST3`. Foreign preset:
  `plugins/membrum/resources/presets/Kit Presets/Acoustic/Acoustic Studio Kit.vstpreset` (repo, read only); factory
  presets from `plugins/profundum/resources/presets/` (repo, read only; never `%PROGRAMDATA%`). Assertions per spec
  SC-001, SC-003 to SC-005, SC-010 to SC-014 (Profundum halves, binding).
- `pacing_test.cpp`: `KrateDemoHost_RealtimePacingBound` `[krate-demo][host][performance]` (fixture) and
  `KrateDemoHostProfundum_RealtimePacingBound` `[.][krate-demo-host-profundum][performance]`: 60 s `realtime` at
  48 kHz / 256; asserts DS7's bars (median block-start lateness ≤ 1 ms, p99 ≤ 20 ms, max ≤ 50 ms, last block ≤ 50 ms,
  0 skipped, blocks == 11250) from the host's `block` log records; prints one line `P5-01-RESULT {json}` with every
  figure.
- `window_test.cpp`: the five `KrateDemoHostWindow_*` cases of plan §7.1's hidden table, tags
  `[.][krate-demo-host-window]`, each with plan §6 rule 1 and its zoom seed; assertions per spec SC-021 and SC-050 and
  the plan row (binding), the `WM_CLOSE` / `WM_DPICHANGED` hook as plan PD12 (`HostTestAccess::editorHwnd` +
  `postToUi` + `SendMessageW`, test code only).
**Gate:** native lane (G4): these compile; no gate runs them (`~[.]`, `~[performance]`).

### T032 [P] — `host-source-rules.test.mjs` (FR-124 / FR-125 / FR-088 source checks)

**Files:** new `apps/krate-demo/host/tests/host-source-rules.test.mjs`
**FR / SC:** FR-088, FR-124, FR-125, PD2, PD10, SC-015 / SC-017 source halves, SC-029 (input injection); plan §7.5 row.

Write the test (green from this group on the stub tree, its self-tests prove it can fail): plan §7.5's
`host-source-rules.test.mjs` row, binding, over `apps/krate-demo/host/src` with comments stripped: the FR-124 names only
in `host_sync.{h,cpp}`; the controller / view / component-state method names called only in `plugin_ui_calls.cpp`;
`onKeyDown`, `onKeyUp`, `onWheel` called nowhere; the malloc family absent from PD10's audio-loop TUs
(`process_loop.cpp`, `schedule.cpp`, `mirror.cpp`, `fixed_param_changes.h`, `audio_ring.h`, `spsc_ring.h`,
`note_tracker.h`, `host_log.cpp`, `host_sync.cpp`); `SendInput`, `mouse_event`, `keybd_event`, `WM_(L|R|M)BUTTON*`,
`WM_MOUSE*`, `WM_KEY*`, `WM_CHAR` absent; `IPlatform` only in `app_main.cpp`. Self-tests: each planted copy of plan §7.5
(one per name, in a copy of the tree under `os.tmpdir()`, removed after) is exactly one hit. Built-ins only
(`node:test`, `node:assert/strict`, `node:fs`, `node:os`, `node:path`).
**Verify:** `node --check`; `node --test apps/krate-demo/host/tests/host-source-rules.test.mjs` from the repo root (green).
**Gate:** none of the workflow lanes runs it until T080 wires it; this task's own run is its check, and T082 re-runs it
in the closing.

### T033 [P] — `fixture_voice_test.cpp`

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_voice_test.cpp`
**FR / SC:** FR-128, DS5; plan §7.2.

Cases `[krate-demo][fixture][voice]` (green from T059): plan §7.2 (binding): `KrateDemoFixture_HasEventInput` (one event
input bus with 16 channels), `KrateDemoFixture_NoteGatesTone` (a processor driven directly at 48 kHz / 512: note on at
offset 100, off at 300 of one block; output samples 0..99 equal the input · gain (input silence → 0), samples 100..299
non-zero on both channels, 300..511 zero), `KrateDemoFixture_RecordsReceivedPoints` (a block with a gain queue of two
points at offsets 0 and 64 and two events: `FixtureTestAccess::received` holds `magic == kMagic`, `layout == 1`, two
points with their offsets, ids and values, two events with offsets, pitch, velocity, `overflow == 0`). Drive the
processor in-process as `fixture_threads_test.cpp` does.
**Gate:** native lane (G4), expected red.

### T034 [P] — `host-transitions.test.ts`

**Files:** new `apps/krate-demo/tests/unit/host-transitions.test.ts`
**FR / SC:** FR-103, FR-104, FR-146, PD7, SC-005 (TS), SC-006 (TS), SC-007 (TS), SC-048; plan §7.3 row.

Cases (green from T060): ramps of 0, 1, 255, 256, 257 and 48000 samples × block sizes 32, 256, 4096: points monotonic in
the ramp's direction, first at the start sample, at least one per block, last at exactly `start + L` with exactly the
target, step `rampPointStep(bs)` = 32, 64, 256 for 32, 256, 4096 (PD7, expected values written as literals); hold emits
no entry and advances by its duration; a sweep of n half-cycles has n monotonic runs alternating, ending on the stated
value; `together` of three parameters shares every sample; a ramp on a parameter whose `resolve()` says
`canAutomate: false` rejects `ramp_not_automatable` and `current()` is never called; SC-048's cache rules over
`CurrentValueCache` and a counting `current()` (a live set of 0.2 then a ramp: 0 reads, starts at 0.2; after each of
`preset.load`, `state.apply`, `state.reset` and `plugin.restart` with `kParamValuesChanged`, one read per parameter;
`plugin.edit` of X drops X only; `kLatencyChanged` only drops nothing; `dropAll`).
**Verify:** `npx tsc --noEmit -p tsconfig.json`; `npx eslint tests/unit/host-transitions.test.ts --max-warnings 0`.
**Gate:** orchestrator lane (G4), expected red.

### T035 [P] — `host-midi.test.ts`

**Files:** new `apps/krate-demo/tests/unit/host-midi.test.ts`
**FR / SC:** FR-105, DS10, SC-008 (TS); plan §7.3 row SC-008 TS.

Cases (green from T061): plan §7.3 row (binding): `llround` placement at 44.1 and 48 kHz for D ∈ {1, 250, 1000},
T ∈ {0, 333} (expected samples written as literals computed by hand, e.g. T 333 at 44100 → 14685); waits W ∈ {1, 500}
shift every later event to exactly `llround((t + W) · sr / 1000)`; `expandMidi(forms)` deep-equals the `entries` of
`apps/krate-demo/host/tests/data/midi-expected.json` (T028; read with `fs`); every rejection of the row before any
output.
**Verify:** type check and eslint of the file.
**Gate:** orchestrator lane (G4), expected red.

### T036 [P] — The fake host (helpers) and `host-fake-spawn.test.ts`

**Files:** `apps/krate-demo/tests/helpers/{fake-host-core.ts,fake-host-process.ts,fake-host.ts}` (fill T005's
placeholders), new `apps/krate-demo/tests/unit/host-fake-spawn.test.ts`
**FR / SC:** FR-126 (the fake host); plan §7.3 "framing" row and its last paragraph.

Test first: `host-fake-spawn.test.ts` (real timers, no wall-clock bar): `spawnHost` (`src/host/launcher.ts`) starts
`node tests/helpers/fake-host.ts`; the first stdout line is a `host.ready` with `protocol: 1` that validates against
`contracts/host-protocol/host-ready.schema.json` (Ajv2020 directly in the test); a `host.ping` request gets a result
with the same `id`; with `--exit-on host.shutdown 7`, `host.shutdown` makes the child exit with code 7, delivered on
`'exit'`. EXPECTED RED until T063 (launcher).
Implement the frozen API of T005 item 8: `FakeHostCore` answers every method of PD3 with a schema-valid default result
(`'auto'`), emits `host.heartbeat` every `heartbeatMs` (default 250) on the injected `Clock` carrying `uiPumpNs`
advancing unless `freezeUiPump()`, `uiBusyWith` as set; `on(method, handler)` overrides one method; `createFakeHostProcess`
is an in-memory `HostProcessLike` (stdin / stdout `PassThrough` streams) whose `exitWith(code, signal)` emits `'exit'`;
`fakeLauncher` records every spawn's `exe`, `args`, `env`. Every message the fake writes validates against T010 / T011's
schemas (no field the schemas do not define).
**Verify:** type check and eslint of the four files.
**Gate:** orchestrator lane (G4), the spawn test expected red.

### T037 [P] — `host-adapter.test.ts`

**Files:** new `apps/krate-demo/tests/unit/host-adapter.test.ts`
**FR / SC:** FR-082, FR-090 to FR-092, FR-101, FR-102, FR-106, FR-111, FR-112, FR-145, FR-147, DS11, PD14, D-6, SC-011
(TS), SC-016 (TS), SC-023, SC-024 (TS), SC-041, SC-042, SC-044 (TS), SC-046 (TS), SC-047 (TS); plan §7.3 row.

Cases (G6), on vitest fake timers (`vi.useFakeTimers({ toFake: ['setTimeout','clearTimeout','setInterval',
'clearInterval','performance'] })`), through `openHostSession` with `fakeLauncher()` and a temp `recordDir` / `workDir`,
the fixture-shaped map `{gain: 0, bypass: 1}` and a fake dump holding IDs 0 and 1: every item of plan §7.3's
`host-adapter.test.ts` row (binding), and SC-041, SC-042, SC-046 (fake-host half), SC-047 (fake-host half) as the spec
states them. Named expectations that must appear: exit code 3235774465 mid-call → pending rejects `host_crashed`,
record outcome `crashed`, test process alive; no heartbeat → killed at 2250 ms and not before 2000 ms, `hung`; frozen
pump with `uiBusyWith` null → `hung` after 2000 ms; `param.get` unanswered at 2000 ms → `hung`; `state.reset` answered at
5 s with `uiBusyWith` naming it → not hung; `plugin.load` answered at 5 s → ok, unanswered at 30 s → `hung`;
`abort("user")` → `killed`, `endReason == "abort: user"`; protocol 2 `host.ready` → `version_mismatch`, `endReason`
starts `protocol_major:`; a `plugin.edit` with `phase: "drag"` → `version_mismatch`, `endReason` starts
`protocol_violation: /params/phase`, pending calls reject `host_protocol_violation`; stop reply with
`wavRingOverflows: 3` → record `ok: false`, `failures` holds `{name: "wav_ring_overflow", count: 3}`; with
`mirrorOverflows: 136` → `mirror_overflow`; `stop()` and `shutdown()` send `transport.panic` first; immediate
`setParameter` sends exactly one `param.set`; a ramp sends one `schedule.upload` and no `param.set` and stays pending
after the upload reply until a `schedule.applied` names its transition; a ramp while not processing rejects
`not_processing` with 0 messages; after `plugin.load` exactly one `state.capture`; `resetToKnownState()` sends one
`state.apply` with that blob; `start`, `stop`, `start` → the record lists both WAVs. Every written record validates
with `validateSessionRecord`.
**Verify:** type check and eslint of the file.
**Gate:** orchestrator lane (G4), expected red.

### T038 [P] — `host-session-dir.test.ts`

**Files:** new `apps/krate-demo/tests/unit/host-session-dir.test.ts`
**FR / SC:** FR-100, FR-108, FR-109, DS8, PD16, SC-028 (TS), SC-040, SC-049 (TS); plan §7.3 row.

Cases: plan §7.3 row (binding). `createSessionDir` / `checkSeedPath` / marker cases (green from T063): seeds at `..\x`,
`C:\x`, `\\server\share\x`, `a\..\..\x` each `SeedPathRefused` and nothing written (listing of the parent temp dir
unchanged); `a\b.json` written inside; the marker file validates against `session-marker.schema.json`; two sessions
created 2 s apart on fake timers write `sessionStartKeys` epochs exactly 2 apart, and a seed content's own value for a
start-time key is never kept. `openHostSession` cases (G6): the spawn `env` holds `APPDATA` and `USERPROFILE` both equal
to the marked directory and `PROGRAMDATA` equal to `process.env.PROGRAMDATA`; the directory no longer exists after the
host exits; two sessions get two directories and one spawn each; after a session ends every call rejects and the spawn
count stays 1.
**Verify:** type check and eslint.
**Gate:** orchestrator lane (G4), expected red.

### T039 [P] — `host-module-path.test.ts`, `host-api-types.test.ts`, `presentation-adapter.test.ts`

**Files:** new `apps/krate-demo/tests/unit/{host-module-path.test.ts,host-api-types.test.ts,presentation-adapter.test.ts}`
**FR / SC:** FR-100, FR-101, FR-107, SC-002 (TS), SC-021 (headless), SC-031, D-3; plan §7.3 rows.

- `host-module-path.test.ts` (G6): the seven P1-01 paths (system roots pointed at temp stubs through the `env` option,
  the Phase 4 stub layout of `tests/helpers/vst3-stubs.ts`) → `openHostSession` rejects `E_MODULE_SYSTEM_FOLDER` and the
  fake launcher's `spawns.length === 0`.
- `host-api-types.test.ts`: plan §7.3 SC-031 row with D-3's reading (binding): `expectTypeOf` that every ID parameter of
  `PluginControl` and `PresentationAdapter` is `string`; a type-level `ContainsVstParamId<T>` is `false` for every
  method signature of `PluginControl`, `PresentationAdapter` and `HostAdapter` except `listParameters`; a text scan of
  the exports of `src/host/*.ts` and `src/presentation/*.ts` finds `VstParamId` only in `ParameterIdMap`,
  `ParameterDumpEntry` and the internal `protocol.ts` and `transitions.ts` (neither re-exported by an entry module; spec B-1); an unknown semantic ID sends no message
  (runtime, G6).
- `presentation-adapter.test.ts` (G6): `setZoomStep` without a descriptor rejects `unsupported`; `requestRung(3)` and
  `(4)` reject naming the rung, `requestRung(2)` rejects `not_available`; `setTheme` rejects `unsupported`; with a
  descriptor, `setZoomStep(2)` sends `editor.close`, rewrites the session seed key to `150`, sends `editor.open` and
  `window.info` in that order (fake host).
**Verify:** type check and eslint of the three files.
**Gate:** orchestrator lane (G4), expected red (the type-level lines type-check green).

### T040 [P] — `host-real.test.ts` (opt-in, the real host on the fixture)

**Files:** new `apps/krate-demo/tests/host-real/host-real.test.ts`
**FR / SC:** SC-004 (native half), SC-023 (real), SC-025 (1) and (3), SC-026 (real sessions), SC-039, SC-046 (native),
SC-047 (native), SC-049 (native), FR-087 over a real pipe; plan §7.4 row (binding).

Collected only by `vitest.host.config.ts`; `requireRealHostEnv(['KRATE_DEMO_HOST_EXE','KRATE_DEMO_FIXTURE_VST3'])` at
the top (throws at collection when missing, PD17). Every case of plan §7.4's `host-real.test.ts` row, with the fixture
map of `real-host-env.ts`. SC-025: every stdout byte after `host.ready` belongs to a line that validates
(`validateIncoming`), stderr 0 bytes; the refusal cases (`APPDATA` unmarked, `USERPROFILE` unmarked, each alone) write 0
stdout bytes, exactly one stderr line, exit non-zero, outcome `refused`. SC-039: the bytes of `KRATE_DEMO_HOST_EXE`
contain an XML manifest naming `Microsoft.Windows.Common-Controls` with `version="6.0.0.0"`. SC-023: `abort("test")`
mid-run → `killed`; `process.kill(pid)` by the test (PID from `host.ready`) → `crashed`; both records carry the logs and
`wavMayBeTruncated: true`; the test process stays alive. SC-049 native: `<session dir>\Documents\Krate Audio` absent or
empty after the run and the real `%USERPROFILE%\Documents\Krate Audio` listing (SHA-256 per file) unchanged.
**Verify:** type check and eslint. Not run here (T082 runs it on the fixture).
**Gate:** orchestrator lane (type check / lint only; not collected by `vitest run`).

### T041 [P] — `host-gate-messages.test.ts` (opt-in, the gate's message logs)

**Files:** new `apps/krate-demo/tests/host-real/host-gate-messages.test.ts`
**FR / SC:** SC-026 (gate half); plan §7.4 row, §8 "Gate lanes".

Collected only by `vitest.host.config.ts`; `requireRealHostEnv(['KRATE_DEMO_HOST_MESSAGE_DIR'])`. Plan §7.4 row
(binding): every `.jsonl` line validates (`out` lines with `validateIncoming`, `in` lines with the request schemas,
Ajv2020 strict); fails when the directory is missing or empty or holds no `host.ready`, no `host.heartbeat`, no error
response or no `schedule.applied`; a failure names file, line and Ajv path.
**Verify:** type check and eslint.
**Gate:** orchestrator lane (type check / lint only).

### T042 [P] — `host-window.test.ts` (opt-in, lane W5)

**Files:** new `apps/krate-demo/tests/host-real/host-window.test.ts`
**FR / SC:** SC-021 (zoom steps), SC-025 (2), SC-049 (preset-folder half); plan §7.4 row.

`requireRealHostEnv(['KRATE_DEMO_HOST_EXE','KRATE_DEMO_PROFUNDUM_VST3','KRATE_DEMO_WINDOW_LANE'])`. Profundum's zoom
seed descriptor as test data (`{relativePath: 'Krate Audio/Profundum/ui_state.json', key: 'zoom_percent', steps: [1,
1.25, 1.5, 1.75, 2]}`, `plugins/shared/src/ui/editor_zoom.h:28`, `editor_zoom_store.cpp:20-21`) and an
`update_state.json` seed with `sessionStartKeys: ['last_check_epoch']`. Cases: `setZoomStep(0..4)` → `window.info`
960 × 600, 1200 × 750, 1440 × 900, 1680 × 1050, 1920 × 1200 at content scale 1; the real `%APPDATA%\Krate Audio` listing
unchanged; SC-025 (2) with the editor open for the whole session; SC-049: a preset file a seed placed in the session's
user-preset folder has the same SHA-256 after, the folder holds nothing else.
**Verify:** type check and eslint.
**Gate:** orchestrator lane (type check / lint only). Run by lane W5.

### T043 [P] — `host-profundum.adapter.test.ts` (opt-in, lane P5)

**Files:** new `apps/krate-demo/tests/host-real/host-profundum.adapter.test.ts`
**FR / SC:** FR-122, SC-004, SC-006, SC-012, SC-047 on Profundum; plan §7.4 row; spec FR-122.

`requireRealHostEnv(['KRATE_DEMO_HOST_EXE','KRATE_DEMO_PROFUNDUM_VST3'])`. A `ParameterIdMap` for Profundum as test data
(semantic IDs `profundum.<lowerCamel name>` for every ID of `apps/krate-demo/host/tests/data/profundum-parameter-ids.json`,
read at run time) and a `PresetPathMap` of two factory presets from `plugins/profundum/resources/presets/` (repo
paths). Cases, binding as spec FR-122 / SC-004 / SC-006 / SC-012 / SC-047 state them: the map check passes with 0
missing IDs; a map with one absent `ParamID` fails `ParameterMapMismatch` naming it; every mapped `canAutomate` and not
`isReadOnly` parameter set to 0.25 and 0.75 (stepped: nearest step) and read back within 1e-6 (stepped: exact) after each
awaited promise; a 500 ms ramp on one continuous and one stepped parameter with the host's delivery checks and
`getParameter` equal to the target after the awaited ramp; `loadPreset` of both presets with readback against a fresh
controller's state; `UnknownPreset` with 0 messages; `resetToKnownState()` default and registered baseline (SC-047).
**Verify:** type check and eslint.
**Gate:** orchestrator lane (type check / lint only). Run by lane P5.

---

## G5 — Building blocks [P]

Each task fills the stub bodies of its own files (T002 / T003 / T005 placeholders) and keeps every frozen signature.
The tests named "green from" this task turn green at this group's gate.

### T050 [P] — `host_sync`, `spsc_ring.h`, `audio_ring.h`

**Files:** `apps/krate-demo/host/src/{host_sync.h,host_sync.cpp,spsc_ring.h,audio_ring.h}`
**FR / SC:** FR-004, FR-029, FR-124; plan §3.2, §3.11 "The configured capacity is the exact usable count".
**Tests green:** `sync_test.cpp` (T022).
**Implement.** Plan §3.2 and §3.11 (binding). `host_sync.cpp` is, with `host_sync.h`, the only place that names a
standard or Win32 synchronisation primitive or blocking wait (FR-124 list); `PacingTimer` is the spike's
`CreateWaitableTimerExW(CREATE_WAITABLE_TIMER_HIGH_RESOLUTION)` + `WaitForSingleObject`
(`apps/krate-demo/probes/host-spike/src/process_loop.cpp:80-110`, read, not copied as a file). `SpscRing` and `AudioRing`:
monotonic 64-bit head / tail, power-of-two storage, refuse when `head − tail == capacity`, 64-byte padded indices; they
allocate only in their constructors.
**Gate:** native lane (G5).

### T051 [P] — `errors` and `protocol`

**Files:** `apps/krate-demo/host/src/{errors.h,errors.cpp,protocol.h,protocol.cpp}`
**FR / SC:** FR-080 to FR-084, FR-089; plan §3.3, §3.4. **Tests green:** `KrateDemoHost_ProtocolLineCodec`.
**Implement.** Plan §3.3's code table and §3.4 (binding): `codeOf` / `nameOf` for the 20 names; `parseRequestLine`
(64 MiB line limit, `\r` dropped, -32700 / -32600 / -32001); the three line builders; `methodTable()` in PD3 order with
`On::Ipc` for the five IPC methods and the IPC first step of `process.start`, `process.stop`, `transport.panic` marked as
plan §3.4 says.
**Gate:** native lane (G5).

### T052 [P] — `pipe_transport`

**Files:** `apps/krate-demo/host/src/{pipe_transport.h,pipe_transport.cpp}`
**FR / SC:** PD9, FR-083, FR-087. **Tests green:** `KrateDemoHost_PipeTransportReadsLines`.
**Implement.** PD9 (binding): `PeekNamedPipe` then `ReadFile` of only the available bytes; line assembly across reads;
`ERROR_BROKEN_PIPE` → `Eof`; `writeLine` with `WriteFile` loop; a constructor helper `isPipe(HANDLE)`
(`GetFileType == FILE_TYPE_PIPE`).
**Gate:** native lane (G5).

### T053 [P] — `module_path_guard` and `session_env`

**Files:** `apps/krate-demo/host/src/{module_path_guard.h,module_path_guard.cpp,session_env.h,session_env.cpp}`
**FR / SC:** FR-002, FR-148, PD16; plan §3.8, §3.9.
**Tests green:** `KrateDemoHost_PathGuardResolvesSevenCases`, `session_env_test.cpp`.
**Implement.** Plan §3.8 and §3.9 (binding): one `resolvePath` (`GetFullPathNameW`, `CreateFileW(...,
FILE_FLAG_BACKUP_SEMANTICS)` + `GetFinalPathNameByHandleW(FILE_NAME_NORMALIZED)` on the deepest existing ancestor,
`\\?\` / `\\?\UNC\` stripped), `CompareStringOrdinal(..., TRUE)` prefix tests at a separator boundary; temp roots from
`GetTempPathW`, `%TEMP%`, `%TMP%`; the marker checked field by field against `session-marker.schema.json`'s rules;
`sha256Hex` with `BCryptHash(BCRYPT_SHA256_ALG_HANDLE, ...)`.
**Gate:** native lane (G5).

### T054 [P] — `host_log`, `writer_thread`, `wav_writer`

**Files:** `apps/krate-demo/host/src/{host_log.h,host_log.cpp,writer_thread.h,writer_thread.cpp,wav_writer.h,wav_writer.cpp}`
**FR / SC:** FR-004, FR-025, FR-026, FR-037, FR-083; plan §3.10, §3.11 `WavWriter`. **Tests green:** `KrateDemoHost_WavWriterFormat`.
**Implement.** Plan §3.10 (binding): JSONL log to the `--log` path with `tNs` and `thread` on every line; the 65536-record
audio ring (sized at construction) with `pushAudio` returning false and counting drops; `drainAudio` on the writer;
the FR-037 transition record writer; `WriterThread` 1 ms loop (`sync::sleepFor`), `holdWriter` seam, mirror-drain
trigger through an atomic flag (PD8). `WavWriter`: RIFF/WAVE, tag 3, 32-bit float, `finalize` patches sizes.
**Gate:** native lane (G5).

### T055 [P] — `ui_dispatcher`

**Files:** `apps/krate-demo/host/src/{ui_dispatcher.h,ui_dispatcher.cpp}`
**FR / SC:** FR-004, DS11 (`uiPumpNs`); plan §3.7, §3.6 "50 ms pump tick".
**Implement.** Plan §3.7 (binding): a message-only window (`HWND_MESSAGE`) created on the UI thread; `post` pushes under
`sync::Mutex` and `PostMessageW(WM_APP + 1)`; refuses (assert + log) on a role-`Audio` thread; a 50 ms `SetTimer` tick
updates `lastPumpNs` and runs `TestSeams::onUiTick` when set; `destroyOnUiThread`. The spike's `ui_dispatcher.cpp` is
read as the model, never compiled in.
**Gate:** native lane (G5).

### T056 [P] — `fixed_param_changes.h`, `note_tracker.h`, `capacity_ledger`, `schedule`

**Files:** `apps/krate-demo/host/src/{fixed_param_changes.h,note_tracker.h,capacity_ledger.h,capacity_ledger.cpp,schedule.h,schedule.cpp}`
**FR / SC:** FR-033 to FR-036, FR-038, FR-051 to FR-053, FR-143, PD4, PD5; plan §3.11, §3.12, §3.13.
**Tests green:** `KrateDemoHost_CapacityLedgerWindows`.
**Implement.** Plan §3.11 (`FixedParamValueQueue` / `FixedParameterChanges`: `queryInterface` for their IIDs and
`FUnknown`, `addRef` / `release` return 1, `addPoint` refuses a lower offset and when full), §3.12 (`validateUpload` in
the stated order with the stated names and paths; `DumpSnapshot` taken once per upload; `ScheduleCursor` k-way merge;
`dropAll`), §3.13 (`NoteTracker`, the 2049-entry panic ring), all binding. Nothing on the audio side allocates.
**Gate:** native lane (G5).

### T057 [P] — `mirror`

**Files:** `apps/krate-demo/host/src/{mirror.h,mirror.cpp}`
**FR / SC:** FR-035, FR-039, FR-085, FR-147; plan §3.14. **Tests green:** `mirror_test.cpp`.
**Implement.** Plan §3.14 (binding): queue (an `SpscRing<MirrorEntry>` of `capacity`), per-parameter latest-value slots
with a seqlock, `overflows()`, `drainOnUi` (queue in order, then dirty slots) calling `PluginUiCalls::setParamNormalized`,
the transition-completion read (acquire of `transitionApplied` before the drain) and the per-entry mirror log line.
**Gate:** native lane (G5).

### T058 [P] — Test support: `HostSessionFixture`, `InMemoryTransport`, `TestUiThread`, `HostTestAccess`, the test double

**Files:** `apps/krate-demo/host/tests/{host_test_support.cpp,host_test_access.cpp,test_double_plugin.cpp}`
**FR / SC:** FR-121, FR-124, FR-127, DS15, PD12, PD13, R13; plan §7.1 "Executable rules", §6.
**Implement.** The frozen API of T003 items 4 and 5 (binding), including spec B-2's `editorFrame` (the open
`HostApp::editor_` as `IPlugFrame*`, else nullptr) and `editorView` (`EditorWindow::view()`, T075); both run on the UI
thread. `HostSessionFixture` teardown order: request
`host.shutdown` when alive, wait for `TestUiThread::loopReturned()` (guard 30 s, `FAIL_CHECK` on expiry), then the
`CHECK`s of FR-124 and `pendingCount == 0`, then remove the temp dir. `InMemoryTransport` writes the message log only
when `KRATE_DEMO_HOST_MESSAGE_DIR` is set (test code reads it, never the core, PD12). The test double: `TestDoubleProcessor`
(`Steinberg::Vst::AudioEffect`; buses per `TestDoubleOptions`; `process` records into fixed arrays without allocation or
lock; `getTailSamples` / `getLatencySamples` from the options; the `performEditFromProcessOnce` hook calls the handler
from inside `process`), `TestDoubleController` (`Steinberg::Vst::EditController`; parameters with the options' flags and
step counts; `getParamStringByValue` returns `"<id>:<value>"`; `createView` returns null), the in-process
`CPluginFactory` with one or two audio-module classes (`classCount`). Search the ODR names first (rule 11).
**Gate:** native lane (G5) (compiles; the session cases stay red until G6).

### T059 [P] — The fixture processor (DS5)

**Files:** `apps/krate-demo/fixture-plugin/src/fixture_processor.cpp`
**FR / SC:** FR-128, DS5, SC-043; plan §3.23. **Tests green:** the three `KrateDemoFixture_*` voice cases (T033).
**Implement.** Plan §3.23 (binding): `initialize` adds `addEventInput(STR16("Event In"), 16)`; `setupProcessing` stores
the sample rate; `process` records every point of every queue and every event (relaxed stores, counts `release`,
`overflow` counted when full), then renders input · gain (bypass: input) plus the 16-voice sine bank gated at each
event's `sampleOffset`, amplitude `0.1 · velocity · gain`, silent under bypass; `silenceFlags` cleared when a voice
sounds. No allocation, lock or presentation include. State format, parameters, controller, editor, class IDs unchanged.
**Verify:** `node --test apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` (green; Phase 5 is the first
phase to edit this processor, FR-128).
**Gate:** native lane (G5): every Phase 3 fixture case and the voice cases green.

### T060 [P] — `transitions.ts`

**Files:** `apps/krate-demo/src/host/transitions.ts`
**FR / SC:** FR-103, FR-104, FR-146, DS3, PD7; plan §3.21 `transitions.ts`. **Tests green:** `host-transitions.test.ts`.
**Implement.** Plan §3.21 (binding): `msToSamples` (`Math.round(ms * sr / 1000)`, refuses a negative ms), `rampPointStep`
(PD7 formula), `rampPoints`, `expandTransitions` (hold advances the ms cursor; sweep alternates; `together` shares the
grid; non-automatable ramp / sweep throws `HostAdapterError('ramp_not_automatable')` before any `current()` call),
`CurrentValueCache` with `onHostEvent` per FR-146.
**Gate:** orchestrator lane (G5).

### T061 [P] — `midi.ts`

**Files:** `apps/krate-demo/src/host/midi.ts`
**FR / SC:** FR-105, DS10; plan §3.21 `midi.ts`. **Tests green:** `host-midi.test.ts`.
**Implement.** Plan §3.21 (binding): the cursor advances in ms and each event rounds once; DS10 ranges; `controlChange` /
`pitchBend` throw `unsupported_event_type`; a sequence `noteOn` without a later matching `noteOff` throws
`missing_note_off`; every error names the form index and step.
**Gate:** orchestrator lane (G5).

### T062 [P] — `protocol.ts`, `schemas.ts`, `errors.ts`

**Files:** `apps/krate-demo/src/host/{protocol.ts,schemas.ts,errors.ts}`
**FR / SC:** FR-082, FR-084, PD14, D-6; plan §3.21.
**Implement.** `PROTOCOL_MAJOR = 1`, `METHODS` (PD3 tuple `as const`), wire types; `loadProtocolValidators()` compiling
every schema of `contracts/host-protocol/` and `contracts/host-session/` with `Ajv2020` strict once per process,
resolved from `import.meta.url`; `validateIncoming(msg)` returning `{ok: true} | {ok: false, path, message}` (picks the
notification / response schema by `method` or by the pending request's method), `validateSessionRecord`,
`validateSessionMarker`; `HostAdapterError` with `name_` and `data`, and `HostErrorName` per plan §3.21 `errors.ts`.
**Gate:** orchestrator lane (G5).

### T063 [P] — `launcher.ts`, `clock.ts`, `session-dir.ts`, `session-record.ts`

**Files:** `apps/krate-demo/src/host/{launcher.ts,clock.ts,session-dir.ts,session-record.ts}`
**FR / SC:** FR-090, FR-100, FR-108, FR-110, PD16; plan §3.21.
**Tests green:** `host-fake-spawn.test.ts`; the `createSessionDir` / `checkSeedPath` / marker cases of `host-session-dir.test.ts`.
**Implement.** `launcher.ts`: the only `node:child_process` import (FR-110): `spawnHost` =
`spawn(exe, args, { stdio: ['pipe','pipe','pipe'], windowsHide: true, env })` (Node v24 `child_process` docs, spec
external references). `clock.ts`: `systemClock` over `performance.now()` and the global timers. `session-dir.ts`: plan
§3.21 (binding): `fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-session-'))`, marker validated before writing,
`checkSeedPath` refusals before any write, `sessionStartKeys` set to the directory's creation epoch seconds from the
injected clock's wall time, `rewriteSeedKey`, `removeSessionDir`, `seedHashes`. `session-record.ts`: validate, then write
`<recordDir>/host-session.json` atomically (temp file + rename).
**Gate:** orchestrator lane (G5).

---

## G6 — Session, loop, window, app, adapter [P]

### T070 [P] — `plugin_session`, `parameter_dump`, `plugin_ui_calls`

**Files:** `apps/krate-demo/host/src/{plugin_session.h,plugin_session.cpp,parameter_dump.h,parameter_dump.cpp,plugin_ui_calls.h,plugin_ui_calls.cpp}`
**FR / SC:** FR-002 to FR-006, FR-030, FR-061, FR-124, DS4, DS13, DS15; plan §3.16.
**Implement.** Plan §3.16 (binding): load order (class pick → `setPluginContext(&hostApp_)` → `PlugProvider(factory,
classInfo, true)` → `initialize()` → `setComponentHandler` → `getState` → `setComponentState` → `activateBus` →
`setBusArrangements` → `setupProcessing` → `setActive(true)` → `setProcessing(true)`), every call a `setupCalls` row with
`tresult` and thread; `loadFromModule` runs `checkModulePath` first and logs no `Module::create` line on refusal;
`unload` / `recreate` publish a null dump snapshot first and `setPluginContext(nullptr)` after release; the dump with
DS13 bounds and `markStale` / re-read once (`dump_reread`); `PluginUiCalls` and `PluginComponentCalls` as the only call
sites of every controller / view / component-state method, `requireUi(name)` counting off-UI calls,
`setContentScaleFactor` counted per `ScaleOrigin`.
**Gate:** native lane (G6).

### T071 [P] — `component_handler`

**Files:** `apps/krate-demo/host/src/{component_handler.h,component_handler.cpp}`
**FR / SC:** FR-060, FR-061, PD6; plan §3.17 (binding, including the three thread rules and the counters).
**Gate:** native lane (G6).

### T072 [P] — `state_blob`, `preset_loader`

**Files:** `apps/krate-demo/host/src/{state_blob.h,state_blob.cpp,preset_loader.h,preset_loader.cpp}`
**FR / SC:** FR-062 to FR-066, FR-144, DS4; plan §3.18 (binding: base64 + SHA-256; `preset.load` refusal order and
reasons; nothing written).
**Gate:** native lane (G6).

### T073 [P] — `process_config`, `process_loop`

**Files:** `apps/krate-demo/host/src/{process_config.h,process_config.cpp,process_loop.h,process_loop.cpp}`
**FR / SC:** FR-020 to FR-029, FR-034, FR-035, FR-039, FR-054, FR-141 to FR-144, DS6, PD4 to PD8, PD18; plan §3.15
(binding: integer pacing schedule, `ProcessContext` fields, live-point folding, cursor application, note tracker,
`AudioRing` / `Mirror` / log pushes, stop steps and threads, the run state written only on the UI thread,
`scheduleMutex_`, PD18 defaults). The audio thread sets its role, runs `TestSeams::onAudioThreadStart` and
`onAudioBlock` when set, and never allocates, posts, signals or writes stdout.
**Gate:** native lane (G6).

### T074 [P] — `rpc_server`

**Files:** `apps/krate-demo/host/src/{rpc_server.h,rpc_server.cpp}`
**FR / SC:** FR-080 to FR-087, DS11, PD8, R13; plan §3.6 (binding: the non-blocking IPC loop, `ipcIdlePoll` 2 ms, the
250 ms heartbeat with `uiBusyWith`, pending replies answered on every path, EOF / framing error post the shutdown chain
to the UI thread and never run it on the IPC thread, an exception in a handler answered -32603 with `host.error`).
**Gate:** native lane (G6).

### T075 [P] — `editor_window`

**Files:** `apps/krate-demo/host/src/{editor_window.h,editor_window.cpp}`
**FR / SC:** FR-070 to FR-076, FR-150, DS9, DS12, PD11; plan §3.19 (binding: `Window::make`, `attached`, the
`SetWindowSubclass` guard for `WM_GETDPISCALEDSIZE` / `WM_DPICHANGED` with `AdjustWindowRectExForDpi` and `SetWindowPos`,
`hostClosePending_`, exactly one `editor.closed` per close, `IPlugFrame::resizeView` handling and logging, no position
anywhere). Spec B-2: keep the attached `IPlugView` in a private member and return it from the private `view()`
(nullptr when no editor is open), for `HostTestAccess::editorView`. Link `comctl32` (already in the core's `target_link_libraries`).
**Gate:** native lane (G6).

### T076 [P] — `host_methods`, `host_app`, `app_main`

**Files:** `apps/krate-demo/host/src/{host_methods.h,host_methods.cpp,host_app.h,host_app.cpp,app_main.cpp}`
**FR / SC:** FR-081, FR-083, FR-086, FR-087, FR-089, FR-148, PD9, PD20, correction 4; plan §3.20 (binding).
**Implement.** `HostMethods`: the 26 methods mapped to the modules, `params` validated by hand with JSON-pointer paths,
UI busy marked around each UI method. `HostApp`: `checkStartup` (only `--log <abs path>`, else exit 2; stdin a pipe,
else exit 2; `checkSessionDirectories()`, else exit 6; refusal = one stderr line through `WriteFile` on
`STD_ERROR_HANDLE`, nothing on stdout), `start` (thread role `ui`, dispatcher, log, server, writer, `host.ready` with
`hostVersion` `KRATE_DEMO_HOST_VERSION`, `pid`, capabilities as the first stdout line), the shutdown chain on the UI
thread, idempotent `terminate`. `app_main.cpp` only if the split needs a line there.
**Gate:** native lane (G6): every gate case of `krate_demo_host_tests` green.

### T077 [P] — `client.ts`

**Files:** `apps/krate-demo/src/host/client.ts`
**FR / SC:** FR-082, FR-086, FR-091, FR-112, DS11, PD14; plan §3.21 `client.ts` (binding: line framing, pending map,
`validateIncoming` on every line, the major check, the three DS11 watchdog rules on the injected `Clock`, per-method
timeouts of PD18, the protocol log `<workDir>/protocol.jsonl`, stderr to `<workDir>/host-stderr.txt`).
**Gate:** orchestrator lane (G6).

### T078 [P] — `adapter.ts`

**Files:** `apps/krate-demo/src/host/adapter.ts`
**FR / SC:** FR-100 to FR-112, FR-145 to FR-147, D-6; plan §3.21 `adapter.ts` (binding: the open sequence, the map
check, the baseline capture, `setParameter` routing and resolution, panic-first ends, `abort`, the outcome decision with
`endReason`, one host per session, the record on every end).
**Gate:** orchestrator lane (G6): every vitest case green.

### T079 [P] — `presentation/index.ts`

**Files:** `apps/krate-demo/src/presentation/index.ts`
**FR / SC:** FR-107, SC-021 (headless); plan §3.22 (binding: `createHostPresentationAdapter` delegating to
`HostAdapter.presentation`; `setZoomStep` close / reseed / reopen through `rewriteSeedKey`; rungs 2 to 4; no position).
**Gate:** orchestrator lane (G6).

---

## G7 — Integration (sequential)

### T080 — CI workflows, the commit-gate mirror and the roster lint (written, NOT pushed)

**Files:** `.github/workflows/demo-ci.yml`, `.github/workflows/ci.yml`, `tools/hooks/guard-ci-gates.js`,
`tools/lint-plugin-roster.js`
**FR / SC:** FR-138, FR-139, SC-033 (structure), SC-043 (CI step); plan §8 ".github/workflows", PD19, D-4, D-5;
corrections 2 and 8.

**Failing checks first.**
1. Edit `demo-ci.yml` (step 3) first, then run `node tools/lint-gate-mirrors-ci.js`: it reports the two new `node --test`
   globs as not mirrored (exit 1).
2. Delete `presentation-windows` from `ci.yml` (step 4), then run `node tools/lint-plugin-roster.js`: it reports
   `expected 4 hashFiles(...) cache keys, found 3` (`lint-plugin-roster.js:183-186`).

**Implement.**
3. `demo-ci.yml`: path filters of `push` and `pull_request` gain `'dsp/**'`, `'cmake/**'`, `'CMakeLists.txt'`,
   `'CMakePresets.json'`, `'extern/**'` (correction 2). The `contract tests` step's `node --test` line gains
   `"contracts/host-protocol/*.test.mjs" "contracts/host-session/*.test.mjs"` after the existing glob, and its notice
   text names the three suites. New steps in `orchestrator-windows` after `presentation wire tests`: `host source rules`
   (`node --test --test-reporter=tap "apps/krate-demo/host/tests/*.test.mjs"`) and `fixture isolation`
   (`node --test --test-reporter=tap "apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs"`), each with the
   existing TAP count script and one `::notice` / `::error` titled for the step (`demo-ci.yml:4`). New job
   `native-windows` (PD19), on `windows-2022` with the pin comment, `timeout-minutes: 60`, env `BUILD_TYPE: Release` and
   the four `CCACHE_*` lines of `ci.yml`'s `presentation-windows`: its steps moved verbatim from `ci.yml:1752-1833`
   (checkout with submodules, Cache FetchContent with its `cache-budget:` comment and the same key, Setup MSVC, Install
   ccache, Restore ccache, Configure ON with installs OFF), then: Build `krate_demo_host krate_demo_host_tests
   KrateDemoFixture krate_demo_fixture_tests krate_presentation_vst3 shared_tests` (tee `build-output.log`);
   `node tools/check-build-warnings.js build-output.log`; the positive bundle control (exit 1 expected); a step that
   creates `${{ runner.temp }}/host-messages`; tests through `node tools/ci-test-shard.js --os windows --bin build/bin
   --manifest build/test-manifest.txt --shard 0 --count 1 --long false --log-dir build/test-logs` with the manifest
   `krate_demo_host_tests`, `krate_demo_fixture_tests`, `shared_tests` and env `KRATE_DEMO_HOST_MESSAGE_DIR:
   ${{ runner.temp }}/host-messages`; `actions/setup-node` (the SHA `orchestrator-windows` pins, Node 24); `npm ci` in
   `apps/krate-demo`; `npm run test:host -- tests/host-real/host-gate-messages.test.ts` with the message dir;
   `npm run test:host -- tests/host-real/host-real.test.ts` with `KRATE_DEMO_HOST_EXE: build/bin/krate_demo_host.exe` and
   `KRATE_DEMO_FIXTURE_VST3: build/VST3/Release/KrateDemoFixture.vst3`; Upload shard log (`if: always()`). Each run step
   prints one `::notice` / `::error` titled for the step. No annotation message contains `node tools/lint-` or
   `node --test`.
4. `ci.yml` (D-4): delete the `presentation-windows` job and its three-line leading comment (`:1734-1833`, ending
   before `test-macos:` at :1835); delete `'apps/krate-demo/contracts/presentation/**'` and
   `'apps/krate-demo/fixture-plugin/**'` at :10-11, :23-24 and in the `shared` filter at :109-110; the comment at :763
   names "the native-windows job of demo-ci.yml". Nothing else.
5. `tools/hooks/guard-ci-gates.js` `NODE_SUITES` (:117-128): the `contracts/project` entry's `args` become
   `['--test', '--test-reporter=dot', 'contracts/project/*.test.mjs', 'contracts/host-protocol/*.test.mjs',
   'contracts/host-session/*.test.mjs']`; add `{ workflow: 'demo-ci.yml', cwd: '.', deps: [], args: ['--test',
   '--test-reporter=dot', 'apps/krate-demo/host/tests/*.test.mjs'] }` and the same for
   `'apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs'`.
6. `tools/lint-plugin-roster.js` (D-5): section 2's count check (:183-186) expects 3 keys in `ci.yml` (comment names
   Windows, Linux, macOS); a new section "2b. .github/workflows/demo-ci.yml — one FetchContent hashFiles key" expects
   exactly one `hashFiles(...)` in `demo-ci.yml` listing every plugin's `CMakeLists.txt`, with the same failure lines.
   The tool has no `--self-test`; its run on the tree is its check.

**Verify (repo root, each exit 0):** `node --check` of both tools; `node tools/lint-plugin-roster.js`;
`node tools/lint-gate-mirrors-ci.js` and `--self-test`; `node tools/lint-workflow-triggers.js` and `--self-test`;
`node tools/lint-ci-runner-pins.js`; `node tools/lint-actions-cache-budget.js`; `node --test tools/hooks/tests/hooks.test.js`;
`npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`; the same for `ci.yml`. Never push, never trigger a
workflow: their runs are lane CI.
**Gate:** tooling lane (G7).

### T081 — `lanes.md` and the PENDING-CI list

**Files:** new `specs/krate-demo-phase5/evidence/lanes.md`
**Proves:** the register of the lanes no agent runs (spec "Lanes", plan §10).

No test (a document). Phase 3's form (`specs/krate-demo-phase3/evidence/lanes.md`: a header, then one `## Lane <L>:`
section per lane as a Field / Value table: SC, why a lane, what the runner does first, exact command, what it runs,
record, pass, status). Header: task T081, date, Windows only, sources (spec "Lanes", plan §10), **the phase base** (from
`records/start.md`, used by lane T5's `--base`), and the order P5, W5, T5, then CI.
- `## Lane P5`: SC-001, SC-003 to SC-006, SC-010 to SC-014, SC-047 (Profundum halves), SC-027 (P5); first: nothing else
  running; command `node specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs`; record `records/lane-p5/`; status
  `pending: lane P5`. Note: the build of `Profundum` in the installs-OFF phase tree installs nothing (spec Review notes).
- `## Lane W5`: SC-021, SC-022, SC-025 (2), SC-028, SC-049 (preset-folder half), SC-050, SC-027 (W5); first: unlock the
  desktop, nothing else running, FFmpeg with `ddagrab` installed (not installed at the 2026-12-13 survey: the user's
  install step), lane P5 run for the current HEAD; command `node specs/krate-demo-phase5/evidence/lane-w5-window.mjs`;
  record `records/lane-w5/` and the main loop's `judgement.md`; status `pending: lane W5`.
- `## Lane T5`: SC-019; first: nothing else running, the machine idle, lane P5's record for HEAD; command
  `node specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs`; record `P5-01` in `specs/krate-demo/probes/results.md` and
  `records/lane-t5/result.json`; status `pending: lane T5`.
- `## Lane CI`: SC-033; the user opens the roadmap-wide pull request into `main`; no command; record: job log lines
  quoted in `specs/krate-demo-phase5/compliance.md`; status `pending: lane CI`.
- `## PENDING-CI`: one row per SC only the Windows CI run proves: **SC-033** — `demo-ci.yml` jobs `native-windows` and
  `orchestrator-windows` green, and `ci.yml` `build-windows` green without `presentation-windows`. State that the CI
  runs of SC-026's gate half, SC-043 and the host / fixture gate cases repeat what the native and orchestrator lanes
  already proved locally, so they are not pending on CI.
- State: no pluginval, no `gen-screenshots.js`, no voice files, no authoring trial, no recording in this phase.
**Gate:** none (specs only).

### T082 — Closing checks and the repo lints

**Files:** `apps/krate-demo/src/host/not-implemented.ts` (deleted), new
`specs/krate-demo-phase5/evidence/records/closing.md`, new
`specs/krate-demo-phase5/evidence/records/native/listing-after.json`
**Proves:** SC-025 (1) and (3), SC-026 (gate half and real sessions), SC-027 (native lane), SC-029, SC-032, SC-039,
SC-043, SC-046 / SC-047 / SC-049 native halves, SC-004 native half, SC-023 real; the repo lints.

Run from the repository root, ONE at a time, each command's output to its own log under
`F:/tmp/gate/krate-demo-phase5/closing/`; quote each log's last line and exit code in `closing.md`:
1. Delete `src/host/not-implemented.ts`; `grep -rn "notImplemented\|not-implemented" apps/krate-demo/src
   apps/krate-demo/tests` finds nothing outside `tests/helpers` comments (fix any leftover at its source). Then from
   `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npx vitest run`, `npm run test:contracts`,
   `npm run check:no-ai` (SC-029; its native rules read `apps/krate-demo/host/`, FR-135), `npm run check:plugin-names`.
2. `node --test --test-reporter=tap "apps/krate-demo/host/tests/*.test.mjs"` and
   `node --test --test-reporter=tap "apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs"` (SC-043).
3. `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja` (configure only; never a build) so
   `build/windows-ninja/compile_commands.json` holds the host TUs; confirm with
   `grep -c -E "apps[/\\\\]+krate-demo[/\\\\]+host" build/windows-ninja/compile_commands.json` > 0 (Ninja writes escaped
   backslash paths; the forward-slash literal reads 0).
4. SC-026 gate half: create `<os temp>/krate-demo-host-messages-<timestamp>`; with `KRATE_DEMO_HOST_MESSAGE_DIR` set to it,
   `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter
   '[krate-demo][host]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_host_tests` (detached,
   rule 8; the message logs exist only from this run, plan §8 "Gate lanes"); then from `apps/krate-demo`
   `npm run test:host -- tests/host-real/host-gate-messages.test.ts` with the same variable; remove the directory.
5. From `apps/krate-demo`: `npm run test:host -- tests/host-real/host-real.test.ts` with
   `KRATE_DEMO_HOST_EXE=<repo>/build/krate-demo-probes/bin/Release/krate_demo_host.exe` and
   `KRATE_DEMO_FIXTURE_VST3=<repo>/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3` (fixture only; installs
   nothing; SC-004 native, SC-023 real, SC-025 (1)(3), SC-026 real, SC-039, SC-046 / 047 / 049 native).
6. SC-027: `node specs/krate-demo-phase3/evidence/system-listing.mjs --out specs/krate-demo-phase5/evidence/records/native/listing-after.json`,
   then `--compare` with `listing-before.json` (T001): `identical` required; and no `krate-demo-session-*` directory left
   under `os.tmpdir()` (list it).
7. SC-032: `git diff --exit-code <phase base> -- tools/run-clang-tidy.sh` (empty, DS14); `node tools/affected-tests.js
   --self-test`, `node tools/tidy-changed-files.js --self-test`, `node tools/header-consumers.js --self-test`.
8. Repo lints: `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`,
   `node tools/lint-odr.js` (C++ changed), `node tools/lint-demo-plugin-names.js --self-test`,
   `node tools/lint-gate-mirrors-ci.js`. No product plugin changed (dispatch `plugins_touched` is empty): run the plugin
   lints once anyway, because they are cheap and walk `plugins/` — `node tools/lint-plugin-editor-baseline.js`,
   `node tools/lint-plugin-state-paths.js`, `node tools/lint-audio-thread-allocations.js` — each exit 0, recorded.
9. Scope check: `git status --porcelain=v1 --untracked-files=all` and `git diff --name-only <phase base>` list nothing
   outside rule 1's fence; list any offender.

A red here is fixed at its source (never by editing the check) and that step re-run once. clang-tidy and the native
build / gate of the whole phase are the workflow's closing gate after this task (rule 8's gate, `lint-odr`,
`run-clang-tidy.ps1 -Target krate-demo` on the changed files).
**Gate:** the G7 closing gate: orchestrator, native (with `lint-odr` and tidy) and tooling lanes.

---

## Defects found

- **G5 gate, fixed: C4388 in `host/tests/host_test_support.cpp`.** The FR-124 teardown CHECKs compared
  `std::uint64_t` / `std::size_t` counters with the `int` literal `0`, so Catch2 instantiated
  `BinaryExpr<uint64_t,int>`. The literals are now `0U`. The build log has no warning.
- **G5 gate, fixed: `KrateDemoHost_PipeTransportReadsLines` (exit 5, expected 2).** The G5-green row lists
  `pipe_transport_test.cpp`, and correction 4 makes that file prove the startup checks. Its last section calls
  `HostApp::checkStartup`, which was still the T002 stub returning `kExitInternal`. `checkStartup` is now implemented in
  G5 to T076's text: only `--log <abs path>`, else 2; stdin a pipe, else 2; `checkSessionDirectories()`, else 6; one
  stderr line through `WriteFile`. **T076 keeps this body** and implements the rest of `host_app.cpp`.
- **G5 gate, expected red until G6: `host-api-types.test.ts` "SC-031 runtime: an unknown semantic ID sends no
  message".** The G5-green row lists the whole file, but T039 marks this case as runtime G6: it calls `openHostSession`
  (T078). It fails with `not implemented yet (T078)`. It is not a code defect, and it is green from G6.
- **Ruled (spec B-3), fixed: `host-source-rules.test.mjs` was red on the real tree.** Its
  output is `src/mirror.cpp:91: FR-124 controller / view call outside plugin_ui_calls.cpp: setParamNormalized`, and
  every plant self-test then counts two hits. Plan §7.5's rule matches `.name(` whatever the receiver, but plan §3.14 /
  §3.16 give the `PluginUiCalls` / `PluginComponentCalls` wrappers the same method names, and their callers sit outside
  `plugin_ui_calls.cpp`. T032 and T057 both raised this conflict. The fix is either a rule that exempts a
  `PluginUiCalls` / `PluginComponentCalls` receiver, or renamed wrapper methods. Ruled by the main loop (spec B-3): the
  rule exempts a receiver declared with a wrapper type and never with a raw controller / view / component type; five new
  plants prove it (three wrapper calls no hit, a raw receiver and a name declared both ways one hit each). `node --test
  host/tests/host-source-rules.test.mjs`: 8 pass, 0 fail.
- **G7 gate, fixed: clang-tidy red on the host and fixture C++ (316 warnings, 2 clang errors).** The errors:
  `handler_test.cpp` captured the local `constexpr std::array kValues` implicitly in two lambdas, which MSVC accepts and
  clang refuses; it is now `static constexpr`. The warnings were fixed at their sites (designated initializers,
  `std::scoped_lock`, `std::cmp_*`, braced returns, static methods, const-ref parameters, `requireValue` from
  `fixture_test_optional.h` after a REQUIRE, the three host-side optional reads made checked). Two fix-it hazards were
  caught and undone by hand: readability-simplify-boolean-expr had turned the NaN-refusing `!(v >= lo && v <= hi)` tests
  (param.set value, content scale, tempo, schedule entry value) into `v < lo || v > hi`, which NaN passes (now
  `!inClosedRange(...)`), and prefer-member-initializer had moved `PacingSettingsScope::seedEpoch_` ahead of the seed
  being written (the seed is now written by the initializer of `seedFile_`). Suppressions, each with its reason: the Win32
  integer-to-pointer casts (`GWLP_USERDATA`, `LPARAM`, `DWORD_PTR`), the fixture-processor downcast after the class
  check, and two empty catch-alls in a destructor and a thread body. Tidy (`-Target krate-demo`): 62 files, 0 warnings;
  the capped build has no warning; the gate is green (66 + 42 cases).
- **Build comply, fixed (spec B-7): FR-031 reply block one too early.** The reply predicted `lastBlock + 1`; a point
  pushed between a block's fold and its publish landed one block later. Red first:
  `KrateDemoHost_SetReplyNamesTheCarryingBlock` "3 == 2". Fix: a per-set token the fold answers with its block
  (`ProcessLoop::enqueueHostLivePointForReply`, seam `TestSeams::onAfterLiveFold`). Host gate 70 cases green,
  real-host vitest 14/14, source rules 8/8, tidy 0 warnings, capped build no warning.
- **Build comply, ruled (spec B-8, B-9, B-10):** FR-029's unpaced back-pressure is the recorded exception; FR-062
  runs `loadPreset`'s steps through the PD10 wrapper; FR-027's finite tail over 10 s covers 10 s. Spec rows amended;
  no code change.
