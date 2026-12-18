# Tasks: Krate Demo Phase 9, the Capture Controller

**Spec:** `specs/krate-demo-phase9/spec.md` (DS1 to DS11, FR-001 to FR-066, SC-001 to SC-023, Clarifications of
2026-12-18). **Plan:** `specs/krate-demo-phase9/plan.md` (§1 build order G1 to G11, PD1 to PD12, §3 module design 3.1
to 3.15, §4 contracts, §6 safety, §7 test plan, §8 build integration, §10 lanes, §11 risks R1 to R10, §12 name check,
§13 decisions D-1 to D-4, §14 amendments A-1 to A-11).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 9 (:1241-1280; "Does NOT: assemble or narrate" :1278; "Needs from the
user: a real desktop session for the recorder cases" :1280); Decisions log (:46-99, binding); Cross-Cutting Constraints.
**Date:** 2026-12-18. **Branch:** `feat/krate-demo`. HEAD at writing: `3523c84b1` (only `specs/krate-demo-phase9/`
untracked). **Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15).

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time: each task creates new files or edits
  existing files that no other task of its group touches. Every shared-file edit this phase needs (`package.json`,
  `tsconfig.json`, a vitest config, the `src/capture/index.ts` barrel, the two `CMakeLists.txt` source lists, the CI
  workflow, the commit-gate hook, `lanes.md`) is made by a scaffold task (T002, T003) or by the integration group (G8),
  each in its own sequential group.
- Each task section is the executor's binding instruction: files, the failing test to write first (file, case names,
  assertions), the implementation, and the lane that verifies it. Where `plan.md` holds a signature block, a table, a
  JSON shape or a PD, the task names it and **that plan text binds the task as if copied here**. A task never changes
  an FR or an SC.
- **Canonical order: failing test → implement → zero warnings → tests pass.** The scaffolds (T002, T003) freeze every
  cross-module signature with placeholder bodies (TypeScript: `throw notImplemented('T0xx', ...args)`; C++: a body
  returning the "failed" value, never a throw across a thread). After G3 each task writes its test file first, runs it
  red (by a placeholder, a missing file or an assertion, never a type or compile error in a file it does not own), then
  implements.
- **No probe** in this phase: nothing the roadmap calls a probe, no entry in `specs/krate-demo/probes/results.md`. The
  FR-015 hard-kill question is answered by the opt-in SC-021 case (T041) and lane C9 (SC-012), as the spec says.
- **No first C++ test executable under `apps/krate-demo/`.** `krate_demo_host_tests` exists (Phase 5). The scan roots
  already hold `apps/krate-demo/host` (`tools/affected-tests.js:49`; `tools/tidy-changed-files.js:38-40`;
  `tools/header-consumers.js:41`) and `tools/run-clang-tidy.ps1:308-314`'s `krate-demo` target lists `host/src` and
  `host/tests`. No reach tool and no clang-tidy script changes (plan §8). `tools/run-clang-tidy.sh` is not touched
  (Krate Demo is Windows-only, Phase 5 DS14).
- **No file under `plugins/` changes** (plan §9). No plugin bundle is built by an agent, no pluginval, no
  `tools/gen-screenshots.js`, no XSLT. The fixture plugin is not changed.
- **No demo-file schema change**, so `apps/krate-demo/authoring/FORMAT.md` and the examples are untouched (spec
  Non-goals; plan §4.2 last paragraph). A task that finds it would need one: STOP AND SURFACE.
- Never commit, never push, never trigger CI. The main loop commits; the user pushes and opens the roadmap-wide pull
  request.

### Preconditions the main loop meets before the build stage (T001 checks them and stops if one is missing)

1. **Plan §13's four decisions are ruled and recorded** (in `spec.md` Clarifications or in `plan.md` §13 as "Ruled
   <date>: <answer>"), each as the plan recommends: D-1 DirectComposition topmost target (PD1); D-2 `child_process`
   allowed in exactly `src/capture/seams.ts` (PD11); D-3 an ambiguous title is the refusal `window_title_ambiguous`;
   D-4 the build agent may run `capture-ffmpeg.test.ts` and `capture-win32.test.ts` outside the gate. This list is
   written to those recommendations. A different ruling of D-1, D-2 or D-3 means this file must be rewritten first
   (STOP). A ruling of "no" on D-4 changes only T036, T041, T061 and T062 (their "If D-4 is no" notes).
2. **Plan §14's amendments A-1 to A-11 are in `spec.md`** (the comply step judges against the spec). T001 reads each
   named row and requires the term in brackets: A-1 FR-037 [`extractplanes`]; A-2 SC-003 [`color_space=unknown`];
   A-3 FR-032 [`removedSample`] and FR-033 [`0.2.0`]; A-4 FR-030 [`InvalidParams`]; A-5
   `specs/Krate-demo-roadmap.md` Phase 10 [`urn:krate-demo:capture-record:v1`]; A-6 FR-016 [`child_process`];
   A-7 FR-002 or FR-053 [`refusal`]; A-8 SC-010 [`rawvideo`]; A-9 FR-020 [`invalid_configuration`]; A-10 FR-053
   [`hostReason`], FR-005 [`no_take`], FR-025 [`unknown`]; A-11 FR-021 [`slateLeadMs`].

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `krate_demo_host`, `KrateDemoFixture` (built by every NATIVE lane of this phase; both install
  nothing: `apps/krate-demo/host/CMakeLists.txt:46` "No install() and no copy step"). **`test_targets`:**
  `krate_demo_host_tests`. **`plugins_touched`:** EMPTY. Profundum is built only by lane B9 (main loop).
- **Build tree:** `build/krate-demo-probes` (Phase 5 PD1, `specs/krate-demo-phase5/plan.md:53-57`). It does **not**
  exist on this machine at writing (`ls build` lists `windows-ninja` and `windows-x64-release` only). Its configure
  command is Phase 3's (`specs/krate-demo-phase3/plan.md:113-116`) plus the stale-git workaround:
  `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`.
  T003 configures it once if absent. Pass it to the workflow as `args.build_tree = { dir: 'build/krate-demo-probes',
  configure: <that command> }`. `build/windows-x64-release` is never configured or built in this phase.
- **Parallel groups:** G4, G5, G6 and G7 are `parallel=true`; their file lists are pairwise disjoint within each group
  (checked when this file was written). G1, G2, G3 and G8 are sequential.
- **One heavy job at a time inside a [P] group:** each of G4, G5 and G6 holds exactly one native task (T020, T034,
  T042). It is the group's one heavy job: it builds (capped, `-m:2 /nr:false`) and runs its own cases by name filter.
  Every other task of the group runs only light commands on its own files (rule 8).
- **Gate lanes per group** (`.claude/workflows/krate-demo-phase.js:610-617`): G2 ORCH; G3 NATIVE; G4, G5, G6 ORCH +
  NATIVE; G7 ORCH; G8 TOOLING (T060) and, as the last group, every lane the phase touched with the closing checks
  (`lint-odr`, clang-tidy on the changed files). Files under `specs/` and `apps/krate-demo/probes/` are reached by no
  gate lane, so T001, T018, T019, T051, T061 and T062 run their own checks and quote the last lines.
- **Planned stops** (each returns **blocked** naming the reason, having written nothing further): T001 (a non-clean
  tree, a missing ruling or amendment, an Ajv version other than 8.20.0, a name-check hit, an FFmpeg n9.1 source that
  contradicts PD10); any task that needs a frozen signature changed (rule 7); any task that would change the demo-file
  schema, a project kind or a file under `plugins/` (rule 1).

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change in the build stage: `apps/krate-demo/{package.json,tsconfig.json}` and new
   `apps/krate-demo/vitest.capture.config.ts` (T002 only); `apps/krate-demo/src/capture/**`;
   `apps/krate-demo/src/host/{protocol,types,adapter}.ts` (T030 only); `apps/krate-demo/contracts/host-protocol/**`
   (T010 only); `apps/krate-demo/contracts/capture/**` (T002, T011); `apps/krate-demo/tests/unit/**`;
   `apps/krate-demo/tests/helpers/{fake-host-core,fake-recorder,fake-capture-tools,capture-frames,capture-wav}.ts`;
   `apps/krate-demo/tests/capture-real/**`; `apps/krate-demo/host/CMakeLists.txt` (T003 only);
   `apps/krate-demo/host/src/{schedule.h,schedule.cpp,capacity_ledger.h,capacity_ledger.cpp,process_loop.h,process_loop.cpp,host_log.h,slate_pattern.h,slate_overlay.h,slate_overlay.cpp,editor_window.h,editor_window.cpp,host_methods.cpp,host_app.cpp}`;
   `apps/krate-demo/host/tests/{CMakeLists.txt,slate_test.cpp,slate_pattern_test.cpp,slate_drawn_test.cpp,slate_window_test.cpp,alloc_test.cpp,host_test_access.cpp,host_test_support.h}`
   and new `apps/krate-demo/host/tests/data/slate-pattern-golden.json`;
   `apps/krate-demo/probes/checks/no-input-injection.mjs` (T018 only); `.github/workflows/demo-ci.yml` and
   `tools/hooks/guard-ci-gates.js` (T060 only); `specs/krate-demo-phase9/**`. **Never:** anything under `plugins/`,
   `dsp/`, root `tests/`, `extern/`, `cmake/`, the root `CMakeLists.txt`, any other `tools/` file,
   `apps/krate-demo/{fixture-plugin,patterns,authoring}/`, `apps/krate-demo/src/{project,engine,validator,metadata,authoring,presentation,narration,assembly,cli}/`
   (SC-022 requires `src/project/kinds.ts` unchanged), `apps/krate-demo/contracts/{project,demo-file,presentation,host-session,plugin-metadata,midi-pattern,validation-report,catalog}/`,
   `eslint.config.mjs`, `vitest.config.ts`, `vitest.host.config.ts`, any `package-lock.json`, other phases' `specs/`
   folders, `specs/krate-demo/`.
2. **Never the user's real setup.** No gate case and no task step opens a real editor window, records the desktop,
   runs `ddagrab`, loads a product plugin, or reads or writes a system VST3 folder, `%PROGRAMDATA%` or the user's
   settings. Gate vitest cases write only under `useTempDir` (`apps/krate-demo/tests/helpers/temp-dir.ts:55`) and reach
   FFmpeg, ffprobe, PowerShell and the frame decoder only through the FR-016 seams; no gate case mutates
   `process.env` or `PATH` (spec SC preamble). C++ gate cases open no editor (`window_headless_test.cpp:1-5` form).
   Agent scratch under `F:/tmp/krate-demo-phase9/`, gate logs under `F:/tmp/gate/krate-demo-phase9/`.
3. **Never a lane that needs the user or the main loop.** No agent builds `Profundum` (or any bundle target), runs
   pluginval, `tools/gen-screenshots.js`, `tools/run-cpu-tests.js`, `tools/pin-perf-cores.ps1`, any hidden
   `[.][krate-demo-host-window]` case, `capture-desktop.test.ts`, or a lane script other than with `node --check`
   (and `check-no-kind-change.mjs`, which only reads git). Those are lanes B9, C9, T9 and CI (`lanes.md`, T061).
   T036 and T041 run their opt-in files only under precondition 1's D-4 ruling.
4. **No AI inside, no network in the product.** No new dependency at all (`apps/krate-demo/package.json`
   dependencies stay `ajv` only, plan §5). No `fetch`, `node:http(s)`, `node:net`, `node:tls`, `node:dgram`,
   `node:dns` in any `.ts` or `.mjs` file; no socket or HTTP header in the C++ (`tools/lint-demo-no-ai.js:66-69`);
   `RECORDER_ALLOWANCE` stays `[]` (`tools/lint-demo-no-ai.js:71`, DS8). No exported name or path under `src/` starts
   with `ingest`, `planner`, `prompt`, `llm`, `tts`, `speech`, `approval`, `approve` or `mcp`. No plugin name in
   `src/` (`npm run check:plugin-names`); plugin facts live in tests' fixtures and `lane-c9-takes.json` only.
5. **Semantic, never positional; no input.** No screen position in any schema, protocol message, record, `slate.drawn`
   or log line except the two DS9 / FR-035 allow: the FFmpeg offsets in the take log's `tool` line and the slate's
   position inside the frame (`slate_position` line). No input injection, no synthesised mouse or key message, no
   `user32` call outside `src/capture/win32-query.ts` (read-only, plan 3.6's twelve-name allow-list) and test code
   that reads (never sets) a window rectangle.
6. **Zero warnings.** `tsc` strict (`npm run typecheck`), `eslint . --max-warnings 0` (`npm run lint`); C++ through
   `node tools/check-build-warnings.js <log>` exit 0. Never a suppression without a one-line reason on the same line.
   vitest: no `.skip`, `.only`, `.todo`, `skipIf`, `runIf` in `tests/unit/`. Never a bit-exact digest over float samples.
7. **Frozen signatures.** After G2 every export named in a plan signature block (plan 3.1 to 3.12) and every export
   T002 lists is frozen; after G3 every C++ declaration T003 lists is frozen. A module's other types belong to the task
   that owns the module and freeze after its group. A task adds private helpers in its own files freely; a change to a
   frozen signature is STOP AND SURFACE (return blocked naming the signature and the reason), never an edit of another
   task's file.
8. **One heavy job at a time.** A TypeScript [P] task runs only, from `apps/krate-demo`: `npx tsc --noEmit -p
   tsconfig.json`, `npx eslint <its files> --max-warnings 0`, `npx vitest run <its test files>`, `node --test <its
   .mjs>`; from the repo root its own `node --check` / `--self-test`. Never `npm ci`, never a build, never the whole
   vitest suite (the group's gate runs it). The group's one native task builds with
   `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host krate_demo_host_tests KrateDemoFixture -- -m:2 /nr:false > <log> 2>&1`,
   runs `node tools/check-build-warnings.js <log>`, then its own cases through
   `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '<its tag or names>~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' --out F:/tmp/gate/krate-demo-phase9/<task> krate_demo_host_tests`.
   A build longer than 270 s runs detached with waits of at most 270 s (`krate-demo-phase.js` EXEC_RULES).
9. **Version checks where read.** `readCaptureRecord` refuses any `schemaVersion` but 1 by name before the schema runs
   (plan 3.11); the controller refuses a host without `capabilities.slate.version === 1` (`slate_unsupported`, plan
   3.12 step 3); the adapter checks `slate.drawn` against its schema (plan 3.13).
10. **ODR.** Before writing any new C++ class, struct or namespace, `grep -rnw "<Name>" dsp plugins apps tests` must
    show only the task's own declaration (plan §12; T001 runs the full search first).
11. **Byte-stable files.** Every new JSON file ends with one `\n`, UTF-8 without a byte order mark, LF line endings.

### Lanes (referenced by every task)

- **Orchestrator lane (ORCH)** (`krate-demo-phase.js:633-644`), from `apps/krate-demo`: `npm ci`, `npm run typecheck`,
  `npm run lint`, `npx vitest run` (the gate config collects `tests/unit/**/*.test.ts` only, `vitest.config.ts`; the
  opt-in `tests/capture-real/` and `tests/host-real/` are never collected), `npm run test:contracts`,
  `npm run check:no-ai`, `npm run check:plugin-names`.
- **Native lane (NATIVE)** (`:646-688`): consumers of modified shared files (none expected: no `dsp/`, `plugins/shared`
  or `tests/test_helpers` file changes); the capped build of `krate_demo_host krate_demo_host_tests KrateDemoFixture`
  in `build/krate-demo-probes`; `check-build-warnings.js`; `node tools/run-gate.js --share 4 --bin
  build/krate-demo-probes/bin/Release --filter '[krate-demo]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]'
  krate_demo_host_tests` (spec SC preamble; the filter keeps out `KrateDemoHost_RealtimePacingBound`,
  `apps/krate-demo/host/tests/pacing_test.cpp:269`, which is lane T9's). Last group: `node tools/lint-odr.js` and
  `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4`.
- **Tooling lane (TOOL)** (`:690-697`): `node --check` and the self-test of a changed `tools/*.js`;
  `npx --yes yaml@2.6.1 valid < <workflow>`; `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`,
  `node tools/lint-tidy-scope.js`.
- **Lanes no agent runs:** B9 (main loop: the phase build including Profundum), C9 (main loop, unattended desktop:
  SC-009, SC-011, SC-012, SC-016, SC-021 with `ddagrab`), T9 (main loop, CPU, alone: SC-015), CI (the user: SC-017).
  Registered in `specs/krate-demo-phase9/evidence/lanes.md` by T061 only (no other task edits `lanes.md`; a task whose
  work is a lane writes its script and returns "deferred to the main loop at close: run <script>").

### Corrections to the plan made in this task list (binding; no FR or SC changes, every assertion kept)

1. **Two scaffolds.** T002 makes every orchestrator shared-file edit of plan §8 and G2 (`package.json`'s capture
   contract glob and `test:capture`, `tsconfig.json`'s include, `vitest.capture.config.ts`, the final
   `src/capture/index.ts`, `interfaces.test.ts`, PD11's `source-scan.test.ts` rule) and freezes every `src/capture`
   signature. T003 makes every native shared-file edit (`host/CMakeLists.txt` sources, libraries and version 0.2.0;
   `host/tests/CMakeLists.txt`'s list) and declares PD6's types in `process_loop.h`. The plan's G2 edits of
   `demo-ci.yml` and `tools/hooks/guard-ci-gates.js` move to the integration group (T060); until then the two files
   still agree, so `tools/lint-gate-mirrors-ci.js` stays green.
2. **`src/host/index.ts` does not change.** Capture code imports the host's slate types from `src/host/types.ts`
   directly, as `src/engine/compile.ts:8-12` already imports from `src/host/` modules. Plan §1 G5's `index.ts` entry is
   dropped.
3. **`slate_test.cpp` is split for ownership.** T020 (audio side) owns `slate_test.cpp` with
   `KrateDemoHost_SlateUploadNeedsEditor`, `_SlateHoldsMayNotOverlap`, `_SlateLogBounded`, `_SlateNotCountedAsEvent`
   and `_SlatePublishedOnItsSample` (its slate-log assertions). The `slate.drawn` assertions move to T042's new
   `slate_drawn_test.cpp`: `KrateDemoHost_SlateDrawnHeadless` (the `ok: false, reason: "editor_unavailable"` half of
   plan §7.1's `_SlatePublishedOnItsSample` row, same injected batch), `KrateDemoHost_SlateNotReachedReported` and
   `KrateDemoHost_CapabilitiesAdvertiseSlate`. `KrateDemoHost_SlatePatternGolden` moves to T034's new
   `slate_pattern_test.cpp`. Every assertion of plan §7.1 is kept.
4. **`HostTestAccess::enqueueBatch` posts `prepareSlate`** for each slate entry to the bound `SlateTarget`, exactly as
   a committed upload does (PD6 "Upload"); it is the commit half of `scheduleUpload` without validation. Without it no
   injected slate is ever prepared, and `KrateDemoHost_SlateNotReachedReported` would have nothing to report.
5. **Until T042 binds the editor window, the loop has no `SlateTarget`.** T020's loop counts and drops popped slate
   signals when no target is bound (host log line `slate`, `"no target"`) and sends no `slate.drawn`; from T042 on,
   `HostApp` always binds its `EditorWindow` (`host_app.cpp:119-121`).
6. **The dropped-signal record.** PD5 says "the UI reports `signal_overflow` at run end". T020 records the `slateId`
   of each slate entry whose `tryPush` failed in a fixed `std::array<std::uint32_t, 16>` beside the slate log (count
   with release, written only while below 16) and exposes it to the UI thread after the final drain; T042's
   `runEnded` reports those ids `signal_overflow`, every other prepared, unreached id `not_reached`. No gate case forces
   a full ring (the UI drains concurrently, so a forced overflow would race); the path is covered by review and its log
   line, and the comply step names it as such.
7. **New unit test files, adding cases and replacing none:** `capture-errors.test.ts` (T002), `capture-progress.test.ts`
   (T013), `capture-configuration.test.ts` and `capture-region-math.test.ts` (T014), `capture-wav.test.ts` (T015),
   `capture-seams.test.ts` (T016), `capture-win32-query.test.ts` (T017), `capture-recorder.test.ts` (T031),
   `capture-fakes.test.ts` (T035), `capture-av-check.test.ts` (T050). Each exercises its module's own surface so its
   task is test-first without the controller.
8. **The DllImport allow-list case moves** from `source-scan.test.ts` (plan §7.2 row) to T017's new
   `tests/unit/capture-win32-imports.test.ts`, so T017 owns it and `source-scan.test.ts` is edited by T002 alone.
9. **Testability seams in `seams.ts`.** T002 adds three exports to plan 3.4's block: `createMediaProbe(run: ToolRunner,
   ffprobeExe: string, env: NodeJS.ProcessEnv): MediaProbe` (PD9's two ffprobe commands through any `ToolRunner`;
   `productionSeams.mediaProbe` calls it with the production runner), `framesFromStream(stream: Readable, size:
   { width: number; height: number }): AsyncIterable<Uint8Array>` (exact W × H chunks, a trailing partial chunk an
   error; `productionSeams.frameSource` feeds it the decode pipe), and `listOutputs` in `win32-query.ts` (plan 3.11's
   `outputs` log line). Plan 3.4's frozen names are kept.
10. **Phase 9's `lane-common.mjs` defines its own `phaseBase()`** reading `specs/krate-demo-phase9/evidence/records/
    start.md` with the Phase 5 regex (`specs/krate-demo-phase5/evidence/lane-common.mjs:47-53`), as Phase 6 did
    (`specs/krate-demo-phase6/evidence/lane-common.mjs:21-28`). Plan §10 says it re-exports Phase 5's `phaseBase`, which
    reads Phase 5's `START_RECORD` (`specs/krate-demo-phase5/evidence/lane-common.mjs:20`) and would return Phase 5's base.
11. **`host-gate-messages` runs in T042, not in every NATIVE lane.** Plan §8 puts `npm run test:host --
    tests/host-real/host-gate-messages.test.ts` in the NATIVE lane; the workflow's NATIVE lane (`krate-demo-phase.js:
    646-688`) does not set `KRATE_DEMO_HOST_MESSAGE_DIR`. T042 (the task whose cases first emit `slate.drawn` through
    the protocol) runs it once on its own cases with the directory set; CI's `native-windows` runs it on every push of
    the roadmap pull request (`demo-ci.yml:303-346`).
12. **`lanes.md` is written once, by T061.** Lane-script tasks (T019, T051) do not edit it.

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red | Green from |
|---|---|---|
| G2 | `npm run test:contracts`: the placeholder `contracts/capture/capture-record-contract.test.mjs`, one `test` failing with `not implemented yet (T011)` (T002 step 3) | G4 (T011) |
| G3 to G8 | none | |

Any other red is a real red.

---

## Dependency overview

```
G1  (seq)  T001 phase start: rulings + amendments check, phase base, tools, name check, FFmpeg n9.1 source re-read
G2  (seq)  T002 orchestrator scaffold (package.json, tsconfig, vitest.capture.config.ts, placeholder capture contract
                test, src/capture/* frozen signatures, types.ts + errors.ts complete, index.ts final,
                interfaces.test.ts, source-scan.test.ts PD11 rule, capture-errors.test.ts)
G3  (seq)  T003 native scaffold (host/CMakeLists.txt sources + libs + 0.2.0, host/tests/CMakeLists.txt list, PD6
                declarations in process_loop.h, placeholder slate_pattern.h / slate_overlay.* / four test TUs;
                configure build/krate-demo-probes if absent; one capped build)
G4  [P]    T010 host-protocol contracts            T011 capture-record contract       T012 slate.ts + golden JSON
           T013 progress.ts                         T014 configuration.ts + region.ts  T015 wav.ts + capture-wav helper
           T016 seams.ts                            T017 win32-query.ts                T018 no-input-injection.mjs
           T019 lane scripts B9 / T9 + lane-common + check-no-kind-change
           T020 NATIVE: host slate, audio side (schedule, ledger, loop, log, slate_test.cpp, alloc_test.cpp)
G5  [P]    T030 adapter + fake host slates          T031 ffmpeg-recorder.ts + fake recorder
           T032 record.ts                           T033 verify.ts + capture-frames helper (SC-001 pure, SC-002, SC-004, SC-019)
           T035 fake-capture-tools helper           T036 opt-in capture-win32.test.ts
           T034 NATIVE: slate_pattern.h + golden case
G6  [P]    T040 controller.ts + the seven controller test files   T041 opt-in capture-ffmpeg.test.ts + recorder-driver.ts
           T042 NATIVE: host slate, UI side (overlay, editor window, capabilities, slate_drawn_test, hidden window cases)
G7  [P]    T050 capture-desktop.test.ts + lane env + av-check (+ unit test) + lane-c9-takes.json
           T051 lane-c9-capture.mjs
G8  (seq)  T060 CI workflow + gate mirror (written, NOT pushed)   T061 lanes.md + PENDING-CI   T062 closing
           ── the main loop: lane B9, then C9, then T9 ── the user: lane CI ──
```

### SC → task map

| SC | Gate task(s) | Lane | SC | Gate task(s) | Lane |
|---|---|---|---|---|---|
| SC-001 | T033 (pure checks), T040 (`capture-takes.test.ts`, 19 cases) | | SC-013 | T018, T062 (+ `check:no-ai`, `check:plugin-names` in ORCH) | |
| SC-002 | T015 (reader), T033 (`capture-audio.test.ts`) | | SC-014 | T003, T020, T034, T042 (NATIVE), G8 closing tidy | |
| SC-003 | T012 (TS), T034 (C++ golden) | | SC-015 | T019 (script) | T9 |
| SC-004 | T033 | | SC-016 | T050, T051 (scripts) | C9 |
| SC-005 | T040 | | SC-017 | T060 (written) | CI |
| SC-006 | T040 | | SC-018 | T040 | |
| SC-007 | T010, T011, T030, T032 | | SC-019 | T014 (refusal), T033 (`capture-ui.test.ts`), T040 | |
| SC-008 | T020, T042 (`slate_drawn_test.cpp`) | | SC-020 | T017 (query mapping), T040 | |
| SC-009 | T042 (hidden cases, compile only) | C9 | SC-021 | T041 (opt-in, `testsrc2`) | C9 (`ddagrab`) |
| SC-010 | T041 (opt-in) | | SC-022 | T011 (`$ref`), T019 + T062 (`git diff`), T040 (`capture-paths.test.ts`) | |
| SC-011, SC-012 | T050, T051 (scripts) | C9 | SC-023 | T014, T017, T040 (`capture-region.test.ts`) | |

---

## G1 — Phase start (sequential)

### T001 — Rulings, amendments, phase base, tools, name check, FFmpeg source

**Files:** new `specs/krate-demo-phase9/evidence/records/start.md`.
**Proves:** the phase base the comply step, `lanes.md`, `lane-common.mjs`'s `phaseBase()` and
`check-no-kind-change.mjs` read (plan header :6-7); preconditions 1 and 2.

No test (a record, not code). From the repository root, before any other task:
1. **Clean tree.** `git status --porcelain=v1 --untracked-files=all` prints only lines under `specs/krate-demo-phase9/`
   (and, if the main loop has not yet committed them, `spec.md` / `plan.md` / roadmap amendment edits). Anything else:
   STOP AND SURFACE.
2. **Rulings (precondition 1).** Find each of D-1 to D-4 recorded as ruled. Missing, or D-1 / D-2 / D-3 ruled other
   than the plan's recommendation: STOP AND SURFACE naming it. Record D-4's answer (T036, T041, T061, T062 read it).
3. **Amendments (precondition 2).** For each of A-1 to A-11, open the named row and confirm its bracketed term. Any
   missing: STOP AND SURFACE naming the amendment and the row.
4. **Phase base and tools.** `git rev-parse HEAD` → the phase base (the parent of Phase 9's first build commit).
   `node --version` (v24); `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"` must print
   `8.20.0` (plan §5), else STOP. Recorded, not required: `ffmpeg -version` and `ffprobe -version` first lines (plan §5:
   `ffmpeg version 9.1-full_build-www.gyan.dev`); `powershell.exe -NoProfile -Command "$PSVersionTable.PSVersion.ToString()"`
   (5.1, plan 3.6). Whether `build/krate-demo-probes/CMakeCache.txt` exists (T003 configures the tree if not).
5. **Name check (plan §12, rule 10).** `grep -rnwE "SlatePattern|SlateOverlay|SlateTarget|SlateSignal|SlateRequest|RunClock" dsp plugins apps tests --include=*.h --include=*.hpp --include=*.cpp`
   must print nothing. From `apps/krate-demo`: `grep -rnwE "createCaptureController|CaptureRefusal|CaptureTakeFailed|readCaptureRecord|writeCaptureRecord|TakeLog|FfmpegRecording|locateTools|checkRecorder|recorderArgs|encoderArgs|recordedArgs|measureWindow|primaryOutputIndex|notificationState|measurementForLog|editorRegion|findSlate|renderSlateBgra|bgraToLimitedLuma|slateCells|crc16CcittFalse|readWav|analyseWav|resolveConfiguration|productionSeams|recorderSpawnOptions|createMediaProbe|framesFromStream" src tests`
   must print nothing. Any hit: STOP AND SURFACE.
   **Main-loop ruling 2026-12-19 (T001 block, option a):** the one known hit, `readWav` at
   `apps/krate-demo/tests/host-real/host-real.test.ts:317`, is a file-local, unexported helper of an opt-in test that
   imports nothing from `src/capture`; TypeScript modules do not share names, so it cannot clash with the exported
   `readWav` of `src/capture/wav.ts`. It is accepted and recorded in `start.md` "## Name check"; any other hit still
   stops.
6. **FFmpeg source re-read (plan PD10 task note).** Read `libavfilter/vsrc_ddagrab.c` and `libavutil/hwcontext_d3d11va.c`
   at FFmpeg tag `n9.1` (`https://raw.githubusercontent.com/FFmpeg/FFmpeg/n9.1/<path>`; if the tag does not exist,
   name the tag tried and the nearest 9.x tag read). Confirm and quote, with line numbers: (a) with no device in the
   graph, `ddagrab` creates its device through `av_hwdevice_ctx_create(..., AV_HWDEVICE_TYPE_D3D11VA, NULL, NULL, 0)`;
   (b) it takes that device's adapter (`IDXGIDevice_GetParent` for `IID_IDXGIAdapter`) and calls
   `IDXGIAdapter_EnumOutputs(adapter, output_idx, ...)`; (c) the D3D11VA NULL-device path creates the device on the
   default adapter. Any of the three contradicted: STOP AND SURFACE (T017 builds PD10 on it).
Write `start.md` with sections `## Phase base: <40-hex sha>` (the line form `phaseBase()` reads), `## Starting status`
(fenced), `## Rulings`, `## Amendments`, `## Tools`, `## Phase tree`, `## Name check` (commands and outputs),
`## FFmpeg n9.1 source` (URLs, quoted lines), `## Date`.
**Gate:** none (a `specs/` record).

---

## G2 — Orchestrator scaffold (sequential)

### T002 — Every orchestrator shared-file edit and every frozen `src/capture` signature

**Files:** `apps/krate-demo/package.json`; `apps/krate-demo/tsconfig.json`; new `apps/krate-demo/vitest.capture.config.ts`;
new `apps/krate-demo/contracts/capture/capture-record-contract.test.mjs` (placeholder);
`apps/krate-demo/src/capture/index.ts`;
new `apps/krate-demo/src/capture/{types,errors,configuration,progress,region,slate,wav,verify,record,seams,ffmpeg-recorder,win32-query,controller}.ts`;
`apps/krate-demo/tests/unit/{interfaces,source-scan}.test.ts`; new `apps/krate-demo/tests/unit/capture-errors.test.ts`.
**Proves:** FR-001's interface (plan 3.1); PD11 / D-2's rule; keeps every Phase 4 to 8 case green while freezing the
signatures G4 to G6 implement.

**Failing tests first:**
- `tests/unit/interfaces.test.ts`: `MARKER_ONLY` (`:43-45`) also excludes `capture`; the phrase exemption (`:78`) also
  exempts `capture`; the pin `:92` becomes `expectTypeOf<keyof CaptureController>().toEqualTypeOf<'component' |
  'preflight' | 'start' | 'finish' | 'abort' | 'status' | 'onEvent'>()`; the pin `:101` (`{ readonly component:
  'capture' }`) is removed (the interface is no longer marker-only), `:93` unchanged (plan 3.1 last paragraph).
- `tests/unit/source-scan.test.ts`: the case `child_process is allowed only under src/host/` (`:202`) is renamed
  `child_process is allowed only under src/host/ and in src/capture/seams.ts` and gains:
  `startsProcessesAt('capture/seams.ts', spawnImport)` is `false`; `startsProcessesAt('capture/controller.ts',
  spawnImport)`, `('capture/ffmpeg-recorder.ts', ...)` and `('capture/win32-query.ts', ...)` are `true`;
  `startsProcessesAt('capture/seams.ts', workerImport)` is `true` (PD11: `worker_threads` stays forbidden everywhere).
- New `tests/unit/capture-errors.test.ts` (`describe('PD4 capture errors')`): `new CaptureRefusal('no_take', 'm')` has
  `name_ === 'no_take'`, `message === 'm'`, is an `Error`; each of the six refusal names of plan 3.2 is accepted (type
  level: `expectTypeOf<CaptureRefusal['name_']>()` equals the six-name union); `new CaptureTakeFailed(record)` keeps
  `record` by identity and its message names `record.category`.
Run `npx vitest run tests/unit/interfaces.test.ts tests/unit/source-scan.test.ts tests/unit/capture-errors.test.ts`:
red on the interface pins, the new rule cases and the missing `errors.ts`.

**Implementation:**
1. `package.json`: `test:contracts` (`:13`) gains ` \"contracts/capture/*.test.mjs\"` at its end; new script
   `"test:capture": "vitest run --config vitest.capture.config.ts"` after `test:host` (`:14`). Nothing else (rule 4).
2. `tsconfig.json` `include` (`:21`) gains `"vitest.capture.config.ts"`. New `vitest.capture.config.ts` in the form of
   `vitest.host.config.ts`: `include: ["tests/capture-real/**/*.test.ts"]`, `environment: "node"`,
   `testTimeout: 300_000`, a header comment naming plan §7.3 and "opt-in: never collected by the gate".
3. Placeholder `contracts/capture/capture-record-contract.test.mjs`: `node:test`, one `test('capture-record contract
   (T011)', () => { throw new Error('not implemented yet (T011)'); })` (expected red, table above; keeps
   `tests/unit/contract-globs.test.ts`'s "every glob matches a file" green).
4. `src/capture/types.ts` and `src/capture/errors.ts` **complete**, per plan 3.2: every type of the block, plus
   `CaptureRecord` written member by member from plan §4.1 (each `$defs` entry its own exported interface; `null`
   members as `| null`). `errors.ts` adds an unexported-from-the-barrel helper `notImplemented(task: string,
   ...args: unknown[]): Error` (message `not implemented yet (<task>)`) for the placeholders; T062 removes it.
5. Every other `src/capture/*.ts` holds **exactly** the exports of its plan block (3.3 `resolveConfiguration`,
   `ResolvedConfiguration`, `settleTooShort`, `FIXED_BARS`; 3.4 block plus correction 9's `createMediaProbe` and
   `framesFromStream` and `StreamFacts` with PD9's members; 3.5 block plus `RecordedArg`; 3.6 block plus correction 9's
   `listOutputs(run, env): Promise<readonly { index: number; deviceName: string; width: number; height: number;
   primary: boolean }[]>`; 3.7 `editorRegion`, `sameRectangle`; 3.8 block; 3.9 `readWav`, `analyseWav` with
   `WavData` / `WavAnalysis` as placeholder interfaces T015 completes; 3.10 block with `TakeFacts` / `UiPass` as
   placeholder interfaces T033 completes; 3.11 `writeCaptureRecord`, `readCaptureRecord`, `TakeLog`,
   `CAPTURE_RECORD_SCHEMA_ID = 'urn:krate-demo:capture-record:v1'`; progress `ProgressReport` (numeric `frame`, `fps`,
   `dupFrames`, `dropFrames`, `outTimeUs`, `speed: string | null`, `progress: 'continue' | 'end'`) and
   `createProgressParser(onReport): { push(chunk: string): void; end(): void }` (the probe's form,
   `probes/capture/ffmpeg-progress.mjs:25`); 3.12 `createCaptureController`). Bodies `throw notImplemented('T0xx',
   ...args)` naming the owning task (T012 slate, T013 progress, T014 configuration and region, T015 wav, T016 seams,
   T017 win32-query, T031 ffmpeg-recorder, T032 record, T033 verify, T040 controller). `seams.ts` does **not** import
   `node:child_process` yet (T016 does). `productionSeams` is an object whose members throw.
6. `src/capture/index.ts` is plan 3.1's block verbatim (doc comment, interface, the three value exports, the two type
   export lines). Its doc comment no longer says "defines its operations".
**Gate (ORCH):** typecheck and lint green; the three test files green; `npm run test:contracts` red only by the
placeholder (expected).

---

## G3 — Native scaffold (sequential)

### T003 — CMake lists, version, PD6 declarations, compiling placeholders

**Files:** `apps/krate-demo/host/CMakeLists.txt`; `apps/krate-demo/host/tests/CMakeLists.txt`;
`apps/krate-demo/host/src/{process_loop.h,process_loop.cpp}`;
new `apps/krate-demo/host/src/{slate_pattern.h,slate_overlay.h,slate_overlay.cpp}`;
new `apps/krate-demo/host/tests/{slate_test.cpp,slate_pattern_test.cpp,slate_drawn_test.cpp,slate_window_test.cpp}`.
**Proves:** the build integration of plan §8 "CMake" and §3.14's CMake row; freezes PD6's interface for T020 and T042.

No new test case (the four new TUs are created empty of cases; their owners write the cases test-first). From the repo
root:
1. Re-run rule 10's search for the six names (T001 step 5); any hit: STOP.
2. If `build/krate-demo-probes/CMakeCache.txt` is absent, configure once with the dispatch command above (detached if
   it may exceed 270 s). Then require the cache lines `KRATE_PRESENTATION_API:BOOL=ON`, `VSTWORK_BUILD_TESTS:BOOL=ON`,
   `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF`, `VSTWORK_INSTALL_PRESETS:BOOL=OFF` (Phase 5 `records/start.md` "Phase tree");
   any other value: STOP AND SURFACE (a build could install).
3. `host/CMakeLists.txt`: `src/slate_overlay.cpp` appended to `krate_demo_host_core`'s enumerated list (`:28-33`);
   `target_link_libraries(krate_demo_host_core PUBLIC ...)` (`:36`) gains `d3d11 dxgi dcomp dwmapi` with the comment
   "PD1: the slate overlay (DirectComposition, DwmFlush)"; `KRATE_DEMO_HOST_VERSION="0.2.0"` (`:37`; PD3, FR-033).
4. `host/tests/CMakeLists.txt`: `slate_test.cpp`, `slate_pattern_test.cpp`, `slate_drawn_test.cpp`,
   `slate_window_test.cpp` added to the enumerated list (`:7-43`, before the fixture TUs).
5. `process_loop.h`: plan PD6's code block verbatim (`SlateSignal`, `SlateRequest`, `RunClock`, `SlateTarget`) in
   `namespace Krate::DemoHost`, and `void bindSlateTarget(SlateTarget* target) noexcept;` (UI thread, before any run)
   with a private `SlateTarget* slateTarget_ = nullptr;`. `process_loop.cpp`: `bindSlateTarget` stores the pointer;
   nothing reads it yet (T020).
6. Placeholders, each with a header comment naming its owner: `slate_pattern.h` declares plan 3.14's
   `Krate::DemoHost::SlatePattern` surface (`kColumns = 16`, `kRows = 10`, `kMinCellPx = 8`, `kFormatMarker = 0xA5`,
   and `crc16`, `cells`, `columnSpan`, `rowSpan`, `renderBgra`, `decodeLuma` as `inline` functions whose bodies return
   the empty or failed value; T034); `slate_overlay.h/.cpp` declare plan 3.14's `SlateOverlay` with bodies returning
   `false` / `std::nullopt` / `S_OK` (T042), parameters `[[maybe_unused]]`; each test TU includes
   `<catch2/catch_test_macros.hpp>` and holds no case yet (owners: `slate_test.cpp` T020, `slate_pattern_test.cpp`
   T034, `slate_drawn_test.cpp` and `slate_window_test.cpp` T042).
7. Build per rule 8 (detached; the first build of a fresh tree is long), `node tools/check-build-warnings.js <log>`
   exit 0. No gate run of its own (the group's gate runs it; it reaches no new case).
**Gate (NATIVE).**

---

## G4 — Foundations (parallel)

### T010 [P] — Host-protocol contracts: the `slate` entry, `slate.drawn`, the capability

**Files:** `apps/krate-demo/contracts/host-protocol/{schedule-upload.schema.json,host-capabilities.schema.json,host-ready.schema.json,host-protocol.lock.json,host-protocol-contract.test.mjs}`;
new `apps/krate-demo/contracts/host-protocol/slate-drawn.schema.json`; new fixtures
`fixtures/valid/schedule-upload/slate.json`, `fixtures/valid/slate-drawn/{ok,editor-closed}.json`,
`fixtures/valid/host-capabilities/{with-slate,without-slate}.json`,
`fixtures/invalid/schedule-upload/slate-{hold-zero,token-negative,extra-member}.json`,
`fixtures/invalid/slate-drawn/{ok-with-reason,position-member}.json` (all under `contracts/host-protocol/`).
**Proves:** SC-007's protocol half, FR-061, FR-030's wire form, FR-032 / FR-033 (A-3).

**Failing test first:** in `host-protocol-contract.test.mjs`, `PD3_NOTIFICATIONS` (`:43-46`) gains `'slate.drawn'` at
its end and the lock case title (`:168`) becomes "26 methods and 10 notifications". Add the fixtures (the test walks
`fixtures/{valid,invalid}/<stem>/` per schema; read its fixture loop first and follow it). Run `node --test
contracts/host-protocol/host-protocol-contract.test.mjs` from `apps/krate-demo`: red (no `slate-drawn.schema.json`,
lock mismatch, the new fixtures not accepted / rejected).

**Implementation:** plan §4.2 exactly: `schedule-upload.schema.json`'s `entries.items.oneOf` gains `slateEntry`
(`sample` sampleCount, `kind` const `slate`, `slateId` 1..4294967295, `token` 0..4294967295, `holdMs` 100..5000,
closed) and its `$comment` names the slate; new `slate-drawn.schema.json` with PD3's params (closed; `drawnSample` /
`removedSample` sampleCount or null; `reason` enum `editor_closed`, `editor_unavailable`, `not_reached`,
`signal_overflow`, `compositor_failed` or null; `ok: true` ⇒ `reason` null and `drawnSample` non-null); both
capabilities schemas gain the optional `slate { version: const 1 }` (closed, not in `required`; `host-ready.schema.json`
has its own `$defs.capabilities`, `:15`, so both files change); the lock's `notifications` gains `"slate.drawn"`
(`methods` unchanged, 26). No `x`, `y`, `left`, `top`, `right`, `bottom`, `rect` or `position` anywhere (the `:48`
rule covers the new file; `invalid/slate-drawn/position-member.json` proves the closure).
**Gate (ORCH).** Also run `npx vitest run tests/unit/host-profile.test.ts` (it reads `host-capabilities.schema.json`,
`tests/unit/host-profile.test.ts:9`) and quote it.

### T011 [P] — The capture-record contract

**Files:** `apps/krate-demo/contracts/capture/capture-record-contract.test.mjs` (replaces the placeholder); new
`apps/krate-demo/contracts/capture/capture-record.schema.json`; new
`apps/krate-demo/contracts/capture/fixtures/valid/{completed,failed-host,failed-before-start}.json`,
`fixtures/invalid/{missing-outcome,offset-member,args-offset_x,schema-version-2,extra-member,unknown-category}.json`,
`fixtures/stub-parent.schema.json`.
**Proves:** SC-007's record half, SC-022's `$ref` clause, FR-060, DS9.

**Failing test first:** `capture-record-contract.test.mjs` (`node:test`, Ajv 2020 strict from `contracts/node_modules`,
as `contracts/host-protocol/host-protocol-contract.test.mjs` loads it): each valid fixture accepted; each invalid one
rejected at its expected instance path (`/outcome` missing; the offset member's path; `/recorder/args/<i>`;
`/schemaVersion`; the extra member's path; `/category`); `completed.json` validates through `stub-parent.schema.json`
(its `capture` member is `{ "$ref": "urn:krate-demo:capture-record:v1" }`); the property-name walk over every `$defs`
entry refuses `x`, `y`, `left`, `top`, `right`, `bottom`, `rect`, `position`, `offset_x`, `offset_y`, `offsetX`,
`offsetY`; a schema without a `format` keyword. Red: no schema file.

**Implementation:** plan §4.1 exactly (top level, every `$defs` entry closed, the `args` item `oneOf` with the pattern
`^(?!.*offset_[xy])(?!.*ddagrab=).*$`, the per-check `measured` / `bar` `if`/`then` table, `category` = FR-053's 27
names, `notificationState` enum). The fixtures carry realistic values (a 600 × 400 take at 60 fps, 48 kHz).
**Gate (ORCH):** `npm run test:contracts` is green from this task on (the expected red of G2 ends).

### T012 [P] — `slate.ts`: the pattern, the finder, the golden file

**Files:** `apps/krate-demo/src/capture/slate.ts`; new `apps/krate-demo/tests/unit/capture-slate.test.ts`; new
`apps/krate-demo/host/tests/data/slate-pattern-golden.json`.
**Proves:** SC-003 (TypeScript half), PD2, PD7.

**Failing tests first** (`capture-slate.test.ts`, plan §7.2 row `capture-slate.test.ts`, binding), plus:
- `crc16CcittFalse(bytes of "123456789")` equals `0x29B1` (the CRC-16/CCITT-FALSE check value) and of the token's four
  big-endian bytes for the five golden tokens;
- `slateCells(t)`: 160 entries; the 48 ring cells white iff (r + c) odd; every Manchester pair differs; the decoded
  marker byte is `0xA5`;
- golden: `slateCells` of 0, 1, 0xFFFFFFFF, 0x12345678, 0xA5A5A5A5 equals `host/tests/data/slate-pattern-golden.json`;
- `bgraToLimitedLuma` maps black to 16, white to 235, `#808080` to 126 (PD2's measured values);
- the 1 000-token sample (a seeded PRNG written in the test) decodes back at the five zoom-step sizes of a 960 × 600
  editor (960 × 600, 1200 × 750, 1440 × 900, 1680 × 1050, 1920 × 1200; `plugins/shared/src/ui/editor_zoom.h:28`) after
  `renderSlateBgra` → `bgraToLimitedLuma`, and 100 of them at 600 × 400 with a full-frame hit at (0, 0), size
  600 × 400; one `it` per size (`it.each`). If a size's case reads above 60 % of the 30 s `testTimeout` on the dev box,
  split it into 250-token slices; never reduce the count;
- location / classification cases of the row (full frame at (0, 0); shifted or smaller pre-roll ⇒ `window_moved`;
  another size ⇒ `window_resized`; post-roll 10 px right, clipped ⇒ `window_moved`; another size ⇒ `window_resized`),
  through `findSlate(..., 'locate')` and a small exported `classifySlate(pre, post, width, height)` in `slate.ts`.
Red: placeholders throw.

**Implementation:** plan 3.8 and PD2 / PD7 exactly (16 × 10 grid with ⌊c·W/16⌋ spans; inner-half cell means; threshold
126; purity 0.98 over whole cells; step 2's profile fit; the ring and data rules; error check = ring + Manchester +
marker + CRC). Then write the golden file from `slateCells` (`{ "format": 1, "tokens": [ { "token": <n>, "cells":
[160 × 0/1] } ] }`, row-major, rule 11) and confirm the golden case passes. The C++ encoder (T034) must match it
independently.
**Gate (ORCH).**

### T013 [P] — `progress.ts`

**Files:** `apps/krate-demo/src/capture/progress.ts`; new `apps/krate-demo/tests/unit/capture-progress.test.ts`.
**Proves:** FR-012 / FR-013's report parsing (plan 3.5 "Progress").

**Failing tests first:** a two-report chunk stream split mid-line yields two `ProgressReport`s with the numeric keys
(`frame`, `fps`, `dup_frames` → `dupFrames`, `drop_frames` → `dropFrames`, `out_time_us` → `outTimeUs`), `speed` kept
as text (`N/A` → `null`), `progress=continue` then `progress=end`; unknown keys ignored; a report is emitted only at its
`progress=` line; `end()` with a partial report emits nothing. Use the key set of
`probes/capture/ffmpeg-progress.mjs:11-58` and one real report text copied from
`specs/krate-demo/probes/results.md` P1-15 if it quotes one (else a hand-written one in FFmpeg's `key=value` form).
**Implementation:** the TypeScript rewrite of the probe's parser (`createProgressParser`).
**Gate (ORCH).**

### T014 [P] — `configuration.ts` and `region.ts`

**Files:** `apps/krate-demo/src/capture/{configuration,region}.ts`; new
`apps/krate-demo/tests/unit/{capture-configuration,capture-region-math}.test.ts`.
**Proves:** FR-020, FR-022, FR-026's arithmetic, A-9, SC-019's configuration clause and SC-023's refusal clause at unit
level.

**Failing tests first:**
- `capture-configuration.test.ts`: defaults equal plan 3.3's list; `frameRate` 23 / 61 / 30.5 refused; `contentScale`
  0.4 / 4.1 refused; `holdMs` 99 / 5001 refused; `videoSize` odd, below 128 × 80, missing or non-integer refused; each
  of `regionMode`, `margin`, `outputIdx` and every fixed bar name (`maxDropRatio`, ..., `purity`) refused
  `invalid_configuration` with the member named in the message (A-9); `settleTooShort` false at 500 ms / 60 fps (30
  frames) and true at 250 ms / 60 fps (15 frames, SC-019); `FIXED_BARS` equals plan 3.3's fixed bars.
- `capture-region-math.test.ts`: `editorRegion` of a measurement not found ⇒ `window_closed`; `onPrimary` false or
  `dxgiPrimaryOutput` null ⇒ `window_off_output`; a client 961 × 601 at (100, 50) on a primary at (0, 0) ⇒ offsets
  (100, 50), size 960 × 600 (rounded down to even); a primary whose `left` is −1920 gives offsets relative to it;
  `sameRectangle` true for equal, false for a 1-px move or resize.
**Implementation:** plan 3.3 and 3.7.
**Gate (ORCH).**

### T015 [P] — `wav.ts` and the synthetic WAV helper

**Files:** `apps/krate-demo/src/capture/wav.ts`; new `apps/krate-demo/tests/helpers/capture-wav.ts`; new
`apps/krate-demo/tests/unit/capture-wav.test.ts`.
**Proves:** the reader and analysis behind FR-042 and FR-046 (the categories are asserted by T033's
`capture-audio.test.ts`).

**Failing tests first:** `capture-wav.ts` writes float32 interleaved RIFF/WAVE files (format tag 3, as
`apps/krate-demo/host/src/wav_writer.h:1-3`) from per-channel generators (sine at a given dBFS RMS, silence, a NaN at
a sample, a peak value) into a `useTempDir` path, and a truncated variant (header frame count larger than the data).
`capture-wav.test.ts`: `readWav` returns frames, rate, channels for a written file; refuses PCM16 (format tag 1), a
truncated file, a missing file, each with a reason; `analyseWav` reports per-channel peak, whole-file RMS dBFS within
0.01 dB of the generator, `finite: false` with a NaN, the 50 ms windows of plan 3.9 (tiled from each interval's start,
only wholly-inside windows; content windows tiled from the content start) with each window's RMS.
**Implementation:** plan 3.9. Complete the `WavData` / `WavAnalysis` interfaces (frozen after G4).
**Gate (ORCH).**

### T016 [P] — `seams.ts`: the production defaults

**Files:** `apps/krate-demo/src/capture/seams.ts`; new `apps/krate-demo/tests/unit/capture-seams.test.ts`.
**Proves:** FR-011's spawn form, FR-015 (1)'s "never detached", FR-016, PD9's parsing, PD11.

**Failing tests first:** `recorderSpawnOptions(env)` has exactly the keys `stdio`, `windowsHide`, `env` with
`stdio: ['pipe', 'pipe', 'pipe']`, `windowsHide: true`, and the given `env` by identity (no `shell`, no `detached`);
`createMediaProbe` over a fake `ToolRunner` that returns PD9's measured JSON (`codec_name` `h264`, `pix_fmt` `yuv444p`,
`avg_frame_rate` `60/1`, `nb_read_frames` `"12"`, `format.duration`) yields `StreamFacts` with `nbReadFrames: 12`, and
`frameTimesMs` maps `best_effort_timestamp_time` `0.017000` to 17; it passes PD9's exact argument arrays (asserted);
a non-zero status or unparsable JSON rejects naming the file; `framesFromStream` over `Readable.from` chunks of odd
sizes yields exact W × H frames and rejects on a trailing partial chunk; the source-scan rule (T002) stays green with
`seams.ts` importing `node:child_process`.
**Implementation:** plan 3.4 (`spawn` with `recorderSpawnOptions`, the `'error'`-without-`'exit'` guard of
`src/host/launcher.ts:28-45`; `execFile` with `{ env, timeout, windowsHide: true, encoding: 'utf8', maxBuffer: 64 MiB }`;
PD9's decode command for `frameSource`; `token` from `crypto.randomInt(0, 2 ** 32)`), with the timeouts of plan §6
item 4 (60 s ffprobe, 600 s decode, 30 s PowerShell is T017's).
**Gate (ORCH).**

### T017 [P] — `win32-query.ts`: read-only window, monitor, DXGI and notification queries

**Files:** `apps/krate-demo/src/capture/win32-query.ts`; new
`apps/krate-demo/tests/unit/{capture-win32-imports,capture-win32-query}.test.ts`.
**Proves:** FR-023, FR-025, FR-026, FR-063's production route, PD10, SC-020's state mapping, correction 8.

**Failing tests first:**
- `capture-win32-imports.test.ts` (plan 3.6 allow-list, moved here): collect every function declared after a
  `DllImport` attribute in `src/capture/win32-query.ts` (its `EntryPoint` when given, else the `extern` method name);
  the set equals exactly `EnumWindows`, `GetWindowTextW`, `FindWindowW`, `GetClientRect`, `ClientToScreen`,
  `MonitorFromWindow`, `MonitorFromPoint`, `GetMonitorInfoW`, `GetDpiForWindow`, `SetThreadDpiAwarenessContext`,
  `CreateDXGIFactory1`, `SHQueryUserNotificationState`; a planted copy of the file text with one more import
  (`SetWindowPos`) is caught by the same collector; the embedded C# holds no `$"`, `?.`, `=>` member body or `nameof(`
  (C# 5, plan 3.6).
- `capture-win32-query.test.ts`, over a fake `ToolRunner` returning the scripts' JSON: `measureWindow` maps a found
  window (client rectangle, primary rectangle, `onPrimary`, `dxgiPrimaryOutput`, `dpi`, `matches`); passes the title
  only in the environment (not in the arguments; asserted), with `-NoProfile -NonInteractive -ExecutionPolicy Bypass
  -EncodedCommand`; a failing or timed-out query gives `found: false`; `notificationState` maps 1 to 7 to the seven
  `QUNS_*` names and a failure, a timeout or 0 / 8 to `unknown`; `primaryOutputIndex` returns the index or `null`;
  `measurementForLog` has no `x`, `y`, `left`, `top`, `right`, `bottom` member (sizes, `matches`, `dpi`,
  `onPrimary`, `dxgiPrimaryOutput` only); `listOutputs` maps index, device name, size, primary flag and no position.
**Implementation:** plan 3.6 and PD10 (T001's FFmpeg reading confirms the adapter rule). One Windows PowerShell 5.1
script per query (`powershell.exe`, as `probes/capture/window-rect.mjs:13-49, 72-83`), the thread set to
`DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2`, the COM interfaces of PD10 declared in vtable order from
`C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared/dxgi.h` (re-open the cited lines), the output one
JSON object on stdout, timeout 30 s. Every call through the injected `ToolRunner` (FR-016). No call that moves, sizes,
shows, focuses or sends (rule 5). The real scripts are compiled and run only by T036 (opt-in).
**Gate (ORCH).**

### T018 [P] — The input-injection check covers the new code

**Files:** `apps/krate-demo/probes/checks/no-input-injection.mjs`.
**Proves:** SC-013's input half, FR-063, plan 3.15.

**Failing check first:** run `node apps/krate-demo/probes/checks/no-input-injection.mjs` on the tree **before** any edit
and quote its last line (any hit is a finding: STOP AND SURFACE, never a new exemption). Then add the `ROOT_CASES`
entries of plan 3.15 (a caught `.ts` case under `apps/krate-demo/src`, a `.ts` case under
`apps/krate-demo/tests/capture-real`, a `.cpp` case under `apps/krate-demo/host/tests`, an `.mjs` case under
`specs/krate-demo-phase9/evidence`, and a caught `SendInput(` case inside `apps/krate-demo/src/capture/win32-query.ts`),
fixture texts joined from fragments so the file does not match itself (`:5-6`). `--self-test` red (the roots are not
scanned yet).
**Implementation:** plan 3.15: `ROOTS` (`:15-23`) gains the four roots; `langOf` (`:60`) classes `.ts` as `js`;
`EXEMPTIONS` (`:55-57`) gains `{ relPath: 'apps/krate-demo/src/capture/win32-query.ts', pattern: 'node-user32-ffi' }`;
a root that does not exist yet scans as empty (confirm `lib/scan.mjs`'s behaviour; if it throws, the root is skipped
when absent, with a comment).
**Check (no gate lane reaches `probes/`):** `node --check` on the file; `--self-test` passes; the tree run exits 0;
quote all three last lines. T062 re-runs the tree scan once every file exists.

### T019 [P] — Lane scripts B9 and T9, `lane-common.mjs`, `check-no-kind-change.mjs`

**Files:** new `specs/krate-demo-phase9/evidence/{lane-common.mjs,lane-b9-build.mjs,lane-t9-cpu.mjs,check-no-kind-change.mjs}`.
**Proves:** the scripts of lanes B9 and T9 (SC-015 by lane T9); SC-022's `git diff` clause (plan §8).

No code test (lane scripts are never run by an agent, rule 3). Write, Node built-ins only, no stdin, no socket:
- `lane-common.mjs`: re-exports `busyMachine`, `requireTool`, `sha256File`, `writeJson`, `headCommit`, `listing`,
  `compareListings`, `checkInstallsOff`, `runCaseByName`, `PHASE_TREE` from
  `../../krate-demo-phase5/evidence/lane-common.mjs` (`:13-17, 28-79, 339`); defines `REPO_ROOT`, `RECORDS_DIR =
  'specs/krate-demo-phase9/evidence/records'` and its own `phaseBase()` (correction 10), and `requireLaneB9ForHead()`
  (reads `records/lane-b9/result.json`, requires its `head` equal to `headCommit()` and each recorded SHA-256 equal to
  the file on disk, else throws naming the mismatch).
- `lane-b9-build.mjs`: spec Lanes row B9 / plan §10 row B9: `busyMachine()` null; CMake answers; `checkInstallsOff` on
  `build/krate-demo-probes/CMakeCache.txt` (else exit 2); one capped build `--target Profundum krate_demo_host
  krate_demo_host_tests KrateDemoFixture -- -m:2 /nr:false` to `records/lane-b9/build.log`;
  `node tools/check-build-warnings.js <log>` exit 0; `result.json` with HEAD, the phase base and the SHA-256 of
  `bin/Release/krate_demo_host.exe`, `bin/Release/krate_demo_host_tests.exe`, the fixture binary and the
  `Profundum.vst3` binary in the phase tree (find each path in the tree after the build; name a missing one). Last line
  `lane-b9-build: PASS <n>/<n> checks` or `FAIL ...`.
- `lane-t9-cpu.mjs`: spec SC-015's command sequence exactly (`--check` first, one capped rebuild of
  `krate_demo_host_tests` on STALE / NOT BUILT then `--check` again, a second failure ends the lane; the run without
  `--check`, alone; the `SKIP krate_demo_host_tests (no timing case affected` fallback through
  `tools/pin-perf-cores.ps1 -Exe build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe -InputFile <file naming
  KrateDemoHost_RealtimePacingBound>`; fails unless that case ran and passed), modelled on
  `specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs`; precondition `requireLaneB9ForHead()`; record `records/lane-t9/`.
- `check-no-kind-change.mjs`: plan §8 SC-022 bullet exactly (exit 1 naming a hit of `apps/krate-demo/src/project/kinds.ts`
  or `apps/krate-demo/contracts/project/**`, 0 on none, 2 naming the cause when `start.md` or the commit is missing).
**Check:** `node --check` on all four; run `node specs/krate-demo-phase9/evidence/check-no-kind-change.mjs` (exit 0
expected; it reads only git) and quote it. Do not edit `lanes.md` (T061). **Notes:** "deferred to the main loop at
close: run `node specs/krate-demo-phase9/evidence/lane-b9-build.mjs` (lane B9), later `lane-t9-cpu.mjs` (lane T9)".

### T020 [P] — NATIVE: the host slate, audio side

**Files:** `apps/krate-demo/host/src/{schedule.h,schedule.cpp,capacity_ledger.h,capacity_ledger.cpp,process_loop.h,process_loop.cpp,host_log.h}`;
`apps/krate-demo/host/tests/{slate_test.cpp,alloc_test.cpp,host_test_access.cpp,host_test_support.h}`.
**Proves:** SC-008 (the refusals, the slate log, the alloc case), FR-030, FR-031's audio half, PD3's refusals, PD5,
corrections 4 to 6.

**Failing tests first** (`slate_test.cpp`, tags `[krate-demo][host][schedule]`, plan §7.1 rows binding, as split by
correction 3): `KrateDemoHost_SlateUploadNeedsEditor`, `KrateDemoHost_SlateHoldsMayNotOverlap`,
`KrateDemoHost_SlateLogBounded`, `KrateDemoHost_SlateNotCountedAsEvent`, `KrateDemoHost_SlatePublishedOnItsSample`
(its slate-log assertions: one signal with `appliedSample == scheduledSample`, unpaced and realtime 2 s runs). And
`alloc_test.cpp`'s `KrateDemoHost_AudioThreadAllocatesNothing` extended per plan §7.1's alloc row (4 slates through
`HostTestAccess::enqueueBatch` before the run, `kSlates = 4`, non-vacuity `CHECK(HostTestAccess::slateLog(app).size()
== kSlates)` beside `:159-163`; the protocol upload `:144-145` unchanged). `HostTestAccess` (`host_test_support.h:42`)
declares `enqueueBatch(HostApp&, std::unique_ptr<ScheduleBatch>)` (correction 4), `slateLog(HostApp&) ->
std::vector<SlateSignal>`, `slateLogOverflow(HostApp&) -> std::uint32_t`, defined in `host_test_access.cpp` (read
after the run stopped). Build per rule 8: red (missing behaviour), never a compile error outside these files.

**Implementation:** plan 3.14's rows for `schedule.h`, `schedule.cpp`, `capacity_ledger.{h,cpp}`, `process_loop.{h,cpp}`
(everything but the `SlateTarget` implementation) and `host_log.h` (`kAudioLogApplySlate = 8`, "apply_slate", its row
in the header comment `:29-49`); PD3's refusal names and paths; PD5 (ring capacity 16 allocated in `allocate()`, the
bounded slate log, `slateLogOverflow`, the dropped-id array of correction 6, `runT0Ns_` stored right after `t0`
`process_loop.cpp:1659`); PD6's loop-side calls: `scheduleUpload` fills `editorOpen` from
`slateTarget_ != nullptr && slateTarget_->acceptsSlates()` and `sampleRate`, and posts `prepareSlate` per slate after a
commit; `drainOnUi` (`:916-966`) pops the ring and calls `slateReached(signal, clock)` with the run's `RunClock`;
`finishStopOnUi` (`:972-983`) calls `runEnded(run)` after the final drain; with no target bound the signals are
counted and dropped (correction 5). The audio thread never waits, locks or allocates for a slate.
**Checks before the gate:** build, `check-build-warnings.js`, then rule 8's run-gate with filter
`[krate-demo][host][schedule],[krate-demo][host][alloc]` (plus the four exclusions); and
`node --test apps/krate-demo/host/tests/host-source-rules.test.mjs` (FR-065: `process_loop.cpp` and `schedule.cpp`
are audio-loop TUs, `:24-27`). Quote the last lines.
**Gate (NATIVE + ORCH).**

---

## G5 — Modules on the foundations (parallel)

### T030 [P] — The adapter: `slate` entries, `slate.drawn`, the fake host's slates

**Files:** `apps/krate-demo/src/host/{protocol,types,adapter}.ts`; `apps/krate-demo/tests/helpers/fake-host-core.ts`;
new `apps/krate-demo/tests/unit/host-slate.test.ts`.
**Proves:** FR-034, SC-007's adapter half; the fake host plan 3.13 specifies for T040.

**Failing tests first:** `host-slate.test.ts` (plan §7.2 row, binding): the adapter maps a `SlateForm` to a `slate`
entry at offset 0 of the upload's `atSample` (the fake host's recorded upload holds `{ sample: 0, kind: 'slate',
slateId, token, holdMs }` and `baseSample`); `slate.drawn` reaches `onEvent` schema-checked; a `slate.drawn` with a
`position` member ends the session as a protocol violation (the existing schema-failure path,
`src/host/client.ts:348`); a capability-less `host.ready` (`slate: false`) passes the adapter and `capabilities()`
has no `slate`. Plus the fake host's own behaviours plan 3.13 lists, each one case: `process.stats` advances with the
injected clock while processing; `slate.drawn` arrives at the removal with `drawnSample = sample +
slateDrawDelaySamples`; `slateOutcome` / `slateReason` produce `ok: false`; an upload behind the fake loop is refused
`ScheduleInPast` (-32013) with `data.loopSample`; `forceScheduleInPast: n` refuses the next n slate uploads.
**Implementation:** plan 3.13: `protocol.ts` `NOTIFICATIONS` (`:33-37`) gains `'slate.drawn'`, `WireSlateEntry`, the
`entries` union (`:72`); `types.ts` `HostCapabilities.slate?` (`:170`), the `HostEvent` member (`:213-252`),
`SlateForm`, `SlateDrawn`, `ScheduleItem` (`:55`) union; `adapter.ts` `#upload` (`:464-480`) maps slate forms;
`fake-host-core.ts` (`:54-345`) the options of plan 3.13 (`host.ready`'s `hostVersion` stays `0.0.0`). Correction 2:
`src/host/index.ts` unchanged.
**Gate (ORCH):** run `npx vitest run tests/unit/host-*.test.ts` too (the fake host is shared with every Phase 5 case).

### T031 [P] — `ffmpeg-recorder.ts` and the in-memory fake recorder

**Files:** `apps/krate-demo/src/capture/ffmpeg-recorder.ts`; new `apps/krate-demo/tests/helpers/fake-recorder.ts`; new
`apps/krate-demo/tests/unit/capture-recorder.test.ts`.
**Proves:** FR-010 to FR-015 at module level; the fake T040 drives.

**Failing tests first:** `fake-recorder.ts`: an in-memory `RecorderProcessLike` (plan §7.2 "Helpers": scripted progress
reports on an injected `Clock`, `q` handling, ignore-`q`, early exit with a code, stall, growing `drop_frames`, writes a
placeholder video file at the path in its last argument, records its `pid`, args and env, and whether it exited).
`capture-recorder.test.ts` (vitest fake timers, `src/host/clock.ts:12-16`): `locateTools` prefers
`KRATE_DEMO_FFMPEG`, then `PATH` with `PATHEXT`, and names `KRATE_DEMO_FFMPEG`, `PATH` and the missing executable;
`checkRecorder` over a fake `ToolRunner` passes with the six options and without `dup_frames`, fails naming
`offset_x` when it is missing, fails when `Filter ddagrab` is absent or the exit is non-zero, keeps both `-version`
first lines; `encoderArgs(p)` and `recorderArgs(region, 60, p)` equal plan 3.5's arrays element by element;
`recordedArgs` holds `output_idx`, `framerate`, `draw_mouse`, `video_size` and no offset; `FfmpegRecording`:
`firstFrame` resolves at the first report with `frame > 0` with the start delay, rejects-by-`onFailure`
`recorder_start_timeout` after `startTimeoutMs`; `recorder_exited` on an early exit; `recorder_stalled` after `stallMs`
without a report; `frames_dropped` once the ratio exceeds 0.001 with at least 1 000 slots and not before; `quit()`
writes `q`, resolves `{ exitCode: 0, progressEnded: true, killed: false }`; ignore-`q` is killed after `quitGraceMs`
(`killed: true`); `process.listenerCount('exit')` rises by one while live and returns after exit, failure or kill
(FR-015 (2)); `stderrTail` keeps the last 64 KiB.
**Implementation:** plan 3.5, parsing through `progress.ts` (T013).
**Gate (ORCH).**

### T032 [P] — `record.ts`: record writer, reader and take log

**Files:** `apps/krate-demo/src/capture/record.ts`; new `apps/krate-demo/tests/unit/capture-record.test.ts`; the
`CaptureRecord` block of `apps/krate-demo/src/capture/types.ts` only (rule 7: T032 may correct that block to match the
schema T011 wrote, and nothing else in the file).
**Proves:** FR-051, FR-052, FR-060's read-side version check, SC-007 (reader), DS9 in the log.

**Failing tests first:** `capture-record.test.ts` (plan §7.2 row, binding): `readCaptureRecord` refuses
`schemaVersion` 2 by name `capture_record_version` before the schema runs; a written record validates and re-reads
equal; a record failing its schema throws and writes no file (directory listing before and after); the write goes
through a temporary file and a rename in the same directory (no partial file on a thrown write); each fixture of
`contracts/capture/fixtures/valid/` parses as `CaptureRecord` (`satisfies` in a type-level check); `TakeLog` appends
one JSON line per call, each of the types `progress`, `state`, `host_event`, `tool`, `window`, `slate_position`,
`outputs`, `stderr_tail` round-trips; a `window` line built from a measurement with a position holds none (it goes
through `measurementForLog`).
**Implementation:** plan 3.11 (Ajv2020 strict compiled once, the schema resolved from `import.meta.url` as
`src/host/schemas.ts:82-111`).
**Gate (ORCH).**

### T033 [P] — `verify.ts` and the synthetic frame helper

**Files:** `apps/krate-demo/src/capture/verify.ts`; new `apps/krate-demo/tests/helpers/capture-frames.ts`; new
`apps/krate-demo/tests/unit/{capture-latency,capture-verify,capture-ui,capture-audio}.test.ts`.
**Proves:** SC-001's verification math (pure), SC-002, SC-004, SC-019; FR-036, FR-040 to FR-050; PD8.

**Failing tests first:** `capture-frames.ts` builds synthetic luma sequences with timestamps (slates of a token at
given frames through `renderSlateBgra` + `bgraToLimitedLuma` from T012, seeded noise of a given amplitude, frozen
stretches, a changed block of N pixels at given frames, timestamp gaps for dropped frames), small sizes (128 × 80 to
320 × 200) for speed. Then plan §7.2's rows `capture-latency.test.ts`, `capture-verify.test.ts`, `capture-ui.test.ts`
(every SC-019 case including 14 / 15 pairs and the noise-threshold cases) and `capture-audio.test.ts` (every SC-002
case, on `capture-wav.ts` files from T015, through `analyseWav` + `verifyAudio` / `verifyNotClipped`), binding.
`capture-verify.test.ts` holds each check's pass and fail edge with its `measured` / `bar` objects shaped as plan
§4.1's per-check table, and the FR-037 count mismatch ⇒ `output_unreadable`.
**Implementation:** plan 3.10 and PD8: `summariseFrames` (pass 1: full-frame decode and purity, locate when flagged,
uniform flag, consecutive difference count, keeping at most two frames), `measureUiChanges` (pass 2), every `verify*`
and `mapMarkers` with the rules listed; `TakeFacts` / `UiPass` completed (frozen after G5; only T040 constructs them).
**Gate (ORCH).**

### T034 [P] — NATIVE: `slate_pattern.h` and its golden case

**Files:** `apps/krate-demo/host/src/slate_pattern.h`; `apps/krate-demo/host/tests/slate_pattern_test.cpp`.
**Proves:** SC-003's C++ half, PD2 in C++ (one source of truth with T012's golden).

**Failing test first:** `KrateDemoHost_SlatePatternGolden` (`[krate-demo][host][slate]`, plan §7.1 row, binding):
`SlatePattern::cells` equals `data/slate-pattern-golden.json` for the five tokens (path from the existing
`KRATE_DEMO_REPO_ROOT` definition, `host/tests/CMakeLists.txt:73`; parsed with nlohmann::json); `decodeLuma` of
`renderBgra` converted to limited Y in the test (black 16, white 235) gives the token at 128 × 80, 600 × 400 and
960 × 600; one flipped cell fails; plus `crc16` of `0x31..0x39` equals `0x29B1`. Build per rule 8: red (placeholders).
**Implementation:** plan 3.14's `slate_pattern.h` row: std only, header-only, the same rules as T012 (grid spans,
ring, Manchester, CRC-16/CCITT-FALSE, marker, inner-half means, threshold 126). If the golden disagrees with this
implementation, re-derive both from PD2 by hand for token 0 and name the side that is wrong in the notes; a defect in
T012's file is STOP AND SURFACE (not this task's file).
**Checks:** build, `check-build-warnings.js`, rule 8's run-gate with filter `[krate-demo][host][slate]`.
**Gate (NATIVE + ORCH).**

### T035 [P] — The fake capture tools

**Files:** new `apps/krate-demo/tests/helpers/fake-capture-tools.ts`; new `apps/krate-demo/tests/unit/capture-fakes.test.ts`.
**Proves:** the `ToolRunner` / `MediaProbe` / `FrameSource` fakes T040 drives (plan §7.2 "Helpers").

**Failing tests first:** `capture-fakes.test.ts`: the fake `ToolRunner` answers `-hide_banner -h filter=ddagrab`
(configurable option list), `-version` of both tools, and the PowerShell queries in the exact JSON form T017's scripts
print (window found / not found / ambiguous, a rectangle per call so a `finish` measurement can differ, primary output
index, notification state code, failure, timeout); it records every invocation (exe, args, env keys) so a case can
count window measurements by title; the fake `MediaProbe` returns given `StreamFacts` and timestamps or fails; the fake
`FrameSource` yields given frames and can yield one fewer than the timestamps.
**Implementation:** the helper, typed against `seams.ts` (T002 / T016) and `win32-query.ts`'s output form (T017).
**Gate (ORCH).**

### T036 [P] — Opt-in: the production Windows queries on the dev box

**Files:** new `apps/krate-demo/tests/capture-real/capture-win32.test.ts`; new
`specs/krate-demo-phase9/evidence/records/opt-in.md`.
**Proves:** R3's mitigation before lane C9: every embedded script compiles under the real Windows PowerShell 5.1
`Add-Type` (plan §7.3 row `capture-win32.test.ts`).

**Test (opt-in, not a gate case):** plan §7.3's row, binding: through `productionSeams.runTool`, `measureWindow` for a
fresh random title gives `found: false`, `matches: 0` and no error; `notificationState` returns one of the seven
`QUNS_*` names, never `unknown`; `primaryOutputIndex` returns a non-null integer. Read-only: nothing is recorded,
moved, focused or sent.
**Run (D-4 "yes" only):** from `apps/krate-demo`, `npm run test:capture -- tests/capture-real/capture-win32.test.ts`;
on a failure fix `src/capture/win32-query.ts` only if no other task of this group holds it (none does: T017 is in
G4), re-run T017's unit files, and report. Write `records/opt-in.md` section `## capture-win32` with the command, the
last lines, the date and the SHA-256 of `src/capture/win32-query.ts` and the test file at the run. **If D-4 is no:**
do not run it; the section says "deferred to the main loop (lane O9)" and T061 registers the lane.
**Gate (ORCH):** the file is type-checked and linted, never collected by the gate.

---

## G6 — The controller, the recorder opt-in, the UI side (parallel)

### T040 [P] — `controller.ts` and its seven test files

**Files:** `apps/krate-demo/src/capture/controller.ts`; new
`apps/krate-demo/tests/unit/capture-{controller,preflight,failure,region,notifications,paths,takes}.test.ts`.
**Proves:** SC-001 (the 19 controller cases), SC-005, SC-006, SC-018, SC-019 (start refusal and per-take check),
SC-020, SC-022 (gate half), SC-023; FR-001 to FR-006, FR-024, FR-054, FR-055, PD4, PD12, A-10, A-11.

**Failing tests first:** plan §7.2's rows for these seven files, **binding case by case** (`capture-controller.test.ts`
holds the SC-018 cases, the exact recorder arguments and spawn options, FR-015 (2)'s listener count, FR-021's on-time
placement, the late `finish`, the two `ScheduleInPast` cases, every A-10 producer, `abort` with no take and the FR-052
take-log content; `capture-takes.test.ts` holds SC-001's 7 passing and 12 injected cases plus the FR-037 count case and
the two-failure ordering case). Every case runs on vitest fake timers with the fake host (T030), the fake recorder
(T031), the fake capture tools (T035) and synthetic frames / WAVs (T033, T015), `useTempDir` paths, an injected `env`
(never `process.env`), `videoSize` 128 × 80 unless the case needs another (the exact-arguments case uses 960 × 600).
After every case no fake process is left unexited (an `afterEach` assertion over the fakes' records).
**Implementation:** plan 3.12 exactly (start steps 1 to 12, finish steps 1 to 4, detected failure, abort), PD4's
refusal / record split, PD12's host poll, FR-053's check order for `category`, hashing with streamed SHA-256, the
record through `writeCaptureRecord` and the log through `TakeLog`. The controller reaches processes only through the
seams (PD11) and no `user32` string (rule 5).
**Gate (ORCH).**

### T041 [P] — Opt-in: real FFmpeg without a desktop (SC-010, SC-021)

**Files:** new `apps/krate-demo/tests/capture-real/{capture-ffmpeg.test.ts,recorder-driver.ts}`;
`specs/krate-demo-phase9/evidence/records/opt-in.md` (adds its section).
**Proves:** SC-010, SC-021 (with `testsrc2`), R4, R6 on the dev box (plan §7.3 row `capture-ffmpeg.test.ts`, A-8).

**Test (opt-in):** plan §7.3's row, binding: slate frames from `renderSlateBgra` piped to FFmpeg launched through
`productionSeams.launchRecorder` with `['-hide_banner', '-f', 'rawvideo', '-pix_fmt', 'bgra', '-s', '<W>x<H>', '-r',
'60', '-i', 'pipe:0', ...encoderArgs(<abs path under os.tmpdir()>)]` at 960 × 600 and 600 × 400, exit 0 and
`progress=end` awaited; read back with the production `MediaProbe` and `FrameSource`: `h264`, `yuv444p`, the size,
`60/1`, `best_effort_timestamp_time` present, every slate frame decodes to its token. One case runs the real
`locateTools` on `PATH`. SC-021: `node tests/capture-real/recorder-driver.ts` (launches FFmpeg through the production
`RecorderLauncher` with `-f lavfi -i testsrc2=s=320x240:r=60` in place of `ddagrab`, prints FFmpeg's PID after the first
report); the case runs `taskkill /F /PID <driver>` (a process kill, not input) and polls `tasklist /FI "PID eq <pid>"`
for 5 s: no process remains. Files only under `os.tmpdir()`, removed after.
**Run (D-4 "yes" only):** `npm run test:capture -- tests/capture-real/capture-ffmpeg.test.ts`; record the section
`## capture-ffmpeg` in `records/opt-in.md` (command, last lines, date, SHA-256 of `src/capture/{seams,ffmpeg-recorder,
slate,progress}.ts` and the two test files). A red on R6 (FFmpeg survives the driver's kill) is a finding for the
user, reported, never worked around. **If D-4 is no:** not run; "deferred to the main loop (lane O9)".
**Gate (ORCH):** type-checked and linted, never collected.

### T042 [P] — NATIVE: the host slate, UI side

**Files:** `apps/krate-demo/host/src/{slate_overlay.h,slate_overlay.cpp,editor_window.h,editor_window.cpp,host_methods.cpp,host_app.cpp}`;
`apps/krate-demo/host/tests/{slate_drawn_test.cpp,slate_window_test.cpp}`.
**Proves:** FR-031's UI half, FR-032, FR-033, SC-008's `slate.drawn` halves (correction 3); SC-009's cases, compiled
here and run by lane C9.

**Failing tests first:**
- `slate_drawn_test.cpp` (gate, no editor opened): `KrateDemoHost_SlateDrawnHeadless` (`[krate-demo][host][schedule]`:
  the injected one-slate batch of `_SlatePublishedOnItsSample`, run unpaced; exactly one `slate.drawn` with `ok:
  false, reason: "editor_unavailable"`, `drawnSample` and `removedSample` null, `paced: false`);
  `KrateDemoHost_SlateNotReachedReported` (`[krate-demo][host][schedule]`, plan §7.1 row: a slate injected after the
  run's last block reports `ok: false, reason: "not_reached"` exactly once); `KrateDemoHost_CapabilitiesAdvertiseSlate`
  (`[krate-demo][host][protocol]`, plan §7.1 row: `host.capabilities` and `host.ready` carry `slate.version == 1` and
  `hostVersion == "0.2.0"`).
- `slate_window_test.cpp` (hidden `[.][krate-demo-host-window]`, fixture plugin, `ScopedUserProfile` as
  `window_test.cpp:21, 139`): `KrateDemoHostWindow_SlateOnComposedScreen` and
  `KrateDemoHostWindow_SlateEditorClosedPending`, plan §7.1's hidden table binding (5 repetitions; Desktop Duplication
  `AcquireNextFrame` on the primary output; the client rectangle read in test code through
  `HostTestAccess::editorHwnd` (`host_test_support.h:55`) and `ClientToScreen`; `LastPresentTime` within 16.7 ms of
  the stamp). They compile in the gate build and are never run by an agent (rule 3).
Build per rule 8: the three gate cases red.

**Implementation:** PD1 (the DirectComposition topmost target on the editor's top-level window, D3D11 device with WARP
fallback, one surface per prepared slate, show = `SetContent` / `SetRoot` / `Commit` / `WaitForCommitCompletion` /
`DwmFlush` / stamp, remove = `SetRoot(nullptr)` and the same), PD3's stamp in integers, PD6's lifecycle (prepare,
reached, the `WM_TIMER` hold `kSlateHoldTimerId` in `EditorWindow::subclassProc`, close, run end, headless,
`compositor_failed` with the HRESULT in the host log line `slate`), correction 6's `signal_overflow` at run end, plan
3.14's rows for `slate_overlay.{h,cpp}`, `editor_window.{h,cpp}` (`std::atomic<bool> open_` for `acceptsSlates()`;
"No screen position is read, stored or reported anywhere", `editor_window.h:6-7`, stays true), `host_methods.cpp`
(`capabilities()` `:246-260` gains `{"slate", {{"version", 1}}}`), `host_app.cpp` (`loop_->bindSlateTarget(
editor_.get())` right after `editor_` is created, `:119`). Risk R1 (the visual's origin) is not decidable here: the
visual sits at (0, 0) of the target as PD1 says; lane C9's first hidden case decides it.
**Checks before the gate:** build, `check-build-warnings.js`; rule 8's run-gate with filter
`[krate-demo][host][schedule],[krate-demo][host][protocol]` **with** `KRATE_DEMO_HOST_MESSAGE_DIR` set to a fresh
directory under `os.tmpdir()`, then from `apps/krate-demo` `npm run test:host --
tests/host-real/host-gate-messages.test.ts` with the same variable (correction 11; if it reports a missing
`host.heartbeat` or error response, widen the gate filter to `[krate-demo][host]` once); `node --test
apps/krate-demo/host/tests/host-source-rules.test.mjs`. Quote the last lines; remove the message directory after.
**Gate (NATIVE + ORCH).**

---

## G7 — Lane C9 (parallel)

### T050 [P] — `capture-desktop.test.ts`, its environment, the AV check and the take data

**Files:** new `apps/krate-demo/tests/capture-real/{capture-desktop.test.ts,capture-lane-env.ts,av-check.ts}`; new
`apps/krate-demo/tests/unit/capture-av-check.test.ts`; new `specs/krate-demo-phase9/evidence/lane-c9-takes.json`.
**Proves:** the test lane C9 runs for SC-011, SC-012 (host-kill and driver-kill takes), SC-016's `sessions.json`
clause; the AV-check arithmetic at unit level.

**Failing test first** (gate): `capture-av-check.test.ts`: on a synthetic WAV with a level step from 0.25 to 1.0
gain at a known sample, `av-check.ts`'s audio time is the first sample from which the 1 ms RMS stays above the
midpoint of the levels before and after (exact to one sample); on synthetic frames with a change at a known frame, the
video time is the first frame whose difference exceeds the given threshold; Δ = video − audio with the pre-roll offset
applied; the bar −1 frame ≤ Δ ≤ 1 frame + 100 ms passes at both edges and fails one sample / one frame beyond (SC-011).
Red: no `av-check.ts`.

**Then the opt-in file** (never run by an agent, rule 3): `capture-lane-env.ts` in the form of
`tests/host-real/real-host-env.ts:13-38` (requires `KRATE_DEMO_CAPTURE_LANE=1`, `KRATE_DEMO_HOST_EXE`,
`KRATE_DEMO_FIXTURE_VST3`, `KRATE_DEMO_PROFUNDUM_VST3`, `KRATE_DEMO_CAPTURE_OUT`; throws at collection otherwise);
`capture-desktop.test.ts` per plan §7.3's row, binding (the per-plugin size check before any take; SC-011's 10 takes;
SC-012's host-kill take and driver-kill take with `ddagrab`; every session opened with that plugin's `seeds`, plan §6
item 2; the AV check per fixture take; `sessions.json` per session with the take id, session directory, marker
present, seeds' hashes). `lane-c9-takes.json` per plan §10's last paragraph: per plugin the parameter map entries,
editor title prefix, `contentScale` 1, `videoSize` (fixture 600 × 400,
`apps/krate-demo/fixture-plugin/resources/editor.uidesc:23`; Profundum 960 × 600,
`plugins/profundum/resources/editor.uidesc:133`), `seeds` (Profundum: the Phase 5 `update_state.json` seed of plan §6
item 2; the fixture: `[]`), the content (note sequences; the fixture's gain step 0.25 → 1.0 on `Gain`, tag 0, during a
held note; for Profundum two automatable parameters whose controls show on the default view, named from
`plugins/profundum/demo/metadata.json` and `apps/krate-demo/host/tests/data/profundum-parameter-ids.json`, each
cited by line), the audible intervals and visible changes by SC-011's rules.
**Gate (ORCH):** the opt-in files type-check and lint; the unit file runs in the gate.

### T051 [P] — `lane-c9-capture.mjs`

**Files:** new `specs/krate-demo-phase9/evidence/lane-c9-capture.mjs`.
**Proves:** the script of lane C9 (SC-009, SC-011, SC-012, SC-016, SC-021 with `ddagrab`).

No code test (rule 3). Write plan §10 row C9 exactly, Node built-ins only, importing `lane-common.mjs` (T019): the
preconditions (unlocked desktop by `notificationState` ≠ `QUNS_NOT_PRESENT` through the same PowerShell route,
`busyMachine()` null, `ffmpeg -hide_banner -h filter=ddagrab` prints `Filter ddagrab`, `requireLaneB9ForHead()`;
exit 2 naming the reason before anything is launched or written); then (1) listing before; (2) the two hidden cases by
name through `runCaseByName` from `build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe` (a failure stops the
lane before any take, R1); (3) `npm run test:capture -- tests/capture-real/capture-desktop.test.ts` with the lane
variables and `KRATE_DEMO_CAPTURE_OUT=F:/tmp/krate-demo-phase9`; (4) the notification state with Do Not Disturb on;
(5) the six-frame PNGs of each plugin's first take under `F:/tmp/krate-demo-phase9/` (`ffmpeg -ss`), size and SHA-256
only in the record; (6) listing after and comparison; the `sessions.json` checks (directory under `os.tmpdir()`, marker
present, `sha256Before == sha256After`). Record `records/lane-c9/` as the row lists (take logs stay under
`F:/tmp/krate-demo-phase9/`; their size, SHA-256 and per-type line counts only). Last line `lane-c9-capture: PASS
<n>/<n> checks` or `FAIL ...`.
**Check:** `node --check`. **Notes:** "deferred to the main loop at close: run `node
specs/krate-demo-phase9/evidence/lane-c9-capture.mjs` (lane C9) after lane B9".

---

## G8 — Integration (sequential)

### T060 — CI workflow and the commit-gate mirror (written, NOT pushed)

**Files:** `.github/workflows/demo-ci.yml`; `tools/hooks/guard-ci-gates.js`.
**Proves:** plan §8's CI half; SC-017 is proven only by the CI run (lane CI).

**Failing check first:** `node tools/lint-gate-mirrors-ci.js` green before the edit; after editing only
`guard-ci-gates.js` it must fail (it watches this entry), then green once `demo-ci.yml` matches.
**Implementation:** plan §8: in `demo-ci.yml`'s step `contract tests` (`:106-121`) the `node --test` line gains
`"contracts/capture/*.test.mjs"` at its end and both description strings name "capture" ("project, host-protocol,
host-session, plugin-metadata, midi-pattern, demo-file, validation-report, catalog and capture schema fixtures"). No
other step changes (the native job's targets `:276` and test manifest `:318` already cover `krate_demo_host_tests`;
`d3d11`, `dxgi`, `dcomp`, `dwmapi` are in `windows-2022`'s Windows SDK; the checkout `:56` keeps its default depth,
plan §8 SC-022 bullet). In `guard-ci-gates.js`'s `NODE_SUITES` entry `demo-ci.yml` / `cwd: 'apps/krate-demo'`
(`:124-127`) append `'contracts/capture/*.test.mjs'`.
**Gate (TOOL):** `node --check tools/hooks/guard-ci-gates.js`; `npx --yes yaml@2.6.1 valid <
.github/workflows/demo-ci.yml`; `node tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js`;
the three scope lints. Nothing is pushed; CI is the user's lane.

### T061 — `lanes.md` and the PENDING-CI list

**Files:** new `specs/krate-demo-phase9/evidence/lanes.md`.
**Proves:** the lane register the comply step and the main loop read (CC-lanes).

No code test. In Phase 5's form (`specs/krate-demo-phase5/evidence/lanes.md`: a header with the task, date,
sources, the phase base from `records/start.md`, the order, the shared preconditions; then per lane a Field | Value
table: SC, Why a lane, What the runner / user does first, Exact command, What it runs, Record, Pass, Status), one
section per lane, in order:
- **Lane B9: the phase build** (main loop, alone). SCs: the build C9 and T9 check against. First: nothing else running;
  the user unloads nothing (installs OFF, checked first). Command `node specs/krate-demo-phase9/evidence/lane-b9-build.mjs`.
  Record `records/lane-b9/{build.log,result.json}`. Status `pending: lane B9`.
- **Lane C9: desktop capture** (main loop, unattended under the 2026-12-15 ruling). SC-009, SC-011, SC-012, SC-016,
  SC-021 (`ddagrab`). First: the user unlocks the desktop and leaves it, turns Windows notifications off (Do Not
  Disturb; the application never changes it), the editor opens on the primary monitor (FR-026), FFmpeg on `PATH` or in
  `KRATE_DEMO_FFMPEG`; lane B9 passed for HEAD. Command `node specs/krate-demo-phase9/evidence/lane-c9-capture.mjs`.
  Record `records/lane-c9/` (as T051 lists). If the first hidden case fails on the slate's position (R1), the fix is
  PD1's visual offset by the non-client inset (a size), then B9 and C9 again. Status `pending: lane C9`.
- **Lane T9: CPU** (main loop, alone, idle, not straight after a heavy job). SC-015. First: lane B9 passed for HEAD.
  Command `node specs/krate-demo-phase9/evidence/lane-t9-cpu.mjs`. Record `records/lane-t9/`. Status `pending: lane T9`.
- **Lane O9: opt-in FFmpeg and Windows queries** — only if D-4 was ruled "no": SC-010, SC-021 (`testsrc2`), R3.
  Command (from `apps/krate-demo`) `npm run test:capture -- tests/capture-real/capture-ffmpeg.test.ts
  tests/capture-real/capture-win32.test.ts`. Record `records/opt-in.md`.
- **Lane CI** (the user). SC-017. The user opens the roadmap-wide pull request into `main`. Record: the job log lines
  quoted in `compliance.md`. Status `pending: CI`.
- **`## PENDING-CI`**: SC-017 only: `demo-ci.yml` job `orchestrator-windows` steps "typecheck", "lint", "vitest",
  "contract tests" (its notice naming `capture`, 0 failures, none skipped), "host source rules", "no-ai self-test",
  "no-ai check", "plugin-names self-test", "plugin-names check"; job `native-windows` steps "Build native targets",
  "Compiler warning check", "Run native tests" (`krate_demo_host_tests` per-push filter, `[.]` dropped), "host gate
  messages" (now including `slate.drawn`); `ci.yml` "Commit gate mirrors CI lint" (`ci.yml:467`). Every case runs
  locally first (the gates); only CI proves the CI notices.
- **`## Not needed by this phase`**: pluginval, `tools/gen-screenshots.js`, voice files, an authoring trial (no
  product plugin code changes; plan §9).
Every SC cited with its `spec.md` line; every script with its file and line.
**Gate:** none of its own (a `specs/` file).

### T062 — Closing: repo lints, scans and the record

**Files:** new `specs/krate-demo-phase9/evidence/records/closing.md`; `apps/krate-demo/src/capture/errors.ts` (only to
remove the `notImplemented` helper once nothing uses it).
**Proves:** SC-013, SC-022's `git diff` clause, the scope fence (rule 1), placeholder removal, the tidy precondition.

No code test. From the repo root, each command's last line quoted in `closing.md`:
1. **Placeholders:** `grep -rn "not implemented yet" apps/krate-demo/src apps/krate-demo/contracts/capture
   apps/krate-demo/host/src` prints nothing; then remove `notImplemented` from `errors.ts` (orphaned) and run
   `npm run typecheck` and `npm run lint` from `apps/krate-demo`.
2. `node tools/lint-serial-test-runs.js`; `node tools/lint-test-scope.js`; `node tools/lint-tidy-scope.js`;
   `node tools/lint-float-bit-goldens.js`; `node tools/lint-gate-mirrors-ci.js`. `node tools/lint-odr.js` is the
   closing gate's (C++ changed). The plugin lints (`lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`,
   `lint-audio-thread-allocations.js`): not applicable (no file under `plugins/` changed); record the reason.
3. **SC-013:** `node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test` and the tree run (every root
   now exists); `node tools/lint-demo-no-ai.js --self-test`; `node tools/lint-demo-no-ai.js` (`RECORDER_ALLOWANCE`
   still `[]`, `tools/lint-demo-no-ai.js:71`); `node tools/lint-demo-plugin-names.js --self-test`;
   `node tools/lint-demo-plugin-names.js`.
4. **SC-022:** `node specs/krate-demo-phase9/evidence/check-no-kind-change.mjs` exit 0.
5. **Opt-in re-run (D-4 "yes" only):** compare the SHA-256 values `records/opt-in.md` holds with today's files; re-run
   `npm run test:capture -- <file>` only for a file whose recorded sources changed since its run (a green result on the
   same code is final), and append the result. If D-4 is no: "lane O9".
6. **Tidy precondition:** `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DGIT_EXECUTABLE="C:/Program
   Files/Git/cmd/git.exe"` (configure only, never a build; Phase 5 T082's step,
   `specs/krate-demo-phase5/tasks.md:1653-1655`), then confirm `build/windows-ninja/compile_commands.json` names
   `slate_overlay.cpp` and `slate_drawn_test.cpp`. The closing gate runs clang-tidy on the changed files.
7. **Scope fence:** `git status --porcelain=v1 --untracked-files=all` and `git diff --name-only <phase base>` listed;
   every path inside rule 1's fence; none under `plugins/`, `dsp/`, root `tests/`, `apps/krate-demo/src/project/`,
   `apps/krate-demo/contracts/project/`, `apps/krate-demo/authoring/`.
8. `## Deferred to the main loop at close`: lane B9, then lane C9, then lane T9 (and lane O9 if D-4 is no); the user's
   lane CI (the roadmap pull request).
Any red here is fixed in this task when it is in a file of rule 1's fence and the fix is a one-file change it can test
(else returned **blocked** naming it).
**Gate (ORCH + NATIVE + TOOL, closing):** the last group runs every lane the phase touched, with `lint-odr` and tidy.

---

## Notes for the comply step

- Every SC row cites the case name and the gate log line that proved it; SC-009, SC-011, SC-012, SC-015, SC-016 and
  SC-021's `ddagrab` half stay `pending-lane` until their records exist (`lanes.md`, T061); SC-017 is `pending: CI`.
- Correction 3 moved plan §7.1 cases between C++ files and split `_SlatePublishedOnItsSample` into a slate-log case
  (`slate_test.cpp`) and `KrateDemoHost_SlateDrawnHeadless` (`slate_drawn_test.cpp`); correction 8 moved the DllImport
  allow-list case into `capture-win32-imports.test.ts`. The comply step finds each plan case there.
- Correction 6's `signal_overflow` path has no gate case (a forced ring overflow would race the UI drain); say so.
- SC-022's commit-range half (`git diff --name-only <phase base>..HEAD`) is run after the main loop commits; the phase
  base is `records/start.md`'s.
