# Tasks: Krate Demo Phase 8, the Authoring Pack and the External-LLM Trial

**Spec:** `specs/krate-demo-phase8/spec.md` (DS1 to DS9, FR-001 to FR-064, SC-001 to SC-029, Clarifications Q1 to Q8,
DS1, DS4 and DS5 of 2026-12-18). **Plan:** `specs/krate-demo-phase8/plan.md` (§1 build order G1 to G8, PD1 to PD14,
§3 module design 3.1 to 3.11, §4 contracts and catalog fixtures, §6 safety, §7 test plan, §8 build integration, §10
lanes, §11 risks R1 to R12, §12 name check, §13 one open decision, §14 spec amendments).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 8 (:1159-1234; "Does NOT: call a model, replay anything, or list
presentation elements" :1231-1232; "Needs from the user: the trial" :1234); Decisions log (:46-99, binding);
Cross-Cutting Constraints (:2103-2175); Removed or Moved by Ruling (:2062-2097).
**Date:** 2026-12-18. **Branch:** `feat/krate-demo`. HEAD at writing: `fa0c2acc1` (only `specs/krate-demo-phase8/`
untracked). **Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15).

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time: each task creates new files, or edits an
  existing file that no other task of its group touches; no [P] task edits a shared file (`package.json`, a tsconfig,
  the eslint or vitest config, a barrel `index.ts`, a CI workflow, a commit-gate hook, `.gitattributes`, an entry file
  such as `src/cli/run.ts`). Every shared-file edit this phase needs is made up front by the scaffold (T002) or by the
  integration group (G7). Every other group is **sequential**.
- Each task section is the executor's binding instruction: files, the failing test to write first (file, case names,
  assertions), the implementation, and the lane that verifies it. Where `plan.md` holds a signature block, a table, a
  JSON shape or a PD, the task names it and **that plan text binds the task as if copied here**. A task never changes
  an FR or an SC.
- **Canonical order: failing test → implement → zero warnings → tests pass.** The scaffold (T002) freezes every new
  exported TypeScript signature with placeholder bodies that throw `new Error('not implemented yet (T0xx)')` naming the
  owning task. After G2 each module task writes its own test file first, runs it red (by a placeholder's throw, a
  missing file or an assertion, never a type error), then implements. A task whose cases check data or code that an
  earlier group already built (T016, T041) runs its cases at once; a red there is a defect it diagnoses (see its
  "fix ownership" line).
- **No probe** in this phase: nothing the roadmap calls a probe, no entry in `specs/krate-demo/probes/results.md`.
- **No C++** is added or changed (plan §7.4, §8.2): no CMake option or target, no clang-tidy target, no scan-root
  extension of `tools/affected-tests.js`, `tools/tidy-changed-files.js` or `tools/header-consumers.js` (the first C++
  test executable under `apps/krate-demo/` was Phase 5's), no ODR search for a C++ type (plan §12).
- **No file under `plugins/` changes in the build stage** (plan §9, FR-063). The one exception the spec allows,
  `plugins/profundum/demo/metadata.json`, changes only by a recorded trial lesson, which is the main loop's work after
  lane T8 (FR-053), never a task here.
- Never commit, never push, never trigger CI. The main loop commits; the user pushes and opens the roadmap-wide pull
  request.

### Preconditions the main loop meets before the build stage

1. **Plan §14's three spec amendments are in `spec.md`** (FR-002 reads the snapshot through `parseSnapshot` over the
   bytes of the `readFile` dependency; the "Changes to an earlier phase's code" review note lists
   `src/metadata/snapshot.ts`, `src/cli/validation-inputs.ts`, `.gitattributes` and `tests/unit/cli.test.ts`'s help
   assertion; DS5 / FR-004 name the pack schema's own `$id` `urn:krate-demo:authoring-pack:demo-file:v1` and its
   `$comment`). Today (`spec.md:321`) FR-002 still says `readSnapshot`. T001 checks the three and stops if one is
   missing.
2. **Plan §13 was ruled (a) by the user on 2026-12-18 and is encoded in the spec (DS8, FR-056a, SC-024).** T031 and
   T051 implement it from the start (see their "Reminder ruling" notes); no `retry_tasks` is needed. The text below
   is the pre-ruling instruction, kept for the record: until the user
   rules and the ruling is an FR and an SC case in the spec, the build implements DS8 as written (`round` exits 2 on
   zero or several `json` blocks and consumes no round; `record.md` has no reminder field; `--check` knows no
   reminder; `lanes.md` says any message other than the round's `message.txt` voids the trial). A ruling of (a)
   rewrites T031 (the reminder field in `finish` and `--check`, one SC-024 self-test case) and T051 (`lanes.md`), and
   both are re-run through `retry_tasks`; a ruling of (b) adds one sentence to DS8 and to `lanes.md`'s "Trial counting"
   section and changes no code.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** EMPTY. **`test_targets`:** EMPTY. **`plugins_touched`:** EMPTY. No task's file list holds a
  `plugins/`, `dsp/`, root `tests/`, C++ or CMake path, so `touchesNative` (`.claude/workflows/krate-demo-phase.js:615`)
  is false for every group: the NATIVE lane does not run, and no plugin lint is reached.
- **Parallel groups:** G3, G4, G5 and G6 are `parallel=true`; their file lists are pairwise disjoint within each group
  (checked when this file was written). G1, G2 and G7 are sequential.
- **Gate lanes per group:** ORCH after G2 to G7 (every group touches `apps/krate-demo/`, `:616`); TOOLING after G3
  (T017 changes `tools/lint-demo-no-ai.js`) and after G7 (T050 changes `.github/` and `tools/hooks/`), `:617`. The lane
  scripts under `specs/krate-demo-phase8/evidence/` (T031, T042, T051) are reached by no gate lane (`:615-617` read
  `apps/`, `tools/`, `.github/` only), so each of those tasks runs its own checks (`node --check`, the T8
  `--self-test`, `lint-demo-no-ai.js --root`) and quotes their last lines; T052 runs the closing set once.
- **Build tree:** none. No gate and no agent builds anything in this phase; lane P8 (the main loop) builds in
  `build/krate-demo-probes`.
- **Planned stops** (each returns **blocked** naming the reason, having written nothing further): T001 (a non-clean
  working tree outside `specs/krate-demo-phase8/`, a §14 amendment missing from `spec.md`, an Ajv version other than
  8.20.0, or a name-check hit); any task that needs a frozen signature changed (rule 7); any task that would change the
  demo-file schema (rule 9).

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change in the build stage: `apps/krate-demo/package.json` (T002 only);
   `.gitattributes` (T002 only); `apps/krate-demo/src/authoring/**`; `apps/krate-demo/src/cli/{run,usage,stubs,help,
   export-pack,validation-inputs}.ts`; `apps/krate-demo/src/metadata/snapshot.ts` (T012 only);
   `apps/krate-demo/src/validator/tables.ts` (T011 only); `apps/krate-demo/contracts/catalog/**` (new);
   `apps/krate-demo/authoring/AUTHORING.md` (new); `apps/krate-demo/authoring/examples/profundum/**` (new);
   `apps/krate-demo/tests/{unit,helpers}/**`; `apps/krate-demo/tests/fixtures/authoring/**` (new);
   `tools/lint-demo-no-ai.js` (T017 only); `.github/workflows/demo-ci.yml` and `tools/hooks/guard-ci-gates.js` (T050
   only); `specs/krate-demo-phase8/**`. Never: anything under `plugins/`, `dsp/`, root `tests/`, `extern/`, `cmake/`,
   other `tools/` files, `apps/krate-demo/{host,fixture-plugin,probes,patterns}/`, `apps/krate-demo/authoring/FORMAT.md`
   (changed only by a trial lesson, FR-064), `apps/krate-demo/contracts/{demo-file,presentation,host-protocol,
   host-session,project,plugin-metadata,midi-pattern,validation-report}/`, `apps/krate-demo/src/{host,presentation,
   capture,narration,assembly,engine,project}/`, any `src/validator/` file but `tables.ts`, any `src/metadata/` file but
   `snapshot.ts`, `tsconfig.json`, `vitest*.config.ts`, `eslint.config.mjs`, `apps/krate-demo/contracts/package*.json`,
   `apps/krate-demo/package-lock.json`, `specs/krate-demo-phase{1..7}/`, `specs/krate-demo/`.
2. **Never the user's real setup.** Nothing loads a plugin or starts a host in a gate or in a task. Every test writes
   only under `os.tmpdir()` through `useTempDir` (`apps/krate-demo/tests/helpers/temp-dir.ts:55`) and removes what it
   made; CLI cases run on `buildFixtureProject` projects (`tests/helpers/fixture-project.ts:194`), whose env points the
   system VST3 roots at stubs. No test writes into the repo tree. Nothing reads or writes `%PROGRAMDATA%`, a system
   plug-in folder or the user's settings; no editor opens, so no remembered zoom is touched. Agent scratch under
   `F:/tmp/krate-demo-phase8/`, gate logs under `F:/tmp/gate/krate-demo-phase8/`.
3. **Never a lane that needs the user or the main loop.** No agent builds a plugin bundle target, runs pluginval,
   `tools/gen-screenshots.js`, `tools/run-cpu-tests.js`, `tools/gen-site.js` for lane T8, a recorder or an LLM, pushes
   or triggers CI. No agent runs `lane-p8-pack.mjs` without `--check`, `lane-t8-trial.mjs start | round | continue |
   finish`, or `lane-u8-review.mjs` once lane P8's record exists. Those are lanes P8, U8, T8 and CI (`lanes.md`, T051).
4. **No AI inside, no network.** No model, speech or MCP package or call; no new dependency at all (FR-062, SC-019); no
   `fetch`, `node:http(s)`, `node:net`, `node:tls`, `node:dgram`, `node:dns` in any `.ts` or `.mjs` file, the lane
   scripts included; no tokenizer (DS7). No exported name or path under `src/` holds a word starting with `ingest`,
   `planner`, `prompt`, `llm`, `tts`, `speech`, `approval`, `approve` or `mcp` (`tests/unit/source-scan.test.ts:61`).
   No plugin name in `src/`, `authoring/` (outside `examples/`) or a `*.schema.json` (`npm run check:plugin-names`,
   `tools/lint-demo-plugin-names.js:9-12`, :27); plugin facts live in `tests/fixtures/` and
   `authoring/examples/profundum/` only.
5. **Semantic, never positional.** No member of the catalog schema, a type, a fixture or an example holds a VST
   parameter ID, an index, a screen coordinate, a size or a file path (FR-012). Nothing is identified by array
   position.
6. **Zero warnings.** `tsc` strict (`npm run typecheck`), `eslint . --max-warnings 0` (`npm run lint`). Never a
   suppression without a one-line reason on the same line (`// eslint-disable-next-line <rule> -- <reason>`). vitest:
   no `.skip`, `.only`, `.todo`, `skipIf`, `runIf`. Never a bit-exact digest over float samples (none arise here).
7. **Frozen signatures.** After G2 every exported signature under `src/authoring/`, `src/cli/export-pack.ts` and the
   `export-pack` additions to `usage.ts` is frozen (plan §3 as amended by the corrections below); after G3 the same
   holds for `tests/helpers/authoring-fixtures.ts` (T015) and `parseSnapshot` / `requireCurrentInputs` /
   `failureLine` (T012); after G5 for `specs/krate-demo-phase8/evidence/lane-common.mjs` (T031). A task adds private
   helpers in its own files freely; a change to a frozen signature is STOP AND SURFACE (return blocked naming the
   signature and the reason), never an edit of another task's file.
8. **One heavy job at a time.** A [P] task runs only light commands on its own files, from `apps/krate-demo`:
   `npx tsc --noEmit -p tsconfig.json`, `npx eslint <its files> --max-warnings 0`, `npx vitest run <its test files>`,
   `node --test <its .mjs>`, and from the repo root its own `node --check` / `--self-test`. Never `npm ci`, never a
   build, never the whole vitest suite (the group's gate runs it).
9. **The demo-file schema and `FORMAT.md` do not change in the build stage.** A task that finds it would need a change
   to `contracts/demo-file/demo-file.schema.json` or `authoring/FORMAT.md` STOPS AND SURFACES: such a change belongs to
   a trial lesson (FR-064), in one commit with the `FORMAT.md` field-reference edit, every example and every
   `FORMAT.md` example still validating (`tests/unit/format-doc.test.ts`).
10. **Version checks where read.** `parseSnapshot` keeps `readSnapshot`'s `schema_version` check
    (`src/metadata/snapshot.ts:68-77`); the exporter validates `catalog.json` against `urn:krate-demo:catalog:v1` before
    any write (FR-013); lane P8 and lane T8 `--check` validate the pack's `catalog.json` with `validateCatalogShape`.
11. **Byte-stable files.** Every new file under `apps/krate-demo/authoring/`, `contracts/catalog/fixtures/` and
    `tests/fixtures/authoring/` is written with LF line endings and UTF-8 without a byte order mark (PD14; T002 adds the
    `.gitattributes` lines before any of them exists). JSON files end with one `\n`.

### Lanes (referenced by every task)

- **Orchestrator lane (ORCH)** (`krate-demo-phase.js:633-644`), from `apps/krate-demo`: `npm ci`, `npm run typecheck`,
  `npm run lint`, `npx vitest run` (the whole suite: every changed file is orchestrator code, plan §8.4),
  `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`. Opt-in files (`tests/host-real/`) are
  never collected (`vitest.config.ts` includes `tests/unit/**/*.test.ts` only); this phase adds none.
- **Native lane:** not reached (no C++, no `plugins/` path). T052 records that `tools/lint-odr.js` and the plugin lints
  are not applicable.
- **Tooling lane (TOOL)** (`:690-697`): for a changed `tools/*.js`, `node --check <file>` and its `--self-test`; for a
  changed workflow, `npx --yes yaml@2.6.1 valid < <file>`; `node tools/lint-serial-test-runs.js`,
  `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`.
- **Lanes no agent runs:** P8 (main loop, SC-014), U8 (the user, SC-015), T8 (the user, SC-016 to SC-018), CI (the
  user, SC-023). Registered in `specs/krate-demo-phase8/evidence/lanes.md` (T031 starts it, T051 completes it).

### Corrections to the plan made in this task list (binding; no FR or SC changes, every assertion kept)

1. **The scaffold holds every shared-file edit except CI.** T002 writes `package.json`'s catalog glob with a failing
   placeholder contract test, all four PD14 `.gitattributes` lines (the plan put the trial-record line in G7), every
   `src/authoring/` module and `src/cli/export-pack.ts` with frozen signatures, and the CLI's `usage` / `run` / `stubs`
   / `help` edits. The plan's G1 edits of `demo-ci.yml` and `tools/hooks/guard-ci-gates.js` move to the integration
   group (T050); until then both files still agree with each other, so `tools/lint-gate-mirrors-ci.js` stays green.
2. **`parseCommand('export-pack', ...)` is implemented in the scaffold**, test first, in a new
   `tests/unit/export-pack-usage.test.ts` (T002), so T040's CLI cases start from a parsed command.
3. **`authoring-pack.test.ts` is split for ownership.** The catalog-only cases of plan §7.2 (`catalog.json validates
   against catalog.schema.json`, `the catalog schema's action type enum equals the set of ACTION_KINDS[].type`,
   `FR-011 every catalog list equals the authoring view's`, `FR-014 snapshot and pluginBuild equal the inputs`,
   `FR-015 ...`, `SC-008 catalog.json is the canonical value pretty-printed`, `the committed valid contract fixture
   equals the example catalog`) move to a new `tests/unit/authoring-catalog.test.ts` (T020) over `buildCatalog` and
   `serializeCatalog`. `authoring-pack.test.ts` (T030) keeps the pack-level cases and repeats the fixture equality on
   the pack's `catalog.json` bytes.
4. **`authoring-pack-profundum.test.ts` is split.** Its example cases (`SC-005 every Profundum example validates with
   0 errors, 0 warnings, 0 review items`, `SC-005 coverage ...`, `FR-033 every narration entry of the walkthrough has a
   reference`) move to a new `tests/unit/authoring-examples-profundum.test.ts` (T016), which validates each example
   with `validateDemo` directly, so the examples are written and proven in G3, before `buildPack` exists. The pack cases
   (SC-002, SC-007, SC-008, PD14) stay in `authoring-pack-profundum.test.ts` (T041).
5. **`catalog-complete.test.ts` takes its example catalog from the committed contract fixture**
   `contracts/catalog/fixtures/valid/example-catalog.json` (T010), parsed as an `AuthoringCatalog`, because
   `buildCatalog` is written in the same group (T020). Its `no difference for the Profundum pack` case moves to
   `authoring-pack-profundum.test.ts` (T041), over `buildCatalog` on the Profundum snapshot copy.
6. **New unit test files, adding cases and replacing none:** `tests/unit/validation-inputs-export.test.ts` (T012,
   PD3), `tests/unit/write-pack.test.ts` (T014, PD4 on the `PackFsOps` seam), `tests/unit/authoring-fixtures.test.ts`
   (T015), `tests/unit/authoring-examples.test.ts` (T022, PD7's three stages on the neutral tree).
7. **One shared test helper, `tests/helpers/authoring-fixtures.ts`, written in G3 (T015)** and frozen after it: the
   neutral example tree's path, a writer of tree copies with a chosen `pluginVersion`, omissions and additions, and the
   example `BuildPackInput`. T020, T021, T022, T030 and T040 use it.
8. **The valid catalog fixture is generated, then pinned to the exporter.** T010 writes
   `valid/example-catalog.json` with a scratch Node script under `F:/tmp/krate-demo-phase8/` (never committed) that
   assembles PD5's members from the existing modules (`authoringView`, `tables(...).actions`, `LIMITS`,
   `HOST_PROFILE.midi`, the example snapshot's SHA-256 and `plugin-build.json`, `generatedBy.version` `0.1.0`,
   `formatVersion` read from the demo-file schema) and serialises it by PD5's rule. T020 asserts that
   `serializeCatalog(buildCatalog(...))` equals the committed file byte for byte. If they differ and T020's output
   follows PD5 where the fixture does not, T020 (the only G4 task touching `contracts/catalog/`) replaces the valid file
   with its output, re-runs `node --test contracts/catalog/catalog-contract.test.mjs` (the invalid files are member
   removals and plants, unaffected), and reports the difference in its notes.
9. **`authoring-pack-refusals.test.ts`:** T030 writes the `buildPack` cases; T040 appends `exportPack leaves no pack
   directory and no staging directory on either refusal` (the only G6 task touching the file).
10. **`lanes.md` is started by T031** with its header and the "Trial counting" section (the T8 self-test reads the
    section, SC-027); T051 adds the lane entries and the PENDING-CI list.
11. **SC-019's dependency half compares the dependency maps, not the whole file.** Plan §7.3 says `git diff <phase
    base> -- apps/krate-demo/package.json ...` is empty, but T002 changes `package.json`'s `test:contracts` script. SC-019
    reads "diff of the dependency maps against the phase base: empty": T052 compares the parsed `dependencies`,
    `devDependencies`, `optionalDependencies` and `peerDependencies` of `apps/krate-demo/package.json` and
    `apps/krate-demo/contracts/package.json` at the phase base (`git show <base>:<path>`) with the working tree's, and
    requires `git diff <base> -- apps/krate-demo/package-lock.json apps/krate-demo/contracts/package-lock.json` to be
    empty.

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red | Green from |
|---|---|---|
| G1 | none (records only, no gate) | |
| G2 | `npm run test:contracts`: the placeholder `contracts/catalog/catalog-contract.test.mjs`, one `test` failing with `not implemented yet (T010)` (T002 step 2) | G3 (T010) |
| G3 to G7 | none | |

Any other red is a real red.

---

## Dependency overview

```
G1  (seq)  T001 phase base, §14 amendment check, tool versions, name check
G2  (seq)  T002 scaffold (package.json glob + placeholder contract test, .gitattributes, every src/authoring signature,
                index.ts final, cli/export-pack.ts placeholder, usage/run/stubs/help, interfaces/cli/metadata-cli rows,
                export-pack usage parse with its test)
G3  [P]    T010 catalog contract (schema, fixtures, contract test)    T011 tables().catalog.scenarioHints (FR-020)
           T012 parseSnapshot + requireCurrentInputs export + failureLine (PD2, PD3)
           T013 bundle-schema.ts + pack-schema.test.ts (PD1, SC-006)  T014 write-pack.ts (PD4)
           T015 neutral example tree + authoring-fixtures helper       T016 Profundum examples (FR-033, SC-005)
           T017 tools/lint-demo-no-ai.js --root (PD13, FR-055)
G4  [P]    T020 catalog.ts + catalog-schema.ts (PD5)   T021 complete.ts (PD6, SC-004)
           T022 examples.ts (PD7)                       T023 AUTHORING.md + authoring-doc.test.ts (PD10, SC-011, SC-012)
G5  [P]    T030 build-pack.ts + authoring-pack + refusals (SC-007, SC-008)
           T031 lane-common.mjs + lane-t8-trial.mjs + lanes.md "Trial counting" (PD11, PD12, SC-024 to SC-029)
G6  [P]    T040 export.ts + cli/export-pack.ts + export-pack-cli (SC-001, SC-005, SC-009, SC-010, SC-013)
           T041 authoring-pack-profundum.test.ts (SC-002, SC-004 Profundum, SC-007, SC-008)
           T042 lane-p8-pack.mjs + lane-u8-review.mjs (SC-014, SC-015 scripts)
G7  (seq)  T050 CI workflow + gate mirror (written, NOT pushed)   T051 lanes.md + PENDING-CI   T052 closing lints
           ── the main loop: lane P8 ── the user: lane U8, lane T8 (+ lessons, FR-053, FR-054), lane CI ──
```

### SC → task map

| SC | Gate task(s) | Lane | SC | Gate task(s) | Lane |
|---|---|---|---|---|---|
| SC-001 | T002 (parse), T040 | | SC-016 | T031 (script, `--check`) | T8 |
| SC-002 | T041 | | SC-017 | T031 (`record.md` fields) | T8 |
| SC-003 | T010 | | SC-018 | T031 (lesson lines in `--check`) | T8, then ORCH by the main loop |
| SC-004 | T011, T021, T030 (refusals), T041 (Profundum) | | SC-019 | T017, T052 | |
| SC-005 | T016, T022, T040 | | SC-020 | T023 (AUTHORING.md neutral), T052 | |
| SC-006 | T013 | | SC-021 | T052 (scope listing); the comply step quotes the diff | |
| SC-007 | T030, T041 | | SC-022 | every ORCH gate | |
| SC-008 | T020, T030, T041 | | SC-023 | T050 (written) | CI |
| SC-009 | T014 (writer), T040 | | SC-024 | T031 | |
| SC-010 | T040 | | SC-025 | T031 | |
| SC-011 | T023 | | SC-026 | T031 | |
| SC-012 | T023 | | SC-027 | T031, T051 (`lanes.md` re-checked) | |
| SC-013 | T040 (+ `check:no-ai` in ORCH) | | SC-028 | T031 (P8 / U8 check functions) | |
| SC-014 | T042 (script) | P8 | SC-029 | T031 | |
| SC-015 | T042 (script), T031 (`checkLaneU8Judgement`) | U8 | | | |

---

## G1 — Phase start (sequential)

### T001 — Phase base, spec amendments, tools, name check

**Files:** new `specs/krate-demo-phase8/evidence/records/start.md`.
**Proves:** the phase base the comply step, `lanes.md` and `lane-common.mjs`'s `phaseBase()` read (plan header).

No test (records, not code). From the repository root, before any other task:
1. **Planned stop check.** `git status --porcelain=v1 --untracked-files=all` must print only lines under
   `specs/krate-demo-phase8/`. Otherwise STOP AND SURFACE.
2. **Spec amendments (plan §14).** In `specs/krate-demo-phase8/spec.md`: FR-002's paragraph contains `parseSnapshot`;
   the review note "Changes to an earlier phase's code" contains `src/metadata/snapshot.ts`,
   `src/cli/validation-inputs.ts` and `.gitattributes`; DS5 or FR-004 contains
   `urn:krate-demo:authoring-pack:demo-file:v1`. Any one missing: STOP AND SURFACE naming it (precondition 1).
3. `git rev-parse HEAD` → the phase base (the parent of Phase 8's first build commit). `node --version` (v24),
   `npm --version`, and `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"`, which must
   print `8.20.0` (plan §5); anything else: STOP AND SURFACE. `pandoc --version` first line (recorded, used only by lane
   T8 through `tools/gen-site.js`).
4. **Name check (plan §12, extended by correction 7).** From `apps/krate-demo`:
   `grep -rnwE "PackFile|BuildPackInput|ExportPackOptions|ExportPackResult|PackFileFacts|ExportPackDeps|PackFsOps|nodePackFsOps|PackError|PackErrorCode|AuthoringCatalog|CatalogDifference|ExampleFile|checkCatalogComplete|buildCatalog|serializeCatalog|validateCatalogShape|CATALOG_SCHEMA_ID|bundleSchema|bundleDemoFileSchema|loadExamples|checkExamples|DEFAULT_EXAMPLES_ROOT|writePack|exportPack|buildPack|createAuthoringPackExporter|exportPackCommand|EXPORT_PACK_USAGE|parseSnapshot|AUTHORING_EXAMPLES_DIR|writeExampleTree|examplePackInput" src tests`
   must print nothing. Any hit: STOP AND SURFACE.

Write `start.md` with sections `## Phase base: <40-hex sha>` (the line form `phaseBase()` reads,
`specs/krate-demo-phase6/evidence/lane-common.mjs:23-28`), `## Starting status` (fenced), `## Spec amendments`
(the three findings), `## Tools`, `## Name check` (command and output), `## Date`.
**Gate:** none (a `specs/` record).

---

## G2 — Scaffold (sequential)

### T002 — Scaffold: every frozen signature and every shared-file edit

**Files:** `apps/krate-demo/package.json`; `.gitattributes`;
new `apps/krate-demo/contracts/catalog/catalog-contract.test.mjs` (placeholder);
new `apps/krate-demo/src/authoring/{errors,build-pack,catalog,catalog-schema,complete,bundle-schema,examples,write-pack,export}.ts`;
`apps/krate-demo/src/authoring/index.ts`;
new `apps/krate-demo/src/cli/export-pack.ts`; `apps/krate-demo/src/cli/{run,usage,stubs,help}.ts`;
`apps/krate-demo/tests/unit/{interfaces,cli,metadata-cli}.test.ts`;
new `apps/krate-demo/tests/unit/export-pack-usage.test.ts`.
**Proves:** FR-001's parse half and help line (SC-001's usage branch through `parseCommand`); keeps every Phase 4 to 7
case green while freezing the signatures G3 to G6 implement against.

**Failing tests first:**
- `tests/unit/interfaces.test.ts`: `MARKER_ONLY` (`:43-45`) also excludes `authoring`; the phrase exclusion (`:77`)
  also exempts `authoring` (its comment now describes the built exporter); the type row (`:97`) becomes
  `expectTypeOf<keyof AuthoringPackExporter>().toEqualTypeOf<'component' | 'buildPack' | 'exportPack'>()`, the
  `component` row (`:98`) unchanged.
- `tests/unit/cli.test.ts`: `STUBS` (`:15-21`) loses `['export-pack', 8]`; `NINE` (`:23`) unchanged. In the help case
  (`:94-110`) add: the line starting `  export-pack ` contains `<projectDir> --out <parentDir>` and does not contain
  `not implemented` (plan §7.2; the bare `startsWith` check at `:101-103` is also met by the old stub line).
- `tests/unit/metadata-cli.test.ts`: its hand copy `STUBS` (`:23-29`) loses the same row; the case at `:129` is renamed
  `'the four stubs still exit 3 with their lines'` (its loop unchanged).
- New `tests/unit/export-pack-usage.test.ts` (`describe('FR-001 export-pack usage')`), each through `parseCommand`
  (`src/cli/usage.ts`):
  - `parses <projectDir> --out <parentDir>`: `parseCommand('export-pack', ['p', '--out', 'o'])` equals
    `{ sub: 'export-pack', projectDir: 'p', out: 'o' }`; the `--out=o` form gives the same.
  - `refuses` (`it.each`, each throwing `UsageError` whose `usage` is exactly
    `Usage: krate-demo export-pack <projectDir> --out <parentDir>` and whose `message` is as given):
    `[]` → `missing <projectDir>`; `['p']` → `missing --out <parentDir>`; `['p', 'q', '--out', 'o']` →
    `unexpected argument 'q'`; `['p', '--out', 'o', '--zip']` → `unknown option '--zip'`; `['p', '--out']` →
    `option '--out' needs a value`.
  - `EXPORT_PACK_USAGE` is exported with that exact text.
Run `npx vitest run tests/unit/interfaces.test.ts tests/unit/cli.test.ts tests/unit/metadata-cli.test.ts
tests/unit/export-pack-usage.test.ts`: red on the interface rows, the help assertion and the usage file.

**Implementation:**
1. `package.json`: `test:contracts` (`:13`) gains ` \"contracts/catalog/*.test.mjs\"` at its end. Nothing else changes
   (FR-062).
2. `contracts/catalog/catalog-contract.test.mjs` placeholder: `import { test } from 'node:test'; import assert from
   'node:assert/strict'; test('placeholder', () => { assert.fail('not implemented yet (T010)'); });` so
   `tests/unit/contract-globs.test.ts:49-55` finds a file for the new glob. Expected red in `test:contracts` until G3.
3. `.gitattributes`: after the existing Krate Demo lines (`:42-46`), with one comment line naming Phase 8 PD14, append
   exactly the four lines of plan PD14: `apps/krate-demo/authoring/** text eol=lf`,
   `apps/krate-demo/contracts/catalog/fixtures/** text eol=lf`, `apps/krate-demo/tests/fixtures/authoring/** text
   eol=lf`, `specs/krate-demo/trials/** -text`. Then `git ls-files --eol apps/krate-demo/authoring/FORMAT.md` must still
   read `i/lf w/lf` (no renormalisation needed, PD14); quote it in the task notes.
4. `src/authoring/errors.ts`: complete, plan PD9 verbatim (`PackErrorCode`, `PackError` with `override name =
   'PackError'`, `readonly code`, `readonly subject: string | undefined`).
5. Placeholders, each exporting exactly its plan signature, bodies `throw new Error('not implemented yet (T0xx)')`,
   every unused parameter prefixed `_`, type-only imports with `import type`:
   - `build-pack.ts`: plan 3.2 (`BuildPackInput`, `PackFile`, `buildPack`; T030).
   - `catalog.ts`: plan 3.3 (`AuthoringCatalog` complete; `buildCatalog(input: { readonly view: AuthoringView;
     readonly tables: AuthoringTables; readonly snapshotSha256: string; readonly pluginBuild: { readonly pluginVersion:
     string; readonly bundleSha256: string }; readonly krateDemoVersion: string; readonly formatVersion: number;
     readonly hostProfile?: HostProfile }): AuthoringCatalog` and `serializeCatalog(catalog: AuthoringCatalog): string`
     placeholders; T020).
   - `catalog-schema.ts`: `export const CATALOG_SCHEMA_ID = 'urn:krate-demo:catalog:v1';` (real), `validateCatalogShape
     (value: unknown): readonly SchemaIssue[]` placeholder (T020), `SchemaIssue` imported as a type from
     `src/metadata/schemas.ts`.
   - `complete.ts`: plan PD6 (`CatalogDifference` complete; `checkCatalogComplete(catalog: AuthoringCatalog, tables:
     AuthoringTables, hostProfile: HostProfile = HOST_PROFILE): readonly CatalogDifference[]` placeholder; T021).
   - `bundle-schema.ts`: plan 3.5 (`bundleDemoFileSchema`, `bundleSchema`; T013).
   - `examples.ts`: plan 3.6 (`ExampleFile` complete; `DEFAULT_EXAMPLES_ROOT` real, PD7's value
     `fileURLToPath(new URL('../../authoring/examples/', import.meta.url))`; `loadExamples`, `checkExamples`
     placeholders; T022).
   - `write-pack.ts`: plan PD4 `PackFsOps` (complete), `nodePackFsOps: PackFsOps` whose four methods throw `(T014)`,
     plan 3.7 `writePack(parentDir: string, pluginId: string, files: readonly PackFile[], fsOps?: PackFsOps):
     Promise<string>` placeholder (T014).
   - `export.ts`: plan 3.8 (`ExportPackOptions`, `PackFileFacts`, `ExportPackResult` complete; `exportPack`
     placeholder; T040). With `exactOptionalPropertyTypes` (`tsconfig.json`) every optional member is spelled `?:`
     exactly as plan 3.8 writes it.
6. `src/authoring/index.ts`: plan 3.1 verbatim (doc comment exactly as plan 3.1 gives it: it keeps "give the file's
   author the format specification and the valid names" and "Phase 8", drops "defines its operations");
   `createAuthoringPackExporter()` returns `{ component: 'authoring', buildPack, exportPack }`.
7. CLI (plan 3.9):
   - `usage.ts`: `EXPORT_PACK_USAGE = 'Usage: krate-demo export-pack <projectDir> --out <parentDir>'`; `CommandName`
     (`:29`) and `USAGE` (`:38-44`) gain `'export-pack'`; `ParsedCommand` gains `{ readonly sub: 'export-pack'; readonly
     projectDir: string; readonly out: string }`; `parseCommand` gains a branch parsing `{ out: { type: 'string' } }`
     strictly with `onePositional`, then `missing --out <parentDir>` when `values.out` is undefined (the `metadata`
     branch's form, `:86-101`). Header comment names Phase 8 plan 3.9.
   - New `src/cli/export-pack.ts`: plan 3.9 `ExportPackDeps` (complete) and `exportPackCommand(args: readonly string[],
     io: CliIo, deps?: ExportPackDeps): Promise<ExitCode>` placeholder throwing `(T040)`; `CliIo` and `ExitCode` imported
     with `import type` from `./run.ts` (an erased edge, SC-013).
   - `run.ts`: `runCommand`'s `Exclude` (`:23`) adds `'export-pack'`; after the `metadata` dispatch (`:63`) add
     `if (first === 'export-pack') return exportPackCommand(rest, io);` (no `deps`).
   - `stubs.ts` (`:4-6`): `STUB_PHASES` loses `'export-pack': 8`.
   - `help.ts:12`: `  export-pack <projectDir> --out <parentDir>   write the authoring pack an LLM writes demo.json from`.

**Gate (ORCH):** typecheck, lint, the whole vitest suite green (every Phase 4 to 7 case unchanged except the rows
above); `test:contracts` red only on the placeholder (see "Expected reds"); `check:no-ai`, `check:plugin-names` green.

---

## G3 — Contracts, seams, examples and the lint [P]

### T010 — The catalog contract

**Files:** new `apps/krate-demo/contracts/catalog/catalog.schema.json`;
`apps/krate-demo/contracts/catalog/catalog-contract.test.mjs` (replaces the placeholder);
new `apps/krate-demo/contracts/catalog/fixtures/valid/example-catalog.json`;
new `apps/krate-demo/contracts/catalog/fixtures/invalid/*.json` (37 files) and `invalid/index.json`.
**Proves:** FR-010, FR-012, FR-060's contract half, SC-003.

**Failing test first:** `catalog-contract.test.mjs` in the form of `contracts/demo-file/demo-file-contract.test.mjs:1-60`:
Ajv from the package through `createRequire` (`ajv/dist/2020`, options `{ strict: true, allErrors: true }`), the four
referenced schemas added first by file (`contracts/presentation/common.schema.json`,
`contracts/midi-pattern/midi-pattern.schema.json`, `contracts/plugin-metadata/authoring-view.schema.json`,
`contracts/validation-report/validation-report.schema.json`), then `catalog.schema.json`, compiled by `$ref` to
`urn:krate-demo:catalog:v1`. Cases: `valid: example-catalog.json` passes; `invalid: <file>` (one `test` per entry of
`index.json`) fails with exactly the listed `[keyword, instancePath]` pairs (sorted compare); `every invalid file is
listed` (the directory's `.json` files minus `index.json` equal `index.json`'s keys, 37). Write the test and every
fixture first; run `node --test contracts/catalog/catalog-contract.test.mjs`: red (the schema file is missing).

**Fixtures (plan §4 "Catalog contract fixtures"):**
- `valid/example-catalog.json`: correction 8's scratch script over `tests/fixtures/demo-files/example/` (snapshot
  SHA-256 of the file's bytes, `plugin-build.json`'s two members, `krateDemoVersion` `0.1.0`), serialised as
  `JSON.stringify(JSON.parse(canonicalJson(catalog)), null, 2) + '\n'` (PD5, `src/project/canonical.ts:6-21`).
- `invalid/`: from the valid file, one file per required member removed (15, named `missing-<member>.json`: the 15 of
  plan §4), one per forbidden member planted (`vstId`, `index`, `x`, `y`, `width`, `height`, `path`) at the top level,
  in `parameters[0]` and in `presets[0]` (21, named `planted-<member>-<top|parameter|preset>.json`; `index` planted as a
  member of `parameters[0]`, not inside `values[]`, FR-012), and `schema-version-2.json` (`schemaVersion` 2).
- `invalid/index.json`: the 37 entries; a missing member → `[["required", ""]]`; a planted member → `[["additionalProperties",
  "" | "/parameters/0" | "/presets/0"]]`; `schema-version-2.json` → `[["const", "/schemaVersion"]]`. If Ajv reports a
  pair the schema design does not explain, fix the schema, never the expectation.

**Implementation:** `catalog.schema.json`, draft 2020-12, `$id` `urn:krate-demo:catalog:v1`, every object closed
(`additionalProperties: false`, every member required), members exactly plan PD5's table (`schemaVersion` `const 1`;
`generatedBy` closed with `name` `const "krate-demo"` and `version` string; `formatVersion` `const 1`; `snapshot`,
`pluginBuild`, `limits` by `$ref` to `urn:krate-demo:validation-report:v1#/properties/<member>`; the seven authoring
lists by `$ref` to `urn:krate-demo:plugin-metadata:v1:authoring-view#/properties/<member>`; `actions` an array of 1 to
64 items of the local `$defs/action` (closed; `type` the enum of the 8 `ActionType` values of
`src/validator/types.ts:6-7`; `action` string `^[a-z][a-z_]*$`; `timingClass` enum `fixed`, `must_complete`,
`concurrent`, `delayable`, `null`; `supported` boolean; required `type`, `timingClass`, `supported`); `midiEventTypes`
closed `{ supported, unsupported }`, each a unique array of the enum `noteOn`, `noteOff`, `controlChange`,
`pitchBend`). Copy the `$id`s from the referenced files; quote them in the notes. No member name a plugin uses.
**Gate (ORCH):** `npm run test:contracts` (the catalog file green, the placeholder gone), `contract-globs.test.ts`,
`check:plugin-names` (the schema names no plugin; the fixture directory is skipped).

### T011 — `tables().catalog.scenarioHints` (FR-020)

**Files:** `apps/krate-demo/src/validator/tables.ts`; `apps/krate-demo/tests/unit/validator-tables.test.ts`.
**Proves:** FR-020, SC-004's `tables()` half (plan PD6 last paragraph).

**Failing tests first** (append to `validator-tables.test.ts`):
- `lists scenarioHints in snapshot order`: `tables(exampleSnapshot()).catalog.scenarioHints` equals
  `exampleSnapshot().authoring.scenarioHints.map((h) => h.id)` and has length ≥ 1.
- `FR-020 the catalog ID sets equal indexCatalog's` (`it.each` over `['example', exampleSnapshot()]` and
  `['profundum', readSnapshot(<tests/fixtures/demo-files/profundum/plugin-metadata.json>)]`): with `t = tables(s)` and
  `c = indexCatalog(s)` (`src/validator/catalog.ts:15-41`): the set of `t.catalog.parameters[].id` equals
  `c.parameters`' keys; presets, pages equal `c.presets`, `c.pages`; features and patterns equal the maps' keys; the set
  of `t.catalog.scenarioHints` equals the scenario-hint IDs (`s.authoring.scenarioHints`); the union of the six equals
  `c.allIds` (same size, every member present). For Profundum also assert the counts 91, 73, 5, 15, 3, 10.
Run red (no `scenarioHints` member).

**Implementation:** `AuthoringTables['catalog']` (`tables.ts:19-22`) gains `readonly scenarioHints: readonly string[]`;
`tables()` (`:44-56`) adds `scenarioHints: authoring.scenarioHints.map((h) => h.id)`. Header comment names Phase 8 DS3.
Nothing else in the file changes.
**Gate (ORCH).**

### T012 — The snapshot and input seams (PD2, PD3)

**Files:** `apps/krate-demo/src/metadata/snapshot.ts`; `apps/krate-demo/tests/unit/metadata-snapshot.test.ts`;
`apps/krate-demo/src/cli/validation-inputs.ts`; new `apps/krate-demo/tests/unit/validation-inputs-export.test.ts`.
**Proves:** FR-002's preconditions as `export-pack` will use them (amended FR-002, plan PD2 and PD3).

**Failing tests first:**
- `metadata-snapshot.test.ts`, new case `parseSnapshot gives readSnapshot's result and errors for the same bytes`:
  for the example snapshot file, `parseSnapshot(fs.readFileSync(f), f)` deep-equals `readSnapshot(f)`; for a copy with
  `schemaVersion` 2 and for a schema-invalid copy (one required member removed), both functions throw `MetadataError`
  with the same `name_` (`schema_version`, `snapshot_invalid`) and the same `message`; a non-JSON byte sequence gives
  `snapshot_invalid` from both. Copies written under `useTempDir`.
- `validation-inputs-export.test.ts`:
  - `requireCurrentInputs is exported and refuses as validate does`: on `buildFixtureProject(<tmp>, { record: 'none' })`
    it rejects with `ProjectError` code `E_INPUT_NOT_RECORDED` naming `plugin-build` (checked first,
    `validation-inputs.ts:43`); on a default fixture project with `metadata/plugin-metadata.json` changed by one byte it
    rejects with `E_INPUT_NOT_CURRENT` and a message ending `run krate-demo metadata first`; on a default fixture
    project it resolves.
  - `failureLine names a PackError's code`: `failureLine('export-pack', new PackError('E_PACK_EXISTS', 'x exists'))`
    is exactly `krate-demo export-pack: E_PACK_EXISTS: x exists\n`; a `ProjectError` and a `MetadataError` keep their
    forms under `'export-pack'`; `failureLine('validate', ...)` output for a `ProjectError` is unchanged.
Run red (`parseSnapshot` missing, `requireCurrentInputs` not exported).

**Implementation:** plan PD2 (`parseSnapshot(bytes: Uint8Array, label: string): Snapshot` holds today's body of
`readSnapshot`, `snapshot.ts:60-84`, with `label` where `file` was; `readSnapshot(file)` becomes
`parseSnapshot(fs.readFileSync(file), file)`) and PD3 (`requireCurrentInputs` (`validation-inputs.ts:41`) gains
`export`, body unchanged; `failureLine` (`:115-119`) widens `command` to `'validate' | 'run' | 'export-pack'` and names
`error.code` for a `PackError` as for a `ProjectError`, importing `PackError` from `../authoring/errors.ts`).
`loadValidationInputs` is not changed. Every existing case of `validate-cli.test.ts`, `run-gate-cli.test.ts` and
`metadata-snapshot.test.ts` stays as it is (run them).
**Gate (ORCH).**

### T013 — The pack's self-contained demo-file schema (PD1)

**Files:** `apps/krate-demo/src/authoring/bundle-schema.ts`; new `apps/krate-demo/tests/unit/pack-schema.test.ts`.
**Proves:** FR-004's schema half, DS5, SC-006.

**Failing test first:** `pack-schema.test.ts`, the five cases of plan §7.2's `pack-schema.test.ts` row:
- `the pack schema compiles in a fresh Ajv2020 holding no other schema` (`new Ajv2020({ strict: true, allErrors: true,
  discriminator: true })`, the validator's options, `src/validator/schemas.ts:39`; `ajv.compile(bundleDemoFileSchema())`
  does not throw).
- `agrees with the contract schema on every fixture`: the fixture list read from `contracts/demo-file/fixtures/valid`
  and `/invalid` minus `invalid/index.json`; `expect(count).toBe(142)`; for each, the verdict of the bundled schema in
  its fresh Ajv equals the verdict of `urn:krate-demo:demo-file:v1` in an Ajv holding the contract files the validator
  loads; disagreements `toEqual([])`.
- `holds no reference to another resource`: every `$ref` value in the output (walk of objects and arrays, members named
  `$ref` only) starts with `#`.
- `carries $id urn:krate-demo:authoring-pack:demo-file:v1 and a $comment naming urn:krate-demo:demo-file:v1`: both
  computed in the test from the contract file's `$id` (prefix `urn:krate-demo:authoring-pack:` + the `$id` without
  `urn:krate-demo:`); the output's first two keys are `$schema`-or-`$id` as in the source with `$comment` directly after
  `$id`; the derived `$id` differs from every `$id` of every `*.schema.json` under `contracts/`.
- `bundleSchema refuses ...` (`it.each`): a copied definition holding a `$ref`, a pointer that resolves to nothing, a
  key clash in `$defs`, and a source that already has a top-level `$comment`: each throws `PackError` code
  `E_SCHEMA_BUNDLE`.
Run red (placeholder throws).

**Implementation:** plan PD1 method B exactly (generic walk; key `<resource slug>.<definition name>`; member order kept;
`$id` and `$comment` derived, never literals; `JSON.stringify(schema, null, 2) + '\n'` is the caller's serialisation).
`bundleDemoFileSchema()` reads `contracts/demo-file/demo-file.schema.json` and the contract files the validator loads
(`src/validator/schemas.ts:15-21`; read that list, do not copy a second list by hand if an export exists, else name
the same files) relative to `import.meta.url`.
**Gate (ORCH).**

### T014 — The pack writer (PD4)

**Files:** `apps/krate-demo/src/authoring/write-pack.ts`; new `apps/krate-demo/tests/unit/write-pack.test.ts`.
**Proves:** FR-005 at unit level (SC-009's CLI cases are T040's).

**Failing test first:** `write-pack.test.ts` (every directory under `useTempDir`):
- `writes every file under <parent>/<pluginId>-authoring-pack in order`: three `PackFile`s (`AUTHORING.md`,
  `catalog.json`, `examples/a.json`) → the returned path is `<parent>/<pluginId>-authoring-pack`, `listTree` of it lists
  exactly those files with their bytes, and a recording `PackFsOps` (wrapping `nodePackFsOps`) saw `mkdir(parent,
  {recursive: true})`, `mkdir(<staging>, {recursive: false})` where the staging name matches
  `^\.<pluginId>-authoring-pack\.\d+\.[0-9a-f]{8}\.tmp$` in `parent`, `mkdir(<staging>/examples)`, the writes in the
  files' order, then one `rename(staging, packDir)`.
- `creates a missing parent`: `<tmp>/a/b` absent before, the pack inside it after.
- `retries a transient rename`: a `PackFsOps` whose `rename` fails with `EPERM` twice then delegates: resolves, pack
  present, three rename calls.
- `refuses E_PACK_EXISTS when the pack appears before the rename`: a `PackFsOps` whose `rename` first creates the pack
  directory and then delegates (the real rename fails `EPERM` on Windows, PD4): rejects `PackError` `E_PACK_EXISTS`;
  the planted directory is untouched; no staging directory left in `parent`.
- `removes staging on a failed write` (`it.each`: the first `writeFile`, the last `writeFile`, `mkdir` of `examples`,
  `rename` failing with `EIO` five times): rejects `E_WRITE_FAILED` whose message names the file or step; no staging and
  no pack directory in `parent`.
Run red (placeholder throws).

**Implementation:** plan PD4: `nodePackFsOps` over `fs.promises` (`rmTree` = `fs.promises.rm(dir, { recursive: true,
force: true })`); `writePack` in PD4's order with a private retry (`EPERM`, `EACCES`, `EBUSY`, 5 attempts, 50 ms apart,
the precedent `src/cli/validate.ts:26-43`); the 8 hex from `crypto.randomBytes(4)`; any failure after step (2) removes
staging. `writePack` does not check the pack's absence before staging (the caller does, plan 3.8); it checks it again
before the rename (PD4 step 5).
**Gate (ORCH).**

### T015 — The neutral example tree and the authoring test helper

**Files:** new `apps/krate-demo/tests/fixtures/authoring/examples/example_synth/{walkthrough.json,action-set_parameter.json,action-sweep_parameter.json,action-wait.json,action-midi-play_note.json,action-midi-play_chord.json,action-midi-play_events.json,action-midi-play_pattern.json,action-load_preset.json,action-capture_marker.json}`;
new `apps/krate-demo/tests/helpers/authoring-fixtures.ts`; new `apps/krate-demo/tests/unit/authoring-fixtures.test.ts`.
**Proves:** nothing alone; the fixture every later exporter case uses (plan PD7 last bullet, correction 7).

**Failing test first:** `authoring-fixtures.test.ts`:
- `the tree holds exactly the ten names`: the directory's entries equal the ten names above, all regular files.
- `every file validates 0 / 0 / 0 against the example snapshot` (`it.each` over the ten): `validateDemo(bytes,
  exampleContext())` (`tests/helpers/demo-files.ts:50`) gives `report.findings` `[]`, `report.omittedFindings` 0 and
  `report.reviewItems` `[]`; on failure print `renderReportText(report)`.
- `each action-* file holds an action of its kind`: `action-<type>.json` has an action with that `type` in some segment;
  `action-midi-<action>.json` one with `type: 'midi'` and that `action`. `walkthrough.json` has `demoType`
  `short_feature_walkthrough` and at least two segments.
- `no file contains a CR byte` (PD14).
- `the helper` (each under `useTempDir`): `writeExampleTree(dest)` returns `<dest>/example_synth` whose files equal the
  fixture bytes; `{ pluginVersion: '9.9.9.9' }` changes only each file's top-level `pluginVersion` (parse and compare
  minus that member) and re-serialises with `JSON.stringify(x, null, 2) + '\n'`; `{ omit: ['action-wait.json'] }`
  leaves it out; `{ add: { 'action-foo.json': '{}' } }` adds it; `{ pluginId: 'other' }` writes under `<dest>/other`.
  `examplePackInput()` has the example snapshot, its SHA-256 (`exampleSnapshotSha256()`), `examplePluginBuild()`,
  `krateDemoVersion` `0.1.0` and `examplesRoot` the fixture root; overrides replace members.
Run red (files missing).

**Implementation:**
1. The ten examples, hand-written against `tests/fixtures/demo-files/example/plugin-metadata.json` (`example_synth`,
   `pluginVersion` `1.2.0.0`), plugin-neutral, LF, 2-space JSON with a final newline, to PD7's 0 / 0 / 0 bar (its last
   sub-bullet of "What the bar asks"): every narration entry referenced and none `needsReview`; each `action-*` file
   also plays a note so its change is heard; each listed feature demonstrated; `targetDurationMs` within 25 % of the run.
   `walkthrough.json` follows FR-046's template (an opening segment, one segment per feature with a baseline and the
   change, a closing segment).
2. `tests/helpers/authoring-fixtures.ts` (frozen after this task):
   `export const AUTHORING_EXAMPLES_DIR: string` (`fileURLToPath(new URL('../fixtures/authoring/examples/',
   import.meta.url))`);
   `export function writeExampleTree(destRoot: string, options?: { readonly pluginId?: string; readonly pluginVersion?:
   string; readonly omit?: readonly string[]; readonly add?: Readonly<Record<string, string | Uint8Array>> }): string`;
   `export function examplePackInput(overrides?: Partial<BuildPackInput>): BuildPackInput` (`BuildPackInput` imported
   as a type from `src/authoring/build-pack.ts`). It imports only `node:` modules, `src/` files and
   `tests/helpers/demo-files.ts`.
**Gate (ORCH).**

### T016 — The Profundum examples (FR-033)

**Files:** new `apps/krate-demo/authoring/examples/profundum/{walkthrough.json,action-set_parameter.json,action-sweep_parameter.json,action-wait.json,action-midi-play_note.json,action-midi-play_chord.json,action-midi-play_events.json,action-midi-play_pattern.json,action-load_preset.json,action-capture_marker.json}`;
new `apps/krate-demo/tests/unit/authoring-examples-profundum.test.ts`.
**Proves:** FR-031 and FR-033's content, SC-005's validity and coverage halves (correction 4).
**Fix ownership:** in G6, T041 may repair these files if its pack cases show a defect in them (it is the only G6 task
touching them), reporting each change.

**Failing test first:** `authoring-examples-profundum.test.ts`, the snapshot read with `readSnapshot` from
`tests/fixtures/demo-files/profundum/plugin-metadata.json`, its SHA-256 asserted
`d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8`, the plugin build `{ pluginVersion:
snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 }` (the Phase 7 Profundum fixture's context,
`tests/fixtures/demo-files/profundum/README.md`), `runConfiguration: DEFAULT_RUN_CONFIGURATION`:
- `SC-005 every Profundum example validates with 0 errors, 0 warnings, 0 review items` (`it.each` over the directory):
  `findings` `[]`, `omittedFindings` 0, `reviewItems` `[]`; the failure message carries `renderReportText(report)`.
- `SC-005 coverage: one file per supported kind (9) and a walkthrough with at least 2 segments`: the directory's names
  equal the ten above; each `action-*` file holds an action of its kind (as in T015); the walkthrough's `demoType` is
  `short_feature_walkthrough` with ≥ 2 segments; the nine supported kinds equal `tables(snapshot).actions.filter(a =>
  a.supported)` mapped to file names (`action-<type>.json`, MIDI `action-midi-<action>.json`).
- `FR-033 every narration entry of the walkthrough has a reference`: each entry's `references` is non-empty, each
  reference a `{ catalog }` whose ID is in `indexCatalog(snapshot).allIds` or a `{ manual }` anchor that is a
  `documentationSectionIds` value of some feature of the snapshot.
- `PD14 no file contains a CR byte`.
Run red (files missing).

**Implementation:** the ten files, hand-written against the snapshot copy (Profundum `pluginVersion` from
`snapshot.plugin.version`). The walkthrough exactly as plan PD7's "The Profundum walkthrough" bullet (about 40 s;
`short_feature_walkthrough`; four segments: the baseline opening on `pattern.single_low_note`, `the_mass` after
`hint.mass_light_to_heavy` ramping `macro.mass` light to heavy under the same low note with feature
`feature.the_mass`, `bass_morph` after `hint.sweep_the_morph` sweeping `macro.morph_position` with feature
`feature.bass_morph`, a closing return to the baseline; narration naming what changed and what stayed stable, each
entry with a catalog reference and a manual anchor `the-mass` / `bass-morph`). Read every ID, range and step from the
snapshot copy; read the manual's sections in `plugins/profundum/MANUAL.md` for the prose and claim nothing the manual
or the catalog does not say (plan §5.3; lane U8 reviews the prose). `morph.edit_target` is not automatable: set it
instantly, never ramp it (Q15). Values chosen to the 0 / 0 / 0 bar (PD7). The nine `action-*` files are small, each
playing a note.
**Gate (ORCH)** (`check:plugin-names` skips `examples` directories, `tools/lint-demo-plugin-names.js:27`).

### T017 — `tools/lint-demo-no-ai.js --root <dir>` (PD13, FR-055)

**Files:** `tools/lint-demo-no-ai.js`.
**Proves:** FR-055's lint half, SC-019's self-test part.

**Failing test first:** the lint's self-test (`selfTest`, `:458-640`) gains two cases (plan PD13): a fixture root
(written under the self-test's temp repo, as its existing cases plant files) holding `a.mjs` with `import net from
'node:net';` and `b.mjs` with `import OpenAI from 'openai';`, scanned through `scan(repoRoot, { roots: [<root>] })`,
gives exactly two hits, kinds `network-module` and `deny-import:model`; and `main` given `--root <missing>` exits 2
with the usage line. Run `node tools/lint-demo-no-ai.js --self-test`: red.

**Implementation:** plan PD13: `scan(repoRoot, { allowance, roots = [] })` (`:433`) also scans every file with an
extension of `SCRIPT_EXTS` (`:70`) under each root, skipping any `node_modules`, through `scanSource(rel, text, 'js',
false)` (`:295`), so the deny table, network modules and network globals of `:46-62` apply and no recorder allowance
does; `main` (`:642-646`) accepts `--self-test` alone or zero or more `--root <dir>` pairs, each resolved against the
repository root and required to be an existing directory (else exit 2 with the usage line); the header usage line
(`:33`) becomes `Usage: node tools/lint-demo-no-ai.js [--self-test | --root <dir> ...]` and the description names
`--root`. Without `--root` the reach is unchanged (`APP`, `:43`; `listFiles(... TOP_LEVEL_SKIP)`, `:444`).
**Gate (TOOL):** `node --check tools/lint-demo-no-ai.js`; `node tools/lint-demo-no-ai.js --self-test` (all cases OK);
`node tools/lint-demo-no-ai.js` (exit 0); `node tools/lint-demo-no-ai.js --root apps/krate-demo/src` (exit 0); the three
workflow-text lints. (ORCH's `check:no-ai` runs the same lint without `--root`.)

---

## G4 — The pack's modules and AUTHORING.md [P]

### T020 — `catalog.ts` and `catalog-schema.ts` (PD5)

**Files:** `apps/krate-demo/src/authoring/catalog.ts`; `apps/krate-demo/src/authoring/catalog-schema.ts`;
new `apps/krate-demo/tests/unit/authoring-catalog.test.ts`;
`apps/krate-demo/contracts/catalog/fixtures/valid/example-catalog.json` (only under correction 8).
**Proves:** FR-010, FR-011, FR-013's checker, FR-014, FR-015, SC-008's catalog form (correction 3).

**Failing test first:** `authoring-catalog.test.ts`, with `input = examplePackInput()` and `catalog =
buildCatalog({ view: authoringView(input.snapshot), tables: tables(input.snapshot), snapshotSha256:
input.snapshotSha256, pluginBuild: input.pluginBuild, krateDemoVersion: '0.1.0', formatVersion: 1 })`:
- `catalog.json validates against catalog.schema.json`: `validateCatalogShape(catalog)` is `[]`;
  `validateCatalogShape({ ...catalog, schemaVersion: 2 })` and a copy with `parameters[0].vstId` planted are not `[]`.
- `the catalog schema's action type enum equals the set of ACTION_KINDS[].type` (8 values, PD5).
- `FR-011 every catalog list equals the authoring view's`: `plugin`, `parameters`, `pages`, `features`, `presets`,
  `scenarioHints`, `patterns` each `toEqual` the view's member.
- `FR-014 snapshot and pluginBuild equal the inputs`: `snapshot` `{ sha256: input.snapshotSha256, pluginId:
  'example_synth', pluginVersion: '1.2.0.0' }`; `pluginBuild` the input's; `generatedBy` `{ name: 'krate-demo',
  version: '0.1.0' }`; `formatVersion` 1; `limits` `toEqual(LIMITS)`; `midiEventTypes` `toEqual(HOST_PROFILE.midi)`.
- `FR-015 no presentation element; select_page and the 12 presentation kinds unsupported, 9 supported`: no member
  name of the catalog contains `presentation` except inside `actions[]`; counts 13 / 9 / 22.
- `SC-008 catalog.json is the canonical value pretty-printed`: `serializeCatalog(catalog)` equals
  `JSON.stringify(sortKeys(JSON.parse(text)), null, 2) + '\n'` with a recursive key sort written in the test; it holds
  a `\n` before its last byte and two-space indentation.
- `the committed valid contract fixture equals the example catalog`: `serializeCatalog(catalog)` equals the bytes of
  `contracts/catalog/fixtures/valid/example-catalog.json` (correction 8).
Run red (placeholders throw).

**Implementation:** plan 3.3 and PD5 (`buildCatalog` copies the view's members as they are, `tables.actions` as they
are, `{ ...hostProfile.midi }` with `HOST_PROFILE` as the default, `{ ...tables.limits }`; `serializeCatalog` =
`JSON.stringify(JSON.parse(canonicalJson(catalog)), null, 2) + '\n'`); `catalog-schema.ts`'s own `Ajv2020` with
`{ strict: true, allErrors: true }`, built on first use, adding in order `presentation/common`,
`midi-pattern/midi-pattern`, `plugin-metadata/authoring-view`, `validation-report/validation-report`, `catalog/catalog`
(the idiom of `src/metadata/schemas.ts:14-53`), `compile({ $ref: CATALOG_SCHEMA_ID })`, issues mapped to
`SchemaIssue`. `src/authoring` reads no package file (the version is an input).
**Gate (ORCH)** (`test:contracts` too when correction 8 applied).

### T021 — Completeness (PD6)

**Files:** `apps/krate-demo/src/authoring/complete.ts`; new `apps/krate-demo/tests/unit/catalog-complete.test.ts`.
**Proves:** FR-021, FR-023, SC-004's planted half (correction 5).

**Failing test first:** `catalog-complete.test.ts`, the catalog parsed from
`contracts/catalog/fixtures/valid/example-catalog.json` as `AuthoringCatalog`, `t = tables(exampleSnapshot())`:
- `no difference for the example pack`: `checkCatalogComplete(catalog, t)` `toEqual([])`.
- `planted: <case>` (`it.each`, 22 rows, each on a `structuredClone` of the catalog or of `t`, each expecting exactly
  one difference with the given `list`, `id`, `kind`, `member`): plan §7.2's `catalog-complete.test.ts` row, i.e. for
  each of `parameters`, `presets`, `pages`, `features`, `patterns`, `scenarioHints` one entry removed from the catalog
  (`missing`, the removed ID) and one entry added with a new ID (`extra`) (12 rows); a parameter's step removed from a
  stepped parameter (`differs`, `steps`); a parameter's `type` changed (`differs`, `type`); `isAutomatable` flipped;
  `isReadOnly` flipped; the `wait` action kind removed (`actions`, `wait`, `missing`); an action's `timingClass`
  changed (`differs`, `timingClass`, id `<type>` or `<type>/<action>`); an action's `supported` flipped (`differs`,
  `supported`); `noteOn` moved from `midiEventTypes.supported` to `unsupported` (`midiEventTypes`, `noteOn`, `differs`,
  `supported`); `limits.<a key>` changed (`limits`, `<key>`, `differs`, `value`); a `midiEventTypes` entry removed from
  both lists (`missing`).
- `the result is sorted (list, id, member)`: two planted differences in different lists come back in that order.
- every difference's `message` is one line naming its list and ID.
Run red (placeholder throws).

**Implementation:** plan PD6 (both directions per list; per parameter `type`, `isAutomatable`, `isReadOnly`,
`stepsOf(<catalog entry>)` deep-equal to the table's `steps`, `src/validator/catalog.ts:47-53`; per action kind
`timingClass`, `supported`; `midiEventTypes` against `hostProfile.midi`, a type in the other list being one `differs`;
`limits` key by key; sorted output). Floats in steps compared with `===` on the copied values (they are the same
numbers from one snapshot), no tolerance needed; say so in a one-line comment.
**Gate (ORCH).**

### T022 — Examples (PD7)

**Files:** `apps/krate-demo/src/authoring/examples.ts`; new `apps/krate-demo/tests/unit/authoring-examples.test.ts`.
**Proves:** FR-030, FR-031, FR-032 at unit level (correction 6; SC-005's CLI refusals are T040's).

**Failing test first:** `authoring-examples.test.ts`, the catalog parsed from the committed valid contract fixture,
`context = exampleContext()`, trees written with `writeExampleTree` under `useTempDir`:
- `loads the plugin's directory byte for byte, sorted`: `loadExamples(root, 'example_synth')` returns the ten
  `ExampleFile`s in ordinal name order, bytes equal to the files.
- `E_NO_EXAMPLES` for a missing directory, an empty one and one holding only a subdirectory (message names the
  directory).
- `stage 1 names` (each `E_EXAMPLE_COVERAGE`, every problem listed in the one error, each naming its file): a
  subdirectory; `notes.txt`; `action-foo.json`; `action-select_page.json` (whatever it holds: plant valid content and
  assert no validation ran, by a `checkExamples` message that names only the name problem); `action-wait.json`
  omitted; no `walkthrough*.json`.
- `stage 2 validity` (each `E_EXAMPLE_INVALID` naming the file, message containing `renderReportText`'s first line):
  a file that is `not json`; a file whose only finding is the warning `plugin_version_differs` (`pluginVersion`
  `1.2.0.1`); a file whose only problem is one narration entry with `needsReview` (review item `needs_review`). Stage 2
  is not reached when stage 1 refuses.
- `stage 3 content`: `action-wait.json` holding the bytes of `action-set_parameter.json` → `E_EXAMPLE_COVERAGE`
  naming it; a walkthrough of one segment meeting the 0 / 0 / 0 bar (its `targetDurationMs` and narration adjusted in
  the test) → `E_EXAMPLE_COVERAGE`.
- `passes the neutral tree`: `checkExamples(loadExamples(...), catalog, context)` returns without throwing.
Run red (placeholders throw).

**Implementation:** plan PD7 and 3.6 (three stages in order; the bar `findings.length === 0 && omittedFindings === 0 &&
reviewItems.length === 0`; supported kinds read from `catalog.actions`; names grammar
`^action-(?:midi-)?[a-z_]+\.json$` and `walkthrough*.json`). `checkExamples` reads no file.
**Gate (ORCH).**

### T023 — `AUTHORING.md` and its sync test (PD10)

**Files:** new `apps/krate-demo/authoring/AUTHORING.md`; new `apps/krate-demo/tests/unit/authoring-doc.test.ts`.
**Proves:** FR-040 to FR-049, SC-011, SC-012, SC-020's AUTHORING.md half.

**Failing test first:** `authoring-doc.test.ts`, one pure checker `authoringProblems({ markdown, rules, demoFileSchema,
catalogSchema, authoringViewSchema, pluginNames }): string[]` defined in the test file (plan §7.2 row), the plugin names
from `plugins/` directory names minus `shared` (the lint's rule, `tools/lint-demo-plugin-names.js:32-38`), `rules` =
`RULES` (`src/validator/rules.ts`), the three schemas read from `contracts/`:
- `SC-011 the committed AUTHORING.md passes`: `authoringProblems(<file>)` `toEqual([])`.
- `SC-011 planted: <defect>` (`it.each`, each a string edit of the committed text or a copy of a schema, each
  expecting exactly one message naming its defect): every planted defect plan §7.2's `authoring-doc.test.ts` row lists
  (a constraint removed; two constraints swapped; one constraint's mark removed; a rule ID moved between constraints;
  an unknown rule ID; a catalog path removed; the nested path `parameters[].displayFormat[table].points[].display`
  removed; a path the schema lacks added; a plugin name; a `src/` reference; a `.ts` path; a `specs/` reference; a `§`
  sign; a template `demoType` not in the enum; an enum value added to a copy of the demo-file schema with no template;
  one of the six not-yet-templated types removed; and each PD10 "besides FR-049" literal removed: the two rule IDs of
  FR-043, the musical-material rule, the `references` rule, the `needsReview` rule, the `supported: true` row, the
  stepped-parameter row, the `isAutomatable: false` row, the `snapshot.sha256` row, each FR-048 point, the
  one-`json`-block sentence).
- `SC-012 ...`: the nine §9.1 inputs in order as list items under `## What you are given`, each naming its source; the
  three items under `## What you produce`; the six §9.3 steps in order; the four §5.3 kinds; the
  `### Short feature walkthrough` template with `` `demoType: "short_feature_walkthrough"` `` and "This is the short form
  of a full feature walkthrough."; exactly the six FR-046 types, in order, under `### Not yet templated`; every PD10
  literal under its heading.
The exact literals are constants of the test, one per point, each with a comment citing its FR-043, FR-045, FR-047 or
FR-048 point (PD10 last bullet). The path walk is Phase 7's PD16 walker (`tests/unit/format-doc.test.ts:98-161`,
reimplemented in this file, not imported) extended as PD10 says: `$ref`s into the authoring-view schema (by `$id` plus
pointer) and its own `#/$defs` are followed; a `oneOf` of closed objects each with a `const` `kind` is `[<kind>]`; a
`$ref` into any other contract is a leaf. Run red (the file is missing).

**Implementation:** `AUTHORING.md` exactly to PD10 (eight level-2 headings in its order; the constraint marks and rule
IDs as the registry gives them, `RULES[].constraint`, constraints 1 to 7 enforced, 8 warned with
`too_many_simultaneous_changes`, 9 to 11 "Your responsibility." with what the report shows: the outline's resolved
times, `unreferenced_narration`, `needs_review`; plan §9.5 sentences verbatim from
`specs/ai_vst_demo_production_system_plan.md:575-585`, §9.1 from :525-534, §9.3 from its section, §5.3 from :219-229,
§9.4's six types in the plan's order; the `| Path | What it means for you |` table, one row per walked path, the leaf
rows for `snapshot`, `pluginBuild`, `limits` saying what they hold and pointing to `FORMAT.md`'s Limits table; the round
trip with the one-`json`-block sentence verbatim "Return the whole file in one fenced code block marked `json`, and no
other `json` block." and a pointer to `FORMAT.md`'s `## Report`). The short-walkthrough template is the one T015 and
T016 already follow (opening, one segment per feature with a baseline and the change, closing). Illustrations use
`example_synth` (`authoring/FORMAT.md:14-23`). No plugin name, no `src/`, no `.ts` path, no `specs/`, no `§`. LF.
**Gate (ORCH)** (`check:plugin-names` scans `authoring/`).

---

## G5 — The pack and the trial script [P]

### T030 — `buildPack` (plan 3.2)

**Files:** `apps/krate-demo/src/authoring/build-pack.ts`; new `apps/krate-demo/tests/unit/authoring-pack.test.ts`;
new `apps/krate-demo/tests/unit/authoring-pack-refusals.test.ts`.
**Proves:** FR-003's content, FR-004, FR-007, FR-013 and FR-022 (the refusals), FR-030 to FR-032 through the pack,
SC-007, SC-008 (example), SC-004's refusal half.

**Failing tests first:**
- `authoring-pack.test.ts` (input `examplePackInput()`): plan §7.2's `authoring-pack.test.ts` row minus the cases moved
  by correction 3: `buildPack returns exactly the five parts` (paths `AUTHORING.md`, `FORMAT.md`, `catalog.json`,
  `demo-file.schema.json`, `examples/<the ten names>` in ordinal order, PD8); `SC-007 FORMAT.md and AUTHORING.md are
  byte copies` (SHA-256 equal to `apps/krate-demo/authoring/`'s); `SC-008 two builds are byte-identical`; `SC-008 no temp
  path, user name, host name, the snapshot's build.module, a drive-letter path or today's date in any file` (sentinels
  `os.tmpdir()`, `os.userInfo().username`, `os.hostname()`, `snapshot.build.module`, the regex
  `/(?<![A-Za-z0-9])[A-Za-z]:[\\/]/`, today as `YYYY-MM-DD`); `PD14 no pack file contains a CR byte`; `the committed
  valid contract fixture equals the pack's catalog.json`; `examples are copied byte for byte`; `demo-file.schema.json
  is bundleDemoFileSchema() serialised` (`JSON.stringify(x, null, 2) + '\n'`).
- `authoring-pack-refusals.test.ts` (`vi.mock` of `../../src/authoring/complete.ts` and
  `../../src/authoring/catalog-schema.ts`, each delegating to `vi.importActual` unless a case overrides it, the
  precedent `tests/unit/validator-semantic.test.ts:31-33`): `FR-022 buildPack refuses E_CATALOG_INCOMPLETE when
  checkCatalogComplete returns one difference` (the message holds that difference's line); `FR-013 buildPack refuses
  E_CATALOG_INVALID when validateCatalogShape returns one issue` (the message holds its keyword and path); `with the real
  modules buildPack calls each exactly once` (spies: `validateCatalogShape` with the built catalog, `checkCatalogComplete`
  with that catalog and `tables(input.snapshot)`).
Run red (placeholder throws).

**Implementation:** plan 3.2: reads `authoring/FORMAT.md` and `authoring/AUTHORING.md` as bytes and the contract
schemas relative to `import.meta.url`; `formatVersion` = the demo-file schema's `properties.schemaVersion.const`;
`authoringView`, `tables`, `buildCatalog`, `validateCatalogShape` (refuse `E_CATALOG_INVALID` listing the issues),
`checkCatalogComplete` (refuse `E_CATALOG_INCOMPLETE` listing every difference), `loadExamples(input.examplesRoot ??
DEFAULT_EXAMPLES_ROOT, snapshot.plugin.id)` and `checkExamples` with `{ snapshot, snapshotSha256, pluginBuild,
runConfiguration: DEFAULT_RUN_CONFIGURATION }`, `bundleDemoFileSchema()`; returns PD8's order. Call the two checks
through their module imports (no test-only member). No clock, no path or environment in any output.
**Gate (ORCH).**

### T031 — `lane-common.mjs`, `lane-t8-trial.mjs` and the "Trial counting" section

**Files:** new `specs/krate-demo-phase8/evidence/lane-common.mjs`; new `specs/krate-demo-phase8/evidence/lane-t8-trial.mjs`;
new `specs/krate-demo-phase8/evidence/lanes.md` (header and `## Trial counting` only).
**Proves:** FR-050 to FR-052, FR-056 to FR-059 as code; SC-024 to SC-029 (self-test); the scripts of SC-016 to SC-018
(lane T8, the user) and the check functions of SC-014 / SC-015.

**Failing test first:** `lane-t8-trial.mjs --self-test`, written first with every case of plan PD11's `--self-test`
bullet and SC-024 to SC-029 as the spec states them, before the commands it drives exist (run red: the functions it
imports are missing). Concretely:
- SC-024 (rounds): on a planted project `buildFixtureProject(<tmp>, { snapshot: (s) => ({ ...<Profundum snapshot
  copy>, build: s.build }) })` (imported from `apps/krate-demo/tests/helpers/fixture-project.ts` by Node's type
  stripping), `runRound(recordDir, replyFile, { withSentence, projectDir, env })` with a reply holding prose and one
  fenced `json` block of `tests/fixtures/demo-files/profundum/demo.json`'s bytes: `rounds/1/demo.json` equals the bytes
  between the fences (SHA-256 compared), `reply.txt` the whole reply, 0 errors, `report.txt` equal to
  `renderReportText` of the in-process report; zero blocks and two blocks: exit-2 result naming the count, nothing
  stored, next round number unchanged; a block `not json`: stored, validated through the real `node src/cli/main.ts
  validate` child to `not_json`, counted; `--check` (as a function) fails a `demo.json` edited by one byte after the
  round and a `reply.txt` edited by one byte.
- SC-025, SC-026, SC-027 (with the five `TRIAL_COUNTING_SENTENCES` found verbatim in `lanes.md`'s `## Trial counting`
  section), SC-028 (`versionNeutralHash`; `checkLaneU8Judgement` and `checkLaneP8Record` over planted records with a
  planted `readCommitted`, plus PD11's three U8 problems: an empty `Verdict:`, `Verdict: say "lighter" not "thinner"`, a
  committed example with no section; passing with every verdict `accepted`), SC-029 (`supplyManual` on a planted
  `<tmp>/site/profundum/manual.html`, the throw on a missing file, and `--check`'s four manual refusals on planted
  records), each exactly as the spec rows SC-025 to SC-029 state them.
- Last line `lane-t8-selftest: PASS <n>/<n> checks`; any failing check prints its name and the script exits 1.
- The self-test loads no plugin, starts no host, runs no `cmake`, `pandoc`, `gen-site.js` or `git remote`, opens no
  socket, calls no LLM; every planted file under `os.tmpdir()`, removed at the end.

**Implementation:**
1. `lane-common.mjs`: plan PD12 exactly (re-exports of Phase 6's helpers, `specs/krate-demo-phase6/evidence/
   lane-common.mjs:11-15`; `RECORDS_DIR = 'specs/krate-demo-phase8/evidence/records'`; `phaseBase()` reading this
   phase's `start.md` with Phase 6's regex, `:23-28`; `TRIAL_COUNTING_SENTENCES`, `countTrial`, `versionNeutralHash`
   (with `canonicalJson` imported from `apps/krate-demo/src/project/canonical.ts`), `extractJsonBlock` (PD11 step 1,
   the CommonMark 0.31.2 fence rule on bytes), `requestProblems(text, catalog)` (FR-050 template and Q4 name rule,
   PD11), `committedBytes` (`git cat-file --filters HEAD:<path>`, lane U6's form), `checkLaneP8Record`,
   `checkLaneU8Judgement`). Exports only, no CLI. The five sentences, fixed here (FR-058's rule in words):
   "A round is one validation of a file the LLM returned."; "Round 1 is the LLM's first file and is not a
   paste-back."; "A trial that is valid in round n used n - 1 paste-backs."; "The bar is at most five paste-backs: the
   file must have 0 errors by round 6."; "Rounds after the first round with 0 errors are polish rounds, outside the
   count.".
2. `lane-t8-trial.mjs`: plan PD11 exactly: `start` (its preconditions in PD11's order, exit 2 before any write:
   `busyMachine()`, `lane-u6-review.mjs --check`, `lane-p8-pack.mjs --check`, `lane-u8-review.mjs --check`, the P8
   build-tree files, `pandoc`, `git remote get-url origin`; then `init`, `metadata`, the snapshot and build copies,
   `export-pack --out <record>` and `pack-listing.txt`, the pack's hashes against lane P8's `result.json`, `node
   tools/gen-site.js --out <laneTmp>/site` with `REPO=<owner>/<name>`, `supplyManual`, `request.md` from PD11's fixed
   template, `trial.json`), `round <replyFile> [--with-sentence]` (a thin wrapper over the exported `runRound`), `continue
   [--with-sentence]`, `finish` (writes `record.md` with the measured part and the user's fields empty, removes
   `laneTmp` and `.trial-project`), `--check [<recordDir>]` (every SC-016 and SC-029 condition, PD11's list, the verdict
   only through `countTrial`, the bar file re-validated in-process, `validateCatalogShape` on the pack's `catalog.json`,
   lesson commits through `git cat-file -e`), `--self-test`. Every child runs with `TEMP`/`TMP` = `laneTmp`. The CLI is
   `node apps/krate-demo/src/cli/main.ts <sub> ...` (`package.json:9`). Plan §13 is open: implement DS8 as written (no
   reminder field, no reminder in `--check`). Header comment: usage lines, exit codes (0 / 1 / 2), "reads no stdin,
   asks nothing, opens no socket".
3. `lanes.md`: the header (title `# Krate Demo Phase 8: the lane register`, platform line, sources, the phase base read
   from `records/start.md`, the order P8, U8, T8, CI) and `## Trial counting` holding the five sentences verbatim, one
   per bullet, then DS8's message rule: "Any message to the LLM other than the round's `message.txt` voids the trial,
   and so does any edit of a reply or of a file." Lane entries are T051's.

**Checks (this task runs them, no gate lane reaches `specs/`):** `node --check` on both scripts;
`node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs --self-test` (last line `lane-t8-selftest: PASS <n>/<n>
checks`); `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase8/evidence` (exit 0). Never run `start`, `round`,
`continue` or `finish`. **Notes:** "deferred to the main loop at close: lane T8 is the user's; run
`node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs start` after lanes P8 and U8 pass".
**Gate (ORCH)** (the group's other task changes `apps/`).

---

## G6 — The command, the Profundum pack, the P8 and U8 scripts [P]

**Reminder ruling (plan §13 (a), FR-056a, SC-024):** `finish` lists `Format reminders sent:` among `record.md`'s user
fields (written as `Format reminders sent: ` for the user to fill); `--check` fails when the field is missing or its
value is not a non-negative integer. The self-test adds SC-024's cases: missing field, `two`, `-1` fail; `0` and
`2` pass. The reminder never reaches `countTrial` and never creates a round directory.

### T040 — `exportPack` and the `export-pack` command

**Files:** `apps/krate-demo/src/authoring/export.ts`; `apps/krate-demo/src/cli/export-pack.ts`;
new `apps/krate-demo/tests/unit/export-pack-cli.test.ts`; `apps/krate-demo/tests/unit/authoring-pack-refusals.test.ts`
(appends one case, correction 9).
**Proves:** FR-001 to FR-003, FR-005, FR-006, FR-008, SC-001, SC-005's refusals, SC-009, SC-010, SC-013.

**Failing tests first:**
- `export-pack-cli.test.ts`: every case of plan §7.2's `export-pack-cli.test.ts` row, by its name there (SC-001's four,
  SC-009's `it.each` of seven refusals with listings before and after equal plus the changing-snapshot case and the
  three injected write failures, SC-010 with the last two lines asserted exactly, `PD8 a leading BOM is counted`,
  SC-005's eleven refusals each asserting the code, the file name and no pack directory, SC-013 over
  `runtimeImportGraph('src/cli/export-pack.ts')` and `runtimeSpecifiers`, `tests/helpers/import-graph.ts:23`, :42).
  Projects from `buildFixtureProject(<tmp>, { snapshot: (s) => ({ ...exampleSnapshot(), build: s.build, plugin: {
  ...exampleSnapshot().plugin, version: s.build.pluginVersion } }) })`, examples from `writeExampleTree(<tmp>/ex, {
  pluginVersion: <that version> })`, passed as `deps.examplesRoot`; `fsOps` and `readFile` injected through `deps`
  (FR-008); listings by `listTree` (`tests/helpers/listing.ts:18`). The `runCli` cases use `runCli(['export-pack',
  ...], io)` with an in-memory `io` whose `cwd` is the temp root and `env` the fixture's.
- `authoring-pack-refusals.test.ts`, appended: `exportPack leaves no pack directory and no staging directory on either
  refusal` (the two mocked refusals of T030 through `exportPack` on a fixture project; `listTree` of `outDir` before and
  after equal).
Run red (placeholders throw).

**Implementation:** plan 3.8 (the order, every refusal before any write: `openProject`, `requireCurrentInputs`,
`readFile` → `sha256Hex` → `parseSnapshot` → `readFile` again and compared, `E_INPUT_NOT_CURRENT` "plugin-metadata
changed while it was read; run krate-demo metadata first"; `readPluginBuild`; `E_PACK_EXISTS` when
`<outDir>/<plugin.id>-authoring-pack` exists; `buildPack`; `writePack`; PD8's facts from the in-memory bytes, characters
counted with `new TextDecoder('utf-8', { fatal: true, ignoreBOM: true })`) and plan 3.9 (`exportPackCommand`: parse with
`parseCommand('export-pack', args)`, a `UsageError` → exit 2 with `krate-demo export-pack: <message>\n<usage>\n`; both
paths resolved against `io.cwd`; `packageVersion()` passed in; PD8's stdout on success; `ProjectError`,
`MetadataError`, `PackError` → exit 1 with `failureLine('export-pack', error)`; anything else exit 1 with its message,
the `run.ts:39-44` form). No absolute path in stdout.
**Gate (ORCH)** (SC-013's no-AI half: `check:no-ai`).

### T041 — The Profundum pack (SC-002)

**Files:** new `apps/krate-demo/tests/unit/authoring-pack-profundum.test.ts`; under its fix ownership only,
`apps/krate-demo/authoring/examples/profundum/*.json`.
**Proves:** SC-002, SC-004's Profundum case (correction 5), SC-007 (identical across packs), SC-008 and PD14 for the
Profundum pack.

**Tests (written first; expected green on first run, a red is a defect to diagnose):**
`authoring-pack-profundum.test.ts`, input: the Profundum snapshot copy (`readSnapshot`), `snapshotSha256` asserted
`d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8`, plugin build = the snapshot's `build` members,
`krateDemoVersion` `0.1.0`, the default examples root:
- `SC-002 buildPack returns all five parts and catalog.json validates` (`validateCatalogShape` `[]`; its
  `snapshot.sha256` is the asserted hash).
- `SC-002 counts: 91 parameters, 5 pages, 15 features, 73 presets, 10 scenario hints, 3 patterns` (from the pack's
  parsed `catalog.json`).
- `SC-004 no difference for the Profundum pack`: `checkCatalogComplete(<parsed catalog.json>,
  tables(snapshot))` `toEqual([])`.
- `SC-007 FORMAT.md and AUTHORING.md are identical in the example and the Profundum packs` (bytes of both packs, the
  example from `examplePackInput()`).
- `SC-008 no host name, user name, drive-letter path or adapter preset path in any file` (sentinels: `os.hostname()`,
  `os.userInfo().username`, every `snapshot.adapter.presets[].path`, `snapshot.build.module`, the drive-letter regex
  of T030).
- `PD14 no pack file contains a CR byte`.
**Fix ownership:** a red caused by a Profundum example is fixed in that example (rule 1's fence allows it: T016's
files, no other G6 task touches them), the change reported; any other red is returned **blocked** naming the module
and the case.
**Gate (ORCH).**

### T042 — The lane P8 and lane U8 scripts

**Files:** new `specs/krate-demo-phase8/evidence/lane-p8-pack.mjs`; new `specs/krate-demo-phase8/evidence/lane-u8-review.mjs`.
**Proves:** the scripts of SC-014 (lane P8, the main loop) and SC-015 (lane U8, the user); their pass rules are
`checkLaneP8Record` / `checkLaneU8Judgement` (T031, self-tested there).

No unit test of its own (the check logic is `lane-common.mjs`'s, covered by T031's self-test, SC-028). Write both
scripts to plan §10 rows P8 and U8 and spec "Lanes that need the user or the main loop", in lane P6's form
(`specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs`, `lane-u6-review.mjs`):
1. `lane-p8-pack.mjs`: preconditions (exit 2 before anything is written or launched): `busyMachine()` null;
   `C:/Program Files/CMake/bin/cmake.exe` answers (`requireTool`); `build/krate-demo-probes/CMakeCache.txt` exists and
   `checkInstallsOff` passes (else exit 2 "configure the tree as lane P6 did"); `apps/krate-demo/node_modules` exists;
   HEAD and `phaseBase()` resolve. Steps in plan §10's order: listing before; `cmake --build build/krate-demo-probes
   --config Release --target Profundum krate_demo_host -- -m:2 /nr:false` to `build.log`, `node
   tools/check-build-warnings.js <log>`; a `mkdtemp` scratch with `TEMP`/`TMP` pointed into it for every child; `init`,
   `metadata --host build/krate-demo-probes/bin/Release/krate_demo_host.exe --sidecar plugins/profundum/demo/metadata.json`,
   `export-pack --out <scratch>` through `node apps/krate-demo/src/cli/main.ts` (output to `export.txt`, the
   export's stdout to `pack-listing.txt`); in-process `validateCatalogShape`, every pack example `validateDemo` 0 / 0 / 0
   against the fresh snapshot, `checkCatalogComplete` against `tables(<fresh snapshot>)`,
   `canonicalJson(fresh.authoring) === canonicalJson(<fixture copy>.authoring)`, the pack's `FORMAT.md`, `AUTHORING.md`
   and examples equal to the working-tree sources, no CR byte; listing after and `compareListings`; scratch removed.
   Record `specs/krate-demo-phase8/evidence/records/lane-p8/` with the files plan §10 lists and `result.json` (HEAD,
   phase base, `pass`, bundle SHA-256, snapshot SHA-256, every pack file's SHA-256). Last line `lane-p8-pack: PASS
   <n>/<n> checks`. `--check`: `checkLaneP8Record(result, committedBytes)`; exit 0 only when it returns no problem.
2. `lane-u8-review.mjs`: precondition `lane-p8-pack.mjs --check` exits 0, else exit 2 "run lane P8 first". Without
   arguments writes `records/lane-u8/judgement.md` (never over an existing judgement whose verdicts are filled: exit 2
   naming it): the SHA-256 of `AUTHORING.md` and `FORMAT.md`, lane P8's HEAD, and per example of
   `apps/krate-demo/authoring/examples/profundum/` its version-neutral hash and an empty `Verdict:`. `--check`:
   `checkLaneU8Judgement(text, <the directory listing>, committedBytes)`; exit 0 only with no problem.
Both: header with usage and exit codes, "reads no stdin, asks nothing, opens no socket", plan §6 safety (Profundum
only by explicit build-tree path; nothing installs; listings prove it).

**Checks (this task runs them):** `node --check` on both; `node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs
--check` exits non-zero naming the missing record (no record exists yet); `node
specs/krate-demo-phase8/evidence/lane-u8-review.mjs` exits 2 "run lane P8 first" and writes nothing; `node
tools/lint-demo-no-ai.js --root specs/krate-demo-phase8/evidence` (exit 0). Never run `lane-p8-pack.mjs` without
`--check` (it builds Profundum). **Notes:** "deferred to the main loop at close: run `node
specs/krate-demo-phase8/evidence/lane-p8-pack.mjs` (lane P8), then the user's lane U8 `node
specs/krate-demo-phase8/evidence/lane-u8-review.mjs`".
**Gate (ORCH)** (the group's other tasks change `apps/`).

---

## G7 — Integration (sequential)

### T050 — CI workflow and the commit-gate mirror (written, NOT pushed)

**Files:** `.github/workflows/demo-ci.yml`; `tools/hooks/guard-ci-gates.js`.
**Proves:** FR-060's CI half; SC-023 is proven only by the CI run (lane CI).

**Failing check first:** `node tools/lint-gate-mirrors-ci.js` and `npx vitest run tests/unit/contract-globs.test.ts`
(from `apps/krate-demo`) are green before the edit; after editing only `guard-ci-gates.js` the mirror lint must fail
(proving it watches this entry), then green once `demo-ci.yml` matches.

**Implementation:** plan §8.3: in `demo-ci.yml`'s step `contract tests` (`:106-121`), the `node --test` line (`:110`)
gains `"contracts/catalog/*.test.mjs"` at its end, and both description strings (`:111`, `:113`) become "project,
host-protocol, host-session, plugin-metadata, midi-pattern, demo-file, validation-report and catalog schema fixtures";
no other step changes (the path filters `:12-38` already cover `apps/krate-demo/**`; the no-ai steps keep their
arguments). In `guard-ci-gates.js`'s `NODE_SUITES` entry `demo-ci.yml` / `cwd: 'apps/krate-demo'` (`:124-127`), append
`'contracts/catalog/*.test.mjs'`.
**Gate (TOOL):** `node --check tools/hooks/guard-ci-gates.js`; `npx --yes yaml@2.6.1 valid <
.github/workflows/demo-ci.yml`; `node tools/lint-gate-mirrors-ci.js --self-test` and `node tools/lint-gate-mirrors-ci.js`;
`node tools/lint-serial-test-runs.js`; `node tools/lint-test-scope.js`; `node tools/lint-tidy-scope.js`. Plus ORCH.
Nothing is pushed; CI is the user's lane.

### T051 — `lanes.md` and the PENDING-CI list

**Files:** `specs/krate-demo-phase8/evidence/lanes.md`.
**Proves:** the lane register the comply step and the main loop read; SC-027's `lanes.md` half stays green.

No code test; after the edit run `node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs --self-test` (it reads the
"Trial counting" section, SC-027) and quote its last line. Keep the header and `## Trial counting` of T031 unchanged.
Add, in Phase 6's table form (`specs/krate-demo-phase6/evidence/lanes.md`: Field | Value rows SC, Why a lane, What the
runner / user does first, Exact command, What it runs, Record, Pass, Status), one section per lane, in order:
- **Lane P8: the Profundum pack** (main loop, unattended, alone). SC-014. First: nothing else running; CMake answers;
  `build/krate-demo-probes` configured with both install lines OFF (lane P6's tree); the user unloads nothing (nothing
  installs). Command `node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs`, then `--check`. Record
  `specs/krate-demo-phase8/evidence/records/lane-p8/`. Pass: last line `lane-p8-pack: PASS <n>/<n> checks` and `--check`
  exit 0. If the fresh authoring view differs from the fixture copy: the lane fails; refresh the fixture copy (a new
  copy, a new hash in SC-002 and the fixture's `README.md`, the gate green on it) and run P8 again (SC-014). Status
  `pending: lane P8`.
- **Lane U8: the example review** (the user). SC-015. First: lane P8's `--check` passes. The user reads each example
  beside `plugins/profundum/MANUAL.md` and writes `accepted` or the corrections; corrections go into the examples, then
  P8 and U8 again. Command `node specs/krate-demo-phase8/evidence/lane-u8-review.mjs`, then `--check`. Record
  `records/lane-u8/judgement.md`. Status `pending: lane U8`.
- **Lane T8: the authoring trial** (the user). SC-016, SC-017, SC-018. First: lanes U6, P8 and U8 `--check` pass; the
  user picks an LLM. The user fills `request.md`'s field values (only the plan §9.1 user inputs; no catalog ID, no
  multi-word catalog name), gives the LLM the pack directory, the whole `manual.html` in one piece and `request.md`;
  per reply saves the whole reply unchanged and runs `round <replyFile> [--with-sentence]`, pasting back only the
  round's `message.txt`; stops at the first 0-error round or continues with `continue` into polish rounds; `finish`;
  fills `record.md`'s fields (model, how the pack and manual were supplied, `whole`, the token figure and its source,
  the per-round attestations, R19, the Milestone 3 and 4 judgements, the lessons); `--check`. Record
  `specs/krate-demo/trials/<YYYY-MM-DD>-profundum-phase8-<n>/`. Then **the lessons** (FR-053, FR-054), the main loop's:
  each changes `FORMAT.md`, `AUTHORING.md`, a fix hint in `src/validator/rules.ts` or the sidecar's content, committed
  with ORCH green; a sidecar change runs lane P6, lane U6, the fixture refresh, lane P8 and lane U8 in that order; a
  trial over the bar is followed by a new trial (attempt `<n> + 1`). When `round` refuses a reply (zero or several
  `json` blocks), the user may send exactly "Return the whole file in one fenced code block marked json, and no other
  json block." and nothing else; it is not a paste-back and not a round, and `record.md`'s `Format reminders sent:`
  counts it (FR-056a). After the last change: one vitest and one
  contract run quoted in `compliance.md` (SC-018). Status `pending: lane T8`.
- **Lane CI** (the user). SC-023. The user opens the roadmap-wide pull request into `main`. Record: the job log lines
  quoted in `compliance.md`. Status `pending: CI`.
- **`## PENDING-CI`**: SC-023 only: `demo-ci.yml` job `orchestrator-windows` steps "typecheck", "lint", "vitest",
  "contract tests" (its notice naming `catalog`, 0 failures, none skipped), "no-ai self-test", "no-ai check",
  "plugin-names self-test", "plugin-names check"; `ci.yml` "Commit gate mirrors CI lint" (`ci.yml:467`). Every case runs
  locally first (the ORCH gates); only CI proves the CI notices.
- **`## Not needed by this phase`**: pluginval, `tools/gen-screenshots.js`, the CPU lane, a real-window recording, voice
  files (no product plugin code, no editor, no audio path).
- If plan §13 is still open, one line under `## Trial counting` is NOT added here; the section keeps DS8's rule as
  T031 wrote it.
Every SC cited with its `spec.md` line; every script with its file and line.
**Gate:** none of its own (a `specs/` file); the self-test above is its check.

### T052 — Closing: repo lints and the record

**Files:** new `specs/krate-demo-phase8/evidence/records/closing.md`.
**Proves:** SC-019, SC-020, SC-021's working-tree half, the scope fence (rule 1).

No code test. From the repo root, each command's last line quoted in `closing.md`:
1. `node tools/lint-serial-test-runs.js`; `node tools/lint-test-scope.js`; `node tools/lint-tidy-scope.js`.
2. SC-019: `node tools/lint-demo-no-ai.js --self-test`; `node tools/lint-demo-no-ai.js`; `node tools/lint-demo-no-ai.js
   --root specs/krate-demo-phase8/evidence`; the dependency maps compared per correction 11 (print both maps per file,
   equal) and `git diff <phase base> -- apps/krate-demo/package-lock.json apps/krate-demo/contracts/package-lock.json`
   empty.
3. SC-020: `node tools/lint-demo-plugin-names.js --self-test`; `node tools/lint-demo-plugin-names.js`.
4. `tools/lint-odr.js`: not applicable (no C++ changed); the plugin lints (`lint-plugin-editor-baseline.js`,
   `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`): not applicable (no file under `plugins/`
   changed). Record both with the reason.
5. Scope fence: `git status --porcelain=v1 --untracked-files=all` and `git diff --name-only <phase base>` listed; every
   path inside rule 1's fence; none under `plugins/`, `dsp/`, root `tests/` or `apps/krate-demo/host/` (SC-021).
6. `## Deferred to the main loop at close`: lane P8 (`node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs`), then
   the user's lanes U8 (`lane-u8-review.mjs`), T8 (`lane-t8-trial.mjs start`, rounds, `finish`, `--check`) with the
   lessons of FR-053 / FR-054, and CI (the roadmap pull request); and the open plan §13 decision, if still open.
Any red here is fixed in this task when it is in a file of rule 1's fence, else returned **blocked** naming it.
**Gate (ORCH + TOOL)** (the closing gate runs every lane the phase touched).

---

## Notes for the comply step

- Every SC's row cites the case name and the gate log line that proved it; SC-014 to SC-018 and SC-023 stay
  `pending-lane` / `pending: CI` until their records exist (lanes.md, T051).
- SC-021's commit-range half (`git diff --name-only <phase base>..HEAD`) is run by the comply step after the main loop
  commits; the phase base is `records/start.md`'s.
- Corrections 3 to 6 and 9 moved cases between files; the comply step finds each plan §7.2 case name in the file this
  task list names for it.
- Plan §13 is a user decision; if it is still open at close, `compliance.md` says so and names T031 and T051 as the
  tasks a ruling of (a) rewrites.
