# Krate Demo Phase 18: closing checks (T101)

Task: `specs/krate-demo-phase18/tasks.md` T101.

- Date: 2026-12-27, 03:02 to 03:08.
- Phase base: `7e4f1fcc4cabaa4d35a66de6312433455396f426` (`records/start.md`). HEAD: `2bf77e472`. Half A and the snapshot are committed.
  Half B is uncommitted, so every result is about the working tree.
- Commands ran from the repository root unless a row names `apps/krate-demo`.
- This task changed no source file. It built nothing, and ran no Catch2 case, no clang-tidy and no lane.

**Result:** every command gave the exit code the task expects. **One check does not hold as `tasks.md` words it:** the diff against the
phase base names more under `plugins/` than the sidecar, because commit `089fc1c0c`, which is no task of this phase, lies in between
(section 5). The main loop judges that; nothing was changed for it.

## 1. Evidence tests

| Command | Tests | Passed | Failed | Skipped |
|---|---|---|---|---|
| `node --test "specs/krate-demo-phase18/evidence/*.test.mjs"` | 238 | 238 | 0 | **0** |
| `node --test "specs/krate-demo-phase16/evidence/*.test.mjs"` | 273 | 273 | 0 | 0 |

The anchor case that half A skipped now runs, because W18's page is there. The window case, T071's failing test, is green. These tests
prove the rules of the scripts, not the lanes.

## 2. Outputs, pipeline diff and cost

| Command | Last line | Exit |
|---|---|---|
| `node specs/krate-demo-phase18/evidence/unchanged-outputs.mjs` (18 s) | `unchanged-outputs: PASS against 7e4f1fcc4: 21 outputs equal, 0 rule texts replaced, 5 listed test edits` | 0 |
| `node specs/krate-demo-phase18/evidence/pipeline-diff.mjs --check` | `PIPELINE DIFF PASSED: the three tables agree with git` | 0 |
| `node specs/krate-demo-phase18/evidence/onboarding-cost.mjs --check` | `onboarding-cost: PASS the table is what is counted now` | 0 |

0 replaced texts has the reason that `half-a.md`, point 2, gives: none of the 21 outputs holds either text of the changed rule.

**`test-edits.md` is exact.** `git diff --numstat <phase base> -- apps/krate-demo/tests` shows a removed line in five files, with the
numbers of the list: `reject.txt` 1, `engine-presentation-tracker.test.ts` 14, `engine-presentation-visible-changes.test.ts` 7,
`format-doc.test.ts` 9, `interfaces.test.ts` 3. The files that T071 and T083 changed lost no line.

Outside that list, which covers `apps/krate-demo/tests` only: `apps/krate-demo/contracts/catalog/catalog-contract.test.mjs` lost 5 lines
in half A. Three are comment lines. The other two are the list of valid fixtures and the number of invalid ones: the list gains one name
and keeps the three it had, the number goes from 42 to 44. No assertion was dropped.

## 3. The orchestrator, from `apps/krate-demo`

| Command | Result | Exit |
|---|---|---|
| `npm run typecheck` | tsc printed nothing | 0 |
| `npm run lint` | eslint (`--max-warnings 0`) printed nothing | 0 |
| `npm test` (111 s) | `Test Files  249 passed (249)`, `Tests  5126 passed (5126)` | 0 |
| `npm run test:contracts` | `# tests 767`, `# pass 767`, `# fail 0`, `# skipped 0` | 0 |
| `npm run check:no-ai` | `lint-demo-no-ai: OK (2111 files)` | 0 |
| `npm run check:plugin-names` | `lint-demo-plugin-names: OK (327 files, 9 plugin names, 528 element identifiers)` | 0 |

The Seraphis tests again by name (`npx vitest run` with `authoring-pack-seraphis`, `authoring-examples-seraphis`, `validator-seraphis` and
`reference-files`): `Test Files  4 passed (4)`, `Tests  86 passed (86)`. The first of them builds both packs and finds `FORMAT.md`,
`demo-file.schema.json` and `AUTHORING.md` equal byte for byte (SC-011; O3 in `acceptance.md`).

## 4. Lints, from the repository root

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` | 0 |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` | 0 |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` | 0 |
| `node tools/lint-plugin-state-paths.js` | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left` | 0 |
| `node tools/lint-plugin-editor-baseline.js` | `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom, and test the preset browser per window` | 0 |
| `node tools/lint-audio-thread-allocations.js` | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` | 0 |
| `node tools/lint-demo-plugin-names.js` | `lint-demo-plugin-names: OK (327 files, 9 plugin names, 528 element identifiers)` | 0 |
| `node tools/lint-demo-plugin-names.js --self-test` | `lint-demo-plugin-names self-test: 30 cases OK` | 0 |
| `node tools/lint-demo-no-ai.js` | `lint-demo-no-ai: OK (2111 files)` | 0 |
| `node tools/lint-demo-no-ai.js --self-test` | `lint-demo-no-ai self-test: 196 cases OK` | 0 |
| `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence` | `lint-demo-no-ai: OK (2129 files)` | 0 |
| `node tools/lint-odr.js` | `lint-odr: OK — 1211 definitions scanned, no cross-file name collisions.` | 0 |
| `node tools/lint-plugin-presentation.js` | `lint-plugin-presentation: OK (9 plugins, 7 listed)` | 0 |
| `node tools/lint-gate-mirrors-ci.js` | `lint-gate-mirrors-ci: OK (74 workflow checks, all mirrored)` | 0 |
| `npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml` | printed no error | 0 |

## 5. Files that must not change, and the scope fence

`git diff --exit-code <phase base> --` printed nothing and exited 0 for both lists:

- `apps/krate-demo/package.json`, `apps/krate-demo/package-lock.json`;
- FR-034a's list: `contracts/demo-file/`, `contracts/host-protocol/`, `contracts/presentation/`, `src/cli/main.ts`, `src/cli/usage.ts` and
  `src/project/kinds.ts` in `apps/krate-demo/`; `apps/krate-demo/host/src/`; `plugins/shared/src/presentation/`.

**The working tree against HEAD** (`git status --porcelain -uall`, before this file existed): 48 paths. 43 are inside rule 1's fence. The
other five are B18's records below `specs/krate-demo-phase16/evidence/records/`, which `lanes.md` keeps uncommitted until C18. No C++
file is among the 48.

**Against the phase base, T101 point 4 does not hold as worded.** It asks that `git diff --stat <phase base> -- plugins dsp` names only
`plugins/seraphis/demo/metadata.json`. It names 75 files, all under `plugins/`; `dsp/` has none.

- The cause is one commit, `089fc1c0c`, "fix(plugins): editor windows act on their own views, plus the Seraphis and Profundum editor
  bugs". It lies between half A (`69311ba74`) and the snapshot (`2bf77e472`) and changes 82 files: all nine plugins, `plugins/shared/`,
  test helpers in `tests/`, `tools/lint-plugin-editor-baseline.js`, `CLAUDE.md`, and one note each in the `compliance.md` of Phases 13 and 17.
- `git diff --name-only <phase base>` lists 179 tracked files, 84 of them outside the fence: the 82 files of that commit and Phase 16's two
  B18 records of Profundum. None is left over. The two commits of this phase, `69311ba74` and `2bf77e472`, have no file outside the fence.
- So this phase's tasks changed only the sidecar under `plugins/`. But the spec lists changes of the two plugins' C++ code, and these bugs by
  name, under "Not in this phase" (`spec.md:84-87`, "They are the user's decision"). This task found no line in this phase's files that
  records that decision; `onboarding.md` calls the commit "outside this phase's tasks".
- B18 and M18 ran on `089fc1c0c`, so the build that the lanes use has these fixes. Nothing under B18's paths has changed since, committed
  or not, so B18 is still valid.
- "Not needed by this phase" in `lanes.md` gives "No plugin source changes" and "No C++ file changes" as reasons. That is true of this
  phase's tasks, not of the range since the phase base. Which checks `089fc1c0c` itself has had is not known to this task and not claimed here.

## 6. `check-phase18.mjs`

`node specs/krate-demo-phase18/evidence/check-phase18.mjs`, **exit 1, as expected here**. Last line:
`check-phase18: FAIL 6 of 13 checks: acceptanceRows, onsets, dataFile, trialRecords, sameBuild, snapshotBeforeExamples`

| Check | Answer | Waits for |
|---|---|---|
| `acceptanceRows` | 16 problems: S1 to S10 and O1 to O6 are open | T18, V18, A18, U18, P18, C18 |
| `onsets` | no commit brings `soundExpected` into `apps/krate-demo/src/capture/verify.ts` | the commit of R2 |
| `dataFile` | the four trial members are null | T18 |
| `trialRecords` | the data file names no trial | T18 |
| `sameBuild` | `records/lane-b16-seraphis/result.json` is not in this phase's folder yet | C18, `collect-records.mjs` |
| `snapshotBeforeExamples` | no commit adds the examples | the commit of the examples |
| `exceptions`, `pipelineDiff`, `exitCriterion`, `sidecarReview`, `startRecord`, `textsInOneCommit`, `voiceWording` | ok | |

All six are in the list that T101 allows, `onsets` only for R2's commit. The six checks that T101 wants without a problem have none.

## 7. PENDING-CI (SC-025)

From `lanes.md`, "PENDING-CI"; the line numbers were compared with `.github/workflows/demo-ci.yml` today. Nothing was pushed or triggered.

| Job | Step (line) | What proves it | Result |
|---|---|---|---|
| `orchestrator-windows` (:49) | "vitest" (:89) | Notice `vitest run passed (<n> tests, none skipped)` (:103) | pending |
| `orchestrator-windows` | "contract tests" (:106) | Notice `... passed (<n> tests, none skipped)` (:120) | pending |
| `orchestrator-windows` | "no-ai check" (:181) | Notice `no model, speech or MCP dependency and no network call` (:185) | pending |
| `orchestrator-windows` | "plugin-names check" (:199) | Notice `no plugin name in a general orchestrator file` (:203) | pending |
| `native-windows` (:212) | "metadata profundum" (:420) | Notice `the Profundum metadata catalog cases passed on the real demo host` (:428) | pending |
| `native-windows` | "metadata seraphis" (:435), new in this phase | Notice `the Seraphis metadata catalog cases passed on the real demo host` (:443) | pending |
| both | the whole job | Both jobs are green, `native-windows` within its 60 minutes (:215) | pending |

## 8. Lanes

**Passed before this task, run by the main loop.** The "Status" fields in `lanes.md` still say "not run" for these three.

| Lane | Record | What it says |
|---|---|---|
| W18 | `specs/krate-demo-phase18/evidence/projects/seraphis/manual.html`, committed in `2bf77e472` | Equal byte for byte to `F:/tmp/krate-demo-phase18/site/seraphis/manual.html` (`cmp`, today) |
| B18 | `specs/krate-demo-phase16/evidence/records/lane-b16-seraphis/result.json` and `lane-b16-profundum/result.json`, uncommitted until C18 | Both `"pass": true`, both on `089fc1c0c`, both with the host `07270b80…e97` |
| M18 | `specs/krate-demo-phase18/evidence/records/lane-m18/result.json`, `records/onsets.json`, and the snapshot with its README in `apps/krate-demo/tests/fixtures/demo-files/seraphis/` | `"pass": true`, five of five checks; `remedy: true`, `stop: false`, `slow: []` |

**Deferred: no agent runs these.** What the user does first, the judgements and the reactions to a red are in `lanes.md`. `<S>` stands for
`specs/krate-demo-phase18/evidence/acceptance-seraphis.json` and `<P>` for `specs/krate-demo-phase16/evidence/acceptance-profundum.json`.

| Lane | SC | Who | Commands, from the repository root |
|---|---|---|---|
| H18 | 019 | main loop on the user's desktop | `node specs/krate-demo-phase18/evidence/lane-h18.mjs prepare <S>`<br>`node specs/krate-demo-phase18/evidence/lane-h18.mjs run <S> --voices <voices-h18>`<br>`node specs/krate-demo-phase18/evidence/lane-h18.mjs judge <S>` |
| T18 | 020 | **the user** | `node specs/krate-demo-phase16/evidence/trial.mjs start <S>`<br>`node specs/krate-demo-phase16/evidence/trial.mjs round <reply file>`<br>`node specs/krate-demo-phase16/evidence/trial.mjs feedback <text file>`<br>`node specs/krate-demo-phase16/evidence/trial.mjs finish`<br>`node specs/krate-demo-phase16/evidence/trial.mjs confirm`<br>`node specs/krate-demo-phase16/evidence/trial.mjs --check` |
| V18 | 021 | **the user** | `node specs/krate-demo-phase16/evidence/v16-voice.mjs prepare <S>`<br>`node specs/krate-demo-phase16/evidence/v16-voice.mjs check <S> <voices-t18>` |
| A18 | 021 | main loop on the user's desktop | `node specs/krate-demo-phase16/evidence/acceptance.mjs <S> --voices <voices-t18>`<br>`node specs/krate-demo-phase16/evidence/acceptance.mjs <S> --judge` |
| P18 | 023 | the same desktop session | `node specs/krate-demo-phase16/evidence/acceptance.mjs <P> --voices <voices-profundum>`<br>`node specs/krate-demo-phase16/evidence/acceptance.mjs <P> --judge` |
| U18 | 022 | **the user** | `node specs/krate-demo-phase16/evidence/lane-u16.mjs <S>`<br>and, if the user names a folder, the same with ` --keep <keep>` |
| C18 | 002, 008, 015, 018, 020, 023, 024 | main loop | `node --test "specs/krate-demo-phase18/evidence/*.test.mjs"`<br>`node specs/krate-demo-phase18/evidence/collect-records.mjs`<br>then the result files, as `lanes.md` says<br>`node specs/krate-demo-phase18/evidence/pipeline-diff.mjs --check`<br>`node specs/krate-demo-phase18/evidence/onboarding-cost.mjs --check`<br>`node specs/krate-demo-phase18/evidence/unchanged-outputs.mjs`<br>`node tools/lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence`<br>`node specs/krate-demo-phase18/evidence/check-phase18.mjs` |
| CI | 025 | **the user** | none: opening the one roadmap pull request triggers `.github/workflows/demo-ci.yml` |

## 9. What the main loop commits together

- **The rule texts:** `rules.ts`, `FORMAT.md` and `AUTHORING.md` are in one commit already, `69311ba74` (`textsInOneCommit: ok`).
- **R2 in one commit:** `apps/krate-demo/src/capture/{controller,types,verify}.ts`, `apps/krate-demo/src/engine/{pieces,segment}.ts`,
  `apps/krate-demo/contracts/execution/run-configuration.schema.json`, their four tests
  (`capture-audio`, `capture-takes`, `engine-pieces`, `engine-segment`), `specs/krate-demo-phase10/spec.md` and
  `specs/krate-demo-phase18/evidence/projects/seraphis/run-configuration.json`; with them `exceptions.md`, which holds R2's entry.
- **The examples only after the snapshot:** the snapshot is in `2bf77e472`, so they can be committed now, with the three new Seraphis tests
  and the new case in `reference-files.test.ts`.
- **The result files:** `pipeline-diff.md`, `onboarding.md`, `acceptance.md` and this file.
- **Not committed:** everything below `specs/krate-demo-phase16/evidence/records/`, until C18 has copied and restored it.
- H18 starts after these commits, and there is no commit between its `prepare` and its `run`.

## 10. Scratch folders

- `F:/tmp/krate-demo-phase18/` holds two folders, `site` (W18) and `seraphis/lane-m18` (M18). Both belong to lanes. No scratch folder of a task
  is left there. This task's logs were in `F:/tmp/krate-demo-phase18-t101/`, beside that folder and not below it as rule 12 asks; it
  was deleted by its full name.
- `F:/tmp/krate-demo-phase16/` is still there. The trial's `profundum/trial/1/project/demo.json` has the SHA-256 of `start.md`, `264001f3…2be`.
- `build/krate-demo-probes` is still there.
