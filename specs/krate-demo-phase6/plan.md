# Implementation Plan: Krate Demo Phase 6, the Plugin Metadata Catalog

**Spec:** `specs/krate-demo-phase6/spec.md` (DS1 to DS15, FR-001 to FR-076, SC-001 to SC-027, Clarifications Q1 to Q8
of 2026-12-18).
**Branch:** `feat/krate-demo`. HEAD at writing: `146056c26` ("docs(krate-demo): phase 5 complete (pending CI)"); the
working tree holds only the untracked `specs/krate-demo-phase6/`. The build stage records its phase base (the parent of
Phase 6's first commit) in `evidence/records/start.md` and `evidence/lanes.md` (SC-019).
**Status:** plan, not implemented. Windows only. No C++ is added or changed (FR-075). The only file under `plugins/`
is the new `plugins/profundum/demo/metadata.json` (FR-062). The host, its tests and the fixture install nothing, so an
agent may build `krate_demo_host` and `KrateDemoFixture` in the phase tree and run the fixture's opt-in case. Lane P6
(it builds `Profundum`), lane U6 (the user's review) and lane CI are never an agent's step (section 10). Three decisions
for the user are in section 13; the plan follows the recommendation for each. Revised 2026-12-18 after the plan
challenge (Review notes, "Plan challenge, 2026-12-18").
**Date:** 2026-12-18.

Read for this plan: the spec in full. Roadmap Phase 6 (`specs/Krate-demo-roadmap.md:1003-1059`), Decisions (:46-99),
Reuse Inventory (:491-515), Repository Layout (:523-595), Workflow Hand-off (:597-626) and Cross-Cutting Constraints
(:2099-2170). The Phase 5 plan as a model of form (`specs/krate-demo-phase5/plan.md`) and its lane register and
helpers (`specs/krate-demo-phase5/evidence/lanes.md`, `lane-common.mjs`). The orchestrator package: `src/host/*`,
`src/project/*`, `src/cli/*`, `src/metadata/index.ts`, the test helpers and the Phase 4 tests named below.
`contracts/project/*`, `contracts/presentation/common.schema.json`, `contracts/host-protocol/*`. `demo-ci.yml`,
`tools/hooks/guard-ci-gates.js`, `tools/lint-demo-plugin-names.js`, `.claude/workflows/krate-demo-phase.js`. The fixture
plugin's IDs and controller. Profundum's `plugin_ids.h`, `entry.cpp`, `controller.cpp`, `MANUAL.md` and its preset
tree. SDK `vstpresetfile.h/.cpp`, `vstparameters.cpp`, `ivsteditcontroller.h`, `vsttypes.h`, `ipluginbase.h`.
`specs/krate-demo/probes/results.md` P1-01, P1-10, P1-12, P1-13 and P1-23. Each was opened this session.

---

## 1. Build order

Each group writes its failing tests first (root `CLAUDE.md`, canonical todo list). The lanes are those of
`.claude/workflows/krate-demo-phase.js`:

- **ORCH** (:633-644): `npm ci`, typecheck, lint, `npx vitest run`, the `node --test` contracts, `check:no-ai`,
  `check:plugin-names`; opt-in cases stay off.
- **NATIVE** (:646-688): header-consumers, a capped build, `run-gate.js`, the plugin lints, then closing `lint-odr` and
  tidy.
- **TOOLING** (:690-697): `node --check`, yaml valid, the three scope lints.

| Group | Files | Lanes | Proves |
|---|---|---|---|
| G1 contracts | `apps/krate-demo/contracts/plugin-metadata/{plugin-metadata,authoring-view,sidecar}.schema.json`, `contracts/plugin-metadata/fixtures/**`, `contracts/plugin-metadata/plugin-metadata-contract.test.mjs`; `contracts/midi-pattern/{midi-pattern.schema.json,fixtures/**,midi-pattern-contract.test.mjs}`; `contracts/project/project.schema.json` (second part form), `contracts/project/fixtures/valid/*` (one manifest with the new form), `contracts/project/project-contract.test.mjs` (SC-023 and SC-027 rows); `apps/krate-demo/package.json` (`test:contracts`) | ORCH | SC-003, SC-005, SC-007, SC-010, SC-011, SC-012, SC-023 and SC-027 (schema halves); FR-001 to FR-013 |
| G2 adapter reads | `src/host/{types.ts,adapter.ts,index.ts}`; `tests/unit/host-plugin-info.test.ts` | ORCH | SC-018, SC-005 (gate: `getParameterDisplay`); FR-021 |
| G3 metadata core (no host) | `src/metadata/{errors.ts,schemas.ts,types.ts,sidecar.ts,join.ts,presets.ts,patterns.ts,bundle-hash.ts,references.ts,drift.ts,views.ts,diff.ts,snapshot.ts}`; `src/project/paths.ts` (new: `isInside` moved out of `record.ts:76-80`, which imports it); `tests/unit/metadata-{schemas,snapshot,join,presets,patterns,references,drift,bundle-hash,views,diff}.test.ts`; `tests/helpers/metadata-fixtures.ts` | ORCH | SC-001 (gate), SC-003 (vitest), SC-004 (gate), SC-006 (gate), SC-008 (pure half), SC-009 (diff table), SC-010, SC-011, SC-012 (loader) |
| G4 project: the replay-map part | `src/project/{kinds.ts,parts.ts,manifest.ts,record.ts,staleness.ts,status.ts,trace.ts,index.ts,errors.ts}`; `tests/helpers/fixture-project.ts`; Phase 4 tests `tests/unit/{staleness,rules-table,record,manifest,manifest-io,trace,trace-walk,evaluate,regenerate,parts}.test.ts`; new `tests/unit/metadata-record.test.ts` | ORCH | SC-014, SC-010 (record half), SC-027 (vitest); FR-052 to FR-054 |
| G5 generator, provider, CLI | `src/metadata/{display.ts,generate.ts,index.ts}`; `src/cli/{metadata.ts,usage.ts,help.ts,run.ts}`; `tests/unit/metadata-{display,generate,command,cli}.test.ts`; `tests/unit/interfaces.test.ts` | ORCH | SC-005 (gate), SC-007 (vitest), SC-008 (fake host), SC-009 (command), SC-013 (vitest), SC-015, SC-016, SC-017 (vitest), SC-023 (vitest); FR-020, FR-027, FR-028, FR-034 to FR-039, FR-050, FR-051, FR-055, FR-057 |
| G6 data: patterns and fixture sidecar | `apps/krate-demo/patterns/*.json`; `apps/krate-demo/tests/fixtures/metadata/{fixture-sidecar.json,fixture-presets/.gitkeep}` | ORCH | SC-012 (repo patterns), FR-061, FR-063 |
| G7 Profundum sidecar | `plugins/profundum/demo/metadata.json`; `tests/unit/metadata-profundum-sidecar.test.ts`; `tests/fixtures/metadata/profundum-ab-parameters.json` (derived from the `SoundParamRow` packs, PD15; section 13 decision 3) | ORCH; NATIVE (the `plugins/` path wakes it: plugin lints only, no C++ target in reach) | SC-006, SC-024, SC-025, SC-026 (gate halves on the file alone); FR-060, FR-064 to FR-066 |
| G8 opt-in real-host files | `tests/host-real/{metadata-fixture.test.ts,metadata-profundum.test.ts}`, `tests/host-real/real-host-env.ts` (one new variable name) | ORCH (typecheck and lint only; vitest never collects them, `vitest.config.ts`); then the agent opt-in run of `metadata-fixture.test.ts` (section 8.4) | SC-008, SC-013 and SC-017 (native halves); FR-071, FR-072 |
| G9 CI and the commit-gate mirror | `.github/workflows/demo-ci.yml`, `tools/hooks/guard-ci-gates.js` | TOOLING; ORCH (`contract-globs.test.ts`) | SC-020 (globs), SC-022 structure (PENDING-CI); FR-073 |
| G10 evidence and lanes | `specs/krate-demo-phase6/evidence/{lanes.md,lane-common.mjs,lane-p6-profundum.mjs,lane-u6-review.mjs}`, `evidence/records/start.md` | TOOLING (`node --check`) | The lane scripts that prove SC-001 to SC-006, SC-008, SC-009, SC-012, SC-013, SC-017, SC-021, SC-024 to SC-026 on Profundum |
| G11 closing | none (logs under `F:/tmp/gate/krate-demo-phase6/closing/`) | the SC-019 phase-close diff, `check:plugin-names`, `check:no-ai` | SC-019 |

Order:

- G1 first, because every TypeScript schema check compiles its schemas.
- G2 and G3 are independent of each other.
- G4 needs G1 (the manifest schema).
- G5 needs G2, G3 and G4.
- G6 needs G1.
- G7 needs G1 and G6, since its hints name patterns.
- G8 needs G5 and G6.
- G9 needs G1 and G8.
- G10 needs G8.
- G11 runs last.

`records/start.md` (the phase base) is written by the first task, before any file of G1 changes. The same task captures
`tests/fixtures/metadata/init-manifest.phase4.json`: the bytes Phase 4's `init` writes (the project API's `init` with
a fixed `now`, `project-manager.ts:111`, and a stub module), with the module path and the tool version replaced by the
tokens `<MODULE>` and `<VERSION>`, taken before any `src/project` file changes (SC-023's golden, section 7.2).

---

## 2. Plan decisions (PD)

- **PD1, the phase tree.** `build/krate-demo-probes` (Visual Studio 17 2022), configured with Phase 3's command
  (`specs/krate-demo-phase3/plan.md:113-116`):
  `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON
  -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF
  -DVSTWORK_INSTALL_PRESETS=OFF`.
  The tree does not exist at writing (`ls build` shows only `windows-ninja` and `windows-x64-release`). The first user
  of it configures it:
  - the G8 opt-in task, or
  - lane P6, if it runs before G8.

  Either one then checks both install lines are OFF (`checkInstallsOff`,
  `specs/krate-demo-phase5/evidence/lane-common.mjs:79`). Binaries land at:
  - `build/krate-demo-probes/bin/Release/krate_demo_host.exe`
  - `build/krate-demo-probes/VST3/Release/{KrateDemoFixture,Profundum}.vst3`

  This is the layout Phase 5's lane P5 used (`specs/krate-demo-phase5/evidence/lanes.md:30`).
- **PD2, workflow dispatch.** No C++ is touched, so the workflow's `native_targets`, `test_targets` and
  `plugins_touched` are empty (`krate-demo-phase.js:586-598`). The Profundum sidecar's path still wakes the NATIVE lane:
  `touchesNative` is true for any `plugins/` path (`:608-631`). That lane then reports "no C++ target in reach" and runs
  only its plugin lints and `lint-odr`. All of them are cheap and none needs a build. No `build_tree` argument is
  needed by a gate. The opt-in fixture run of G8 is a task step, not a gate (section 8.4).
- **PD3, module names.** `src/metadata/` gets the files of section 3. No exported name or path contains a token that
  `tests/unit/source-scan.test.ts` forbids (ingest, planner, prompt, llm, tts, speech, approval, approve, mcp).
  `child_process` stays only in `src/host` (that test's rule); the generator spawns through `openHostSession`.
- **PD4, the part table.** `kinds.ts` gains:

  ```ts
  PART_SOURCES: Readonly<Record<PartName, { source: 'demo-file' | 'plugin-metadata'; keyed: boolean }>>
  ```

  `segment-replay` and `narration-text` are keyed demo-file parts; `narration`, `titles` and `timeline` are unkeyed
  demo-file parts; `replay-map` is an unkeyed `plugin-metadata` part. A `part` rule input keeps its shape
  (`kinds.ts:13-16`). Two places read the table and nothing else changes in them:
  - `partProblem` (`staleness.ts:85-107`)
  - `inputRecords` (`record.ts:213-234`)

  They read it to decide two things: whether the entry's key is appended (today always `${part}:${key}` for a keyed
  entry, `staleness.ts:92`, `record.ts:231`), and which document and which recorded hash back the part.
- **PD5, the snapshot's part fingerprint.** It goes in `src/project/parts.ts`, beside `partFingerprint`
  (`parts.ts:60-82`):

  ```ts
  snapshotPartFingerprint(doc: DemoDocument, part: 'replay-map'): PartFingerprint
  ```

  It returns, in this order:
  - `'unreadable'` when the bytes are not JSON (the same `readDemoDocument` UTF-8 + `JSON.parse` reader, `parts.ts:10-16`);
  - `'absent'` when the top level is not an object;
  - `'version <n>'` when the top level's `schemaVersion` is not the number 1, `<n>` being the value found in canonical
    JSON (`2`, `"1"`, or `absent` when the member is missing). The version is checked before any member is hashed, so
    a snapshot of another version never yields a fingerprint (the contract rule "a version check where it is read",
    spec contract table :834, FR-056);
  - `'absent'` when it has no `adapter` member;
  - otherwise `sha256Hex(canonicalJson(pick(top, ['adapter', 'patterns'])))`, the same `pick` (`parts.ts:27-35`) and
    `canonicalJson` (`canonical.ts`).

  `PartFingerprint` (`parts.ts:18-19`, "64 hex digits | 'absent' | 'unreadable'") gains the `version <n>` form in its
  comment. `partProblem` reports it as `plugin-metadata part replay-map version <n>, reads 1` (3.19), so every replay
  entry whose input is this part reads not current, naming both versions. The project layer reads the snapshot as
  plain JSON and never imports `src/metadata` for it; only the version member and the two hashed members are read. An
  unknown part name throws, as `partFingerprint` does (`parts.ts:65`).
- **PD6, the evaluation context.** `EvaluationContext` (`staleness.ts:17-22`) gains `snapshot: DemoDocument | null`.
  `evaluationContext()` (`status.ts:40-57`) reads `metadata/plugin-metadata.json` as it reads `demo.json`: `null` when
  the file is missing, `readDemoDocument(bytes)` otherwise. `record.ts`, which builds its own context, does the same.
- **PD7, the manifest's third input form.** `InputRecord` (`manifest.ts:22-25`) gains:

  ```ts
  { readonly kind: 'plugin-metadata'; readonly part: string; readonly fingerprint: string; readonly snapshotSha256: string }
  ```

  The demo-file part form is unchanged. The other changes:
  - `normalizeInput` (`manifest.ts:190-195`) writes the members in the order kind, part, fingerprint, then
    `demoFileSha256` or `snapshotSha256`. Its order comment (`:189`) gains `snapshotSha256`.
  - `trace.ts`'s `inputNode` branches on `'snapshotSha256' in input` and fills a new `TraceNode.snapshotSha256?`
    (`index.ts:42` has `demoFileSha256?`).
  - `project.schema.json` gains `$defs.snapshotPartInput`:

    ```json
    { "type": "object", "additionalProperties": false,
      "required": ["kind", "part", "fingerprint", "snapshotSha256"],
      "properties": { "kind": { "const": "plugin-metadata" }, "part": { "const": "replay-map" },
                      "fingerprint": { "$ref": "#/$defs/sha256" }, "snapshotSha256": { "$ref": "#/$defs/sha256" } } }
    ```

    It is added as a fourth branch of `input`'s `oneOf` (`project.schema.json:53`). The demo-file `partName` pattern
    (`:34-37`) does not match `replay-map`, and each branch has `additionalProperties: false`, so exactly one branch
    matches any input. `schemaVersion` stays `const: 1` (DS9, FR-053).
- **PD8, the record check sits in the project, the schema in `src/metadata`.**
  - `record.ts` gains `checkPluginMetadata(file, manifest)`, run for kind `plugin-metadata` beside the `plugin-build`
    check (`record.ts:260-262`). It reads the file, JSON-parses it and checks `schemaVersion === 1`. It validates the
    file with `validateSnapshotShape` from `src/metadata/schemas.ts`. It checks that the file's `build` equals the
    current `plugin-build` entry's file, member for member (`module`, `pluginVersion`, `bundleSha256`).
  - It returns `formatVersion` 1.
  - New `ProjectErrorCode`s (`errors.ts:4-11`):
    - `E_PLUGIN_METADATA_INVALID` (not JSON, or schema issues; each issue named with its keyword and instance path);
    - `E_PLUGIN_METADATA_VERSION` (version found and version read);
    - `E_PLUGIN_METADATA_STAMP` (names the differing member and both values, or `plugin-build not recorded`).
  - `src/metadata/schemas.ts` imports nothing from `src/project`, so `project → metadata/schemas` creates no import
    cycle, although `metadata/generate.ts` imports from `src/project`.
- **PD9, the snapshot and build files are written atomically.**
  - `manifest.ts` exports `writeFileAtomic(target, bytes, fsOps)`. It uses the manifest's own temp name and
    `renameWithRetry` (`manifest.ts:251-283`: `<name>.<pid>.<8 hex>.tmp`, 5 attempts, 50 ms, EPERM / EACCES / EBUSY).
    `writeManifestAtomic` now calls it.
  - `manifest.ts` also exports `thisTool()` (`:235-244`). The snapshot's `generatedBy` uses it, so package.json's
    version is read in one place.
  - `metadataCommand`'s write order (FR-051, FR-055):
    1. Finish everything that can refuse, in memory: generation, schema checks, the stamp check against the build it is
       about to write. Read the old snapshot's bytes (if any) for the change list (3.14 `readOldSnapshot`, 3.20).
    2. Write both `.tmp` files.
    3. Rename `plugin-build.json`, then `plugin-metadata.json`.
    4. Record `plugin-build`, then `plugin-metadata`.
  - Every refusal (drift, schema, host outcome) happens in step 1, so a refused generation writes nothing (SC-016).
  - Residual case: an I/O fault after a rename. The files on disk are new and the manifest is old, so `status` reports
    them `modified`, which is true. Re-running the command recovers. This is the existing Phase 4 posture for a write
    that fails after the bytes landed (PD12 there). It is tested with the `fsOps` fault seam
    (`ProjectOptions.fsOps`, `index.ts:55`).
- **PD10, `krate-demo help` is `krate-demo --help`.** The CLI has no `help` subcommand: `runCli` prints `HELP_TEXT`
  for no argument or `--help`, and calls any other word an unknown subcommand (`run.ts:44-64`). SC-015's "`krate-demo
  help` lists `metadata`" is read as Phase 4's help form, `--help` (FR-060 there). No `help` subcommand is added. The
  user's decision 2 (section 13).
- **PD11, a stepped parameter above 256 steps has no `values`.** FR-026 lists values only for `stepCount` ≤ 256.
  FR-027 gives a `table` to "a stepped one without value names". So:
  - the schema's second `if` / `then` requires `values` only when `type` is stepped and `stepCount` ≤ 256;
  - an `enumerated` one above 256 is refused earlier (`enumeration_unnamed`);
  - a `discrete` one above 256 gets a table and no `values`.

  This makes FR-003's "`values` for a stepped type" agree with FR-026 and FR-027. No Profundum or fixture parameter
  reaches 256 steps; a gate case covers it with a dump fixture.
- **PD12, string bounds DS14 leaves open.**
  - Plugin titles, units, value names and display strings: ≤ 128 code points. They are VST3 `String128`, `TChar[128]`
    UTF-16 with its terminator (`pluginterfaces/vst/vsttypes.h:79`), so a real plugin never reaches the bound.
  - `classInfo` name, vendor and version: ≤ 64. Category: ≤ 32. These are `PClassInfo2`'s `char8` fields
    (`pluginterfaces/base/ipluginbase.h:134-135`, :238).
  - A preset `file` and `presetRoot`: ≤ 1024.
  - Ajv counts `maxLength` in code points ("Unicode pairs are counted as a single character",
    https://ajv.js.org/json-schema; v8 removed the `unicode` option and counts correctly by default,
    https://ajv.js.org/v6-to-v8-migration.html).
- **PD13, the identifier scheme of the Profundum sidecar** (DS1 asks only for the grammar and uniqueness; this is a
  convention).
  - **Kind prefixes avoid cross-kind collisions:**
    - pages `page.<name>` (`page.main`, `page.advanced`, `page.sections`, `page.modulation`, `page.settings`);
    - features `feature.<name>`;
    - hints `hint.<name>`;
    - presets `preset.<category>.<name>`;
    - patterns `pattern.<name>`.
  - **Parameters** are `<area>.<name>`. The area follows `plugin_ids.h`'s ranges (`:132-250`): `global` 0-3, `macro`
    100-105, `core` 200-210, `anchor` 300-306, `drop` 400-403, `note` 410-417, `amp` 420-426, `fold` 500-501,
    `character` 600-602, `dynamics` 700-701, `field` 800-809, `motion` 900-914, `morph` 1000-1011. The name is the
    snake_case of the enumerator with `k`, the area word and `Id` dropped (1001 → `morph.edit_target`).
  - **Digits** are spelled out wherever DS1's machine rules would refuse them (`preset.kicks.deep_eight_oh_eight`,
    DS1 :127-129). `name` always stays the plugin's or the file's own text.
  - The gate validates the result (section 7).
- **PD14, D0.** The sampling session's D0 is the result of the generator's first `listParameters()`, called right after
  `openHostSession` resolves and before any set. `listParameters` re-sends `plugin.listParameters` every time
  (`adapter.ts:342-347`). `open()` captured the baseline just before (`adapter.ts:234`), with no request in between, so
  D0 is the state that baseline holds. D0 is also the dump that FR-020 compares with the dump session's.
- **PD15, the per-endpoint marker (SC-025).** Each A / B parameter description (62 by the source, decision 3) starts with the fixed phrase
  `Per endpoint:` and no other description contains it. That makes "the set of parameters whose description states it
  is per endpoint" a mechanical check. The oracle is `tests/fixtures/metadata/profundum-ab-parameters.json`, derived
  from the plugin's machine-readable list, not from a reading of the manual: the `.id` of every row of the nine
  `SoundParamRow` packs that `kSoundRows` concatenates (`plugins/profundum/src/parameters/sound_param_table.h:65-67`:
  `kMorphSoundRows`, `kCoreSoundRows`, `kAnchorSoundRows`, `kNoteRows`, `kFoldShapeSoundRows`, `kCharacterSoundRows`,
  `kDynamicsSoundRows`, `kFieldRows`, `kMotionRows`; struct at `sound_param_row.h:54-63`), resolved to numbers through
  `plugin_ids.h`. These rows are exactly the MorphState leaves, which hold an A and a B value; they match the manual's
  categories (`MANUAL.md:205-207`: Core Spectrum, Excitation & Fold, Shape & Character, Mass, Sub Anchor, Stereo
  field, Drop, amp envelope, Motion, plus the Mass knob 104). The file's `$comment` cites those lines and names each
  pack with its row count. The implementer writes the file by reading the packs; the sidecar's `Per endpoint:` set is
  then compared with it, so a misread manual cannot keep both sides in step.
  - **The count is 62, not 60.** `kSoundRows` is `std::array<SoundParamRow, 62>` (`sound_param_table.h:65`); the
    packs are 1 + 11 + 7 + 11 + 2 + 3 + 2 + 10 + 15 = 62. `kCoreSoundRows` grew from 9 to 11 rows (Stiffness 209,
    Phase 210) in commit `1f92a9a5e` (PR #276; `morph_state.h:122-123`, "Phase 15 (format 2)"), and `MANUAL.md:205`
    ("Sixty sound parameters") and the table's own header comment (`sound_param_table.h:8`, "60 rows") were not
    updated. The spec's "60" (FR-065, SC-025, Q3) comes from that manual sentence. The plan does not relax or re-count
    the SC on its own: it is section 13 decision 3. The recommendation, which the build follows unless the user rules
    otherwise: the test asserts set equality with the oracle (62 IDs, the two Phase 15 rows included, since the
    manual's category list "everything in Core Spectrum" covers them) and the comply step records the spec's 60 as the
    stale manual count. No `plugins/` file other than the sidecar changes (FR-062), so the manual is not corrected in
    this phase; the discrepancy goes to the spec's next review.
- **PD16, the planted `index` in a value (SC-003).** FR-026 defines a value as `{index, name, normalizedValue}`. There,
  `index` is the step number, not a parameter index, so a value-level `index` cannot be refused by
  `additionalProperties`. SC-003's plant table therefore:
  - plants `index` at the top level, in a parameter, a page, a preset and a pattern;
  - in a value, plants `index` with the wrong type (`"2"`), refused with `type`, plus `vstId`, `x`, `y`, `width`,
    `height`, `rect`, `path` and `file`, each refused with `additionalProperties`.

  The user's decision 1 (section 13).
- **PD17, evidence from opt-in tests goes to a directory the caller names.** No test writes into the repo tree
  (Safety). So `metadata-profundum.test.ts` writes its artifacts only when `KRATE_DEMO_METADATA_EVIDENCE_DIR` is set:
  the snapshot, `plugin-build.json`, the generation report, the second run's change report and the drift-plant stderr.
  Lane P6 sets it to a fresh `mkdtemp` directory and copies the files into its record. CI leaves it unset; writing
  evidence is never an assertion.

---

## 3. Module-by-module design

All TypeScript is strict ESM under `apps/krate-demo/`, run by Node 24 and checked with `tsc` 6.0.3. Thread: Node's one
event loop; the only other process is the host, reached through `HostAdapter`. Errors:
- `MetadataError` (below) for every refusal this phase names;
- `HostAdapterError` (`src/host/errors.ts`) passes through unchanged for host outcomes (`host_crashed`, `host_hung`,
  `ParameterMapMismatch` and the rest), with one exception: `class_not_found` from the dump session's open becomes
  `class_mismatch` (3.16 step 2);
- `ProjectError` for project checks;
- `UsageError` for the command line.

### 3.1 `src/metadata/errors.ts` (new)

```ts
export type MetadataErrorName =
  | 'schema_version' | 'sidecar_invalid' | 'pattern_invalid' | 'snapshot_invalid'
  | 'class_mismatch' | 'drift' | 'dump_unstable' | 'baseline_not_restored'
  | 'hidden_parameter_mapped' | 'duplicate_mapping' | 'duplicate_id' | 'unknown_reference' | 'page_cycle'
  | 'enumeration_unnamed' | 'preset_root_missing' | 'preset_root_outside' | 'duplicate_preset_file'
  | 'foreign_preset' | 'preset_unreadable' | 'bundle_link_refused' | 'pattern_file_name';
export type DriftKind =
  | 'parameter_added' | 'parameter_removed' | 'parameter_renamed' | 'preset_added' | 'preset_removed' | 'class_mismatch';
export interface DriftFinding { readonly kind: DriftKind; readonly detail: string; readonly vstId?: number; readonly title?: string; readonly file?: string }

export class MetadataError extends Error {
  readonly name_: MetadataErrorName;
  readonly data?: unknown; // e.g. { findings: DriftFinding[] } for 'drift', { parameters, against } for 'baseline_not_restored'
  constructor(name: MetadataErrorName, message: string, data?: unknown);
}
```

This mirrors `HostAdapterError` (`src/host/errors.ts:16-26`). A `drift` error's message is FR-033's plain-text report,
one `<kind>: <detail>` line per finding. The same findings are in `data.findings`. `class_mismatch` is both a drift
kind and, raised on its own, an error name. It is decided at the dump session's open, before any dump exists, and is
reported on its own, never inside a `drift` list (3.16 steps 2 and 3). Reason: when the class is wrong there is no dump
of the sidecar's plugin, so no parameter or preset finding can be computed; FR-033's "listing every finding" is met
with the one finding that exists. Its message has FR-033's line form, `class_mismatch: sidecar <id>; module <ids>`,
and `data.findings` holds that one `DriftFinding` of kind `class_mismatch`, so a caller reading the drift data sees it
the same way. Recorded for the spec's next review (Review notes).

### 3.2 `src/metadata/schemas.ts` (new)

Responsibility: one `Ajv2020({ strict: true, allErrors: true })`, created on first use as in `src/project/schema.ts:14-28`.
It holds five schemas:
- `contracts/presentation/common.schema.json`;
- `contracts/plugin-metadata/authoring-view.schema.json`, `plugin-metadata.schema.json` and `sidecar.schema.json`;
- `contracts/midi-pattern/midi-pattern.schema.json`.

Each is added with `addSchema` in that order, as `src/host/schemas.ts:82-91` does. Each is read through
`new URL('../../contracts/<dir>/<file>', import.meta.url)`.

```ts
export interface SchemaIssue { readonly keyword: string; readonly instancePath: string; readonly message: string }
export function validateSnapshotShape(value: unknown): readonly SchemaIssue[];
export function validateAuthoringViewShape(value: unknown): readonly SchemaIssue[];
export function validateSidecarShape(value: unknown): readonly SchemaIssue[];
export function validatePatternShape(value: unknown): readonly SchemaIssue[];
```

Each compiles `{ $ref: '<$id>' }`. Refs resolve against `$id`, never the file location
(https://ajv.js.org/guide/combining-schemas.html). `SchemaIssue` repeats the project's interface
(`src/project/schema.ts:8-12`), so `src/project` is not imported.

### 3.3 Contracts (new, G1)

All are draft 2020-12, with `additionalProperties: false` on every object.

**`contracts/plugin-metadata/authoring-view.schema.json`** (`$id urn:krate-demo:plugin-metadata:v1:authoring-view`):

- **`$defs.id`.** `{ "$ref": "urn:krate-demo:presentation:v1:common#/$defs/elementId" }`. The pattern is in
  `common.schema.json:5-9`.
- **`$defs.idList`.** `{ "type": "array", "maxItems": 64, "uniqueItems": true, "items": { "$ref": "#/$defs/id" } }`.
- **`$defs.anchors`.** `{ "type": "array", "maxItems": 16, "uniqueItems": true, "items": { "type": "string",
  "maxLength": 128, "pattern": "^[a-z0-9]+(?:[-_.][a-z0-9]+)*$" } }` (DS14).
- **`$defs.parameter`.**
  - Required: `id`, `name` (1..64), `description` (1..512), `type` (enum of the four), `normalizedRange`,
    `defaultNormalizedValue` (number 0..1), `displayUnit` (≤ 128), `displayFormat`, `isAutomatable`, `isReadOnly`.
  - `normalizedRange` is `{ "type": "array", "prefixItems": [ { "const": 0 }, { "const": 1 } ], "items": false,
    "minItems": 2 }`.
  - Optional: `stepCount` (integer 1..2147483647), `values` (1..257 items of `$defs.value`), `page` (`$defs.id`),
    `section` (≤ 64), `relatedParameterIds`, `documentationSectionIds`.
  - `allOf` holds two `if` / `then` pairs:
    - type stepped → `stepCount` required;
    - type stepped and `stepCount` ≤ 256 → `values` required (PD11).

    The `then` side uses the repo's strictRequired idiom, `"then": { "required": [...], "properties": { "<m>": true } }`
    (`project.schema.json:70-73`). Every `if` subschema states its `type` again (`{ "type": "integer", "maximum": 256
    }`) to satisfy strictTypes.
- **`$defs.value`.** `{index: integer ≥ 0, name: string ≤ 128, normalizedValue: number 0..1}`, all three required.
- **`$defs.displayFormat`.** A `oneOf` on `kind`:
  - `{kind: "values"}`;
  - `{kind: "table", default: string ≤ 128, points}`, where `points` is exactly 11 items of
    `{normalizedValue: 0..1, display: string 1..128}`;
  - `{kind: "current", display: string ≤ 128}`.
- **`$defs.page`.** `{id, name, parameterIds (≤ 4096 ids), description?, documentationSectionIds?, parentPageId?}`.
- **`$defs.feature`.** `{id, name, description, relatedParameterIds, relatedPageIds?, documentationSectionIds?,
  demonstrationHints? (≤ 16 strings ≤ 256)}`.
- **`$defs.preset`.** `{id, name, category (≤ 64), description?, tags? (≤ 16 segmentId), useCases? (≤ 16 strings ≤
  256)}`. `tags` items are `{ "$ref": "urn:krate-demo:presentation:v1:common#/$defs/segmentId" }`.
- **`$defs.hint`.** `{id, title (≤ 64), description, relatedFeatureIds, requiredParameterIds?, suggestedMidiPatternId?}`.
- **`$defs.pattern`.** `{id, name, description, durationMs, events}`. It reuses the pattern schema's event shape by
  `$ref: "urn:krate-demo:midi-pattern:v1#/$defs/event"`.
- **Top level.** `{plugin: {id: segmentId, name ≤ 64, vendor ≤ 64, version ≤ 64}, parameters ≤ 4096, pages ≤ 256,
  features ≤ 256, presets ≤ 4096, scenarioHints ≤ 256, patterns ≤ 256}`.
- **What the schema has no field for.** No member anywhere can hold a VST ID, a parameter index, a coordinate, a size
  or a path (FR-002).

**`contracts/plugin-metadata/plugin-metadata.schema.json`** (`$id urn:krate-demo:plugin-metadata:v1`):

- Top level, every member required:
  - `schemaVersion` `const 1`;
  - `generatedBy` `{name: const "krate-demo", version: ^\d+\.\d+\.\d+$}`;
  - `plugin` `{id, name, vendor, category ≤ 32, classId ^[0-9A-F]{32}$, version}`;
  - `build` `{module, pluginVersion, bundleSha256}`. The `module` pattern is copied from
    `plugin-build.schema.json` (`^(?:[A-Za-z]:[\\/]|[\\/]{2}[^\\/])`); `bundleSha256` is `^[0-9a-f]{64}$`;
  - `sources` `{sidecarSha256, patterns: [{id, sha256}] ≤ 256}`. `sidecarSha256` is the content hash of 3.5 (the
    canonical JSON of the parsed sidecar with its ID-keyed arrays sorted), not the hash of the file's bytes; its
    `description` says so;
  - `authoring` `{ "$ref": "urn:krate-demo:plugin-metadata:v1:authoring-view" }`;
  - `adapter`;
  - `patterns` (items `$ref` the authoring view's `$defs/pattern`).
- `adapter` holds:
  - `parameters`: ≤ 4096 of `{semanticId: id, vstId: integer 0..4294967295, title: string 1..128}`. `title` is the
    plugin's own title from the dump (equal to the sidecar's `title`, else drift). It is in the adapter view, never in
    the authoring view, so FR-002 holds; it is there so that FR-038's "same VST ID, a different ... title" is
    visible to `diffSnapshots` when the sidecar gives its own `name` (3.14). FR-037 lists `{semanticId, vstId}`; the
    extra member is recorded for the spec's next review (Review notes). `adapterMaps` does not pass it to the host
    map;
  - `presets`: ≤ 4096 of `{presetId: id, path: absolute (the `module` pattern) ≤ 1024, sha256}`.
- `$comment` carries DS4's bundle-hash definition word for word. That is the only prose copy; the code that computes it
  is `bundle-hash.ts`.

**`contracts/plugin-metadata/sidecar.schema.json`** (`$id urn:krate-demo:plugin-sidecar:v1`):

- `schemaVersion` `const 1`.
- `plugin` `{id: segmentId, classId: ^[0-9A-F]{32}$}`, the snapshot's pattern. The host matches a class ID without
  letter case (`equalsIgnoreCase`, `apps/krate-demo/host/src/plugin_session.cpp:197`) while the generator compares
  exactly (3.16 step 3); a lower-case sidecar class ID would load the right class and then be refused, so the schema
  refuses it first, with keyword `pattern`.
- `presetRoot`: a relative path, `^(?![A-Za-z]:|[\\/])` ≤ 1024. Containment is `readSidecar`'s (3.5,
  `preset_root_outside`).
- `parameters` ≤ 4096: `{id, vstId, title ≤ 128, description, name?, page?, section?, relatedParameterIds?,
  documentationSectionIds?}`.
- `pages`.
- `features`.
- `presets` ≤ 4096: `{id, file (relative, forward slashes, ending `.vstpreset`), description?, tags?, useCases?}`.
- `scenarioHints`.

`pages`, `features` and `scenarioHints` use the authoring view's `$defs` by `$ref`. The sidecar holds no type, step
count, unit, value name or display information (FR-023: no dump fact is taken from the sidecar).

**`contracts/midi-pattern/midi-pattern.schema.json`** (`$id urn:krate-demo:midi-pattern:v1`):

- Top level: `{schemaVersion const 1, id, name ≤ 64, description ≤ 512, durationMs integer 1..600000, events ≤ 4096}`.
- `$defs.event` is a `oneOf`:
  - `{timeMs integer ≥ 0, type const "noteOn", channel 0..15, note 0..127, velocity 1..127}`;
  - `{timeMs, type const "noteOff", channel, note, velocity? 0..127}`.

  Its members are a subset of Phase 5's `MidiEvent` (`src/host/midi.ts:8-16`), so a pattern event is a `MidiEvent`.
  `controlChange` and `pitchBend` match neither branch (DS11).
- The ordering, closure, no re-start and `timeMs ≤ durationMs` rules are the loader's (3.8).

**`contracts/project/project.schema.json`** gains `snapshotPartInput` (PD7) and nothing else. `schemaVersion` stays 1
and no sidecar or host member is added (FR-057).

### 3.4 `src/metadata/types.ts` (new)

```ts
import type { MidiEvent } from '../host/index.ts';
export type ParameterType = 'continuous' | 'discrete' | 'boolean' | 'enumerated';
export interface ParameterValue { readonly index: number; readonly name: string; readonly normalizedValue: number }
export interface DisplayPoint { readonly normalizedValue: number; readonly display: string }
export type DisplayFormat =
  | { readonly kind: 'values' }
  | { readonly kind: 'table'; readonly default: string; readonly points: readonly DisplayPoint[] }
  | { readonly kind: 'current'; readonly display: string };
export interface DemoParameter {
  readonly id: string; readonly name: string; readonly description: string; readonly type: ParameterType;
  readonly normalizedRange: readonly [0, 1]; readonly defaultNormalizedValue: number;
  readonly displayUnit: string; readonly displayFormat: DisplayFormat;
  readonly isAutomatable: boolean; readonly isReadOnly: boolean;
  readonly stepCount?: number; readonly values?: readonly ParameterValue[];
  readonly page?: string; readonly section?: string;
  readonly relatedParameterIds?: readonly string[]; readonly documentationSectionIds?: readonly string[];
}
export interface DemoPage { readonly id: string; readonly name: string; readonly parameterIds: readonly string[]; readonly description?: string; readonly documentationSectionIds?: readonly string[]; readonly parentPageId?: string }
export interface DemoFeature { readonly id: string; readonly name: string; readonly description: string; readonly relatedParameterIds: readonly string[]; readonly relatedPageIds?: readonly string[]; readonly documentationSectionIds?: readonly string[]; readonly demonstrationHints?: readonly string[] }
export interface DemoPreset { readonly id: string; readonly name: string; readonly category: string; readonly description?: string; readonly tags?: readonly string[]; readonly useCases?: readonly string[] }
export interface DemoScenarioHint { readonly id: string; readonly title: string; readonly description: string; readonly relatedFeatureIds: readonly string[]; readonly requiredParameterIds?: readonly string[]; readonly suggestedMidiPatternId?: string }
export interface DemoPattern { readonly id: string; readonly name: string; readonly description: string; readonly durationMs: number; readonly events: readonly MidiEvent[] }
export interface AuthoringView {
  readonly plugin: { readonly id: string; readonly name: string; readonly vendor: string; readonly version: string };
  readonly parameters: readonly DemoParameter[]; readonly pages: readonly DemoPage[]; readonly features: readonly DemoFeature[];
  readonly presets: readonly DemoPreset[]; readonly scenarioHints: readonly DemoScenarioHint[]; readonly patterns: readonly DemoPattern[];
}
export interface AdapterView {
  readonly parameters: readonly { readonly semanticId: string; readonly vstId: number; readonly title: string }[];
  readonly presets: readonly { readonly presetId: string; readonly path: string; readonly sha256: string }[];
}
export interface BuildIdentity { readonly module: string; readonly pluginVersion: string; readonly bundleSha256: string }
export interface Snapshot {
  readonly schemaVersion: 1; readonly generatedBy: { readonly name: 'krate-demo'; readonly version: string };
  readonly plugin: { readonly id: string; readonly name: string; readonly vendor: string; readonly category: string; readonly classId: string; readonly version: string };
  readonly build: BuildIdentity;
  readonly sources: { readonly sidecarSha256: string; readonly patterns: readonly { readonly id: string; readonly sha256: string }[] };
  readonly authoring: AuthoringView; readonly adapter: AdapterView; readonly patterns: readonly DemoPattern[];
}
export interface Sidecar { /* the sidecar schema's shape, read-only; vstId: number, title: string per parameter, file per preset */ }
```

`ParameterValue.index` is the step number (PD16). `MidiEvent` carries `controller?` and `value?`, which a version 1
pattern never holds (the schema refuses them). No authoring type has a `vstId`, `path` or coordinate member. SC-003
checks this with `expectTypeOf` (section 7).

### 3.5 `src/metadata/sidecar.ts` (new)

```ts
export interface LoadedSidecar { readonly sidecar: Sidecar; readonly sha256: string /* sorted-content hash, step 4 */; readonly path: string; readonly presetRoot: string /* absolute */ }
export function readSidecar(file: string): LoadedSidecar;
```

1. It reads the bytes and parses the JSON (not JSON: `sidecar_invalid`).
2. A top-level `schemaVersion` other than 1 is refused `schema_version`, naming the found and expected versions
   (`sidecar schemaVersion 2, this build reads 1`), before the schema runs (FR-009, FR-056).
3. `validateSidecarShape` runs, and any issue is refused `sidecar_invalid` with every issue listed.
4. **The content hash.** `sha256` is `sha256Hex(canonicalJson(sorted))` (`src/project/hash.ts`, `canonical.ts`),
   where `sorted` is the parsed sidecar with `parameters` ordered by `vstId` and `pages`, `features`, `presets` and
   `scenarioHints` ordered by `id` (the same ordinal order as 3.15); list members inside an entry keep their order.
   It is not a hash of the file's bytes. Reason: FR-001 puts it in the snapshot as `sources.sidecarSha256`, and SC-013
   requires that reordering the sidecar's arrays gives the same snapshot bytes; a byte hash would change with the
   order (and with `core.autocrlf`, section 11), so the reorder case could not pass. Any change of content (a
   description, a title, a relation, the order of a relation list) still changes it. The file's own byte hash is a
   lane matter (U6 records the committed file's SHA-256, section 10) and is not this member.
5. **The preset root.** `presetRoot` is resolved against `path.dirname(file)`. The resolved path must lie inside the
   sidecar's plugin directory, `path.dirname(path.dirname(file))` (`plugins/<p>/` for `plugins/<p>/demo/metadata.json`;
   `tests/fixtures/` for the fixture sidecar), tested with `record.ts`'s `isInside` (`record.ts:76-80`,
   `path.relative`, letter case ignored on Windows), first lexically on the resolved paths and then, when the root
   exists, on `fs.realpathSync.native` of both (so a junction out is caught as well). Outside: refused
   `preset_root_outside`, naming the resolved path and the plugin directory. This enforces DS7 and section 6
   ("factory presets are read only from the repo tree, never from `%PROGRAMDATA%`"): a `presetRoot` of
   `../../../../ProgramData/Krate Audio/Profundum` or any `..` chain out of the plugin directory never reaches
   `listPresetFiles`. A missing root is not this refusal: it reaches `listPresetFiles`, which refuses
   `preset_root_missing` (3.7).

`isInside` is module-private in `record.ts` today; G3 moves it to `src/project/paths.ts` (exported, the same body)
and `record.ts` imports it, so both containment checks share one definition. `src/metadata` importing a pure path
helper from `src/project` adds no cycle (PD8).

### 3.6 `src/metadata/join.ts` (new: DS2, FR-023 to FR-026, FR-029)

```ts
export function parameterType(entry: ParameterDumpEntry): ParameterType;
export interface JoinResult {
  readonly parameters: readonly JoinedParameter[]; // VST-ID order; displayFormat still unresolved for tables
  readonly hidden: readonly { readonly vstId: number; readonly title: string }[];
  readonly warnings: readonly string[];
}
export interface JoinedParameter extends Omit<DemoParameter, 'displayFormat'> { readonly vstId: number; readonly title: string; readonly needs: 'values' | 'table' | 'current' }
export function joinParameters(sidecar: Sidecar, dump: readonly ParameterDumpEntry[]): JoinResult;
```

`parameterType` follows DS2 literally: `stepCount === 0` gives `continuous`, then `isList` gives `enumerated`, then
`stepCount === 1` gives `boolean`, else `discrete`.

`joinParameters` refuses, in this order:
1. a sidecar `vstId` naming a hidden entry: `hidden_parameter_mapped`;
2. two sidecar entries with one `vstId`: `duplicate_mapping`, naming both semantic IDs.

Drift (added, removed, renamed) is `drift.ts`'s and runs before the join (3.11), so `joinParameters` only sees a
sidecar in step with the dump.

Per parameter:
- From the dump: `stepCount`, `defaultNormalizedValue`, `units` as `displayUnit`, `canAutomate` as `isAutomatable`,
  `isReadOnly`.
- `values` when 1 ≤ `stepCount` ≤ 256: `valueStrings[i]` with `i / stepCount`.
- An `enumerated` entry with `valueStringsOmitted` is refused `enumeration_unnamed`.
- Duplicate names add one warning: `<id>: value name "<n>" appears <k> times`.
- `needs`:
  - `values` for a stepped type with `values`;
  - else `current` for `isReadOnly`;
  - else `table`.
- From the sidecar: `id`, `name` (default the dump's `title`), `description`, `page`, `section`, the relations, the
  anchors. No member is taken from both sides.
- The dump's `title` is kept on `JoinedParameter` (`title`) for the adapter view's `{semanticId, vstId, title}` entry
  (3.3); it never enters the authoring view.
- `normalizedRange` is the literal `[0, 1]`.

### 3.7 `src/metadata/presets.ts` (new: DS7, FR-030)

```ts
export interface PresetHeader { readonly classId: string; readonly version: number; readonly chunkListOffset: bigint }
export function readPresetHeader(bytes: Uint8Array): PresetHeader | null; // null = not a readable header
export interface PresetFile { readonly relative: string /* '/'-separated */; readonly absolute: string; readonly sha256: string; readonly header: PresetHeader | null }
export function listPresetFiles(presetRoot: string): readonly PresetFile[];
export function joinPresets(sidecar: Sidecar, files: readonly PresetFile[], classId: string):
  { readonly presets: readonly DemoPreset[]; readonly adapter: AdapterView['presets'] };
```

**The header.** It follows `vstpresetfile.h:30-40` and `vstpresetfile.cpp:37-40`:
- the file is at least 48 bytes;
- bytes 0-3 are ASCII `VST3`;
- bytes 4-7 are an int32 LE version;
- bytes 8-39 are 32 ASCII hex characters (the class ID);
- bytes 40-47 are an int64 LE chunk-list offset, which must satisfy 48 ≤ offset < file size (`readChunkList`,
  `vstpresetfile.cpp:265-281`, seeks there).

Anything else returns `null`.

**Listing.**
- A missing or non-directory `presetRoot` is refused `preset_root_missing`, naming the resolved path.
- The walk takes every `*.vstpreset` below the root, recursively.
- Each entry is checked with `fs.lstatSync`. A link or junction is skipped and not followed. The preset tree is the
  repo's, so no link is expected; the bundle walk is where links refuse (3.9).
- `relative` uses `/`.
- `name` is the file stem.
- `category` is the first path segment below the root, or `""` for a file directly in the root. The schema's `category`
  allows `""` for that case.

**Joining.** Unmatched files and entries are drift (3.11), checked before the join. After that, in this order:
- two sidecar presets naming one `file` are refused `duplicate_preset_file`, naming both preset IDs and the file
  (FR-030: "each file must be named by exactly one sidecar preset"; without it the adapter view would map two IDs to
  one path and the authoring view would list one file twice under two names). The compare is exact on the
  `/`-separated relative string; a case variant of a listed file matches no listing entry and is already drift
  (`preset_removed` plus `preset_added`). This is the preset counterpart of the parameters' `duplicate_mapping`
  (3.6);
- a `null` header is refused `preset_unreadable`;
- a header class ID unequal to the loaded `classInfo.classId` is refused `foreign_preset` (exact string compare; both
  are 32 upper-case hex characters, `results.md` P1-10).

### 3.8 `src/metadata/patterns.ts` (new: DS11, FR-031)

```ts
export interface LoadedPatterns { readonly patterns: readonly DemoPattern[]; readonly sources: readonly { readonly id: string; readonly sha256: string }[] }
export function loadPatterns(dir: string): LoadedPatterns;
export const DEFAULT_PATTERN_DIR: string; // fileURLToPath(new URL('../../patterns/', import.meta.url))
```

Per `*.json` file, in name order:
1. version check (`schema_version`);
2. `validatePatternShape` (`pattern_invalid`);
3. the file name must be `<id>.json` (`pattern_file_name`);
4. times are non-decreasing and every `timeMs ≤ durationMs`;
5. per `(channel, note)`, a `noteOn` while the note sounds is refused, and so is a `noteOff` with no sounding note;
6. at the end no note may sound.

Each violation is `pattern_invalid`, naming the file, the event index and the rule. Then
`expandMidi([{ kind: 'sequence', events }], { sampleRate: 48000 })` (`midi.ts:138-161`) must not throw. Any throw is
rethrown as `pattern_invalid` with the adapter error's name. Phase 5's `MidiForm` (`midi.ts:18-22`) names the
`sequence` form. 48 kHz is used only to run the expansion; nothing is rendered.

### 3.9 `src/metadata/bundle-hash.ts` (new: DS4)

```ts
export function bundleSha256(bundlePath: string): string;
```

- For a file: `hashFile`-style streaming SHA-256 of the file (`src/project/hash.ts`).
- For a directory:
  1. `rootReal = fs.realpathSync.native(bundlePath)`, taken once. Whatever lies ABOVE the bundle (a junction or a
     `subst` drive on the way to it, a lower-case drive letter, an 8.3 short temp path such as
     `C:\Users\RUNNER~1\...` on a CI runner) is resolved here and is not refused: DS4 refuses links inside the
     bundle only.
  2. Walk depth-first with `fs.readdirSync(dir, { withFileTypes: true })`, joining each entry's relative path to
     `bundlePath` as given.
  3. For each entry, refuse `bundle_link_refused`, naming the path, when:
     - `fs.lstatSync(p).isSymbolicLink()` is true. Node reports a Windows junction as a symbolic link (measured this
       session on Node v24.23.0: a junction made with `fs.symlinkSync(t, l, 'junction')` gives `isSymbolicLink()`
       `true`); or
     - `fs.realpathSync.native(p)` is not inside `rootReal` by `isInside` (`src/project/paths.ts`, moved from
       `record.ts:76-80`; `path.relative`, letter case ignored on Windows). This is the same idiom as `record.ts`'s
       `checkContained` (`:86-99`): realpath on the root and on the entry, then containment, never a string compare
       of a realpath with a joined path.

     A string compare is not used because `realpathSync.native` returns the on-disk case and the long form: measured
     this session, `f:\projects\iterum\apps\krate-demo` → `F:\projects\iterum\apps\krate-demo`; the repo's VS Code
     sessions use `f:/`, and `os.tmpdir()` can be an 8.3 short path. A string compare would refuse every plain bundle
     reached that way.
  4. Collect regular files as `<relative with '/'>\t<bytes>\t<sha256>\n`. The relative path is taken from the walk
     (the names `readdirSync` returns under `bundlePath`), so it does not depend on the case or form of the prefix.
  5. Sort by `Buffer.compare` of the UTF-8 relative paths (ordinal UTF-8 order).
  6. Concatenate and hash.

A Windows junction made by `fs.symlinkSync(target, link, 'junction')` is the gate's plant (`tests/helpers/temp-dir.ts:84-91`).

### 3.10 `src/metadata/references.ts` (new: FR-011, FR-032)

```ts
export function checkIdentifiers(view: AuthoringView): void; // duplicate_id naming both entries (kind + id)
export function checkReferences(view: AuthoringView): void;   // unknown_reference { entry, field, id }; page_cycle
```

The rules are exactly FR-032's list:
- `parentPageId` chains are walked with a visited set; a cycle or a self-reference is refused `page_cycle`;
- a parameter's `page` must list that parameter in its `parameterIds`.

The grammar itself is the schema's: the views are validated before these run.

### 3.11 `src/metadata/drift.ts` (new: FR-033)

```ts
export function driftFindings(sidecar: Sidecar, dump: readonly ParameterDumpEntry[], presetFiles: readonly PresetFile[]): readonly DriftFinding[];
export function formatDrift(findings: readonly DriftFinding[]): string; // one line per finding: '<kind>: <detail>'
```

- `parameter_added`: non-hidden dump entries with no sidecar `vstId`. The detail is `ParamID <n> "<title>"`.
- `parameter_removed`: sidecar `vstId`s missing from the dump.
- `parameter_renamed`: `title` unequal.
- `preset_added`: files no sidecar preset names.
- `preset_removed`: sidecar `file`s not in the listing.

Findings are sorted by kind, then VST ID or file. A non-empty list is refused `drift`, with the findings as data.
`driftFindings` takes no class ID and never yields `class_mismatch`: that finding is decided at the dump session's open
and raised on its own (3.1, 3.16 steps 2 and 3).

### 3.12 `src/metadata/display.ts` (new: DS3, FR-027, FR-028)

```ts
export const TABLE_POINTS: readonly number[]; // [0, 0.1, ..., 1] computed as i / 10
export interface SamplingResult {
  readonly tables: ReadonlyMap<number /* vstId */, Extract<DisplayFormat, { kind: 'table' }>>;
  readonly resets: number;
}
export async function sampleDisplayTables(
  session: HostAdapter, parameters: readonly JoinedParameter[], d0: readonly ParameterDumpEntry[],
): Promise<SamplingResult>;
```

The algorithm (FR-028), over the parameters with `needs === 'table'` in VST-ID order:

1. Subscribe with `session.onEvent` (`adapter.ts:381-383`). Increment a counter while `counting` is true for the
   methods `plugin.restart` and `plugin.edit` (`types.ts:215-224`).
2. For a parameter `p`:
   1. Note `before` (from D0, or from D1 once a reset has happened).
   2. Set `counting = true`; reset the counter.
   3. For each point, `setParameter(p.id, v)`, then `getParameterDisplay(p.id)`, and record `valueString`.
   4. Do the same at `p.defaultNormalizedValue` for `default`.
   5. Set `counting = false`.
3. If the counter is greater than 0, call `resetToKnownState()`. After the run's first reset, take
   `D1 = listParameters()` before any further set. If the counter is 0, call `setParameter(p.id, before)`.
4. After the last parameter, `final = listParameters()`.
5. Check:
   - with no reset, `|final − D0| ≤ 1e-9` on `value` for every entry;
   - with a reset, `|D1 − D0| ≤ 1e-6` and `|final − D1| ≤ 1e-9`.
   Otherwise refuse `baseline_not_restored` with `{ parameters: [{vstId, title, expected, found}], against: 'D0' | 'D1' }`.

Events that arrive while `counting` is false are ignored, including those the reset itself provokes. A read-only
parameter never reaches this function (`needs === 'current'`), so no `param.set` is sent for it (Phase 5 FR-036).

### 3.13 `src/metadata/views.ts` (new: FR-002, FR-037)

```ts
export function authoringView(snapshot: Snapshot): AuthoringView; // returns snapshot.authoring after validateAuthoringViewShape; throws snapshot_invalid otherwise
export function adapterMaps(snapshot: Snapshot): { readonly parameterMap: ParameterIdMap; readonly presetMap: PresetPathMap };
```

`ParameterIdMap` and `PresetPathMap` come from `src/host/types.ts:16-17`. `vstId` is branded through the host module's
`VstParamId` constructor (`types.ts:11`). The result type-checks as `HostSessionOptions['parameterMap']` and
`HostSessionOptions['presetMap']` (SC-017).

### 3.14 `src/metadata/diff.ts` (new: FR-038)

```ts
export type ChangeEntity = 'plugin' | 'parameter' | 'preset' | 'page' | 'feature' | 'hint' | 'pattern';
export interface ChangeLine {
  readonly entity: ChangeEntity; readonly change: 'version' | 'bundle' | 'added' | 'removed' | 'renamed' | 'changed' | 'schema';
  readonly id?: string; readonly member?: string; readonly from?: string; readonly to?: string;
}
export type OldSnapshot = { readonly ok: true; readonly snapshot: Snapshot } | { readonly ok: false; readonly reason: string };
export function readOldSnapshot(bytes: Uint8Array): OldSnapshot; // never throws
export function diffSnapshots(old: OldSnapshot, next: Snapshot): readonly ChangeLine[];
export function formatChanges(lines: readonly ChangeLine[]): string; // 'no change\n' for []
```

- **The old snapshot is read with its full check, tolerantly.** `readOldSnapshot` applies `readSnapshot`'s checks
  (3.15) to bytes and returns a reason instead of throwing:
  - `not JSON` (UTF-8 decode or `JSON.parse` failed);
  - `version <n>, this build reads 1` (`schemaVersion` not 1, checked before the schema);
  - `schema-invalid (<k> issues; first: <keyword> at <instancePath>)` (version 1 but `validateSnapshotShape` reports
    issues: a hand-edited file, or one truncated by the I/O fault PD9 admits).

  For any reason, `diffSnapshots` returns one line, `schema: old snapshot <reason>; not compared`, and compares
  nothing, so no member of an unchecked contract is ever walked (no `TypeError` from a missing `adapter`, no
  `SyntaxError` escaping the command). FR-038's "an old snapshot of another `schemaVersion` prints that fact and
  compares nothing" is the `version` case; the other two extend it to every read that fails the contract's check.
  `MetadataProvider.diff` takes the `OldSnapshot` (3.17).
- Parameters are matched by VST ID (from `adapter.parameters`):
  - a changed semantic ID (`adapter.parameters[].semanticId`), plugin title (`adapter.parameters[].title`, 3.3) or
    `name` (authoring view) is `renamed`, one line naming the member and both values. The plugin title is read from
    the adapter view, so a title change is seen even when the sidecar's own `name` is unchanged (FR-038);
  - otherwise each differing member is one `changed` line with `member` from FR-038's list (`type`, `stepCount`,
    `default`, `flags` for `isAutomatable` / `isReadOnly`, `unit`, `value names`, `display table`, `page`, `section`,
    `description`, `relations`, `anchors`).
- Presets are matched by ID. `file hash` comes from the adapter view; also compared are `tags`, `description` and
  `use cases`.
- Pages, features, hints and patterns are matched by ID and compared on their canonical JSON.
- Line forms: `plugin version: <a> -> <b>`, `bundle: <a> -> <b>`, `parameter changed: <id>: default 0.5 -> 0.25`,
  `preset added: <id>`.
- `MetadataProvider.diff` returns the array.

### 3.15 `src/metadata/snapshot.ts` (new: FR-034, FR-052, FR-056)

```ts
export function buildSnapshot(parts: { /* plugin, build, sources, authoring, adapter, patterns */ }): Snapshot;
export function serializeSnapshot(snapshot: Snapshot): string; // canonicalJson(snapshot) + '\n'
export function readSnapshot(file: string): Snapshot; // schema_version naming n and 1; snapshot_invalid with the issues
```

**Ordering.** `buildSnapshot` orders parameters by VST ID; pages, features, presets, hints and patterns by ID
(`localeCompare` is not used; JS `<` on strings is ordinal UTF-16, which equals code-point order for these ASCII IDs).
List members inside an entry keep the sidecar's order. They are prose-ordered: SC-013's "reordering the sidecar's
arrays gives the same bytes" reorders the top-level arrays, and the test says so. The whole snapshot is compared,
`sources.sidecarSha256` included: that member is the sidecar's sorted content hash (3.5), so it is unchanged by the
reorder, and the test asserts it is equal and that editing one description changes it.

**Reading.** `readSnapshot(file)`: bytes, then `JSON.parse` (not JSON: `snapshot_invalid`), then `schemaVersion`
(not 1: `schema_version`, message `snapshot schemaVersion <n>, this build reads 1`, before the schema runs), then
`validateSnapshotShape` (any issue: `snapshot_invalid` listing every issue with keyword and instance path).

**Writing.** `canonicalJson` (`src/project/canonical.ts`) sorts object keys. The snapshot carries no timestamp, PID or
session path. `generatedBy` is `thisTool()` (PD9).

### 3.16 `src/metadata/generate.ts` (new: FR-020 to FR-039, FR-050)

```ts
export interface GenerateOptions {
  readonly hostExe: string; readonly modulePath: string; readonly sidecarPath: string;
  readonly patternDir: string; readonly workDir: string;
  readonly launcher?: HostLauncher; readonly clock?: Clock; readonly env?: NodeJS.ProcessEnv; readonly timeouts?: Partial<HostTimeouts>;
}
export interface GenerateResult {
  readonly snapshot: Snapshot; readonly build: BuildIdentity;
  readonly report: string; readonly warnings: readonly string[];
}
export async function generate(options: GenerateOptions): Promise<GenerateResult>;
```

Sequence:

1. `readSidecar` (including `preset_root_outside`), `loadPatterns`, `listPresetFiles`.
2. **Dump session.** `openHostSession({ hostExe, modulePath, classId: sidecar.plugin.classId, parameterMap: { entries: [] },
   presetMap: { entries: [] }, workDir: <work>/dump, recordDir: <work>/dump, launcher, clock, env, timeouts })`.
   Take `dump = listParameters()` and `info = pluginInfo()`, then `shutdown()` in `finally`.
   **A sidecar for another plugin.** The real host looks the sidecar's class up and, when the module lacks it, refuses
   `plugin.load` with `class_not_found` and the message `no audio module class <id> in the module; its audio module
   classes: <ids>` (`apps/krate-demo/host/src/plugin_session.cpp:195-207`; the name is in `src/host/errors.ts:5`), so
   `openHostSession` rejects with a `HostAdapterError` of that name. `generate` catches exactly that error from the
   dump session's open and rethrows it as `MetadataError('class_mismatch', 'class_mismatch: sidecar <sidecar classId>;
   module <the host message's class list, or the whole host message when it has no list>', { findings: [one
   class_mismatch DriftFinding], hostError: 'class_not_found' })`. Every other `HostAdapterError` passes through
   unchanged (section 3). This is how the spec's edge case "a sidecar for another plugin → `class_mismatch`" (spec
   :898) is reached against a real host.
3. `info.classInfo.classId !== sidecar.plugin.classId` is also refused `class_mismatch`, naming both. With the sidecar
   schema's upper-case pattern (3.3) and the host's case-insensitive match, a real host that loaded the class returns
   the same 32 characters, so this check is a guard against a host that loaded some other class; a fake host
   scripting a different `classInfo` reaches it. `class_mismatch` is raised on its own, before the drift list (3.1).
4. `driftFindings` (refuse `drift`), `joinParameters`, `joinPresets` (including `duplicate_preset_file`).
5. Build the authoring view and the adapter view.
6. `validateAuthoringViewShape`, `checkIdentifiers`, `checkReferences`.
7. **Sampling session**, only if some parameter `needs === 'table'`: the same call with
   `parameterMap = adapterMaps(...)`'s map and the work directory `<work>/sampling`. Inside, `d0 = listParameters()`
   (PD14), compared with `dump` on `id`, `title`, `units`, `stepCount`, `defaultNormalizedValue`, `flags`,
   `valueStrings` and `value` (≤ 1e-9); any difference refuses `dump_unstable`, naming the parameters. Then
   `sampleDisplayTables`, then `shutdown()` in `finally`.
8. Fill the display formats; `bundleSha256(modulePath)`; `build = {module: path.resolve(modulePath), pluginVersion:
   info.classInfo.version, bundleSha256}`.
9. `buildSnapshot`, then `validateSnapshotShape` (any issue refuses `snapshot_invalid`; FR-012's bounds are the
   schema's, so an over-long title surfaces here naming the instance path).
10. Report (FR-039):
    - `plugin: <name> (<vendor>) class <classId> version <v>`
    - `parameters: <n> (continuous a, discrete b, boolean c, enumerated d)`
    - `hidden, left out: ParamID 4 "Pitch Bend", ...`
    - `pages <n>, features <n>, presets <n>, hints <n>, patterns <n>`
    - one `warning: ...` line per warning

The two sessions never overlap: the second opens after the first's `shutdown()` resolved. A `HostAdapterError` from
either session ends `generate` with that error (`host_crashed`, `host_hung` and the rest; Phase 5 FR-091), except the
dump-open `class_not_found` of step 2. Nothing outside `workDir` is written.

**Every session is shut down whatever the outcome (FR-020).** Each session's body is a `try` whose `finally` awaits
`shutdown()`, so a refusal raised inside the session (`dump_unstable`, `baseline_not_restored`, an
`UnknownParameter`) and a refusal raised after the dump session closed (`class_mismatch` of step 3, `drift`, the
reference checks) all leave no host running. A `shutdown()` after a crash or hang returns the session's outcome
without sending anything (`adapter.ts:358-369`: it acts only while the client is alive and the session not ended),
and a failed open ends the host it started (`openHostSession`'s contract, `adapter.ts:651-656`), so the step-2 open
failures need no `shutdown()`. An error thrown by `shutdown()` itself never replaces the refusal that caused it (the
first error wins). The gate proves it per outcome (7.2, `metadata-generate.test.ts`).

### 3.17 `src/metadata/index.ts` (filled: FR-050)

```ts
export interface MetadataProvider {
  readonly component: 'metadata';
  generate(options: GenerateOptions): Promise<GenerateResult>;
  readSnapshot(path: string): Snapshot;
  adapterMaps(snapshot: Snapshot): { readonly parameterMap: ParameterIdMap; readonly presetMap: PresetPathMap };
  authoringView(snapshot: Snapshot): AuthoringView;
  diff(old: OldSnapshot, next: Snapshot): readonly ChangeLine[];
  loadPatterns(dir: string): LoadedPatterns;
}
export function createMetadataProvider(): MetadataProvider;
export { readOldSnapshot } from './diff.ts';
export type { /* the types of 3.4, GenerateOptions, GenerateResult, ChangeLine, OldSnapshot, LoadedPatterns, DriftFinding */ };
export { MetadataError } from './errors.ts';
```

The doc comment keeps the responsibility line, now without "defines its operations".

### 3.18 `src/host/` additions (FR-021)

`types.ts`:

```ts
export interface PluginInfo {
  readonly classInfo: { readonly name: string; readonly vendor: string; readonly version: string; readonly sdkVersion: string;
                        readonly category: string; readonly classId: string; readonly controllerClassId: string };
  readonly parameterCount: number;
  readonly buses: WirePluginLoadResult['buses']; // re-declared structurally, not imported from protocol.ts if types.ts must stay protocol-free
}
export interface ParameterDisplay { readonly value: number; readonly valueString: string }
```

`index.ts`'s `HostAdapter` gains `pluginInfo(): PluginInfo` and
`getParameterDisplay(semanticParameterId: string): Promise<ParameterDisplay>`. Both types are re-exported.

`adapter.ts`:
- `open()` keeps the `plugin.load` result in `#pluginInfo` (`adapter.ts:217`).
- `pluginInfo()` throws `Error('the session holds no plugin: it did not finish opening')` before that, as
  `resetToKnownState` does for the baseline (`:274-278`).
- `getParameterDisplay` resolves the ID through `#vstId` (`:397-407`), so an unknown ID throws `UnknownParameter`
  before any request. It returns `{ value, valueString }` of `param.get` (`protocol.ts:123`).

`getParameter`, `PluginControl`, the protocol and the lock file do not change. Neither new type has a `VstParamId`
member (Phase 5 SC-031).

### 3.19 `src/project/` changes (FR-052 to FR-054)

- **`kinds.ts`.**
  - `PartName` gains `'replay-map'`; `PART_SOURCES` is added (PD4).
  - `KindRule.narrowedBy` and every `narrowedBy:` member are removed (`:23`, every row).
  - `REPLAY_INPUTS` becomes `[part('segment-replay'), part('replay-map'), whole('plugin-build')]` (`:30-31`, DS9), with
    its comment rewritten.
- **`parts.ts`.** Gains `snapshotPartFingerprint` (PD5).
- **`staleness.ts`.**
  - `EvaluationContext.snapshot` (PD6).
  - `partProblem` (`:85-107`) reads `PART_SOURCES[name]`:
    - the key is appended only when `keyed`;
    - at record time the gate entry is `source` (`plugin-metadata` recorded and current, else `plugin-metadata not
      recorded` / its verdict);
    - the fingerprint comes from `partFingerprint(ctx.demo)` or `snapshotPartFingerprint(ctx.snapshot)`;
    - the reason strings: a `demo-file` part keeps Phase 4's form unchanged (`part segment-replay:<id> changed`,
      `staleness.ts:92`, :101, :104; Phase 4 tests such as `staleness.test.ts:157` stay as they are). A
      `plugin-metadata` part is prefixed with its source kind from `PART_SOURCES`, giving SC-014's literal reason
      `plugin-metadata part replay-map changed`, and likewise `plugin-metadata part replay-map absent` /
      `unreadable` / `version <n>, reads 1` (PD5).
  - `inputRefusal`'s record-time pattern (`record.ts:172`, `/^part \S+ (?:absent|unreadable)$/`) becomes
    `/^(?:plugin-metadata )?part \S+ (?:absent|unreadable|version \S+, reads 1)$/`, so an unusable snapshot part is
    `E_PART_UNUSABLE` as an unusable demo-file part is.
- **`record.ts`.**
  - `inputRecords` (`:213-234`) writes the PD7 form for a `plugin-metadata` part, with `snapshotSha256` set to the
    current `plugin-metadata` entry's `sha256`.
  - `checkPluginMetadata` (PD8) runs at `:262`.
  - The context gains the snapshot.
- **`status.ts`.** `evaluationContext` reads the snapshot (PD6).
- **`trace.ts`.** `inputNode` (`:34-48`) handles the PD7 form.
- **`index.ts`.** `TraceNode.snapshotSha256?`.
- **`manifest.ts`.**
  - `InputRecord` gains the third form; `normalizeInput` handles it.
  - Exported `writeFileAtomic` and `thisTool` (PD9).
- **`errors.ts`.** The three codes of PD8.

### 3.20 `src/cli/` changes (FR-051, FR-057)

- **`usage.ts`.**
  - `METADATA_USAGE = 'Usage: krate-demo metadata <projectDir> --host <krate_demo_host.exe> --sidecar <metadata.json>'`.
  - `CommandName` gains `'metadata'`.
  - `ParsedCommand` gains `{ sub: 'metadata'; projectDir; host; sidecar }`.
  - `parseCommand` uses `parseArgs({ strict: true, options: { host: { type: 'string' }, sidecar: { type: 'string' } } })`
    (Node `util.parseArgs`, https://nodejs.org/docs/latest-v24.x/api/util.html).
  - These are usage errors: a missing `--host` (`missing --host <exe>`), a missing `--sidecar`, an extra positional and
    an unknown option.
- **`metadata.ts`** (new):

  ```ts
  export interface MetadataDeps { readonly launcher?: HostLauncher; readonly clock?: Clock }
  export async function metadataCommand(args: readonly string[], io: CliIo, deps?: MetadataDeps): Promise<ExitCode>;
  ```

  It parses with `parseCommand('metadata', args)` (a `UsageError` gives exit 2, the message and the usage line on
  stderr). It opens the project (`openProject`, Phase 4) and reads `manifest.plugin.module`. It makes
  `work = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-metadata-'))` with `dump/` and `sampling/`, then calls
  `generate({ ..., patternDir: DEFAULT_PATTERN_DIR, env: io.env, ...deps })`. Then the PD9 write order. The old
  snapshot is read in PD9 step 1, before any `.tmp` is written or any rename overwrites it: when
  `metadata/plugin-metadata.json` exists, its bytes go through `readOldSnapshot` (3.14), which never throws, and the
  change list is `diffSnapshots(old, snapshot)`; an old file that is not JSON, of another version or schema-invalid
  gives the single `schema: old snapshot <reason>; not compared` line and the generation proceeds (it replaces the
  file). Then on stdout the report, the change list (only when an old snapshot existed) and `work directory: <path>`.

  Exit codes:
  - 0 on success;
  - 1 for a `MetadataError`, `HostAdapterError` or `ProjectError`, with `krate-demo metadata: <name_ or code>:
    <message>` and `work directory: <path>` on stderr;
  - 2 for a usage error.

  The work directory is never removed by the command (FR-051).
- **`run.ts`.** `if (first === 'metadata') return metadataCommand(rest, io);` sits before the generic branch. `runCommand`
  keeps `init` / `status`.
- **`help.ts`.** One line after `init`:
  `metadata <projectDir> --host <exe> --sidecar <file>   generate or regenerate the plugin metadata snapshot`.
  The stub lines are unchanged (FR-059 of Phase 4).

### 3.21 Data files

- **`apps/krate-demo/patterns/`** holds three plugin-neutral patterns (G6), each `schemaVersion` 1:
  - `pattern.single_low_note.json`: one note 36, held 4 s, in 5 s;
  - `pattern.repeated_low_notes.json`: eight 250 ms notes on 36, a 500 ms grid;
  - `pattern.low_octave_walk.json`: 36, 48, 43, 41 as quarter notes at 120 BPM, each closed before the next.

  The Profundum hints name only these.
- **`apps/krate-demo/tests/fixtures/metadata/fixture-sidecar.json`** (FR-063):
  - `plugin {id: "fixture", classId: "E6E4FE57C136AA06A827A45704697E0B"}` (`fixture_ids.h`, `kFixtureProcessorUID`);
  - `presetRoot: "fixture-presets"`;
  - two parameters, `{id: "output.gain", vstId: 0, title: <the fixture's Gain title>}` and
    `{id: "output.bypass", vstId: 1, title: <Bypass title>}`, titles copied from `fixture_controller.cpp:234-237`;
  - one page, one feature, no preset, no hint.

  `fixture-presets/.gitkeep` is the only file in its directory.
- **`plugins/profundum/demo/metadata.json`** (FR-060, PD13, PD15), drafted from `MANUAL.md` and the parameter titles
  registered in `plugins/profundum/src/parameters/*.h` (read only):
  - 91 parameters;
  - five pages, the three tabs with `parentPageId: "page.advanced"`;
  - features, one per manual area of FR-060;
  - 73 presets, with `description` from the Factory Library row's comment, `tags` from the category and the comment,
    and `useCases[0]` the capability named first;
  - hints, each with `relatedFeatureIds`;
  - an anchor on every description-bearing entry.

  `presetRoot` is `../resources/presets`.

---

## 4. Contracts

| Contract | Version | Written by | Read by | Where the version is checked |
|---|---|---|---|---|
| Snapshot `metadata/plugin-metadata.json`, `urn:krate-demo:plugin-metadata:v1` (new) | `schemaVersion` 1 | `generate` + `metadataCommand` | `record.ts` `checkPluginMetadata` (PD8); `readSnapshot` (3.15); `readOldSnapshot` + `diffSnapshots` (3.14); `parts.ts` `snapshotPartFingerprint` through `evaluationContext` on every `status` / `record` evaluation (PD5, PD6) | `checkPluginMetadata` before the schema; `readSnapshot` before the schema; `readOldSnapshot` applies `readSnapshot`'s checks (JSON, version, schema) and `diffSnapshots` reports any failure and compares nothing; `snapshotPartFingerprint` checks the version before the fingerprint and returns `version <n>` (the replay entries read not current, naming both versions) |
| Authoring view, `urn:krate-demo:plugin-metadata:v1:authoring-view` (new) | rides the snapshot's | `generate` | `authoringView()` | Through the snapshot's check; `authoringView()` validates the view again on its own |
| Sidecar, `urn:krate-demo:plugin-sidecar:v1` (new) | `schemaVersion` 1 | a person | `readSidecar` (3.5) | `readSidecar`, first step of `generate` |
| MIDI pattern, `urn:krate-demo:midi-pattern:v1` (new) | `schemaVersion` 1 | a person | `loadPatterns` (3.8) | per file, first step |
| `plugin-build.json`, `urn:krate-demo:plugin-build:v1` | 1, unchanged | `metadataCommand` (first real writer) | `record.ts` `checkPluginBuild` (`:115-152`) | unchanged |
| Project manifest, `urn:krate-demo:project:v1` | 1, extended in place (PD7) | `ProjectManager` | `readManifest` | unchanged (`schemaVersion` const 1, `readManifest`) |
| Host protocol v1 | unchanged (26 methods, `host-protocol.lock.json`) | host | `HostAdapter` | unchanged (Phase 5 FR-082) |

No demo-file schema exists or changes in this phase. The Presentation API wire schemas are referenced (`elementId`,
`segmentId`) and not changed.

---

## 5. Dependencies

No new package, no new tool, no model, speech or MCP SDK (S1; `tools/lint-demo-no-ai.js` stays green).

| Dependency | Version | Use | Docs |
|---|---|---|---|
| Node.js | v24 (`v24.23.0` on the dev box, Phase 5 `records/start.md`) | `fs.mkdtempSync`, `fs.lstatSync`, `fs.realpathSync.native`, `fs.readdirSync({ withFileTypes })`, `os.tmpdir`, `crypto.createHash('sha256')`, `util.parseArgs` strict, `Buffer.compare`, `DataView` int32 / BigInt64 LE | https://nodejs.org/docs/latest-v24.x/api/fs.html, /os.html, /crypto.html, /util.html |
| Ajv | 8.20.0 (`apps/krate-demo/package.json`, `contracts/package.json`) | `Ajv2020`, `strict: true`, `addSchema`, `$ref` by `$id` | https://ajv.js.org/api.html, https://ajv.js.org/strict-mode.html, https://ajv.js.org/guide/combining-schemas.html, https://ajv.js.org/json-schema.html (`maxLength` in code points) |
| vitest | 5.1.2 (the package's pin) | `expectTypeOf`, `vi.useFakeTimers` (through `clock`), the two configs | https://vitest.dev/api/expect-typeof.html, https://vitest.dev/api/vi.html |
| TypeScript / typescript-eslint / eslint | 6.0.3 / 8.76.0 / 10.17.0 (the package's pins) | strict typecheck, `--max-warnings 0` | unchanged |
| VST3 SDK (vendored) | `extern/vst3sdk` | facts only, no code: preset header `vstpresetfile.h:30-40`, `vstpresetfile.cpp:37-40`, :265-281; `String128` `vsttypes.h:79`; `PClassInfo2` sizes `ipluginbase.h:134-135`, :238; `kIsList` `ivsteditcontroller.h:88`; `StringListParameter` steps `vstparameters.cpp:225-262` | vendored files |

---

## 6. Safety design

- **Where plugins come from.** Only the manifest's `plugin.module`. `init` recorded it and refuses system VST3 folders
  (Phase 4 FR-017). `openHostSession` refuses it again through `checkModulePath` before spawning (`adapter.ts:658-659`).
  The opt-in cases take the fixture from `KRATE_DEMO_FIXTURE_VST3` and Profundum from `KRATE_DEMO_PROFUNDUM_VST3`, both
  build-tree paths.
- **Settings.** Each host session runs with `APPDATA` and `USERPROFILE` in Phase 5's marked temporary session directory
  (`createSessionDir` / `sessionEnv`, `adapter.ts:670-675`), removed when the session ends. No editor is opened, so the
  remembered zoom and the update check (which runs only from `didOpen`, `plugins/profundum/src/controller/
  controller.cpp:900-928`, P1-23) are never touched. `%PROGRAMDATA%` is never read: presets come from the repo tree
  (DS7), and `readSidecar` enforces it by refusing a `presetRoot` that resolves (lexically or through a junction)
  outside the sidecar's plugin directory (`preset_root_outside`, 3.5).
- **Where files are written.**
  - The command writes only the project's `metadata/plugin-build.json`, `metadata/plugin-metadata.json` and
    `project.json`, plus its fresh `mkdtemp` work directory under `os.tmpdir()`.
  - Gate tests use `useTempDir` (`tests/helpers/temp-dir.ts`) for projects, preset trees, bundles, placeholder host
    executables and work directories. They also remove every `krate-demo-metadata-*` work directory a command call
    printed.
  - SC-015 runs `git status --porcelain -- apps/krate-demo plugins` before and after and compares the two.
  - Opt-in tests write the same way. Their evidence goes only to `KRATE_DEMO_METADATA_EVIDENCE_DIR` (PD17).
- **What the generator does to a plugin.**
  - The dump session loads, dumps and shuts down.
  - The sampling session sets and reads parameters, possibly restores with its own captured state, and is discarded.
  - Neither session processes audio, loads a preset or opens a window (DS15). Lane P6's SC-017 check `loadPreset` runs
    in the opt-in test's own third session, not in `generate`.
- **Stopping the host.** Each session is closed with `shutdown()` in a `finally`. A crash, hang or refusal is the
  Phase 5 outcome; it propagates and nothing is written (PD9).
- **No network.** No new module; `check:no-ai` scans the new code (FR-074).
- **Never touched by a test.** The system VST3 folders, the real settings, `%PROGRAMDATA%\Krate Audio`, the user's
  host, an installed plugin, an audio device, the network, the desktop and CI.

---

## 7. Test plan

Every vitest gate file is under `apps/krate-demo/tests/unit/` and runs in the ORCH lane (`npm test`, none skipped,
`source-scan.test.ts` forbids `.skip` / `.only` / `.todo` / `skipIf` / `runIf`).
- Fake-host cases use `fakeLauncher()` (`tests/helpers/fake-host-process.ts:76`) over `FakeHostCore`. Replies are
  scripted with `on(method, handler)` and notifications sent with `notify` (`fake-host-core.ts:149-165`).
- The host executable is a placeholder file in the temp directory, because `openHostSession` hashes it
  (`adapter.ts:665`).
- The module is a temp `.vst3` directory.
- Floats are compared with tolerances (1e-9, 1e-6), never as bit-exact digests.

`tests/helpers/metadata-fixtures.ts` (new) builds dump entries, sidecars, preset files with a chosen header, and
snapshot pairs. It is used by the files below.

### 7.1 Contract tests (`node --test`, ORCH; `npm run test:contracts`)

| File | Cases | Assertion |
|---|---|---|
| `contracts/plugin-metadata/plugin-metadata-contract.test.mjs` | Ajv2020 strict compiles the three schemas plus `../presentation/common.schema.json` and `../midi-pattern/midi-pattern.schema.json` (loaded through `createRequire` from the orchestrator package, as `contracts/project/project-contract.test.mjs` does); the valid snapshot, authoring view and sidecar fixtures pass; a `MUTATIONS` table applies JSON-pointer edits to a valid fixture and expects `{keyword, instancePath}` | FR-013's list: planted `vstId` / integer `id` / `index` / `x` / `y` / `width` / `height` / `rect` / `path` / `file` at each level of SC-003 (PD16 for values) → `additionalProperties` or `type`; unknown `type` → `enum`; `schemaVersion` 2 → `const` (SC-010); a 513-code-point description → `maxLength`, and a 64-emoji name passes while 65 fails (code points, PD12); missing `displayUnit` / `displayFormat` / `normalizedRange` → `required`; `normalizedRange [0, 2]` → `const`; a stepped parameter without `values` → `required` (snapshot and authoring view); one ID per DS1 refusal (9 segments, 129 chars, a 49-char segment, `a__b`, `a_`, `Main`, `knob_117`, `x12_y40`, `harmonic.h2`, `at_80_40`, `decade1`) → `pattern`; `osc2`, `env_12_mode` accepted (SC-011); `scenarioHints: []` valid in snapshot and sidecar (SC-007); a lower-case sidecar `plugin.classId` → `pattern` (3.3); an `adapter.parameters` entry without `title` → `required` |
| `contracts/midi-pattern/midi-pattern-contract.test.mjs` | valid fixture; `controlChange` event; `pitchBend` event; `noteOn` velocity 0; channel 16; note 128; `durationMs` 600001; `schemaVersion` 2 | `oneOf` / `maximum` / `const` per row (SC-010, SC-012 schema half) |
| `contracts/project/project-contract.test.mjs` (extended) | a manifest with the `replay-map` form; one with the demo-file form; a `replay-map` form carrying `demoFileSha256`; the schema's `schemaVersion` is `const: 1`; the schema's top-level and entry `properties` hold no `sidecar` or `host` member | SC-027, SC-023 (schema half) |

### 7.2 vitest gate files (ORCH)

| File | Test names (abbreviated) | FR / SC | Assertion strategy |
|---|---|---|---|
| `host-plugin-info.test.ts` | `pluginInfo returns the plugin.load result as sent`; `getParameterDisplay returns value and valueString`; `getParameterDisplay of an unknown ID throws UnknownParameter and sends nothing`; `neither type has a VstParamId member` | FR-021, SC-018, SC-005 (gate) | fake `plugin.load` scripted with a distinct `classInfo`; `received[]` has no `param.get` after the unknown-ID call; `expectTypeOf<PluginInfo>` / `<ParameterDisplay>` have no `VstParamId`-typed key; `Parameters<HostAdapter['getParameterDisplay']>[0]` is `string`; Phase 5's `host-api-types.test.ts` unchanged and green |
| `metadata-schemas.test.ts` | `the five schemas compile strict`; `code points, not UTF-16 units`; `validateSidecarShape refuses knob_117, x12_y40 and Main as a parameter id, each with keyword pattern` (SC-011, vitest half); `readSidecar of a schemaVersion 2 sidecar throws schema_version, message holding 2 and 1, before any schema issue` (the file also breaks the schema, and `data` holds no issues); `readSidecar of a version 1 sidecar with a schema issue throws sidecar_invalid listing it`; `readSidecar: reordered top-level arrays give the same sha256, one changed description a different one` (3.5) | FR-001 to FR-012, FR-009, FR-056, SC-010, SC-011, SC-013 | `validateXShape` returns `[]` / issues; `MetadataError` `name_`, message and `data` |
| `metadata-snapshot.test.ts` | `readSnapshot of a schemaVersion 2 file throws schema_version naming 2 and 1, before the schema`; `readSnapshot of a schema-invalid version 1 file throws snapshot_invalid listing every issue with keyword and instance path`; `readSnapshot of a non-JSON file throws snapshot_invalid`; `readOldSnapshot returns not JSON / version 2 / schema-invalid reasons and never throws`; `serializeSnapshot round-trips through readSnapshot` | FR-050, FR-056, SC-010 | temp files; `MetadataError` `name_` and message |
| `metadata-join.test.ts` | `type: continuous / discrete / boolean / enumerated`; `values are the dump's strings at i/stepCount`; `duplicate names give one warning`; `enumerated without strings is refused enumeration_unnamed`; `discrete above 256 gets a table, no values` (PD11); `hidden entries are left out and reported`; `a sidecar mapping a hidden ID is refused hidden_parameter_mapped`; `two entries for one vstId are refused duplicate_mapping`; `isAutomatable equals canAutomate; name defaults to title` | DS2, FR-023 to FR-026, FR-029, SC-001 (gate), SC-004 (gate) | dump fixtures; exact strings; `normalizedValue` `toBeCloseTo(i / n, 12)` |
| `metadata-presets.test.ts` | `header fields read`; `extra file → preset_added`; `missing file → preset_removed`; `other class → foreign_preset`; `47-byte file → preset_unreadable`; `root missing → preset_root_missing`; `root with .gitkeep only → []`; `name and category from the tree; adapter path absolute with SHA-256`; `two sidecar presets naming one file → duplicate_preset_file naming both IDs and the file`; `presetRoot ../../outside → preset_root_outside naming the resolved path` (`readSidecar`, the sidecar at `<tmp>/p/demo/metadata.json`); `presetRoot reaching out through a junction inside the plugin directory → preset_root_outside`; `presetRoot ../resources/presets inside the plugin directory accepted` | DS7, FR-030, SC-006 (gate), section 6 | headers built in a temp tree |
| `metadata-patterns.test.ts` | `every repo pattern validates and expands`; `unclosed noteOn`; `re-started sounding note`; `decreasing times`; `event after durationMs`; `pitchBend`; `file name unlike id`; `schemaVersion 2 names 2 and 1` | DS11, FR-031, FR-061, SC-012, SC-010 | `loadPatterns(DEFAULT_PATTERN_DIR)` and temp dirs; error `name_` and message |
| `metadata-references.test.ts` | one rejecting case per FR-032 rule (entry, field and ID in the message); `full fixture sidecar accepted`; `parentPageId cycle`; `self-parent`; `page and preset sharing an ID → duplicate_id naming both` | FR-011, FR-032, SC-011 | `MetadataError` `name_` and `data` |
| `metadata-drift.test.ts` | one case per drift kind; `findings listed one per line and in data` | FR-033, SC-008 (pure half) | `formatDrift` output exact |
| `metadata-bundle-hash.test.ts` | `directory listing hash equals a hand-built listing`; `ordinal UTF-8 order (e.g. "B" before "a", "é" after "z")`; `single-file bundle = file hash`; `junction inside refused bundle_link_refused`; `the bundle path given with the other drive-letter case hashes, same value`; `the bundle path given as an 8.3 short path hashes, same value` (the bundle sits under a temp subdirectory with a long name, `long bundle parent`; its short form comes from `execFileSync('cmd.exe', ['/d', '/s', '/c', 'for %I in ("<dir>") do @echo %~sI'], { windowsVerbatimArguments: true })`, a test-only read, as `git status` is in `metadata-command.test.ts`; when the volume has 8.3 names disabled and the short form equals the long one, the case asserts that equality and says so in its name, never skips); `a bundle reached through a junction ABOVE it (a junction in the temp root pointing at the bundle's parent) hashes, same value` | DS4 | expected hash built in the test from the DS4 text, not from `src` |
| `metadata-views.test.ts` | `authoringView validates on its own`; `adapterMaps typecheck as HostSessionOptions maps`; `exported authoring types have no vstId, index (outside ParameterValue) or path` | FR-002, FR-037, SC-003, SC-017 (types) | `expectTypeOf`; the map fed to a fake-host `openHostSession` passes FR-102 (no `ParameterMapMismatch`) |
| `metadata-diff.test.ts` | one case per FR-038 line kind; `version and bundle lines`; `no change`; `old snapshot of version 2 is reported, not compared`; `old snapshot not JSON / schema-invalid: one schema line, not compared, no throw`; `same VST ID, a different plugin title, the sidecar's own name unchanged → exactly one renamed line naming title and both values`; `same VST ID, a different semantic ID → one renamed line` | FR-038, SC-009 (table) | snapshot pairs (the title pair differs only in `adapter.parameters[].title`); `formatChanges` exact |
| `metadata-display.test.ts` | `table equals the scripted display strings`; `a plugin.restart during a parameter's points causes exactly one reset`; `a plugin.restart sent during the reset itself causes none`; `fround restore passes (D1 within 1e-6, final within 1e-9 of D1)`; `restore off by 1e-3 fails baseline_not_restored naming the parameter and D0`; `final dump differing fails baseline_not_restored`; `read-only gets {kind: current}, no param.set sent` | FR-027, FR-028, SC-005 (gate) | fake `param.get` scripted per value; `state.apply` handler mutates the fake's next `plugin.listParameters` reply; `received[]` counts `state.apply` and `param.set` |
| `metadata-generate.test.ts` | `two sessions, one after the other, dump with empty map, sampling with the adapter map (0 missing IDs)`; `no table needed → no sampling session`; `sidecar vstId absent → parameter_removed, no sampling session`; `sampling dump differs → dump_unstable`; `class_mismatch names both` (the fake's `plugin.load` reply scripts another `classInfo.classId`; step 3); `plugin.load answered class_not_found → class_mismatch naming the sidecar class ID and the host's class list, data.findings one class_mismatch, no sampling session` (`replyError(id, <code>, 'class_not_found', ...)`, `fake-host-core.ts:157-163`; step 2); `no hints still writes a snapshot`; `two generations byte-identical`; `reordered sidecar arrays give the same bytes` (the whole serialized snapshot, `sources.sidecarSha256` included, 3.5 and 3.15); `the snapshot's build equals the returned build`; **shutdown on every outcome (FR-020):** `shutdown is received and each fake process has exited after dump_unstable`, `... after baseline_not_restored`, `... after a drift refusal` (the dump session's), `... after class_mismatch of step 3`; `a crash during the sampling session (the fake exits mid getParameterDisplay) ends with host_crashed and nothing written to workDir's parent` | FR-020, FR-022, FR-034, FR-036, SC-005, SC-007, SC-013 (vitest), SC-016, SC-017 | `fakeLauncher().spawns` count and order; per spawn, `received[]` holds `host.shutdown` (or the process ended by crash) and the fake process reports exited; `serializeSnapshot` byte equality |
| `metadata-command.test.ts` | `success exits 0, records plugin-build then plugin-metadata, prints counts and the work directory`; `the report lists hidden, left out: ParamID <n> "<title>" for a fake dump with a hidden entry` (FR-039); `work directory under os.tmpdir(), not under the repo root, holding dump/ and sampling/ records`; `git status --porcelain -- apps/krate-demo plugins unchanged`; `regeneration prints the plugin-version line and one line per changed member, nothing else` (SC-009: the changed default is on a stepped parameter, so no display table changes); `after regeneration the manifest's plugin-metadata and plugin-build entries' sha256 equal the new files' SHA-256` (SC-009); `regeneration with nothing changed prints "no change" and leaves both files byte-identical`; `an old snapshot that is not JSON → one "schema: old snapshot not JSON; not compared" line, exit 0, new snapshot written`; `an old version 1 snapshot that fails the schema → one "schema: old snapshot schema-invalid ..." line, exit 0`; **drift, table-driven over FR-033's six kinds** (parameter added, removed, renamed; preset added, removed; class mismatch through a `class_not_found` reply): each row exits 1 with `drift` or `class_mismatch` and the kind named on stderr, and the project's listing, file SHA-256s and `project.json` bytes are equal before and after (SC-008); `crash / hang (fake timers via clock) / invalid sidecar leave an existing snapshot, build file and manifest byte-identical` (SC-016); `a rename fault after the first write leaves files reported modified` (PD9); `second run without --sidecar is a usage error` | FR-033, FR-039, FR-051, FR-055, FR-057, SC-008, SC-009, SC-015, SC-016, SC-023 | `metadataCommand(args, io, { launcher, clock })` in-process; a `CliIo` capturing stdout / stderr; listing, file SHA-256 and `project.json` bytes before and after |
| `metadata-cli.test.ts` | `metadata without --host`, `without --sidecar`, `extra positional`, `unknown option` → exit 2 naming the problem; `--help lists metadata` (PD10); `the seven stubs still exit 3 with their lines`; `init usage text and arguments unchanged`; `init's manifest bytes equal Phase 4's` (the project API's `init` with a fixed `now` and a stub module; the written `project.json` equals `tests/fixtures/metadata/init-manifest.phase4.json`, captured at the phase base before any `src/project` change (section 1), after its `<MODULE>` and `<VERSION>` tokens are filled with the JSON-escaped values) | FR-051, FR-057, SC-015, SC-023 | `runCliChild` (`tests/helpers/cli.ts:47-60`); byte compare for the manifest |
| `metadata-record.test.ts` | `recording a plugin-metadata file of version 2 names 2 and 1`; `build.bundleSha256 differing from plugin-build is refused E_PLUGIN_METADATA_STAMP naming bundleSha256`; `not JSON → E_PLUGIN_METADATA_INVALID`; `formatVersion is 1` | FR-052, FR-056, SC-010 | `ProjectError.code` and message |
| `metadata-profundum-sidecar.test.ts` | `validates against the sidecar schema`; `73 presets, each with description and a useCase`; `91 parameters, none with vstId 4..7`; `every description-bearing entry has a DS14 anchor`; `Core Body has page sections, listed by main and sections; Morph Mod Amount listed by main and modulation; Note Portamento has no page and is listed by sections only; Voice Mode is listed nowhere` (lane U6 ruling); `the per-endpoint parameters (descriptions starting "Per endpoint:") equal the oracle set and each relates Edit Target` (the oracle holds the 62 IDs of the `SoundParamRow` packs, PD15, section 13 decision 3; the test also asserts the oracle file's IDs are 62 distinct numbers, so a hand edit of the oracle fails); `the Bass Morph feature relates Edit Target`; `every suggestedMidiPatternId names a repo pattern` | SC-006, SC-024, SC-025, SC-026, SC-012 (gate halves on the file alone) | reads `plugins/profundum/demo/metadata.json` and the oracle file; no build |

Phase 4 tests that change (G4):
- `staleness.test.ts`: case 4 (`:305-313`) becomes FR-054's two cases:
  - (a) a description change leaves every replay entry `current` and makes `validation-report` `stale`;
  - (b) a parameter-map change, a preset hash change and a pattern event change each make all three replay kinds stale
    with SC-014's literal reason `plugin-metadata part replay-map changed` (3.19);
  - (c) new: a snapshot with `schemaVersion` 2 and an unchanged `adapter` and `patterns` makes every replay entry not
    current with `plugin-metadata part replay-map version 2, reads 1` (PD5), and recording one is refused
    `E_PART_UNUSABLE` (`record.ts:172` pattern, 3.19).

  The Phase 4 demo-file reasons (`part segment-replay:<id> changed`, `staleness.test.ts:157`) are unchanged.
- `rules-table.test.ts`: SC-032 (`:120-128`) asserts the new `REPLAY_INPUTS` and that no row has a `narrowedBy` member
  (SC-014).
- `tests/helpers/fixture-project.ts`: `defaultBytes` writes a schema-valid snapshot whose `build` equals the fixture's
  `plugin-build.json`. That is a minimal one-parameter snapshot from `metadata-fixtures.ts`; the current bytes are
  `{"schemaVersion":1,"snapshot":"fixture"}`.
- `record.test.ts` (`:164-165`, `:309`): writes snapshot variants through the helper instead of
  `{"snapshot":"..."}` literals.
- `manifest.test.ts`, `manifest-io.test.ts`: round-trip and normalize the PD7 form.
- `trace.test.ts`, `trace-walk.test.ts` (`:74-92`): the replay entries' inputs are `[segment-replay part, replay-map
  part, whole plugin-build]`. A `replay-map` node carries `snapshotSha256`.
- `evaluate.test.ts`, `regenerate.test.ts`, `parts.test.ts`: the new part; `snapshotPartFingerprint` `absent`,
  `unreadable`, and `version 2` / `version "1"` / `version absent` for a top level whose `schemaVersion` is 2, the
  string `"1"` or missing, each with a valid `adapter` (no fingerprint is computed).
- `interfaces.test.ts`: `metadata/index.ts` leaves the MARKER_ONLY list (`:62-65`). The type row (`:77-78`) becomes the
  seven-member key union. The doc-comment check drops "defines its operations".

The assertions' meaning is kept: these edits change fixtures and the rule they read, as FR-053 and FR-054 direct.

### 7.3 Opt-in vitest files (`npm run test:host -- <file>`; never in a gate)

| File | Variables | Run by | Checks |
|---|---|---|---|
| `tests/host-real/metadata-fixture.test.ts` | `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_FIXTURE_VST3` (`requireRealHostEnv`, `real-host-env.ts`) | the G8 task step (section 8.4); CI `native-windows` | FR-071: two parameters; Bypass `boolean` with two names equal to the dump's; Gain `table` read from the plugin (11 points + default, non-empty); zero drift; a copy of the sidecar without Gain is refused `drift` with exactly one finding, `parameter_added` naming ParamID 0, and no `preset_root_missing` (the planted copy: see "Planted copies" below); a copy whose `plugin.classId` is another valid 32-hex class ID (Profundum's, `94C64960F7E844BEB439A0F395AF84C9`, `plugins/profundum/src/plugin_ids.h:107`) is refused `class_mismatch` naming that ID and the fixture's class (the real host's `class_not_found`, 3.16 step 2); two generations byte-identical (SC-013); the maps open a third real session, and `setParameter('output.gain', 0.5)` then `getParameter` reads 0.5 within 1e-6 (SC-017). Projects and work directories under `os.tmpdir()`, removed |
| `tests/host-real/metadata-profundum.test.ts` | `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_PROFUNDUM_VST3`; optional `KRATE_DEMO_METADATA_EVIDENCE_DIR` (PD17) | lane P6; CI `native-windows` | FR-072: SC-001 (91 entries, the oracle `apps/krate-demo/host/tests/data/profundum-parameter-ids.json` less 4 to 7, the hidden titles absent); SC-002 (1001 `enumerated`, `isAutomatable: false`, two values equal to the dump's; every `isAutomatable` equals `canAutomate`); SC-003 (the authoring view validates); SC-004; SC-005 (every `continuous` has a table; D0 / D1 rule passed, i.e. `generate` resolved); SC-006 (73, the category counts, header class ID, the adapter SHA-256 equals a fresh hash of each file); SC-008 (zero findings; a copy without one parameter refused `drift` with exactly one finding, `parameter_added` naming VST ID and title, and no `preset_root_missing`; the planted copy below); SC-009 (build equals `plugin-build.json`, `pluginVersion` equals `pluginInfo().classInfo.version`; `metadataCommand` twice in-process, no `deps`, second stdout `no change`, both files byte-identical); SC-012; SC-013; SC-017 (a fresh real session with the maps: 0 missing IDs, `loadPreset` of two mapped presets succeeds); SC-024; SC-025; SC-026 |

**Planted copies keep a valid preset root.** `generate` lists the preset root in step 1, before the dump session and
the drift check (3.16), and `presetRoot` is relative to the sidecar and must stay inside its plugin directory (3.5).
A sidecar copy dropped alone into `os.tmpdir()` would therefore be refused `preset_root_missing`, never
`parameter_added`, and no relative path can reach the repo's tree from there (the repo is on `F:`, `os.tmpdir()` on
`C:` on the dev box). So each planted copy is written with its own preset tree, in the shape of the original:
- **Fixture.** `<tmp>/plant/metadata/fixture-sidecar.json` (the copy, Gain's entry removed) beside an empty
  `<tmp>/plant/metadata/fixture-presets/`; its `presetRoot` `fixture-presets` is unchanged and resolves inside
  `<tmp>/plant/` (the plugin directory by 3.5's rule).
- **Profundum.** `<tmp>/plant/demo/metadata.json` (the copy, one parameter removed) and `<tmp>/plant/resources/presets/`
  holding a byte copy of `plugins/profundum/resources/presets/` (the 73 `.vstpreset` files, `fs.cpSync` with
  `recursive: true`, directories kept, so names and categories are unchanged); its `presetRoot` `../resources/presets`
  is unchanged and resolves to the copy, inside `<tmp>/plant/`.

Each plant asserts `name_ === 'drift'`, `data.findings` of length 1 with kind `parameter_added` and the removed entry's
VST ID and title, and that no finding or error names `preset_root_missing` or a preset. The temp tree is removed by
`useTempDir`.

### 7.4 C++

None: no C++ is added or changed (FR-075). No executable, tag or hidden case is added.

### 7.5 SC map

| SC | Gate | Opt-in / lane | CI job |
|---|---|---|---|
| SC-001 | `metadata-join.test.ts` | P6 | `native-windows` |
| SC-002 | `metadata-join.test.ts` (rule) | P6 | `native-windows` |
| SC-003 | contract test, `metadata-views.test.ts` | P6 | `orchestrator-windows`, `native-windows` |
| SC-004 | `metadata-join.test.ts` | P6 | `native-windows` |
| SC-005 | contract test, `metadata-display.test.ts`, `host-plugin-info.test.ts`, `metadata-generate.test.ts` | P6 | both |
| SC-006 | `metadata-presets.test.ts`, `metadata-profundum-sidecar.test.ts` | P6 | both |
| SC-007 | contract test, `metadata-generate.test.ts` | | `orchestrator-windows` |
| SC-008 | `metadata-drift.test.ts`, `metadata-command.test.ts` (the six kinds through the command, project unchanged), `metadata-generate.test.ts` (class mismatch) | G8 fixture run, P6 | `native-windows` (both opt-in files) |
| SC-009 | `metadata-diff.test.ts`, `metadata-command.test.ts` | P6 (+ lane's independent hash) | `native-windows` |
| SC-010 | contract tests, `metadata-schemas.test.ts` (`readSidecar`), `metadata-snapshot.test.ts` (`readSnapshot`), `metadata-record.test.ts`, `metadata-patterns.test.ts` | | `orchestrator-windows` |
| SC-011 | contract test, `metadata-schemas.test.ts` (`knob_117`, `x12_y40`, `Main`), `metadata-references.test.ts` | | `orchestrator-windows` |
| SC-012 | contract test, `metadata-patterns.test.ts`, `metadata-profundum-sidecar.test.ts` | P6 | both |
| SC-013 | `metadata-generate.test.ts`, `metadata-schemas.test.ts` (sidecar content hash) | G8 fixture run, P6 | `native-windows` |
| SC-014 | `staleness.test.ts`, `rules-table.test.ts`, `parts.test.ts`, project contract test | | `orchestrator-windows` |
| SC-015 | `metadata-cli.test.ts`, `metadata-command.test.ts` | | `orchestrator-windows` |
| SC-016 | `metadata-command.test.ts`, `metadata-generate.test.ts` (shutdown per outcome, sampling-session crash) | | `orchestrator-windows` |
| SC-017 | `metadata-views.test.ts`, `metadata-generate.test.ts` | G8 fixture run, P6 | `native-windows` |
| SC-018 | `host-plugin-info.test.ts` | | `orchestrator-windows` |
| SC-019 | `check:plugin-names`, `check:no-ai` | G11 phase-close diff | `orchestrator-windows` (the two checks) |
| SC-020 | the ORCH lane | | `orchestrator-windows` |
| SC-021 | | U6 | |
| SC-022 | | CI | `orchestrator-windows`, `native-windows` |
| SC-023 | project contract test, `metadata-cli.test.ts`, `metadata-command.test.ts` | | `orchestrator-windows` |
| SC-024 | `metadata-profundum-sidecar.test.ts` | P6 | both |
| SC-025 | `metadata-profundum-sidecar.test.ts` | P6 | both |
| SC-026 | `metadata-profundum-sidecar.test.ts` | P6, U6 | both |
| SC-027 | project contract test, `manifest.test.ts` | | `orchestrator-windows` |

---

## 8. Build integration

### 8.1 package.json

`apps/krate-demo/package.json` `test:contracts` becomes:

```
node --test --test-reporter=tap "contracts/project/*.test.mjs" "contracts/host-protocol/*.test.mjs" "contracts/host-session/*.test.mjs" "contracts/plugin-metadata/*.test.mjs" "contracts/midi-pattern/*.test.mjs"
```

Nothing else changes. `test:host`, `typecheck`, `lint`, `test`, `check:no-ai` and `check:plugin-names` are as they are.
`tsconfig.json:21` already includes `src` and `tests`, so the two new `tests/host-real/` files are typechecked as
Phase 5's are.

### 8.2 CMake, clang-tidy, scan roots

- **CMake.** No change.
- **clang-tidy.** No target and no change: no C++.
- **Scan roots.** `tools/affected-tests.js`, `tools/tidy-changed-files.js` and `tools/header-consumers.js` are
  unchanged, because no C++ is added under `apps/krate-demo`.
- **Test selection.** The sidecar selects no C++ case: no C++ test names `metadata.json` (spec Review notes,
  `affected-tests.js:17-20`).

### 8.3 `.github/workflows/demo-ci.yml`

- **`orchestrator-windows`, the "contract tests" step (`:106-121`).**
  - The `node --test` line gains `"contracts/plugin-metadata/*.test.mjs" "contracts/midi-pattern/*.test.mjs"`.
  - The `what` text of the count check says "project, host-protocol, host-session, plugin-metadata and midi-pattern
    schema fixtures".
  - The count logic does not change.
- **`native-windows`.**
  - "Build native targets" (`:272-280`): the `--target` list gains `Profundum`. The tree is already configured with
    `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF` (`:267-270`), so nothing is installed. The
    zero-warnings check of the build log covers it.
  - Two steps follow "host real" (`:352-364`), in the same form:
    - **"metadata fixture"**: `npm run test:host -- tests/host-real/metadata-fixture.test.ts`, with
      `KRATE_DEMO_HOST_EXE: ${{ github.workspace }}/build/bin/krate_demo_host.exe` and
      `KRATE_DEMO_FIXTURE_VST3: ${{ github.workspace }}/build/VST3/Release/KrateDemoFixture.vst3`.
    - **"metadata profundum"**: `npm run test:host -- tests/host-real/metadata-profundum.test.ts`, with
      `KRATE_DEMO_HOST_EXE` as above and `KRATE_DEMO_PROFUNDUM_VST3: ${{ github.workspace }}/build/VST3/Release/Profundum.vst3`.
  - Each step prints a `::notice` on success and a `::error` with `exit 1` on failure, as the existing steps do.
- **Triggers.** The path filters already include `plugins/**` (`:15`, `:29`), so a Profundum change runs the drift
  case (DS13).

### 8.4 `tools/hooks/guard-ci-gates.js` and the agent opt-in run

- **The mirror.** The `demo-ci.yml` NODE_SUITES entry with `cwd: 'apps/krate-demo'` (`:124-126`) gains the same two
  globs. `tools/lint-gate-mirrors-ci.js` must stay green (TOOLING lane). `contract-globs.test.ts` proves each glob names
  a file.
- **The G8 opt-in run.** This is an agent task step. It is not a gate and not a lane, and it is allowed because nothing
  it builds installs anything. It runs alone:
  1. Configure the phase tree if absent (PD1), then check `checkInstallsOff`.
  2. `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host
     KrateDemoFixture -- -m:2 /nr:false`, logged to `F:/tmp/gate/krate-demo-phase6/native/build.log`.
  3. `node tools/check-build-warnings.js <log>`.
  4. From `apps/krate-demo`, `npm run test:host -- tests/host-real/metadata-fixture.test.ts`, with
     `KRATE_DEMO_HOST_EXE=<repo>/build/krate-demo-probes/bin/Release/krate_demo_host.exe` and
     `KRATE_DEMO_FIXTURE_VST3=<repo>/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3`.
  5. Record the result in `specs/krate-demo-phase6/evidence/records/native/metadata-fixture.md`: the command, the vitest
     summary lines, HEAD, and the SHA-256 of both binaries.

  It never builds `Profundum`.

### 8.5 Gate lanes per group

| Group | ORCH | TOOLING | NATIVE |
|---|---|---|---|
| G1 to G6, G8 | yes | no | no |
| G7 | yes | no | yes (plugin lints only; no C++ target in reach) |
| G9 | yes (`contract-globs.test.ts`) | yes (`yaml valid`, `lint-gate-mirrors-ci.js`, the three scope lints) | no |
| G10 | no | yes (`node --check` on the `.mjs` files) | no |

The rules "only the tests the change reaches" and "a green gate is final" apply. ORCH runs the whole vitest suite,
which is how the workflow's ORCH lane is defined (`krate-demo-phase.js:633-644`; vitest is one process with its own
worker pool, not a Catch2 executable). No `run-gate.js` run exists in this phase.

---

## 9. Plugin-side changes

- **Files.** One new data file, `plugins/profundum/demo/metadata.json`. No C++, uidesc, resource, preset, CMake or
  version change (FR-062).
- **Plugin lints.** The NATIVE lane runs them because of the path (`krate-demo-phase.js:608-631`): editor-baseline,
  state-paths, audio-thread-allocations, process-allocation-probe, block-rate-probe and option-menu-popup. None reads a
  `demo/` JSON, and all stay green with no change.
- **Not used.** No XSLT (no uidesc change). No pluginval, `tools/gen-screenshots.js`, CPU lane or clang-tidy, because
  no plugin binary changes. No `version.json` or CHANGELOG bump (no plugin behaviour changes).
- **`tools/lint-demo-plugin-names.js`.** It skips `plugins/` and `tests/` and scans `src/`, `patterns/` and the
  `*.schema.json` files. It must stay green with the new files present, without a change (FR-074). The new `src/` and
  `patterns/` files name no plugin.

---

## 10. Lanes that need the user or the main loop

Each lane has an entry in `specs/krate-demo-phase6/evidence/lanes.md`, in the form of Phase 5's register:
- SC, why a lane, what the runner does first, the exact command, what it runs, the record, the pass rule, the status.

A compliance row whose SC is proved by a lane stays `pending-lane` until the lane's record exists. The scripts read no
stdin, ask nothing and exit 2, naming the reason, when a precondition fails, before anything is launched or written.

`specs/krate-demo-phase6/evidence/lane-common.mjs` re-exports the following from
`specs/krate-demo-phase5/evidence/lane-common.mjs`:
- `busyMachine`, `requireTool`, `REPO_ROOT`, `PHASE_TREE` (`:13-16`);
- `sha256File`, `writeJson`, `headCommit` (`:28-40`);
- `listing`, `compareListings`, `checkInstallsOff` (`:64-79`).

It defines its own `RECORDS_DIR = 'specs/krate-demo-phase6/evidence/records'` and its own `phaseBase()`, which reads the
`## Phase base:` line of `records/start.md`. Phase 5's `phaseBase()` reads Phase 5's records (`:17`, `:48-53`).

| Lane | Who | What first | Script | What it runs | Record |
|---|---|---|---|---|---|
| **P6**: Profundum metadata | The main loop, unattended, alone | 1. `busyMachine()` null. 2. `cmake.exe` answers. 3. If `build/krate-demo-probes/CMakeCache.txt` is missing, the PD1 configure (logged). 4. `checkInstallsOff` on the cache, else exit 2: the user unloads nothing because nothing is installed. 5. `tools/check-build-warnings.js`, the test file, `apps/krate-demo/node_modules/vitest` and the sidecar exist. 6. HEAD and the phase base resolve. | `node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs` | (1) The system-location listing before (Phase 3's `system-listing.mjs` through `listing()`). (2) One capped build, `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host -- -m:2 /nr:false`, to `build.log`, then `node tools/check-build-warnings.js build.log`. (3) From `apps/krate-demo`, `npm run test:host -- tests/host-real/metadata-profundum.test.ts`, with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_PROFUNDUM_VST3` set to the phase tree's files and `KRATE_DEMO_METADATA_EVIDENCE_DIR` set to a fresh `mkdtemp` (PD17). (4) The independent DS4 recomputation over the build-tree `Profundum.vst3`, written in the script with `node:crypto` and `node:fs` and importing nothing from `apps/krate-demo/src`, compared with the evidence `plugin-build.json` `bundleSha256` and the snapshot's `build.bundleSha256` (SC-009). (5) The listing after (taken whenever the listing before was) and `compareListings`. | `specs/krate-demo-phase6/evidence/records/lane-p6/`: `build.log`, `vitest.log`, `generation-report.txt`, `plugin-metadata.json`, `plugin-build.json`, `regeneration.txt` (the `no change` run), `drift-plant.txt`, `bundle-hash.json` (the listing and both hashes), `listing-before.json`, `listing-after.json`, and `result.json` (HEAD, phase base, the SHA-256 of `Profundum.vst3/Contents/x86_64-win/Profundum.vst3`, `krate_demo_host.exe` and `plugins/profundum/demo/metadata.json`, pass / fail per SC). Pass: last line `lane-p6-profundum: PASS <n>/<n> checks (build clean, metadata-profundum green, bundle hash independent, listings identical)` |
| **U6**: sidecar review | The user | Lane P6's `result.json` passed and names the current sidecar SHA-256 (zero drift), else exit 2 "run lane P6 first". | `node specs/krate-demo-phase6/evidence/lane-u6-review.mjs` writes `records/lane-u6/judgement.md`: the sidecar SHA-256, and one section per part of the file (parameters, pages, features, presets, hints), each with `Verdict: ` left empty. The user reads the sidecar beside `plugins/profundum/MANUAL.md` and fills each verdict (`accepted`, or the corrections wanted). Corrections go into the sidecar; lane P6 then runs again and U6 restarts. `node .../lane-u6-review.mjs --check` passes only when every verdict is `accepted` and the recorded SHA-256 equals the committed file's (SC-021). | `records/lane-u6/judgement.md` |
| **CI** | The user | The user opens the roadmap-wide pull request into `main`. Nothing in this phase triggers CI. | none | `demo-ci.yml` `orchestrator-windows` (the new contract globs counted, vitest none skipped) and `native-windows` (`metadata fixture` and `metadata profundum` green) | The job log lines quoted in `specs/krate-demo-phase6/compliance.md` (SC-022) |

Order: P6, then U6, then CI. The G8 fixture run is not a lane (section 8.4).

Not needed: pluginval, `tools/gen-screenshots.js`, the CPU lane, a window or recording, voice files, an authoring trial.

---

## 11. Risks and mitigations

| Risk | Mitigation |
|---|---|
| A `plugin.restart` provoked by the last `setParameter` of a parameter arrives after its last `getParameterDisplay` reply, so no reset is triggered | The host emits a notification on the same pipe as the reply. The final-dump check (FR-028) catches any value left changed and refuses `baseline_not_restored` rather than writing a wrong table. |
| The float32 round trip of a reset exceeds 1e-6 for some Profundum parameter | That is FR-028's bar and is not relaxed. Lane P6 reports the parameter and the dump; the fix belongs to the restore path, not the bar. |
| Sidecar titles typed by hand differ from the plugin's | `parameter_renamed` names each one in lane P6. The implementer copies titles from the registration code in `plugins/profundum/src/parameters/*.h`, and lane P6 is the proof. |
| `core.autocrlf=true` on the dev box (`git config core.autocrlf`) and on CI's Windows runner gives the sidecar and patterns CRLF bytes, while another checkout may give LF | `sources.sidecarSha256` is a content hash of the parsed sidecar (3.5), so line endings do not reach it. Only `sources.patterns[].sha256` (a byte hash of each pattern file) can differ, so only the whole-snapshot hash (`plugin-metadata` modified), never the `replay-map` part (adapter and pattern events). Determinism holds within one checkout (SC-013). Preset files are binary and never converted. No `.gitattributes` change: no SC needs one. |
| A real host or a CI runner reaches the bundle through a path whose form differs from its on-disk form (lower-case drive letter, 8.3 short name, a junction above the bundle) | The link check realpaths the root and tests containment with `isInside` (3.9); gate cases cover all three forms (7.2). Measured this session: `realpathSync.native` upper-cases `f:` and keeps the on-disk case. |
| The Profundum A / B count: the spec says 60, the plugin source has 62 (`sound_param_table.h:65`) | Section 13 decision 3. The oracle comes from the source; the count is the user's ruling, raised before G7. |
| The adapter view holds absolute preset paths, and `build.module` is absolute, so moving the checkout changes `replay-map` | Correct behaviour: the paths a replay uses changed. Regenerating recovers. |
| `generatedBy.version` changes with each package version bump | Only the whole-snapshot hash changes. The replay artifacts stay current (FR-054 (a)). |
| Ajv strict mode refuses an `if` / `then` lacking `type`, or `required` outside `properties` | Each `if` subschema states its `type`; each `then` uses the `properties: { m: true }` idiom (`project.schema.json:70-73`); the G1 contract test compiles every schema strict first. |
| CI cost of one more product build (DS13) | Accepted by the user (Q6). ccache already wraps the job (`demo-ci.yml:262-270`). |
| Phase 4 fixtures that wrote placeholder snapshot bytes now fail the new record check | G4 changes `fixture-project.ts` first and runs the full vitest suite in the same group. |
| `metadata-command.test.ts` calls `git status` | It runs `git` via `execFileSync` in a test (only `src/` is barred from `child_process`, `source-scan.test.ts`). It reads, never writes. |
| The spec cites P1-13 for "no editor is needed for a dump"; P1-13 is about editor scale and zoom (`results.md:375`) | The plan relies on P1-01 (`results.md:15`, a load and dump without an editor) and P1-23 (`:708`, the update check starts only on editor open). Noted for the spec's next review. |

---

## 12. ODR

No C++ type is added (FR-075), so `lint-odr` has nothing new to see. TypeScript modules have no ODR. The new exported
names (`MetadataError`, `MetadataProvider`, `PluginInfo`, `ParameterDisplay`, `Snapshot`, `Sidecar`, ...) were checked
against `src/`: none exists today (`grep -rn "MetadataError\|PluginInfo\|ParameterDisplay\|interface Snapshot" apps/krate-demo/src`
returned nothing at writing).

---

## 13. Decisions needed

Each is resolved in the plan by the recommendation below; the build follows it unless the user rules otherwise.

1. **SC-003's planted `index` in a value (PD16).** FR-026 gives every value an `index` member (the step number), so a
   value-level `index` cannot be refused by `additionalProperties`. Recommendation: in a value, plant `index` with the
   wrong type (refused by `type`) and keep the other plants as written; everywhere else plant `index` as SC-003 says.
2. **SC-015's `krate-demo help` (PD10).** The CLI has no `help` subcommand, only `--help` (`src/cli/run.ts:44-64`).
   Recommendation: prove `--help` lists `metadata`; add no `help` subcommand.
3. **The number of Profundum A / B parameters (SC-025, FR-065, Q3; PD15).** The spec says 60, from `MANUAL.md:205`
   ("Sixty sound parameters hold an A value and a B value"). The plugin's own list of those parameters, `kSoundRows`,
   has 62 rows (`plugins/profundum/src/parameters/sound_param_table.h:65`); commit `1f92a9a5e` (PR #276) grew
   `kCoreSoundRows` from 9 to 11 (Stiffness 209, Phase 210, the Phase 15 MorphState leaves, `morph_state.h:122-123`)
   and left the manual's sentence and the table's header comment (`sound_param_table.h:8`) at 60. The manual's own
   category list ("everything in Core Spectrum ...") includes the two new rows. Recommendation: the oracle holds the 62
   IDs read from the packs; `metadata-profundum-sidecar.test.ts` and lane P6 assert that the `Per endpoint:` set equals
   the oracle; the comply step reads SC-025's "60 members" as the stale manual count and cites this decision; the
   manual and the header comment are corrected outside this phase (FR-062 allows only the sidecar under `plugins/`).
   The alternative, keeping 60, would require leaving two per-endpoint parameters undescribed as such, which the
   plugin's behaviour contradicts. Because it changes an SC's number, G7 waits for the user's ruling on this one
   (raised in the plan review); no other group depends on it.
   **Ruled 2026-12-18 (main loop, on the plugin source): 62.** FR-065 and SC-025 now say 62 (spec "Clarifications").

---

## Review notes

- **No C++ change, so no NATIVE gate.** The workflow still wakes the NATIVE lane for the `plugins/` path (PD2). The only
  native work is the G8 fixture run, which builds two targets that install nothing, and lane P6.
- **Spec gaps closed here:**
  - PD11: `values` above 256 steps;
  - PD12: the string bounds DS14 leaves open;
  - PD14: when D0 is taken;
  - PD15: SC-025's mechanical marker;
  - PD17: where opt-in evidence goes without a test writing into the repo.
- **Phase 4 FR-099 is closed** by G4 (DS9): `narrowedBy` is gone and the replay rows read `replay-map`.
- **Plan challenge, 2026-12-18.** Every issue was applied; none was rejected. What changed, and what goes to the
  spec's next review:
  - `sources.sidecarSha256` is the sorted-content hash of the parsed sidecar, not a byte hash (3.5, 3.3), so SC-013's
    reorder case compares the whole snapshot and passes. Spec review: FR-001 should say "content hash".
  - Planted drift copies carry their own preset tree (7.3), so they reach the drift check and give exactly one
    `parameter_added`.
  - `adapter.parameters` entries carry the plugin's `title` (3.3), so FR-038's title clause is diffable; a gate case
    covers it (7.2). Spec review: FR-037 lists `{semanticId, vstId}`; the extra member should be named there.
  - `duplicate_preset_file` enforces FR-030's "exactly one sidecar preset per file" (3.7).
  - A sidecar for another plugin: the dump-open `class_not_found` is mapped to `class_mismatch` (3.16 step 2); the
    sidecar's `classId` takes the upper-case pattern (3.3); `class_mismatch` is reported on its own, before any drift
    list, because no dump exists to list other findings from (3.1). Spec review: FR-033's "listing every finding"
    should note that `class_mismatch` stands alone.
  - SC-010's reader halves (`readSidecar`, `readSnapshot`) and SC-011's vitest grammar refusals have gate cases (7.2).
  - SC-014's reason is the literal `plugin-metadata part replay-map changed`; demo-file reasons keep Phase 4's form
    (3.19).
  - SC-008 runs every drift kind through `metadataCommand` with the project compared before and after (7.2).
  - FR-020's "shutdown whatever the outcome" has a gate case per outcome and a sampling-session crash (7.2, 3.16).
  - SC-025's oracle comes from the `SoundParamRow` packs; that reading found 62, not 60 (section 13 decision 3).
  - SC-023's init manifest bytes, SC-009's manifest hashes and FR-039's hidden list have gate cases (7.2).
  - The `replay-map` fingerprint checks the snapshot's version first (PD5) and that reader is in the contract table
    (section 4).
  - The bundle link check realpaths the root and tests containment; it never string-compares a realpath (3.9).
  - `presetRoot` must resolve inside the sidecar's plugin directory (`preset_root_outside`, 3.5), which enforces DS7's
    "never from `%PROGRAMDATA%`".
  - The old snapshot is read before any write through a never-throwing checked reader (3.14, 3.20).
