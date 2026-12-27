# Krate Demo Phase 18: exceptions and general changes (FR-030)

**An entry of either list is written before the change it names.** `check-phase18.mjs` and `pipeline-diff.mjs` read both tables, so
their form is fixed: one row per entry, each ID once, no `|` inside a cell.

- **Resolution:** `data` (the sidecar, an example or a configuration file says it), `contract` (a shared contract is refined for every
  plugin) or `accepted` (nothing is built).
- **Status:** `open` while what the row names is not built or not measured yet, else `resolved`.

## List 1: what differs in Seraphis, and the refinements

| ID | What differs | Where it showed | Resolution | Files | Evidence | Status |
|---|---|---|---|---|---|---|
| E1 | The open drawer covers six controls that are not inside it: `macros.macro_gravity`, `macros.macro_dissolve`, `macros.macro_entropy`, `cloud_view.edit_mode`, `cloud_view.blend`, `cloud_view.tilt`. The plugin refuses to highlight them then, but the validator accepts such a file | Phase 13, FR-037 | contract | Refinement R1; the relation itself in `plugins/seraphis/demo/metadata.json` | `specs/krate-demo-phase13/spec.md:398-406`; the description of `drawer` in `plugins/seraphis/tests/data/presentation-schema.r1.txt:9` | open |
| E2 | Notes start slowly (first envelope stage 2 s by default, up to 10 s; one preset with an 8 s attack), so the audible check of the capture can fail a good take. Not measured yet: lane M18 decides. If it asks for the remedy, the resolution becomes `contract` with a row R2 (FR-024); if not, it stays `data` (FR-024a: the slow presets are named here and in their descriptions) | Spec DS7 | data | `plugins/seraphis/demo/metadata.json` (descriptions of slow presets) | `plugins/seraphis/MANUAL.md:383`, `:421`; to come: `records/onsets.json` of lane M18 | open |
| E3 | The plugin reports an infinite tail and its default release is 8 s, while the validator allows 2000 ms for a release when the tail is not finite. A segment can end inside a sounding release | Spec DS8 | data | `plugins/seraphis/demo/metadata.json` (`hint.slow_notes`) | `plugins/seraphis/src/processor/processor.cpp:1875-1877`; `plugins/seraphis/MANUAL.md:385`; `apps/krate-demo/src/validator/timeline.ts:23-32`; `apps/krate-demo/src/validator/limits.ts:12` | open |
| E4 | The seven pages lie in a drawer that starts collapsed, and `select` on a tab does not open it | Phase 13, DS7 | data | `plugins/seraphis/demo/metadata.json` (`hint.open_the_drawer`), `apps/krate-demo/authoring/examples/seraphis/` | `specs/krate-demo-phase13/spec.md:109-120`; the description of `drawer` in `plugins/seraphis/tests/data/presentation-schema.r1.txt:9` | open |
| E5 | Three parameters have two views each, one in the header and one on a page: Atmos Freeze, Aether Freeze and Spectral Freeze. None needed: both elements relate to the parameter | Phase 13, Appendix A | data | none | `specs/krate-demo-phase13/spec.md:259-260`, `:1058`, `:1071`, `:1096` | resolved |
| E6 | The constellation moves by itself while a note sounds, so a "visible change" can be seen without the expected one. The frame pairs of lane A16 are judged by eye, and the hand-written demonstration proves R1 in silence (FR-020) | Spec, Review note 2 | accepted | none | `specs/krate-demo-phase18/spec.md:700-702` | resolved |
| E7 | The editor is 1000 x 700, Profundum's is 960 x 600 | Spec FR-022 | data | `specs/krate-demo-phase18/evidence/projects/seraphis/run-configuration.json` (`videoSize`) | `plugins/seraphis/resources/editor.uidesc:165`; `plugins/profundum/resources/editor.uidesc:133` | open |
| E8 | 1024 samples of latency, 21.3 ms at 48 kHz, lie between an action and its sound. Constant in every state, and below two frames (33.3 ms at 60 frames per second) | Spec FR-030 | accepted | none | `plugins/seraphis/MANUAL.md:479`; `apps/krate-demo/src/capture/configuration.ts:27` | resolved |
| R1 | A sidecar can say which elements an expanded panel covers (`coveredElements`); the validator, the engine's rule for visible changes and the catalog use it. Every plugin gets it because the wire schema knows only parents, so no plugin can say today that an open panel hides something outside it. The member is optional, names identifiers only, and a sidecar without it gives the results of today (FR-017) | E1; the two follow-ups of Phase 13 for this phase (`specs/krate-demo-phase13/compliance.md:193-194`) | contract | `apps/krate-demo/contracts/plugin-metadata/sidecar.schema.json`, `apps/krate-demo/contracts/plugin-metadata/authoring-view.schema.json`, `apps/krate-demo/contracts/catalog/catalog.schema.json`; `apps/krate-demo/src/metadata/` `types.ts`, `sidecar.ts`, `presentation-refusal.ts`, `presentation-check.ts`, `generate.ts`, `diff.ts`; `apps/krate-demo/src/validator/` `presentation-state.ts`, `presentation-walk.ts`, `semantic-host.ts`, `rules.ts`, `tables.ts`; `apps/krate-demo/src/authoring/` `catalog.ts`, `complete.ts`; `apps/krate-demo/src/engine/` `compile.ts`, `segment.ts`, `presentation-tracker.ts`; `apps/krate-demo/authoring/FORMAT.md`, `apps/krate-demo/authoring/AUTHORING.md`; `specs/krate-demo-phase16/evidence/trial-rules.mjs` | Today's code knows parents only: `apps/krate-demo/src/validator/presentation-state.ts:104-114`, `apps/krate-demo/src/engine/presentation-tracker.ts:40-48`. To come: the tests of SC-004, SC-005, SC-007 to SC-009, SC-011 and SC-013 | open |

## List 2: general changes

`G1` and so on: a corrected text of `FORMAT.md` or `AUTHORING.md` (FR-027), or the fix of a general defect that a lane found. Each entry
says what was wrong, why the change concerns every plugin, and the files, and it is written before the change. An entry that touches
`apps/krate-demo/host/src/` or `plugins/shared/src/presentation/` also needs the user's agreement, noted in the entry.

| ID | What differs | Where it showed | Resolution | Files | Evidence | Status |
|---|---|---|---|---|---|---|
