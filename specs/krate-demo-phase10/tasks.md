# Tasks: Krate Demo Phase 10, the Execution Engine, Observability and Recovery

**Spec:** `specs/krate-demo-phase10/spec.md` (DS1 to DS14, FR-001 to FR-077, SC-001 to SC-028, Clarifications of
2026-12-19). **Plan:** `specs/krate-demo-phase10/plan.md` (§1 summary, §2 architecture, §3 module design 3.1 to 3.14,
§4 contracts 4.1 to 4.7, §5 dependencies, §6 safety, §7 test plan 7.1 to 7.5, §8 build integration, §9 plugin side
(none), §10 lanes, §11 risks R1 to R10, §12 PD1 to PD23 and open questions Q1 to Q6).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 10 (:1284-1328; "Does NOT: run presentation actions (Phase 12), or
produce narration or video output beyond the raw recording" :1328); Decisions log (:46-101, binding: S1 no AI inside,
S4 validation is the only gate); Cross-Cutting Constraints.
**Date:** 2026-12-19. **Branch:** `feat/krate-demo`. HEAD at writing: `aade76f88` (only `specs/krate-demo-phase10/`
untracked). **Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15).

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time: each task creates new files, or edits
  existing files that no other task of its group touches (an existing non-barrel module is edited by exactly one task
  of its group, as Phase 9's T030 edited `src/host/adapter.ts`). Every shared-file edit this phase needs
  (`apps/krate-demo/package.json`, the `src/engine/index.ts` barrel, the CLI entry files `src/cli/run.ts` and
  `src/cli/main.ts`, the closed `ProjectErrorCode` union, the CI workflow, the commit-gate hook, `lanes.md`) is made by
  the scaffold (T002) or by the integration group (G8), each in a sequential group.
- Each task section is the executor's binding instruction: files, the failing test to write first (file, case names,
  assertions), the implementation, and the lane that verifies it. Where `plan.md` holds a signature block, a table, a
  JSON shape or a PD, the task names it and **that plan text binds the task as if copied here**, as amended by the
  corrections below. A task never changes an FR or an SC.
- **Canonical order: failing test → implement → zero warnings → tests pass.** The scaffold (T002) freezes every
  cross-module signature with placeholder bodies (`throw notImplemented('T0xx', ...args)`). After G2 each task writes
  its test file first and runs it red (by a placeholder, a missing file or an assertion; never a type error in a file it
  does not own), then implements.
- **No probe** in this phase: nothing the roadmap calls a probe, no entry in `specs/krate-demo/probes/results.md`.
- **No C++ changes, so no first C++ test executable under `apps/krate-demo/`.** `krate_demo_host_tests` exists (Phase
  5); `tools/affected-tests.js`, `tools/tidy-changed-files.js`, `tools/header-consumers.js` and both
  `tools/run-clang-tidy.*` scripts are not touched (plan §8 rows "CMake", "clang-tidy", "scan roots"). The one native
  step is T023, which builds two existing targets that install nothing and changes no source.
- **No file under `plugins/` changes** (plan §9). No plugin bundle is built by an agent, no pluginval, no
  `tools/gen-screenshots.js`, no XSLT.
- **No demo-file schema change** (plan §4.7): `contracts/demo-file/demo-file.schema.json` and the examples are
  untouched. `authoring/FORMAT.md` changes by one prose paragraph (T021, with its pinning test in the same task). A task
  that finds it would need a demo-file schema change: STOP AND SURFACE.
- Never commit, never push, never trigger CI. The main loop commits; the user pushes and opens the roadmap-wide pull
  request.

### Preconditions the main loop meets before the build stage (T001 checks them)

1. **Plan §12's open questions Q1 to Q6** are either unruled (the build then uses each default, as the plan states:
   "each has a default the build uses unless the user rules otherwise") or ruled and recorded in `spec.md`
   Clarifications or `plan.md` §12 as "Ruled <date>: <answer>". This list is written to the defaults, except Q1, ruled
   2026-12-19 (plan §12 "Rulings", spec DS6 / DS7) and already folded into T012 and T040 below: Q1 an unexpected
   error → FR-042 cleanup, `host.abort()`, `engine_defect`, never retried; Q2 `version_mismatch` → `host_failed(killed)`,
   `refused` → `crashed`; Q3 `HostSessionOptions.onEvent` is added (PD3); Q4 the 44.1 kHz grid loss is accepted and
   logged; Q5 both `audibleWindowMs` names are kept, each commented; Q6 `uploads[].result` drops `uploadId` and the
   transition numbers (PD19). A ruling other than the default: T001 STOPS naming the question and the tasks it
   changes (Q1, Q2: T012, T040; Q3: T017, T040; Q4: T013, T030; Q5: T030; Q6: T032, T040).
2. **Correction 6 below** (where `recordValidation` lives and how `run` maps its refusals) is a plan gap filled here;
   the comply step judges it against FR-005 and DS6. If the user rules otherwise before the build, T041 and T050 change.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** EMPTY. **`test_targets`:** EMPTY. **`plugins_touched`:** EMPTY. No C++ source, CMake file or
  plugin file changes in this phase (plan §8, §9), so no NATIVE gate lane runs and no `args.build_tree` is needed. T023
  builds `krate_demo_host` and `KrateDemoFixture` inside its own task (a data-producing step, not a gate).
- **Parallel groups:** G3, G4, G5 and G6 are `parallel=true`; their file lists are pairwise disjoint within each group
  (checked when this file was written). G1, G2, G7 and G8 are sequential.
- **One heavy job at a time inside a [P] group:** G3's one heavy job is T023 (a capped build); every other task of
  every group runs only light commands on its own files (rule 8).
- **Gate lanes per group** (`.claude/workflows/krate-demo-phase.js:609-617`, `:633-644`, `:690-697`): G2 to G7 ORCH;
  G8 TOOLING (T070) and, as the last group, every lane the phase touched (ORCH and TOOLING). Files under `specs/` and
  `apps/krate-demo/probes/` are reached by no gate lane, so T001, T024, T042, T071 and T072 run their own checks and
  quote the last lines.
- **Planned stops** (each returns **blocked** naming the reason, having written nothing further): T001 (a non-clean
  tree, a ruling other than a default, an Ajv version other than 8.20.0, an unexpected name-check hit); T023 (an install
  switch ON, a build or metadata failure); any task that needs a frozen signature changed (rule 7); any task that would
  change the demo-file schema, a project kind or a file under `plugins/` (rule 1).

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change in the build stage: `apps/krate-demo/package.json` (T002 only);
   `apps/krate-demo/src/engine/**`; `apps/krate-demo/src/cli/{run,main}.ts` (T002 only);
   `apps/krate-demo/src/cli/{run-command,usage,help}.ts` and the deletion of `src/cli/run-gate.ts` (T051, T060);
   `apps/krate-demo/src/cli/{validation-inputs,validate,metadata}.ts` (T002, T041);
   `apps/krate-demo/src/host/{types,adapter}.ts` (T017 only); `apps/krate-demo/src/validator/findings.ts` and
   `apps/krate-demo/src/project/errors.ts` (T002 only); `apps/krate-demo/contracts/execution/**`;
   `apps/krate-demo/authoring/FORMAT.md` (T021 only); `apps/krate-demo/tests/unit/**`;
   `apps/krate-demo/tests/helpers/{fake-engine-host,scripted-capture,engine-project,engine-run-context,capture-rig,import-graph}.ts`
   (and `tests/helpers/fake-host-core.ts` by T018 only, if the fake needs a hook it lacks);
   `apps/krate-demo/tests/fixtures/demo-files/{profundum-reference,fixture-reference}/**`;
   `apps/krate-demo/probes/checks/no-input-injection.mjs` (T024 only); `.github/workflows/demo-ci.yml` and
   `tools/hooks/guard-ci-gates.js` (T070 only); `specs/krate-demo-phase10/**`. **Never:** anything under `plugins/`,
   `dsp/`, root `tests/`, `extern/`, `cmake/`, any `CMakeLists.txt`, `apps/krate-demo/{host,fixture-plugin,patterns}/`,
   `apps/krate-demo/src/{project (but errors.ts),metadata,authoring,presentation,narration,assembly,capture,validator (but findings.ts)}/`,
   `apps/krate-demo/contracts/` other than `execution/`, `contracts/demo-file/**`, `eslint.config.mjs`,
   `tsconfig.json`, any vitest config, any `package-lock.json`, any `tools/` file but `tools/hooks/guard-ci-gates.js`,
   other phases' `specs/` folders, `specs/krate-demo/`, `.gitignore` (correction 3).
2. **Never the user's real setup.** No gate case and no task step opens a real editor window, records the desktop,
   loads a product plugin, or reads or writes a system VST3 folder, `%PROGRAMDATA%` or the user's settings. Gate
   vitest cases write only under `useTempDir` (`apps/krate-demo/tests/helpers/temp-dir.ts:55`), redirect the VST3 roots
   with `stubVst3Roots(root).overrides` (`tests/helpers/vst3-stubs.ts:20`), and reach the host only through the fake
   launcher (`tests/helpers/fake-host-process.ts:76`) and the capture only through a fake (`scripted-capture.ts`) or the
   real controller over fake recorder and tool seams (`capture-rig.ts`). No gate case mutates `process.env` or `PATH`.
   T023's real-host step loads only the build-tree fixture bundle by explicit path and opens no editor (plan §3.14).
   Agent scratch under `F:/tmp/krate-demo-phase10/`, gate logs under `F:/tmp/gate/krate-demo-phase10/`.
3. **Never a lane that needs the user or the main loop.** No agent builds `Profundum` (or any bundle target), runs
   pluginval, `tools/gen-screenshots.js`, `tools/run-cpu-tests.js`, a recorder, a lane script (other than with
   `node --check`), or `krate-demo run` against a real host. Those are lanes B10, C10 and CI (`lanes.md`, T071).
4. **No AI inside, no network in the product.** No new dependency (`apps/krate-demo/package.json` dependencies stay
   `ajv` only, plan §5). No `fetch`, `node:http(s)`, `node:net`, `node:tls`, `node:dgram`, `node:dns` in any `.ts` or
   `.mjs` file under `apps/krate-demo/`; no `child_process` or `worker_threads` under `src/engine/` or `src/cli/`
   (`tests/unit/source-scan.test.ts:174-178`); `RECORDER_ALLOWANCE` stays `[]` (`tools/lint-demo-no-ai.js:71`). No
   exported name or path under `src/` starts with `ingest`, `planner`, `prompt`, `llm`, `tts`, `speech`, `approval`,
   `approve` or `mcp`. No plugin name in `src/` (`npm run check:plugin-names`); plugin facts live in test fixtures and
   lane scripts only.
5. **Semantic, never positional; no input.** No screen position in any schema, record, log, event or message of this
   phase. The engine reaches the plugin only through `HostAdapter` (parameter IDs, preset IDs, MIDI, `editor.open` /
   `editor.close` by title) and the editor only by its title string (plan §6.3). No input injection anywhere.
6. **Zero warnings.** `npm run typecheck` (tsc strict), `npm run lint` (`eslint . --max-warnings 0`). Never a
   suppression without a one-line reason on the same line. vitest: no `.skip`, `.only`, `.todo`, `skipIf`, `runIf` in
   `tests/unit/`. Never a digest over float samples.
7. **Frozen signatures.** After G2 every export named in a plan signature block (plan §3.1 to §3.13, as amended by the
   corrections) and every export T002 lists is frozen. A module's other exports belong to the task that owns the module
   and freeze after its group. A task adds private helpers in its own files freely; a change to a frozen signature is
   STOP AND SURFACE (return blocked naming the signature and the reason), never an edit of another task's file.
   Exception, by correction 5: `RunContext` (in `segment.ts`) may gain members, never lose or retype one, in T040 and
   then T050.
8. **One heavy job at a time.** A [P] task runs only, from `apps/krate-demo`: `npx tsc --noEmit -p tsconfig.json`,
   `npx eslint <its files> --max-warnings 0`, `npx vitest run <its test files>`, `node --test <its .mjs>`; from the repo
   root its own `node --check` / `--self-test`. Never `npm ci`, never a build (T023 excepted), never the whole vitest
   suite (the group's gate runs it). A command that may exceed 270 s runs detached with waits of at most 270 s
   (`krate-demo-phase.js` EXEC_RULES).
9. **Version checks where read** (FR-069, plan §4 "Version check"): every reader of a Phase 10 contract parses JSON,
   reads `schemaVersion` alone and refuses any value but 1 by name, naming the version found, before Ajv runs.
10. **Name check.** Before adding an exported TypeScript name, `grep -rnw "<Name>" apps/krate-demo/src apps/krate-demo/tests`
    must show only the task's own declaration or one of T001's four accepted module-scoped overlaps. No C++ is added,
    so `tools/lint-odr.js` has nothing new to check.
11. **Byte-stable files.** Every new JSON file ends with one `\n`, UTF-8 without a byte order mark, LF line endings.

### Lanes (referenced by every task)

- **Orchestrator lane (ORCH)** (`krate-demo-phase.js:633-644`), from `apps/krate-demo`: `npm ci`, `npm run typecheck`,
  `npm run lint`, `npx vitest run` (the gate config collects `tests/unit/**/*.test.ts` only, `vitest.config.ts`; the
  opt-in `tests/host-real/` and `tests/capture-real/` are never collected), `npm run test:contracts`,
  `npm run check:no-ai`, `npm run check:plugin-names`.
- **Tooling lane (TOOL)** (`:690-697`): `node --check` and the self-test of a changed `tools/*.js`;
  `npx --yes yaml@2.6.1 valid < <workflow>`; `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`,
  `node tools/lint-tidy-scope.js`.
- **No NATIVE lane** (dispatch instructions).
- **Lanes no agent runs:** B10 (main loop: the phase build including Profundum), C10 (main loop, unattended on the
  user's prepared desktop: SC-001, SC-003, SC-011 hard kill, SC-016, SC-019, SC-020 real timings), CI (the user:
  SC-017). Registered in `specs/krate-demo-phase10/evidence/lanes.md` by T071 only (no other task edits `lanes.md`; a
  task whose work is a lane writes its script and returns "deferred to the main loop at close: run <script>").

### Corrections to the plan made in this task list (binding; no FR or SC changes, every assertion kept)

1. **`RunControl` lives in its own module, `src/engine/control.ts`** (plan §3.4 puts it in `run.ts`), so it is built
   and unit-tested in G3 (T015) and both `segment.ts` (T040) and `run.ts` (T050) use a working one. Its plan block is
   kept and gains four transitions the plan implies ("The pause / continue / abort operations change a single
   `RunControl` value", §2.3; §3.4 last paragraph): `requestPause(): void`, `requestContinue(): void`,
   `requestAbort(reason: string): void` and `markPaused(): void` (see T002 and T015). The engine's `pause()`,
   `continue()` and `abort(reason)` call them on the active run's control.
2. **`audibleWindowMs` occurrences today** (plan §4.7 says one FORMAT.md line): `authoring/FORMAT.md` holds the token on
   four lines (`:845` and `:846`, the two quality-rule rows; `:883`, the limits table; `:972`, the limits example), and
   `src/validator/` holds it at `limits.ts:11`, `quality.ts:15`, `:17`, `:57`, `:58`, `:70`, `:74` and `rules.ts:222`,
   `:225`. T030's SC-026 case pins the lists as found by `grep -n audibleWindowMs` at task time (by line text), which
   today are those; the meaning of the case is unchanged.
3. **No `.gitignore` change** (plan §8 lists one). `.gitignore:112`
   (`/specs/krate-demo*/evidence/records/lane-*/listing-*.json`) already keeps lane C10's listings local. T072 proves it
   with `git check-ignore -v specs/krate-demo-phase10/evidence/records/lane-c10/listing-before.json`.
4. **`tests/unit/interfaces.test.ts` changes** (the plan omits it): `:89` pins `keyof ExecutionEngine` as
   `'component' | 'compile'`, and `:79` requires the engine's doc comment to say "defines its operations". T002 pins the
   seven members and exempts `engine` from the phrase, as Phase 9 did for `capture`.
5. **`RunContext`, `SessionHandle`, `TakeHandle`.** The plan uses these types without a block. T002 declares
   `RunContext` and `SessionHandle` in `segment.ts` and `TakeHandle` in `cleanup.ts` with the members listed in T002;
   rule 7's exception lets T040 and then T050 add members. A test-side builder `tests/helpers/engine-run-context.ts`
   is created by T033 and may be extended by T040.
6. **`recordValidation` (PD10).** The plan extracts `validate.ts`'s steps (4)-(6) (`src/cli/validate.ts:75-118`) without
   naming the home or the result. It lives in `src/cli/validation-inputs.ts` beside `loadValidationInputs` (both
   commands' shared inputs; no host import), with the result type of T002. In `run` (plan §3.4 step 11), a not-ok result
   ends the run before any segment, after `host.shutdown()`, every selected segment `not_run`: `demo_changed` →
   `precondition_failed(demo_file_changed)` at `/`, exit 6; `snapshot_changed` → `precondition_failed(input_not_current)`,
   exit 6; `build_changed` → `precondition_failed(plugin_build_changed)`, exit 6; `provenance_bounds`, or a thrown
   `ProjectError('E_WRITE_FAILED')` → `artifact_write_failed` at `/`, exit 4 (the `pm.forget` refusal row of plan §3.9).
7. **`resolveStartValues(host, seg, entry)`** drops the plan's fourth parameter `baselineSha256`: the `EntryApplier`
   closure that `segment.ts` builds after step 4 performs the verified reset, the entry and the check that the entry hash
   equals step 4's, and rejects otherwise (plan §3.6 last paragraph), so the baseline is not needed inside
   `start-values.ts`. `EntryApplier = () => Promise<void>`.
8. **`ProjectErrorCode` gains `'E_RUN_CONFIGURATION'`** (plan §3.2 uses it; the union is closed at
   `src/project/errors.ts:3-13`).
9. **`RunJournal` takes the listeners** (plan §3.3 "deliver to listeners" with a four-parameter constructor): a fifth
   constructor parameter `listeners: Listeners` (T002). `newRunId(now: Date): string` and
   `attemptIdOf(runId, segIndex, attempt): string` (PD6) live in `jobs.ts`.
10. **Test cases split between files for ownership** (every plan §7.2 assertion kept, each in exactly one file):
    - `engine-log.test.ts` → `engine-log-view.test.ts` (T032: SC-027, FR-036's write refusal, FR-069 read) and
      `engine-attempt-log.test.ts` (T040: SC-005, SC-021's log half, FR-034 `host.ready` copy, FR-036's attempt mapping,
      FR-037).
    - `engine-failures.test.ts` (T040: the attempt and segment bars of SC-004, SC-010, SC-012, SC-028) and
      `engine-run-failures.test.ts` (T050: each case's run record `state` and exit code, SC-028's later segment on a
      third session, FR-041, FR-047).
    - `engine-jobs.test.ts` (T031: module-level SC-011 and SC-018 "every events line validates", "listener order equals
      the file lines") and `engine-run-events.test.ts` (T050: SC-018 "event sequence for two segments", FR-048, SC-011
      run refuses, SC-021's record half).
    - SC-020: `engine-control.test.ts` (T015, the state machine), `engine-segment.test.ts` (T040: abort or pause
      mid-take, while `capture.start` is pending, during promotion), `engine-pause-abort.test.ts` (T050: the run-level
      bars), `run-cli-run.test.ts` (T060: stdin, the two signals, the production binding).
    - `run-cli.test.ts` (T051: usage, help, flag refusals, run-configuration refusals, report and progress pinned on
      fixtures) and `run-cli-run.test.ts` (T060: every case that drives a real engine run through the CLI).
11. **Lane C10 times its stdin writes and the hard kill from `run-events.jsonl`** (the versioned event file, FR-057;
    `take_started`, `paused` events), not from the stderr progress text (plan §10.2 step 5), so the lane depends on a
    contract, not on rendered text. Every bar is unchanged.
12. **The fixture snapshot's SHA-256** is recorded by T023 in `evidence/records/fixture-snapshot.md` and copied by T043
    into `fixture-reference/README.md` (plan §3.14 step 3 records it in the README directly; T043 owns the README).
13. **`run` dispatch from G2 on.** T002 points `src/cli/run.ts:67` at `runRunCommand` and gives `src/cli/main.ts` its
    `stdinLines`; until T051, the placeholder `runRunCommand` delegates to `runGateCommand` (`src/cli/run-gate.ts:14`),
    so every existing test keeps passing and only T051 and T060 touch the CLI command files.
14. **`audibleIntervals` takes plan §3.7's signature** `(seg, contentStartSample, sampleRate, audibleWindowMs)`; §3.5 step
    12's `audibleIntervals(seg.midi, cfg.audibleWindowMs)` is shorthand for it.
15. **`TakeHandle`** (plan §3.8 names it only): `{ readonly captureStarted: boolean; readonly editorOpen: boolean;
    readonly hostFailed: boolean }`. `cleanupAttempt(ctx, session, take: TakeHandle, early, reason)`.

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red | Green from |
|---|---|---|
| G2 | `npm run test:contracts`: the placeholder `contracts/execution/execution-contract.test.mjs`, one `test` failing with `not implemented yet (T010)` (T002 step 3) | G3 (T010) |
| G3 to G8 | none | |

Any other red is a real red.

---

## Dependency overview

```
G1  (seq)  T001 phase start: clean tree, Q1-Q6 rulings or defaults, phase base, tools, name check
G2  (seq)  T002 orchestrator scaffold (package.json glob, placeholder contract test, src/engine/* frozen signatures,
                index.ts final, errors.ts, findings.ts, project/errors.ts, cli/run.ts + main.ts + run-command.ts
                placeholder, validation-inputs.ts option + placeholder, interfaces / engine-api-types / engine-errors tests)
G3  [P]    T010 contracts/execution + schemas.ts        T011 fs.ts                     T012 categories.ts
           T013 pieces.ts                               T014 start-values.ts           T015 control.ts (RunControl)
           T016 compile brand + freeze (PD22)           T017 host: tailSamples, onEvent T018 fake-engine-host helper
           T019 scripted-capture + engine-project       T020 capture-rig extraction    T021 FORMAT.md + format-doc
           T022 source-scan cases (SC-014, FR-028)      T023 fixture snapshot (agent-run build + metadata)
           T024 lane B10 script, lane-common, no-input-injection ROOTS
G4  [P]    T030 run-configuration.ts                    T031 jobs.ts                   T032 execution-log.ts
           T033 cleanup.ts + engine-run-context helper
G5  [P]    T040 segment.ts (one attempt, retries, promotion)   T041 validate / metadata: run configuration, lock,
           recordValidation   T042 lane C10 + null.mjs scripts  T043 reference files + reference-files.test.ts
G6  [P]    T050 run.ts + defaults.ts (the run loop)      T051 the `run` command surface (run-command.ts, usage, help)
G7  (seq)  T060 CLI controls and every CLI case that drives a real run
G8  (seq)  T070 CI workflow + gate mirror (written, NOT pushed)   T071 lanes.md + PENDING-CI   T072 closing
           ── the main loop: lane B10, then lane C10 ── the user: lane CI ──
```

### SC → task map

| SC | Gate task(s) | Lane | SC | Gate task(s) | Lane |
|---|---|---|---|---|---|
| SC-001 | T042 (script), T043 (file) | C10 | SC-015 | T051, T060, T041 (`validate` fallback) | |
| SC-002 | T050 (`engine-modes`) | | SC-016 | T042 (script) | C10 |
| SC-003 | T042 (script), T043 | C10 | SC-017 | T070 (written) | CI |
| SC-004 | T040, T050 | | SC-018 | T031, T050, T051, T060 | |
| SC-005 | T040 | | SC-019 | T042 (script), T023, T043 | C10 |
| SC-006 | T050 (`engine-gate`) | | SC-020 | T015, T040, T050, T060 | C10 (real timings) |
| SC-007 | T010 | | SC-021 | T040 (log), T050 (record), T051 + T060 (report) | |
| SC-008 | T050 | | SC-022 | T017, T050 | |
| SC-009 | T013, T014, T040 | | SC-023 | T002 (types), T016, T050 (runtime) | |
| SC-010 | T040 | | SC-024 | T050 | |
| SC-011 | T031, T041, T050 | C10 (hard kill) | SC-025 | T013, T040 | |
| SC-012 | T012, T040 | | SC-026 | T013, T030, T050 | |
| SC-013 | T040 | | SC-027 | T032 | |
| SC-014 | T022, T024, T072 (+ ORCH `check:no-ai`, `check:plugin-names`) | | SC-028 | T040, T050 | |

FR-064 to FR-066: T023, T043. FR-067: T024. FR-028, FR-030: T022. FR-009, FR-010: T030, T041. FR-053: T031, T041,
T050. FR-061 to FR-063, FR-073: T051, T060. Every other FR: as plan §7.3 maps it, in the file correction 10 names.

---

## G1 — Phase start (sequential)

### T001 — Clean tree, rulings, phase base, tools, name check

**Files:** new `specs/krate-demo-phase10/evidence/records/start.md`.
**Proves:** the phase base `lane-common.mjs`'s `phaseBase()` and the comply step read; precondition 1; rule 10's
baseline.

No test (a record, not code). From the repository root, before any other task:
1. **Clean tree.** `git status --porcelain=v1 --untracked-files=all` prints only lines under
   `specs/krate-demo-phase10/` (and, if the main loop has not yet committed them, `spec.md` / `plan.md` edits).
   Anything else: STOP AND SURFACE.
2. **Rulings (precondition 1).** Search `specs/krate-demo-phase10/spec.md` Clarifications and `plan.md` §12 for each of
   Q1 to Q6 marked "Ruled". Record each as `default` or the ruled answer. A ruling other than the default: STOP AND
   SURFACE naming the question and the tasks precondition 1 lists.
3. **Phase base and tools.** `git rev-parse HEAD` → the phase base. `node --version` (v24.x);
   `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"` prints `8.20.0` (plan §5), else STOP.
   Record whether `build/krate-demo-probes/CMakeCache.txt` exists (it does not at writing: `ls build` lists
   `windows-ninja`, `windows-x64-debug`, `windows-x64-release`; T023 configures it). FFmpeg is not needed by any agent
   task (lane C10 only); record `where ffmpeg` without requiring it.
4. **Name check (rule 10).** From `apps/krate-demo`:
   `grep -rnwE "RunControl|RunJournal|runEngine|readRunConfiguration|readLockState|takeLock|removeLock|recoverStale|lockHeldLine|processPidProbe|readRunRecord|parseRunEvent|newRunId|attemptIdOf|openSession|runAttempt|runSegmentWithRetries|resolveStartValues|restingValue|cutPieces|gridMs|fireClearAndPanic|cleanupAttempt|classifyCaptureCategory|classifyHostOutcome|retryClassOf|runExitCode|CAPTURE_CATEGORY_CLASS|readExecutionLog|writeExecutionLog|deterministicView|compareDeterministicViews|deterministicViewExclusions|DETERMINISTIC_VIEW_EXCLUSIONS|nodeEngineFs|executionAjv|runRunCommand|renderRunReport|progressLine|readlineLines|processSignals|compiledFrom|recordValidation|EngineFs|RunEvent|ExecutionLog|SegmentFailure|SessionHandle|RunContext|TakeHandle|EntryApplier|writeFileAtomic|validatorFor|RunRecord|audibleIntervals" src tests`.
   The accepted hits, all module-scoped (TypeScript modules do not share names, and no file imports both): 
   `writeFileAtomic` at `src/project/manifest.ts:289` (exported, a different module) and `src/cli/validate.ts:46`
   (private; T041 removes it); `validatorFor` at `src/project/schema.ts:17` (private); `RunRecord` at
   `src/host/adapter.ts:141` (private interface); `audibleIntervals` as a member name in `src/capture/` and
   `tests/capture-real/`. Any other hit: STOP AND SURFACE.
   **Main-loop ruling 2026-12-19 (T001 block):** two more hits are accepted, both module-scoped and harmless:
   `openSession` as a file-local, non-exported test helper in `tests/host-real/host-real.test.ts`,
   `tests/unit/host-plugin-info.test.ts`, `tests/unit/metadata-display.test.ts` and
   `tests/unit/presentation-adapter.test.ts` (none imports `src/engine`); `audibleIntervals` as a member or parameter
   name in `tests/helpers/capture-frames.ts` and the `tests/unit/capture-*.test.ts` files (no second top-level
   declaration). Record them in `start.md` "## Name check" with the others.
Write `start.md` with sections `## Phase base: <40-hex sha>` (the line form `phaseBase()` reads), `## Starting status`
(fenced), `## Rulings` (Q1 to Q6), `## Tools`, `## Phase tree`, `## Name check` (command, output, the accepted hits),
`## Date`.
**Gate:** none (a `specs/` record).

---

## G2 — Orchestrator scaffold (sequential)

### T002 — Every shared-file edit and every frozen `src/engine` signature

**Files:** `apps/krate-demo/package.json`; new `apps/krate-demo/contracts/execution/execution-contract.test.mjs`
(placeholder); `apps/krate-demo/src/engine/{index,errors,compile}.ts`;
new `apps/krate-demo/src/engine/{control,run-configuration,jobs,run,segment,start-values,pieces,cleanup,categories,execution-log,fs,schemas,defaults}.ts`;
`apps/krate-demo/src/validator/findings.ts`; `apps/krate-demo/src/project/errors.ts`;
`apps/krate-demo/src/cli/{run,main,validation-inputs}.ts`; new `apps/krate-demo/src/cli/run-command.ts`;
`apps/krate-demo/tests/unit/interfaces.test.ts`; new `apps/krate-demo/tests/unit/{engine-api-types,engine-errors}.test.ts`.
**Proves:** FR-001, FR-012 and FR-013's API (plan §3.1); SC-023's type-level half; corrections 1, 4, 5, 8, 9, 13, 15;
keeps every Phase 4 to 9 case green while freezing the signatures G3 to G7 implement.

**Failing tests first:**
- `tests/unit/interfaces.test.ts`: `:89` becomes `expectTypeOf<keyof ExecutionEngine>().toEqualTypeOf<'component' |
  'compile' | 'run' | 'pause' | 'continue' | 'abort' | 'onEvent'>()`; `:79`'s exemption list gains `'engine'` and the
  comment `:75-78` says the engine is built in Phase 10 (correction 4).
- New `tests/unit/engine-api-types.test.ts` (`describe('SC-023 and FR-012: the engine API types')`): a recursive
  `DeepContains<T, U>` type helper (true when `U` is assignable from `T` or from any member, element or parameter of
  `T` at any depth); `expectTypeOf<DeepContains<Parameters<ExecutionEngine['run']>, ValidatedDemo>>().toEqualTypeOf<false>()`
  and the same for `CompiledDemo`, and for the parameters of `pause`, `continue`, `abort` and `onEvent`;
  `// @ts-expect-error` on a `RunRequest` literal carrying a `validated` member and on one carrying a `compiled` member;
  `expectTypeOf<ExecutionEngine['compile']>().parameters.toEqualTypeOf<[ValidatedDemo, CompileOptions]>()` (FR-001's
  Phase 7 signature kept); `expectTypeOf<keyof EngineDeps>().toEqualTypeOf<'openHost' | 'createCapture' | 'validate' |
  'compile' | 'clock' | 'fs'>()` (FR-012); `RunMode` equals `'full' | 'segments' | 'resume'`; `RunResult['kind']`
  equals the six kinds of plan §3.1; `ExitCode` (from `src/cli/run.ts`) equals `0 | 1 | 2 | 3 | 4 | 5 | 6`.
- New `tests/unit/engine-errors.test.ts`: `EngineErrorName` equals the six names (`not_validated`, `demo_file_changed`,
  `run_configuration_changed`, `invalid_request`, `run_in_progress`, `invariant`); `new EngineError('invariant', 'm')`
  has `name_ === 'invariant'`, `message === 'm'`, is an `Error`; `RunTimeFinding['ruleId']` equals `'action_failed' |
  'entry_state_failed'`; `'E_RUN_CONFIGURATION'` extends `ProjectErrorCode`.
Run `npx vitest run tests/unit/interfaces.test.ts tests/unit/engine-api-types.test.ts tests/unit/engine-errors.test.ts`
and `npx tsc --noEmit -p tsconfig.json`: red on the pins and the missing types.

**Implementation:**
1. `package.json` `test:contracts` (`:13`) gains ` \"contracts/execution/*.test.mjs\"` at its end. Nothing else.
2. Placeholder `contracts/execution/execution-contract.test.mjs`: `node:test`, one
   `test('execution contracts (T010)', () => { throw new Error('not implemented yet (T010)'); })` (expected red; keeps
   `tests/unit/contract-globs.test.ts:49`'s "every glob matches a file" green).
3. `src/engine/errors.ts`: `EngineErrorName` (`:4`) gains `'invalid_request' | 'run_in_progress' | 'invariant'` (plan
   §3.12). Add `notImplemented(task: string, ...args: unknown[]): Error` (message `not implemented yet (<task>)`), not
   exported from the barrel; T072 removes it.
4. `src/validator/findings.ts:24-27`: `ruleId: 'action_failed' | 'entry_state_failed'`. `src/project/errors.ts`:
   `ProjectErrorCode` gains `'E_RUN_CONFIGURATION'` with a comment naming Phase 10 FR-009 (correction 8).
5. `src/engine/index.ts`: plan §3.1's block verbatim (imports, `RunMode`, `RunRequest`, `RunResult`, `DryRunOutline`,
   `EngineDeps`, `ExecutionEngine`, `createExecutionEngine(deps?)`, the two re-export lines). The doc comment keeps
   "execute validated actions deterministically" and "Phase 10", describes the built engine (R11: no operation takes a
   `ValidatedDemo` or a `CompiledDemo`; only the stage-2 result reaches `compile`), and drops "defines its operations".
   `createExecutionEngine` is **implemented** now: the defaults of plan §3.1 "Defaults (production)" merged under
   `deps` (`defaults.openHost`, `defaults.createCapture`, `validateDemo`, `compile`, `systemClock`, `nodeEngineFs`);
   `run(request)` throws `EngineError('run_in_progress')` while one is active, else creates a `RunControl`, calls
   `runEngine(request, deps, control, listeners)` and clears the active control in `finally`; `pause()`,
   `continue()`, `abort(reason)` call `requestPause()`, `requestContinue()`, `requestAbort(reason)` on the active
   control and are no-ops when none is active; `onEvent` adds to the listener set and returns its remover. It imports
   host and capture modules as types only.
6. Every new `src/engine/*.ts` holds **exactly** the exports of its plan block, with placeholder bodies
   `throw notImplemented('<owner>', ...args)` naming the owner (classes: the constructor stores its arguments and never
   throws; methods throw):
   - `control.ts` (T015): `type RunControlState = 'running' | 'pause_requested' | 'paused' | 'abort_requested'`;
     `class RunControl` with plan §3.4's members (`state`, `abortReason`, `changed`, `stopRequested`, `waitWhilePaused`,
     `waitForContinue`, `onAbortOrPause`) plus `requestPause()`, `requestContinue()`, `requestAbort(reason)`,
     `markPaused()` (correction 1).
   - `run-configuration.ts` (T030): plan §3.2 block.
   - `jobs.ts` (T031): plan §3.3 block, with the constructor `RunJournal(projectDir, runId, fs, clock, listeners:
     Listeners)` (correction 9); `interface Listeners { readonly listeners: ReadonlySet<(event: RunEvent) => void>;
     readonly onError: (message: string) => void }`; `newRunId(now: Date): string`;
     `attemptIdOf(runId: string, segIndex: number, attempt: number): string`; the types `RunRecord` and
     `RunRecordDraft` (mutable copy) written member by member from plan §4.4, `RunEvent` as the 14-member union of
     plan §4.3 (each member `{schemaVersion: 1, seq, type, at, runId, ...}`) and `RunEventInput` (a `RunEvent` without
     `schemaVersion`, `seq`, `at`, `runId`).
   - `run.ts` (T050): `runEngine(request: RunRequest, deps: EngineDeps, control: RunControl, listeners: Listeners):
     Promise<RunResult>`.
   - `segment.ts` (T040): plan §3.5's block (`SessionHandle`, `AttemptResult`, `openSession`, `runAttempt`,
     `runSegmentWithRetries`), `SegmentRunResult` (`{ segmentId, index, outcome: 'completed' | 'failed' | 'not_run' |
     'aborted', attempts: readonly AttemptResult[], failure?: SegmentFailure, runEnding: boolean }`), and `RunContext`
     (correction 5) with these members: `request: RunRequest`, `deps: EngineDeps`, `cfg: RunConfigurationFile`,
     `cfgSha256: string`, `runId: string`, `projectDir: string`, `demoFilePath: string`, `pm: ProjectManager`,
     `snapshot: Snapshot` (the type `src/metadata/views.ts:24` takes), `pluginBuild: PluginBuildFacts`,
     `bundlePath: string`, `validationReportSha256: string`, `compiled: CompiledDemo`, `capture: CaptureController`,
     `control: RunControl`, `journal: RunJournal`, mutable `session: SessionHandle | null`, mutable
     `sessions: SessionHandle[]`, mutable `warnings: Warning[]`.
   - `start-values.ts` (T014): plan §3.6 block with correction 7: `type EntryApplier = () => Promise<void>`,
     `resolveStartValues(host: HostAdapter, seg: CompiledSegment, entry: EntryApplier): Promise<StartValuesResult>`,
     and `restingValue(form): number` (plan §3.6 "Where `restsAt` comes from"; `form` typed as the compiled transition
     form of `src/engine/compile.ts`).
   - `pieces.ts` (T013): plan §3.7 block (correction 14).
   - `cleanup.ts` (T033): plan §3.8 block with `TakeHandle` (correction 15).
   - `categories.ts` (T012): plan §3.9 block, plus `WarningName` (the closed list of plan §4.4 last paragraph, the
     capture record's warning names included) and `Warning = { readonly name: WarningName; readonly message: string;
     readonly segmentId: string | null }`.
   - `execution-log.ts` (T032): plan §3.10 block.
   - `fs.ts` (T011), `schemas.ts` (T010): plan §3.11 blocks; `ExecutionSchemaId` = the five `urn:krate-demo:<name>:v1`
     ids of plan §4.
   - `defaults.ts` (T050): `openHost(options: HostSessionOptions): Promise<HostAdapter>` and
     `createCapture(): Promise<CaptureController>`.
7. `src/engine/compile.ts`: export `compiledFrom(value: unknown): ValidatedDemo | undefined`, placeholder (T016).
8. `src/cli/run.ts`: `ExitCode` (`:15`) = `0 | 1 | 2 | 3 | 4 | 5 | 6`; `CliIo` (`:17-22`) gains
   `readonly stdinLines?: () => LineSource` and `readonly signals?: SignalSeam` (types imported from
   `./run-command.ts`, PD13); `:8` and `:67` import and call `runRunCommand` (correction 13).
   New `src/cli/run-command.ts`: plan §3.13 block; `runRunCommand(args, io, deps?)` delegates to
   `runGateCommand(args, io)` until T051 (a comment says so); the other exports throw `notImplemented('T051')`.
   `src/cli/main.ts`: the `CliIo` literal gains `stdinLines: () => readlineLines(process.stdin)`.
9. `src/cli/validation-inputs.ts` (correction 6): `loadValidationInputs(projectDir, io, options?: { readonly
   runConfiguration?: RunConfiguration })` uses `options?.runConfiguration ?? DEFAULT_RUN_CONFIGURATION` (`:111`;
   implemented now, one line, FR-010); add, as a placeholder (T041):
   `type RecordValidationResult = { readonly ok: true; readonly pm: ProjectManager; readonly reportSha256: string } |
   { readonly ok: false; readonly step: 'provenance_bounds'; readonly error: ProjectError } | { readonly ok: false;
   readonly step: 'demo_changed' | 'snapshot_changed' | 'build_changed'; readonly message: string }` and
   `recordValidation(pm: ProjectManager, report: ValidationReport, context: ValidationContext, env:
   NodeJS.ProcessEnv): Promise<RecordValidationResult>`.
**Gate (ORCH):** typecheck and lint green; the three test files green; `npm run test:contracts` red only by the
placeholder (expected); every other vitest case green.

---

## G3 — Foundations (parallel)

### T010 [P] — The five execution contracts and `schemas.ts`

**Files:** new `apps/krate-demo/contracts/execution/{run-configuration,run-lock,run-event,run-record,execution-log}.schema.json`;
new `apps/krate-demo/contracts/execution/fixtures/{valid,invalid}/<schema>/*.json`;
`apps/krate-demo/contracts/execution/execution-contract.test.mjs` (replaces the placeholder);
`apps/krate-demo/src/engine/schemas.ts`; new `apps/krate-demo/tests/unit/engine-schemas.test.ts`.
**Proves:** SC-007; FR-069's schema half; plan §4.1 to §4.6.

**Failing tests first:** `execution-contract.test.mjs` in the form of `contracts/capture/capture-record-contract.test.mjs:1-40`
(`node:test`, the package's Ajv through `createRequire(new URL('../../package.json', import.meta.url))`, an `INVALID`
table naming each invalid fixture's expected error), one `test` per plan §4.6 item: (first) each of the five schemas
compiles under `new Ajv2020({ strict: true, allErrors: true })` with the `$ref` targets added first
(`contracts/host-protocol/common.schema.json`, the six notification schemas `host-ready`, `plugin-edit`,
`plugin-restart`, `editor-closed`, `host-error`, `host-exiting`, `contracts/host-session/host-session.schema.json`,
`contracts/capture/capture-record.schema.json`), a strict-mode error failing the case by name; one invalid fixture per
required member plus a wrong `schemaVersion` for each schema; the `hostEvents` cases (an `editor.closed` with an extra
`params` member fails, each of the six methods in its protocol shape passes, a `slate.drawn` fails); an execution log
embedding `contracts/capture/fixtures/valid/`'s record passes and one embedding an invalid record fails; a log with a
`hostSession` member fails, one without `hostSessionNumber` fails; a run record with a valid and with an invalid Phase 5
host-session record in `hostSessions[].record`; a run record with `precondition_failed` / `demo_file_changed` passes and
one with reason `disk_full` fails; the `capture_failed` reason list equals `FailureCategory` (`src/capture/types.ts:9-14`)
minus the six configuration names, `host_failed` and `aborted` (18 names, read from the `.ts` file by regex); the
run record's and the execution log's `categoryReason` `$defs` are deep-equal; `audibleWindowMs` `-1`, `1.5` and
`"250"` fail at `/audibleWindowMs`. `tests/unit/engine-schemas.test.ts`: `validatorFor(id)` for each of the five ids
returns a function that accepts the valid fixture and rejects the wrong-version fixture; `executionAjv()` returns one
instance (identity on two calls). Run `npm run test:contracts` and the vitest file: red.
**Implementation:** the five schemas exactly per plan §4.1 to §4.5 (draft 2020-12, `$id`
`urn:krate-demo:<name>:v1`, `schemaVersion: {"const": 1}`, `additionalProperties: false` on every object, a `type` on
every sub-schema with `properties`, the `<the 18 ...>` placeholder written out as the literal list). `schemas.ts`
per plan §3.11: one strict `Ajv2020` instance built lazily, schemas loaded by `import.meta.url` as `src/capture/record.ts`
does (`:47`), `addSchema` of the `$ref` targets before `compile` (Ajv v8.20.0 "Combining schemas").
**Gate (ORCH).**

### T011 [P] — `fs.ts`: the engine's fs seam and the atomic write

**Files:** `apps/krate-demo/src/engine/fs.ts`; new `apps/krate-demo/tests/unit/engine-fs.test.ts`.
**Proves:** FR-012's `fs` seam; PD10's shared `writeFileAtomic`.

**Failing test first** (`describe('engine fs seam')`, under `useTempDir`): `nodeEngineFs` reads back what it wrote;
`writeFile(p, d, {flag: 'wx'})` rejects with `EEXIST` on an existing file; `mkdir` is recursive; `rm` of a missing file
resolves; `stat` of a missing file resolves `null`; `writeFileAtomic(fs, target, text)` leaves only `target` (no
`.tmp` file) and replaces an existing one; a seam whose first `rename` rejects `EBUSY` and second succeeds still ends
with `target` written (the retry of `src/cli/validate.ts:28-43`); a seam whose `rename` always rejects `EACCES` rejects
with `ProjectError('E_WRITE_FAILED')` naming the file and leaves no temporary file.
**Implementation:** plan §3.11 `fs.ts` block; `writeFileAtomic` moves the logic of `src/cli/validate.ts:26-56` (5
attempts, 50 ms, `EPERM` / `EACCES` / `EBUSY`), written over `EngineFs` (`validate.ts` switches to it in T041).
**Gate (ORCH).**

### T012 [P] — `categories.ts`: the error model, the retry classes and the exit code

**Files:** `apps/krate-demo/src/engine/categories.ts`; new `apps/krate-demo/tests/unit/engine-categories.test.ts`.
**Proves:** SC-012 `every FailureCategory classified`; FR-039, FR-072; DS6, DS7; the exit-code precedence (FR-062).

**Failing test first:** the 26 names listed in the test itself (the test's own copy), each in exactly one class with
the counts 13 / 6 / 6 / 1 and the members of plan §3.9's class table; the classes are disjoint and their union is
`FailureCategory`; `classifyCaptureCategory` maps a configuration name to `precondition_failed(<name>)`, `host_failed`
to `host_failed(<the hostOutcome() value>)`, `aborted` to `aborted`, any other to `capture_failed(<name>)`;
`classifyHostOutcome` maps `crashed` and `refused` → `crashed`, `hung` → `hung`, `killed` and `version_mismatch` →
`killed` (Q2 default); `retryClassOf` gives `retried` for `host_failed`, `never_retried` for `entry_state_failed`,
`action_failed`, `editor_unavailable`, `artifact_write_failed`, `engine_defect` (Q1 ruling 2026-12-19), and the
capture class for `capture_failed`; an `engine_defect` segment counts toward exit 4 like `action_failed`;
`runExitCode` precedence 5, 6, 1, 4, 0 over every combination of the four booleans (16 rows).
**Implementation:** plan §3.9: `CAPTURE_CATEGORY_CLASS` as a mapped type over `FailureCategory` so a new Phase 9 name
fails `npm run typecheck`. Pure; no I/O.
**Gate (ORCH).**

### T013 [P] — `pieces.ts`: cutting, rebasing, transition mapping, audible intervals

**Files:** `apps/krate-demo/src/engine/pieces.ts`; new `apps/krate-demo/tests/unit/engine-pieces.test.ts`.
**Proves:** FR-024 and PD1, PD2 (pure half); SC-009 and SC-025's "absolute samples equal the single-upload expansion"
equality; SC-026's interval lists (`audible intervals default`, `600`, `0`); FR-074; DS9.

**Failing test first:** `gridMs(48000) === 1`, `gridMs(44100) === 10`, `gridMs(96000) === 1`; on the compiled
segments of `tests/fixtures/demo-files/profundum/demo.json` (compiled with `compile` as `tests/unit/compile.test.ts`
does): `cutPieces` gives 1 piece for `the_mass` and `bass_morph` and 2 for `glide_line`, piece 0 holds the actions with
index `j < L0` and piece 1 those after the live action, an action's items stay in its piece; for each segment and each
of 44.1, 48 and 96 kHz, every item's absolute sample `atSample + round((atMs - B) · sr / 1000)` with
`atSample = contentStart + baseSamples` equals `contentStart + round(atMs · sr / 1000)` of one whole upload, item by
item (ramp points and MIDI events through `expandMidi`, `src/host/midi.ts:138`); `transitionPaths.length` counts one
per immediate, ramp, sweep and `together` member (`src/host/transitions.ts:100-103`); a ramp still lacking `from` throws
`RangeError`; `audibleIntervals` on a segment with three notes (100 ms, 1000 ms, one ending at the content's end):
default 250 → `[on, min(off, on + 12000))` per note at 48 kHz, clipped to the content and shifted by
`contentStartSample`; 600 → the 1000 ms note gives a 600 ms interval and the 100 ms note its own length; 0 → `[]`;
zero-length intervals dropped.
**Implementation:** plan §3.7 (correction 14). Action index parsed from `path` (`/segments/<i>/actions/<j>`,
`src/engine/failure.ts:19`). Pure; builds new items, never writes into the compiled (frozen, T016) forms.
**Gate (ORCH).**

### T014 [P] — `start-values.ts`: run-time ramp starts and before-values

**Files:** `apps/krate-demo/src/engine/start-values.ts`; new `apps/krate-demo/tests/unit/engine-start-values.test.ts`.
**Proves:** FR-022 and DS5's "before" (pure and stub-host half), PD17, correction 7; SC-009's start values at the
module level.

**Failing test first** (a stub `HostAdapter` object inside the test file implementing only `setParameter`,
`loadPreset`, `captureState`, `getParameterDisplay` and counting calls; it keeps a value per parameter that
`loadPreset` resets to the preset's values and `setParameter` overwrites):
- `restingValue matches resolveSegment`: for every transition of the three segments of the Profundum fixture,
  `restingValue(form)` equals `resolveSegment(...).transitions[k].restsAt` (`src/validator/timeline.ts:33-40`, `:153`).
- `start values with two clearing actions`: a compiled segment (built through `compile` from a small demo file
  written in the test against the Profundum snapshot copy) with `load_preset A` at `j = 0`, a set of `X` at `j = 1`,
  and a non-automatable set `M` at `j = 2` that opens a span with a run-time ramp of `Y`; the stub answers
  `getParameterDisplay(Y)` from a function of its state; the start equals the value after A, X, M in file order and
  differs from the value a resting-values-first order gives.
- `span 0 reads`: for `the_mass` and `bass_morph`, every first change of a parameter has `before.source ===
  'read_stopped'` and a later change of the same parameter `derived` with the earlier `restsAt`; a `fromAtRunTime`
  transition's start is the read value with `clearedBy: 'entry'`; `reads` equals the number of reads made.
- `entry applier rejection propagates`: an applier that rejects makes `resolveStartValues` reject with that error.
**Implementation:** plan §3.6 (one pass per span; the file-order walk; `EntryApplier` called before every span ≥ 1 and
once after the last span). No `param.get` outside the passes.
**Gate (ORCH).**

### T015 [P] — `control.ts`: the pause / continue / abort state

**Files:** `apps/krate-demo/src/engine/control.ts`; new `apps/krate-demo/tests/unit/engine-control.test.ts`.
**Proves:** DS8, FR-049, FR-075's state half; PD18's synchronous hook; correction 1.

**Failing test first:** from `running`, `requestPause()` → `pause_requested`, `stopRequested()` true, and the armed
`onAbortOrPause` was called synchronously (before `requestPause` returned); `markPaused()` → `paused`;
`requestContinue()` from `paused` or `pause_requested` → `running` and `waitForContinue()` resolves `'continue'`;
`requestAbort('r')` from any state → `abort_requested`, `abortReason === 'r'`, the hook called synchronously, a second
`requestAbort('s')` keeps `'r'`, `waitForContinue()` and `waitWhilePaused()` resolve `'abort'`; `waitWhilePaused()`
resolves `'continue'` at once when `running`; `changed()` resolves on the next transition; a no-op call (continue while
running) does not resolve `changed()`; with no hook armed the requests still change state.
**Implementation:** plan §3.4's `RunControl` (in this file, correction 1). No timers; promise-based.
**Gate (ORCH).**

### T016 [P] — `compile` brands and freezes its result (PD22)

**Files:** `apps/krate-demo/src/engine/compile.ts`; new `apps/krate-demo/tests/unit/engine-compile-brand.test.ts`.
**Proves:** R11, PD22; SC-023's "compile's result is frozen" and the brand half of "a compile seam returning a
hand-built `CompiledDemo` is refused".

**Failing test first:** compile the Profundum fixture (as `tests/unit/compile.test.ts` does): `compiledFrom(result)`
is the very `ValidatedDemo` passed (`toBe`); `compiledFrom` of a structural clone of `result` and of `{}` is
`undefined`; compiling a second `ValidatedDemo` of the same bytes gives a result whose `compiledFrom` is that second
object; a write into a nested member (`result.segments[0].transitions[0]`, a MIDI form, a marker) throws `TypeError`.
**Implementation:** plan §3.12 row `compile.ts`: a module-private `WeakMap<CompiledDemo, ValidatedDemo>`; a local copy
of the `deepFreeze` of `src/validator/gate.ts:61-66`; register and freeze before `return` (`:254-260`); one sentence
added to the R11 doc comment (`:210-221`) naming the guard. The hash check (`:236-246`) stays the only read. Every
existing `compile.test.ts` case stays green (none writes into a result; if one does, STOP AND SURFACE).
**Gate (ORCH).**

### T017 [P] — The host: `PluginInfo.tailSamples` and `HostSessionOptions.onEvent`

**Files:** `apps/krate-demo/src/host/{types,adapter}.ts`; `apps/krate-demo/tests/unit/host-plugin-info.test.ts`;
new `apps/krate-demo/tests/unit/host-on-event.test.ts`.
**Proves:** FR-008, SC-022's `pluginInfo()` half; PD3 (Q3 default).

**Failing tests first:** `host-plugin-info.test.ts`: `:53`'s fake `plugin.load` reply already carries
`tailSamples: '128'`; `:118` expects `{ classInfo, parameterCount, buses, tailSamples: '128' }`; the type pin `:141-157`
gains `readonly tailSamples: string`. New `host-on-event.test.ts` (fake launcher, `FakeHostCore`): an `onEvent` passed
in `HostSessionOptions` receives the session's `host.ready` (with its `pid` and `hostVersion`) before
`openHostSession` resolves, then later notifications (`plugin.edit`, `editor.closed`) in arrival order; a listener
that throws does not break the session (the adapter's own `onEvent` contract); without `onEvent` nothing changes.
**Implementation:** plan §3.12 rows `src/host/types.ts:176-192`, `src/host/adapter.ts:232` (`tailSamples:
loaded.tailSamples`, `src/host/protocol.ts:110`), `src/host/types.ts:32-46`, `src/host/adapter.ts:686-739` (register
`options.onEvent` on the client before `session.open()` awaits `ready()`). `src/metadata/generate.ts:244` reads only
`classInfo`, so the snapshot does not change; `metadata-*` tests stay green.
**Gate (ORCH).**

### T018 [P] — `tests/helpers/fake-engine-host.ts` (PD9)

**Files:** new `apps/krate-demo/tests/helpers/fake-engine-host.ts`; new `apps/krate-demo/tests/unit/engine-fake-host.test.ts`;
`apps/krate-demo/tests/helpers/fake-host-core.ts` only if a hook it lacks is needed (additive; every existing user
stays green).
**Proves:** the harness every engine test runs on (plan §7.1 row PD9); FR-068 (temp dirs only).

**Failing test first** (`engine-fake-host.test.ts`, the helper's own cases, driving it through `openHostSession`
from `src/host/adapter.ts` with the helper's launcher, `stubVst3Roots` and vitest fake timers): `process.stats`
`samples` advances with fake time at the configured rate once `process.start` ran, and stops at `process.stop`;
uploaded note entries sound from their sample and `soundingNotes()` counts them; `transport.panic` releases all;
`schedule.applied` lists `completedTransitions` once a transition's last point is passed; `state.capture` reports a
`stateHash` that `param.set` / `preset.load` change and `state.apply(baseline)` restores; `preset.load` of a preset
with `presetValues` resets those parameters, and `param.get` answers from the per-parameter values or a supplied
function; `presetLoadDelayMs` delays the `preset.load` reply in fake time; `refusePresets` gives `preset_refused`;
`crashAtSample` ends the process mid-take (outcome `crashed`), `hangAt` stops answering (outcome `hung`);
`editorOpenError` / `editorCloseError` reject `editor.open` / `editor.close`; `baselineBySession[k]` sets the k-th
spawned session's post-load state hash; `tailSamples` and `buses` override the `plugin.load` reply; a `host.log`
`start` event carries `fields.startSample` (PD15); `spawns`, `received[]` and `uploads[]` count per session.
**Implementation:** on `FakeHostCore.on(method, …)` (`tests/helpers/fake-host-core.ts:199`) and
`fakeLauncher` (`tests/helpers/fake-host-process.ts:76`). The dump is built from a snapshot's `adapterMaps`
(`src/metadata/views.ts:24`) so the adapter's map check passes for the Profundum snapshot copy. It exports
`fakeEngineHost(options)` returning `{ openHost, sessions, spawns }` where `openHost(options)` is `openHostSession`
with the helper's `launcher` and fake `clock` injected. No real process, no file outside the temp dir.
**Gate (ORCH).**

### T019 [P] — `tests/helpers/scripted-capture.ts` and `tests/helpers/engine-project.ts`

**Files:** new `apps/krate-demo/tests/helpers/{scripted-capture,engine-project}.ts`; new
`apps/krate-demo/tests/unit/engine-helpers.test.ts`.
**Proves:** the capture fake and the project builder of plan §7.1.

**Failing test first:** `scriptedCapture(script, {clock})` is a `CaptureController` (`component: 'capture'`) whose
`start(take)` configures and starts the host loop through `take.host` (as `src/capture/controller.ts:454`, `:468` do)
and resolves `TakeStarted`, or rejects `CaptureTakeFailed(record)` with the scripted category; whose `finish` panics
and stops the loop (`:318-327`) and resolves a record with the scripted outcome; whose `abort(reason)` is accepted in
`starting` and `recording` and resolves an `aborted` record, and rejects `CaptureRefusal('no_take')` with no take; a
`startDelayMs` holds `start` pending in fake time; per-attempt `onStart` / `onFinish` hooks run at their moment (SC-006
writes `demo.json` from them); the video and WAV it writes at `take.paths` hash to the record's `files.video.sha256`
and `files.wav.sha256`; every record it returns validates against `contracts/capture/capture-record.schema.json`
(through `readCaptureRecord`, `src/capture/index.ts:20`); `calls` lists the call order; `preflight` returns a
scripted `PreflightResult` (default ok, optional `notifications_not_suppressed` warning). Built against the real
adapter over `FakeHostCore` + `fakeLauncher` (not T018's helper). `buildEngineProject(root, {demo, snapshot?,
runConfiguration?, bundle?})` writes a project whose `plugin-build` and `plugin-metadata` are recorded current (as
`buildFixtureProject`, `tests/helpers/fixture-project.ts:194`), the Profundum snapshot copy
(`tests/fixtures/demo-files/profundum/plugin-metadata.json`) by default, a stub bundle whose hash is in
`plugin-build.json`, `demo.json`, an optional `run-configuration.json`, a stub `krate_demo_host.exe`, and returns the
paths plus `env` with `stubVst3Roots(root).overrides`; `requireCurrentInputs` passes on it.
**Implementation:** the record built from the Phase 9 valid fixture (`contracts/capture/fixtures/valid/`) as a
template, with `takeId`, `outcome`, `category`, `files` and `checks` set from the script.
**Gate (ORCH).**

### T020 [P] — The capture rig moves to `tests/helpers/capture-rig.ts` (PD8)

**Files:** new `apps/krate-demo/tests/helpers/capture-rig.ts`; `apps/krate-demo/tests/unit/capture-takes.test.ts`.
**Proves:** PD8; plan §7.5 row `capture-takes.test.ts`.

**Failing check first:** `capture-takes.test.ts` imports `rig`, `startTake`, `finishTake`, `fullTake`, `contentOf`,
`check`, `expectCompleted`, `expectFailed` and the rig's types from `../helpers/capture-rig.ts` before the file exists:
red (missing module).
**Implementation:** move `tests/unit/capture-takes.test.ts:41-375` (the constants, `fakeClock`, `VideoSpec`,
`RigOptions`, `Rig`, `Live`, `flush`, `drive`, `value`, `defaultWav`, `rig`, `startTake`, `startFails`, `contentOf`,
`finishTake`, `fullTake`, `check`, `expectCompleted`, `expectFailed`) into the helper; `rig(root, o?)` takes the temp
root instead of the module-level `temp`. Every assertion of `capture-takes.test.ts` is unchanged; the case count before
and after is equal (quote both).
**Gate (ORCH).**

### T021 [P] — FORMAT.md: `entry_state_failed` in "Failed actions"

**Files:** `apps/krate-demo/authoring/FORMAT.md`; `apps/krate-demo/tests/unit/format-doc.test.ts`.
**Proves:** spec :504 / plan §3.12 row `authoring/FORMAT.md:746-758`, §4.7; R10.

**Failing test first:** `format-doc.test.ts:417`'s case also expects `prose(sectionLines(md, "Failed actions", 3))` to
contain `` `entry_state_failed` `` and the sentence that a segment whose entry state cannot be reached runs no action,
has no recording, and that the later segments still run. Red.
**Implementation:** one paragraph after the list at `authoring/FORMAT.md:751-756`, matching the test. No schema member,
no example and no rules-table row changes. Then run `npx vitest run tests/unit/format-doc.test.ts
tests/unit/authoring-doc.test.ts tests/unit/authoring-pack.test.ts tests/unit/authoring-pack-profundum.test.ts` (the pack
copies FORMAT.md byte for byte and compares computed hashes, `authoring-pack.test.ts:86`; no pinned hash exists) and
quote the result.
**Gate (ORCH).**

### T022 [P] — Source-scan cases: no network in the engine, one parameter path

**Files:** `apps/krate-demo/tests/unit/source-scan.test.ts`.
**Proves:** SC-014's third bullet, FR-030; FR-028.

**Failing test first:** add `startsNetworkAt(srcPath, text)` cases (an `import ... from 'node:net'`, `'node:http'`,
`'node:https'`, `'node:dgram'`, a dynamic `import('node:net')`, a `require` of each are hits; a comment and a string are
not), then `src/engine/** imports no network module` over every `src/engine/*.ts`. And `engine sets parameters only
through the adapter`: no `src/engine/*.ts` calls a `presentation.` member other than `openEditor`, `closeEditor` or
`info` (a regex over comment-stripped text), and none calls `getParameter(` (only `getParameterDisplay`, before or after
a take). Red until the helper exists.
**Implementation:** the helper beside `startsProcessesAt` (`:174-178`), using `stripComments`. The existing SC-024
cases are unchanged; `child_process` stays allowed only under `src/host/` and in `src/capture/seams.ts`.
**Gate (ORCH).**

### T023 [P] — The fixture-plugin snapshot from the real generator (FR-066)

**Files:** new `apps/krate-demo/tests/fixtures/demo-files/fixture-reference/plugin-metadata.json`; new
`specs/krate-demo-phase10/evidence/records/fixture-snapshot.md`.
**Proves:** FR-066's fixture snapshot (plan §3.14 "The fixture snapshot", Review notes item 6).

No code test (a data step; T043's `reference-files.test.ts` fails while the file is absent). This is G3's one heavy
job. From the repo root:
1. If `build/krate-demo-probes/CMakeCache.txt` is absent, configure it once with Phase 9's command
   (`specs/krate-demo-phase9/tasks.md:67`): `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`
   (detached, waits ≤ 270 s). Then require the cache lines `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` and
   `VSTWORK_INSTALL_PRESETS:BOOL=OFF` (the check of `checkInstallsOff`, `specs/krate-demo-phase5/evidence/lane-common.mjs:79`);
   either ON: STOP AND SURFACE.
2. One capped build of exactly `krate_demo_host` and `KrateDemoFixture`:
   `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host KrateDemoFixture -- -m:2 /nr:false > F:/tmp/gate/krate-demo-phase10/t023-build.log 2>&1`
   (detached), then `node tools/check-build-warnings.js <log>` exit 0. Neither target installs anything
   (`apps/krate-demo/host/CMakeLists.txt:49` "No install() and no copy step"; `apps/krate-demo/fixture-plugin/CMakeLists.txt:3`).
   Never `Profundum` or any other bundle target.
3. In `F:/tmp/krate-demo-phase10/fixture-snapshot/` (removed first if present), from `apps/krate-demo`:
   `node src/cli/main.ts init <dir> --module <abs>/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3`, then
   `node src/cli/main.ts metadata <dir> --host <abs>/build/krate-demo-probes/bin/Release/krate_demo_host.exe --sidecar tests/fixtures/metadata/fixture-sidecar.json`
   (exit 0 each; `metadata` opens no editor). Copy the project's `plugin-metadata` file (`expectedPath('plugin-metadata')`)
   byte for byte with `cp` to the target path; delete the temporary project.
4. `fixture-snapshot.md`: the commands, their exit codes, the build log's warning-check line, the copied file's SHA-256
   and `build.pluginVersion`, HEAD.
**Check:** `node -e` parse of the JSON; quote its SHA-256. **Gate (ORCH)** (the JSON is under `apps/krate-demo/`).

### T024 [P] — Lane B10, `lane-common.mjs`, and the input-injection root

**Files:** new `specs/krate-demo-phase10/evidence/{lane-common.mjs,lane-b10-build.mjs}`;
`apps/krate-demo/probes/checks/no-input-injection.mjs`.
**Proves:** FR-067 (SC-014's first bullet); the lane B10 script (plan §10.1).

**Failing check first:** `node apps/krate-demo/probes/checks/no-input-injection.mjs` on the tree before any edit, last
line quoted (a hit is a finding: STOP AND SURFACE). Add a `ROOT_CASES` entry (`:147`) for
`specs/krate-demo-phase10/evidence/caught.mjs` expecting `win32-input-call`, its text joined from fragments as the
Phase 9 entry at `:168` does: `--self-test` red (the root is not scanned yet).
**Implementation:** `ROOTS` (`:15-31`) gains `{ root: 'specs/krate-demo-phase10/evidence', exts: ['.js', '.mjs', '.json'] }`
with a comment naming Phase 10 FR-067. Lane scripts, Node built-ins only, no stdin, no socket:
- `lane-common.mjs` (plan §10 "Shared rules"): re-exports `busyMachine`, `requireTool`, `sha256File`, `writeJson`,
  `headCommit`, `listing`, `compareListings`, `checkInstallsOff`, `PHASE_TREE` from
  `../../krate-demo-phase9/evidence/lane-common.mjs` (`:19-22`); defines `REPO_ROOT`,
  `RECORDS_DIR = 'specs/krate-demo-phase10/evidence/records'`, its own `phaseBase()` reading this phase's
  `records/start.md` (the regex of `specs/krate-demo-phase9/evidence/lane-common.mjs:35-40`), `LANE_B10_BINARIES`
  (`krateDemoHost`, `krateDemoHostTests`, `fixture`, `profundum`) and `requireLaneB10ForHead()` (the logic of
  `specs/krate-demo-phase9/evidence/lane-common.mjs:45-78` on `records/lane-b10/result.json`).
- `lane-b10-build.mjs`: `specs/krate-demo-phase9/evidence/lane-b9-build.mjs` with this phase's records: preconditions
  (exit 2): `busyMachine()` null, CMake answers, `checkInstallsOff` on the phase tree, `tools/check-build-warnings.js`
  present, HEAD and the phase base readable; one capped build `--target Profundum krate_demo_host krate_demo_host_tests
  KrateDemoFixture -- -m:2 /nr:false` to `records/lane-b10/build.log`; the warning check; the four binaries with
  path, size, mtime and SHA-256 in `records/lane-b10/result.json`. Last line `lane-b10-build: PASS <n>/<n> checks` or
  `FAIL ...`.
**Check (no gate lane reaches these paths):** `node --check` on the three files; `--self-test` passes; the tree run
exits 0; quote the three last lines. Do not edit `lanes.md` (T071). **Notes:** "deferred to the main loop at close: run
`node specs/krate-demo-phase10/evidence/lane-b10-build.mjs` (lane B10)".

---

## G4 — Modules on the foundations (parallel)

### T030 [P] — `run-configuration.ts`

**Files:** `apps/krate-demo/src/engine/run-configuration.ts`; new `apps/krate-demo/tests/unit/run-configuration.test.ts`.
**Proves:** FR-009, FR-010 (the reader), FR-011's data, FR-069 (run configuration), FR-074; SC-026's
`refuses -1 / 1.5 / "250"` and `audibleWindowMs stays out of the demo-file contract`; DS3.

**Failing test first** (under `useTempDir`): `missing` (ENOENT) with the path; `unreadable` (a directory at the path);
`invalid` at pointer `''` for non-JSON and for invalid UTF-8; `schemaVersion: 2` → `invalid` at `/schemaVersion`, the
message naming `2` (version first, before Ajv); `audibleWindowMs` `-1`, `1.5`, `"250"` → `invalid` at
`/audibleWindowMs`; an unknown `capture` member and an out-of-range `capture.frameRate` → `invalid` at
`/capture/<key>` from `resolveConfiguration` (`src/capture/configuration.ts:108`); a valid file → `ok` with
`retries: 1` and `audibleWindowMs: 250` defaulted, `seeds` and `zoomSeed` passed through by value, and `sha256` equal
to the SHA-256 of the raw bytes; `retries` 4 → `invalid` at `/retries`. `audibleWindowMs stays out of the demo-file
contract` (plan §4.7, correction 2): `contracts/demo-file/demo-file.schema.json`, walked as JSON, has no
`audibleWindowMs` key in any `properties` object or `required` list at any depth; the lines of
`authoring/FORMAT.md` containing `audibleWindowMs` equal a pinned list of four line texts (today `:845`, `:846`,
`:883`, `:972`); the occurrences under `src/validator/` equal a pinned list of `(file, line text)` (today
`limits.ts:11`, `quality.ts:15`, `:17`, `:57`, `:58`, `:70`, `:74`, `rules.ts:222`, `:225`); no `src/validator/` file
imports `src/engine/run-configuration.ts`.
**Implementation:** plan §3.2's reading order, through `validatorFor('urn:krate-demo:run-configuration:v1')` (T010)
and `resolveConfiguration`. A comment at `RunConfigurationFile.audibleWindowMs` distinguishes it from
`LIMITS.audibleWindowMs` (Q5 default); the engine never imports `LIMITS.audibleWindowMs`.
**Gate (ORCH).**

### T031 [P] — `jobs.ts`: the lock, the run record, the run events, recovery

**Files:** `apps/krate-demo/src/engine/jobs.ts`; new `apps/krate-demo/tests/unit/engine-jobs.test.ts`.
**Proves:** FR-053 to FR-057 (module level), FR-069 (lock, record, events); SC-011's lock cases (`stale lock is
recovered`, `EPERM counts as live`, `reused pid counts as live and names the delete command`), SC-018's `every events
line validates` and `listener order equals the file lines`; PD6, PD11; plan §3.3.

**Failing test first** (under `useTempDir`, an injected `PidProbe`, fake clock): `readLockState` → `none` without a
file; `live` when the probe answers `alive`; `stale` when it answers `gone` (ESRCH); EPERM counts as `alive`
(`processPidProbe` maps `process.kill(pid, 0)` throwing `EPERM` to `alive` and `ESRCH` to `gone`, checked with an
injected `kill` function); `unreadable` for a non-JSON lock and for `schemaVersion: 2` (named); a reused pid (probe
`alive`, no such run) → `live`, and `lockHeldLine('run', state)` equals the pinned text of plan §3.3 including
`del "<path>"`; `takeLock` → `'taken'`, then `'exists'` on a second call (flag `wx`); `removeLock` removes only a lock
with its own `runId`; `recoverStale` sets the old run record's `state` and `category` to `interrupted`, `endedAt` to
now, each `running` attempt to `interrupted`, appends a `run_ended` with `state: 'interrupted'` to its
`run-events.jsonl`, then removes the lock; a stale lock without a readable record is recovered and returns the warning
`recovered_lock_without_record`; `RunJournal.emit` appends one validated line per event with consecutive `seq`, and
every line of the file parses with `parseRunEvent`; listeners receive the events synchronously in emit order and their
received list deep-equals the parsed file lines; a listener that throws is reported through `Listeners.onError` and the
next listener still runs; `update` rewrites `run-record.json` atomically and refuses a draft that fails the schema
(`EngineError('invariant')`, file unchanged); `flush` resolves after every queued write; `readRunRecord` and
`parseRunEvent` refuse `schemaVersion: 2` by name before the schema; `newRunId` matches
`^[0-9]{8}T[0-9]{6}Z-[0-9a-f]{4}$`; `attemptIdOf('20261219T120000Z-ab12', 99, 99)` is 27 characters and matches the
capture `TAKE_ID` pattern (`src/capture/types.ts:33`).
**Implementation:** plan §3.3, with correction 9. Writes only through `EngineFs` and `writeFileAtomic` (T011); one
promise chain orders the writes.
**Gate (ORCH).**

### T032 [P] — `execution-log.ts`: the log, its writer and reader, the deterministic view

**Files:** `apps/krate-demo/src/engine/execution-log.ts`; new `apps/krate-demo/tests/unit/engine-log-view.test.ts`.
**Proves:** SC-027 (`deterministic view`); FR-036's write refusal, FR-038, FR-069 (log), FR-076's pointer; DS12; PD19
(Q6 default).

**Failing test first** (a fixture log pair built in the test, valid against the schema, embedding the Phase 9 valid
capture record): `deterministicViewExclusions()` equals the pinned list of plan §3.10 (`DETERMINISTIC_VIEW_EXCLUSIONS`
block, in order); two logs that differ only in excluded members have equal views and `compareDeterministicViews`
returns `{equal: true}`; changing each of `outcome`, a capture check's `name`, `pass` and `bar`, the capture
`bars`, `entry.baselineSha256` and `runConfigurationSha256` gives `{equal: false, pointer}` with the pointer of that
member (for example `/entry/baselineSha256`); `deterministicView` does not mutate its input; `writeExecutionLog`
writes 2-space JSON with one trailing newline through a `.tmp-<pid>` file and returns the SHA-256 of the bytes;
a log failing its schema makes it reject `EngineError('invariant')` and write nothing; `readExecutionLog` refuses
`schemaVersion: 2` by name before the schema and refuses a log with a `hostSession` member.
**Implementation:** plan §3.10 (interface, `ActionRecord`, `LoggedHostEvent`, the view, the write). Add the builder
helpers `segment.ts` needs (owned by this task; frozen after G4): `emptyCleanupRecord()`, and a pure
`buildExecutionLog(parts)` that assembles and validates the object in member order. `uploads[].result` keeps
`accepted`, `transitionCount`, `firstSample`, `lastSample` only (PD19).
**Gate (ORCH).**

### T033 [P] — `cleanup.ts` and the test-side `RunContext` builder

**Files:** `apps/krate-demo/src/engine/cleanup.ts`; new `apps/krate-demo/tests/helpers/engine-run-context.ts`; new
`apps/krate-demo/tests/unit/engine-cleanup.test.ts`.
**Proves:** FR-042, FR-043, FR-050's first clause and FR-051 at the module level; PD18's `fireClearAndPanic`; plan §3.8.

**Failing test first** (fake-engine-host T018, scripted capture T019, fake timers; `makeRunContext(root, overrides)`
from the new helper builds a `RunContext` over `buildEngineProject`, the compiled Profundum fixture, a `RunControl`, a
`RunJournal` and the fakes): `fireClearAndPanic` puts `schedule.clear` then `transport.panic` on the wire in the same
turn (the fake's `received[]` order, both before any await resolves); `cleanupAttempt` after a mid-take failure runs
the six steps in order with a wall time and a result each: `scheduleCleared`, `notesReleased` (0 sounding notes),
`captureStopped` (`capture.abort` called when `status().state` is not idle; the controller idle after), `processStopped`
(`process.stop` sent only when `stats().processing`), `editorClosed` (only when `take.editorOpen`), `stateReset`
(`resetToKnownState` then the hash equals the baseline); `presentationReset` is `'not_applicable'`; the order
`schedule.clear` < `transport.panic` < `process.stop` in `received[]`; a step that fails (the fake rejects
`editor.close`) aborts the session (`host.abort`, outcome `killed`), the later steps are `skipped`, and the result has
`sessionEnded: true`; after `hostFailed` steps 1, 2, 4, 5, 6 are `not_applicable` and step 3 runs; the FR-043 invariant
holds on every returned result (`sessionEnded || (last three ok && hash matched)`).
**Implementation:** plan §3.8 with correction 15. No waits of its own (the recorder quit is inside `capture.abort`,
bounded by `quitGraceMs`).
**Gate (ORCH).**

---

## G5 — The attempt, the validate side, the lane scripts, the reference files (parallel)

### T040 [P] — `segment.ts`: sessions, one attempt, retries, promotion

**Files:** `apps/krate-demo/src/engine/segment.ts`; `apps/krate-demo/tests/helpers/engine-run-context.ts` (extend
only); new `apps/krate-demo/tests/unit/{engine-segment,engine-records,engine-failures,engine-attempt-log}.test.ts`.
**Proves:** FR-006 (step 0), FR-011, FR-019 to FR-027, FR-031 to FR-037, FR-039 to FR-046, FR-058 to FR-060, FR-068,
FR-071, FR-072, FR-075 (attempt half), FR-076; SC-004, SC-005, SC-009, SC-010, SC-012, SC-013, SC-021 (log), SC-025,
SC-028 (attempt and session bars); SC-020's attempt-level cases; PD3, PD4, PD5, PD16, PD18, PD20, PD21, PD23.

**Failing tests first** (all with T018's fake host, T019's scripted capture or T020's capture rig, fake timers,
`useTempDir`; cases drive `openSession`, `runAttempt` and `runSegmentWithRetries` on a `RunContext` from
`makeRunContext`; plan §7.2 rows bind each assertion):
- `engine-failures.test.ts` (Q1 ruling 2026-12-19, spec DS6 / DS7): `CaptureRefusal from start is engine_defect`
  (the FR-042 cleanup and `host.abort()` run; the segment ends `engine_defect` with exactly one attempt under
  `retries: 3`; the later segments run; the run exits 4), and the same for a transition-count mismatch.
- `engine-segment.test.ts`: SC-009 `run-time starts: the_mass`, `…bass_morph`, `…glide_line` (first item of each
  run-time ramp = the fake `param.get` value at the clearing point; 0 `param.get` between `take_started` and
  `take_finished`; upload count 1, 1, 2; `glide_line`'s second upload after `preset.load` resolved; absolute samples
  equal the single-upload expansion item by item); FR-019 to FR-021 `reset verified`, `reset hash differs →
  entry_state_failed`, `entry preset refused → path /entry/presetId`, `entry parameter refused → /entry/parameters/1`,
  `entry.state embedded`; FR-022 `runTimeStarts in the log`; FR-023 `TakeRequest fields` (`env` is the request env, not
  `process.env`; the four paths absolute, distinct, inside the attempt directory); FR-011 `seeds and zoomSeed passed
  unchanged` (an `openHost` spy compares by reference); SC-025 `late preset fails and later actions unrun`, `late live
  action is not issued` (stats jump 60 ms past the target: `action_failed`, 0 `preset.load`, `live = {latenessMs}`
  with `latenessMs > 50`), `next piece schedule_in_past`, `in-time preset runs later actions` (`live` holds
  `issueSample`, `issuedAt`, `completedAt`, `completionSample`, `latenessMs ≤ 50`); FR-026 `marker effective sample
  after a delayed live action` (plan §7.3 FR-026 row); SC-026 `audible intervals default` reaching
  `capture.finish`'s `audibleIntervals`; FR-006 `rehash first in every attempt` (a `demo.json` changed before an attempt
  → `precondition_failed(demo_file_changed)` at `/segments/<i>`, no attempt directory, no `segment_started`, no host
  call); SC-020 attempt level: `abort mid-take`, `abort while capture.start is pending` (start settles 5 s of fake time
  later: `schedule.clear` then `transport.panic` ≤ 1000 ms after `requestAbort`, `capture.abort` called, 0
  `schedule.upload` and 0 `preset.load` after it), `pause while capture.start is pending`, `pause mid-take` (outcome
  `paused`, take `aborted`, nothing promoted), `abort during promotion` (no file under `media/segments/<id>/` changed:
  SHA-256 listing before and after; no replay kind recorded by this attempt).
- `engine-records.test.ts`: SC-013's ten cases of plan §7.2 (`manifest after a completed run` through
  `every write inside the project`), the fs seam throwing at the named call only (by path and operation); FR-027
  `promoted hash mismatch → artifact_write_failed` (checked before any rename).
- `engine-failures.test.ts`: SC-004's six cases at the attempt / segment level (call order `schedule.clear` <
  `transport.panic` < `process.stop`; 0 sounding notes; `capture.status().state` idle; state hash = baseline, or the
  session ended); SC-010 `invariant after every failure case` (`describe.each` over those plus `entry_state_failed`:
  `(alive && hash == baseline && notes == 0 && !processing) xor ended`, `ended` with outcome `crashed` or `killed`);
  SC-012 `frames_dropped retried`, `recorder_killed retried`, `audio_invalid not retried`, `output_unreadable not
  retried`, `action_failed not retried` (attempt directories counted); SC-028 `crash once then completes` (2 spawns;
  attempt 1's `entry.baselineSha256` equals session 1's and attempt 2's equals session 2's), `crash every attempt`,
  `hung and killed retried`, `retries 0`, `bundle changed before the retry session` (`precondition_failed(
  plugin_build_changed)`, 1 spawn); FR-071 `editor close failure in cleanup aborts the session`; FR-040, FR-041
  `entry_state_failed runs no action`.
- `engine-attempt-log.test.ts`: SC-005 `log completeness on the profundum fixture` (plan §7.2 row); FR-034 `host.ready
  copied into every attempt log` (also for an attempt on a second session); SC-021's log half (a scripted
  `notifications_not_suppressed` warning lands in the log's `warnings`); FR-036 `log failing its schema is
  artifact_write_failed and not recorded`; FR-037 `finding form` (`failureOutcome`'s finding with `ruleId`
  `action_failed`; `entry_state_failed`'s own finding).
**Implementation:** plan §3.5 (steps 0 to 16, `openSession`, `runSegmentWithRetries`), §3.9's error table for every
classification, PD18's arming window (control `onAbortOrPause` armed from step 1 until `capture.finish` resolves, a
`control.stopRequested()` check in the same synchronous turn before every upload, live call and readback), PD21's
all-or-nothing promotion with rollback, PD3's `onEvent` in `openSession` (host events of the attempt window copied
into `hostEvents[]`), PD15's `wavStartSample`. Emits the attempt events through `ctx.journal`. Adds `RunContext`
members only if needed (rule 7 exception).
**Gate (ORCH).**

### T041 [P] — `validate` and `metadata`: the run configuration, the lock, `recordValidation`

**Files:** `apps/krate-demo/src/cli/{validation-inputs,validate,metadata}.ts`; new
`apps/krate-demo/tests/unit/{validate-run-configuration,metadata-lock}.test.ts`.
**Proves:** FR-009, FR-010 (validate side), FR-053 (validate and metadata), PD10, PD11; SC-011's `live lock refuses
validate / metadata`; SC-015's `validate falls back`.

**Failing tests first:** `validate-run-configuration.test.ts` (in-process `validateCommand`, a project from
`buildFixtureProject`): no `run-configuration.json` → exit 0 on a valid file and the report's run configuration is
`DEFAULT_RUN_CONFIGURATION`; a valid file with `process.sampleRate: 44100` → the report is made under it; an invalid
one → exit 1 with `krate-demo validate: E_RUN_CONFIGURATION: <path>: /audibleWindowMs: ...` on stderr; a live lock
(injected probe through the module's default, a lock file naming the test's own pid) → exit 6, the `lockHeldLine` on
stderr, the project listing unchanged; `recordValidation` returns `{ok: true, reportSha256}` equal to the SHA-256 of
the written report, and each not-ok step on its injected condition. `metadata-lock.test.ts`: `metadataCommand` with a
live lock exits 6 before any write and before any host spawn (fake launcher `spawns` 0). Every existing
`validate-cli.test.ts` and `metadata-*.test.ts` case stays green unchanged.
**Implementation:** correction 6's `recordValidation` (the code of `src/cli/validate.ts:75-118`, writing through
`writeFileAtomic` of `src/engine/fs.ts`); `validate.ts` reads `readRunConfiguration` first (missing → default;
unreadable / invalid → `ProjectError('E_RUN_CONFIGURATION', '<path>: <pointer>: <message>')` → `failureLine`, exit 1,
plan §3.2), refuses on a live or unreadable lock with exit 6 (PD11), and calls `recordValidation`, printing exactly
today's lines; its private `writeFileAtomic` and `renameWithRetry` go. `metadata.ts` (`:123`) refuses on a live lock
before any write, exit 6. The header comment of `validation-inputs.ts` (`:1-4`) names `run-command.ts` instead of
`run-gate.ts`.
**Gate (ORCH).**

### T042 [P] — Lane C10 and `null.mjs`

**Files:** new `specs/krate-demo-phase10/evidence/{lane-c10.mjs,null.mjs}`.
**Proves:** the lane C10 scripts for SC-001, SC-003, SC-011 (hard kill), SC-016, SC-019, SC-020 (real timings).

No code test (lane scripts are never run by an agent, rule 3). Write per plan §10.2 (the whole row binds), Node
built-ins only, imports from `./lane-common.mjs` and, through Node 24 type stripping, `readExecutionLog` and
`compareDeterministicViews` from `apps/krate-demo/src/engine/execution-log.ts`, `readRunRecord` from
`apps/krate-demo/src/engine/jobs.ts`, `readWav` from `apps/krate-demo/src/capture/wav.ts:67`:
- `lane-c10.mjs`: preconditions (exit 2, nothing launched or written): Windows; an unlocked desktop (notification state
  neither `QUNS_NOT_PRESENT` nor `unknown`); `busyMachine()` null; FFmpeg found by the controller's `locateTools`;
  `requireLaneB10ForHead()`; both reference projects' inputs exist; the Profundum reference `run-configuration.json`
  holds the update-state seed member for member (FR-064). Steps (1) to (9) of plan §10.2, the run spawned as
  `node src/cli/main.ts run <dir> --host <B10 host>` with cwd `apps/krate-demo` and piped stdin, so the pid is
  Node's; step (5)'s `pause` / `continue` / `abort` writes and step (6)'s `taskkill /F /PID <pid>` are timed from the
  new run's `execution/runs/<runId>/run-events.jsonl` (`take_started`, `paused` events; correction 11), each write
  time recorded; every log loaded with `readExecutionLog` and every record with `readRunRecord` (a refusal is exit 2
  naming the file); records as the plan row lists under `records/lane-c10/`; last line `lane-c10: PASS <n>/<n>
  checks` or `FAIL ...`. No media file enters the repo.
- `null.mjs`: plan §10.2 "`null.mjs`" exactly (alignment at `contentStartSample − wavStartSample`, worst-channel
  `20·log10(rms(a−b)/rms(a))` over `[contentStart, contentEnd)`, the −60 dBFS floor, the live actions' silent windows
  printed; never a digest of float samples); writes `records/lane-c10/null.json`.
**Check:** `node --check` on both; the tree run of `no-input-injection.mjs` exits 0 (quote). Do not edit `lanes.md`.
**Notes:** "deferred to the main loop at close: run `node specs/krate-demo-phase10/evidence/lane-c10.mjs` (lane C10)
after lane B10".

### T043 [P] — The reference demo files (FR-064 to FR-066)

**Files:** new `apps/krate-demo/tests/fixtures/demo-files/profundum-reference/{demo.json,run-configuration.json,README.md}`;
new `apps/krate-demo/tests/fixtures/demo-files/fixture-reference/{demo.json,run-configuration.json,README.md}`; new
`apps/krate-demo/tests/unit/reference-files.test.ts`.
**Proves:** FR-064, FR-065, FR-066; DS14.

**Failing test first:** `reference-files.test.ts`, plan §3.14 "The FR-066 test" and §7.3 row FR-064 to FR-066: per
directory the snapshot (`fixture-reference/plugin-metadata.json`; Profundum's `../profundum/plugin-metadata.json`)
exists, else the case fails naming the path; its SHA-256 equals the README's; `validateDemo` on `demo.json` with that
snapshot, its hash, the snapshot's `build` as the plugin build, the reference `process` and no `pluginFacts` gives 0
errors; `readRunConfiguration` (T030) on the reference `run-configuration.json` is `ok`; the fixture file uses only
`output.gain` and notes and has ≥ 2 segments; Profundum has ≥ 3 segments, a set, a ramp, a sweep, a wait, notes, a
pattern or a chord, an entry preset and entry parameters, and exactly one mid-segment `load_preset`; the silence rule
from `resolveSegment` (every earlier note-off + 2000 ms and every earlier transition end < the load's cursor 3000; the
next note at 3900); the four DS14 values in every entry and set again after the load; the silent window equals the
README table; the Profundum `seeds` equal lane C9's Profundum `seeds` entry member for member
(`specs/krate-demo-phase9/evidence/lane-c9-takes.json:58-61`); `videoSize` 960 × 600 and 600 × 400.
**Implementation:** plan §3.14's two tables verbatim. Profundum README: every choice with its source line, the
release paragraph, and the Amp Release of `preset.resonant.glide_path` read from `tools/profundum_preset_defs.h:1643`
(the "Glide Path" definition; quote the line); if `600 + that release` exceeds 3000, lengthen the `wait` before the load
(never the rule) and update the tables. Fixture README: the SHA-256 and `build.pluginVersion` from
`evidence/records/fixture-snapshot.md` (correction 12). Both under `tests/fixtures/demo-files/`, which
`tools/lint-demo-plugin-names.js` skips (`SKIP_DIRS`, `:29`).
**Gate (ORCH).**

---

## G6 — The run loop and the command surface (parallel)

### T050 [P] — `run.ts` and `defaults.ts`: the run loop

**Files:** `apps/krate-demo/src/engine/{run,defaults}.ts`; `apps/krate-demo/src/engine/segment.ts` (`RunContext`
members only, rule 7 exception; and a fix a T050 case proves, with the case named in the notes); new
`apps/krate-demo/tests/unit/{engine-modes,engine-gate,engine-run-failures,engine-pause-abort,engine-run-events}.test.ts`.
**Proves:** FR-001 to FR-007, FR-013 to FR-018, FR-044 (the run level), FR-047, FR-048, FR-049 to FR-052 (the run
level), FR-053, FR-055, FR-056, FR-062, FR-070, FR-075, FR-077; SC-002, SC-006, SC-008, SC-011 (run), SC-018 (two-segment
sequence), SC-020 (engine half, run level), SC-021 (record), SC-022 (stage 2), SC-023 (runtime), SC-024, SC-026
(`window change re-runs on resume`), SC-004 / SC-028 run-level bars; PD7, PD16, PD22; correction 6's `run` mapping.

**Failing tests first** (fake-engine-host, scripted capture, `buildEngineProject`, fake timers; every case through
`createExecutionEngine({openHost, createCapture, clock, fs?, validate?, compile?}).run(request)`; plan §7.2 rows bind
each assertion):
- `engine-modes.test.ts`: SC-002 `dry run spawns nothing`, `--segment runs only it`, `full runs all in order`, `resume
  after action_failed runs segment 2 only`, `unknown segment exits 2 before a host`, `resume with segment is refused`
  (and `segments` with no ids, `dryRun` with `resume`: `EngineError('invalid_request')`); FR-014 `dry run outline`
  (pinned outline of the Profundum fixture); SC-024 `orphans forgotten on full run`, `…on resume`, `dry run forgets
  nothing`, `forget refused ends the run exit 4`; SC-026 `window change re-runs on resume`.
- `engine-gate.test.ts`: SC-006's nine cases (plan §7.2 row, every change written to the real `demo.json` by a fake's
  hook at the named moment, never keyed on a call count); SC-008 `stage 2 refuses on buses`; SC-022 `tailSamples
  reaches pluginInfo and stage 2`; SC-023 `compile gets the stage-2 object`, `a compile seam returning a hand-built
  CompiledDemo is refused` (also the real result of another `ValidatedDemo`; 0 `editor.open`, 0 `capture.start`, 0
  `schedule.upload`; dry run: no outline); FR-003 `input not current exits 6`, `recorder unavailable exits 6 before any
  spawn`, `bundle changed exits 6`; FR-007 `demo.json read only by inputs, compile and rehash` (`vi.mock` of `node:fs`
  and `node:fs/promises` with delegating wrappers counting reads keyed by `demo.json`'s resolved path, plan §3.11:
  1 + 1 + 3 in the retry scenario, 1 + 1 for a dry run); correction 6's four `recordValidation` refusals.
- `engine-run-failures.test.ts`: one case per SC-004 category with the run record `state` and the exit code; SC-028
  `crash every attempt` exit 4 and the later segment on a third session; FR-047 `configuration category from
  capture.start ends the run exit 6` (one case per the five take-level names); FR-016 later segments run after a
  non-run-ending failure; FR-041 `entry_state_failed`, later segments run.
- `engine-pause-abort.test.ts`: SC-020's engine half at the run level (`abort mid-take`: record `aborted`, exit 5, the
  lock gone, every cleanup step logged; `pause mid-take then continue`: a `paused` record state and event, no take
  while paused, `continued`, the segment completes, retries used 0 also with `retries: 0`; `abort while paused
  mid-segment`: 0 further `capture.start`, record `aborted`, exit 5, lock removed; `pause between segments`: no take
  ended, the next segment waits for `continue`); timings on the fake clock: `schedule.clear` and `transport.panic`
  ≤ 1000 ms after the call, recorder ended and loop stopped ≤ `quitGraceMs + 2000`.
- `engine-run-events.test.ts`: SC-018 `event sequence for two segments` (`toEqual(PINNED_TYPES)`); FR-048 `final
  state per outcome` and `stage-1 / lock_held write no record`; SC-011 `live lock refuses run` (exit 6, the line names
  the path and the pid, the listing unchanged) and `stale lock is recovered` by a run (the old record `interrupted`);
  SC-021's record half; FR-057 `listener that throws is a warning` (`listener_failed`).
**Implementation:** plan §3.4's sixteen steps, §3.9's run-level rows, correction 6; `defaults.ts` per plan §3.1
"Defaults (production)" (dynamic `import('../host/adapter.ts')` and `import('../capture/controller.ts')`, PD7); every exit
path after the lock through `finally { journal.flush(); removeLock() }`.
**Gate (ORCH).**

### T051 [P] — The `run` command surface

**Files:** `apps/krate-demo/src/cli/{run-command,usage,help}.ts`; delete `apps/krate-demo/src/cli/run-gate.ts`;
`apps/krate-demo/tests/helpers/import-graph.ts`; `apps/krate-demo/tests/unit/run-gate-cli.test.ts`; new
`apps/krate-demo/tests/unit/run-cli.test.ts`.
**Proves:** FR-061, FR-062, FR-063, FR-077 (CLI); SC-015's usage, help, flag, run-configuration and static-graph
cases; SC-018's `report text pinned` and `progress lines pinned`; SC-021's report half (rendering); PD7, PD12, PD13.

**Failing tests first:**
- `run-cli.test.ts` (in-process `runCli`, `buildEngineProject` projects, the fake launcher): `usage and help pinned`
  (`RUN_USAGE` equals plan §3.12's line; the help line equals plan §3.12 row `help.ts:14`); `missing --host` exit 2;
  `--dry-run --resume` and `--resume --segment x` exit 2 with no lock, 0 spawns, 0 files written (listing unchanged);
  `no run-configuration` exit 2 naming the file, no lock, 0 spawns; `invalid run-configuration names the pointer`
  (exit 2, `/audibleWindowMs`); `report text pinned` (`renderRunReport` on a fixture `RunRecord` with two segments,
  one completed and one failed with a finding and a `notifications_not_suppressed` warning `toBe(PINNED_REPORT)`);
  `progress lines pinned` (`progressLine` on each fixture event: one line per segment-level event, `null` for the
  others); `unknown stdin line text` (the exact line `krate-demo run: ignored stdin line 'foo' (pause, continue,
  abort)` from the line handler, unit level).
- `run-gate-cli.test.ts` (plan §7.5 row): `RUN_LINE` (`:21`) and the exit-3 case go; `RUN_USAGE` (`:22`) takes
  FR-061's line; the `:117-140` graph case is rewritten for `src/cli/run-command.ts` with `runtimeImportGraph(entry,
  {dynamic: false})` and the forbidden list `src/host/{launcher,client,adapter,index}.ts`,
  `src/capture/{controller,seams}.ts`, `src/metadata/index.ts`. (Its runtime companion, an invalid file through
  `runRunCommand` with 0 spawns, is T060's, since it needs the run loop.)
- `tests/helpers/import-graph.ts`: `runtimeImportGraph(entry, { dynamic: false })` follows static edges only (a case in
  `run-gate-cli.test.ts` shows a module reached only through `import()` is absent with `dynamic: false` and present
  without it).
**Implementation:** plan §3.13 flow steps 1 to 8 and §3.12's CLI rows (`usage.ts:17`, `:38` and `:84-88` with the four
options and the two refusals; `help.ts:14`); `runRunCommand` no longer delegates; `run-gate.ts` deleted (nothing imports
it); `readlineLines` (`node:readline` `createInterface`, `crlfDelay: Infinity`, a queue the iterator drains; `close()`
calls `rl.close()`) and `processSignals`; the stdin line handler and the signal binding of flow step 4 are written here
and exercised end to end by T060.
**Gate (ORCH).**

---

## G7 — The CLI against a real run (sequential)

### T060 — CLI controls and every CLI case that drives a run

**Files:** new `apps/krate-demo/tests/unit/run-cli-run.test.ts`; `apps/krate-demo/src/cli/run-command.ts` and
`apps/krate-demo/src/engine/{run,segment}.ts` only for a fix a T060 case proves (named in the notes).
**Proves:** FR-073, FR-062's codes through the CLI; SC-015's exit-code cases (0, 1, 4, 5, 6 including the two
`precondition after segment 1` cases); SC-018's stderr progress of a two-segment run; SC-020's CLI half; SC-021's
printed report.

**Failing test first** (in-process `runRunCommand(args, io, { engine: {openHost, createCapture, clock} })` with a
`CliIo` whose `stdinLines` is a test `LineSource` and whose `signals` is a test seam, the fakes and fake timers):
`each exit code` (0 completed; 1 stage-1 invalid, with 0 spawns: the runtime companion of plan §7.5; 4 a segment
failed; 5 aborted; 6 `precondition after segment 1 (demo changed)` and `(window_off_output)`: segment 1 stays
recorded, segment 2 and later `not_run`); `stdin pause/continue/abort` (the engine bars of SC-020, exit 5);
`unknown stdin line` (`foo`: exactly one stderr line, the run goes on to exit 0); `SIGINT seam` and `SIGBREAK seam`
(each aborts, exit 5); `production signal binding` (no `signals` in `io`: `process.listenerCount('SIGINT')` and
`('SIGBREAK')` are +1 during the run and back after; `process.emit('SIGINT')` during the run aborts it);
`progress of a two-segment run` (the stderr lines equal `PINNED_PROGRESS`); `report of a run with a notification
warning` (stdout holds `renderRunReport(record)` with the warning). Red where the binding or a code path is missing;
if every case passes at once, say so in the notes and quote the run (the binding was written test-first in T051).
**Implementation:** whatever the cases prove missing, in `run-command.ts` (flow steps 4 to 8) or the named engine file.
**Gate (ORCH).**

---

## G8 — Integration (sequential)

### T070 — CI workflow and the commit-gate mirror (written, NOT pushed)

**Files:** `.github/workflows/demo-ci.yml`; `tools/hooks/guard-ci-gates.js`.
**Proves:** plan §8's CI half; SC-017 is proven only by the CI run (lane CI).

**Failing check first:** `node tools/lint-gate-mirrors-ci.js` green before the edit; after editing only
`guard-ci-gates.js` it fails (it watches this entry), then green once `demo-ci.yml` matches.
**Implementation:** plan §8: in `demo-ci.yml`'s step `contract tests` (`:106-121`) the `node --test` line (`:110`)
gains `"contracts/execution/*.test.mjs"` at its end, and both description strings (`:111`, `:113`) name "execution"
("... catalog, capture and execution schema fixtures"). In `guard-ci-gates.js`'s `NODE_SUITES` entry `demo-ci.yml` /
`cwd: 'apps/krate-demo'` (`:124-127`) append `'contracts/execution/*.test.mjs'`. No other step changes:
`orchestrator-windows`' typecheck, lint and vitest steps pick the new files up by their globs, and `native-windows`
needs no change (no C++, SC-017).
**Gate (TOOL):** `node --check tools/hooks/guard-ci-gates.js`; `npx --yes yaml@2.6.1 valid <
.github/workflows/demo-ci.yml`; `node tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js`;
the three scope lints. Nothing is pushed; CI is the user's lane.

### T071 — `lanes.md` and the PENDING-CI list

**Files:** new `specs/krate-demo-phase10/evidence/lanes.md`.
**Proves:** the lane register the comply step and the main loop read (CC-lanes).

No code test. In Phase 9's form (`specs/krate-demo-phase9/evidence/lanes.md`: a header with the task, date, sources,
the phase base from `records/start.md`, the order, the shared preconditions; then per lane a Field | Value table: SC,
Why a lane, What the runner / user does first, Exact command, What it runs, Record, Pass, Status), one section per lane:
- **Lane B10: the phase build** (main loop, alone). SCs: none of its own; lane C10 checks against it. First: nothing
  else running; installs are OFF in `build/krate-demo-probes` (configured by T023) and checked first; the user unloads
  nothing (no system folder is written). Command `node specs/krate-demo-phase10/evidence/lane-b10-build.mjs`. Record
  `records/lane-b10/{build.log,result.json}`. Pass `lane-b10-build: PASS <n>/<n> checks`. Status `pending: lane B10`.
- **Lane C10: replay on the desktop** (main loop, unattended on the user's prepared desktop). SC-001, SC-003, SC-011
  (hard kill), SC-016, SC-019, SC-020 (real timings). First: the user unlocks the desktop and leaves it, turns Windows
  notifications off (Do Not Disturb; the application never changes it), makes sure the editor opens on the primary
  monitor, has FFmpeg on `PATH` or in `KRATE_DEMO_FFMPEG`; `npm ci` already run in `apps/krate-demo`; lane B10 passed
  for HEAD. Command `node specs/krate-demo-phase10/evidence/lane-c10.mjs`. Record `records/lane-c10/` (plan §10.2
  "Record"; listings local by `.gitignore:112`). Pass `lane-c10: PASS <n>/<n> checks`. If the controller state hash
  drifts after an editor was open (R1), the lane stops at `entry_state_failed` and the fix is a user ruling, never a
  relaxed bar. If step 6 leaves a `krate_demo_host.exe` or `ffmpeg.exe`, the lane stops and a code fix follows (plan
  §6.7), then B10 and C10 again. Status `pending: lane C10`.
- **Lane CI** (the user). SC-017. The user opens the roadmap-wide pull request into `main` (feature-branch pushes run
  no CI). Record: the job log lines quoted in `compliance.md`. Status `pending: CI`.
- **`## Order and stop rule`**: B10, then C10, then CI; C10 refuses unless B10's record names HEAD and its binaries
  still hash as recorded; a commit after B10 means B10 again; a failed lane stops the order, the cause is fixed in
  code, and the lanes re-run from B10. No bar is changed.
- **`## PENDING-CI`**: SC-017 only: `demo-ci.yml` job `orchestrator-windows` steps "typecheck", "lint", "vitest"
  (`::notice` "vitest run passed (<n> tests, none skipped)"), "contract tests" (its notice naming `execution`, 0
  failures, none skipped), "no-ai self-test", "no-ai check", "plugin-names self-test", "plugin-names check"; `ci.yml`
  "Commit gate mirrors CI lint" (`ci.yml:467`). `native-windows` is unchanged (no C++). Every case runs locally first
  (the gates); only CI proves the CI notices.
- **`## Not needed by this phase`**: pluginval, `tools/gen-screenshots.js`, voice files, an authoring trial, the CPU
  lane (spec :1195; no plugin code changes, plan §9).
Every SC cited with its `spec.md` line; every script with its file.
**Gate:** none of its own (a `specs/` file).

### T072 — Closing: placeholders, repo lints, scans and the record

**Files:** new `specs/krate-demo-phase10/evidence/records/closing.md`; `apps/krate-demo/src/engine/errors.ts` (only to
remove the `notImplemented` helper once nothing uses it).
**Proves:** SC-014, the scope fence (rule 1), placeholder removal, correction 3.

No code test. From the repo root, each command's last line quoted in `closing.md`:
1. **Placeholders:** `grep -rn "not implemented yet" apps/krate-demo/src apps/krate-demo/contracts/execution` prints
   nothing; remove `notImplemented` from `errors.ts`; from `apps/krate-demo`: `npm run typecheck`, `npm run lint`.
2. `node tools/lint-serial-test-runs.js`; `node tools/lint-test-scope.js`; `node tools/lint-tidy-scope.js`;
   `node tools/lint-float-bit-goldens.js`; `node tools/lint-gate-mirrors-ci.js`. `node tools/lint-odr.js`: not
   applicable (no C++ changed; record the reason). The plugin lints (`lint-plugin-editor-baseline.js`,
   `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`): not applicable (no file under `plugins/`
   changed); record the reason.
3. **SC-014:** `node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test` and the tree run;
   `node tools/lint-demo-no-ai.js --self-test`; `node tools/lint-demo-no-ai.js` (`RECORDER_ALLOWANCE` still `[]`,
   `tools/lint-demo-no-ai.js:71`); `node tools/lint-demo-plugin-names.js --self-test`;
   `node tools/lint-demo-plugin-names.js`.
4. **Correction 3:** `git check-ignore -v specs/krate-demo-phase10/evidence/records/lane-c10/listing-before.json`
   names `.gitignore:112`.
5. **Scope fence:** `git status --porcelain=v1 --untracked-files=all` and `git diff --name-only <phase base>` listed;
   every path inside rule 1's fence; none under `plugins/`, `dsp/`, root `tests/`, `apps/krate-demo/host/`,
   `apps/krate-demo/fixture-plugin/`, `apps/krate-demo/contracts/demo-file/`, `apps/krate-demo/src/capture/`.
6. `## Deferred to the main loop at close`: lane B10, then lane C10; the user's lane CI (the roadmap pull request).
Any red here is fixed in this task when it is in a file of rule 1's fence and the fix is a one-file change it can test
(else returned **blocked** naming it).
**Gate (ORCH + TOOL, closing):** the last group runs every lane the phase touched.

---

## Notes for the comply step

- Every SC row cites the case name and the gate log line that proved it; SC-001, SC-003, SC-016, SC-019, SC-011's hard
  kill and SC-020's real timings stay `pending-lane` (lane C10) until `records/lane-c10/` exists; SC-017 is
  `pending: CI`.
- Correction 10 moved plan §7.2 cases between files; the comply step finds each case in the file correction 10 names,
  with every assertion of the plan row.
- Correction 6 (the `run` mapping of a refused `recordValidation`) and correction 7 (`resolveStartValues` without
  `baselineSha256`) are this list's decisions where the plan was silent; name them.
- Plan §12's Q1 to Q6 were built to their defaults unless `records/start.md` "## Rulings" says otherwise.
