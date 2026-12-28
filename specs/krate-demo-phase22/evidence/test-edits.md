# Krate Demo Phase 22: edits that remove or change a line of an existing test (T100; tasks.md rule 4)

One row per file below `apps/krate-demo/tests` or `apps/krate-demo/contracts/**/*.test.mjs` that existed at the phase base
(`fd80da752`, `records/start.md`) and lost a line. **Removed lines** is the number that `git diff -U0 <phase base> -- <file>`
counts. The reasons come from the tasks' notes, and each was compared with the diff. No `|` stands inside a cell.

**Result:** 43 files. No row stands for a dropped or loosened assertion. No file was deleted or renamed. The rows marked
**(replaced)** hold an assertion whose expected value the spec reversed or moved on purpose; the row names what asserts it now.

| File | Removed lines | Reason |
|---|---|---|
| apps/krate-demo/contracts/assembly/assembly-contract.test.mjs | 8 | T022: header and comment name the third schema; the pinned number of invalid fixtures goes from 78 to 89. The "closed at every level" case leaves out `#/oneOf/`, whose branches only narrow members that the preset schema's closed `properties` declare; the two older schemas have no root `oneOf`. "Every member is required" has the one named exception `format.editList` (FR-051); every other member is still compared. |
| apps/krate-demo/contracts/catalog/catalog-contract.test.mjs | 16 | T021 (FR-031): the validator helper serves two schemas, the fixture list gains the two change reports, the pinned number of invalid fixtures goes from 48 to 59, and a `change-report-*` fixture is checked against its own schema. The catalog's fixtures are checked as before. |
| apps/krate-demo/tests/helpers/assembly-project.ts | 2 | T026: a comment. The helper now also converts `actions[].sample` to the new rate, because the fit reads it. |
| apps/krate-demo/tests/helpers/fake-ffmpeg.ts | 13 | T026 (plan 3.8): the fake also knows the three thumbnail calls and a render without an edit list. A call that no plan section has still throws; a case in `assembly-helpers.test.ts` pins that the default render's file is as before. |
| apps/krate-demo/tests/unit/assembly-canvas.test.ts | 1 | T036: `placePicture` is imported from `layout.ts`. No line with an assertion changes. |
| apps/krate-demo/tests/unit/assembly-check.test.ts | 2 | T037 (FR-051): the local `check` gets a third parameter with the video's bytes; its default is the content written before. No line with an assertion changes. |
| apps/krate-demo/tests/unit/assembly-cli.test.ts | 1 | Main loop (tasks.md correction 11): the pinned usage line of `export` ends with ` [--preset <id>]`; the one of `preview` is unchanged. The whole text is still compared. |
| apps/krate-demo/tests/unit/assembly-cues.test.ts | 6 | T036: `makeCues` takes the limits of a subtitle as its fourth argument. The expected cues are unchanged. |
| apps/krate-demo/tests/unit/assembly-helpers.test.ts | 1 | T026: the import also names `PUBLISH_WORK_DIR`. |
| apps/krate-demo/tests/unit/assembly-scaffold.test.ts | 7 | T023, T036: header and imports (`TEXT_ROLES` comes from `layout.ts`); the pinned keys of the compositor gain `planThumbnail` and `renderThumbnail`. Still an equality, and every key pinned before is in it. |
| apps/krate-demo/tests/unit/assembly-schemas.test.ts | 2 | T022: the header and the import name `publishingPresetProblem`. |
| apps/krate-demo/tests/unit/assembly-text.test.ts | 1 | T036: the fourth argument of `makeCues` in a helper of the test. |
| apps/krate-demo/tests/unit/authoring-doc.test.ts | 33 | T032 **(replaced)**: the case and the problem check that six types stand under "Not yet templated" are the reverse of FR-005. Now every value of the `demoType` enum needs its own template, the number of sections equals the number of types, and the text "not yet templated" may not occur; the planted removal of a list item became the planted removal of a type's template. The planted unknown type is `long_tour`, because `preset_showcase` is a real type now. The Phase 25 SC-023 name check also knows the demo types and the segment IDs of the committed outlines, which the new sections name; `OTHER_NAMES` is unchanged and still compared for equality. The subsections of the catalog chapter gain "Reading changes.json". |
| apps/krate-demo/tests/unit/authoring-examples-profundum.test.ts | 3 | T056 (FR-007): the examples of the seven new types join the list that is validated and the exact list of the folder. |
| apps/krate-demo/tests/unit/authoring-examples.test.ts | 1 | T052: the import also names `typesWithoutExample`. |
| apps/krate-demo/tests/unit/authoring-pack-profundum.test.ts | 6 | T056 (FR-007): the counts 10 and 26 stay for the examples that are no type example; the type examples of the newer pack are compared with the exact list. The list of the pack's files is still an equality. |
| apps/krate-demo/tests/unit/authoring-pack-seraphis.test.ts | 2 | T056 (FR-007): the seven type examples are Profundum's alone. They are compared with the exact list and then taken out, before the old comparison of the two packs. |
| apps/krate-demo/tests/unit/capture-wav.test.ts | 1 | FR-003: the import also names `openWav`, which reads the narration track of a run over 93 minutes in parts. No line with an assertion changes. |
| apps/krate-demo/tests/unit/cli.test.ts | 3 | T024: the usage line and the help line of `export` name `--preset`, and the table of usage lines gains `catalog-diff`. The whole lines are still pinned. |
| apps/krate-demo/tests/unit/engine-narration-plan.test.ts | 2 | T030 (FR-003): the longest run is 7 680 000 ms, so the segment near the limit and the number in the pinned message move with it. |
| apps/krate-demo/tests/unit/engine-narration.test.ts | 2 | T030 (FR-003): the start time near the new longest run, and its comment. No line with an assertion changes. |
| apps/krate-demo/tests/unit/export-pack-cli.test.ts | 2 | T024 (FR-030): the test's own copy of the usage line ends with ` [--changes-from <old snapshot>]`. |
| apps/krate-demo/tests/unit/export-pack-usage.test.ts | 2 | T024 (FR-030): the same usage line. |
| apps/krate-demo/tests/unit/format-doc.test.ts | 4 | T020: the number of rows is `RULES.length` instead of 60 (tasks.md rule 5; the same case compares every ID, severity, trigger and fix with the registry). `OTHER_NAMES` holds every demo type instead of the one. |
| apps/krate-demo/tests/unit/guide-doc.test.ts | 7 | T033 **(replaced)**: the request no longer names `short_feature_walkthrough` as its video type but has empty fields (FR-009), and the row asks for those fields and five types. The request comes from this phase's `trial-rules.mjs`. The set of commands is still an equality and gains `catalog-diff`. |
| apps/krate-demo/tests/unit/interfaces.test.ts | 5 | T023: imports; the pinned keys of `VideoCompositor` gain `planThumbnail` and `renderThumbnail`. |
| apps/krate-demo/tests/unit/manifest.test.ts | 3 | T025 (FR-048): two comments with old counts; the number of entries is the length of the hand-written list of IDs, which has 24 entries instead of 16. |
| apps/krate-demo/tests/unit/metadata-command.test.ts | 6 | T034, T053: a changed value name gives a `value renamed` line (FR-022) and the output ends with the line of the previous snapshot (FR-028), so the pinned number of lines goes from 3 to 4. Three partial matches became one equality of both lines, which is stricter. |
| apps/krate-demo/tests/unit/metadata-diff.test.ts | 26 | T034 (FR-022) **(replaced)**: the two cases that pin the line `value names ... -> ...` are replaced by the cases of the value lines (a list on one side only, a renamed value). A pattern's line names its part, and a relabelled element gives a `renamed` line with both labels. All are equalities. |
| apps/krate-demo/tests/unit/metadata-presentation.test.ts | 2 | T034 (FR-022): the title and the pinned line of a relabelled element, now with both labels. |
| apps/krate-demo/tests/unit/narration-fit.test.ts | 1 | T030 (FR-003): a comment with the longest run. |
| apps/krate-demo/tests/unit/narration-hold-points.test.ts | 1 | T031: the header comment names the source of the new cases. |
| apps/krate-demo/tests/unit/narration-holds.test.ts | 7 | T030 (FR-003): start times, comments and the pinned `limitMs` follow the new longest run; `neededMs` and `roomMs` are unchanged. T050: the import of `holds.ts` is longer. |
| apps/krate-demo/tests/unit/narration-readiness.test.ts | 2 | T030 (FR-003): the start time near the new longest run, and its comment. Outside the task's list, allowed by its section. No line with an assertion changes. |
| apps/krate-demo/tests/unit/record.test.ts | 4 | Main loop (tasks.md correction 11): two comments, and the number of entries after a second record: 16 as before, and 17 for a published kind, which the fixture does not have. |
| apps/krate-demo/tests/unit/reports-before.test.ts | 3 | Fixer of gate G4 **(replaced)**: every report prints the limits, and FR-003 raised two of them. Exactly those two numbers are replaced in the stored text, each of which must occur exactly once; then the texts are compared for byte equality as before. The stored files are unchanged. |
| apps/krate-demo/tests/unit/rules-table.test.ts | 4 | T025 (FR-048): the header and two titles with "twelve"; the kinds with a key gain the four published ones. The rows are still compared with the hand-written table. |
| apps/krate-demo/tests/unit/schema-findings.test.ts | 2 | T020: the allowed members of a `wait` gain `untilNarrationEnds` (FR-010), and the allowed types are `DEMO_TYPES` (FR-002). Both are still equalities. |
| apps/krate-demo/tests/unit/validation-inputs-export.test.ts | 1 | T039: the import names the functions of the new cases. |
| apps/krate-demo/tests/unit/validator-registry.test.ts | 7 | T020: the totals 60, 51, 7 and 2 are gone (tasks.md rule 5). The hand-written lists of errors, warnings and review rules gain the three new IDs and are compared with the registry in full, each ID once. |
| apps/krate-demo/tests/unit/validator-segments.test.ts | 11 | T030 (FR-003) **(replaced)**: the longest run and the longest target go from 600 000 to 7 680 000 ms. Both sides of the limit are tested as before, 1 ms apart. |
| apps/krate-demo/tests/unit/validator-shapes.test.ts | 7 | T030 (FR-003): a segment of the largest file is 120 s now, and one wait or note may last 60 s, so each segment starts with a wait. The number of `play_events` is therefore read at `actions[1]`; its expected value is unchanged. |
| apps/krate-demo/tests/unit/validator-tables.test.ts | 1 | T020: the number of rules is `RULES.length` instead of 60 (tasks.md rule 5; the assertion above it compares every row). |

**Without a row, because no line was removed:** the other two files of tasks.md correction 11, `tests/helpers/workflow-chain.ts`
(1 line added: `catalog-diff` belongs to no step) and `tests/helpers/fixture-project.ts` (4 lines added: the paths of the
published kinds).

## Repository lints (T100 step 2)

Run from the repository root, 2026-12-27, each with exit code 0. The last line of each:

- `node tools/lint-serial-test-runs.js`: `lint-serial-test-runs: clean (76 files)`
- `node tools/lint-test-scope.js`: `lint-test-scope: OK`
- `node tools/lint-tidy-scope.js`: `lint-tidy-scope: OK`

## Placeholders (step 3)

`grep -rn "not implemented yet (T0" apps/krate-demo/src` finds nothing.

## `.github/workflows/demo-ci.yml` (step 4): no change needed

The file is unchanged since the phase base. The steps of the job `orchestrator-windows`, in order: `npm ci (orchestrator)`,
`npm ci (contracts)`, `typecheck`, `lint`, `vitest`, `contract tests`, `presentation wire tests`, `host source rules`,
`fixture isolation`, `no-ai self-test`, `no-ai check`, `plugin-names self-test`, `plugin-names check`.

- `vitest` runs `npm test`, whose configuration includes `tests/unit/**/*.test.ts`. All 18 new unit test files lie there, and
  `npx vitest list --filesOnly` lists 271 files, as many as the folder has. The step fails when a test is skipped.
- `contract tests` runs, among others, `contracts/assembly/*.test.mjs`, `contracts/catalog/*.test.mjs`,
  `contracts/demo-file/*.test.mjs` and `contracts/project/*.test.mjs`: the four contract test files this phase changed. It added
  no other.
- `no-ai check` runs `node tools/lint-demo-no-ai.js`, and `plugin-names check` runs `node tools/lint-demo-plugin-names.js`.
- Not reached, as planned: the four new files in `tests/assembly-real/` (opt-in, `npm run test:assembly`, tasks.md rule 2) and the
  evidence tests below `specs/` (lane EVID).
