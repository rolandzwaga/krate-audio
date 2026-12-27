# Krate Demo Phase 18: the pipeline, file by file (FR-031)

What changed in the pipeline between the end of Phase 16 (`54852d58be76b0ac636d5e95cb80573a1ba58227`) and this phase's working
tree. "Pipeline source", "test files" and "acceptance scripts" are the terms of the spec. The phase base is `7e4f1fcc4`
(`records/start.md`).

- Checked in both directions by `node specs/krate-demo-phase18/evidence/pipeline-diff.mjs --check`. Without `--check` it prints the
  rows that are missing. The reasons are written by hand, from the diff of each file.
- The IDs are those of `exceptions.md`. A file with two reasons has two rows.
- Written on 2026-12-27 on the working tree above `2bf77e472`. A fix that a later lane needs gets its entry in `exceptions.md` first
  and its row here (lane C18).

## Table 1: pipeline source and acceptance scripts, since the phase base

| File | Class | ID | Why |
| --- | --- | --- | --- |
| `.github/workflows/demo-ci.yml` | exception | E9 | New step "metadata seraphis" in `native-windows`, the sibling of "metadata profundum" (FR-009). Targets, path filters and the time limit stay |
| `apps/krate-demo/authoring/AUTHORING.md` | contract | R1 | Says what `coveredWhileExpanded` means and to collapse the covering panel first |
| `apps/krate-demo/authoring/FORMAT.md` | contract | R1 | The rule `element_unavailable`, "The element must show" and "Counting highlights" know an open panel that covers; one new illustration |
| `apps/krate-demo/contracts/catalog/catalog.schema.json` | contract | R1 | Optional member `coveredWhileExpanded` of an element |
| `apps/krate-demo/contracts/execution/run-configuration.schema.json` | contract | R2 | Only the `$comment`: what `audibleWindowMs` 0 asks for, and what that means for a take recorded before. No member changed |
| `apps/krate-demo/contracts/plugin-metadata/authoring-view.schema.json` | contract | R1 | Optional member `coveredElements` |
| `apps/krate-demo/contracts/plugin-metadata/sidecar.schema.json` | contract | R1 | Optional member `coveredElements`, by reference to the authoring view |
| `apps/krate-demo/src/authoring/catalog.ts` | contract | R1 | The type of a catalog element has `coveredWhileExpanded` |
| `apps/krate-demo/src/authoring/complete.ts` | contract | R1 | The completeness check of the catalog compares `coveredWhileExpanded` too |
| `apps/krate-demo/src/capture/controller.ts` | contract | R2 | Passes `soundExpected` from the content of a take on to its checks |
| `apps/krate-demo/src/capture/types.ts` | contract | R2 | Optional `soundExpected` in the content of a take |
| `apps/krate-demo/src/capture/verify.ts` | contract | R2 | The audio check also asks for one audible window when `soundExpected` is set and there is no interval |
| `apps/krate-demo/src/engine/compile.ts` | contract | R1 | Hands the relation of the snapshot to `indexSchema` |
| `apps/krate-demo/src/engine/pieces.ts` | contract | R2 | Only the comment: with window 0 the take is asked for one audible window per segment instead |
| `apps/krate-demo/src/engine/presentation-tracker.ts` | contract | R1 | The removal of a highlight under an open covering panel is no visible change (FR-014) |
| `apps/krate-demo/src/engine/segment.ts` | contract | R1 | Hands the relation of the snapshot to `indexSchema` |
| `apps/krate-demo/src/engine/segment.ts` | contract | R2 | Sets `soundExpected` for a segment with a note when `audibleWindowMs` is 0 |
| `apps/krate-demo/src/metadata/diff.ts` | contract | R1 | The change report has lines for the relation, by panel |
| `apps/krate-demo/src/metadata/generate.ts` | contract | R1 | Copies the relation into the snapshot, sorted by panel; refuses one that does not fit the schema; leaves it out and says so when the plugin has no presentation schema |
| `apps/krate-demo/src/metadata/presentation-check.ts` | contract | R1 | The checks of the relation against the presentation schema (FR-011) |
| `apps/krate-demo/src/metadata/presentation-refusal.ts` | contract | R1 | A problem can say that it comes from the sidecar and not from the plugin |
| `apps/krate-demo/src/metadata/sidecar.ts` | contract | R1 | The content hash sorts the relation by panel; an absent one leaves the hash as it was |
| `apps/krate-demo/src/metadata/types.ts` | contract | R1 | The type `CoveredElements`, and the optional member in the sidecar and the authoring view |
| `apps/krate-demo/src/validator/presentation-state.ts` | contract | R1 | `indexSchema` takes the relation; `coveringPanels`, `coveredBy` and `visibleIn` apply it in one place (DS2) |
| `apps/krate-demo/src/validator/presentation-walk.ts` | contract | R1 | Refuses an action on a covered element, and a tab or page that an open panel covers (FR-013) |
| `apps/krate-demo/src/validator/rules.ts` | contract | R1 | Trigger and fix hint of `element_unavailable` |
| `apps/krate-demo/src/validator/semantic-host.ts` | contract | R1 | The finding names the panel to collapse; the relation goes to `indexSchema` |
| `apps/krate-demo/src/validator/tables.ts` | contract | R1 | The table of elements, the source of the catalog, has `coveredWhileExpanded` (FR-015) |
| `specs/krate-demo-phase16/evidence/trial-rules.mjs` | contract | R1 | One argument: the relation goes to `indexSchema`, so a control under an open panel is no visible change (FR-018) |

## Table 2: pipeline source, from the end of Phase 16 to the phase base

| File | Phase | Why |
| --- | --- | --- |
| `.github/workflows/demo-ci.yml` | 17 | The native build also builds the target `krate_presentation_helper` |
| `plugins/shared/src/presentation/helper/presentation_bindings.cpp` | 17 | New shared helper: which live view each row of the element table is, and what of it shows |
| `plugins/shared/src/presentation/helper/presentation_bindings.h` | 17 | New shared helper: which live view each row of the element table is, and what of it shows |
| `plugins/shared/src/presentation/helper/presentation_editor.cpp` | 17 | New shared helper: the served editor as the provider sees it |
| `plugins/shared/src/presentation/helper/presentation_editor.h` | 17 | New shared helper: the served editor as the provider sees it |
| `plugins/shared/src/presentation/helper/presentation_editor_adapter.h` | 17 | New shared helper: the interface that a plugin implements for its own tabs, panels and preset browser |
| `plugins/shared/src/presentation/helper/presentation_element_table.cpp` | 17 | New shared helper: the element table that a plugin declares, its check and its model |
| `plugins/shared/src/presentation/helper/presentation_element_table.h` | 17 | New shared helper: the element table that a plugin declares, its check and its model |
| `plugins/shared/src/presentation/helper/presentation_menus.cpp` | 17 | New shared helper: the option menus of the served editor |
| `plugins/shared/src/presentation/helper/presentation_menus.h` | 17 | New shared helper: the option menus of the served editor |
| `plugins/shared/src/presentation/helper/presentation_operations.cpp` | 17 | New shared helper: the records and the queue of the operations |
| `plugins/shared/src/presentation/helper/presentation_operations.h` | 17 | New shared helper: the records and the queue of the operations |
| `plugins/shared/src/presentation/helper/presentation_overlays.cpp` | 17 | New shared helper: the highlight and tooltip views |
| `plugins/shared/src/presentation/helper/presentation_overlays.h` | 17 | New shared helper: the highlight and tooltip views |
| `plugins/shared/src/presentation/helper/presentation_provider.cpp` | 17 | New shared helper: the provider of the Presentation API |
| `plugins/shared/src/presentation/helper/presentation_provider.h` | 17 | New shared helper: the provider of the Presentation API |
| `plugins/shared/src/presentation/helper/presentation_service.cpp` | 17 | New shared helper: the one member through which a controller serves the Presentation API |
| `plugins/shared/src/presentation/helper/presentation_service.h` | 17 | New shared helper: the one member through which a controller serves the Presentation API |
| `plugins/shared/src/presentation/helper/presentation_test_seams.cpp` | 17 | New shared helper: the seams of its tests |
| `plugins/shared/src/presentation/helper/presentation_test_seams.h` | 17 | New shared helper: the seams of its tests |
| `plugins/shared/src/presentation/helper/presentation_view_state.cpp` | 17 | New shared helper: the compact state that is compared on every tick |
| `plugins/shared/src/presentation/helper/presentation_view_state.h` | 17 | New shared helper: the compact state that is compared on every tick |
| `tools/lint-demo-plugin-names.js` | 17 | Also finds element identifiers of the plugins and of the fixture in general files |
| `tools/lint-plugin-presentation-baseline.json` | 17 | New: the seven plugins without the Presentation API; the list only shrinks |
| `tools/lint-plugin-presentation.js` | 17 | New: every plugin calls the shared conformance probe in a registered test |

## Table 3: test files, since the end of Phase 16

| File | Phases |
| --- | --- |
| `apps/krate-demo/authoring/examples/seraphis/action-capture_marker.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-load_preset.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-midi-play_chord.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-midi-play_events.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-midi-play_note.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-midi-play_pattern.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-clear_all_highlights.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-clear_highlight.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-close.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-collapse.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-expand.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-hide_tooltip.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-highlight.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-open.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-reset_presentation_state.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-select.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-presentation-show_tooltip.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-select_page.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-set_parameter.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-sweep_parameter.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/action-wait.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/walkthrough-presentation.json` | 18 |
| `apps/krate-demo/authoring/examples/seraphis/walkthrough.json` | 18 |
| `apps/krate-demo/contracts/catalog/catalog-contract.test.mjs` | 18 |
| `apps/krate-demo/contracts/catalog/fixtures/invalid/covered-duplicate.json` | 18 |
| `apps/krate-demo/contracts/catalog/fixtures/invalid/covered-empty.json` | 18 |
| `apps/krate-demo/contracts/catalog/fixtures/invalid/index.json` | 18 |
| `apps/krate-demo/contracts/catalog/fixtures/valid/example-catalog-covered.json` | 18 |
| `apps/krate-demo/contracts/plugin-metadata/plugin-metadata-contract.test.mjs` | 18 |
| `apps/krate-demo/fixture-plugin/resources/editor.uidesc` | 17 |
| `apps/krate-demo/fixture-plugin/resources/probe/editor.uidesc` | 17 |
| `apps/krate-demo/fixture-plugin/src/fixture_controller.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/src/fixture_ids.h` | 17 |
| `apps/krate-demo/fixture-plugin/src/fixture_provider.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/src/fixture_provider.h` | 17 |
| `apps/krate-demo/fixture-plugin/tests/CMakeLists.txt` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_negatives_behaviour_test.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_negatives_hooks_test.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_negatives_interface_test.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_negatives_lifecycle_test.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_negatives_schema_test.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_negatives_threading_test.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_support.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_support.h` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_test.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_frame_list.h` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_schema_test.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_state_test.cpp` | 17 |
| `apps/krate-demo/fixture-plugin/tests/fixture_test_support.cpp` | 17 |
| `apps/krate-demo/host/tests/presentation_test.cpp` | 17 |
| `apps/krate-demo/host/tests/settings_test.cpp` | 17 |
| `apps/krate-demo/tests/fixtures/demo-files/fixture-reference/README.md` | 17 |
| `apps/krate-demo/tests/fixtures/demo-files/fixture-reference/plugin-metadata.json` | 17 |
| `apps/krate-demo/tests/fixtures/demo-files/rules/element_unavailable/reject.txt` | 18 |
| `apps/krate-demo/tests/fixtures/demo-files/seraphis/README.md` | 18 |
| `apps/krate-demo/tests/fixtures/demo-files/seraphis/plugin-metadata.json` | 18 |
| `apps/krate-demo/tests/helpers/demo-files.ts` | 18 |
| `apps/krate-demo/tests/host-real/metadata-fixture.test.ts` | 17 |
| `apps/krate-demo/tests/host-real/metadata-seraphis.test.ts` | 18 |
| `apps/krate-demo/tests/unit/authoring-doc.test.ts` | 18 |
| `apps/krate-demo/tests/unit/authoring-examples-seraphis.test.ts` | 18 |
| `apps/krate-demo/tests/unit/authoring-pack-seraphis.test.ts` | 18 |
| `apps/krate-demo/tests/unit/authoring-presentation.test.ts` | 17, 18 |
| `apps/krate-demo/tests/unit/capture-audio.test.ts` | 18 |
| `apps/krate-demo/tests/unit/capture-takes.test.ts` | 18 |
| `apps/krate-demo/tests/unit/catalog-complete.test.ts` | 17, 18 |
| `apps/krate-demo/tests/unit/engine-pieces.test.ts` | 18 |
| `apps/krate-demo/tests/unit/engine-presentation-tracker.test.ts` | 18 |
| `apps/krate-demo/tests/unit/engine-presentation-visible-changes.test.ts` | 18 |
| `apps/krate-demo/tests/unit/engine-segment.test.ts` | 18 |
| `apps/krate-demo/tests/unit/format-doc.test.ts` | 18 |
| `apps/krate-demo/tests/unit/interfaces.test.ts` | 18 |
| `apps/krate-demo/tests/unit/metadata-diff.test.ts` | 18 |
| `apps/krate-demo/tests/unit/metadata-generate.test.ts` | 18 |
| `apps/krate-demo/tests/unit/metadata-presentation.test.ts` | 18 |
| `apps/krate-demo/tests/unit/metadata-seraphis-sidecar.test.ts` | 18 |
| `apps/krate-demo/tests/unit/metadata-sidecar.test.ts` | 18 |
| `apps/krate-demo/tests/unit/presentation-check.test.ts` | 18 |
| `apps/krate-demo/tests/unit/presentation-state.test.ts` | 18 |
| `apps/krate-demo/tests/unit/presentation-walk.test.ts` | 18 |
| `apps/krate-demo/tests/unit/reference-files.test.ts` | 17, 18 |
| `apps/krate-demo/tests/unit/validator-presentation.test.ts` | 18 |
| `apps/krate-demo/tests/unit/validator-seraphis.test.ts` | 18 |
