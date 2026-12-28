# The fixture reference demo file

The fixture-plugin reference project of Krate Demo Phase 10 (spec FR-065, FR-066; plan section 3.14
"`fixture-reference/`" and "The fixture snapshot"; tasks.md T023, T043): a hand-written demo file for the minimal
fixture plugin (`apps/krate-demo/fixture-plugin`), the snapshot it is validated against and its run configuration.
`tests/unit/reference-files.test.ts` checks all three. This directory is under `tests/fixtures/`, which
`tools/lint-demo-plugin-names.js` skips (`SKIP_DIRS`, :29).

## Files

- `plugin-metadata.json`: a byte copy of the snapshot the real generator (`krate-demo init`, then `krate-demo metadata`
  with `tests/fixtures/metadata/fixture-sidecar.json`) wrote for the fixture plugin built in `build/krate-demo-probes`
  (record: `specs/krate-demo-phase25/evidence/records/snapshots.md`, Phase 25 T040; it replaces the snapshot of Phase 17).
  Snapshot SHA-256: `a1c1466a139b2a137b02bc661b9f23288119ebfb7d0465c32c690ad84935d2ae`
  (10663 bytes; `build.pluginVersion` `0.1.0`). It holds the plugin's presentation schema (9 elements, revision 3) and
  two pages, `main.controls_tab` and `main.about_tab`. Never edit it: a new snapshot is a new copy and a new hash here
  and in the record.
- `demo.json`: two segments, validated with 0 errors under that snapshot, its SHA-256, the snapshot's `build` as the
  plugin build, the `process` below and no `pluginFacts`.
- `run-configuration.json`: `urn:krate-demo:run-configuration:v1`, read by `readRunConfiguration`
  (`src/engine/run-configuration.ts`).

## Choices and their sources

- `pluginId` `fixture`: the sidecar's `plugin.id` (`tests/fixtures/metadata/fixture-sidecar.json`). `pluginVersion`
  `0.1.0`: the snapshot's `build.pluginVersion`. `targetDurationMs` 7500 = 4000 + 3500.
- One parameter, `output.gain` (vstId 0, `kGainId = 0`, `fixture-plugin/src/fixture_ids.h:27`; a voice's amplitude is
  `0.1 · velocity · gain`, `fixture-plugin/src/fixture_processor.cpp:26`), and notes. No live action and no preset.
  Every segment's `featureIds` is `["feature.output"]` and its `documentationReferences` `[{"catalog": "feature.output"}]`
  (the sidecar's one feature).
- `gain_ramp` (0, 4000), entry `output.gain` 0.5 (cursor ms): 0 `play_note` 60 v100 1500 ms; 0 ramp `output.gain` to
  1.0 over 1000 (numeric start from the entry); 0 `wait` 1500; 1500 set `output.gain` 0.25; 1500 `play_note` 64 v100
  500 ms; 1500 `wait` 2500 (note-off 2000 + the 2000 ms release allowance = 4000, the segment's end).
- `gain_sweep` (4000, 3500), entry `output.gain` 0.5: 0 `play_chord` [60, 67] v100 1500 ms; 0 sweep `output.gain`
  0.2 to 0.8, 1200 ms, `halfCycles` 3; 0 `wait` 3500 (1500 + 2000); 3500 `capture_marker` `sweep_done`. This is
  segment 2, the one SC-003's fixture re-run uses.

## `run-configuration.json`

- `schemaVersion` 1; `process` `{sampleRate: 48000, blockSize: 256, channels: "stereo"}`, the
  `DEFAULT_RUN_CONFIGURATION` (`src/validator/host-profile.ts:33`).
- `capture.videoSize` 600 x 400 (`specs/krate-demo-phase9/evidence/lane-c9-takes.json:21`, the fixture's `videoSize`:
  the editor template size, `apps/krate-demo/fixture-plugin/resources/editor.uidesc:23`).
- No `seeds`: the fixture has no UpdateChecker (`specs/krate-demo-phase9/evidence/lane-c9-takes.json:23`, the
  fixture's `seedsWhy`).
- `retries` 1; `audibleWindowMs` 250.
