# Compliance report: Krate Demo phase 8 (krate-demo-phase8)

Overall status: **AWAITING MAIN-LOOP LANES**

No item fails and none is partial. Nine items are pending-lane (FR-033, FR-050, FR-051, FR-052, FR-053, FR-054, SC-014, SC-015, SC-016, SC-017, SC-018: lanes P8, U8, T8). One item is pending-ci (SC-023). Nothing is committed or pushed.

## Compliance table

Evidence is quoted from the checks listed in each row. Where an item was reported twice (SC-003, SC-014, SC-019, SC-020, SC-022), both readings are merged.

| ID | Verdict | Evidence |
|----|---------|----------|
| FR-001 | pass | usage.ts:35 `Usage: krate-demo export-pack <projectDir> --out <parentDir>`; usage.ts:122-129 strict parseArgs, missing --out is a UsageError; export-pack.ts:25-31 prints usage, returns 2; stubs.ts no longer lists export-pack; run.ts dispatches `export-pack`; help.ts:12. export-pack-cli.test.ts:208 passed (vitest 19 files, 309 tests passed). |
| FR-002 | pass | export.ts:164-165 openProject then requireCurrentInputs (validation-inputs.ts:42-54); :170-179 reads bytes, parseSnapshot, re-reads, throws E_INPUT_NOT_CURRENT before writePack (:196). export-pack-cli.test.ts:264 SC-009 changing snapshot case passed. |
| FR-003 | pass | build-pack.ts:294-300 returns exactly AUTHORING.md, FORMAT.md, catalog.json, demo-file.schema.json, examples/<name>; export.ts:183-187 E_PACK_EXISTS; write-pack.ts:90-94 mkdir recursive, :119 re-check. export-pack-cli.test.ts:142 and :179 passed. |
| FR-004 | pass | build-pack.ts:240-242 byte copies; bundle-schema.ts:67-128 localises every external $ref, :111-118 $id `urn:krate-demo:authoring-pack:demo-file:v1` and $comment. pack-schema.test.ts (FIXTURE_COUNT 142, fresh Ajv2020) passed. |
| FR-005 | pass | write-pack.ts:96-122 staging `.<pluginId>-authoring-pack.<pid>.<hex>.tmp`, renameWithRetry (:42-52); :124-128 rmTree and E_WRITE_FAILED. Fault-injection cases in write-pack.test.ts and export-pack-cli.test.ts passed. |
| FR-006 | pass | export-pack.ts:55-70 prints `pack`, `file <path> bytes= characters= sha256=`, `total files= bytes= characters=`, `snapshot sha256=`, `plugin <id> <version>`; export-pack-cli.test.ts:323 passed. |
| FR-007 | pass | catalog.ts:194-196 serializeCatalog = canonical JSON pretty-printed + `\n`; catalog.ts:174-190 no clock, path or user; SC-008 cases in authoring-pack.test.ts passed. |
| FR-008 | pass | src/authoring/index.ts:9-17 AuthoringPackExporter and createAuthoringPackExporter(); export-pack.ts:17-23 ExportPackDeps and exportPackCommand(args, io, deps?); write-pack.ts:16-21 PackFsOps; SC-013 import-graph test passed. |
| FR-010 | pass | catalog.schema.json:2-3 draft 2020-12, $id urn:krate-demo:catalog:v1; :11 schemaVersion const 1; :7 additionalProperties false, 15 members required. `node --test contracts/catalog/catalog-contract.test.mjs`: tests 41, pass 41, fail 0, skipped 0. |
| FR-011 | pass | catalog.ts:174-190 copies the seven authoring-view lists unchanged plus tables.actions, HOST_PROFILE.midi, tables.limits; authoring-pack-profundum.test.ts (91 parameters, 5 pages, 15 features, 73 presets, 10 scenario hints, 3 patterns) passed. |
| FR-012 | pass | catalog.schema.json closed at :7, :14, :34, :47; 21 planted-* fixtures each fail with exactly additionalProperties (e.g. `planted-y-parameter.json fails with exactly additionalProperties at /parameters/0`). |
| FR-013 | pass | build-pack.ts:270-274 E_CATALOG_INVALID before any file; catalog-schema.ts:227-241 strict Ajv2020; authoring-pack-refusals.test.ts:73 passed. |
| FR-014 | pass | export.ts:170-171 snapshot sha256 of bytes read; catalog.ts:178-179 snapshot and pluginBuild; authoring-pack-profundum.test.ts:27 SNAPSHOT_SHA256 `d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8` asserted. |
| FR-015 | pass | validator/tables.ts:170-172 isSupported false for select_page and presentation; catalog-complete plant `supported flipped` detected. |
| FR-020 | pass | validator/tables.ts:162 and :197 `scenarioHints: authoring.scenarioHints.map((h) => h.id)`; validator-tables.test.ts:88-116 passed for example and profundum. |
| FR-021 | pass | complete.ts:131-145 checkCatalogComplete: membership both ways, type, isAutomatable, isReadOnly, steps, action timingClass/supported, midiEventTypes, limits. |
| FR-022 | pass | build-pack.ts:276-284 E_CATALOG_INCOMPLETE listing every difference; authoring-pack-refusals.test.ts:59 passed. |
| FR-023 | pass | catalog-complete.test.ts:62-131 PLANTED 22 cases, `:139 plants 22 cases` passed. |
| FR-030 | pass | examples.ts:201-219 loadExamples, E_NO_EXAMPLES naming the directory; build-pack.ts:299 byte copies; DEFAULT_EXAMPLES_ROOT examples.ts:162. |
| FR-031 | pass | examples.ts:227-283 nameProblems/contentProblems; E_EXAMPLE_COVERAGE (:291, :304); export-pack-cli.test.ts:417-419 passed. |
| FR-032 | pass | build-pack.ts:287-292 checkExamples; examples.ts:293-301 any finding, omittedFindings or reviewItem refuses E_EXAMPLE_INVALID; authoring-examples-profundum.test.ts passed (every example 0/0/0). |
| FR-033 | pending-lane | Automatable part verified: authoring/examples/profundum/ holds walkthrough.json (short_feature_walkthrough, 4 segments) and nine action-*.json; a scan found 0 narration entries without references. Prose review against MANUAL.md is lane U8, not run: `lane-p8-pack.mjs --check` exits 2 `result.json missing`. |
| FR-040 | pass | AUTHORING.md headings :15,37,51,79,107,129,162,256 are DS6's eight chapters; `node tools/lint-demo-plugin-names.js` -> `OK (229 files, 9 plugin names)`; authoring-doc.test.ts:960 passed. |
| FR-041 | pass | AUTHORING.md:20-32 nine inputs with sources; authoring-doc.test.ts:987 passed. |
| FR-042 | pass | AUTHORING.md:39-47; authoring-doc.test.ts:996 passed. |
| FR-043 | pass | AUTHORING.md:53-77; authoring-doc.test.ts:1001 passed. |
| FR-044 | pass | AUTHORING.md:84-103 eleven constraints with marks and rule IDs; authoring-doc.test.ts:1006 passed with rule-ID plants. |
| FR-045 | pass | AUTHORING.md:109-127; authoring-doc.test.ts:1012 passed. |
| FR-046 | pass | AUTHORING.md:133-160; authoring-doc.test.ts:1017 and :1023 passed. |
| FR-047 | pass | AUTHORING.md:168-254 path table incl. nested authoring-view members; authoring-doc.test.ts:1086 passed. |
| FR-048 | pass | AUTHORING.md:256-276 round-trip chapter pointing to FORMAT.md Report chapter. |
| FR-049 | pass | authoring-doc.test.ts PLANTS (:832-956) each expect a message naming the defect; all passed (19 files, 309 tests). |
| FR-050 | pending-lane | Tooling verified: lane-t8-trial.mjs start runs tools/gen-site.js and supplyManual; requestProblems (lane-common.mjs:222-267); `lane-t8-trial.mjs --self-test` -> `lane-t8-selftest: PASS 89/89 checks`. Trial not run: specs/krate-demo/trials does not exist. |
| FR-051 | pending-lane | Tooling verified (nextAttempt, storeRound, recordMarkdown). No trial record yet (lane T8). |
| FR-052 | pending-lane | checkRecord re-validates the first 0-error round; countTrial firstValidRound <= 6. Trial outcome needs lane T8. |
| FR-053 | pending-lane | Depends on the trial result; no trial run; plugins/profundum/demo/metadata.json unchanged. |
| FR-054 | pending-lane | checkRecord `## Lessons` parsing with git cat-file -e; no record.md yet. |
| FR-055 | pass | lint-demo-no-ai.js `--root`; `--self-test` -> `167 cases OK`; no args -> `OK (343 files)`; `--root specs/krate-demo-phase8/evidence` -> `OK (347 files)` exit 0. |
| FR-056 | pass | lane-common.mjs:166-186 extractJsonBlock; lane-t8-trial.mjs:203-231 runRound; self-test `PASS 89/89 checks`. |
| FR-056a | pass | lane-t8-trial.mjs:224 reminder sentence; FIELD_REMINDERS; checks at :1008-1012 within 89/89. |
| FR-057 | pass | storeRound :168 polish; continueTrial :267-278; SC-025 self-test cases pass. |
| FR-058 | pass | lane-common.mjs:73-82 countTrial; lanes.md:18-26 equals TRIAL_COUNTING_SENTENCES. |
| FR-059 | pass | lane-common.mjs:88-100 versionNeutralHash; checkLaneU8Judgement :315-351; checkLaneP8Record :285-309; SC-028 cases pass. |
| FR-060 | pass | catalog-contract.test.mjs 41/41; glob added to package.json test:contracts, demo-ci.yml:110, guard-ci-gates.js:128. CI proof is SC-023. |
| FR-061 | pass | vitest of phase files: `Test Files 19 passed (19) Tests 309 passed (309)`; plus 3 files, 22 tests; `npm run typecheck` exit 0; `npm run lint` exit 0. |
| FR-062 | pass | package.json diff changes only test:contracts; no lockfile or contracts/package.json change. |
| FR-063 | pass | `git status --porcelain` filtered for plugins/, dsp/, tests/, apps/krate-demo/host is empty. |
| FR-064 | pass | `git diff --stat HEAD -- contracts/demo-file authoring/FORMAT.md src/validator/rules.ts` empty; format-doc.test.ts passed. |
| SC-001 | pass | `Test Files 18 passed (18) / Tests 278 passed (278)`; export-pack-cli.test.ts:169-171 exactly five parts; :213-216 usage error exit 2 and unchanged tree. |
| SC-002 | pass | authoring-pack-profundum.test.ts:95 `{ parameters: 91, pages: 5, features: 15, presets: 73, scenarioHints: 10, patterns: 3 }`; `sha256sum` of the fixture gives `d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8`. |
| SC-003 | pass | `# tests 41 / # pass 41 / # fail 0 / # skipped 0 / # todo 0`; 21 planted cases each fail with exactly additionalProperties; `ok 3 - valid: example-catalog.json`. |
| SC-004 | pass | catalog-complete.test.ts 22 planted cases plus `SC-004 no difference for the Profundum pack`; validator-tables FR-020 cases (example, profundum). |
| SC-005 | pass | 9 action examples plus walkthrough.json each `0 errors, 0 warnings, 0 review items`; refusal cases exit 1 with code prefix and no pack directory (export-pack-cli.test.ts:446-451). |
| SC-006 | pass | pack-schema.test.ts FIXTURE_COUNT = 142, disagreements `[]`; independent count 143 files including invalid/index.json. |
| SC-007 | pass | `SC-007 FORMAT.md and AUTHORING.md are byte copies` in both pack tests. |
| SC-008 | pass | `SC-008 two builds are byte-identical`; leak sentinel cases pass; two real exports identical by transitivity through SC-001 (export-pack-cli.test.ts:174-176). |
| SC-009 | pass | 7 refusal cases plus snapshot-changing and 3 write-failure cases pass. Nit: titles print `exits NaN` because `%i` at :250 formats the setup function; assertions are correct. |
| SC-010 | pass | export-pack-cli.test.ts:333-342 recompute bytes, characters, sha256 and compare stdout exactly; `PD8 a leading BOM is counted` passed. |
| SC-011 | pass | `SC-011 the committed AUTHORING.md passes` plus all planted cases passed. |
| SC-012 | pass | seven SC-012 content cases passed. |
| SC-013 | pass | import-graph test passed with non-vacuity check (:471-480); `lint-demo-no-ai: OK (343 files)`. |
| SC-014 | pending-lane | Lane P8 not run: `lane-p8-pack.mjs --check` -> `refused: ...records/lane-p8/result.json missing`, exit 2. Automatable parts green (SC-004 Profundum, SC-005 0/0/0, self-test 89/89). |
| SC-015 | pending-lane | Lane U8 not run: `lane-u8-review.mjs --check` -> `refused: run lane P8 first`, exit 2. U8 --check logic passes in T8 self-test. |
| SC-016 | pending-lane | Lane T8 not run: `lane-t8-trial.mjs --check` -> `refused: no trial record under specs/krate-demo/trials`, exit 2. Self-test `lane-t8-selftest: PASS 89/89 checks`. |
| SC-017 | pending-lane | User judgement (milestones 3 and 4) in the T8 record.md; does not exist yet. |
| SC-018 | pending-lane | Lessons and resolutions need record.md; self-test cases for lessons pass. Tree currently green (vitest 278/278, contract 41/41). |
| SC-019 | pass | `lint-demo-no-ai self-test: 167 cases OK`; `OK (343 files)`; `--root specs/krate-demo-phase8/evidence` `OK (347 files)`; dependencies `{ "ajv": "8.20.0" }` unchanged; no lockfile diff. |
| SC-020 | pass | `lint-demo-plugin-names self-test: 11 cases OK`; `OK (229 files, 9 plugin names)`. |
| SC-021 | pass | Phase base 5373037766c82a51c631584c2d7929f82cf55a81; `git diff --name-only <base> -- plugins dsp tests apps/krate-demo/host` empty; `git status --porcelain` on those paths empty. base..HEAD is vacuous until the main loop commits. |
| SC-022 | pass | `npm run typecheck` exit 0; `npm run lint` (eslint . --max-warnings 0) exit 0. |
| SC-023 | pending-ci | See PENDING-CI list. |
| SC-024 | pass | `lane-t8-selftest: PASS 89/89 checks`, SC-024 checks at lane-t8-trial.mjs:943-1012. |
| SC-025 | pass | Same self-test run, checks at :1067-1086. |
| SC-026 | pass | Same self-test run, checks at :1127-1137 (accepts `deep sub bass with a sharp attack`). |
| SC-027 | pass | Same self-test run, :1145-1156. |
| SC-028 | pass | Same self-test run, :1172-1208. |
| SC-029 | pass | Same self-test run, :1098-1119. |
| CC-coordinates | pass | Closed catalog schema, no x/y/width/height/index/vstId/path member; 41/41; grep for input-injection and geometry terms 0 hits; nothing under host/ or presentation/ changed. |
| CC-no-ai | pass | Only test:contracts changed in package.json; lockfile unchanged; no-ai lint runs as quoted in SC-019. |
| CC-validate | pass | No path into the engine; compile.ts:222-246 unchanged (not_validated, demo_file_changed). |
| CC-param-path | pass | No plugin, Presentation API or host code changed; only validator/tables.ts +2 lines. |
| CC-threads | pass | Not applicable: TypeScript, docs and Node tooling only; audio-thread lint not run. |
| CC-generic | pass | `lint-demo-plugin-names: OK (229 files, 9 plugin names)`; manual grep of apps/krate-demo/src no hits. |
| CC-contracts | pass | catalog $id urn:krate-demo:catalog:v1, schemaVersion const 1; `schema-version-2.json fails with exactly const at /schemaVersion`; examples/format/pack-schema vitest `Test Files 4 passed (4), Tests 72 passed (72)`. |
| CC-state | pass | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left`; `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom`. |
| CC-real-setup | pass | 0 hits for system-folder paths in phase tests; tests use useTempDir; lane scripts load Profundum only from the build tree. |
| CC-warnings | pass | typecheck and lint exit 0; no C++ changed. Lane P8 runs check-build-warnings itself. |
| CC-lints | pass | `lint-serial-test-runs: clean (76 files)`; `lint-test-scope: OK`; `lint-tidy-scope: OK`; `lint-float-bit-goldens: clean (2305 files scanned)`. lint-odr not run (no C++ change). |
| CC-tidy | pass | Not applicable: no C++ changed. |
| CC-lanes | pass | lanes.md has entries for P8, U8, T8 and CI; all four scripts exist; `lane-t8-selftest: PASS 89/89 checks`. Lane records do not exist yet, which is correct. |

## Lanes for the main loop

All entries are in `specs/krate-demo-phase8/evidence/lanes.md`. After they run, the main loop runs `{phase: 8, stage: "verify"}`.

| Lane | Items | Entry | User does first | Record it writes |
|------|-------|-------|-----------------|------------------|
| P8 | SC-014 (and FR-033 prerequisite) | `## Lane P8` (lanes.md:34-45), `node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs`, then `--check` | Nothing else running; cmake answers; the cache's install lines OFF | `specs/krate-demo-phase8/evidence/records/lane-p8/result.json` and siblings |
| U8 | SC-015, FR-033 | `## Lane U8` (lanes.md:47-58), `lane-u8-review.mjs`, then `--check` | Lane P8 `--check` passes | `specs/krate-demo-phase8/evidence/records/lane-u8/judgement.md` |
| T8 | FR-050 to FR-054, SC-016, SC-017, SC-018 | `## Lane T8` (lanes.md:60-72), `lane-t8-trial.mjs start`, `round`, `continue`, `finish`, `--check` | U6, P8 and U8 `--check` pass; pandoc present; no existing record directory | `specs/krate-demo/trials/<YYYY-MM-DD>-profundum-phase8-<n>/record.md` and round files |

If the trial gives lessons that change a sidecar, rerun in the order P6, U6, fixture refresh, P8, U8 (lanes.md row "The lessons (main loop)").

## PENDING-CI list

Proved only by the one pull request into main that the user opens for the whole Krate Demo roadmap. A feature-branch push runs no CI. Nothing was pushed.

- SC-023: `demo-ci.yml` job `orchestrator-windows`, steps typecheck (:69), lint (:79), vitest (:89), contract tests (:106; command at :110 includes `contracts/catalog/*.test.mjs`), no-ai self-test (:172) and check (:181), plugin-names self-test (:190) and check (:199). `ci.yml` job `generated-artifacts`, step "Commit gate mirrors CI lint". Each step must pass. Local evidence: `lint-gate-mirrors-ci --self-test` `19 cases OK`; `OK (72 workflow checks, all mirrored)`; catalog contract 41/41; vitest 278/278.

## Implementation notes

- T002: placeholders carry `eslint-disable-next-line @typescript-eslint/no-unused-vars` comments, because `reportUnusedDisableDirectives` is error; each later task had to remove its own.
- T031: reported BLOCKED on a spec conflict. FR-050's whole-word rule rejected the spec's example phrase "deep sub bass with a hard attack" because Profundum has the preset "Hard Attack" (self-test was 88/89). The final self-test is `PASS 89/89 checks` with the phrase `deep sub bass with a sharp attack` (option (a), a one-string change). FR-050 and SC-026 spec text may still say "hard attack"; the main loop should confirm that ruling and align spec.md.
- T031 additions beyond PD11: `REQUEST_TEMPLATE` export; lane P8 result.json and lane U8 judgement.md formats; Profundum build version 1.1.3.1 in the SC-024 planted project; `round` refuses without the previous message.txt.
- T013: the demo-file schema file list is duplicated in bundle-schema.ts because `SCHEMA_FILES` in schemas.ts is not exported.
- T014: the pre-rename absence check uses `fsp.lstat` outside the PackFsOps seam.
- T020: `snapshot.pluginId` and `pluginVersion` come from the authoring view's plugin, equal to the snapshot's by construction.
- T021: sort is plain code-unit order; a MIDI type in both lists is one `differs` with value `supported and unsupported`.
- T022 and T040: the plan's `action-wait.json` plant cannot be written (a zero-length segment is outside limits), so `action-load_preset.json` holding set_parameter bytes is used; the `plugin_version_differs` plant uses 1.1.0.0, not 1.2.0.1 (that is an error).
- T023: AUTHORING.md documents 85 catalog paths (61 below the seven authoring members), against the 59 PD10 counted.
- T050: the planned red-then-green check for the CI/gate mirror could not go red, because `tools/lint-gate-mirrors-ci.js` reads only the first quoted glob of a `node --test` line and does not flag extras in the gate. A throwaway comparison script was used instead. Follow-up for the main loop (out of scope here): make the lint read every quoted glob.
- T016: the Profundum bass_morph segment loads `preset.harmonic.morph_span` because endpoints A and B are identical in the default state. Lane U8 should look at this.
- T001: tasks.md:10 names fa0c2acc1 as base; the actual base is 5373037766c82a51c631584c2d7929f82cf55a81.

## Remaining steps for the human loop

1. Review the working tree (all work is uncommitted; no phase-8 commit exists).
2. Run lanes P8, U8 and T8 above, then the main loop runs `{phase: 8, stage: "verify"}`.
3. Commit. CI runs only on the single roadmap-wide pull request into main, never per phase.
