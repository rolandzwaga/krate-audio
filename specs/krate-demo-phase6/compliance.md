# Krate Demo Phase 6 (krate-demo-phase6) Compliance Report

**Overall status: AWAITING MAIN-LOOP LANES.** No item fails or is partial. Open items: pending-lane (FR-060, FR-066, FR-072, SC-001 to SC-006, SC-008, SC-009, SC-012, SC-013, SC-017, SC-021, SC-024 to SC-026) and pending-ci (SC-022). Nothing is pushed or committed.

Gate evidence quoted in the rows: `npm run test:contracts` 205 pass / 0 fail / 0 skipped; `npm test` 53 files, 873 tests passed, 0 skipped; `tsc --noEmit` exit 0; `eslint --max-warnings 0` exit 0; `check:no-ai` OK (245 files); `check:plugin-names` OK (183 files, 9 plugin names); opt-in `metadata-fixture.test.ts` 4/4 on the build-tree host.

## Compliance table

| ID | Verdict | Evidence |
|----|---------|----------|
| FR-001 | pass | plugin-metadata.schema.json:3 `$id` urn:krate-demo:plugin-metadata:v1; :8 requires schemaVersion, generatedBy, plugin, build, sources, authoring, adapter, patterns; schemaVersion const 1; no timestamp member; every object closed (contract test passes). generate.ts:308-322 fills it. test:contracts 205 pass. |
| FR-002 | pass | authoring-view.schema.json:3 `$id` urn:krate-demo:plugin-metadata:v1:authoring-view; all objects additionalProperties:false; contract tests refuse vstId, index, x, y, width, height, rect, path, file and integer id at top level, parameter, value, page, preset, pattern. views.ts:11-18 validates it alone. |
| FR-003 | pass | authoring-view.schema.json:45-94 `$defs.parameter`; normalizedRange prefixItems [0,1]; stepCount/values if/then at :75, :83 (limit 256, PD11). Contract tests for missing displayUnit/displayFormat/normalizedRange, [0, 2], stepped without values pass. |
| FR-004 | pass | authoring-view.schema.json:142-153 `$defs.page`; types.ts:36-43 DemoPage matches. |
| FR-005 | pass | authoring-view.schema.json:155-167 `$defs.feature`; types.ts:45-53 matches. |
| FR-006 | pass | authoring-view.schema.json:169-185 `$defs.preset` (id, name, category; no path member). presets.ts:126-134. |
| FR-007 | pass | authoring-view.schema.json:187-199 `$defs.hint` (incl. optional documentationSectionIds per the T031 ruling). Contract tests 'scenarioHints [] passes' (snapshot, sidecar) and vitest 'no hints still writes a snapshot' green. |
| FR-008 | pass | join.ts:112 and generate.ts:265-268 carry anchors unchanged; grammar at authoring-view.schema.json:31-37; no code under src/metadata reads a manual. |
| FR-009 | pass | sidecar.schema.json:3 `$id` urn:krate-demo:plugin-sidecar:v1; sidecar.ts:78-86 refuses another version before the schema; vitest 'readSidecar of a schemaVersion 2 sidecar throws schema_version' green. |
| FR-010 | pass | midi-pattern.schema.json:3 `$id` urn:krate-demo:midi-pattern:v1; noteOn/noteOff only; velocity 1..127; patterns.ts:44-74 rule checks. Contract tests refuse controlChange, pitchBend, velocity 0. |
| FR-011 | pass | All IDs `$ref` common#/$defs/elementId (authoring-view.schema.json:29; plugin-metadata.schema.json:63, :84, :98; midi-pattern.schema.json:11). references.ts:10-35 duplicate_id across six kinds. DS1 refusals green in sidecar and snapshot. |
| FR-012 | pass | DS14 bounds in the schemas (name 64, description 512, shortTexts, anchors, idList, list maxima, events 4096, durationMs 600000); code-point contract tests green. |
| FR-013 | pass | Valid fixtures exist; invalid variants are mutation rows in the two contract tests; `npm run test:contracts`: '# pass 205 # fail 0 # skipped 0'. |
| FR-014 | pass | `npm run check:plugin-names` -> 'lint-demo-plugin-names: OK (183 files, 9 plugin names)'; grep for profundum/seraphis/vorago in src/metadata, src/cli/metadata.ts, patterns/, new schemas: none (rc=1). |
| FR-020 | pass | generate.ts:73-84 inSession shuts down on both paths; :116-132 dump session with empty map; :289-298 sampling session with adapter map; :140-176 checkDumpStable -> dump_unstable. Vitest cases green. |
| FR-021 | pass | adapter.ts:220-222, :354-365 pluginInfo / getParameterDisplay (UnknownParameter before any request); host-protocol.lock.json still 26 methods, contracts/host-protocol unmodified. host-plugin-info.test.ts 4 cases green. |
| FR-022 | pass | generate.ts:245 and :126-128 class_mismatch; plugin facts from classInfo. Vitest 'class_mismatch names both' green. |
| FR-023 | pass | join.ts:84-117 joinOne: dump facts from dump, semantic facts from sidecar; sidecar schema forbids dump facts (contract test green). |
| FR-024 | pass | join.ts:40-49 hidden_parameter_mapped; :76-79 hidden reported; drift.ts:38 skips hidden. Vitest green. |
| FR-025 | pass | join.ts:52-63 duplicate_mapping; drift.ts:37-46 parameter_added; references.ts:10-35. Vitest green. |
| FR-026 | pass | join.ts:120-124 values at i/stepCount (max 256); :87-93 enumeration_unnamed; :127-133 duplicate-name warning. Vitest green. |
| FR-027 | pass | join.ts:96 needs; generate.ts:256-261; display.ts:12 TABLE_POINTS i/10; :46 samples only 'table'. Vitest green. |
| FR-028 | pass | display.ts:41-79 restart/edit counting, one reset, D0/D1 compare at 1e-9/1e-6, baseline_not_restored (:99-117). Vitest green. |
| FR-029 | pass | join.ts:102-105; vitest 'isAutomatable equals canAutomate; name defaults to title' green. The Profundum 1001 half is in metadata-profundum.test.ts SC-002 (lane P6). |
| FR-030 | pass | presets.ts:48-134 (preset_root_missing, header read, preset_unreadable, foreign_preset, duplicate_preset_file, path + sha256); drift.ts:66-76. Vitest green. |
| FR-031 | pass | patterns.ts:138-148 loadPatterns; per-file checks :76-130; generate.ts:269, :321. Vitest green. |
| FR-032 | pass | references.ts:55-120 checkReferences (every rule, page_cycle). metadata-references.test.ts green. |
| FR-033 | pass | drift.ts:29-77, generate.ts:248-249 throws `drift` before anything is written; one vitest case per kind plus metadataCommand cases. |
| FR-034 | pass | snapshot.ts:25-56 ordering and `canonicalJson + '\n'`; vitest determinism cases green. |
| FR-035 | pass | generate.ts:301-305; bundle-hash.ts:41-76 (DS4, bundle_link_refused); cli/metadata.ts:152-158 writes plugin-build. Vitest green. |
| FR-036 | pass | cli/metadata.ts:96-104 and record.ts:193-224 check build equals plugin-build member for member. Vitest green. |
| FR-037 | pass | generate.ts:271-274, views.ts:11-32. Vitest green. |
| FR-038 | pass | diff.ts:191-233 diffSnapshots/formatChanges ('no change'); readOldSnapshot :29-51; metadata-diff.test.ts green (45 cases in the evidence run). |
| FR-039 | pass | generate.ts:211-232 formatReport; vitest report case green. |
| FR-050 | pass | metadata/index.ts:48-67 MetadataProvider; generate.ts:43-53 GenerateOptions; types without vstId/index/path; opt-in metadata-fixture.test.ts 4/4. |
| FR-051 | pass | cli/metadata.ts:123-184 metadataCommand; run.ts:61; help.ts lists `metadata`; work dir under os.tmpdir() (:138). metadata-cli and metadata-command vitest green. |
| FR-052 | pass | record.ts:165-226 checkPluginMetadata (version before schema, stamp check, formatVersion 1). metadata-record.test.ts 9 cases green. |
| FR-053 | pass | kinds.ts:24, :46 REPLAY_INPUTS [part segment-replay, part replay-map, whole plugin-build], narrowedBy removed; parts.ts:93-103; project.schema.json:53-61 (schemaVersion still const 1); record.ts:310-321. |
| FR-054 | pass | staleness.ts:93-114; staleness.test.ts:365-410 cases 4a/4b; evaluate.test.ts:412-463; 15-file vitest run 289/289. |
| FR-055 | pass | cli/metadata.ts:141-169 in-memory checks then stage-and-rename (writeFilesAtomic :62-80); crash/hang/invalid-sidecar/drift cases green. Note: a rename fault between the two renames can leave plugin-build.json replaced (PD9 accepts; covered by a test); not a failed or refused generation. |
| FR-056 | pass | snapshot.ts:66-77, record.ts:173-181, sidecar.ts:78-86, patterns.ts:85-95 version checks before schema. Vitest green. |
| FR-057 | pass | usage.ts metadata branch requires --host and --sidecar; init unchanged; contract test and vitest ('init's manifest bytes equal Phase 4's') green. |
| FR-060 | pending-lane | Content verified on plugins/profundum/demo/metadata.json: 91 parameters, none with vstId 4..7; 5 pages; 15 features; 73 presets with descriptions and useCases (0 mismatches against MANUAL.md Factory Library, 73 rows); 10 hints each naming a feature. metadata-profundum-sidecar.test.ts green. Zero-drift against the built Profundum needs lane P6; record specs/krate-demo-phase6/evidence/records/lane-p6/result.json does not exist yet. |
| FR-061 | pass | apps/krate-demo/patterns/ holds pattern.single_low_note, pattern.repeated_low_notes, pattern.low_octave_walk, exactly the IDs the hints name; plugin-neutral; vitest green. |
| FR-062 | pass | `git status --porcelain=v1 --untracked-files=all -- plugins/` prints only '?? plugins/profundum/demo/metadata.json'; `git diff --name-only 5f5a3311697640d66105cd81307da2247ed5b5d0..HEAD -- plugins/` prints nothing (HEAD is still the base). Formal base..HEAD check re-runs after the main loop commits (SC-019). |
| FR-063 | pass | tests/fixtures/metadata/fixture-sidecar.json maps output.gain to 0 and output.bypass to 1 matching fixture_ids.h:27-28; fixture-presets holds .gitkeep only, not ignored; fixture plugin unchanged. |
| FR-064 | pass | In the Profundum sidecar note.portamento has no page and no page lists it; MAIN 17, SECTIONS 59, MODULATION 24, SETTINGS 0. Vitest green. |
| FR-065 | pass | 62 sidecar parameters start 'Per endpoint'; equal to sound_param_table.h:65 kSoundRows (62 = 62, differences [] []); each lists morph.edit_target; feature.bass_morph describes the A/B workflow. Vitest green. |
| FR-066 | pending-lane | Automatable half verified: every parameter, feature, hint and page carries at least one DS14 anchor (231 anchors, all map to real MANUAL.md headings); vitest 'every description-bearing entry has a DS14 anchor' green. User-review half is lane U6; record specs/krate-demo-phase6/evidence/records/lane-u6/judgement.md does not exist yet. |
| FR-070 | pass | `npx vitest run tests/unit/metadata- tests/unit/host-plugin-info.test.ts`: 'Test Files 18 passed (18), Tests 238 passed (238)'; staleness/evaluate/others 289/289; rest of tests/unit 346/346; all 53 unit files green, none skipped. |
| FR-071 | pass | tests/host-real/metadata-fixture.test.ts:152-237, run on the build-tree host and fixture: 'Test Files 1 passed (1), Tests 4 passed (4)'; also in records/native/metadata-fixture.md. |
| FR-072 | pending-lane | tests/host-real/metadata-profundum.test.ts exists (SC-001, 002, 003, 004, 005, 006, 008, 009, 012, 013, 017, 024, 025, 026), opt-in. Needs a Profundum bundle build, which no agent may run: lane P6 (`node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs`), status 'pending: lane P6'; records/lane-p6/result.json does not exist yet. |
| FR-073 | pass | package.json:13 test:contracts globs; demo-ci.yml:110 same five globs; guard-ci-gates.js:124-127; `node tools/lint-gate-mirrors-ci.js` -> 'OK (72 workflow checks, all mirrored)'; native-windows steps 'metadata fixture' and 'metadata profundum' added. CI execution is SC-022. |
| FR-074 | pass | `check:no-ai` -> 'lint-demo-no-ai: OK (245 files)'; `check:plugin-names` -> 'lint-demo-plugin-names: OK (183 files, 9 plugin names)'; lint tools unchanged. |
| FR-075 | pass | No .cpp/.h/.hpp/.cc/.cmake/CMakeLists in git status (exit 1); host-protocol unmodified, 26 methods. |
| FR-076 | pass | tsc --noEmit exit 0; eslint --max-warnings 0 exit 0; test:contracts 205/205; vitest 238 + 289 + 346 = 873 passed, 0 failed, 0 skipped. |
| SC-001 | pending-lane | Gate half PASS (npm test 873/873; 'hidden entries are left out and reported', 'hidden_parameter_mapped'; sidecar 'toHaveLength(91)'). Lane P6 not run: lanes.md 'pending: lane P6'; will write records/lane-p6/result.json and vitest.log. |
| SC-002 | pending-lane | Lane-only (spec.md:658-660). Lane P6 has no record; will write records/lane-p6/vitest.log and result.json. |
| SC-003 | pending-lane | Gate half PASS: test:contracts 205/205 (ok 54-112 plants refused; 'ok 50 valid fixture authoring-view.json passes'); vitest authoringView and type-level cases; typecheck exit 0. Lane half (Profundum authoring view validates) waits on records/lane-p6/vitest.log. |
| SC-004 | pending-lane | Gate half PASS (values at i/stepCount, enumeration_unnamed, duplicate-name warning). Lane half (live dump check for 1 <= stepCount <= 256) waits on records/lane-p6/. |
| SC-005 | pending-lane | Contract half PASS (ok 115-117, 124-126); fake-host display, restart and restore cases PASS. Profundum half (units, formats, 11-point tables, D0/D1 rule) waits on records/lane-p6/. |
| SC-006 | pending-lane | Gate half PASS (preset_added/removed, foreign_preset, preset_unreadable, preset_root_missing; sidecar '73 presets'). Live half (73 SHA-256s, class ID 94C64960F7E844BEB439A0F395AF84C9) waits on records/lane-p6/. |
| SC-007 | pass | test:contracts 'ok 164 - snapshot: scenarioHints [] (SC-007) passes', 'ok 165 - sidecar: scenarioHints [] (SC-007) passes'; vitest 'no hints still writes a snapshot'. |
| SC-008 | pending-lane | Gate half PASS (one case per drift kind; metadataCommand cases per kind). Native fixture half re-run: metadata-fixture.test.ts EXIT=0, 'Tests 4 passed (4)', incl. planted copy without Gain -> parameter_added naming ParamID 0 and class_mismatch plant. Profundum half waits on records/lane-p6/drift-plant.txt (not yet written). CI half: demo-ci.yml :381-392. |
| SC-009 | pending-lane | Gate half PASS (diff line kinds, 'no change' regeneration, manifest sha256 equals new files). Profundum stamp and independent bundle-hash recomputation wait on records/lane-p6/bundle-hash.json and regeneration.txt. |
| SC-010 | pass | Version-2 refusals naming 2 and 1 before the schema: snapshot, sidecar, patterns, record vitest cases; node --test 'ok 154', 'ok 155', 'ok 41'. |
| SC-011 | pass | metadata-references cases per FR-032 rule; metadata-schemas DS1 refusals; node --test ok 132-153 refusals and 'ok 169/170' accepts osc2, env_12_mode (and ok 171-172 for snapshot). |
| SC-012 | pending-lane | Gate half PASS (midi-pattern contract ok 33; vitest pattern rule cases; 'every suggestedMidiPatternId names a repo pattern'). Lane half (resolution in the generated Profundum snapshot) waits on records/lane-p6/vitest.log. |
| SC-013 | pending-lane | Gate half PASS ('two generations byte-identical'; 'reordered sidecar arrays give the same bytes'). Native half re-run: '✓ two generations give byte-identical snapshots (SC-013) 834ms', 'Tests 4 passed (4)'. Profundum half waits on records/lane-p6/vitest.log. |
| SC-014 | pass | staleness.test.ts cases 4a (:368-378), 4b (:380, :391, :402); rules-table.test.ts:134-136; node --test 'ok 202', 'ok 178'. |
| SC-015 | pass | metadata-cli.test.ts usage errors exit 2 ; '--help lists metadata'; metadata-command.test.ts success, work dir under os.tmpdir() (:321-326), 'git status --porcelain -- apps/krate-demo plugins unchanged' (:337-346). |
| SC-016 | pass | metadata-command.test.ts crash, hang, invalid-sidecar and drift cases leave snapshot, build file and manifest byte-identical. |
| SC-017 | pending-lane | Gate half PASS (adapterMaps typecheck, fake-host session opens without ParameterMapMismatch). Native half re-run PASS (maps drive a third session, |read - 0.5| <= 1e-6; 'Tests 4 passed (4)'). Profundum half (0 missing IDs, two loadPreset calls) waits on records/lane-p6/vitest.log. |
| SC-018 | pass | host-plugin-info.test.ts 'pluginInfo returns the plugin.load result as sent', 'getParameterDisplay returns value and valueString', 'neither type has a VstParamId member' (:140-162); typecheck exit 0; host-api-types.test.ts unchanged vs 5f5a33116. |
| SC-019 | pass | `git diff --name-only 5f5a3311697640d66105cd81307da2247ed5b5d0..HEAD -- plugins/` printed nothing; `git ls-files --others --exclude-standard -- plugins/` printed 'plugins/profundum/demo/metadata.json'; `git diff --name-only -- plugins/` printed nothing. `check:no-ai` OK (245 files); `check:plugin-names` OK (183 files, 9 plugin names). The base..HEAD command must be re-run after the main loop commits. |
| SC-020 | pass | typecheck EXIT=0; lint EXIT=0; `npm test` EXIT=0 'Test Files 53 passed (53) / Tests 873 passed (873)', 0 skipped; test:contracts '# tests 205 / # pass 205 / # fail 0 / # skipped 0'. |
| SC-021 | pending-lane | Lane U6 has no record (records/lane-u6/judgement.md does not exist); precondition (a passing lane P6 record for the current sidecar SHA-256) unmet. Pass line will be 'lane-u6-review: PASS 6/6 checks'. User's judgement. |
| SC-022 | pending-ci | Needs the roadmap PR's Windows CI run (see PENDING-CI list). Local: test:contracts 205/205, vitest 873/873, metadata-fixture 4/4; metadata-profundum.test.ts has not run (lane P6). |
| SC-023 | pass | metadata-cli/metadata-command vitest ('init's manifest bytes equal Phase 4's (SC-023)', usage errors, second run without --sidecar); node --test 'ok 205 schemaVersion stays const 1 and no sidecar or host member is added'. Golden SHA-256 893c6132...1296. |
| SC-024 | pending-lane | Sidecar-level PASS (:121-141: Core Body listed by main and sections; Morph Mod Amount by main and modulation; Note Portamento no page, listed nowhere). Generated-snapshot half waits on records/lane-p6/plugin-metadata.json and vitest.log. |
| SC-025 | pending-lane | Sidecar-level PASS (62 per-endpoint parameters equal the oracle set, each relates Edit Target; Bass Morph feature relates Edit Target). Generated-snapshot half waits on records/lane-p6/vitest.log. |
| SC-026 | pending-lane | Sidecar-level anchor check PASS. Lane P6 anchor half and lane U6 review half have no records yet ('pending: lane P6', 'pending: lane U6'). |
| SC-027 | pass | node --test 'ok 202 replay-map part form validates (SC-027)', 'ok 203', 'ok 205'; vitest 'the replay-map part form round-trips, members in order kind, part, fingerprint, snapshotSha256'. |
| CC-coordinates | pass | Searched this phase's files for geometry members; only Phase 5 editor-size code, contract-test plants (plugin-metadata-contract.test.mjs:114-116) and prose in metadata.json:1029. No input-injection API hits. test:contracts 205/205. |
| CC-no-ai | pass | `lint-demo-no-ai: OK (245 files)`; self-test '165 cases OK'; package.json diff is only the test:contracts glob line; package-lock.json unchanged; no network or model SDK imports in src/metadata or cli/metadata.ts. |
| CC-validate | pass | No engine path added (src/engine/index.ts still a stub); replay gate untouched (record.ts:359-368, checkGate :269-288); only the replay rows' input changed to part('replay-map'). |
| CC-param-path | pass | Parameter writes go through param.set/param.get (display.ts:87-89); getParameterDisplay is read-only; sets happen in a discarded sampling session; Presentation API untouched. |
| CC-threads | pass | No C++ or Presentation API change; `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline`. |
| CC-generic | pass | `lint-demo-plugin-names: OK (183 files, 9 plugin names)`; self-test '11 cases OK'; no plugin names in src/, new schemas or patterns/. |
| CC-contracts | pass | All schemas versioned (const 1, `$id` urn:...:v1) and version-checked where read (sidecar.ts:82-87, patterns.ts:87-92, snapshot.ts:68-73, record.ts:173-178); `-t "version|schemaVersion"` 'Test Files 4 passed (4) / Tests 9 passed'; test:contracts 205/205. |
| CC-state | pass | No plugin source changed; `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left`; `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom`. |
| CC-real-setup | pass | No system-folder or ProgramData use in this phase's tests or scripts (only test vendor strings and temp bundles); real-host tests load only the explicit env path; host session redirects APPDATA/USERPROFILE; lane P6 builds with both install options OFF (checkInstallsOff, lane-p6-profundum.mjs:209). |
| CC-warnings | pass | typecheck and lint exit 0 with no output; no C++ changed; native build log: 'check-build-warnings: OK (no warnings in specs/krate-demo-phase6/evidence/records/native/build.log)', log ends 'BUILD_EXIT=0'. |
| CC-lints | pass | lint-serial-test-runs 'clean (76 files)'; lint-test-scope 'OK'; lint-tidy-scope 'OK'; lint-float-bit-goldens 'clean (2305 files scanned)'; lint-odr 'OK - 1160 definitions scanned, no cross-file name collisions.'; lint-gate-mirrors-ci 'OK (72 workflow checks, all mirrored)'. |
| CC-tidy | pass | Not applicable: no .cpp/.h/.hpp/.c/.cmake/CMakeLists in the diff or untracked files (FR-075, spec Non-goals). |
| CC-lanes | pass | specs/krate-demo-phase6/evidence/lanes.md lists lanes P6, U6 and CI with scripts (both `node --check` ok), preconditions, records and pass lines; statuses 'pending: lane P6', 'pending: lane U6', 'pending: CI'; no lane-p6 or lane-u6 records exist yet, as expected. |

## Lanes for the main loop

Lane P6 is run by the main loop. Lane U6 needs the user. After the lanes have run, the main loop runs `{phase: 6, stage: "verify"}`.

### Lane P6: Profundum metadata (lanes.md "Lane P6", status 'pending: lane P6')
- Items: FR-060, FR-072, SC-001 to SC-006, SC-008, SC-009, SC-012, SC-013, SC-017, SC-024, SC-025, SC-026 (anchor half).
- Command: `node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs`.
- What first: the script checks busy machine, cmake, inputs and the CMake cache (both install options OFF, `checkInstallsOff`, lane-p6-profundum.mjs:209), then configures and builds Profundum with installs OFF. The user should unload any Profundum instance from hosts before the build.
- Record it will write: `specs/krate-demo-phase6/evidence/records/lane-p6/` with `result.json`, `vitest.log`, `plugin-metadata.json`, `plugin-build.json`, `generation-report.txt`, `regeneration.txt`, `drift-plant.txt`, `bundle-hash.json`. Pass line at lane-p6-profundum.mjs:358.

### Lane U6: sidecar review (lanes.md "Lane U6", status 'pending: lane U6')
- Items: SC-021, FR-066 (review half), SC-026 (review half).
- Command: `node specs/krate-demo-phase6/evidence/lane-u6-review.mjs`; the user fills in the verdicts, then runs it again with `--check`.
- What first: the lane P6 record must have passed for the current sidecar SHA-256 (otherwise `--check` exits 2 'run lane P6 first').
- Record it will write: `specs/krate-demo-phase6/evidence/records/lane-u6/judgement.md`; pass line 'lane-u6-review: PASS 6/6 checks' (lane-u6-review.mjs:170).

## PENDING-CI list

Proved only by the one pull request into main that the user opens for the whole Krate Demo roadmap. A feature-branch push runs no CI, and nothing here is pushed.

- **SC-022** (and the CI half of FR-073, SC-008): demo-ci.yml job `orchestrator-windows` (:49), step 'contract tests' runs all five globs including contracts/plugin-metadata and contracts/midi-pattern with a none-skipped count (:110-113), and the 'vitest' step prints none skipped. Job `native-windows` (:212) builds Profundum with installs OFF (:276); step 'metadata fixture' (:367-378) must print `::notice title=metadata fixture::...`; step 'metadata profundum' (:381-392) must print `::notice title=metadata profundum::...`.

## Implementation notes

- T001: the script replaces the recorded `plugin.module` real path (module-path.ts:92) rather than the raw temp path, after asserting they are the same path ignoring case.
- T002: placeholder bodies pass their parameters in `cause` (this eslint config has no argsIgnorePattern). `writeFileAtomic` decodes a Uint8Array as strict UTF-8 because `FsOps.writeFile` accepts only strings; invalid UTF-8 is refused E_WRITE_FAILED.
- T003: `dumpEntry` signature uses `Omit<..., 'id' | 'title'>` so a plain-number `id` compiles; Gain's fixture default is 0.5 while the real fixture plugin's is 1.0.
- T010: the 129-character ID row asserts `maxLength` (the schema has no `pattern` failure for it).
- T011: the invalid fixture carries demoFileSha256 in place of snapshotSha256 on a replay-map part.
- T016: the 8.3 helper uses `spawnSync` rather than `execFileSync` (types for `windowsVerbatimArguments`).
- T018: lane U6 `--check` hashes `git cat-file --filters HEAD:<path>` instead of `git show` (core.autocrlf makes the two differ); lane P6 checks read-only preconditions before configure; U6 without `--check` keeps an existing judgement.md for the same SHA. lane P6 expects metadata-profundum.test.ts to write five evidence files into KRATE_DEMO_METADATA_EVIDENCE_DIR.
- T021: `expandMidi` is called with the real MidiForm shape (`atMs: 0` and `steps`), not plan 3.8's shorthand.
- T023: `vstId as VstParamId` is used because `types.ts:11` declares no constructor.
- T026: Phase 4's record test 'plugin-metadata before plugin-build' now expects E_PLUGIN_METADATA_STAMP (PD8 puts the stamp check before the input check). Replay rows' reason after a plugin-build flip is 'plugin-build modified/changed'. `checkPluginMetadata` signature is (file, projectDir, manifest).
- T030: step 6 uses schema-valid placeholder `current` tables until step 8; the step-3 message is "class_mismatch: sidecar <id>; loaded <id>".
- T031: the task agent reported **blocked**: FR-066/SC-026 want a `documentationSectionIds` anchor on scenario hints while the frozen hint type and schema had no such member. The final FR-007 evidence lists the hint schema with optional `documentationSectionIds` (the T031 ruling), and the FR-066 row reports every hint carrying an anchor. I did not independently re-verify that the schema change landed beyond the quoted evidence. Other T031 deviations for lane U6: `character.type` name for kCharacterId (600); Voice Mode (1) treated like Note Portamento (no page); Note Portamento also appears in the editor's SECTIONS tab but is listed nowhere per FR-064; page.advanced lists no parameters itself; ASCII '-' used for the manual's minus signs.
- T032: the A/B oracle is read as `{ ids: number[] }`; Profundum's sessions pass Phase 5's `update_state.json` seed, which `generate()` does not take. T032 recorded SC-026 as checking parameters and features only because hints had no anchor member at that time; the lane run should confirm the final test covers hints.
- T040: the exported `writeFileAtomic` writes and renames one file per call, so metadata.ts has a small local two-file stage-and-rename (about 15 duplicated retry lines); the rename-fault test uses `vi.spyOn(nodeFsOps, 'rename')` because `MetadataDeps` is frozen as `{ launcher, clock }`.
- T050 and T051: lanes.md cites the spec Lanes section at spec.md:801-830 (shifted from the task's :797-826).
- T052: `build/krate-demo-probes` was configured with plan PD1's command; only krate_demo_host and KrateDemoFixture were built (-m:2 /nr:false); Profundum was not built.

## Remaining steps for the human loop

1. Review the working tree (nothing is committed; HEAD is still the phase base 5f5a3311697640d66105cd81307da2247ed5b5d0).
2. Run lane P6 (main loop), then lane U6 (the user's review), then the main loop runs `{phase: 6, stage: "verify"}`.
3. Commit; then re-run `git diff --name-only 5f5a3311697640d66105cd81307da2247ed5b5d0..HEAD -- plugins/` for SC-019 and quote it in this report.
4. CI runs only on the single roadmap-wide pull request into main, never per phase; the user opens it.
