# Phase 12 closing record (T091)

Task: `specs/krate-demo-phase12/tasks.md` T091. Serves SC-023, SC-034 (local part) and SC-029's empty diffs; FR-066.

- Date: 2026-12-25
- Phase base: `0573715300ca3a8a58e2acccf11f3d4ab594c1d4` (`records/start.md:3`), "the base" below. HEAD:
  `d967cebd587d34205d388d180a6748c4108707d3`, one documentation commit of Phase 15 later. The phase's work is uncommitted,
  so every result below is about the working tree.
- Commands ran from the repository root unless a row says otherwise. Each row quotes the last line and the exit code.
- This task built no C++ and ran no Catch2 case, no vitest suite and no clang-tidy. Those verdicts belong to the closing
  gate.

## 1. Placeholders

`apps/krate-demo/src/placeholder.ts` is deleted. No file imported it any more, so there was no import to remove.

| Command | Last line | Exit |
|---|---|---|
| `grep -rnE "PLACEHOLDER\(\|notImplemented" apps/krate-demo/{src,host,fixture-plugin,tests}` | (no output) | 1, no match |
| `npx tsc --noEmit -p tsconfig.json`, in `apps/krate-demo`, after the deletion | (no diagnostics) | 0 |
| `npx eslint src --max-warnings 0`, in `apps/krate-demo`, after the deletion | (no diagnostics) | 0 |

The gate's ORCH lane runs the full `npm run typecheck` and `npm run lint` of SC-034; the eslint run above covers `src` only.

## 2. Lints and probe checks

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-odr.js` | `lint-odr: OK — 1192 definitions scanned, no cross-file name collisions.` | 0 |
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` | 0 |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` | 0 |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` | 0 |
| `node tools/lint-demo-no-ai.js` | `lint-demo-no-ai: OK (1897 files)` | 0 |
| `node tools/lint-demo-no-ai.js --self-test` | `lint-demo-no-ai self-test: 196 cases OK` | 0 |
| `node tools/lint-demo-plugin-names.js` | `lint-demo-plugin-names: OK (306 files, 9 plugin names)` | 0 |
| `node tools/lint-demo-plugin-names.js --self-test` | `lint-demo-plugin-names self-test: 11 cases OK` | 0 |
| `node apps/krate-demo/probes/checks/no-input-injection.mjs` | `no-input-injection: 0 hit(s)` | 0 |
| `node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test` | `no-input-injection self-test: 44/44 ok` | 0 |
| `node apps/krate-demo/probes/checks/no-ai-no-network.mjs` | `no-ai-no-network: 0 hit(s)` | 0 |
| `node apps/krate-demo/probes/checks/no-ai-no-network.mjs --self-test` | `no-ai-no-network self-test: 34 cases, 0 failed` | 0 |

`lint-odr.js` scans `dsp/include` and `plugins/*/src` only, so it says nothing about the new classes in
`apps/krate-demo/host`. Their name check is in `records/start.md`, "Name check". No plugin lint ran: no plugin changed
(section 3).

## 3. Scope fence (rule 1)

The paths are `git diff --name-only <base>` plus `git ls-files --others --exclude-standard`. A one-off Node script (agent
scratch, not committed) matched each against rule 1's list. Before this file was written its last line was
`scope fence: 400 path(s) (181 tracked, 219 untracked), 7 outside rule 1`, exit 0.

**"Every path is inside rule 1" does not hold: seven paths are outside.** No `[P]` or sequential task of this list needs them
by its text. They are:

| Path | What it is | In the phase commit? |
|---|---|---|
| `.gitattributes` (tracked) | **A real change of this phase outside the fence.** One rule, `apps/krate-demo/patterns/** text eol=lf`, added by the main loop, because a snapshot stores the hash of each pattern file's bytes (`records/snapshots.md`, "`sources.patterns`") | Yes: without it another checkout can give other hashes than the two committed snapshots hold |
| `specs/krate-demo-phase14/evidence/lanes.md` (tracked) | Phase 14's lane U14: one status row with the user's answers of 2026-12-25 | No, it is Phase 14's |
| `specs/krate-demo-phase15/{plan,tasks}.md` (tracked) | Phase 15's documents, already committed in `d967cebd5` after the base | Already committed |
| `macos.txt`, `specs/krate-demo-phase14/evidence/records/lane-b14/{build.log,result.json}` (untracked) | Precondition 1's tolerated paths, present before T001 (`records/start.md`, "Starting status") | No |

`git status` also marks the three files of `apps/krate-demo/patterns/` as changed. Only their line endings in the working tree
did (the same main-loop step); `git diff` against the base is empty for them.

Must be empty, and is, in the diff and in the untracked list: `plugins`, `dsp`, `cmake`, `extern`, `CMakeLists.txt`,
`.github`, `apps/krate-demo/package.json`, `apps/krate-demo/package-lock.json`, `apps/krate-demo/contracts/package-lock.json`,
`apps/krate-demo/contracts/presentation`, `apps/krate-demo/fixture-plugin/resources` and
`apps/krate-demo/host/src/{process_loop,schedule,mirror,writer_thread}.*`. This is SC-029's empty diff; the lane part of SC-029
is B12's.

No tracked file is deleted or renamed since the base.

## 4. Changed assertions of existing tests

From `git diff <base> -- apps/krate-demo/tests apps/krate-demo/contracts`, read hunk by hunk. Line numbers are those of the
base. "§7.4" is the plan's table; "C2" is correction 2 of `tasks.md`; "C2 closing" is its last paragraph, which lets the task
that causes it extend a pinned list, a count or a set of files that is not named.

### Under `contracts/`

| Test (base lines) | Changed assertion | FR | Allowed by |
|---|---|---|---|
| `catalog/catalog-contract.test.mjs` 32, 33, 36 | valid files 2 to 3, invalid 38 to 42; three more members that may be absent | FR-030 | C2 |
| `demo-file/demo-file-contract.test.mjs` 28, 150 | one more valid file, `entry-page-and-panels.json` | FR-022 | C2 closing |
| `execution/execution-contract.test.mjs` 89, 91, 131, 528 | fixture lists; the invalid `presentationReset` is found at `/cleanup/presentationReset/result`; seven cleanup steps, now also pinned by name | FR-037, FR-048 | §7.4, C2 |
| `execution/execution-contract.test.mjs` 297, 300 | the "every object is closed" rule: see finding 1 | FR-037, FR-047 | not named |
| `host-protocol/host-protocol-contract.test.mjs` 36-46, 169, 195 | 34 methods and 11 notifications; the name list of `host-ready` is checked too | FR-008, FR-009, FR-012 | §7.4 |

`plugin-metadata-contract.test.mjs` loads three more schemas and has new rows; `validation-report-contract.test.mjs` only gains
cases. No old assertion of the two changed.

### Under `tests/unit/`

| Test (base lines) | Changed assertion | FR | Allowed by |
|---|---|---|---|
| `authoring-catalog.test.ts` 163 | the old bytes are compared with the catalog without `elements`, and `elements` must be `[]` | FR-030 | §7.4 |
| `authoring-examples-profundum.test.ts` 25, 92, 99-108, 117, 122 | the ten old names stay, for the snapshot without a schema; the full list is held against the snapshot with one; both walkthroughs | FR-033 | C2 closing |
| `authoring-pack-profundum.test.ts` 72, 112 | the pack without a schema holds exactly ten examples (before: every file, more than 0); the machine-name check moved into a helper | FR-033 | C2 |
| `capture-region.test.ts` 478, 482 | eight methods, one notification; the coordinate-word check stays | FR-009 | C2 |
| `cli.test.ts` 21, 92, 99; `metadata-cli.test.ts` 119 | ten subcommands; one help row for `presentation` | FR-054 | C2 |
| `engine-cleanup.test.ts` 119, 126 | `presentationReset` is `not_applicable` without the API, else the expected result | FR-048 | §7.4 |
| `engine-log-view.test.ts` 44, 206, 208, 281, 309 | three more excluded patterns; two live actions; the member `presentation`; seven steps | FR-037, FR-047, FR-048 | §7.4 |
| `export-pack-cli.test.ts` 338 | two more output lines | FR-033, FR-034 | §7.4 |
| `format-doc.test.ts` 42, 506, 512, 561 | no refused type is left, so every action needs a worked example; examples are validated with a presentation schema; 58 rules; one more report member | FR-023, FR-027, FR-029 | §7.4; for the report member C2 closing |
| `host-api-types.test.ts` 160; the type tests `interfaces`, `engine-api-types` | more files and exports in the pinned lists | FR-014 | C2 |
| `host-fake-spawn.test.ts` 186 | an error reply is checked against the common error schema; the methods answered so are pinned | FR-009, FR-010 | C2 |
| `host-slate.test.ts` 230 | rung 2, 34 methods | FR-012 | §7.4 |
| `metadata-command.test.ts` 81-84, 257, 262, 310 | two pages; the line that the plugin has no Presentation API | FR-018, FR-059 | §7.4 |
| `metadata-references.test.ts` 37 to 361 (20 lines) | expected ID `page.main` becomes `main.controls_tab`, nothing else | FR-059 | see finding 2 |
| `metadata-sidecar.test.ts` 36, 155 | the same ID; the pinned hash of the fixture sidecar | FR-059 | see finding 2 |
| `pack-schema.test.ts` 19 | 142 to 148 demo-file fixtures | FR-022 | C2 |
| `presentation-adapter.test.ts` 123, 127, 140, 149 | rung 2 is `plugin_api` on a rung-2 host. The old "`requestRung(2)` rejects `not_available`" went; `not_available` is now asserted on a rung-1 host | FR-016, FR-017 | §7.4 |
| `validator-host.test.ts` 138 | `select_page`: `presentation_unavailable` without a schema, `action_not_supported` without a tab, both at `/pageId` | FR-023 | §7.4 |
| `validator-profundum.test.ts` 144, 284-288 | the same rule change; an unknown page gives `unknown_page` alone | FR-023 | §7.4 |
| `validator-registry.test.ts` 26, 46, 72, 86-91, 129; `validator-tables.test.ts` 55 | 56 to 58 rules; eleven rules need a context | FR-023, FR-026, FR-068 | §7.4 |
| `validator-shapes.test.ts` 78 | `select_page` without a schema gives `presentation_unavailable` | FR-023 | §7.4 |
| `validator-intake.test.ts` 229 | the accepted schema also holds `maxHighlights` and the capabilities | FR-068 | C2 closing |

No old assertion changed in the other changed files. `engine-failures`, `engine-pause-abort`, `engine-run-failures`,
`engine-segment` and `run-cli-run` have the `Reflect.get` edit of C2 only. `authoring-doc`, `authoring-examples`,
`authoring-fixtures`, `catalog-complete`, `compile`, `demo-fixtures`, `engine-categories`, `engine-pieces`, `failure`,
`host-profile`, `metadata-diff`, `metadata-schemas`, `parts`, `reference-files`, `source-scan`, `validator-references`,
`validator-report`, `validator-schemas` and the two `tests/host-real/metadata-*.test.ts` have new cases, new imports or a
helper with a parameter more.

### Findings for the comply step

1. **`execution-contract.test.mjs` 297 and 300 match no row by name.** Correction 2 allows "the fixture lists, the pinned
   required lists, seven cleanup steps" there. The change is an exception to a structural rule: the two maps
   `presentationView.expanded` and `actionPresentation.checkedState` have element IDs as keys, so they cannot list their
   members. Plan §4.5 prescribes both. For these two pointers alone the test demands a key pattern
   (`propertyNames` = `elementId`) and a schema for every value; every other object must still be closed. No row was edited
   here.
2. **`metadata-references.test.ts` and `metadata-sidecar.test.ts` are in neither table.** Their expected values follow from
   `tests/helpers/metadata-fixtures.ts` and `fixture-sidecar.json`, which §7.4 does list for FR-059. The number and the form
   of the assertions are the same. This is a replaced value, not an added entry, so C2's closing paragraph does not literally
   cover it. The new hash of `metadata-sidecar.test.ts` was not measured again here; the test's comment says how it was.
3. **Correction 2 names `fixture_bundle_test.cpp:307` for `schemaRevision` 2; that file is unchanged, and rightly so.** The line
   is in the Profundum case, which requires `pluginId` `profundum` and 275 elements, and Profundum's revision is 1.

The same check of the C++ tests and the probe checks, outside step 4's two folders, found only: eight elements, revision 2 and
two more capabilities in `fixture_schema_test.cpp`; `expanded` and `scrollFraction` present for exactly the panel and the scroll
container in `fixture_state_test.cpp` 397 (before: absent everywhere; FR-060); 34 rows in `protocol_test.cpp`; host version
0.3.0 in `slate_drawn_test.cpp`; and more roots in the two probe-check tests (FR-061, FR-062).

## 5. The clang-tidy tree sees the new files

| Command | Last line | Exit |
|---|---|---|
| `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF` | `-- Build files have been written to: F:/projects/iterum/build/windows-ninja` | 0 |

- `build/windows-ninja/compile_commands.json` has an entry for `host/src/presentation_bridge.cpp`,
  `host/tests/presentation_test.cpp` and `fixture-plugin/tests/fixture_panel_scroll_test.cpp`; none of them was there before.
  The fence script checked the rest: `changed .cpp in the database: 25 of 25; missing: none`.
- `CMakeCache.txt` afterwards: `KRATE_PRESENTATION_API` ON, both install switches OFF.
- The configure log (`F:/tmp/gate/p12-t091/configure.log`) has two CMake messages, both from third-party code: a deprecation
  warning in `_deps/highway-src/CMakeLists.txt:28` and a warning in `_deps/pffft-src/cmake/FindMIPP.cmake:23`.
- clang-tidy itself did not run in T091. The closing gate ran it on 2026-12-25, on this tree and the uncommitted working tree
  (files changed since HEAD `d967cebd5`):

| Command | Files analyzed | Errors | Warnings | Finished |
|---|---|---|---|---|
| `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4` | 27 | 0 | 0 | 12:07:01, after the last C++ edit (11:52:56, `host/src/presentation_bridge.cpp`) |
| the same, after `83848c339` changed `host/tests/presentation_window_test.cpp` | 1 | 0 | 0 | 2026-12-25, before that commit |

- The 27 files are all 25 changed or new `.cpp` files, and two unchanged ones that include a changed header. Two earlier
  passes of the day found 5 warnings and then 1; both were fixed in code, with no suppression added for them.
- The fixes after the compliance review (FR-051's report text, FR-019's malformed element) are TypeScript only, so this
  result still stands for the C++.

## 6. Scratch

`F:/tmp/krate-demo-phase12/` held one file, `apply-t072-resync.mjs`, the patch script of T072's resync, whose edit is in
`src/engine/segment.ts`. The file and the empty folder are removed. Nothing else under `F:/tmp` was touched. Lane C12 makes
its folder there again by itself.

## 7. After T091: the fixes of the compliance review

2026-12-25, on the uncommitted working tree; TypeScript only.

- **FR-051, the run report.** `renderRunReport` dropped the finding's `presentation` member. It now prints `action:`,
  `element:` and `error: <code>[: <reason>]` after `value:`. New case in `tests/unit/run-cli.test.ts`: "a finding of a failed
  presentation action or initial step has its action, element and error code". The pinned report text of the other findings
  is unchanged.
- **FR-019 / SC-009, a malformed element.** The host connection refused such a schema first, so `metadata` ended with
  `host_protocol_violation` and an index. It now ends with `presentation_schema_invalid`, naming the element. In
  `tests/unit/metadata-presentation.test.ts` (new in this phase) the case that expected the old error is replaced by three
  malformed elements, a defect outside the elements, and malformed capabilities, which still end as a protocol violation.
- Before the fixes: `Tests 5 failed | 35 passed (40)` over the two files. After them: `npx vitest run`
  `Tests 4018 passed (4018)`, 213 files; `npm run typecheck` and `npm run lint` exit 0.

## Deferred to the main loop at close

After the closing gate, in the order of `evidence/lanes.md`. When T091 wrote this list, none had run. What has run since, and
what has to run again, is in the Status rows of `evidence/lanes.md`: steps 1 and 2 are done; B12 and C12 passed at
`83848c339`, and again at `7db47080d` because `121c2479b` had changed the engine.

1. The phase commit, with `.gitattributes` and without the paths that section 3 marks "No".
2. Phase 11's B11 again, W11 and U11 (`lanes.md`, "Before B12"): B12 refuses without them.
3. **B12** (SC-029; SC-006, the timed case): `node specs/krate-demo-phase12/evidence/lane-b12-build.mjs`
4. **C12** (SC-003 window part, SC-013, SC-019 first and third bullet, SC-021 real plugins, SC-025 to SC-028), after B12
   passed for the same HEAD, on the user's prepared desktop: `node specs/krate-demo-phase12/evidence/lane-c12.mjs`, then fill in
   `records/lane-c12/judgement.md` and run `node specs/krate-demo-phase12/evidence/lane-c12.mjs --judge`

Then the user's CI (SC-030, and SC-009 on the real Profundum): the one roadmap pull request into `main`, which the user opens
(`lanes.md`, "PENDING-CI").
