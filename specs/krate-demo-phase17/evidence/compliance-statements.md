# Krate Demo Phase 17: statements for compliance.md

`compliance.md` must hold the text below word for word (T124, rule 9). Written by T142 on 2026-12-26.

## What closes, and what stays open (FR-048)

- Add. §14.6 item 10 ("The API has documented versioning, errors, lifecycle behaviour, and conformance tests") closes with this
  phase. Versioning, errors and lifecycle are documented in the contract
  (`specs/krate-demo/contracts/presentation-api.md`) and in the implementer's guide
  (`specs/krate-demo/contracts/presentation-implementers-guide.md`). The conformance tests are the shared probe
  (`tests/test_helpers/presentation_conformance_probe.h`), which Profundum, Seraphis and the fixture plugin call.
- D9 is confirmed: the conformance suite is a test-helper probe that every plugin's tests call, with a lint ratchet. The probe is
  `checkPresentationConformance`, the lint is `tools/lint-plugin-presentation.js`, and its list holds the seven plugins without
  the API and can only shrink.
- `scroll_to` on a product plugin is still open until Phase 19 (Gradus) or Phase 20 (Disrumpo). Neither Profundum nor Seraphis
  has a scroll container, and the helper refuses a table that declares one. Until then the fixture plugin proves the action.

## How the phase reads the roadmap (DS1)

- The roadmap lists "schema building from the live editor" as a duty of the helper. This phase reads it as "declared by the plugin
  and checked against the live editor", because the contract demands the same schema with and without an open editor. The helper
  builds the document from the plugin's element table, and the probe compares table and editor in both directions.

## The line counts (FR-018, SC-009)

The table of `node specs/krate-demo-phase17/evidence/line-count.mjs`, against the phase base `766d9eddb`:

|  | Declarations | The rest | Total | Before: declarations / rest / total | Target |
|---|---|---|---|---|---|
| Profundum | 922 | 305 | 1,227 | 955 / 3,656 / 4,611 | rest at most 842 |
| Seraphis | 841 | 302 | 1,143 | 846 / 3,984 / 4,830 | rest at most 917 |
| Helper |  |  | 4,670 | 0 |  |
| All three |  |  | 7,040 | 9,441 | total fewer than 9,441 |

- No figure is above its target, so no file needs a reason.
- The pass condition is met: the script finds 0 lines of machinery in both plugins and 0 problems among the declarations.

## The guarded change in Profundum's controller (PD5)

- PD5: in Profundum the guarded blocks of `controller.{h,cpp}` change by more than names and signatures. Rows 1 and 3 of FR-013
  and SC-008 need `didOpen` and `willClose` to know which editor they are about. `didOpen` closes and forgets the preset browser
  of an editor that is still open, so that the new one gets its own, and starts the new editor on MAIN / SECTIONS.
  `willClose` of an editor that is not the active one clears only the pointers to that editor's views (`forgetViewsIn`) and
  returns. These lines count among "the rest" above. With the option OFF the text of the file is that of the phase base.

## Follow-ups outside this phase

- The three bugs of the published Seraphis editor that Phase 13 wrote down are still there: the chevron of the DEEP handle, the
  two clicks on the Presets button, and the dead controls after one of two editors closes. A fix changes the published plugin,
  so it needs a version and a changelog entry, and that decision is the user's.
- The published Profundum has a fault of the same kind: with two editors open on one controller, only the first gets a preset
  browser, and closing either one stops the editor sync timer and forgets the view pointers of both. PD5 repairs this in
  presentation builds only. It belongs to the same decision of the user.
- The validator rule for controls that an open panel covers is still open. Such a demo file passes validation, and the plugin
  refuses the action during the run with `element_not_shown`.
- The helper does not serve scroll containers, panels that move over time, and panels that leave no single rectangle of an
  element. Phase 19 or Phase 20 adds each one when a real plugin needs it.
- The test sessions of Profundum and Seraphis stay two classes. Phase 19 can decide on a shared one, when it knows what further
  plugins need.
- The seven plugins on the lint's list (Disrumpo, Gradus, Innexus, Iterum, Membrum, Ruinae and Vorago) do not have the API yet.
- If the CI job `native-windows` no longer fits into its 60 minutes with the new cases, splitting the job is a task of its own.
