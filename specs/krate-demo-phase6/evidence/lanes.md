# Krate Demo Phase 6: the lane register

- **Task:** T051 (`specs/krate-demo-phase6/tasks.md:842-872`). **Date:** 2026-12-18.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:801-830`; the task cites it as `:797-826`,
  the section has since moved down four lines); the SC rows each lane proves (`spec.md:645-797`, cited per lane); plan
  §7.5 "SC map" (`plan.md:1175-1205`) and §10 "Lanes that need the user or the main loop" (`plan.md:1302-1327`);
  Phase 5's form (`specs/krate-demo-phase5/evidence/lanes.md`).
- **Phase base:** `5f5a3311697640d66105cd81307da2247ed5b5d0` (commit `5f5a33116`, "docs(krate-demo): phase 6 spec, plan
  and tasks (plugin metadata catalog)"), HEAD on `feat/krate-demo` before any Phase 6 change and so the parent of Phase
  6's first commit, as T001 recorded it (`specs/krate-demo-phase6/evidence/records/start.md`, "## Phase base"). It is the
  `<base>` of SC-019's two phase-close commands (`spec.md:761-770`), which the comply step runs and quotes in
  `specs/krate-demo-phase6/compliance.md`:
  - `git diff --name-only 5f5a3311697640d66105cd81307da2247ed5b5d0..HEAD -- plugins/`
  - `git ls-files --others --exclude-standard -- plugins/`

  The only path either may print is `plugins/profundum/demo/metadata.json`. The lane scripts read the same base from
  `start.md` through `phaseBase()` (`lane-common.mjs:23-28`) and lane P6 records it in its `result.json`.
- **Order:** P6, then U6, then CI (`plan.md:1325`). U6 refuses to start until lane P6's record passed and names the
  current SHA-256 of `plugins/profundum/demo/metadata.json`, so a sidecar change after P6 means P6 runs again first.
- Lane P6 is run by the main loop, unattended and alone; lanes U6 and CI need the user. No build-stage agent runs any
  of them, and none is in a gate. Each script reads no stdin, asks nothing and opens no socket; a failed precondition
  ends it with exit 2 and the reason named, before anything is launched or written (`plan.md:1307-1308`). The shared
  precondition is Phase 3's `busyMachine()`, re-exported through `specs/krate-demo-phase5/evidence/lane-common.mjs` by
  this phase's `lane-common.mjs:11-15`: a running `cmake.exe`, `MSBuild.exe`, `cl.exe`, `clang-tidy.exe`, a spike, any
  `*_tests.exe` or a node `run-gate.js` refuses the lane.
- A compliance row an SC below proves stays `pending-lane` until its lane's record exists (`spec.md:803-805`); its
  status in this file is `pending: lane <L>` until the main loop runs the lane and writes the result here.

## Lane P6: Profundum metadata

| Field | Value |
|---|---|
| SC | The Profundum halves of SC-001 (`spec.md:651`), SC-002 (:658), SC-003 (:661), SC-004 (:667), SC-005 (:672), SC-006 (:688), SC-008 (:700), SC-009 (:707, including the lane's independent bundle hash), SC-012 (:727), SC-013 (:731), SC-017 (:752), SC-024 (:783), SC-025 (:787) and SC-026's anchor half (:792) (`lane-p6-profundum.mjs:75-76`; plan §7.3 row `metadata-profundum.test.ts`, `plan.md:1152`) |
| Why a lane | A product plugin (`Profundum`) is built and loaded only here, never in a gate (spec "Lanes", `spec.md:807-820`). The build runs in the phase tree `build/krate-demo-probes`, whose cache must hold `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` and `VSTWORK_INSTALL_PRESETS:BOOL=OFF`, so the build of `Profundum` installs nothing and the user unloads nothing (Phase 5 lane P5 precedent, `specs/krate-demo-phase5/evidence/lanes.md:30`). It is still never an agent's step and never a gate, so the main loop runs it, not the user. |
| What the runner does first | Plan §10 row P6 "What first" (`plan.md:1321`), in the script's order (`lane-p6-profundum.mjs:9-16`, `:174-213`): read-only first, 1. nothing else running (`busyMachine()` null); 2. `C:/Program Files/CMake/bin/cmake.exe` answers (`requireTool`); 5. `tools/check-build-warnings.js`, `specs/krate-demo-phase3/evidence/system-listing.mjs`, `apps/krate-demo/tests/host-real/metadata-profundum.test.ts`, `apps/krate-demo/node_modules/vitest` and `plugins/profundum/demo/metadata.json` exist (the lane installs nothing); 6. HEAD and the phase base resolve. Then 3. if `build/krate-demo-probes/CMakeCache.txt` is missing, plan PD1's configure verbatim (`lane-p6-profundum.mjs:53-57`), logged to `configure.log`; 4. `checkInstallsOff` on the cache (both install lines OFF), else exit 2. |
| Exact command | `node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs` |
| What it runs | Plan §10 row P6 "What it runs" (`plan.md:1321`), in order (`lane-p6-profundum.mjs:17-27`): (1) the system-location listing before (Phase 3's `system-listing.mjs` through `listing()`); (2) one capped build `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host -- -m:2 /nr:false` to `build.log`, then `node tools/check-build-warnings.js <log>` (exit 0 required); (3) from `apps/krate-demo`, `npm run test:host -- tests/host-real/metadata-profundum.test.ts` with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_PROFUNDUM_VST3` set to the phase tree's `bin/Release/krate_demo_host.exe` and `VST3/Release/Profundum.vst3`, and `KRATE_DEMO_METADATA_EVIDENCE_DIR` set to a fresh `mkdtemp` directory (PD17) whose evidence files are copied into the record and the directory removed; the test file carries every check FR-072 lists (the drift plant with its own preset-tree copy, plan §7.3 "Planted copies", `plan.md:1154-1169`; the `no change` regeneration through `metadataCommand`; the second generation; the map and preset checks of SC-017), its projects and work directories under `os.tmpdir()`; (4) the independent DS4 recomputation of the build-tree `Profundum.vst3`, written in the script with `node:crypto` and `node:fs` and importing nothing from `apps/krate-demo/src`, compared with the evidence `plugin-build.json` `bundleSha256` and the snapshot's `build.bundleSha256` (SC-009; `lane-p6-profundum.mjs:301-328`); (5) the listing after (taken whenever the listing before was, even after a failed step) and `compareListings`. Profundum is loaded only from the build tree by explicit path, never from a system VST3 folder. |
| Record | `specs/krate-demo-phase6/evidence/records/lane-p6/` (replaced by each run that passes the read-only preconditions; `lane-p6-profundum.mjs:31-36`): `configure.log` (only when the lane configured), `build.log`, `vitest.log`, `generation-report.txt`, `plugin-metadata.json` (the snapshot), `plugin-build.json`, `regeneration.txt` (the `no change` run), `drift-plant.txt`, `bundle-hash.json` (the DS4 listing and the three hashes), `listing-before.json`, `listing-after.json`, and `result.json` holding HEAD, the phase base, the SHA-256 of `Profundum.vst3/Contents/x86_64-win/Profundum.vst3`, `krate_demo_host.exe` and `plugins/profundum/demo/metadata.json`, and pass / fail per check and per SC. Lane U6 reads its `pass` and `sidecar.sha256`. |
| Pass | The script exits 0 with the last line `lane-p6-profundum: PASS <n>/<n> checks (build clean, metadata-profundum green, bundle hash independent, listings identical)` (`lane-p6-profundum.mjs:357-359`): the build exits 0 with both binaries present and a warning-free log; `metadata-profundum.test.ts` exits 0 with vitest's `Tests` line showing every case passed and none failed, skipped or todo (each case asserts its SC's bar as the spec row states it: 91 adapter entries, the 95-ID oracle less 4 to 7, for SC-001; 73 presets with the stated category counts and class ID `94C64960F7E844BEB439A0F395AF84C9` for SC-006; readback within 1e-6 for SC-017; 62 A / B parameters for SC-025); all five evidence files written; the independent bundle hash equals both recorded hashes; the listings compare `identical`; the sidecar unchanged while the lane ran. A bar is never relaxed. |
| Status | pass, 2026-12-18 at `5e5dbec92` (re-run after the lane U6 correction; first pass at `d1a97a31d`): `lane-p6-profundum: PASS 8/8 checks (build clean, metadata-profundum green, bundle hash independent, listings identical)` (`records/lane-p6/result.json`, sidecar `34bed52e...`) |

## Lane U6: sidecar review

| Field | Value |
|---|---|
| SC | SC-021 (`spec.md:773-775`) and the review half of SC-026 (:792-794) |
| Why a lane | The judgement of the drafted Profundum sidecar prose against the manual is the user's (Clarifications Q7, `spec.md:985`; DS12); no agent or gate can give it. |
| What the runner does first | Lane P6 passed for the current sidecar: `records/lane-p6/result.json` exists, its `pass` is true and its `sidecar.sha256` equals the current SHA-256 of `plugins/profundum/demo/metadata.json` (zero drift, so the user reviews a file the plugin agrees with), else exit 2 "run lane P6 first" (`lane-u6-review.mjs:9-11`, `:61-76`). Both forms of the command check it. |
| Exact command | `node specs/krate-demo-phase6/evidence/lane-u6-review.mjs`, then, once every verdict is filled, `node specs/krate-demo-phase6/evidence/lane-u6-review.mjs --check` |
| What it runs | Plan §10 row U6 (`plan.md:1322`; `lane-u6-review.mjs:13-24`): the first form writes `specs/krate-demo-phase6/evidence/records/lane-u6/judgement.md` holding the sidecar's SHA-256 and one section per part of the file (parameters, pages, features, presets, hints), each with `Verdict: ` left empty; a judgement that already names the current SHA-256 is kept, so filled verdicts are never overwritten. The user reads `plugins/profundum/demo/metadata.json` beside `plugins/profundum/MANUAL.md` and fills each `Verdict:` with `accepted` or the corrections wanted. Corrections go into the sidecar; lane P6 then runs again and U6 restarts with a fresh judgement file for the new SHA-256. `--check` compares the recorded SHA-256 with the committed file's bytes as a checkout writes them (`git cat-file --filters HEAD:<path>`, so `core.autocrlf` does not split the hashes; `lane-u6-review.mjs:19-24`). |
| Record | `specs/krate-demo-phase6/evidence/records/lane-u6/judgement.md` (the reviewed file's SHA-256 and the five verdicts) |
| Pass | `node specs/krate-demo-phase6/evidence/lane-u6-review.mjs --check` exits 0 with the last line `lane-u6-review: PASS 6/6 checks (every verdict accepted, SHA-256 equals the committed sidecar)` (`lane-u6-review.mjs:170`): every one of the five verdicts is `accepted` and the recorded SHA-256 equals the committed file's (SC-021). |
| Status | pass, 2026-12-18 at `5e5dbec92`: `lane-u6-review: PASS 6/6 checks (every verdict accepted, SHA-256 equals the committed sidecar)` (`records/lane-u6/judgement.md`, sidecar `34bed52e...`; round 1 corrected Portamento's page listing, FR-064) |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-022 (`spec.md:776-778`; FR-073), and the CI halves listed in the PENDING-CI list below |
| Why a lane | Only the user triggers CI (their account). CI runs only on the single roadmap-wide pull request into `main`, which the user opens; the main loop commits, and nothing in this phase pushes or triggers a workflow (T050 writes the workflow, not pushed). |
| What the runner does first | The user opens the roadmap-wide pull request into `main`. |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` |
| What it runs | `demo-ci.yml` job `orchestrator-windows` (`demo-ci.yml:49`): `typecheck` (:69-77), `lint` (:79-87), `vitest` with its none-skipped count (:89-104), `contract tests` over the five globs `contracts/project`, `contracts/host-protocol`, `contracts/host-session`, `contracts/plugin-metadata` and `contracts/midi-pattern` with its none-skipped count (:106-121), the no-ai and plugin-names checks with their self-tests (:172-210); job `native-windows` (:212): configure `KRATE_PRESENTATION_API=ON` with both install lines OFF (:267-270), "Build native targets" with `Profundum` in the target list (:272-281), "Compiler warning check" (:283-291), then "metadata fixture" (:367-378) and "metadata profundum" (:381-392) through `npm run test:host`. |
| Record | The job log lines quoted in `specs/krate-demo-phase6/compliance.md` |
| Pass | See the PENDING-CI list below. |
| Status | pending: CI |

## Order and stop rule

- The main loop runs P6 alone, then the user runs U6, then lane CI runs whenever the user opens the pull request. U6
  refuses with "run lane P6 first" unless lane P6's record passed and names the current sidecar SHA-256, so a sidecar
  correction from U6 means P6 runs again before U6 restarts.
- A lane that ends with exit 2 on a precondition (busy machine, missing tool or input, failed configure, installing
  cache, no lane P6 record for the current sidecar) is re-run once the precondition holds; it is not a failure of an SC.
- A lane that ends with exit 1 names the failed check or SC on its last line; the finding goes to the user before any
  threshold or the code under test is touched, and a bar is never relaxed.
- The G8 fixture run (`metadata-fixture.test.ts` on the phase tree, plan §8.4, `plan.md:1258-1270`; T052 step 3) is
  agent work, not a lane: the host and the fixture install nothing (`spec.md:805`).

## PENDING-CI list

The SCs below have a half that only the Windows CI run on the roadmap-wide pull request into `main` proves; the user
opens it and nothing in this phase triggers CI. Each row is the CI half only (plan §7.5, `plan.md:1175-1205`): an SC's
gate half closes on the local ORCH evidence and its lane half on lane P6 or U6, and neither waits for CI. Each row
closes when its jobs are green in that run, with the job log lines quoted in `specs/krate-demo-phase6/compliance.md`.

| SC | Job(s) | Assertion that proves it |
|---|---|---|
| SC-022 | `orchestrator-windows`, `native-windows` | `orchestrator-windows` "contract tests" (`demo-ci.yml:106-121`) runs the `contracts/plugin-metadata/*.test.mjs` and `contracts/midi-pattern/*.test.mjs` globs and its notice counts the tests with none skipped; "vitest" (:89-104) prints `none skipped`; `native-windows` "metadata fixture" (:367-378) and "metadata profundum" (:381-392) print their `::notice` (`spec.md:776-778`) |
| SC-003 | `native-windows`, `orchestrator-windows` | `orchestrator-windows` "contract tests" (the `authoring-view.schema.json` cases) and "vitest" (`metadata-views.test.ts`) green; `native-windows` "metadata profundum" green (the Profundum authoring view validates) |
| SC-005 | `native-windows`, `orchestrator-windows` | `orchestrator-windows` "contract tests" (the `required` rejections) and "vitest" (`metadata-display.test.ts`, `host-plugin-info.test.ts`, `metadata-generate.test.ts`) green; `native-windows` "metadata profundum" green (units, formats, 11-point tables, the D0 / D1 rule) |
| SC-006 | `native-windows`, `orchestrator-windows` | `orchestrator-windows` "vitest" (`metadata-presets.test.ts`, `metadata-profundum-sidecar.test.ts`) green; `native-windows` "metadata profundum" green (73 presets, the category counts, the header class ID, the adapter SHA-256s) |
| SC-012 | `native-windows`, `orchestrator-windows` | `orchestrator-windows` "contract tests" (`midi-pattern.schema.json`) and "vitest" (`metadata-patterns.test.ts`, `metadata-profundum-sidecar.test.ts`) green; `native-windows` "metadata profundum" green (every `suggestedMidiPatternId` resolves) |
| SC-024 | `native-windows`, `orchestrator-windows` | `orchestrator-windows` "vitest" (`metadata-profundum-sidecar.test.ts`) green; `native-windows` "metadata profundum" green (page modelling over the snapshot) |
| SC-025 | `native-windows`, `orchestrator-windows` | `orchestrator-windows` "vitest" (`metadata-profundum-sidecar.test.ts`) green; `native-windows` "metadata profundum" green (62 A / B parameters, each relating to Edit Target) |
| SC-026 | `native-windows`, `orchestrator-windows` | `orchestrator-windows` "vitest" (`metadata-profundum-sidecar.test.ts`) green; `native-windows` "metadata profundum" green (every description-bearing entry has an anchor); the review half is lane U6's, not CI's |
| SC-001 | `native-windows` | "metadata profundum" green (91 entries, the oracle less 4 to 7) |
| SC-002 | `native-windows` | "metadata profundum" green (1001 `enumerated`, `isAutomatable: false`, every `isAutomatable` equal to `canAutomate`) |
| SC-004 | `native-windows` | "metadata profundum" green (value names and normalized values against the live dump) |
| SC-008 | `native-windows` | "metadata fixture" and "metadata profundum" both green (the planted drift refused `parameter_added` on each; the Profundum sidecar with zero findings), built after "Build native targets" with `Profundum` and "Compiler warning check" green (`demo-ci.yml:272-291`) |
| SC-009 | `native-windows` | "metadata profundum" green (build stamp, `pluginVersion`, the `no change` regeneration); the independent bundle-hash recomputation is lane P6's only |
| SC-013 | `native-windows` | "metadata fixture" and "metadata profundum" both green (two generations byte-identical) |
| SC-017 | `native-windows` | "metadata fixture" and "metadata profundum" both green (the generated maps open a real session; readback within 1e-6; FR-102 0 missing IDs and two `loadPreset` calls on Profundum) |
| SC-007 | `orchestrator-windows` | "contract tests" and "vitest" green (`scenarioHints: []` validates; `metadata-generate.test.ts`) |
| SC-010 | `orchestrator-windows` | "contract tests" and "vitest" green (`schemaVersion` 2 refused naming 2 and 1; the `bundleSha256` mismatch refused) |
| SC-011 | `orchestrator-windows` | "contract tests" and "vitest" green (the DS1 refusals and the FR-032 reference rules) |
| SC-014 | `orchestrator-windows` | "contract tests" (project schema) and "vitest" (`staleness.test.ts`, `rules-table.test.ts`, `parts.test.ts`) green |
| SC-015 | `orchestrator-windows` | "vitest" green (`metadata-cli.test.ts`, `metadata-command.test.ts`) |
| SC-016 | `orchestrator-windows` | "vitest" green (`metadata-command.test.ts`, `metadata-generate.test.ts`) |
| SC-018 | `orchestrator-windows` | "vitest" green (`host-plugin-info.test.ts`) |
| SC-019 | `orchestrator-windows` | the two checks only: "no-ai check" (`demo-ci.yml:181-188`) and "plugin-names check" (:199-206) print their `::notice`; part (1), the phase-close diff against the phase base above, is the comply step's, never CI's (CI's checkout is depth 1, `spec.md:769`) |
| SC-020 | `orchestrator-windows` | "typecheck" (:69-77), "lint" (:79-87, `--max-warnings 0`), "vitest" (:89-104, none skipped) and "contract tests" (:106-121) all print their `::notice` |
| SC-023 | `orchestrator-windows` | "contract tests" (project schema: no sidecar or host member) and "vitest" (`metadata-cli.test.ts`, `metadata-command.test.ts`) green |
| SC-027 | `orchestrator-windows` | "contract tests" (project schema `schemaVersion` 1 with the `replay-map` part form) and "vitest" (`manifest.test.ts`) green |

Not pending on CI: SC-021 (lane U6 only).

## Not in this phase

No pluginval and no `tools/gen-screenshots.js` (no product plugin's source, uidesc, view or resource changes, FR-062,
plan §9 `plan.md:1287-1298`), no CPU lane (no timing case, no audio path changes), no window or recording, no voice
files and no authoring trial (Phase 8) (`spec.md:829-830`, `plan.md:1327`).
