# Krate Demo Phase 18: what the second plugin has cost (FR-032)

These numbers are a report and no bar: nothing in this phase passes or fails by them.

- The table is printed by `node specs/krate-demo-phase18/evidence/onboarding-cost.mjs` and compared with the counts of now by the same
  command with `--check`. It is never edited by hand; after a change of a counted file it is printed again.
- Counted on 2026-12-27, after the lanes H18 to U18. The trial of lane T18 has filled in `acceptance-seraphis.json`: the row of the
  configuration files has one line more than before the lanes.
- The last row is what `plugins/seraphis/src/` holds now. Phases 13 and 17 wrote that code. Commit `089fc1c0c`, a fix of the plugins'
  editor windows outside this phase's tasks, changed part of it after the phase base.

<!-- onboarding-cost:begin -->

| Part | Files | Lines | What is counted |
|---|---:|---:|---|
| Sidecar | 1 | 2821 | `plugins/seraphis/demo/metadata.json` |
| Configuration files, without the manual | 3 | 50 | `specs/krate-demo-phase18/evidence/projects/seraphis/run-configuration.json`, `specs/krate-demo-phase18/evidence/projects/seraphis/lane-data.json`, `specs/krate-demo-phase18/evidence/acceptance-seraphis.json` |
| Examples | 23 | 2075 | all of `apps/krate-demo/authoring/examples/seraphis/` |
| Pipeline source and acceptance scripts | 28 | 440 | changed since `7e4f1fcc4`: 363 added, 77 removed |
| Tests of both, with their fixtures | 36 | 5205 | changed since `7e4f1fcc4`: 5166 added, 39 removed |
| Beside them: the plugin's presentation code, from earlier phases | 7 | 1181 | below `plugins/seraphis/src/`: the files `presentation*`, and the `KRATE_PRESENTATION_API` blocks of the others |

<!-- onboarding-cost:end -->
