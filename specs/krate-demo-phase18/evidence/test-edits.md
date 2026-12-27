# Krate Demo Phase 18: edits that remove or change a line of an existing test (tasks.md rule 4, plan 7.3)

One row per file below `apps/krate-demo/tests` that existed at the phase base (`records/start.md`) and lost a line. No assertion is
dropped, loosened or skipped. **Removed lines** is the number that `git diff -U0 <phase base> -- <file>` counts. The form is fixed:
`unchanged-outputs.mjs` reads the table (plan 3.9), so no `|` inside a cell.

| File | Removed lines | Reason |
|---|---|---|
| apps/krate-demo/tests/unit/interfaces.test.ts | 3 | Three pinned lists each gain one name: the members of `CatalogElement` gain `coveredWhileExpanded` (FR-015), the value exports of `presentation-state.ts` gain `coveredBy` and the members of `PresentationIndex` gain `coveringPanels` (FR-013). Every name pinned before is still in its list. |
| apps/krate-demo/tests/unit/engine-presentation-tracker.test.ts | 14 | T022 (FR-014): the head comment names the new case, and the constants and the two judging helpers of the collapsed-panel cases move out of their `describe`, so that the covered-element cases use them with an index that has a relation. No line with an assertion changes. |
| apps/krate-demo/tests/unit/engine-presentation-visible-changes.test.ts | 7 | T022 (FR-014): the head comment and a type import name what the new cases use, and `run` is split into `contextFor` and `runIn`, so that a case can reach the fake host of its own run. No line with an assertion changes. |
| apps/krate-demo/tests/unit/format-doc.test.ts | 9 | T040 (FR-016, PD5): the marker pattern, the test for a malformed marker, the kind and the block reader with their comments also know `context-illustration`; the import gains `coveredPresentationContext`. A malformed marker that was refused before still is. No line with an assertion changes. |
| apps/krate-demo/tests/fixtures/demo-files/rules/element_unavailable/reject.txt | 1 | T040 (FR-016): the new fix hint of the rule, written by `npm run pin:reports`. |
