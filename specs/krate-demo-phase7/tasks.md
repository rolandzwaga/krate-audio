# Tasks: Krate Demo Phase 7, the Demo File Format, its Validator and the Schedule Compiler

**Spec:** `specs/krate-demo-phase7/spec.md` (DS1 to DS19, FR-001 to FR-074, SC-001 to SC-028, Clarifications Q1 to Q8
of 2026-12-18). **Plan:** `specs/krate-demo-phase7/plan.md` (§1 build order G1 to G9, PD1 to PD20, §3 module design
3.1 to 3.19, §4 contracts and schema fragments, §6 safety, §7 test plan, §8 build integration, §10 lanes, §11 risks
R1 to R12, §13 decisions 1 to 3).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 7 (:1063-1155, "Does NOT: execute anything" :1155); Decisions log
(:46-99, binding); Cross-Cutting Constraints (:2101-2160); Removed or Moved by Ruling (:2060-2099).
**Date:** 2026-12-18. **Branch:** `feat/krate-demo`. HEAD at writing: `817719021` (only `specs/krate-demo-phase7/`
untracked). **Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15).

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time: each task creates new files or edits
  only files that no other task of that group touches, and no [P] task edits a shared file (`package.json`, a
  tsconfig, the eslint config, a vitest config, a barrel `index.ts`, a CI workflow, a commit-gate hook, `.gitattributes`,
  an entry file such as `src/cli/run.ts`). Where a [P] task edits an existing file, its **Files** line names it and no
  other task of its group touches it (the Phase 6 precedent, `specs/krate-demo-phase6/tasks.md` "How to read this
  file"). Every other group is **sequential**.
- Each task section is the executor's binding instruction: files, the failing test to write first (file, case names,
  assertions), the implementation, and the lane that verifies it. Where `plan.md` holds a signature block, a table, a
  JSON shape or a PD, the task names it and **that plan text binds the task as if copied here**. A task never changes
  an FR or an SC.
- **Canonical order: failing test → implement → zero warnings → tests pass.** The scaffold (T002) freezes every new
  exported TypeScript signature with placeholder bodies that throw `new Error('not implemented yet (T0xx)')` naming
  the owning task (or, for the seven semantic family modules, return no findings, see correction 1), and makes every
  edit to a shared file this phase needs. After G2 each module task writes its own test file first, runs it red (by a
  placeholder's throw or an assertion, never a type error), then implements.
- **No probe** in this phase: nothing the roadmap calls a probe, no entry in `specs/krate-demo/probes/results.md`.
- **No C++** is added or changed (plan §7.4, §8.2): no CMake, no clang-tidy target, no scan-root extension of
  `tools/affected-tests.js`, `tools/tidy-changed-files.js` or `tools/header-consumers.js` (the first C++ test
  executable under `apps/krate-demo/` was Phase 5's), no ODR search (plan §12: no C++ type is added).
- **No file under `plugins/` changes** (plan §9). No plugin is built, loaded or started anywhere in this phase, in a
  gate or in a lane (roadmap :1155).
- Never commit, never push, never trigger CI. The main loop commits; the user pushes and opens the roadmap-wide pull
  request.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** EMPTY. **`test_targets`:** EMPTY. **`plugins_touched`:** EMPTY. No task's file list holds a
  `plugins/`, `dsp/`, root `tests/`, C++ or CMake path, so `touchesNative` (`.claude/workflows/krate-demo-phase.js:614`)
  is false for every group: the NATIVE lane does not run. Every group touches `apps/krate-demo/` (the ORCH lane,
  `:615`); G10's T080 touches `.github/` and `tools/hooks/` (the TOOLING lane, `:616`).
- **Parallel groups:** G3, G4, G5, G7, G8 and G9 are `parallel=true`; their file lists are pairwise disjoint within
  each group (checked when this file was written; the "fix ownership" lines of G7 and G8 assign every existing module
  a task may need to repair to exactly one task of the group). G1, G2, G6 and G10 are sequential (G6 has one task).
- **Build tree:** none. No gate and no lane of this phase builds anything.
- **Planned stops** (each returns **blocked** naming the reason, having written nothing further): T001 (a non-clean
  working tree outside `specs/krate-demo-phase7/`, or a name-check hit); any task that needs a frozen signature or the
  frozen demo-file schema changed (rules 7 and 9); a G8 task whose red needs an edit to a module it does not own
  (correction 10).

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change: `apps/krate-demo/package.json` (T002 only); `.gitattributes` (T002 only);
   `apps/krate-demo/src/{validator,engine}/**`; `apps/krate-demo/src/cli/{run,usage,stubs,help,validation-inputs,validate,run-gate}.ts`;
   `apps/krate-demo/src/project/{parts,record,errors}.ts`; `apps/krate-demo/contracts/{demo-file,validation-report}/**`
   (new); `apps/krate-demo/authoring/FORMAT.md` (new); `apps/krate-demo/tests/{unit,helpers}/**`;
   `apps/krate-demo/tests/fixtures/demo-files/**` (new); `.github/workflows/demo-ci.yml` and
   `tools/hooks/guard-ci-gates.js` (T080 only); `specs/krate-demo-phase7/**`. Never: anything under `plugins/`, `dsp/`,
   root `tests/`, `extern/`, `cmake/`, other `tools/` files, `apps/krate-demo/{host,fixture-plugin,probes,patterns}/`,
   `apps/krate-demo/src/{host,metadata,presentation,capture,narration,assembly,authoring}/` (`src/host/transitions.ts`
   and `midi.ts` are reused unchanged, spec "Existing repo pieces"), `apps/krate-demo/contracts/{presentation,host-protocol,host-session,project,plugin-metadata,midi-pattern}/`,
   `tsconfig.json`, `vitest*.config.ts`, `eslint.config.mjs`, `specs/krate-demo-phase{1..6}/`, `specs/krate-demo/`.
2. **Never the user's real setup.** Nothing loads a plugin or starts a host. Every test writes only under `os.tmpdir()`
   through `useTempDir` (`apps/krate-demo/tests/helpers/temp-dir.ts:55`) and removes what it made; CLI tests run with
   the system VST3 roots pointed at stubs (`tests/helpers/vst3-stubs.ts`, as `tests/unit/cli.test.ts` does). No test
   writes into the repo tree: the pinned `.txt` renderings are written only by `npm run pin:reports` (T070, PD13), run
   deliberately by the task that owns the pins. Nothing reads or writes `%PROGRAMDATA%`, a system plug-in folder or the
   user's settings; no editor opens, so no remembered zoom is touched. Agent scratch under `F:/tmp/krate-demo-phase7/`,
   gate logs under `F:/tmp/gate/krate-demo-phase7/`.
3. **Never a lane that needs the user or the main loop.** This phase has one such lane, lane CI (the user opens the
   pull request). No agent pushes, triggers CI, builds a plugin bundle, runs pluginval, `tools/gen-screenshots.js`,
   `tools/run-cpu-tests.js`, a recorder or an LLM.
4. **No AI inside, no network.** No model, speech or MCP package or call; no new dependency at all (plan §5, FR-074,
   SC-018); no `fetch`, `node:http(s)`, `node:net`, `node:tls`, `node:dgram`, `node:dns` in any `.ts` or `.mjs` file. No
   exported name or path under `src/` holds a word starting with `ingest`, `planner`, `prompt`, `llm`, `tts`, `speech`,
   `approval`, `approve` or `mcp` (`tests/unit/source-scan.test.ts:119`). No plugin name in `src/`, `authoring/` or a
   `*.schema.json` (`npm run check:plugin-names`, `tools/lint-demo-plugin-names.js:9-12`); plugin facts live in
   `tests/fixtures/` only.
5. **Semantic, never positional.** No member of any schema, type, report or fixture of this phase holds a screen
   coordinate, a size, a rect or a window position. No rule identifies meaning by array position (FR-034): links are by
   ID.
6. **Zero warnings.** `tsc` strict (`npm run typecheck`), `eslint . --max-warnings 0` (`npm run lint`). Never a
   suppression without a one-line reason on the same line (`// eslint-disable-next-line <rule> -- <reason>`;
   `tests/unit/package.test.ts:156` scans for it). Floats compared with tolerances (`toBeCloseTo(x, 12)`,
   `Math.abs(a - b) <= 1e-6`), never by a bit-exact digest over float samples. vitest: no `.skip`, `.only`, `.todo`,
   `skipIf`, `runIf`.
7. **Frozen signatures.** After G2 every exported signature under `src/validator/`, `src/engine/`, the three new
   `src/cli/` modules and `tests/helpers/{demo-files,strip-comments}.ts` is frozen (plan §3 as amended by the
   corrections below). A task adds private helpers in its own files freely; a change to a frozen signature is STOP
   AND SURFACE (return blocked naming the signature and the reason), never an edit of another task's file.
8. **One heavy job at a time.** A [P] task runs only light commands on its own files, from `apps/krate-demo`:
   `npx tsc --noEmit -p tsconfig.json`, `npx eslint <its files> --max-warnings 0`, `npx vitest run <its test files>`
   (with `-t "<name>$"` where the task says so), `node --test <its .mjs>`. Never `npm ci`, never a build, never the
   whole vitest suite (the group's gate runs it).
9. **The schema and `FORMAT.md` move together; the schema is frozen after G3.** T010 writes
   `contracts/demo-file/demo-file.schema.json`, the `FORMAT.md` field reference and its sync cases in one task. After
   G3 a change to the demo-file schema is STOP AND SURFACE (return blocked naming the change and why); the remediation
   that makes it edits `FORMAT.md`'s field reference and every `<!-- example -->` block in the same step, and
   `tests/unit/format-doc.test.ts` must stay green (roadmap :2111-2112, plan §4).
10. **One parameter path; the validator is pure.** Everything under `src/validator/` is synchronous and pure: no file,
    network, clock or host access (FR-020). `compile` reads exactly one file (`options.demoFilePath`). No JSON-RPC
    method, host protocol message, presentation operation or plugin parameter is added or changed.
11. **Version checks where read.** `validateDemo` checks `schemaVersion` before the schema (FR-021 step 3);
    `checkValidationReport` checks the report's `schemaVersion` before its shape (FR-062); the presentation intake
    checks `apiVersion.major` before the response shape (PD19); `readSnapshot` keeps its own check
    (`src/metadata/snapshot.ts:60`).

### Lanes (referenced by every task)

- **Orchestrator lane (ORCH)** (`krate-demo-phase.js:633-644`), from `apps/krate-demo`: `npm ci`, `npm run typecheck`,
  `npm run lint`, `npx vitest run` (the whole suite: every changed file is orchestrator code, plan §8.4),
  `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`. Opt-in files (`tests/host-real/`) are
  never collected (`vitest.config.ts` includes `tests/unit/**/*.test.ts` only); this phase adds none.
- **Native lane:** not reached (no C++, no `plugins/` path). The closing task records that the plugin lints and
  `tools/lint-odr.js` are not applicable.
- **Tooling lane** (`:690-697`), for T080: `node --check tools/hooks/guard-ci-gates.js`;
  `npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`; `node tools/lint-gate-mirrors-ci.js --self-test` and
  `node tools/lint-gate-mirrors-ci.js`; `node tools/lint-serial-test-runs.js`; `node tools/lint-test-scope.js`;
  `node tools/lint-tidy-scope.js`.
- **Lanes no agent runs:** lane CI (the user), SC-020 and the CI re-run of every ORCH case. Registered in
  `specs/krate-demo-phase7/evidence/lanes.md` (T081).

### Decisions this task list assumes (plan §13, each the plan's default; the user may overrule)

| # | Assumed | Tasks it reaches |
|---|---|---|
| 1 | PD10: the text rendering keeps DS16's order (findings, review items, then the outline); `validate` prints it unchanged (SC-013 holds) | T015, T062, T070 |
| 2 | PD11: SC-004 (h) uses a 2500 ms gap after the last note-off (valid without `pluginFacts`) and a 3 s tail (`tailSamples` 144000 at 48 kHz) on the second validation | T059 |
| 3 | PD9: a `not_a_step_value` step list over 32 entries is cut to the 8 nearest steps plus `more`; 32 or fewer steps are listed in full | T013, T051 |

### Corrections to the plan made in this task list (binding; no FR or SC changes, every assertion kept)

1. **The semantic rules are split into seven family modules** behind `semantic.ts`, so nine rule families are built
   at once with disjoint files: `src/validator/semantic-input.ts` (types only: `ResolvedContext`, `SemanticInput`,
   `FamilyInput`), `semantic-identity.ts` (DS14), `semantic-parameters.ts` (FR-023), `semantic-references.ts`
   (FR-024, FR-030 `unknown_reference`, `unknown_feature`), `semantic-midi.ts` (FR-025 element rules),
   `semantic-host.ts` (FR-028, FR-029), `semantic-segments.ts` (FR-026 cross-segment rules, FR-027) and
   `semantic-narration.ts` (FR-030 narration rules and review items). `semantic.ts` keeps plan 3.10's
   `semanticFindings` signature and calls them. Their scaffold placeholders return no findings (never throw), so the
   validator runs end to end while the families are built.
2. **A presentation intake module** `src/validator/presentation-intake.ts` holds PD19's decision (absent / refused
   with a reason / accepted with its identity). `gate.ts` binds the identity (T040); `semantic-host.ts` emits the
   findings (T054). `PresentationSchemaIdentity` is declared there and re-exported from `gate.ts`.
3. **`tables()` lives in `src/validator/tables.ts`** (T024); `src/validator/index.ts` delegates, so the barrel is final
   in the scaffold.
4. **`ACTION_KINDS`** (the 22 `{ type, action? }` pairs of DS2 and DS13) is exported from `src/validator/types.ts`
   beside `TIMING_CLASS`, whose signature is `(a: { readonly type: ActionType; readonly action?: string }) =>
   TimingClass | null` (plan 3.1 returns `TimingClass`, but `wait` has none: plan 3.1 text, 3.8 and 3.15 use
   `TimingClass | null`). `tables()` and the `FORMAT.md` timing-class case enumerate `ACTION_KINDS`.
5. **`finding()` takes an optional `phase`** (PD17's semantic-phase `schema_violation`). The phase is kept in a
   module-private `WeakMap<Finding, RulePhase>` inside `findings.ts`, never as a member, so the report's finding form
   stays closed; `compareFindings` reads it, else the registry phase. `findings.ts` also exports
   `reviewItem(rule, path, parts)`.
6. **`report.ts` also exports `outlineOf`** (the DS16 / FR-046 outline from the resolved segments and the file's
   shots), so the gate and the tests build the outline one way.
7. **The plan's `validator-rules.test.ts` named cases move to per-family files** so parallel tasks own disjoint test
   files: SC-002 and the registry form → `validator-registry.test.ts` (T013); FR-040 tables → `validator-tables.test.ts`
   (T024); encoding, SC-007's `schemaVersion` cases, issuance and binding → `validator-intake.test.ts` (T040); SC-007's
   plugin-version case → `validator-identity.test.ts` (T050); SC-028 and `PD9 osc.octave steps are cut` →
   `validator-parameters.test.ts` (T051); PD19 → `validator-host.test.ts` (T054); SC-010 and SC-027 →
   `validator-narration.test.ts` (T056); SC-024 → `validator-timeline-rules.test.ts` (T057); SC-025 →
   `validator-quality-rules.test.ts` (T058); R9's maximal file → `validator-shapes.test.ts` (T063); "the example snapshot
   is schema-valid" → `demo-fixtures.test.ts` (T003). `validator-rules.test.ts` keeps SC-001, the `needsContext`
   agreement and SC-006's finding form (T040). The plan's `limits-schema.test.ts` is split: the demo-file bounds stay
   there (T010), the report schema's `limits` case goes to `validation-report-limits.test.ts` (T011). `failureOutcome`
   gets its own `failure.test.ts` on a hand-built `CompiledDemo` (T023); SC-005 (6) on a really compiled file stays in
   `timeline.test.ts` (T059).
8. **A rule fixture's `context.json` may hold per-fixture sections:** `{ <shared members>, "accept"?: {...},
   "reject"?: {...}, "flagged"?: {...} }`, members `presentationSchema` (a path relative to
   `tests/fixtures/demo-files/`), `pluginFacts`, `runConfiguration`, `pluginBuild`; a section's members override the
   shared ones for that fixture. FR-070 itself needs it (`run_configuration_unsupported`: accept at 88200 Hz, reject at
   50000 Hz); `plugin_has_no_audio_output` needs it too (its rule fires on the context alone).
9. **The shared test helper and the example fixture tree are written in G2 (T003)**, before every consumer, and the
   source-scan comment stripper moves to `tests/helpers/strip-comments.ts` (behaviour unchanged) so T059 and T062 can
   use it (plan 7.2 `gate.test.ts` "with the source-scan comment stripper").
10. **Fix ownership after the families.** In G7 and G8 an existing module may be repaired only by the task named on its
    "fix ownership" line; a red that needs another module is returned **blocked** naming the module and the failing
    case (the gate's remediation round repairs it).
11. **Pins last.** Every `reject.txt` / `flagged.txt`, `profundum/report.txt` and `cap/over-200.txt` is written in G9
    (T070) by `npm run pin:reports`, after every task that can change a message or the rendering. Families write only
    `accept.json`, `reject.json` / `flagged.json`, `expect.json` and `context.json`.
12. **The example snapshot has two more continuous automatable parameters** than plan 3.19 lists (`amp.level`,
    `env.attack`) and one scenario hint, so SC-025 has five distinct settable parameters without a stepped or
    non-automatable one, and a `{catalog}` reference to a scenario hint is testable (plan 3.7 `allIds`).
13. **Report paths of findings without a natural member** (FR-042, SC-006: every pointer resolves, `value` present
    when the member exists): `run_configuration_unsupported` and `plugin_has_no_audio_output` point at `/pluginId`;
    `plugin_has_no_event_input` at the first note-producing action; a segment-duration `duration_out_of_limits` at
    `/segments/<i>/id`; the run-duration limit at the last segment's `/startTimeMs`; `run_differs_from_target` at
    `/targetDurationMs`. Each message names the computed quantity and the limit.

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red | Green from |
|---|---|---|
| G1 | none (records only) | |
| G2 | `npm run test:contracts`: the two placeholder files `contracts/demo-file/demo-file-contract.test.mjs` and `contracts/validation-report/validation-report-contract.test.mjs`, each one `test` failing with `not implemented yet (T010)` / `(T011)` (T002 step 2) | G3 (T010, T011) |
| G3, G4, G5 | none | |
| G6 | vitest `tests/unit/validator-rules.test.ts`: the 56 cases `SC-001 <ruleId>` (no rule fixture directory exists before G7) and `SC-006 finding form over every fixture finding` (it requires at least one reject fixture) | G7 (T050 to T058) |
| G7, G8, G9, G10 | none | |

Any other red is a real red.

---

## Dependency overview

```
G1  (seq)  T001 phase base, name check
G2  (seq)  T002 scaffold (package.json, .gitattributes, every src/validator + src/engine signature, the barrels,
                CLI dispatch with placeholder commands, interfaces/cli/metadata-cli test rows, contract placeholders)
           T003 tests/helpers/demo-files.ts + strip-comments.ts + the example fixture tree (example_synth)
G3  [P]    T010 demo-file schema + contract fixtures + FORMAT.md field reference + format-doc (field half) + limits-schema
           T011 validation-report schema + contract fixtures   T012 host profile (SC-017)
           T013 rule registry + pointer + findings + ACTION_KINDS / TIMING_CLASS (SC-002)
           T014 catalog index   T015 text rendering   T016 parts.ts entry (FR-063, SC-016)
G4  [P]    T020 schemas.ts   T021 report.ts + outlineOf   T022 timeline.ts (SC-005 resolver points)
           T023 failure.ts   T024 tables.ts (FR-040)
G5  [P]    T030 schema-findings.ts (PD3)   T031 semantic.ts orchestrator (PD8)   T032 quality.ts (DS19)
           T033 record.ts report check + checkGate + fixture-project report (FR-062, SC-015)
G6  (seq)  T040 gate.ts validateDemo + presentation intake + validator-rules harness (SC-001 red until G7)
G7  [P]    T050 intake & identity  T051 parameters  T052 references  T053 MIDI  T054 host & presentation
           T055 segments & durations  T056 narration  T057 timeline fixtures  T058 quality fixtures
           T059 compile.ts + gate.test.ts (SC-004) + compile.test.ts + timeline compile points
G8  [P]    T060 Profundum fixture + mutations + SC-012   T061 FORMAT.md complete   T062 CLI validate / run
           T063 SC-008 shapes + DS3 aliases + maximal file
G9  [P]    T070 pin script + every pinned rendering + report-text.test.ts   T071 package.test.ts SC-018
G10 (seq)  T080 CI workflow + gate mirror (written, NOT pushed)   T081 lanes.md + PENDING-CI   T082 closing lints
           ── the user: lane CI (the roadmap-wide pull request) ──
```

### SC → task map

| SC | Gate task(s) | Lane | SC | Gate task(s) | Lane |
|---|---|---|---|---|---|
| SC-001 | T040 (harness), T050 to T058 (fixtures) | | SC-015 | T033 | |
| SC-002 | T013 | | SC-016 | T016 | |
| SC-003 | T060 | | SC-017 | T012 | |
| SC-004 | T059 | | SC-018 | T071, T082 (`check:no-ai`, `check:plugin-names`) | |
| SC-005 | T022 (2, 3, 4, 5a, 5b, 5c, 7a, 7b), T059 (1, 6), T023 | | SC-019 | withdrawn (spec) | |
| SC-006 | T040 (form), T070 (pins, the 200 cap) | | SC-020 | T080 (written) | CI |
| SC-007 | T040 (`schemaVersion`), T050 (plugin version) | | SC-021 | T022 (resolution), T059 (compile) | |
| SC-008 | T063 | | SC-022 | T059 | |
| SC-009 | T010 (field reference), T061 (the rest) | | SC-023 | T070 | |
| SC-010 | T056 | | SC-024 | T057 | |
| SC-011 | T011 (contract), T040 (per fixture), T070 (every report) | | SC-025 | T058 | |
| SC-012 | T060 | | SC-026 | T010 (schema), T059 (compile) | |
| SC-013 | T062 | | SC-027 | T010 (contract), T056 (validator) | |
| SC-014 | T062 | | SC-028 | T051 | |

---

## G1 — Phase start (sequential)

### T001 — Phase base and name check

**Files:** new `specs/krate-demo-phase7/evidence/records/start.md`.
**Proves:** the phase base the comply step and `lanes.md` cite (plan header "records its phase base").

No test (records, not code). From the repository root, before any other task:
1. **Planned stop check.** `git status --porcelain=v1 --untracked-files=all` must print only lines under
   `specs/krate-demo-phase7/`. Otherwise STOP AND SURFACE.
2. `git rev-parse HEAD` → the phase base (the parent of Phase 7's first commit; the main loop commits after the build
   stage). `node --version`, `npm --version`, and `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"`
   (must print `8.20.0`, plan §5; anything else: STOP AND SURFACE).
3. **Name check (plan §12, extended by corrections 1 to 6).** From `apps/krate-demo`:
   `grep -rn "ValidationReport\|ValidatedDemo\|interface Finding\|EngineError\|CompiledDemo\|RunConfiguration\|ValidationContext\|PresentationIntake\|ResolvedContext\|FamilyInput\|ACTION_KINDS\|AuthoringTables\|HostProfile\|CatalogIndex" src tests`
   must print nothing. Any hit: STOP AND SURFACE.

Write `start.md` with sections `## Phase base: <40-hex sha>` (the exact line form Phase 5's `phaseBase()` reads,
`specs/krate-demo-phase5/evidence/lane-common.mjs:48-53`), `## Starting status` (fenced), `## Tools`, `## Name check`
(command and output), `## Date`.
**Gate:** none (a `specs/` record).

---

## G2 — Scaffold (sequential)

### T002 — Scaffold: every frozen signature and every shared-file edit

**Files:** `apps/krate-demo/package.json`; `.gitattributes`;
new `apps/krate-demo/contracts/demo-file/demo-file-contract.test.mjs`,
new `apps/krate-demo/contracts/validation-report/validation-report-contract.test.mjs` (placeholders);
new `apps/krate-demo/src/validator/{types,limits,rules,host-profile,schemas,pointer,findings,catalog,timeline,schema-findings,semantic-input,semantic,semantic-identity,semantic-parameters,semantic-references,semantic-midi,semantic-host,semantic-segments,semantic-narration,quality,report,render-text,presentation-intake,gate,tables}.ts`;
`apps/krate-demo/src/validator/index.ts`;
new `apps/krate-demo/src/engine/{errors,compile,failure}.ts`; `apps/krate-demo/src/engine/index.ts`;
new `apps/krate-demo/src/cli/{validation-inputs,validate,run-gate}.ts`;
`apps/krate-demo/src/cli/{run,usage,stubs,help}.ts`;
`apps/krate-demo/tests/unit/{interfaces,cli,metadata-cli}.test.ts`.
**Proves:** nothing new by itself; it keeps every Phase 4 to 6 case green while freezing the signatures G3 to G8
implement against.

**Failing tests first:**
- `tests/unit/interfaces.test.ts`: `MARKER_ONLY` (`:43`) also excludes `validator` and `engine`; the doc-comment case's
  `'defines its operations'` expectation (`:74`) also exempts `validator` (its comment now describes the built
  validator; `engine` keeps the phrase: Phase 10 defines its operations, plan 3.16); the type rows (`:82-85`) become
  `expectTypeOf<keyof DemoFileValidator>().toEqualTypeOf<'component' | 'validate' | 'renderText' | 'tables'>()` and
  `expectTypeOf<keyof ExecutionEngine>().toEqualTypeOf<'component' | 'compile'>()`, the `component` rows unchanged.
- `tests/unit/cli.test.ts`: `STUBS` (`:15-23`) loses the `['validate', 7]` and `['run', 10]` rows (FR-061); `NINE`
  (`:25`) unchanged. `tests/unit/metadata-cli.test.ts`: its hand copy `STUBS` (`:23-31`) loses the same two rows and
  the case at `:131` is renamed `'the five stubs still exit 3 with their lines'` (its loop unchanged).
Run `npx vitest run tests/unit/interfaces.test.ts tests/unit/cli.test.ts tests/unit/metadata-cli.test.ts`: red on the
interface type and marker rows (the stub tables only shrink, so they stay green; they turn red if step 11 below
breaks the remaining stubs or the help lines).

**Implementation:**
1. `package.json`: `test:contracts` (`:13`) gains `\"contracts/demo-file/*.test.mjs\" \"contracts/validation-report/*.test.mjs\"`
   at its end; a new script `"pin:reports": "node tests/helpers/pin-report-texts.ts"` (PD13; never run by a gate).
   Nothing else changes (SC-018).
2. The two placeholder contract tests: each `import { test } from 'node:test'; import assert from 'node:assert/strict';
   test('placeholder', () => { assert.fail('not implemented yet (T010)'); });` (`T011` in the report one), so
   `tests/unit/contract-globs.test.ts:49` finds a file per glob. Expected red in `test:contracts` until G3.
3. `.gitattributes`: append `apps/krate-demo/tests/fixtures/demo-files/** text eol=lf` with a one-line comment naming
   PD13 (the precedent `.gitattributes:42-44`).
4. `src/validator/types.ts`: complete, plan 3.1, with correction 4: `ACTION_KINDS` (22 entries, in the order of
   DS2's table: `set_parameter`, `sweep_parameter`, `wait`, `midi` × `play_note`, `play_chord`, `play_events`,
   `play_pattern`, `load_preset`, `select_page`, `presentation` × the ten element actions then the two element-less
   ones, `capture_marker`) is real data; `TIMING_CLASS` is a placeholder throwing `(T013)`.
5. `src/validator/limits.ts`: complete, plan 3.2 verbatim (data; `limits-schema.test.ts` checks it in T010).
6. `src/validator/rules.ts`: `RuleId` (the 56 IDs of plan 3.3, a string-literal union), `Severity`, `RulePhase`,
   `RuleDef` complete; `export const RULES: readonly RuleDef[] = [];` and `ruleOf` throwing `(T013)`.
7. `src/validator/host-profile.ts`: plan 3.4's types complete; `HOST_PROFILE` and `DEFAULT_RUN_CONFIGURATION` with
   plan 3.4's real values (noteOn / noteOff supported; controlChange / pitchBend unsupported; 44100, 48000, 88200,
   96000, 176400, 192000; block 32 to 4096; rung 1; `pageSelection: false`; 48000 / 256 / `'stereo'`), not frozen yet
   (T012 adds the deep freeze, test first).
8. Placeholders, each exporting exactly its plan signature with bodies `throw new Error('not implemented yet (T0xx)')`
   and every unused parameter prefixed `_`:
   - `pointer.ts` (3.6; T013); `findings.ts` (3.6 with correction 5: `Allowed`, `Finding`, `ReviewItem`,
     `RunTimeFinding` (DS16 form, `ruleId: 'action_failed'`, `severity: 'error'`) complete; `finding(rule, path,
     parts: { value?; allowed; message; fixHint?; phase?: RulePhase })`, `reviewItem(rule, path, parts: { value?;
     allowed; message; fixHint?; narrationId: string; reason?: string })`, `nearestIds`, `nearestSteps`,
     `compareFindings` placeholders; T013);
   - `catalog.ts` (3.7; T014); `timeline.ts` (3.8; every interface complete; `releaseModel`, `resolveSegment`,
     `timelineFindings` placeholders; T022); `schemas.ts` (3.5; T020; `SchemaIssue` re-exported as a type from
     `src/metadata/schemas.ts:11`); `schema-findings.ts` (3.9; T030);
   - `semantic-input.ts` (correction 1), types only:
     `ResolvedContext { snapshot: Snapshot; snapshotSha256: string; pluginBuild: { pluginVersion: string; bundleSha256: string }; hostProfile: HostProfile; runConfiguration: RunConfiguration; presentation: PresentationIntake; pluginFacts?: PluginFacts; release: ReleaseModel }`,
     `SemanticInput { doc: DemoFile; catalog: CatalogIndex; context: ResolvedContext; valid: (ptr: string) => boolean }`
     (plan 3.10), `FamilyInput extends SemanticInput { segments: readonly ResolvedSegment[] }` (the resolved segments,
     each carrying its `index`), all members `readonly`;
   - `semantic.ts` (3.10, `semanticFindings`, re-exporting `SemanticInput` as a type; T031);
   - the seven family modules (correction 1), each `export function <name>(input: FamilyInput): readonly Finding[]`
     returning `[]`, with a one-line comment naming its owner: `identityFindings` (T050), `parameterFindings` (T051),
     `referenceFindings` (T052), `midiFindings` (T053), `hostFindings` (T054), `segmentFindings` (T055); and
     `narrationFindings(input: FamilyInput): { readonly findings: readonly Finding[]; readonly reviewItems: readonly ReviewItem[] }`
     returning both empty (T056);
   - `quality.ts` (3.11; T032); `report.ts` (3.12 types complete, with correction 6
     `outlineOf(doc: DemoFile, segments: readonly ResolvedSegment[], valid: (ptr: string) => boolean): readonly OutlineSegment[]`;
     `buildReport`, `serializeReport`, `outlineOf` placeholders; T021); `render-text.ts` (3.13; T015);
   - `presentation-intake.ts` (correction 2): `PresentationSchemaIdentity { pluginId; schemaRevision; schemaGeneration }`
     (plan 3.14), `AcceptedPresentationSchema` (the success-response members `contracts/presentation/get-presentation-schema.schema.json`
     `#/$defs/response` declares, read-only, `elements` with their `id`, `type` and allowed actions, and
     `highlightStyles`; copy the member names from the schema file),
     `PresentationIntake = { status: 'absent' } | { status: 'refused'; reason: string } | { status: 'accepted'; identity: PresentationSchemaIdentity; schema: AcceptedPresentationSchema }`,
     `presentationIntake(value: unknown, snapshotPluginId: string): PresentationIntake` placeholder (T040);
   - `gate.ts` (3.14: `ValidatedDemo`, `ValidationContext`, `ValidationResult` complete, `PresentationSchemaIdentity`
     re-exported as a type; `validateDemo`, `isIssued` placeholders; T040);
   - `tables.ts` (correction 3): `AuthoringTables` (plan 3.15) and `tables(snapshot: Snapshot): AuthoringTables`
     placeholder (T024).
9. `src/validator/index.ts`: plan 3.15, final. Doc comment exactly plan 3.15's (it keeps "reject invalid or unsupported
   instructions" and "Phase 7", drops "defines its operations"); `createDemoFileValidator()` returns
   `{ component: 'validator', validate: validateDemo, renderText: renderReportText, tables }`; exports `validateDemo`,
   `isIssued`, and the types plan 3.15 lists plus `Finding`, `ReviewItem`, `ValidationReport`, `OutlineSegment`,
   `HostProfile`, `RunConfiguration`, `PluginFacts`, `Limits`, `RuleId`, `Severity`, `AuthoringTables`.
10. `src/engine/errors.ts`: complete, plan 3.16 (`EngineErrorName`, `EngineError` in the form of
    `src/host/errors.ts:14-26`). `src/engine/compile.ts`: plan 3.16's types complete, `compile` placeholder (T059).
    `src/engine/failure.ts`: plan 3.16's types complete, `failureOutcome` placeholder (T023). `src/engine/index.ts`:
    plan 3.16's `index.ts` verbatim (doc comment keeps "execute validated actions deterministically", "Phase 10" and
    "defines its operations"); `createExecutionEngine()` returns `{ component: 'engine', compile }`.
11. CLI (plan 3.18): `usage.ts` `CommandName` (`:26`) gains `'validate' | 'run'`, `ParsedCommand` gains both
    (`{ sub; projectDir }`), parsed like `status` (one positional, no option); `VALIDATE_USAGE`
    `Usage: krate-demo validate <projectDir>`, `RUN_USAGE` `Usage: krate-demo run <projectDir>`. `stubs.ts` (`:4-6`)
    `STUB_PHASES` loses `validate` and `run`. New `validation-inputs.ts` (`loadValidationInputs(projectDir: string, io: CliIo):
    Promise<{ pm: ProjectManager; demoBytes: Uint8Array; context: ValidationContext }>`), `validate.ts`
    (`validateCommand(args: readonly string[], io: CliIo): Promise<ExitCode>`), `run-gate.ts`
    (`runGateCommand(args: readonly string[], io: CliIo): Promise<ExitCode>`): placeholders throwing `(T062)`;
    `run-gate.ts` imports `CliIo` and `ExitCode` from `run.ts` with `import type` only (PD14). `run.ts` (`:56-61`)
    dispatches `validate` to `validateCommand` and `run` to `runGateCommand` after the stub check. `help.ts`
    (`:13-14`) lines become `  validate <projectDir>  validate demo.json and write validation/validation-report.json`
    and `  run <projectDir>  validate demo.json, then replay it (replay not implemented yet, roadmap Phase 10)`.

**Gate (ORCH):** typecheck, lint, the whole vitest suite green (every Phase 4 to 6 case unchanged except the rows
above); `test:contracts` red only on the two placeholders (see "Expected reds"); `check:no-ai`, `check:plugin-names`
green.

### T003 — Shared test helper, comment stripper and the example fixture tree

**Files:** new `apps/krate-demo/tests/helpers/demo-files.ts`, new `apps/krate-demo/tests/helpers/strip-comments.ts`,
`apps/krate-demo/tests/unit/source-scan.test.ts` (imports the moved stripper), new
`apps/krate-demo/tests/fixtures/demo-files/example/{plugin-metadata.json,plugin-build.json,presentation-schema.json,presentation-schema-major2.json,presentation-schema-malformed.json,presentation-schema-other-plugin.json}`,
new `apps/krate-demo/tests/unit/demo-fixtures.test.ts`.
**Proves:** nothing alone; the default context and the fixtures every later gate file uses (plan 3.19, §7.2
"default context").

**Failing test first:** `tests/unit/demo-fixtures.test.ts`:
- `the example snapshot is schema-valid`: `validateSnapshotShape` (`src/metadata/schemas.ts:55`) of the parsed file is
  `[]`, and `readSnapshot` (`src/metadata/snapshot.ts:60`) of the path does not throw.
- `the example snapshot declares what the fixtures rely on` (correction 12, plan 3.19): plugin `example_synth`,
  version `1.2.0.0`; parameters exactly `filter.cutoff`, `filter.resonance`, `amp.level`, `env.attack` (continuous,
  automatable), `osc.wave` (enumerated, a `values` list of four named steps 0, 1/3, 2/3, 1), `osc.octave` (discrete,
  `stepCount` 300, no `values`), `voice.mode` (enumerated, `isAutomatable: false`), `meter.level` (`isReadOnly: true`);
  two presets, two pages, two features each with `relatedParameterIds` (one naming `filter.cutoff` and
  `filter.resonance`), one scenario hint, two patterns; `adapter.parameters` maps every parameter to a distinct vstId.
- `plugin-build.json` validates against `contracts/project/plugin-build.schema.json` and its `pluginVersion` /
  `bundleSha256` equal the snapshot's `build` members.
- `the presentation fixtures` (own `Ajv2020` with `strict: true`, the five `contracts/presentation/*.schema.json`
  added by `$id`, the idiom of `src/metadata/schemas.ts:14-53`): `presentation-schema.json` and
  `presentation-schema-other-plugin.json` validate against `urn:krate-demo:presentation:v1:get-presentation-schema#/$defs/response`
  (use the exact `$id` the file declares); `presentation-schema-major2.json` and `presentation-schema-malformed.json`
  do not; `presentation-schema.json` declares `main.filter_tab` (type `tab`, `select`) and `filter.cutoff_control`
  (type `control`, `highlight`, `clear_highlight`), `highlightStyles` containing `demo_focus`, `pluginId`
  `example_synth`; the other-plugin file differs only in `pluginId` (`other_synth`); major2 only in
  `apiVersion.major` 2; malformed only by lacking `elements`.
- `the helper`: `oneSegmentFile([...])` with `[{ type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 }, { type: 'wait', durationMs: 3000 }]`
  has `targetDurationMs` 3000 and one segment and one narration entry linked both ways; `loadRuleFixture` on a temp
  directory tree (pass the root as an argument) applies correction 8 (shared members, then the per-fixture section;
  `presentationSchema` read and parsed from its path); `demoBytes(x)` equals the UTF-8 of
  `JSON.stringify(x, null, 2) + '\n'`.
- `stripComments` cases: the existing cases of `source-scan.test.ts:106-113` stay where they are and now exercise the
  imported function.
Run red (files missing).

**Implementation:**
1. `tests/helpers/strip-comments.ts`: `export function stripComments(text: string): string`, the body of
   `source-scan.test.ts:22` moved verbatim; `source-scan.test.ts` imports it (no other change in that file).
2. The six example files (plan 3.19 plus correction 12), hand-written, LF, plugin-neutral names only.
3. `tests/helpers/demo-files.ts` (frozen after this task):
   - `DEMO_FILES_DIR` (`fileURLToPath(new URL('../fixtures/demo-files/', import.meta.url))`), `EXAMPLE_DIR`;
   - `exampleSnapshot(): Snapshot` (`readSnapshot`), `exampleSnapshotSha256(): string` (`sha256Hex` of the file's
     bytes, `src/project/hash.ts:32`), `examplePluginBuild(): { pluginVersion: string; bundleSha256: string }`;
   - `exampleContext(overrides?: Partial<ValidationContext>): ValidationContext` (snapshot, its SHA-256, the build;
     no `hostProfile`, `runConfiguration`, `presentationSchema` or `pluginFacts` unless overridden);
   - `readFixtureJson(relative: string): unknown`, `demoBytes(doc: unknown): Uint8Array`;
   - `oneSegmentFile(actions: readonly unknown[], options?: { targetDurationMs?: number; segment?: Record<string, unknown>; narration?: Record<string, unknown>; top?: Record<string, unknown> }): Record<string, unknown>`:
     `schemaVersion` 1, `pluginId` `example_synth`, `pluginVersion` `1.2.0.0`, `title` `Example walkthrough`,
     `targetDurationMs` (the option, else the sum of the `wait` durations), one segment `{ id: 'intro', title: 'Intro',
     purpose: 'Show the filter.', documentationReferences: [{ catalog: 'filter.cutoff' }], startTimeMs: 0, actions,
     narrationSegmentId: 'intro_voice' }` and one narration entry `{ id: 'intro_voice', demoSegmentId: 'intro', text:
     'This is the filter.', estimatedDurationMs: 1000, references: [{ catalog: 'filter.cutoff' }] }`; the options
     merge shallowly into the segment, the narration entry and the top level;
   - `RULES_DIR`, `listRuleFixtureDirs(root = RULES_DIR): string[]`,
     `loadRuleFixture(ruleId: string, root = RULES_DIR): { accept?: Uint8Array; reject?: Uint8Array; flagged?: Uint8Array; expectPath?: string; hasContext: boolean; contextFor(kind: 'accept' | 'reject' | 'flagged'): Partial<ValidationContext> }`
     (bytes read as written; `expect.json` `{ "path": "<pointer>" }`; correction 8).
**Gate (ORCH):** the whole suite green (`source-scan.test.ts` unchanged in behaviour).

---

## G3 — Contracts and validator base [P]

### T010 — Demo-file schema, contract fixtures, `FORMAT.md` field reference

**Files:** new `apps/krate-demo/contracts/demo-file/demo-file.schema.json`,
`apps/krate-demo/contracts/demo-file/demo-file-contract.test.mjs` (replaces the placeholder),
new `apps/krate-demo/contracts/demo-file/fixtures/{valid,invalid}/**` (with `invalid/index.json`),
new `apps/krate-demo/authoring/FORMAT.md`, new `apps/krate-demo/tests/unit/format-doc.test.ts`,
new `apps/krate-demo/tests/unit/limits-schema.test.ts`.
**Proves:** FR-001 to FR-008, FR-011 (field reference), SC-009 (field-reference half), SC-026 and SC-027 (schema
halves); rule 9.

**Failing tests first:**
- `demo-file-contract.test.mjs` (plan §4 "Contract fixtures", §7.1 row): Ajv from the orchestrator package
  (`createRequire(new URL('../../package.json', import.meta.url))`, the idiom of
  `contracts/midi-pattern/midi-pattern-contract.test.mjs:21-24`), `Ajv2020` with `{ strict: true, allErrors: true,
  discriminator: true }`, the three presentation schemas `common`, `element`, `get-presentation-schema` added first.
  Cases: draft 2020-12; `$id` `urn:krate-demo:demo-file:v1`; `schemaVersion` const 1; no `format` keyword anywhere;
  the presentation `element` branch's `action` enum deep-equals `common.schema.json`'s `actionType` enum
  (`:36-39`); `narration.items.properties.text.minLength === 1`; every `fixtures/valid/*.json` passes (one per action
  variant: `set_parameter` instant and ramp, `sweep_parameter`, `wait`, the four `midi` actions, `load_preset`,
  `select_page`, `presentation` element and element-less, `capture_marker`; plus `with-entry.json` and
  `without-entry.json`, SC-026); every `fixtures/invalid/*.json` fails with exactly the `[keyword, instancePath]`
  pairs `index.json` names for it (one file per required member, per closed object and per count or length bound);
  Q6 (`entry` absent and present valid, `entry` not in any `required`), Q7 (`text: ""` → `minLength` at
  `/narration/0/text`; missing `estimatedDurationMs` → `required` at `/narration/0`), Q8 (a string `value` → `type`
  at `/segments/0/actions/0/value`).
- `tests/unit/limits-schema.test.ts` `DS15 schema bounds equal limits.ts`: per key, from the parsed schema
  (`segments.minItems === LIMITS.segmentsMin`, `segments.maxItems === LIMITS.segmentsMax`, `narration.maxItems ===
  LIMITS.segmentsMax`, segment `actions.maxItems === LIMITS.actionsPerSegmentMax`, `playChord.notes` min / max =
  `chordNotesMin` / `chordNotesMax`, `playEvents.events.maxItems === playEventsMax`, top-level and segment
  `title.maxLength === titleMax`, `purpose.maxLength`, narration `text` min / max, `pronunciationHints`
  `maxProperties` / key / value lengths, `deliveryNotes.maxLength`, both `references` / `documentationReferences`
  `maxItems === referencesMax`, `needsReview.reason.maxLength`, `halfCycles` min / max). No duration bound is in the
  schema (PD1): assert `wait.durationMs`, `rampDurationMs`, the sweep and note `durationMs` and `targetDurationMs` are
  `{ "type": "integer" }` with no `minimum` / `maximum`.
- `tests/unit/format-doc.test.ts`, the G1 half (plan §1 row G1, PD16): a markdown table parser and a schema walker
  live in the test file. Cases: `SC-009 field reference equals the schema` (the walker's path set, PD16's path
  grammar, equals the `## Field reference` table's first-column set: 0 undocumented, 0 phantom); `the Required column
  equals the schema's required arrays` (`yes` exactly for members in their object's or branch's `required`);
  `line 1 names schemaVersion 1` (`# Krate Demo demo file format, schemaVersion 1`); and the parser's own cases (a
  table with CRLF line ends, a cell holding an escaped `\|`, a path with `[]`, `[<tag>]`, `[<type>:<branch>]` and `.*`).
Run each red (no schema, no `FORMAT.md`).

**Implementation:** the schema exactly as plan §4's fragment and PD1 to PD3 state (every object closed; the two
discriminators with the tag required inside each branch; the presentation branches `element` / `elementless` by
`title`; `reference` with `minProperties: 1, maxProperties: 1`; every count and length bound of DS15 from `limits.ts`;
no plugin name, `npm run check:plugin-names`). `FORMAT.md`: line 1 and `## Field reference` only (PD16 columns
`Path | Type | Required | Allowed | Names from`; "Names from" is the `catalog.json` kind or "the demo ID grammar").
**Gate (ORCH):** `node --test contracts/demo-file/*.test.mjs` green; the three vitest files green; typecheck; lint;
`check:plugin-names`. From here on the schema is frozen (rule 9).

### T011 — Validation-report schema and contract fixtures

**Files:** new `apps/krate-demo/contracts/validation-report/validation-report.schema.json`,
`apps/krate-demo/contracts/validation-report/validation-report-contract.test.mjs` (replaces the placeholder),
new `apps/krate-demo/contracts/validation-report/fixtures/**`,
new `apps/krate-demo/tests/unit/validation-report-limits.test.ts`.
**Proves:** FR-041, FR-046 (schema requires the outline times), SC-011 (contract half).

**Failing tests first:** `validation-report-contract.test.mjs` (plan §7.1 row): the valid report passes; each
required member of the top level, of `demoFile`, `snapshot`, `pluginBuild`, `runConfiguration`, a finding, a review
item, an outline segment and an outline action removed in turn fails `required` at its parent; `severity: "review"`
in `findings` fails; `findings` of 201 items fails `maxItems`; each `allowed` shape of PD9 (`{min,max}`,
`{values,more?}`, `{steps,more?}`, `{description}`) passes and a fifth shape fails. `validation-report-limits.test.ts`
`the report schema lists every limit`: `limits.required` deep-equals `Object.keys(LIMITS)` sorted, and every
`limits` property is `{ "type": "integer" }`. Run red.
**Implementation:** plan §4's report fragment completed (every `LIMITS` key required; `outlineSegment` with `markers`
`{ marker, path, atMs, holdable }` and `shots` `string[]`; `runConfiguration.channels` enum `stereo`, `mono`;
`conditionsNotChecked` the three-value enum).
**Gate (ORCH):** `node --test contracts/validation-report/*.test.mjs`; the vitest file; typecheck; lint.

### T012 — Host profile (SC-017)

**Files:** `apps/krate-demo/src/validator/host-profile.ts`, new `apps/krate-demo/tests/unit/host-profile.test.ts`.
**Proves:** DS13, SC-017.

**Failing test first:** `host-profile.test.ts`, `SC-017 the host profile equals host-capabilities.schema.json`: read
`contracts/host-protocol/host-capabilities.schema.json` (`:51-62`); deep-equal the MIDI supported / unsupported consts,
the sample-rate `const` array element for element (44100, 48000, 88200, 96000, 176400, 192000), the block-size
`min` / `max` consts; `DEFAULT_RUN_CONFIGURATION` equals `{ sampleRate: 48000, blockSize: 256, channels: 'stereo' }`;
`Object.isFrozen` is true for `HOST_PROFILE`, `HOST_PROFILE.midi`, `HOST_PROFILE.midi.supported`,
`HOST_PROFILE.sampleRates`, `HOST_PROFILE.blockSize` and `DEFAULT_RUN_CONFIGURATION`; assigning
`DEFAULT_RUN_CONFIGURATION.sampleRate` throws `TypeError` (strict-mode module). Run red (not frozen).
**Implementation:** a private `deepFreeze` applied at module load to both constants (plan 3.4).
**Gate (ORCH):** the file green; typecheck; lint.

### T013 — Rule registry, pointers, findings and the timing classes

**Files:** `apps/krate-demo/src/validator/{rules,pointer,findings,types}.ts` (`types.ts`: `TIMING_CLASS` only),
new `apps/krate-demo/tests/unit/{validator-registry,validator-findings}.test.ts`.
**Proves:** FR-033, SC-002, DS8 (the class table), PD9, PD17, DS16's sort order.

**Failing tests first:**
- `validator-registry.test.ts`: `exactly the 56 rule IDs` (the list of plan 3.3, each once); `severities` (48 error,
  6 warning, 2 review, by ID as plan 3.3 lists them); `phases` (`file_too_large`, `not_json` → `bytes`;
  `schema_version_unsupported` → `version`; `schema_violation`, `noncanonical_name` → `schema`; the four DS19 warnings
  and `too_many_simultaneous_changes` → `quality`; every other → `semantic`); `SC-002 every plan check and constraint
  maps to a rule` (for each check 1..16 and constraint 1..8 the set of rules naming it equals FR-033's two tables
  exactly); `needsContext` true exactly for FR-070's eight IDs; every `trigger` and `fixHint` non-empty, no plugin
  name, no `plan §`; `action_failed` and `ramp_start_unknown` are not registry IDs; `ruleOf` returns the row and
  throws `RangeError` for an unknown ID; `DS8 TIMING_CLASS` (`it.each(ACTION_KINDS)`: `set_parameter`,
  `sweep_parameter`, every `midi` → `fixed`; `load_preset`, `select_page`, presentation `select`, `open`, `close`,
  `expand`, `collapse`, `scroll_to`, `show_tooltip`, `hide_tooltip`, `reset_presentation_state` → `must_complete`;
  `highlight`, `clear_highlight`, `clear_all_highlights` → `concurrent`; `capture_marker` → `delayable`; `wait` →
  `null`).
- `validator-findings.test.ts`: `pointer` encodes `~` as `~0` and `/` as `~1`; `resolvePointer` on present, absent and
  array-index tokens (`/a/0`, `/a/-`, `/a/01` not found); `comparePointers` (`/segments/2` before `/segments/10`; a
  prefix before its extensions; non-integer tokens ordinal UTF-16); `nearestIds` (≤ 32 candidates: all, sorted by
  Levenshtein distance then ordinal UTF-16, no `more`; 33 candidates: the 8 nearest plus `more` 25); `nearestSteps`
  (≤ 32 steps: every step `{name?, value}` ascending by value, no `more`; the 301 steps `k / 300`: 8 nearest by
  `|value - offending|`, ties lower value first, unnamed, `more` 293); `finding` takes severity from the registry and
  omits `value` when not given; `compareFindings` sorts by phase (bytes, version, schema, semantic, quality), then
  pointer, then rule ID, and a `finding(..., { phase: 'semantic' })` `schema_violation` sorts among the semantic
  findings (PD17) while `JSON.stringify` of it has no `phase` member (correction 5); `reviewItem` builds severity
  `review` with `narrationId` and `reason`.
Run red.
**Implementation:** `RULES` (56 rows: `id`, `severity`, `phase`, `planCheck`, `constraint` from FR-033's tables,
`needsContext`, `trigger` and `fixHint` written for an LLM author: the wording `FORMAT.md` prints), `ruleOf`,
`TIMING_CLASS` (DS8), `pointer.ts` and `findings.ts` per plan 3.6 and corrections 5.
**Gate (ORCH):** both files green; typecheck; lint; `check:no-ai`; `check:plugin-names`.

### T014 — Catalog index

**Files:** `apps/krate-demo/src/validator/catalog.ts`, new `apps/krate-demo/tests/unit/validator-catalog.test.ts`.
**Proves:** plan 3.7 (the lookups FR-023, FR-024, FR-030 read; DS7 steps).

**Failing test first:** over `exampleSnapshot()`: `indexCatalog` lists the eight parameters, two presets, two pages,
two features, two patterns; `allIds` holds every one of those IDs plus the scenario hint's; `vstIdOf` equals
`snapshot.adapter.parameters`; `stepsOf(filter.cutoff)` is `'continuous'`; `stepsOf(osc.wave)` is the four
`{name, normalizedValue}` entries of its `values`; `stepsOf(osc.octave)` has 301 entries `k / 300`, unnamed;
`matchesStep(osc.wave, 1/3 + 9e-7)` true, `(1/3 + 2e-6)` false; `matchesStep(osc.octave, 150/300)` true. Run red.
**Implementation:** plan 3.7 (types imported with `import type` from `src/metadata/types.ts`).
**Gate (ORCH):** the file green; typecheck; lint.

### T015 — Text rendering

**Files:** `apps/krate-demo/src/validator/render-text.ts`, new `apps/krate-demo/tests/unit/render-text.test.ts`.
**Proves:** DS16 text rendering, PD10 (decision 1), plan 3.13.

**Failing test first:** hand-built `ValidationReport` objects (no other module called): header `VALID` / `INVALID`
with the error, warning and review counts; the hash and run-configuration lines; one block per finding in the order
given, `value: (absent)` for a missing member, `value` as canonical JSON otherwise; `allowed` rendered for each PD9
shape (`0..1`; `a, b, c (and 5 more)`; `saw (0), square (0.333333333333)` (the number as `String(value)`),
`0.5 (and 293 more)` for unnamed steps; the description); `(<n> more findings not listed)` exactly when
`omittedFindings > 0`; review lines `REVIEW <ruleId> at <path> (narration <id>): <reason>`; `Not checked: none` and the
comma-separated list; the outline (`segment ... starts ... lasts ...`, `purpose:`, action lines with and without
` to <endMs> ms`, `marker ... holdable` / `not holdable`, `shot:` lines in order); LF only, final newline. Run red.
**Implementation:** plan 3.13's layout exactly.
**Gate (ORCH):** the file green; typecheck; lint.

### T016 — `segment-replay` includes `entry` (FR-063, SC-016)

**Files:** `apps/krate-demo/src/project/parts.ts`, `apps/krate-demo/tests/unit/parts.test.ts`,
`apps/krate-demo/tests/unit/staleness.test.ts`.
**Proves:** FR-063, SC-016.

**Failing tests first:** `parts.test.ts` `FR-063 segment-replay includes entry` (with `entry`: the fingerprint equals
the hash of canonical `{actions, entry, id}`, written out by hand; without `entry`: the hash equals today's, so no
recorded manifest changes); `staleness.test.ts` `SC-016 changing segment B's entry stales segment-replay:B only`
(the fixture project, `entry` added to `s2` and recorded, then changed: only `segment-replay:s2` is stale). Run red.
**Implementation:** `parts.ts:73` `['id', 'actions']` becomes `['id', 'entry', 'actions']` (plan 3.17).
**Gate (ORCH):** both files and the rest of the suite green; typecheck; lint.

---

## G4 — Validator modules, first layer [P]

### T020 — Schema loader

**Files:** `apps/krate-demo/src/validator/schemas.ts`, new `apps/krate-demo/tests/unit/validator-schemas.test.ts`.
**Proves:** plan 3.5, PD2, PD3 (the Ajv options), R1.

**Failing test first:** `demoFileErrors` of `contracts/demo-file/fixtures/valid/*.json` is `[]`; of an action with
`type: "set_parameter"` and a string `value`, exactly one error, keyword `type` (one branch evaluated, PD2); of an
action `{ "type": "midi", "events": [] }` one `discriminator` error with `params.error === 'tag'`; each error carries
`parentSchema` and `data` (`verbose`); `validateReportShape` of `contracts/validation-report/fixtures` valid report is
`[]`, of `{}` non-empty; `validatePresentationSchemaShape` of `example/presentation-schema.json` is `[]` and of
`presentation-schema-malformed.json` non-empty; `discriminatorValues()` maps the action discriminator to the eight
types and the two nested ones to the four MIDI actions and to the twelve presentation actions. Run red.
**Implementation:** plan 3.5 (`new Ajv2020({ strict: true, allErrors: true, discriminator: true, verbose: true })`,
schemas added by `$id` in the listed order, compiled once on first use; refs read from
`new URL('../../contracts/...', import.meta.url)`).
**Gate (ORCH):** the file green; typecheck; lint.

### T021 — Report building and the outline

**Files:** `apps/krate-demo/src/validator/report.ts`, new `apps/krate-demo/tests/unit/validator-report.test.ts`.
**Proves:** DS16, FR-041 to FR-046 (building), correction 6.

**Failing test first:** `buildReport` sorts with `compareFindings`, keeps the first 200, sets `omittedFindings`, sorts
`reviewItems` by pointer and `conditionsNotChecked` ordinally, sets `valid` false when an omitted finding (index 250)
is the only error; `limits` deep-equals `LIMITS`; `serializeReport` is `canonicalJson(report) + '\n'`
(`src/project/canonical.ts:6`), no timestamp, no absolute path, and two calls give identical strings; `outlineOf` on
hand-built `ResolvedSegment`s gives per segment `id`, `title`, `purpose`, `startTimeMs`, `durationMs`, `actions`
(file order; `action` only for `midi` and `presentation`; `endMs` only for ramps, sweeps, notes, chords, events and
patterns), `markers` and the `shots` whose `segmentId` names it in file order, skipping a shot whose pointer is not
`valid`. Run red.
**Implementation:** plan 3.12 plus correction 6.
**Gate (ORCH):** the file green; typecheck; lint.

### T022 — Timeline resolver and timeline rules

**Files:** `apps/krate-demo/src/validator/timeline.ts`, new `apps/krate-demo/tests/unit/timeline.test.ts`.
**Proves:** DS4, DS6, DS8, DS10, DS11 (per segment), PD5, PD6 (span indices), PD7, PD8 (marker count), FR-012's
points at the resolver level, SC-005 (2, 3, 4, 5a, 5b, 5c, 7a, 7b), SC-021 (resolution).

**Failing tests first** (`timeline.test.ts`, small segments typed through `oneSegmentFile(...).segments[0]`, resolved
with `indexCatalog(exampleSnapshot())` and `releaseModel(DEFAULT_RUN_CONFIGURATION, undefined)`; each case asserts
the value the other reading of SC-005 would change):
- `releaseModel`: no facts → 2000, `fromPluginTail: false`; `tailSamples '64870'` at 48000 → 1352 (`Math.ceil`),
  true; `'4294967295'` (`kInfiniteTail`, `extern/vst3sdk/pluginterfaces/vst/ivstaudioprocessor.h:168`) → 2000, false;
  `'abc'` → 2000, false.
- `SC-005 (2) only wait advances`: a 2000 ms ramp then a `play_note` → the note's `onMs` 0, not 2000.
- `SC-005 (3) same-parameter overlap refused`: two overlapping ramps of `filter.cutoff` → `contradictory_parameter`;
  ramps of `filter.cutoff` and `filter.resonance` overlapping → none; a ramp starting on the millisecond the previous
  ends → none; an instant set inside a ramp of its parameter → `contradictory_parameter`.
- `SC-005 (4) event times relative to the action`: `wait 1000`, then `play_events` with `timeMs` 0 → `onMs` 1000.
- `SC-005 (5a)`: `load_preset`, `wait 100`, `play_note` → `settle_too_short`. `(5b)`: `wait 300` → none; `wait 299` →
  `settle_too_short`. `(5c)`: `load_preset` then `presentation highlight` directly → no `settle_too_short`.
- `SC-005 (7a)`: a marker during a sounding note → `holdable: false`. `(7b)` (allowance 2000, no facts): marker 10 ms
  after the note-off → false; 2000 ms after → true; 2001 ms after → true.
- `DS6 clearing`: a ramp after `load_preset` with no set since → `fromAtRunTime: true`, no `from`; after an instant
  set of `voice.mode` likewise; with an instant set of the ramped parameter between → numeric `from`; a ramp with no
  clear → `from` = the snapshot default; the entry preset and an entry set of `voice.mode` clear too; `spans` /
  `span` change at each clear (PD6).
- `SC-021 sweep then ramp`: the ramp's `from` equals the sweep's `to` for `halfCycles` 3 and its `from` for 2.
- `PD7 set then ramp at one cursor`: an instant set of `voice.mode` then, with no `wait`, a ramp of `filter.cutoff` →
  no timeline finding, the ramp `fromAtRunTime: true`. `PD7 ramp then set at one cursor`: the other file order →
  `transition_crosses_state_change` at the set's pointer.
- Paths: every timeline finding's path is the pointer of the action that triggers it (the later action of a pair;
  for `transition_crosses_state_change` the clearing action; for an overrun the action whose effect overruns; for
  `duplicate_marker` the second marker's `/marker`; for a `play_events` note the event's pointer), and `value` is the
  member there. `segment_not_ended`, `note_past_segment_end`, `transition_past_segment_end`, `note_retriggered`
  (and `t === off` allowed), `duplicate_marker` and the 65th marker (`schema_violation`, phase `semantic`,
  `allowed {min: 0, max: 64}`) each have one case.
Run red.
**Implementation:** plan 3.8 and PD7 exactly. `resolveSegment` tolerates IDs the catalog lacks (an unknown parameter
neither clears nor gets a known value; an unknown pattern yields no notes): their findings belong to the families.
**Gate (ORCH):** the file green; typecheck; lint.

### T023 — Failed-action outcome (DS9)

**Files:** `apps/krate-demo/src/engine/failure.ts`, new `apps/krate-demo/tests/unit/failure.test.ts`.
**Proves:** FR-054, DS9 (SC-005 (6) on a hand-built schedule; the compiled case is T059's).

**Failing test first:** on a hand-built two-segment `CompiledDemo` (segment 0 with 6 actions, segment 1 with 3):
`failureOutcome(c, ['/segments/0/actions/3'])` → status `failed`; segment 0 `failedActionIndex` 3,
`notRunActionIndices` `[4, 5]`, `recordingUsable: false`; segment 1 runs in full, `recordingUsable: true`, no failed
index; cleanup `{ releaseNotes: true, resetPresentationState: true }`; one finding `{ ruleId: 'action_failed',
severity: 'error', path: '/segments/0/actions/3', ... }` in the DS16 form; `failureOutcome(c, [])` → `completed`;
two paths in two segments → two findings in pointer order; `/segments/0/entry` and `/segments/2/actions/0` throw
`RangeError`; the call is deterministic (deep-equal twice). Run red.
**Implementation:** plan 3.16 `failure.ts`; the doc comment names Phase 10's entry-failure handover (R10).
**Gate (ORCH):** the file green; typecheck; lint.

### T024 — Authoring tables (FR-040)

**Files:** `apps/krate-demo/src/validator/tables.ts`, new `apps/krate-demo/tests/unit/validator-tables.test.ts`.
**Proves:** FR-040 (`tables`), correction 3.

**Failing test first:** `tables(exampleSnapshot())`: `actions` has the 22 `ACTION_KINDS` in order with
`TIMING_CLASS`, `supported` false exactly for `select_page` and every presentation action; `limits` deep-equals
`LIMITS`; `rules` lists every registry row's `id`, `severity`, `trigger`, `fixHint`; `catalog.parameters` gives each
parameter's `id`, `type`, `steps` (`stepsOf`), `isAutomatable`, `isReadOnly`; presets, pages, features and patterns
are ID lists in snapshot order; `createDemoFileValidator().tables` is the same function. Run red.
**Implementation:** plan 3.15's `AuthoringTables`.
**Gate (ORCH):** the file green; typecheck; lint.

---

## G5 — Validator modules, second layer, and the project check [P]

### T030 — Schema errors to findings (PD3)

**Files:** `apps/krate-demo/src/validator/schema-findings.ts`, new `apps/krate-demo/tests/unit/schema-findings.test.ts`.
**Proves:** PD3, PD4, DS3 at the module level, FR-042 for schema findings.

**Failing test first:** `schemaFindings(doc)` on parsed objects: each of PD3's ten alias rows yields exactly one
`noncanonical_name` at the alias's pointer whose fix hint names the canonical form of DS3's table (for example
`"type": "set_parameter"`, `"arguments"`, `"action": "play_events"`, `purpose`); a segment with `description` and no
`purpose` yields no `required` finding (rule 3); a presentation action with `args` and no `elementId` yields
`noncanonical_name` and `schema_violation` at `.../elementId` (no `value`, fix hint names `elementId`); an unknown
member → `schema_violation` at `<instancePath>/<member>` with `value` and `allowed.values` the object's property
names; `enum` → `allowed.values`; `minItems` / `maxLength` → a range; `pattern` → a description naming the grammar; a
bare string reference → `type` finding whose fix hint names `{ "catalog": ... }` and `{ "manual": ... }`; an unknown
action `type` (not an alias) → `schema_violation` with `allowed.values` the eight types; `invalidPointers` lists
every finding's path. Run red.
**Implementation:** plan PD3 (rules 1 to 4, the alias table), PD4.
**Gate (ORCH):** the file green; typecheck; lint.

### T031 — Semantic orchestrator (PD8)

**Files:** `apps/krate-demo/src/validator/semantic.ts`, new `apps/krate-demo/tests/unit/validator-semantic.test.ts`.
**Proves:** PD8, FR-021 step 5's "every structurally valid element".

**Failing test first:** with a hand-built `ResolvedContext` (example snapshot, `presentation: { status: 'absent' }`,
default run configuration and release): a two-segment file with no schema finding → `segments` has both, resolved;
with `valid` false for `/segments/1/actions/2` → `segments` holds only segment 0 and no timeline finding names
segment 1; a root that is not a plain object → empty result; a stub family set (via `vi.mock` of one family module
returning a sentinel finding) shows each family's findings and the narration family's review items in the result;
timeline findings of each resolved segment are included. Run red.
**Implementation:** build `valid` users, resolve each segment whose pointer is `valid` with `resolveSegment`, call the
seven families with one `FamilyInput`, append `timelineFindings` per resolved segment; return `findings`,
`reviewItems`, `segments` (plan 3.10 with correction 1).
**Gate (ORCH):** the file green; typecheck; lint.

### T032 — Quality warnings (DS19)

**Files:** `apps/krate-demo/src/validator/quality.ts`, new `apps/krate-demo/tests/unit/validator-quality.test.ts`.
**Proves:** FR-031, FR-032, DS19, PD7's window and audibility rules.

**Failing test first** (resolved small segments): five distinct parameters set within one 500 ms window →
`too_many_simultaneous_changes` (severity `warning`, path the action that makes the fifth); four → none; one
parameter five times → none; entry sets not counted; a change with no note within 1000 ms → `change_not_heard` at its
action; with a note sounding 900 ms later → none; a note-off 1500 ms before a change but its 2000 ms release still
sounding → heard; a feature in `featureIds` whose related parameters are not changed → `feature_not_demonstrated` at
`/segments/0/featureIds/0`; changed but never heard → the same; `estimatedDurationMs` over the time to the next
segment's start → `narration_overruns_segment` at `/narration/<j>/estimatedDurationMs`; the last segment uses its own
duration. Run red.
**Implementation:** plan 3.11 and PD7 (window evaluation at every change's end, O(n²)).
**Gate (ORCH):** the file green; typecheck; lint.

### T033 — `validation-report` content check, `checkGate` and the fixture report (FR-062, SC-015)

**Files:** `apps/krate-demo/src/project/{record,errors}.ts`, `apps/krate-demo/tests/helpers/fixture-project.ts`,
`apps/krate-demo/tests/unit/record.test.ts`.
**Proves:** FR-062, SC-015, PD12.

**Failing tests first** (`record.test.ts`, its `refusedUnchanged` helper, `:122`): `SC-015 a report with valid false
does not gate` (recording `execution-log` under a current report with `valid: false` → `E_NOT_GATED` naming
"validation-report has errors"); `SC-015 a report for another demo file is E_REPORT_INVALID`; `FR-062 a report of
another schemaVersion is E_REPORT_INVALID naming it`; `FR-062 a report of schemaVersion 1 with outline removed is
E_REPORT_INVALID`; `FR-062 a report naming another snapshot hash is E_REPORT_INVALID`; `FR-062 a report naming another
bundleSha256 is E_REPORT_INVALID`. Each refusal leaves the manifest bytes unchanged. Run red.
**Implementation:** plan 3.17: `ProjectErrorCode` gains `'E_REPORT_INVALID'` (`errors.ts:3-12`);
`checkValidationReport(file, inputs)` after check 8 (`record.ts:362-369`) for `validation-report` (version first,
then `validateReportShape`, then the three hash bindings); `checkGate` (`record.ts:269`) becomes async and refuses
`valid !== true`. `fixture-project.ts`: `defaultBytes('validation-report')` (`:165-166`) writes
`fixtureReport(demoSha256, valid = true)` (PD12: schema-valid, canonical JSON, empty outline and findings, the
fixture's snapshot and build hashes), and the helper's `record('validation-report')` re-derives it unless the test
wrote the report itself since. No assertion of a Phase 4 or Phase 6 test changes (PD12; report the helper change as a
fixture edit).
**Gate (ORCH):** the whole suite green (R4: every Phase 4 and 6 case); typecheck; lint.

---

## G6 — The gate (sequential, one task)

### T040 — `validateDemo`, the presentation intake and the rule-fixture harness

**Files:** `apps/krate-demo/src/validator/{gate,presentation-intake}.ts`,
new `apps/krate-demo/tests/unit/{validator-intake,validator-rules}.test.ts`,
`apps/krate-demo/tests/unit/source-scan.test.ts` (one case added).
**Proves:** FR-020, FR-021, FR-029 (`conditionsNotChecked`), FR-050, FR-055 (binding), PD19 (intake), SC-007
(`schemaVersion`), SC-001 / SC-006 / SC-011 harness.

**Failing tests first:**
- `validator-intake.test.ts`: `encoding` (`EF BB BF` + a valid `oneSegmentFile` → 0 errors and `demoFile.sha256` the
  hash of the bytes with the BOM; the same file as UTF-16LE with `FF FE` → exactly one finding, `not_json` at `""`,
  message "the file is not valid UTF-8", fix hint naming UTF-8 and UTF-16; bytes built in the test); `a JSON syntax
  error` (`not_json` at `""`, the parser's message, fix hint "fix the JSON syntax at the position named");
  `file_too_large` at exactly 1048577 bytes, none at 1048576; `SC-007 versions` (`schemaVersion` 2 with also a string
  `value` and an unknown parameter → exactly one finding, `schema_version_unsupported` naming 2 and 1, empty outline;
  `"1"` likewise naming `"1"` and 1; absent → `schema_violation` at `/schemaVersion`); `conditionsNotChecked` (no
  facts → exactly the three; facts with buses and `tailSamples '48000'` → none; facts without a tail →
  `release_tail` only); `issuance` (a valid file → `validated` present and `isIssued` true; an object spread from it
  → `isIssued` false; an invalid file → no `validated`; `Object.isFrozen` on the `ValidatedDemo`, its `document`,
  `snapshot`, `runConfiguration`, `pluginFacts`; a caller-owned `runConfiguration` and snapshot changed after the call
  do not change the bound copies); `PD19 intake` (`presentationIntake` on the four example presentation files and
  `undefined`: accepted with `{ pluginId: 'example_synth', schemaRevision, schemaGeneration }` read from the file;
  refused naming 2; refused (shape); refused naming `other_synth` and `example_synth`; absent; with the accepted file
  in the context the `ValidatedDemo.presentationSchema` equals the identity).
- `validator-rules.test.ts` (plan §7.2 row, correction 7; expected red until G7): `it.each(RULES.map((r) => [r.id, r]))`
  named `'SC-001 %s'`: the rule has `accept` and `reject` (or `flagged` for a review rule) under
  `tests/fixtures/demo-files/rules/<id>/`; `hasContext === rule.needsContext`; accept under `contextFor('accept')`
  → `valid: true` and no finding and no review item with that ID; reject → a finding with that ID at `expectPath`;
  flagged → a review item with that ID at `expectPath` and `valid: true`; a supplied `presentationSchema` passes
  `validatePresentationSchemaShape`; every report passes `validateReportShape` (SC-011). `'SC-006 finding form over
  every fixture finding'` (at least one reject fixture exists; every error and warning finding of every fixture
  report has a registry `ruleId`, a pointer that resolves in the parsed file or has no `value` and a resolving
  parent, `""` only for `file_too_large` and `not_json` (asserted as the whole exemption list), `value` deep-equal to
  the resolved member when it exists, `allowed`, non-empty `fixHint`). `'every fixture directory names a registry
  rule'`.
- `source-scan.test.ts` `DS17 only gate.ts issues a ValidatedDemo` (with the moved `stripComments`: `issued` is not
  exported from `gate.ts`; `gate.ts`'s value exports are exactly `validateDemo` and `isIssued`; no other `src/` file
  contains `WeakSet` and `ValidatedDemo` together).
Run red.
**Implementation:** plan 3.14 exactly (FR-021 order; the decoder `new TextDecoder('utf-8', { fatal: true })`;
`schemaVersion` alone first; `schemaFindings`; the `ResolvedContext` with defaults, `presentationIntake` and
`releaseModel`; `semanticFindings`; `qualityFindings`; `outlineOf`; `buildReport`; the deep-copied, deep-frozen
`ValidatedDemo` added to the module-private `WeakSet` only when `valid`). `presentationIntake` per PD19
(`apiVersion.major` first, then `validatePresentationSchemaShape` against `#/$defs/response`, an error response
refused, then the `pluginId` comparison).
**Gate (ORCH):** typecheck, lint, the whole suite green except the documented expected reds of
`validator-rules.test.ts` (see "Expected reds"); `validator-intake.test.ts` and `source-scan.test.ts` green.

---

## G7 — Rule families and the compiler [P]

Every family task (T050 to T058) follows one form:
- **Fixtures first:** for each of its rules a directory `tests/fixtures/demo-files/rules/<ruleId>/` with
  `accept.json` (a complete file that is valid under the full validator: build it from `oneSegmentFile` and keep it
  free of errors of other families), `reject.json` (or `flagged.json` for a review rule), `expect.json` `{ "path":
  "<pointer>" }` and, only for FR-070's eight context rules, `context.json` (correction 8). Then run
  `npx vitest run tests/unit/validator-rules.test.ts -t "SC-001 <ruleId>$"` for each of its rules: red where the
  family is not implemented yet.
- **Its own test file first** for the named cases below; run red.
- **Implement** its family module (fix ownership as listed), until its rules' SC-001 cases and its own file are green.
- **Gate:** its own files and `-t` cases; typecheck; lint. The group gate runs the whole suite: an accept fixture that
  another family's rule refuses is a real red (fix the fixture).

### T050 — Family: intake and identity

**Files:** `apps/krate-demo/src/validator/semantic-identity.ts`; rule fixtures for `file_too_large`, `not_json`,
`schema_version_unsupported`, `schema_violation`, `noncanonical_name`, `plugin_mismatch`,
`plugin_version_incompatible`, `plugin_version_differs`; new `apps/krate-demo/tests/unit/validator-identity.test.ts`.
**Fix ownership in G7:** `src/validator/{gate,schema-findings,presentation-intake,semantic-identity}.ts`.
**Proves:** FR-022, DS14, SC-007 (plugin version), SC-001 for these rules.

Fixture notes: `file_too_large` reject is a valid file padded with spaces to 1048577 bytes, accept the same padded to
1048576 (path `""`); `not_json` reject a truncated object (path `""`); `schema_version_unsupported` reject
`schemaVersion` 2 (`/schemaVersion`); `schema_violation` reject a string `value` (`/segments/0/actions/0/value`);
`noncanonical_name` reject `"type": "parameter"` (`/segments/0/actions/0/type`); `plugin_mismatch` reject `pluginId`
`other_synth` (`/pluginId`); `plugin_version_incompatible` context `pluginBuild` `{ pluginVersion: "1.2.0.0", bundleSha256: <the example's> }`,
reject `pluginVersion` `2.0.0.0`; `plugin_version_differs` context `pluginBuild.pluginVersion` `1.2.3.0`, accept
`1.2.3.0`, reject `1.2.0.0` (both at `/pluginVersion`).
**Named cases** (`validator-identity.test.ts`): `SC-007 2.0.0.0 against 1.1.3.1` (context build `1.1.3.1`) →
`plugin_version_incompatible` whose message names both; a newer file version `1.2.1.0` against `1.2.0.0` →
incompatible; an older `1.1.9.0` → `plugin_version_differs` (warning, `valid: true`); `1.2` against `1.2.0.0` → none
(missing components 0); `plugin_mismatch` `allowed` `{ values: ['example_synth'] }`.

### T051 — Family: parameters

**Files:** `apps/krate-demo/src/validator/semantic-parameters.ts`; rule fixtures for `unknown_parameter`,
`parameter_read_only`, `ramp_not_automatable`, `value_out_of_range`, `not_a_step_value`, `ramp_on_stepped_parameter`;
new `apps/krate-demo/tests/unit/validator-parameters.test.ts`.
**Fix ownership in G7:** `src/validator/{semantic-parameters,catalog}.ts`.
**Proves:** FR-023, DS7, SC-028, PD9 (decision 3), SC-001 for these rules.

Paths: `unknown_parameter` and `parameter_read_only` at `.../parameterId`; `value_out_of_range` and `not_a_step_value`
at `.../value` (or `/from`, `/to`); `ramp_on_stepped_parameter` and `ramp_not_automatable` at `.../rampDurationMs` for a
ramp and `.../parameterId` for a sweep. Every rule also applies to `entry.parameters[]` (`/segments/<i>/entry/parameters/<k>/...`).
**Named cases:** `SC-028 stepped values` on `osc.wave` (within 1e-6 of a step accepted; 1e-3 off every step →
`not_a_step_value` whose `allowed.steps` deep-equals the four `{name, value}` in ascending value, no `more`; the step
name as a string `value` → `schema_violation`); `PD9 osc.octave steps are cut` (1e-3 off a step → 8 unnamed steps,
nearest by numeric distance, lower value first on ties, written out in the test, `more` 293); `unknown_parameter`
`allowed` lists every example parameter ID by edit distance; values 0 and 1 accepted on a continuous parameter, -0.001
and 1.001 refused; an instant set of `voice.mode` accepted (Q15); a ramp and a sweep of `voice.mode` →
`ramp_not_automatable`; entry parameters checked.

### T052 — Family: references

**Files:** `apps/krate-demo/src/validator/semantic-references.ts`; rule fixtures for `unknown_preset`, `unknown_page`,
`unknown_pattern`, `unknown_feature`, `unknown_reference`; new `apps/krate-demo/tests/unit/validator-references.test.ts`.
**Fix ownership in G7:** `src/validator/semantic-references.ts`.
**Proves:** FR-024, FR-030 (`unknown_reference`, `unknown_feature`), S3 (manual anchors never resolved).

Fixture note: every `select_page` is `action_not_supported` under host protocol v1 (DS13), so `unknown_page`'s accept
holds no `select_page`; its reject is a `select_page` of an unknown page (`/segments/0/actions/0/pageId`).
**Named cases:** an unknown entry `presetId` → `unknown_preset` at `/segments/0/entry/presetId`; a `{ manual: "filter-section" }`
reference accepted; a `{ catalog: <the scenario hint ID> }` accepted (`allIds`); a `{ catalog: "filter.cutof" }` in a
narration entry's `references` → `unknown_reference` at `/narration/0/references/0/catalog` with `allowed` the nearest
catalog IDs; an unknown `featureIds` entry at `/segments/0/featureIds/0`.

### T053 — Family: MIDI

**Files:** `apps/krate-demo/src/validator/semantic-midi.ts`; rule fixtures for `midi_value_out_of_range`,
`midi_events_out_of_order`, `missing_note_off`, `unmatched_note_off`, `midi_type_not_supported`; new
`apps/krate-demo/tests/unit/validator-midi.test.ts`.
**Fix ownership in G7:** `src/validator/semantic-midi.ts`.
**Proves:** FR-004, FR-025 (element rules), FR-028 (`midi_type_not_supported`).

**Named cases:** note 128, channel 16, `noteOn` velocity 0 refused (`.../note`, `.../channel`, `.../velocity`); a
`noteOff` with velocity 0 accepted; channel absent means 0; `timeMs` 500 then 400 → `midi_events_out_of_order` at the
second event's `/timeMs`; a `noteOn` with no later `noteOff` of the same channel and note in the action →
`missing_note_off` at the event; a `noteOff` with no earlier `noteOn` → `unmatched_note_off`; a `controlChange` →
`midi_type_not_supported` at `.../events/<k>/type` whose message holds the capability reason of
`src/host/midi.ts:25`; a play_pattern whose (modified, in-test) snapshot pattern lacks a note-off →
`missing_note_off` at the action's `/patternId` (the pattern's events are checked like `play_events`, FR-024).

### T054 — Family: host support, presentation, audio conditions

**Files:** `apps/krate-demo/src/validator/semantic-host.ts`; rule fixtures for `action_not_supported`,
`presentation_unavailable`, `unknown_element`, `unsupported_action`, `invalid_action_arguments`,
`run_configuration_unsupported`, `plugin_has_no_event_input`, `plugin_has_no_audio_output`; new
`apps/krate-demo/tests/unit/validator-host.test.ts`.
**Fix ownership in G7:** `src/validator/semantic-host.ts`.
**Proves:** FR-028, FR-029, DS13, PD19 (findings), SC-001 for these rules.

Paths (correction 13): `action_not_supported` at the action's `/type`; `presentation_unavailable` and
`unsupported_action` at `/action`; `unknown_element` at `/elementId`; `invalid_action_arguments` at
`/arguments/<member>` (or `/arguments` when the action takes none); `run_configuration_unsupported` and
`plugin_has_no_audio_output` at `/pluginId`; `plugin_has_no_event_input` at the first note-producing action.
Contexts: the three presentation rules `{ "presentationSchema": "example/presentation-schema.json" }`;
`run_configuration_unsupported` accept `{ sampleRate: 88200, blockSize: 256, channels: "stereo" }`, reject 50000;
`plugin_has_no_event_input` shared `pluginFacts` with `eventInputs: 0` (accept has no note); `plugin_has_no_audio_output`
accept `audioOutputs` one stereo bus, reject `[]`.
**Named cases** (`validator-host.test.ts`): `PD19 presentation schema intake` (plan §7.2 row: against a file with one
`highlight` of an element absent from the schema and one unsupported action, each refused intake →
`presentation_unavailable` on every presentation action (message naming 2; the shape issue; `other_synth` and
`example_synth`), no `unknown_element` / `unsupported_action` / `invalid_action_arguments`, no `ValidatedDemo`);
`highlight` `arguments.style` not in `highlightStyles` → `invalid_action_arguments`; `durationMs` 600001 → the same;
`arguments` on `select` → the same; block size 31 and 4097 → `run_configuration_unsupported`; `select_page` of a
known page → `action_not_supported` only.

### T055 — Family: segments and durations

**Files:** `apps/krate-demo/src/validator/semantic-segments.ts`; rule fixtures for `segments_out_of_order`,
`segments_overlap`, `duration_out_of_limits`, `run_differs_from_target`; new
`apps/krate-demo/tests/unit/validator-segments.test.ts`.
**Fix ownership in G7:** `src/validator/semantic-segments.ts`.
**Proves:** FR-026 (cross-segment), FR-027, DS11, DS15 durations.

Paths (correction 13): `segments_out_of_order` and `segments_overlap` at `/segments/<i>/startTimeMs`; an action
duration at its `/durationMs` or `/rampDurationMs`; `targetDurationMs` at `/targetDurationMs`; a segment duration at
`/segments/<i>/id`; the run duration at the last segment's `/startTimeMs`; `run_differs_from_target` at
`/targetDurationMs`.
**Named cases:** each DS15 duration at min (accepted), min − 1 (refused), max (accepted), max + 1 (refused): `wait`
1..60000, `rampDurationMs` 10..60000, sweep `durationMs` 100..60000, note and chord `durationMs` 10..60000, segment
duration 1000..120000, `targetDurationMs` 1000..600000, run ≤ 600000; `run_differs_from_target` at exactly 25 % (none)
and above (warning, `valid: true`); a gap between segments accepted; a segment starting before the previous one ends
→ `segments_overlap`.

### T056 — Family: narration, IDs and review items

**Files:** `apps/krate-demo/src/validator/semantic-narration.ts`; rule fixtures for `unknown_narration_segment`,
`unknown_demo_segment`, `narration_link_mismatch`, `duplicate_id`, `unsafe_key`, `provenance_out_of_bounds`,
`needs_review` (accept + flagged), `unreferenced_narration` (accept + flagged); new
`apps/krate-demo/tests/unit/validator-narration.test.ts`.
**Fix ownership in G7:** `src/validator/semantic-narration.ts`, `src/validator/report.ts` (`outlineOf` shots only).
**Proves:** FR-005, FR-006 (shots), FR-030, FR-044, DS12, SC-010, SC-027.

Paths: `unknown_narration_segment` at `/segments/<i>/narrationSegmentId`; `unknown_demo_segment` at
`/narration/<j>/demoSegmentId` or `/shots/<k>/segmentId`; `narration_link_mismatch` at the narration entry's
`/demoSegmentId`; `duplicate_id` at the later `/id`; `unsafe_key` at the `/id` (`isSafeKey`, `src/project/keys.ts:7`,
false for `con`, `aux`, `nul`); `provenance_out_of_bounds` at `/provenance` (`checkProvenanceBounds`,
`src/project/parts.ts:162`, a `request` over 16 KiB); `needs_review` at `/narration/<j>/needsReview/reason`;
`unreferenced_narration` at `/narration/<j>/references` (absent member, no `value`, PD4).
**Named cases:** `SC-027 narration` (text `""` → `schema_violation` at `/narration/0/text`; no `estimatedDurationMs`
→ `schema_violation` at `/narration/0/estimatedDurationMs`; a segment with no narration entry →
`unknown_narration_segment`; two entries naming one segment → `narration_link_mismatch` or `duplicate_id`); `SC-010
review flags and shots` (three `needsReview` flags → `valid: true`, `reviewItems` lists all three with their reasons
and `renderReportText` prints three `REVIEW needs_review` lines with the reasons; two `shots` for one segment → the
outline's `shots` and the rendering list both descriptions under that segment in file order); IDs differing only in
case → `duplicate_id`.

### T057 — Family: timeline rule fixtures (SC-024)

**Files:** rule fixtures for `contradictory_parameter`, `transition_past_segment_end`, `transition_crosses_state_change`,
`settle_too_short`, `duplicate_marker`, `segment_not_ended`, `note_retriggered`, `note_past_segment_end`; new
`apps/krate-demo/tests/unit/validator-timeline-rules.test.ts`.
**Fix ownership in G7:** `src/validator/timeline.ts`.
**Proves:** FR-026 through the validator, SC-024, SC-001 for these rules (paths as T022 defined them).

**Named cases:** `SC-024 segment_not_ended thresholds` (no facts: a note-off 1999 ms before the final cursor →
`segment_not_ended`, exactly 2000 → accepted; `pluginFacts.tailSamples` `'48000'` at 48 kHz: 999 → refused, 1000 →
accepted; a two-segment file whose first segment's release passes its final cursor with a 5000 ms gap before the next
`startTimeMs` → still `segment_not_ended`).

### T058 — Family: quality rule fixtures (SC-025)

**Files:** rule fixtures for `too_many_simultaneous_changes`, `feature_not_demonstrated`, `change_not_heard`,
`narration_overruns_segment`; new `apps/krate-demo/tests/unit/validator-quality-rules.test.ts`.
**Fix ownership in G7:** `src/validator/quality.ts`.
**Proves:** FR-031, FR-032, SC-025, SC-001 for these rules (paths as T032 defined them).

**Named cases:** `SC-025 simultaneous changes` (five distinct parameters at one cursor, under a sounding note:
the warning with severity `warning`, `valid: true`, `validated` issued; four → none; one parameter five times → none;
`ruleOf('too_many_simultaneous_changes').severity === 'warning'`).

### T059 — The schedule compiler and the gate cases (SC-004)

**Files:** `apps/krate-demo/src/engine/compile.ts`, new `apps/krate-demo/tests/unit/{compile,gate}.test.ts`,
`apps/krate-demo/tests/unit/timeline.test.ts` (cases added).
**Fix ownership in G7:** `src/engine/{compile,errors,index}.ts`.
**Proves:** FR-050 to FR-053, FR-055, SC-004, SC-005 (1, 6), SC-021 (compile), SC-022, SC-026 (compile), PD6, PD20.

**Failing tests first:**
- `gate.test.ts` (plan §7.2 row): `SC-004 (a)` to `(h)` on a temp copy of a valid example file (`useTempDir`):
  (a) unchanged → compiles; (b) one byte flipped → `demo_file_changed`; (c) replaced by another valid file →
  `demo_file_changed`; (d) rewritten with the same bytes → compiles; (e) `{ ...validated }` → `not_validated`;
  (f) the temp directory laid out as a project (`demo.json`, `metadata/plugin-metadata.json`, the context's snapshot
  parsed from that file), after validation `filter.cutoff` removed from that file → `compile` deep-equals (a)'s
  result; (g) `sampleRate` 44100 on a 48000 validation and `blockSize` 512 on a 256 one → `run_configuration_changed`,
  the validated values succeed; (h) PD11 (decision 2): a file ending 2500 ms after its last note-off is valid without
  `pluginFacts`; validated again with `tailSamples` `'144000'` → `segment_not_ended`, no `ValidatedDemo`.
  `SC-004 the bound facts cannot be changed after issue` (plan §7.2 text). `FR-051 compile reads only the demo file`
  (`stripComments` of `src/engine/compile.ts`: exactly one of `readFile`, `readFileSync`, `createReadStream`, `open`,
  `opendir`, `readdir` calls, with argument `options.demoFilePath`). PD20's order: a hand-built object with a wrong
  `sampleRate` and a missing file → `not_validated`, not a file error.
- `compile.test.ts` (plan §7.2 row except SC-012, which T060 adds): `SC-022 two lists, same sample`; `SC-026 entry`
  (no `entry` → `parameters: []`, no `presetId`; with `entry` both carried, not counted in `durationMs`); `SC-021
  run-time ramps` (no finding, no `from`, `fromAtRunTime: true`; numeric `from` after an instant set; after
  `load_preset` run-time; the dry expansion throws nothing; `'ramp_start_unknown'` not in `RULES`); `PD6 spans`;
  `SC-022 two instant sets of different parameters keep file order`; sample arithmetic recomputed with
  `Math.round(ms * 48)` and `rampPointStep(256)` = 64 (`src/host/transitions.ts:27`); FR-052's invariant holds.
- `timeline.test.ts` additions: `SC-005 (1)` (a segment at `startTimeMs` 30000 compiles its first note to sample 0,
  not 1440000); `SC-005 (6)` (`failureOutcome` on a compiled two-segment file with a failure at
  `/segments/0/actions/3`, the SC-005 table's assertions); `PD7 set then ramp at one cursor` compile half (no `from`,
  `fromAtRunTime: true`).
Run red.
**Implementation:** plan 3.16 `compile.ts` and PD6, PD20 exactly (`expandTransitions` per span with `firstTransition`
continuing; `resolve` from `vstIdOf` and `isAutomatable`; `current` the snapshot default; `expandMidi(midi, {
sampleRate })`; FR-052's invariant throws `Error('compile invariant: ...')`). The doc comment hands R2 and R11 to
Phase 10.
**Gate:** its three test files; typecheck; lint.

---

## G8 — The Profundum fixture, `FORMAT.md`, the CLI and the shapes [P]

### T060 — Profundum fixture, mutation table and SC-012

**Files:** new `apps/krate-demo/tests/fixtures/demo-files/profundum/{demo.json,plugin-metadata.json,README.md}`,
new `apps/krate-demo/tests/unit/validator-profundum.test.ts`, `apps/krate-demo/tests/unit/compile.test.ts` (case added).
**Fix ownership in G8:** `src/validator/{semantic-*,timeline,quality,catalog,report}.ts`, `src/engine/compile.ts`.
**Proves:** FR-071, SC-003, SC-012, PD9 (the 91-ID cut).

**Failing tests first:** `validator-profundum.test.ts` (plan §7.2 row): `SC-003 the Profundum fixture is valid` (0
errors under a context of the copied snapshot, its SHA-256, the snapshot's `build` as `pluginBuild`, no facts;
`conditionsNotChecked` exactly the three); `FR-071 fixture contents` (every item of the plan row); `SC-003 mutations`
(`it.each(MUTATIONS)`, rows `{ name, planCheck, mutate(doc), rule }`, each yielding its rule among the errors and
`valid: false`); `SC-003 mutation coverage` (the rows' `planCheck` set equals {1..13, 15, 16}); `FR-071 required rows`
(check 8 `unknown_page` beside `action_not_supported`; check 9's three rows; check 12's DS6 row); `PD9 the nearest-8
cut on 91 parameters` (`morph.edit_targt` → `allowed` deep-equals plan §7.2's `{ values: [...], more: 83 }`).
`compile.test.ts` `SC-012 Profundum at 48 kHz, block 256` (every SC-012 bullet; at least one ramp `fromAtRunTime`).
`README.md` check inside the test: it names `specs/krate-demo-phase6/evidence/records/lane-p6/plugin-metadata.json`
and the SHA-256 `d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8`, and the copy's bytes hash to it.
Run red.
**Implementation:** `plugin-metadata.json` a byte copy of the lane-P6 record (`cp`, then verify the hash);
`demo.json` hand-written (at least three segments with an entry preset, an instant set of `morph.edit_target`, a
ramp and a sweep on continuous parameters, a ramp after that set with no set of its parameter since, `play_note`,
`play_chord`, `play_pattern` `pattern.low_octave_walk`, `play_events`, a holdable marker after the release, a
`needsReview` flag, `{catalog}` and `{manual}` references); `README.md`.
**Gate:** its two test files; typecheck; lint.

### T061 — `FORMAT.md` complete

**Files:** `apps/krate-demo/authoring/FORMAT.md`, `apps/krate-demo/tests/unit/format-doc.test.ts`.
**Fix ownership in G8:** none outside its two files (a validator defect it finds: blocked, correction 10).
**Proves:** FR-010 to FR-015, SC-009 (complete).

**Failing tests first:** the rest of plan §7.2's `format-doc.test.ts` row: `rules table equals the registry` (IDs and
severities, one row each); `limits table equals limits.ts`; `the seven timeline subsections and the
requested-duration sentence`; `every example validates with 0 errors` (default example context);
`every illustration yields exactly its rule, and its rule needs no context` (the set of error rule IDs equals
`[ruleId]`, `needsContext` false); `FORMAT.md names no plugin and no source file` (no `src/`, no `.ts`, no `.cpp`, no
plugin directory name of `plugins/`); `the timing-class table equals TIMING_CLASS` (over `ACTION_KINDS`); `the
timeline chapter has the same-time, sounding, known-start and entry-state paragraphs`; `the rules table header is
exactly Rule | Severity | Triggered when | How to fix`; `no plan § and no ai_vst_demo string`; `the encoding section
states the BOM and UTF-16 rule`; `the report section equals the renderer`; the parser's new cases. Run red.
**Implementation:** PD16's conventions; DS18's contents: `## Encoding`; one section per action with a worked
`<!-- example -->` (a complete demo file); `## Timeline` (the class table, the four paragraphs, the seven `###`
subsections, `action_failed` named under `Failed actions`, DS6's run-time ramp start and its "set the parameter
instantly first" advice); `## Rules` (every registry row, plus FR-029's statement that check 14 covers only what the
file and run configuration decide); `## Limits`; `## Report` (how to act on each field; one `report-example` block);
`## Report illustrations` (at least five rules, none that needs a context). Written for an LLM author; no plugin name,
no source path, no reference to the planning document.
**Gate:** `format-doc.test.ts`; `npm run check:plugin-names`; typecheck; lint.

### T062 — CLI: `validate` and `run`

**Files:** `apps/krate-demo/src/cli/{validation-inputs,validate,run-gate}.ts`, new
`apps/krate-demo/tests/helpers/import-graph.ts`, new `apps/krate-demo/tests/unit/{validate-cli,run-gate-cli}.test.ts`.
**Fix ownership in G8:** its own files only.
**Proves:** FR-060, FR-061, DS17 (CLI), PD14, PD15, PD18, SC-013, SC-014.

**Failing tests first** (plan §7.2 rows; projects from `buildFixtureProject` with `snapshot: () => <the example
snapshot with the fixture's build kept>`, `fixture-project.ts:78-84`; `runCliChild`, `tests/helpers/cli.ts:47`;
listings with `listTree`, `tests/helpers/listing.ts:18`):
- `validate-cli.test.ts`: `SC-013 validate` (exit 0 for a valid file and 1 for an invalid one; `demo-file` and
  `validation-report` recorded; stdout holds the outline, every review item and every finding; two runs give
  byte-identical reports; `git status --porcelain` of the repo unchanged, via `execFileSync('git', ...)`; without a
  current snapshot exit 1 naming `krate-demo metadata`); `FR-060 validate writes only the report and the manifest`;
  `DS17 a plugin-build that is not current`; `PD15 provenance refusal writes nothing`; a usage error (no
  `<projectDir>`) exits 2 with `VALIDATE_USAGE`.
- `run-gate-cli.test.ts`: `SC-014 run on an invalid file` (exit 1, the rendering on stdout); `on a valid file` (exit 3,
  stdout empty, stderr exactly `krate-demo run: replay not implemented yet (roadmap Phase 10)\n`, PD18); `writes
  nothing` (listing with bytes identical before and after, both cases); `run-gate.ts reaches no host-starting module`
  (the runtime import graph of `src/cli/run-gate.ts` holds none of `src/host/launcher.ts`, `client.ts`,
  `adapter.ts`, nor `src/host/index.ts` or `src/metadata/index.ts`); the scanner's own cases (`import type` and
  `export type` statements are not edges; `import { type X }` is; `export ... from` and `import()` are edges).
Run red.
**Implementation:** plan 3.18 and PD15's write order exactly (atomic temp-and-rename write, the idiom of
`src/cli/metadata.ts:62-80`); `run-gate.ts` runtime imports `validation-inputs.ts`, `usage.ts`,
`src/validator/gate.ts`, `src/validator/render-text.ts` only.
**Gate:** its two test files and `cli.test.ts`; typecheck; lint.

### T063 — SC-008 shapes, DS3 aliases and the maximal file

**Files:** new `apps/krate-demo/tests/unit/validator-shapes.test.ts`.
**Fix ownership in G8:** `src/validator/{schema-findings,gate,presentation-intake}.ts`.
**Proves:** DS2, DS3, SC-008, R9.

**Failing test first:** `SC-008 every printed shape` (`it.each` over SC-008's 13 rows, each one action in a
`oneSegmentFile` with a trailing `wait` long enough for every effect and `targetDurationMs` equal to its run; the
exact set of error and warning rule IDs per row; for refused rows the fix-hint text); `DS3 every alias` (PD3's ten
rows; exactly one `noncanonical_name` at the alias's pointer, fix hint naming the canonical form; the segment
`description` row has no `required` finding); `R9 a maximal file validates` (64 segments × the most actions their
durations allow within DS15, 4096 events in one `play_events`: 0 errors, no wall-clock bar). Run; any red is a
validator defect, fixed in the owned files or returned blocked (correction 10).
**Gate:** the file; typecheck; lint.

---

## G9 — Pins and the package check [P]

### T070 — The pin script, every pinned rendering and `report-text.test.ts`

**Files:** new `apps/krate-demo/tests/helpers/pin-report-texts.ts`; new `reject.txt` / `flagged.txt` in every
`tests/fixtures/demo-files/rules/<ruleId>/`; new `tests/fixtures/demo-files/profundum/report.txt`; new
`tests/fixtures/demo-files/cap/{over-200.json,over-200.txt}`; new `apps/krate-demo/tests/unit/report-text.test.ts`.
**Proves:** SC-006 (pins, the 200 cap), SC-011 (every report), SC-023, FR-045, PD13.

**Failing test first:** `report-text.test.ts` (plan §7.2 row): `SC-006 pinned renderings` (every rule fixture's reject
or flagged report and the Profundum report equal their `.txt`, compared as LF); `SC-006 the 200 cap` (plan 3.19's
`over-200.json`: the late schema finding is kept and first, the kept semantic findings are `/segments/0/actions/0` to
`/198` in numeric pointer order, `omittedFindings` = total − 200, and the pin); `SC-011 every report validates
against the report schema` (every fixture's report: accept, reject, flagged, Profundum, cap, examples are T061's);
`SC-023 outline times` (the plan row's five actions and the matching five rendered lines); `FR-045 determinism`. Run
red (no pins).
**Implementation:** `pin-report-texts.ts` (Node, run by `npm run pin:reports` from `apps/krate-demo`): for each rule
directory, the Profundum fixture and the cap file, validate under the same context the tests use and write
`renderReportText(report)` (LF) beside it; it writes only under `tests/fixtures/demo-files/`. Write `over-200.json`
(plan 3.19). Run `npm run pin:reports` once, read the diff of every written `.txt` (each must show its rule, its path
and a fix hint), then run the test green.
**Gate:** `report-text.test.ts`; typecheck; lint.

### T071 — Package: no dependency added (SC-018)

**Files:** `apps/krate-demo/tests/unit/package.test.ts` (one case added).
**Proves:** SC-018 (package half), FR-074.

**Failing test first:** `SC-018 phase 7 adds no dependency`: `dependencies` deep-equals `{ ajv: "8.20.0" }`,
`devDependencies` deep-equals the seven pins of `package.json:19-27` (`@eslint/js` 10.0.1, `@types/node` 24.19.5,
`eslint` 10.17.0, `typescript` 6.0.3, `typescript-eslint` 8.76.0, `vite` 8.4.4, `vitest` 5.1.2). It is green at once
(nothing was added): record that in the task's notes (a guard, not a behaviour change).
**Gate:** the file; typecheck; lint.

---

## G10 — Integration (sequential)

### T080 — CI workflow and the commit-gate mirror (written, NOT pushed)

**Files:** `.github/workflows/demo-ci.yml`, `tools/hooks/guard-ci-gates.js`.
**Proves:** SC-020 (written; proved by lane CI), FR-074.

No vitest test of its own: `tests/unit/contract-globs.test.ts:49` already proves each `test:contracts` glob names a
file, and `tools/lint-gate-mirrors-ci.js` proves the mirror. Edits (plan §8.3):
- `demo-ci.yml` job `orchestrator-windows`, step `contract tests` (`:106-121`): the `node --test` line (`:110`) gains
  `"contracts/demo-file/*.test.mjs" "contracts/validation-report/*.test.mjs"` at its end; both description strings
  of the step (the `::error` text and the count script's third argument) become "project, host-protocol, host-session,
  plugin-metadata, midi-pattern, demo-file and validation-report schema fixtures". The count logic is unchanged.
- `guard-ci-gates.js` `NODE_SUITES` entry for `demo-ci.yml` with `cwd: 'apps/krate-demo'` (`:124-127`): its `args`
  gain `'contracts/demo-file/*.test.mjs', 'contracts/validation-report/*.test.mjs'`.
**Gate (TOOLING):** `node --check tools/hooks/guard-ci-gates.js`; `npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`;
`node tools/lint-gate-mirrors-ci.js --self-test`; `node tools/lint-gate-mirrors-ci.js`;
`node tools/lint-serial-test-runs.js`; `node tools/lint-test-scope.js`; `node tools/lint-tidy-scope.js`.
**ORCH:** `contract-globs.test.ts` green; `npm run test:contracts` green. **Never push; CI is lane CI (the user).**

### T081 — `lanes.md` and the PENDING-CI list

**Files:** new `specs/krate-demo-phase7/evidence/lanes.md`.
**Proves:** the lane register (spec "Lanes that need the user or the main loop", plan §10).

Write in the form of `specs/krate-demo-phase6/evidence/lanes.md` (header bullets, then one table per lane with the
rows SC / Why a lane / What the user does first / Exact command / What it runs / Record / Pass / Status):
- Header: Windows only; sources (spec "Lanes" `spec.md:1090-1103`, plan §10 `plan.md:1270-1280`); **Phase base**
  copied from `records/start.md` (T001) with its commit subject; this phase executes nothing (roadmap :1155), so it has
  no main-loop lane.
- **Lane CI** (the user): SC-020, and the CI re-run of every ORCH case (`orchestrator-windows`, `demo-ci.yml:49-210`:
  typecheck, lint, vitest none skipped, contract tests, no-ai, plugin-names). What the user does first: opens the
  roadmap-wide pull request into `main`. Command: none (the pull request triggers `demo-ci.yml` and `ci.yml`). Record:
  the job log lines quoted in `specs/krate-demo-phase7/compliance.md`. Pass: `orchestrator-windows` "contract tests"
  notice counting the two new globs with none skipped, and `ci.yml`'s `lint-gate-mirrors-ci.js` step (`ci.yml:469-470`)
  green. Status `pending: CI`.
- **PENDING-CI** section: one row, SC-020 → `demo-ci.yml` job `orchestrator-windows` step `contract tests`, and
  `ci.yml`'s gate-mirror step. Every other SC is proved in the gate on the dev box (plan §7.5).
- **Not needed** line: a plugin build, a real-host session, pluginval, `tools/gen-screenshots.js`, the CPU lane, a
  window or recording, voice files, an authoring trial (Phase 8) (spec `:1098-1103`).
**Self-check:** every SC id named in the file exists in `spec.md`; every path it names exists.

### T082 — Closing: repo lints and the record

**Files:** new `specs/krate-demo-phase7/evidence/records/closing.md`.
**Proves:** SC-018 (`check:no-ai`, `check:plugin-names`), rule 1 (scope fence), the repo lints of the phase.

No new test. In order, one at a time, each quoted by its last line in `closing.md`:
1. From the repo root: `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`,
   `node tools/lint-tidy-scope.js`, `node tools/lint-gate-mirrors-ci.js --self-test`, `node tools/lint-gate-mirrors-ci.js`.
   Not applicable, stated as such: `node tools/lint-odr.js` (no C++ changed) and the plugin lints
   (`lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`: no `plugins/`
   path changed).
2. From `apps/krate-demo`: `npm run check:no-ai`, `npm run check:plugin-names`.
3. Scope fence: `git status --porcelain=v1 --untracked-files=all -- plugins dsp extern tests cmake apps/krate-demo/host apps/krate-demo/fixture-plugin apps/krate-demo/probes apps/krate-demo/patterns apps/krate-demo/src/host apps/krate-demo/src/metadata`
   prints nothing; `git status --porcelain=v1 -- tools` prints only `tools/hooks/guard-ci-gates.js`.
4. `closing.md`: every command above with its last line, the phase base from `start.md`, and the hand-off: "deferred
   to the user: lane CI (open the roadmap-wide pull request); no main-loop lane in this phase."
**Gate:** the workflow's gate after G10 runs ORCH and TOOLING as usual; this task never re-runs a lane that already
passed on the same files (a green result is final).

---

## Notes for the comply step

- Decisions 1 to 3 (plan §13): cite the ruling the build followed (the defaults above unless the user ruled).
- SC-019 is withdrawn (spec); FR-073 withdrawn.
- Spec wording the plan raised, which no task edits: FR-060 "preceded by the outline" (PD10); SC-004 (h)'s numbers
  (PD11); DS7 / DS16 on step lists over 32 (PD9); FR-070's per-fixture context (correction 8).
