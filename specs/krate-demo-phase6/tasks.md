# Tasks: Krate Demo Phase 6, the Plugin Metadata Catalog

**Spec:** `specs/krate-demo-phase6/spec.md` (DS1 to DS15, FR-001 to FR-076, SC-001 to SC-027, Clarifications Q1 to Q8
of 2026-12-18). **Plan:** `specs/krate-demo-phase6/plan.md` (§1 build order G1 to G11, PD1 to PD17, §3 module design
3.1 to 3.21, §4 contracts, §6 safety, §7 test plan, §8 build integration, §10 lanes, §11 risks, §13 decisions 1 to 3).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 6 (:1003-1059); Decisions log (:46-99, binding); Cross-Cutting
Constraints (:2099-2170); Removed or Moved by Ruling.
**Date:** 2026-12-18. **Branch:** `feat/krate-demo`. HEAD at writing: `146056c26` (only `specs/krate-demo-phase6/`
untracked).
**Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15).

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time: each task in it creates or edits only
  files that no other task of that group touches, and no [P] task edits a shared file (`package.json`, a tsconfig, the
  eslint config, a vitest config, a barrel `index.ts`, a CMake list, a CI workflow, a commit-gate hook, an entry file
  such as `src/cli/run.ts`). Where a [P] task edits an existing file, that file is named in its **Files** line and no
  other task of its group touches it (the Phase 5 precedent: `specs/krate-demo-phase5/tasks.md` G3, T013 to T017). Every
  other group is **sequential**.
- Each task section is the executor's binding instruction: files, the failing test to write first (file, case names,
  assertions), the implementation, and the lane that verifies it. Where `plan.md` holds a signature block, a table or a
  JSON shape, the task names that section and **the section binds the task as if copied here**. A task never changes an
  FR or an SC.
- **Canonical order: failing test → implement → zero warnings → tests pass.** The scaffold group (G2) freezes every new
  exported TypeScript signature (plan §3) with placeholder bodies that throw `new Error('not implemented yet (T0xx)')`
  naming the owning task, and makes every edit to a shared file this phase needs. After G2, each module task writes its
  own test file first, runs it red (by the placeholder's throw or an assertion, never a type error), then implements.
- **No probe** in this phase (no measurement the roadmap calls a probe; no `results.md` entry is written).
- **No C++** is added or changed (FR-075, plan §7.4): no CMake, no clang-tidy target, no scan-root extension (the
  "first C++ test executable under `apps/krate-demo/`" was Phase 5's; plan §8.2).
- Never commit, never push, never trigger CI. The main loop commits; the user pushes and opens the roadmap-wide pull
  request.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** EMPTY. **`test_targets`:** EMPTY. **`plugins_touched`:** EMPTY (plan PD2; the only file under
  `plugins/` is the new data file `plugins/profundum/demo/metadata.json`, which is not C++ and changes no plugin
  binary). `Profundum` is never a target of any agent step: only lane P6 (main loop) builds it.
- The `plugins/profundum/demo/metadata.json` path wakes the NATIVE lane for G5 (`touchesNative`, any `plugins/` path,
  `.claude/workflows/krate-demo-phase.js:614`) and the ORCH lane (`touchesOrchestrator`, `^plugins\/[^/]+\/demo\/`,
  `:615`). The NATIVE lane then reports "no C++ target in reach" and runs only the plugin lints (step 4, `:676-682`);
  none of them reads a `demo/` JSON (plan §9).
- **Parallel groups:** G3, G4 and G5 are `parallel=true`. Their file lists are pairwise disjoint within each group
  (checked when this file was written); the existing files some of them edit (`src/host/adapter.ts` T012,
  `contracts/project/*` T011, the `src/metadata/*` placeholders T002 created, `tests/helpers/metadata-fixtures.ts` T010,
  the `src/project/*` modules and Phase 4 tests T026) are each owned by exactly one task of the group, and none is a
  shared file (barrel, package, config, CMake, CI, hook, CLI entry). G1, G2, G6 and G7 are sequential.
- **Build tree:** none needed by any gate. The one agent native step (T052, plan §8.4) uses the phase tree
  `build/krate-demo-probes` (plan PD1) and configures it itself when absent.
- **Planned stops.** T001 (a pre-existing `tests/fixtures/metadata/` or a non-clean `apps/krate-demo/src/project/`),
  T031 (no recorded ruling on plan §13 decision 3), T052 (the phase tree not installs-OFF), and any task that needs a
  frozen signature changed (rule 7): each returns **blocked** naming the reason, having written nothing further.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change: `apps/krate-demo/package.json` (T002 only),
   `apps/krate-demo/src/{metadata,cli,host,project}/**`, `apps/krate-demo/contracts/{plugin-metadata,midi-pattern}/**`
   (new), `apps/krate-demo/contracts/project/{project.schema.json,project-contract.test.mjs,fixtures/**}`,
   `apps/krate-demo/patterns/**` (new), `apps/krate-demo/tests/{unit,helpers,host-real,fixtures}/**`,
   `plugins/profundum/demo/metadata.json` (new; the ONLY file under `plugins/`, FR-062), `.github/workflows/demo-ci.yml`,
   `tools/hooks/guard-ci-gates.js`, `specs/krate-demo-phase6/**`. Never any other file under `plugins/` (not
   `MANUAL.md`, not `sound_param_table.h`, even where plan §13 decision 3 finds them stale), `dsp/`, `tests/` (root),
   `extern/`, `tools/` (other than the hook), `apps/krate-demo/{host,fixture-plugin,probes}/`,
   `apps/krate-demo/contracts/{presentation,host-protocol,host-session}/`, `apps/krate-demo/tsconfig.json`,
   `vitest*.config.ts`, `eslint.config.mjs`, `tests/host-real/real-host-env.ts` (correction 5), or any
   `specs/krate-demo-phase{1..5}/` file.
2. **Never the user's real setup.** A plugin is loaded only from the build tree by explicit path: the fixture through
   `KRATE_DEMO_FIXTURE_VST3`, Profundum through `KRATE_DEMO_PROFUNDUM_VST3`, both in opt-in files only. Every host
   session runs with `APPDATA` and `USERPROFILE` in Phase 5's marked temporary session directory (`openHostSession`,
   `apps/krate-demo/src/host/adapter.ts:657-675`). No editor is opened (DS15). `%PROGRAMDATA%` is never read: presets come
   from the repo tree or a temp tree, and `readSidecar` refuses a `presetRoot` outside the sidecar's plugin directory
   (plan 3.5). Every test writes only under `os.tmpdir()` through `useTempDir` (`tests/helpers/temp-dir.ts:55`) or
   `useRealHostTempDir` (`tests/host-real/real-host-env.ts:38`) and removes what it made, including every
   `krate-demo-metadata-*` work directory a command call printed. Opt-in evidence goes only to
   `KRATE_DEMO_METADATA_EVIDENCE_DIR` (plan PD17). Agent scratch under `F:/tmp/krate-demo-phase6/`, gate logs under
   `F:/tmp/gate/krate-demo-phase6/`.
3. **Never a lane that needs the user or the main loop.** No agent builds `Profundum` (or any product bundle), runs
   pluginval, `tools/gen-screenshots.js`, `tools/run-cpu-tests.js`, lane P6, lane U6, a desktop window, a recorder, an
   LLM, or a CI trigger. A task whose work is such a lane writes its script and returns done with notes "deferred to the
   main loop at close: run <script>".
4. **No AI inside, no network.** No model, speech or MCP package or call; no new dependency at all (plan §5); no
   `fetch`, `node:http(s)`, `node:net`, `node:tls`, `node:dgram`, `node:dns` in any `.ts` or `.mjs` file. `child_process`
   stays only in `src/host/` (`tests/unit/source-scan.test.ts:230-233`); the generator reaches the host only through
   `openHostSession`. No exported name or path under `src/` holds a word starting with `ingest`, `planner`, `prompt`,
   `llm`, `tts`, `speech`, `approval`, `approve` or `mcp` (`source-scan.test.ts:119`, plan PD3).
5. **Semantic, never positional.** No member of any schema, type or file of this phase holds a screen coordinate, a
   size, a rect or a window position. The authoring view has no member that can hold a VST ID, a parameter index or a
   path (FR-002). No plugin name in `src/`, `patterns/` or a `*.schema.json` (`npm run check:plugin-names`); plugin
   facts live in the sidecars and test data only.
6. **Zero warnings.** `tsc` strict (`npm run typecheck`), `eslint . --max-warnings 0` (`npm run lint`). Never a
   suppression without a one-line reason on the same line (`// eslint-disable-next-line <rule> -- <reason>`). Floats are
   compared with tolerances (`toBeCloseTo(x, 12)`, `Math.abs(a - b) <= 1e-9` / `1e-6`), never by a bit-exact digest.
   vitest: no `.skip`, `.only`, `.todo`, `skipIf`, `runIf` (`source-scan.test.ts`).
7. **Frozen signatures.** After G2 every exported signature under `src/metadata/`, the two new `HostAdapter` members and
   their types, `src/project/paths.ts`, the exported `thisTool` / `writeFileAtomic` of `src/project/manifest.ts`,
   `src/cli/metadata.ts`'s `metadataCommand` / `MetadataDeps`, and `tests/helpers/metadata-fixtures.ts`'s exports are
   frozen. A task adds private helpers in its own files freely; a change to a frozen signature is STOP AND SURFACE
   (return blocked naming the signature and the reason), never an edit of another task's file.
8. **One heavy job at a time.** A [P] task runs only light commands on its own files: `npx tsc --noEmit -p
   tsconfig.json` (from `apps/krate-demo`), `npx eslint <its files> --max-warnings 0`, `npx vitest run <its test
   file>`, `node --test <its .mjs>`, `node --check <its .mjs>`. Never `npm ci`, never a build. The only native build in
   the phase is T052's, sequential and alone.
9. **The demo-file format does not exist yet** (Phase 7): no task touches `FORMAT.md`, a demo-file schema or an
   authoring example (spec "Contracts", plan §4). The schemas of this phase are the snapshot, authoring view, sidecar,
   MIDI pattern and the manifest's part form.
10. **One parameter path.** The generator changes parameters only through the host's parameter mechanism
    (`setParameter`), only in the discarded sampling session (DS15, FR-028); it adds no parameter and no state byte to
    any plugin, loads no preset in `generate`, starts no processing and opens no editor.
11. **Version checks where read.** Every reader of a contract of this phase checks `schemaVersion` before its schema
    (plan §4 table): `readSidecar`, `loadPatterns`, `readSnapshot`, `readOldSnapshot`, `snapshotPartFingerprint`,
    `checkPluginMetadata`.

### Lanes (referenced by every task)

- **Orchestrator lane (ORCH)** (`krate-demo-phase.js:633-644`), from `apps/krate-demo`: `npm ci`, `npm run typecheck`,
  `npm run lint`, `npx vitest run`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`.
  Opt-in files (`tests/host-real/`) are never collected (`vitest.config.ts` includes `tests/unit/**/*.test.ts` only).
- **Native lane** (`:646-698`): for this phase, "no C++ target in reach", then the plugin lints when a `plugins/` path
  changed (G5), and `node tools/lint-odr.js` at the close (T052).
- **Tooling lane** (`:690-697`): `node --check` and the tests of a changed `tools/*.js`; `npx --yes yaml@2.6.1 valid <
  .github/workflows/demo-ci.yml`; `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`,
  `node tools/lint-tidy-scope.js`; plus `node tools/lint-gate-mirrors-ci.js` for T050.
- **Node checks a task runs itself** on `.mjs` / `.json` it writes under `specs/`: `node --check <file>`; JSON parses.
- **Lanes no agent runs:** P6 (Profundum metadata, main loop, alone), U6 (sidecar review, the user), CI (the user).
  Order P6, U6, CI (plan §10). Registered in `specs/krate-demo-phase6/evidence/lanes.md` (T051).

### Decisions this task list assumes (plan §13, the user's to rule)

| # | Assumed | Tasks it reaches |
|---|---|---|
| 1 | SC-003's value-level plant: `index` with the wrong type (`"2"`, keyword `type`), the other plants refused with `additionalProperties` (plan PD16) | T010 |
| 2 | SC-015's "`krate-demo help`" is `krate-demo --help`; no `help` subcommand is added (plan PD10) | T040 |
| 3 | The Profundum A / B count. **Ruled 2026-12-18: 62** (spec FR-065, SC-025, "Clarifications"). Plan §13 decision 3 had G7 (here T031) wait for the ruling. The plan's recommendation is the 62-ID oracle from the `SoundParamRow` packs (`plugins/profundum/src/parameters/sound_param_table.h:65`, `std::array<SoundParamRow, 62>`); the spec says 60 (`MANUAL.md:205`) | T031 (planned stop) |

### Corrections to the plan made in this task list (binding; no FR or SC changes, every assertion kept)

1. **`readSidecar`'s cases live in a new `tests/unit/metadata-sidecar.test.ts` (T020).** Plan §7.2 puts the version /
   invalid / content-hash cases in `metadata-schemas.test.ts` and the `presetRoot` containment cases in
   `metadata-presets.test.ts`. Moving them lets T010 (schemas), T017 (presets) and T020 (sidecar) own disjoint files.
   The assertions are the plan's, unchanged.
2. **`readOldSnapshot` (`diff.ts`, T024) runs the JSON / version / schema checks itself through `schemas.ts`**, in the
   order and with the reason strings of plan 3.14, instead of calling `snapshot.ts`, so T022 and T024 are independent.
3. **Behaviour-preserving edits to shared or existing files move into the scaffold (T002):** `isInside` moves to
   `src/project/paths.ts` (plan 3.5, 3.9); `manifest.ts` exports `thisTool` and the extracted `writeFileAtomic` (PD9);
   `TraceNode.snapshotSha256?` is added in `src/project/index.ts` (3.19); `PluginInfo`, `ParameterDisplay` and the two
   `HostAdapter` members are declared (3.18) with placeholder methods in `adapter.ts`; `src/cli/metadata.ts` exists as a
   placeholder; `src/metadata/index.ts` gets its final form; `package.json`'s `test:contracts` gains both globs. The
   behaviour each later task adds is still test-first in that task.
4. **`tests/helpers/metadata-fixtures.ts` is written in G2 (T003)**, before every consumer.
5. **`tests/host-real/real-host-env.ts` is not edited.** `requireRealHostEnv(names)` takes the variable names as an
   argument (`real-host-env.ts:13`), so `KRATE_DEMO_PROFUNDUM_VST3` needs no new code there; the plan's "one new variable
   name" is satisfied by the opt-in file's own argument list (T032).
6. **The G8 opt-in fixture run (plan §8.4) is a step of the closing task T052**, alone, after every code group.
7. **SC-019's phase-close check** needs `<base>..HEAD`, which exists only after the main loop commits. T052 records the
   working-tree form (`git status --porcelain=v1 --untracked-files=all -- plugins/`) as an early signal; the comply step
   runs the spec's two commands after the commits.
8. **The patterns' data files (plan G6) go with their loader (T021)**, and the fixture sidecar (plan G6) with
   `readSidecar` (T020), so each data file is validated by the task that writes it.

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red | Green from |
|---|---|---|
| G1 | none (records only) | |
| G2 | `npm run test:contracts`: the two placeholder files `contracts/plugin-metadata/plugin-metadata-contract.test.mjs` and `contracts/midi-pattern/midi-pattern-contract.test.mjs` (each one `test` that fails with `not implemented yet (T010)`, T002 step 2) | G3 (T010) |
| G3, G4, G5, G6, G7 | none | |

No vitest case is expected red at any gate: each module task writes and greens its own test file inside its own group.
Any other red is a real red.

---

## Dependency overview

```
G1 (seq)  T001 phase base, init-manifest golden (before any src/project change), name check
G2 (seq)  T002 orchestrator scaffold (package.json, src/metadata/* signatures, index.ts final, interfaces test,
               src/project paths.ts / manifest exports / TraceNode, src/host types + HostAdapter members + stubs,
               src/cli/metadata.ts placeholder, contract test placeholders)
          T003 tests/helpers/metadata-fixtures.ts
G3 [P]    T010 contracts (plugin-metadata, authoring view, sidecar, midi-pattern) + schemas.ts + metadata-schemas test
          T011 project.schema.json replay-map part form + project contract rows
          T012 host pluginInfo / getParameterDisplay · T013 join · T014 drift · T015 references
          T016 bundle hash · T017 presets · T018 lane scripts (lane-common, P6, U6)
G4 [P]    T020 sidecar reader + fixture sidecar · T021 patterns loader + pattern files · T022 snapshot
          T023 views · T024 change report · T025 display sampling · T026 project: the replay-map part
G5 [P]    T030 generator · T031 Profundum sidecar (planned stop: decision 3) · T032 opt-in real-host files
G6 (seq)  T040 CLI: krate-demo metadata (usage, run, help, metadataCommand)
G7 (seq)  T050 CI workflow + commit-gate mirror (written, NOT pushed) · T051 lanes.md + PENDING-CI
          T052 closing (opt-in fixture run alone, repo lints, plugin lints, SC-019 working-tree check)
          ── main loop: lane P6 (alone), then lane U6 (the user), then lane CI (the user) ──
```

### SC → task map

| SC | Gate task(s) | Opt-in / lane | SC | Gate task(s) | Opt-in / lane |
|---|---|---|---|---|---|
| SC-001 | T013 | P6 (T032, T018) | SC-015 | T040 | |
| SC-002 | T013 | P6 | SC-016 | T030, T040 | |
| SC-003 | T010, T023 | P6 | SC-017 | T023, T030 | T052 (fixture), P6 |
| SC-004 | T013 | P6 | SC-018 | T012 | |
| SC-005 | T010, T012, T025, T030 | P6 | SC-019 | T052 (check:plugin-names, check:no-ai, working tree) | comply step |
| SC-006 | T017, T031 | P6 | SC-020 | every ORCH gate; T050 | CI |
| SC-007 | T010, T030 | | SC-021 | T018, T051 | U6 |
| SC-008 | T014, T030, T040 | T052 (fixture), P6 | SC-022 | T050, T051 | CI |
| SC-009 | T024, T040 | P6 (T018 independent hash) | SC-023 | T001 (golden), T011, T040 | |
| SC-010 | T010, T020, T021, T022, T026 | | SC-024 | T031 | P6 |
| SC-011 | T010, T015 | | SC-025 | T031 | P6 |
| SC-012 | T010, T021, T031 | P6 | SC-026 | T031 | P6, U6 |
| SC-013 | T020, T030 | T052 (fixture), P6 | SC-027 | T011, T026 | |
| SC-014 | T011, T026 | | | | |

---

## G1 — Phase start (sequential)

### T001 — Phase base, Phase 4 init-manifest golden, name check

**Files:** `specs/krate-demo-phase6/evidence/records/start.md`,
`apps/krate-demo/tests/fixtures/metadata/init-manifest.phase4.json`,
`specs/krate-demo-phase6/evidence/records/capture-init-manifest.mjs` (the one-off capture script, kept as evidence).
**Proves:** the phase base SC-019 diffs against (plan §1, spec SC-019); SC-023's golden (plan §1, §7.2
`metadata-cli.test.ts`).

No test (records, not code). From the repository root, before any other task:

1. **Planned stop check.** `git status --porcelain=v1 --untracked-files=all -- apps/krate-demo/src/project apps/krate-demo/tests/fixtures`
   must print nothing (the golden must be Phase 4's bytes). Otherwise STOP AND SURFACE.
2. `git rev-parse HEAD` → the phase base (the parent of Phase 6's first commit; the main loop commits after the build
   stage). `git status --porcelain=v1 --untracked-files=all` verbatim. `node --version`, `npm --version`.
3. **The golden (SC-023).** Write `capture-init-manifest.mjs`: it creates a temp root with `fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p6-golden-'))`,
   a stub bundle directory `<tmp>/X.vst3`, and an environment `{ ...process.env, ...stubVst3Roots(<tmp>).overrides }`
   with `stubVst3Roots` imported from `apps/krate-demo/tests/helpers/vst3-stubs.ts:20` (it imports only `node:fs` and
   `node:path`; Node v24.23.0 imports `.ts` files directly, as `package.json`'s `krate-demo` script relies on). It calls
   `createProject(<tmp>/p, <stub>, { env, now: () => new Date('2026-01-01T00:00:00.000Z') })` from
   `apps/krate-demo/src/project/index.ts:74` (the same call `init` makes, `project-manager.ts:91-116`), reads
   `<tmp>/p/project.json`, replaces the JSON-escaped absolute stub path with `<MODULE>` and the tool
   version with `<VERSION>` (exactly the `version` member of `tool`), writes the result to
   `apps/krate-demo/tests/fixtures/metadata/init-manifest.phase4.json` with the original bytes otherwise unchanged
   (same key order, same trailing newline), and removes the temp root. Assert in the script that both tokens occur
   exactly once.
4. **Name check (plan §12; no C++, so no ODR record).** `grep -rn "MetadataError\|MetadataProvider\b.*=\|PluginInfo\|ParameterDisplay\|interface Snapshot\|interface Sidecar\|SidecarParameter\|SidecarPreset" apps/krate-demo/src`
   (only `src/metadata/index.ts`'s marker `MetadataProvider` interface may hit). Any other hit: STOP AND SURFACE.

Write `start.md` with sections `## Phase base: <40-hex sha>` (the exact line form `phaseBase()` reads:
`specs/krate-demo-phase5/evidence/lane-common.mjs:48-53`), `## Starting status` (fenced), `## Tools`, `## Golden`
(the capture command, the two token lines, the file's SHA-256), `## Name check` (command and output), `## Date`.
**Gate:** none for `specs/`; the golden JSON parses (`node -e "JSON.parse(require('fs').readFileSync(process.argv[1],'utf8'))" <file>`).

---

## G2 — Scaffold (sequential)

### T002 — Orchestrator scaffold: every frozen signature and every shared-file edit

**Files:** `apps/krate-demo/package.json`;
new `apps/krate-demo/contracts/plugin-metadata/plugin-metadata-contract.test.mjs`,
new `apps/krate-demo/contracts/midi-pattern/midi-pattern-contract.test.mjs` (placeholders);
new `apps/krate-demo/src/metadata/{errors,types,schemas,sidecar,join,presets,patterns,bundle-hash,references,drift,views,diff,snapshot,display,generate}.ts`;
`apps/krate-demo/src/metadata/index.ts`; `apps/krate-demo/tests/unit/interfaces.test.ts`;
new `apps/krate-demo/src/project/paths.ts`; `apps/krate-demo/src/project/{record.ts,manifest.ts,index.ts}`;
`apps/krate-demo/src/host/{types.ts,index.ts,adapter.ts}`; new `apps/krate-demo/src/cli/metadata.ts`.
**Proves:** nothing new by itself; it keeps every Phase 4 / 5 case green while freezing the signatures the G3 to G6
tasks implement against.

**Failing test first:** edit `tests/unit/interfaces.test.ts` (it is the test of `src/metadata/index.ts`'s final shape):
- `MARKER_ONLY` (`:43`) also excludes `metadata`: `NINE.filter((e) => e.dir !== 'host' && e.dir !== 'presentation' && e.dir !== 'metadata')`.
- The doc-comment case (`:67-74`): keep the responsibility and phase checks for all nine; the `'defines its operations'`
  expectation (`:73`) applies to every entry except `metadata` (whose comment now describes the built provider).
- The type case (`:77-78`): `expectTypeOf<keyof MetadataProvider>().toEqualTypeOf<'component' | 'generate' | 'readSnapshot' | 'adapterMaps' | 'authoringView' | 'diff' | 'loadPatterns'>();`
  and `MetadataProvider['component']` stays `'metadata'`.
Run `npx vitest run tests/unit/interfaces.test.ts`: red on the type and marker rows (the marker interface has one member).

**Implementation:**
1. `package.json` `test:contracts` becomes plan §8.1's line exactly (adds `"contracts/plugin-metadata/*.test.mjs"
   "contracts/midi-pattern/*.test.mjs"`). Nothing else in `package.json` changes.
2. The two placeholder contract tests: each `import { test } from 'node:test'; import assert from 'node:assert/strict';
   test('placeholder', () => { assert.fail('not implemented yet (T010)'); });` (so `contract-globs.test.ts:49-55` finds
   a file per glob; expected red in `test:contracts` until T010).
3. `src/metadata/errors.ts`: complete, plan 3.1 (`MetadataErrorName`, `DriftKind`, `DriftFinding`, `MetadataError`
   mirroring `src/host/errors.ts:16-26`).
4. `src/metadata/types.ts`: complete, plan 3.4, with the `Sidecar` body spelled out from plan 3.3's sidecar schema:
   `SidecarParameter { id; vstId: number; title; description; name?; page?; section?; relatedParameterIds?;
   documentationSectionIds? }`, `SidecarPreset { id; file; description?; tags?; useCases? }`, `Sidecar { schemaVersion: 1;
   plugin: { id; classId }; presetRoot; parameters; pages: DemoPage[]; features: DemoFeature[]; presets: SidecarPreset[];
   scenarioHints: DemoScenarioHint[] }` (all `readonly`).
5. Placeholder modules, each exporting exactly the plan's signatures with bodies `throw new Error('not implemented yet
   (T0xx)')`: `schemas.ts` (3.2; T010), `sidecar.ts` (3.5; T020), `join.ts` (3.6; T013), `presets.ts` (3.7; T017),
   `patterns.ts` (3.8; T021; `DEFAULT_PATTERN_DIR` is real: `fileURLToPath(new URL('../../patterns/', import.meta.url))`),
   `bundle-hash.ts` (3.9; T016), `references.ts` (3.10; T015), `drift.ts` (3.11; T014), `display.ts` (3.12; T025;
   `TABLE_POINTS` is real: `Array.from({ length: 11 }, (_, i) => i / 10)`), `views.ts` (3.13; T023), `diff.ts` (3.14;
   T024), `snapshot.ts` (3.15; T022; `buildSnapshot(parts: Omit<Snapshot, 'schemaVersion' | 'generatedBy'>): Snapshot`),
   `generate.ts` (3.16; T030). Each placeholder's unused parameters are prefixed `_` or used in the message so lint is
   clean.
6. `src/metadata/index.ts`: plan 3.17, final. `createMetadataProvider()` returns `{ component: 'metadata', generate,
   readSnapshot, adapterMaps, authoringView, diff: diffSnapshots, loadPatterns }` delegating to the modules. The doc
   comment above `export interface MetadataProvider` keeps "supply authoritative parameter and UI / page information"
   and "Phase 6", drops "defines its operations".
7. `src/project/paths.ts`: `export function isInside(root: string, candidate: string): boolean`, the body of
   `record.ts:77` moved verbatim; `record.ts` imports it. No behaviour change.
8. `src/project/manifest.ts`: export `thisTool` (`:235`); extract `export async function writeFileAtomic(target: string,
   bytes: string | Uint8Array, fsOps: FsOps): Promise<void>` from `writeManifestAtomic` (`:275-283`) using the same temp
   name and `renameWithRetry` (`:251`); `writeManifestAtomic` calls it. No behaviour change (Phase 4's
   `manifest-io.test.ts` and `errors-fs-ops.test.ts` stay green).
9. `src/project/index.ts`: `TraceNode` (`:34-46`) gains `readonly snapshotSha256?: string; // plugin-metadata part inputs`.
10. `src/host/types.ts`: `PluginInfo`, `ParameterDisplay` (plan 3.18). `src/host/index.ts`: export both types (the
    `export type { ... }` line at `:17`); `HostAdapter` (`:28-47`) gains `pluginInfo(): PluginInfo;` and
    `getParameterDisplay(semanticParameterId: string): Promise<ParameterDisplay>;`. `src/host/adapter.ts`: the class
    gains both methods with bodies `throw new Error('not implemented yet (T012)')` (`getParameterDisplay` returns a
    rejected promise with that error).
11. `src/cli/metadata.ts`: `MetadataDeps` and `metadataCommand(args, io, deps?)` (plan 3.20), body
    `throw new Error('not implemented yet (T040)')`. Not yet dispatched from `run.ts` (T040 does that).

**Gate (ORCH):** typecheck, lint, the whole vitest suite green (every Phase 4 / 5 case unchanged, `interfaces.test.ts`
green, `host-api-types.test.ts` green: neither new member takes or returns a `VstParamId`); `test:contracts` red only on
the two placeholders (expected, see "Expected reds"); `check:no-ai`, `check:plugin-names` green.

### T003 — `tests/helpers/metadata-fixtures.ts`

**Files:** new `apps/krate-demo/tests/helpers/metadata-fixtures.ts`.
**Proves:** nothing alone; every metadata gate file builds its inputs with it (plan §7).

No failing test of its own (a test helper; its consumers in G3 to G6 are its tests). Exports (frozen after this task):
- `dumpEntry(overrides: Partial<ParameterDumpEntry> & { id: number; title: string }): ParameterDumpEntry` — a complete
  `ParameterDumpEntry` (`src/host/types.ts:121`) with continuous defaults (`stepCount 0`, `defaultNormalizedValue 0.5`,
  `units ''`, `canAutomate` flag set, not read-only, not hidden, not list, `valueStrings` empty, `value 0.5`); copy the
  exact member names from `types.ts:121-143`.
- `fixtureSidecar(): Sidecar` — two parameters (`output.gain` vstId 0 title `Gain`; `output.bypass` vstId 1 title
  `Bypass`, titles from `apps/krate-demo/fixture-plugin/src/fixture_controller.cpp:234-237`), class ID
  `E6E4FE57C136AA06A827A45704697E0B` (`fixture_ids.h:19`), `presetRoot: 'fixture-presets'`, one page `page.main`
  listing both, one feature `feature.output` relating both, no preset, no hint; every description-bearing entry carries
  one anchor.
- `fixtureDump(): ParameterDumpEntry[]` — the two entries matching `fixtureSidecar()` (Gain continuous, Bypass
  `stepCount 1`, `valueStrings ['Off', 'On']` as the SDK gives a 1-step parameter).
- `presetBytes(classId: string, options?: { version?: number; chunkListOffset?: bigint; size?: number }): Uint8Array` —
  a `VST3` header per plan 3.7 (`vstpresetfile.h:30-40`) followed by zero padding to `size` (default 64).
- `minimalSnapshot(overrides?: Partial<Snapshot>): Snapshot` — a schema-valid one-parameter snapshot (the `output.gain`
  parameter with an 11-point table, empty presets, pages, features, hints and patterns, `build.module` an absolute
  Windows path, 64-hex hashes, `generatedBy` `{ name: 'krate-demo', version: '0.1.0' }`).
- `snapshotPair(change: (s: Snapshot) => Snapshot): { old: Snapshot; next: Snapshot }`.
- `writeJsonFile(file: string, value: unknown): void` (creates parents).

**Gate (ORCH):** typecheck and lint green; vitest unchanged.

---

## G3 — Contracts and leaf modules [P]

### T010 [P] — Contracts: snapshot, authoring view, sidecar, MIDI pattern; `schemas.ts`

**Files:** new `apps/krate-demo/contracts/plugin-metadata/{plugin-metadata.schema.json,authoring-view.schema.json,sidecar.schema.json}`,
new `contracts/plugin-metadata/fixtures/**` (valid snapshot, authoring view, sidecar, and the `MUTATIONS` table's base
fixtures), `contracts/plugin-metadata/plugin-metadata-contract.test.mjs` (replaces the placeholder);
new `contracts/midi-pattern/{midi-pattern.schema.json,fixtures/**}`, `contracts/midi-pattern/midi-pattern-contract.test.mjs`
(replaces the placeholder); `apps/krate-demo/src/metadata/schemas.ts`; new `apps/krate-demo/tests/unit/metadata-schemas.test.ts`;
`apps/krate-demo/tests/helpers/metadata-fixtures.ts` (bodies only, if the schema case below needs it).
**Proves:** SC-003 (schema), SC-005 (`required` rows), SC-007 (schema), SC-010 (schema), SC-011 (schema and vitest
grammar), SC-012 (schema half); FR-001 to FR-013.

**Failing tests first:**
- `plugin-metadata-contract.test.mjs`: plan §7.1 row 1, every listed case. Ajv from the orchestrator package through
  `createRequire(new URL('../../package.json', import.meta.url))` and `'ajv/dist/2020.js'`, as
  `contracts/project/project-contract.test.mjs:12-22` does; `strict: true, allErrors: true`. A `MUTATIONS` table of
  `{ name, fixture, pointer, value | remove, keyword, instancePath }` rows; each row asserts exactly that
  `{keyword, instancePath}` pair is among the errors. Rows: every plant of SC-003 at the top level, in a parameter, a
  page, a preset and a pattern (`vstId`, integer `id`, `index`, `x`, `y`, `width`, `height`, `rect`, `path`, `file` →
  `additionalProperties`, integer `id` → `type`), in a value per decision 1 (`index: "2"` → `type`; the rest →
  `additionalProperties`); unknown `type` → `enum`; `schemaVersion` 2 → `const`; 513-code-point description →
  `maxLength`; a 64-emoji name passes, 65 fails; missing `displayUnit` / `displayFormat` / `normalizedRange` →
  `required` (snapshot and authoring view); `normalizedRange [0, 2]` → `const`; stepped without `values` (stepCount ≤ 256)
  → `required`; discrete with stepCount 300 and no `values` passes (PD11); every DS1 refusal (`a.b.c.d.e.f.g.h.i` 9
  segments, a 129-char ID, a 49-char segment, `a__b`, `a_`, `Main`, `knob_117`, `x12_y40`, `harmonic.h2`, `at_80_40`,
  `decade1`) → `pattern`; `osc2` and `env_12_mode` pass; `scenarioHints: []` valid in snapshot and sidecar; a lower-case
  sidecar `plugin.classId` → `pattern`; an `adapter.parameters` entry without `title` → `required`.
- `midi-pattern-contract.test.mjs`: plan §7.1 row 2 (valid fixture; `controlChange`, `pitchBend` → `oneOf`; `noteOn`
  velocity 0, channel 16, note 128 → `oneOf` or `minimum` / `maximum` as Ajv reports, asserted exactly; `durationMs`
  600001 → `maximum`; `schemaVersion` 2 → `const`).
- `tests/unit/metadata-schemas.test.ts`: `the five schemas compile strict` (each `validate*Shape` of a valid fixture
  returns `[]`); `code points, not UTF-16 units` (64 emoji name valid, 65 refused with `maxLength`);
  `validateSidecarShape refuses knob_117, x12_y40 and Main as a parameter id, each with keyword pattern`;
  `the helper's minimalSnapshot() and fixtureSidecar() validate` (`tests/helpers/metadata-fixtures.ts`, T003: every G4
  consumer relies on them being schema-valid). (The `readSidecar` cases of plan §7.2 row 2 are T020's, correction 1.)
  If the helper's values break the schema this task writes, T010 corrects the helper's bodies (never its exported
  signatures, rule 7); `metadata-fixtures.ts` is in this task's file list for that reason and no other G3 task edits it.

**Implementation:** the four schemas exactly per plan 3.3 (draft 2020-12, `additionalProperties: false` on every
object, `$id`s as given, `$ref` to `urn:krate-demo:presentation:v1:common#/$defs/elementId` and `segmentId`
(`contracts/presentation/common.schema.json:5-9`), the strictRequired `then` idiom of `project.schema.json:70-73`,
each `if` restating its `type`; PD11 and PD12 bounds; the DS4 `$comment` in `plugin-metadata.schema.json`).
`schemas.ts` per plan 3.2: one lazily built `Ajv2020({ strict: true, allErrors: true })` (the idiom of
`src/project/schema.ts:14-28`), `addSchema` in the order common → midi-pattern → authoring view → snapshot → sidecar
(the authoring view `$ref`s the pattern schema's `$defs/event`; Ajv needs the referenced schema added first or
resolvable by `$id`), each loaded through `new URL('../../contracts/<dir>/<file>', import.meta.url)`; the four
`validate*Shape` functions compile `{ $ref: '<$id>' }` and map errors to `SchemaIssue`.
**Gate (ORCH):** `npm run test:contracts` green (placeholders gone), `npx vitest run tests/unit/metadata-schemas.test.ts`
green, typecheck, lint, `check:plugin-names` (the schemas name no plugin).

### T011 [P] — `project.schema.json`: the replay-map part form

**Files:** `apps/krate-demo/contracts/project/project.schema.json`,
`apps/krate-demo/contracts/project/project-contract.test.mjs`, new
`contracts/project/fixtures/valid/replay-map-part.json`, new `contracts/project/fixtures/invalid/replay-map-with-demo-sha.json`
and its row in `contracts/project/fixtures/invalid/index.json`.
**Proves:** SC-027, SC-023 (schema half), SC-014 (manifest half); FR-053, FR-057.

**Failing test first:** in `project-contract.test.mjs` add plan §7.1 row 3: the new valid fixture (a replay entry whose
inputs are `[segment-replay part, {kind: 'plugin-metadata', part: 'replay-map', fingerprint, snapshotSha256}, whole
plugin-build]`) validates; the demo-file form still validates (`fixtures/valid/full.json`); a `replay-map` form carrying
`demoFileSha256` is refused (keyword and path asserted from the run, `oneOf`); the schema's `schemaVersion` is
`{ const: 1 }`; neither the top-level nor the entry `properties` holds a `sidecar` or `host` member. Run red.
**Implementation:** `$defs.snapshotPartInput` exactly per plan PD7, added as a fourth branch of `input`'s `oneOf`
(`project.schema.json:53`). Nothing else changes.
**Gate (ORCH):** `npm run test:contracts` (project file green), typecheck, lint.

### T012 [P] — Host: `pluginInfo()` and `getParameterDisplay()`

**Files:** `apps/krate-demo/src/host/adapter.ts`; new `apps/krate-demo/tests/unit/host-plugin-info.test.ts`.
**Proves:** SC-018, SC-005 (gate: `getParameterDisplay`); FR-021.

**Failing test first:** `host-plugin-info.test.ts`, plan §7.2 row 1, with `fakeLauncher()`
(`tests/helpers/fake-host-process.ts:76`), a `plugin.load` handler scripted through `FakeHostCore.on`
(`fake-host-core.ts:149`) returning a distinct `classInfo`, a placeholder host exe file in a `useTempDir` directory
(`openHostSession` hashes it, `adapter.ts:665`) and a temp `.vst3` directory:
`pluginInfo returns the plugin.load result as sent` (deep equal to the scripted `classInfo`, `parameterCount`, `buses`);
`getParameterDisplay returns value and valueString` (scripted `param.get` reply `{ value: 0.25, valueString: '-12.0 dB' }`);
`getParameterDisplay of an unknown ID throws UnknownParameter and sends nothing` (no `param.get` in the fake's received
list after the call); `neither type has a VstParamId member` (`expectTypeOf`, plus
`expectTypeOf<HostAdapter['getParameterDisplay']>().parameter(0).toEqualTypeOf<string>()`). Red on the placeholders.
**Implementation:** plan 3.18: keep the `plugin.load` result in `#pluginInfo` in `open()` (`adapter.ts:214-220`);
`pluginInfo()` throws `Error('the session holds no plugin: it did not finish opening')` before that (as
`resetToKnownState`, `:274`); `getParameterDisplay` resolves through `#vstId` (`:397`) before any request and returns
`{ value, valueString }` of `param.get`. The protocol, `PluginControl` and the lock file do not change.
**Gate (ORCH):** the new file and `host-api-types.test.ts`, `host-adapter.test.ts` green; typecheck, lint.

### T013 [P] — `join.ts`: type, values, hidden, mapping

**Files:** `apps/krate-demo/src/metadata/join.ts`; new `apps/krate-demo/tests/unit/metadata-join.test.ts`.
**Proves:** DS2, SC-001 (gate), SC-002 (rule), SC-004 (gate); FR-023 to FR-026, FR-029.

**Failing test first:** plan §7.2 row `metadata-join.test.ts`, every case, with `dumpEntry()` (T003): the four types
(`stepCount 0` → continuous; `isList` → enumerated; `stepCount 1` → boolean; else discrete); `values[i].name ===
valueStrings[i]` and `normalizedValue` `toBeCloseTo(i / stepCount, 12)`; duplicate names give exactly one warning
`<id>: value name "<n>" appears <k> times`; enumerated with `valueStringsOmitted` → `MetadataError` `name_`
`enumeration_unnamed`; discrete with `stepCount 300` gets `needs: 'table'` and no `values` (PD11); hidden entries are
left out and listed in `hidden` with VST ID and title; a sidecar mapping a hidden ID → `hidden_parameter_mapped`; two
sidecar entries with one `vstId` → `duplicate_mapping` naming both semantic IDs; `isAutomatable === canAutomate`;
`name` defaults to the dump's `title`; read-only non-stepped → `needs: 'current'`; `normalizedRange` is `[0, 1]`.
**Implementation:** plan 3.6.
**Gate (ORCH):** the file green; typecheck, lint.

### T014 [P] — `drift.ts`

**Files:** `apps/krate-demo/src/metadata/drift.ts`; new `apps/krate-demo/tests/unit/metadata-drift.test.ts`.
**Proves:** FR-033, SC-008 (pure half).

**Failing test first:** one case per drift kind of plan 3.11 (`parameter_added` detail `ParamID <n> "<title>"`,
`parameter_removed`, `parameter_renamed`, `preset_added`, `preset_removed`), each through `driftFindings(sidecar, dump,
presetFiles)` with `PresetFile` objects built in the test; `hidden entries are never parameter_added`;
`findings sorted by kind, then VST ID or file`; `findings listed one per line and in data` (`formatDrift` output exact,
`<kind>: <detail>\n` per finding); `driftFindings never yields class_mismatch`.
**Implementation:** plan 3.11. The refusal (`MetadataError('drift', formatDrift(f), { findings: f })`) is raised by the
caller (T030); `drift.ts` exports the two pure functions.
**Gate (ORCH):** the file green; typecheck, lint.

### T015 [P] — `references.ts`

**Files:** `apps/krate-demo/src/metadata/references.ts`; new `apps/krate-demo/tests/unit/metadata-references.test.ts`.
**Proves:** FR-011, FR-032, SC-011.

**Failing test first:** one rejecting case per FR-032 rule (read FR-032 in `spec.md` §B for the exact list: every ID a
relation, `page`, `parameterIds`, `relatedPageIds`, `relatedFeatureIds`, `requiredParameterIds`,
`suggestedMidiPatternId` and `parentPageId` names must exist; a parameter's `page` must list it), each asserting
`name_ === 'unknown_reference'` (or the rule's name) and `data` `{ entry, field, id }` naming entry, field and ID;
`full fixture view accepted` (an `AuthoringView` built from `fixtureSidecar()` + `fixtureDump()` by hand in the test);
`parentPageId cycle` and `self-parent` → `page_cycle`; `page and preset sharing an ID → duplicate_id naming both`.
**Implementation:** plan 3.10.
**Gate (ORCH):** the file green; typecheck, lint.

### T016 [P] — `bundle-hash.ts` (DS4)

**Files:** `apps/krate-demo/src/metadata/bundle-hash.ts`; new `apps/krate-demo/tests/unit/metadata-bundle-hash.test.ts`.
**Proves:** DS4.

**Failing test first:** plan §7.2 row `metadata-bundle-hash.test.ts`, every case, the expected hash built in the test
from DS4's text (spec §DS4), never from `src`: directory listing hash equals a hand-built listing; ordinal UTF-8 order
(`B` before `a`, `é` after `z`); single-file bundle = file hash; a junction inside (`useTempDir().junction`,
`temp-dir.ts:84-91`) → `bundle_link_refused` naming the path; the bundle path with the other drive-letter case → same
value; the 8.3 short path (via `execFileSync('cmd.exe', ['/d', '/s', '/c', 'for %I in ("<dir>") do @echo %~sI'],
{ windowsVerbatimArguments: true })`, under a parent named `long bundle parent`; when 8.3 names are disabled the case
asserts long === short and its name says so) → same value; a junction ABOVE the bundle → same value.
**Implementation:** plan 3.9, `isInside` from `src/project/paths.ts`.
**Gate (ORCH):** the file green; typecheck, lint.

### T017 [P] — `presets.ts` (DS7, FR-030)

**Files:** `apps/krate-demo/src/metadata/presets.ts`; new `apps/krate-demo/tests/unit/metadata-presets.test.ts`.
**Proves:** DS7, FR-030, SC-006 (gate).

**Failing test first:** plan §7.2 row `metadata-presets.test.ts` without the three `readSidecar` cases (correction 1),
preset files built with `presetBytes()` in a `useTempDir` tree: header fields read (class ID, version, offset);
a 47-byte file → `readPresetHeader` `null` and `joinPresets` → `preset_unreadable`; offset < 48 or ≥ size → `null`;
other class → `foreign_preset`; root missing → `preset_root_missing` naming the path; root with only `.gitkeep` → `[]`;
name (stem) and category (first segment, `""` at the root) from the tree; adapter path absolute with the file's SHA-256;
a link inside the root is skipped; two sidecar presets naming one file → `duplicate_preset_file` naming both IDs and
the file.
**Implementation:** plan 3.7.
**Gate (ORCH):** the file green; typecheck, lint.

### T018 [P] — Lane scripts: `lane-common.mjs`, lane P6, lane U6

**Files:** new `specs/krate-demo-phase6/evidence/{lane-common.mjs,lane-p6-profundum.mjs,lane-u6-review.mjs}`.
**Proves:** the scripts behind SC-001 to SC-006, SC-008, SC-009, SC-012, SC-013, SC-017, SC-021, SC-024 to SC-026 on
Profundum (plan §10). **Deferred to the main loop at close: run `node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs`,
then the user runs lane U6.**

No gate test (lane scripts; plan §10). Write:
- `lane-common.mjs`: re-exports `busyMachine`, `requireTool`, `REPO_ROOT`, `PHASE_TREE`, `sha256File`, `writeJson`,
  `headCommit`, `listing`, `compareListings`, `checkInstallsOff` from `../../krate-demo-phase5/evidence/lane-common.mjs`
  (exports at `:13-16`, `:28-40`, `:64-79`); defines `RECORDS_DIR = 'specs/krate-demo-phase6/evidence/records'` and its
  own `phaseBase()` reading `## Phase base:` from `records/start.md` (same regex as Phase 5's `:48-53`).
- `lane-p6-profundum.mjs`: plan §10 row P6, verbatim steps 1 to 5 and the preconditions (exit 2 naming the reason before
  anything is launched or written; reads no stdin). The DS4 recomputation is written in the script with `node:crypto`
  and `node:fs` and imports nothing from `apps/krate-demo/src`. It writes the record files plan §10 lists under
  `records/lane-p6/` and prints the last line `lane-p6-profundum: PASS <n>/<n> checks (build clean, metadata-profundum green, bundle hash independent, listings identical)`
  or `FAIL`. The configure command, when the cache is missing, is plan PD1's verbatim.
- `lane-u6-review.mjs`: plan §10 row U6: refuses (exit 2, "run lane P6 first") unless `records/lane-p6/result.json`
  passed and names the current SHA-256 of `plugins/profundum/demo/metadata.json`; writes `records/lane-u6/judgement.md`
  (the SHA-256 and one section per part: parameters, pages, features, presets, hints, each `Verdict: ` empty); with
  `--check`, exits 0 only when every verdict is `accepted` and the recorded SHA-256 equals the committed file's
  (`git show HEAD:plugins/profundum/demo/metadata.json` hashed).
**Self-check:** `node --check` on all three; `node specs/krate-demo-phase6/evidence/lane-u6-review.mjs --check` exits 2
with the "run lane P6 first" reason (no record yet). Never run lane P6.

---

## G4 — Readers, views and the project part [P]

### T020 [P] — `sidecar.ts` and the fixture sidecar

**Files:** `apps/krate-demo/src/metadata/sidecar.ts`; new `apps/krate-demo/tests/unit/metadata-sidecar.test.ts`;
new `apps/krate-demo/tests/fixtures/metadata/fixture-sidecar.json`, new
`apps/krate-demo/tests/fixtures/metadata/fixture-presets/.gitkeep` (empty file).
**Proves:** FR-009, FR-056, FR-063, SC-010 (sidecar), SC-013 (content hash), §6 (preset root containment).

**Failing test first** (`metadata-sidecar.test.ts`; plan §7.2 row 2's `readSidecar` cases and row 5's three
`presetRoot` cases, correction 1):
- `readSidecar of a schemaVersion 2 sidecar throws schema_version, message holding 2 and 1, before any schema issue`
  (the file also breaks the schema; `data` holds no issues);
- `readSidecar of a version 1 sidecar with a schema issue throws sidecar_invalid listing it`;
- `readSidecar of a non-JSON file throws sidecar_invalid`;
- `reordered top-level arrays give the same sha256, one changed description a different one`;
- `presetRoot ../../outside → preset_root_outside naming the resolved path` (sidecar at `<tmp>/p/demo/metadata.json`);
- `presetRoot reaching out through a junction inside the plugin directory → preset_root_outside`;
- `presetRoot ../resources/presets inside the plugin directory accepted` (absolute `presetRoot` returned);
- `the committed fixture sidecar reads` (`tests/fixtures/metadata/fixture-sidecar.json`: version 1, two parameters
  vstId 0 and 1, `presetRoot` resolving to `fixture-presets`, which exists and holds only `.gitkeep`).
**Implementation:** plan 3.5. The fixture sidecar per plan 3.21 (FR-063): `plugin { id: "fixture", classId:
"E6E4FE57C136AA06A827A45704697E0B" }`, `presetRoot: "fixture-presets"`, `output.gain` (vstId 0, title `Gain`) and
`output.bypass` (vstId 1, title `Bypass`) from `fixture_controller.cpp:234-237`, one page, one feature, no preset, no
hint, an anchor on every description-bearing entry. Note the plugin directory of this sidecar is `tests/fixtures/`
(plan 3.5), so `fixture-presets` resolves inside it.
**Gate (ORCH):** the file green; typecheck, lint; `check:plugin-names` (the fixture is under `tests/`, skipped).

### T021 [P] — `patterns.ts` and the pattern library

**Files:** `apps/krate-demo/src/metadata/patterns.ts`; new `apps/krate-demo/patterns/{pattern.single_low_note,pattern.repeated_low_notes,pattern.low_octave_walk}.json`;
new `apps/krate-demo/tests/unit/metadata-patterns.test.ts`.
**Proves:** DS11, FR-031, FR-061, SC-012 (loader and repo patterns), SC-010 (pattern).

**Failing test first:** plan §7.2 row `metadata-patterns.test.ts`: `every repo pattern validates and expands`
(`loadPatterns(DEFAULT_PATTERN_DIR)` returns exactly the three IDs, `sources` with 64-hex SHA-256s); temp-dir cases for
an unclosed `noteOn`, a re-started sounding note, decreasing times, an event after `durationMs`, a `pitchBend` event, a
file named unlike its ID (`pattern_file_name`), `schemaVersion 2` naming 2 and 1 (`schema_version`); each asserts
`name_` and that the message names the file, the event index and the rule.
**Implementation:** plan 3.8 (`expandMidi([{ kind: 'sequence', events }], { sampleRate: 48000 })`,
`src/host/midi.ts`; any throw rethrown as `pattern_invalid`). The three files per plan 3.21: note 36 held 4 s in 5 s;
eight 250 ms notes on 36 on a 500 ms grid (`durationMs` 4000); 36, 48, 43, 41 as 500 ms quarter notes at 120 BPM, each
`noteOff` before the next `noteOn` (`durationMs` 2000). Channel 0, velocity 100, `schemaVersion` 1, names and
descriptions plugin-neutral.
**Gate (ORCH):** the file green; typecheck, lint; `check:plugin-names` (scans `patterns/`).

### T022 [P] — `snapshot.ts`

**Files:** `apps/krate-demo/src/metadata/snapshot.ts`; new `apps/krate-demo/tests/unit/metadata-snapshot.test.ts`.
**Proves:** FR-034, FR-050, FR-052 (reader), FR-056, SC-010 (snapshot).

**Failing test first:** plan §7.2 row `metadata-snapshot.test.ts` without the `readOldSnapshot` case (T024's):
`readSnapshot of a schemaVersion 2 file throws schema_version naming 2 and 1, before the schema`; `... schema-invalid
version 1 file throws snapshot_invalid listing every issue with keyword and instance path`; `... non-JSON file throws
snapshot_invalid`; `serializeSnapshot round-trips through readSnapshot`; plus `buildSnapshot orders parameters by vstId
and pages, features, presets, hints and patterns by id, keeps list members in order, sets schemaVersion 1 and
generatedBy from thisTool()`; `serializeSnapshot is canonicalJson + "\n"`.
**Implementation:** plan 3.15 (`canonicalJson` from `src/project/canonical.ts`; `thisTool` from
`src/project/manifest.ts`; ordinal `<` compare, never `localeCompare`).
**Gate (ORCH):** the file green; typecheck, lint.

### T023 [P] — `views.ts`

**Files:** `apps/krate-demo/src/metadata/views.ts`; new `apps/krate-demo/tests/unit/metadata-views.test.ts`.
**Proves:** FR-002, FR-037, SC-003 (types and view), SC-017 (types and fake-host check).

**Failing test first:** plan §7.2 row `metadata-views.test.ts`: `authoringView validates on its own` (returns
`snapshot.authoring` of `minimalSnapshot()`; a snapshot whose `authoring` was corrupted → `snapshot_invalid`);
`adapterMaps typecheck as HostSessionOptions maps` (`expectTypeOf<ReturnType<typeof adapterMaps>['parameterMap']>().toEqualTypeOf<HostSessionOptions['parameterMap']>()`
or `toExtend` when the option is optional — assert the form that holds without widening); the maps fed to a fake-host
`openHostSession` whose `plugin.listParameters` reply holds the mapped IDs open without `ParameterMapMismatch` (FR-102);
`exported authoring types have no vstId, index (outside ParameterValue) or path` (`expectTypeOf` per type of plan 3.4:
`DemoParameter`, `DemoPage`, `DemoFeature`, `DemoPreset`, `DemoScenarioHint`, `DemoPattern`, `AuthoringView`).
**Implementation:** plan 3.13 (brand through `VstParamId`, `src/host/types.ts:11`; `title` never passed to the map).
**Gate (ORCH):** the file green; typecheck, lint.

### T024 [P] — `diff.ts`: the change report

**Files:** `apps/krate-demo/src/metadata/diff.ts`; new `apps/krate-demo/tests/unit/metadata-diff.test.ts`.
**Proves:** FR-038, SC-009 (table).

**Failing test first:** plan §7.2 row `metadata-diff.test.ts`, every case, from `snapshotPair()`: one case per FR-038
line kind (each `changed` member of plan 3.14's list, `added`, `removed`, `renamed`); `version and bundle lines`
(`plugin version: <a> -> <b>`, `bundle: <a> -> <b>`); `no change` (`formatChanges([]) === 'no change\n'`); old
snapshot version 2 → exactly `schema: old snapshot version 2, this build reads 1; not compared`; not JSON / schema-invalid
→ one `schema: old snapshot <reason>; not compared` line, no throw; the title pair (only `adapter.parameters[].title`
differs) → exactly one `renamed` line naming `title` and both values; a semantic-ID change → one `renamed` line; plus
`readOldSnapshot returns not JSON / version 2 / schema-invalid reasons and never throws` (moved from plan row
`metadata-snapshot.test.ts`, correction 2).
**Implementation:** plan 3.14; `readOldSnapshot` checks UTF-8 + `JSON.parse`, then `schemaVersion === 1`, then
`validateSnapshotShape` (`schemas.ts`), with the three reason strings of 3.14 (correction 2).
**Gate (ORCH):** the file green; typecheck, lint.

### T025 [P] — `display.ts`: the sampling session's tables

**Files:** `apps/krate-demo/src/metadata/display.ts`; new `apps/krate-demo/tests/unit/metadata-display.test.ts`.
**Proves:** DS3, FR-027, FR-028, SC-005 (gate).

**Failing test first:** plan §7.2 row `metadata-display.test.ts`, every case, through a fake-host `openHostSession`
(T012's methods are in place from G3) with `param.get` scripted per value and a `state.apply` handler that mutates the
fake's next `plugin.listParameters` reply: `table equals the scripted display strings` (11 points at `TABLE_POINTS`
plus `default`); `a plugin.restart during a parameter's points causes exactly one reset` (count `state.apply` in the
fake's received list); `a plugin.restart sent during the reset itself causes none`; `fround restore passes (D1 within
1e-6, final within 1e-9 of D1)`; `restore off by 1e-3 fails baseline_not_restored naming the parameter and D0`;
`final dump differing fails baseline_not_restored`; `read-only gets {kind: current}, no param.set sent` (the read-only
parameter is never passed to `sampleDisplayTables`; the case asserts the caller rule through `needs === 'current'` and
that no `param.set` for its ID is in the received list after a sampling run that includes the other parameters).
**Implementation:** plan 3.12, exactly its algorithm and bars.
**Gate (ORCH):** the file green; typecheck, lint.

### T026 [P] — Project: the `replay-map` part, the snapshot record check

**Files:** `apps/krate-demo/src/project/{kinds.ts,parts.ts,staleness.ts,status.ts,record.ts,trace.ts,manifest.ts,errors.ts}`;
`apps/krate-demo/tests/helpers/fixture-project.ts`; the Phase 4 tests
`apps/krate-demo/tests/unit/{staleness,rules-table,record,manifest,manifest-io,trace,trace-walk,evaluate,regenerate,parts}.test.ts`;
new `apps/krate-demo/tests/unit/metadata-record.test.ts`.
**Proves:** SC-014, SC-027 (vitest), SC-010 (record); FR-052 to FR-054, FR-056; closes Phase 4 FR-099.

**Failing tests first:**
- `staleness.test.ts`: case 4 (`:305-313`) becomes plan §7.2 "Phase 4 tests that change" (a), (b), (c): (a) a
  description change leaves every replay entry `current` and makes `validation-report` `stale`; (b) a parameter-map
  change, a preset hash change and a pattern event change each make `execution-log`, `screen-recording` and
  `plugin-audio` stale with the literal reason `plugin-metadata part replay-map changed`; (c) a `schemaVersion` 2
  snapshot with unchanged `adapter` and `patterns` → `plugin-metadata part replay-map version 2, reads 1`, and recording
  one is refused `E_PART_UNUSABLE`. The Phase 4 demo-file reasons (`part segment-replay:<id> changed`, `:157`) stay.
- `rules-table.test.ts` (`:120-128`): the new `REPLAY_INPUTS` (`[part segment-replay, part replay-map, whole
  plugin-build]`) and no row has a `narrowedBy` member.
- `parts.test.ts`: `snapshotPartFingerprint` `absent`, `unreadable`, `version 2`, `version "1"`, `version absent`, and
  the hash of `canonicalJson(pick(top, ['adapter', 'patterns']))`.
- `manifest.test.ts`, `manifest-io.test.ts`: round-trip and normalize the PD7 form (member order kind, part,
  fingerprint, snapshotSha256).
- `trace.test.ts`, `trace-walk.test.ts` (`:74-92`): replay inputs are the three; the `replay-map` node carries
  `snapshotSha256`.
- `record.test.ts` (`:164-165`, `:309`), `evaluate.test.ts`, `regenerate.test.ts`: snapshot bytes written through the
  helper (`minimalSnapshot()`), never `{"snapshot":"..."}` literals.
- `metadata-record.test.ts`: plan §7.2 row (`recording a plugin-metadata file of version 2 names 2 and 1`
  (`E_PLUGIN_METADATA_VERSION`); `build.bundleSha256 differing from plugin-build is refused E_PLUGIN_METADATA_STAMP
  naming bundleSha256`; `not JSON → E_PLUGIN_METADATA_INVALID`; `formatVersion is 1`).
Run red.
**Implementation:** plan PD4 to PD8 and 3.19 exactly: `PartName` gains `'replay-map'`, `PART_SOURCES`, `narrowedBy`
removed from `KindRule` and every row (`kinds.ts:23`), `REPLAY_INPUTS` (`:31`); `snapshotPartFingerprint` in
`parts.ts`; `EvaluationContext.snapshot`; `partProblem` reads `PART_SOURCES`; the record-time refusal pattern of
`record.ts:172` becomes `/^(?:plugin-metadata )?part \S+ (?:absent|unreadable|version \S+, reads 1)$/`; `inputRecords`
writes the PD7 form; `checkPluginMetadata` at `record.ts:262` (validating with `validateSnapshotShape` from
`src/metadata/schemas.ts`, which imports nothing from `src/project`); `status.ts`'s `evaluationContext` reads the
snapshot; `trace.ts` `inputNode`; `manifest.ts` `InputRecord` third form and `normalizeInput`; the three error codes in
`errors.ts:3-11`. `fixture-project.ts`'s `defaultBytes` (`:133`) writes `serializeSnapshot`-shaped bytes of
`minimalSnapshot({ build: <the fixture's plugin-build.json values> })` (write the canonical JSON directly with
`canonicalJson` from `src/project/canonical.ts`; do not import `snapshot.ts`, which T022 owns in this group).
**Gate (ORCH):** the whole vitest suite green (every Phase 4 test, rewritten or not), `test:contracts`, typecheck, lint.

---

## G5 — Generator, Profundum sidecar, opt-in files [P]

### T030 [P] — `generate.ts`: the two-session generator

**Files:** `apps/krate-demo/src/metadata/generate.ts`; new `apps/krate-demo/tests/unit/metadata-generate.test.ts`.
**Proves:** FR-020, FR-022, FR-034, FR-036, FR-039, SC-005 (gate), SC-007 (vitest), SC-008 (class mismatch), SC-013
(vitest), SC-016 (shutdown per outcome), SC-017 (gate).

**Failing test first:** plan §7.2 row `metadata-generate.test.ts`, every case, with `fakeLauncher()` and a sidecar,
pattern dir and preset tree written in a `useTempDir` tree: two sessions in order (dump with an empty map, sampling with
the adapter map, 0 missing IDs; `fakeLauncher().spawns` count and order); no table needed → one session; sidecar vstId
absent → `parameter_removed`, one session; sampling dump differs → `dump_unstable`; `class_mismatch names both`
(step 3); `plugin.load answered class_not_found` (`replyError(id, <code>, 'class_not_found', ...)`,
`fake-host-core.ts:158`) → `class_mismatch` naming the sidecar class ID and the host's class list, `data.findings` one
`class_mismatch`, no sampling session (step 2); no hints still writes a snapshot; two generations byte-identical
(`serializeSnapshot`); reordered sidecar arrays give the same bytes (whole snapshot, `sources.sidecarSha256` included);
the snapshot's `build` equals the returned `build`; shutdown received and each fake process exited after
`dump_unstable`, `baseline_not_restored`, a drift refusal, a step-3 `class_mismatch`; a crash during sampling (the fake
exits mid `getParameterDisplay`) → `host_crashed` and nothing written outside `workDir`; the report's lines (plan 3.16
step 10) for a dump with a hidden entry (`hidden, left out: ParamID <n> "<title>"`).
**Implementation:** plan 3.16, steps 1 to 10 and the shutdown rule (each session body in `try` / `finally { await
shutdown() }`, first error wins).
**Gate (ORCH):** the file green; the whole vitest suite; typecheck, lint, `check:no-ai`.

### T031 [P] — The Profundum sidecar (plan §13 decision 3 ruled: 62)

**Files:** new `plugins/profundum/demo/metadata.json`; new `apps/krate-demo/tests/fixtures/metadata/profundum-ab-parameters.json`;
new `apps/krate-demo/tests/unit/metadata-profundum-sidecar.test.ts`.
**Proves:** SC-006, SC-012, SC-024, SC-025, SC-026 (gate halves on the file alone); FR-060, FR-064 to FR-066.

**Step 0, the stop.** Read `specs/krate-demo-phase6/spec.md` "Clarifications" and `specs/Krate-demo-roadmap.md`
"## Decisions" for a ruling on plan §13 decision 3 (the Profundum A / B count, 60 or 62). No ruling recorded: return
**blocked** "awaiting the user's ruling on plan §13 decision 3 (SC-025: 60 per the manual, 62 per
`sound_param_table.h:65`)", having written nothing. With a ruling, follow it; the text below is the plan's
recommendation (62).

**Failing test first:** `metadata-profundum-sidecar.test.ts`, plan §7.2 row, every case, reading the sidecar through
`readSidecar` (T020) and the patterns through `loadPatterns(DEFAULT_PATTERN_DIR)` (T021); no build:
validates against the sidecar schema; 73 presets, each with a non-empty `description` and at least one `useCases`
entry, files exactly the 73 `.vstpreset` files below `plugins/profundum/resources/presets/` with category counts
Animated 9, Driven 15, Harmonic 10, Kicks 11, Plucked 8, Resonant 8, Sub 12; 91 parameters, none with vstId 4..7, their
vstIds the 95 of `apps/krate-demo/host/tests/data/profundum-parameter-ids.json` less 4..7; every description-bearing
entry has a DS14 anchor; Core Body has page `page.sections` and is listed by `page.main` and `page.sections`; Morph Mod
Amount listed by `page.main` and `page.modulation`; Note Portamento has no page and is listed by `page.sections` only, Voice Mode by no page (lane U6 ruling); the three tabs
have `parentPageId: "page.advanced"`; the per-endpoint parameters (descriptions starting `Per endpoint:`) equal the
oracle set and each relates Edit Target (`morph.edit_target`, vstId 1001); the oracle file holds 62 distinct numbers;
the Bass Morph feature relates Edit Target; Edit Target's description states it changes which endpoint the sound
parameters show and write and never the sound (`MANUAL.md:218-219`); every `suggestedMidiPatternId` names a repo pattern.
**Implementation:**
- The oracle per plan PD15: the `.id` of every row of the nine `SoundParamRow` packs `kSoundRows` concatenates
  (`sound_param_table.h:65-67`), resolved to numbers through `plugins/profundum/src/plugin_ids.h`; a `$comment` citing
  those lines and naming each pack with its row count (1 + 11 + 7 + 11 + 2 + 3 + 2 + 10 + 15). Read the packs; never
  derive the oracle from the manual.
- The sidecar per plan 3.21, PD13 (identifier scheme), PD15 (`Per endpoint:` marker), FR-060, FR-064 to FR-066:
  titles copied from the registration code in `plugins/profundum/src/parameters/*.h` (read only); prose drafted only
  from `plugins/profundum/MANUAL.md`, each entry with the anchor of the section it rests on (FR-066, Q7); presets with
  `description` from the Factory Library row's comment (`MANUAL.md:521-643`), `tags` from category and comment,
  `useCases[0]` the capability the comment names first; `presetRoot: "../resources/presets"`; class ID
  `94C64960F7E844BEB439A0F395AF84C9` (`plugin_ids.h:107`); hints naming only the three repo patterns.
- No other file under `plugins/` changes (FR-062), even where the manual's count is stale.
**Gate (ORCH):** the file green; typecheck, lint. **NATIVE:** "no C++ target in reach" plus the plugin lints (the path
is under `plugins/`). **Deferred to the main loop at close:** lane P6 proves the live halves; lane U6 (the user) reviews
the prose (SC-021).

### T032 [P] — Opt-in real-host files

**Files:** new `apps/krate-demo/tests/host-real/{metadata-fixture.test.ts,metadata-profundum.test.ts}`.
**Proves (when run):** FR-071, FR-072; the native halves of SC-008, SC-013, SC-017 (fixture) and the Profundum halves of
SC-001 to SC-006, SC-008, SC-009, SC-012, SC-013, SC-017, SC-024 to SC-026.

No gate run: `vitest.config.ts` never collects `tests/host-real/` (plan PD17 of Phase 5); these files are typechecked
and linted by the ORCH lane only. Write them to plan §7.3 exactly, including "Planted copies keep a valid preset root"
(the fixture plant under `<tmp>/plant/metadata/` beside an empty `fixture-presets/`; the Profundum plant under
`<tmp>/plant/demo/` with `fs.cpSync` of the 73 presets into `<tmp>/plant/resources/presets/`), each plant asserting
`name_ === 'drift'`, one `parameter_added` finding with the removed entry's VST ID and title, and no
`preset_root_missing`. Each file calls `requireRealHostEnv([...])` (`real-host-env.ts:13`) at its top:
`['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_FIXTURE_VST3']` and `['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_PROFUNDUM_VST3']`.
Projects are created with `createProject` under `useRealHostTempDir()`; the Profundum file writes evidence only when
`KRATE_DEMO_METADATA_EVIDENCE_DIR` is set (PD17). The Profundum file's SC-009 regeneration calls `metadataCommand([...],
io)` in-process twice with no `deps` (FR-072). The fixture's class-mismatch plant uses Profundum's class ID
`94C64960F7E844BEB439A0F395AF84C9` as a string in the test (test data, not `src/`).
**Gate (ORCH):** typecheck and lint green (the files compile against the frozen signatures of T002). **Run:** the
fixture file by T052; the Profundum file by lane P6 and CI.

---

## G6 — The command (sequential)

### T040 — `krate-demo metadata`: usage, dispatch, help, `metadataCommand`

**Files:** `apps/krate-demo/src/cli/{metadata.ts,usage.ts,run.ts,help.ts}`; new
`apps/krate-demo/tests/unit/{metadata-command.test.ts,metadata-cli.test.ts}`.
**Proves:** FR-033 (through the command), FR-039, FR-051, FR-055, FR-057, SC-008 (vitest), SC-009 (command), SC-015,
SC-016, SC-023.

**Failing tests first:** plan §7.2 rows `metadata-command.test.ts` and `metadata-cli.test.ts`, every case:
- `metadata-command.test.ts` (in-process `metadataCommand(args, io, { launcher, clock })`, a capturing `CliIo`, a
  project from `createProject` in a `useTempDir` tree with a stub bundle): success exits 0, records `plugin-build` then
  `plugin-metadata`, prints the counts and `work directory: <path>`; the hidden list line; the work directory under
  `os.tmpdir()`, not under the repo root, holding `dump/` and `sampling/` records; `git status --porcelain -- apps/krate-demo plugins`
  equal before and after (via `execFileSync('git', ...)` in the test); regeneration prints the plugin-version line and one
  line per changed member naming the semantic ID, nothing else; the manifest entries' `sha256` equal the new files';
  `no change` with both files byte-identical; old snapshot not JSON / schema-invalid → one `schema: old snapshot ...;
  not compared` line, exit 0, new snapshot written; drift table over the six kinds (class mismatch through a
  `class_not_found` reply), each exit 1 naming `drift` or `class_mismatch` and the kind on stderr, project listing, file
  SHA-256s and `project.json` bytes unchanged; crash / hang (fake timers through `clock`) / invalid sidecar leave an
  existing snapshot, build file and manifest byte-identical; a rename fault after the first write (`ProjectOptions.fsOps`
  seam) leaves files reported `modified`; every work directory a case printed is removed in `afterEach`.
- `metadata-cli.test.ts` (`runCliChild`, `tests/helpers/cli.ts:47`): `metadata` without `--host`, without `--sidecar`,
  with an extra positional, with an unknown option → exit 2 naming the problem; a second run without `--sidecar` is a
  usage error; `--help` lists `metadata` (decision 2); the seven stubs still exit 3 with their lines; `init` usage text
  and arguments unchanged; `init's manifest bytes equal Phase 4's`: this one case calls `createProject` in-process
  (not `runCliChild`, which cannot fix the clock) exactly as T001's capture script did (stub roots, stub bundle,
  `now: () => new Date('2026-01-01T00:00:00.000Z')`), and byte-compares `project.json` with
  `tests/fixtures/metadata/init-manifest.phase4.json` after filling `<MODULE>` / `<VERSION>` with the JSON-escaped
  values.
Run red.
**Implementation:** plan 3.20 exactly: `METADATA_USAGE`, `CommandName` / `ParsedCommand` / `parseCommand` with
`parseArgs({ strict: true, options: { host: { type: 'string' }, sidecar: { type: 'string' } } })`; `run.ts` dispatches
`metadata` to `metadataCommand` before the generic branch; `help.ts` gains the one line after `init`; `metadataCommand`
follows PD9's write order (everything that can refuse in memory first, old snapshot read through `readOldSnapshot`
before any write, two `.tmp` files, rename `plugin-build.json` then `plugin-metadata.json`, record `plugin-build` then
`plugin-metadata`); exit codes 0 / 1 / 2; the work directory is never removed by the command.
**Gate (ORCH):** the whole vitest suite, `test:contracts`, typecheck, lint, `check:no-ai`, `check:plugin-names`.

---

## G7 — Integration (sequential)

### T050 — CI workflow and the commit-gate mirror (written, NOT pushed)

**Files:** `.github/workflows/demo-ci.yml`, `tools/hooks/guard-ci-gates.js`.
**Proves:** SC-020 (globs), SC-022 structure (PENDING-CI); FR-073.

No vitest test of its own: `tests/unit/contract-globs.test.ts:49-55` already proves each `test:contracts` glob names a
file, and `tools/lint-gate-mirrors-ci.js` proves the mirror. Edits, plan §8.3 and §8.4:
- `orchestrator-windows` "contract tests" (`demo-ci.yml:106-121`): the `node --test` line (`:110`) gains
  `"contracts/plugin-metadata/*.test.mjs" "contracts/midi-pattern/*.test.mjs"`; the `what` text names "project,
  host-protocol, host-session, plugin-metadata and midi-pattern schema fixtures"; the count logic is unchanged.
- `native-windows` "Build native targets" (`:272-281`): the `--target` list (`:276`) gains `Profundum` (the tree is
  configured installs-OFF at `:270`); two steps after "host real" (`:353-364`), in its form: "metadata fixture"
  (`npm run test:host -- tests/host-real/metadata-fixture.test.ts`, `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_FIXTURE_VST3`
  as at `:357-358`) and "metadata profundum" (`... metadata-profundum.test.ts`, `KRATE_DEMO_HOST_EXE` and
  `KRATE_DEMO_PROFUNDUM_VST3: ${{ github.workspace }}/build/VST3/Release/Profundum.vst3`), each with a `::notice` on
  success and `::error` + `exit 1` on failure.
- `tools/hooks/guard-ci-gates.js` (`:124-126`): the `demo-ci.yml` entry with `cwd: 'apps/krate-demo'` gains the two
  globs in its `args`.
**Gate (TOOLING):** `node --check tools/hooks/guard-ci-gates.js`; `npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`;
`node tools/lint-gate-mirrors-ci.js`; `node tools/lint-serial-test-runs.js`; `node tools/lint-test-scope.js`;
`node tools/lint-tidy-scope.js`. **ORCH:** `contract-globs.test.ts` green. **Never push; CI is lane CI (the user).**

### T051 — `lanes.md` and the PENDING-CI list

**Files:** new `specs/krate-demo-phase6/evidence/lanes.md`.
**Proves:** the lane register (spec "Lanes", plan §10); SC-019's recorded base.

Write in the form of `specs/krate-demo-phase5/evidence/lanes.md` (header bullets, then one table per lane with the
rows SC / Why a lane / What the runner does first / Exact command / What it runs / Record / Pass / Status):
- Header: Windows only; sources (spec "Lanes" `spec.md:797-826`, plan §10); **Phase base** copied from
  `records/start.md` (T001) with its commit subject, stated as the `<base>` of SC-019's two commands
  (`git diff --name-only <base>..HEAD -- plugins/` and `git ls-files --others --exclude-standard -- plugins/`); order P6,
  U6, CI; scripts read no stdin and exit 2 naming a failed precondition.
- **Lane P6** (main loop, unattended, alone): SC-001, SC-002, SC-003, SC-004, SC-005, SC-006, SC-008, SC-009, SC-012,
  SC-013, SC-017, SC-024, SC-025, SC-026 on Profundum. First: nothing else running; the phase tree installs-OFF (the user
  unloads nothing: nothing is installed). Command `node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs`. Runs and
  record: plan §10 row P6. Pass: its last line. Status `pending: lane P6`.
- **Lane U6** (the user): SC-021, SC-026 (review half). First: lane P6 passed for the current sidecar SHA-256. The user
  reads `plugins/profundum/demo/metadata.json` beside `plugins/profundum/MANUAL.md`, fills each `Verdict:` in
  `records/lane-u6/judgement.md` written by `node specs/krate-demo-phase6/evidence/lane-u6-review.mjs`; corrections go
  into the sidecar and lane P6 runs again; `node specs/krate-demo-phase6/evidence/lane-u6-review.mjs --check` is the
  pass. Status `pending: lane U6`.
- **Lane CI** (the user): SC-022; the user opens the roadmap-wide pull request into `main`; record: job log lines quoted
  in `specs/krate-demo-phase6/compliance.md`. Status `pending: CI`.
- **PENDING-CI** section, one row per SC only the Windows CI run proves, with its job: SC-022 (`orchestrator-windows`:
  the plugin-metadata and midi-pattern contract globs counted, vitest none skipped; `native-windows`: "metadata
  fixture" and "metadata profundum" green), and the CI halves the plan's SC map gives (plan §7.5): SC-003, SC-005,
  SC-006, SC-012, SC-024 to SC-026 (`native-windows` and `orchestrator-windows`); SC-001, SC-002, SC-004, SC-008,
  SC-009, SC-013, SC-017 (`native-windows`); SC-007, SC-010, SC-011, SC-014, SC-015, SC-016, SC-018, SC-019 (the two
  checks), SC-020, SC-023, SC-027 (`orchestrator-windows`).
- **Not needed** line: pluginval, `tools/gen-screenshots.js`, the CPU lane, a window or recording, voice files, an
  authoring trial (spec `:825-826`).
**Self-check:** every SC id named in the file exists in `spec.md`; every script path exists.

### T052 — Closing: the opt-in fixture run (alone), repo lints, SC-019 working-tree check

**Files:** new `specs/krate-demo-phase6/evidence/records/native/{metadata-fixture.md,build.log}`,
new `specs/krate-demo-phase6/evidence/records/closing.md`.
**Proves:** SC-008, SC-013, SC-017 (fixture halves, FR-071), SC-019 (part 2 and the working-tree signal of part 1).

No new test. In order, one heavy job at a time, nothing else running:
1. **Phase tree (plan PD1).** If `build/krate-demo-probes/CMakeCache.txt` is missing, configure with plan PD1's command
   verbatim (logged to `F:/tmp/gate/krate-demo-phase6/native/configure.log`). Then confirm
   `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` and `VSTWORK_INSTALL_PRESETS:BOOL=OFF` (Phase 5's `checkInstallsOff`,
   `specs/krate-demo-phase5/evidence/lane-common.mjs:79`). Not OFF: STOP AND SURFACE; never build.
2. `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host KrateDemoFixture -- -m:2 /nr:false`
   to `F:/tmp/gate/krate-demo-phase6/native/build.log` (detached; waits of at most 270 s, reading only the last line),
   then `node tools/check-build-warnings.js <log>` (exit 0). Never `Profundum`.
3. From `apps/krate-demo`: `npm run test:host -- tests/host-real/metadata-fixture.test.ts` with
   `KRATE_DEMO_HOST_EXE=<repo>/build/krate-demo-probes/bin/Release/krate_demo_host.exe` and
   `KRATE_DEMO_FIXTURE_VST3=<repo>/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3`. A red is fixed in the
   owning task's files (rule 7 applies) and re-run once.
4. Record `records/native/metadata-fixture.md`: the commands, the vitest summary lines, HEAD, the SHA-256 of both
   binaries; copy the build log.
5. Repo lints from the repo root, each quoted by its last line: `node tools/lint-serial-test-runs.js`,
   `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`, `node tools/lint-odr.js` (no C++ changed; quoted
   for the record), and, because a `plugins/` path changed: `node tools/lint-plugin-editor-baseline.js`,
   `node tools/lint-plugin-state-paths.js`, `node tools/lint-audio-thread-allocations.js`,
   `node tools/lint-process-allocation-probe.js`, `node tools/lint-block-rate-probe.js`,
   `node tools/lint-option-menu-popup.js`. From `apps/krate-demo`: `npm run check:no-ai`, `npm run check:plugin-names`
   (SC-019 part 2).
6. SC-019 working-tree signal (correction 7): `git status --porcelain=v1 --untracked-files=all -- plugins/` must print
   only `?? plugins/profundum/demo/` (or the file). Quote it in `closing.md` with the note that the comply step runs the
   spec's two `<base>..HEAD` commands after the main loop commits.
7. `closing.md`: every command above with its last line, and the main-loop hand-off: "deferred to the main loop at
   close: run `node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs`; then lane U6 (the user); then lane CI (the
   user)."
**Gate:** the workflow's gate after G7 runs its lanes as usual (ORCH, TOOLING for T050's files, the NATIVE plugin
lints); this task itself never re-runs a lane that already passed on the same files (a green result is final).

---

## Notes for the comply step

- SC-025's number: cite plan §13 decision 3 and the ruling T031 followed.
- SC-019 part 1: run the spec's two commands against the base in `records/start.md` after the commits; quote both.
- Spec review items the plan raised (no task edits the spec): FR-001 "content hash"; FR-037's extra `title` member;
  FR-033 `class_mismatch` standing alone; P1-13 citation (plan Review notes, §11).
