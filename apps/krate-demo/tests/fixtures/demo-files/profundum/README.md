# The Profundum demo-file fixture

A hand-written demo file for Profundum and the plugin metadata snapshot it is validated against (Krate Demo Phase 7,
spec FR-071 and SC-003, tasks.md T060). `tests/unit/validator-profundum.test.ts` validates it and its mutated copies;
`tests/unit/compile.test.ts` compiles it at 48000 Hz, block 256 (SC-012).

## Files

- `plugin-metadata.json`: a byte copy of the committed lane-P6 snapshot,
  `specs/krate-demo-phase6/evidence/records/lane-p6/plugin-metadata.json`, SHA-256
  `d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8` (Profundum 1.1.3.1: 91 parameters, of which only
  `morph.edit_target` is not automatable and none is read-only; 5 pages, 15 features, 73 presets, 3 patterns). It was
  copied with `cp` and its hash checked; the test checks it again. Never edit it: a new snapshot is a new copy, a new
  hash here and in the test.
- `demo.json`: three segments, written against that snapshot.
  - `the_mass`: an entry preset (`preset.sub.heavy_mass`), `play_pattern` `pattern.low_octave_walk`, a ramp of
    `macro.mass` (run-time start: the entry preset clears every known value), `play_note`, a sweep of `core.edge`, and a
    holdable `capture_marker` after the note's release.
  - `bass_morph`: an instant set of `morph.edit_target` (not automatable, so it clears every known value, DS6), then at
    the same cursor a ramp of `macro.morph_position` with no set of it since, which compiles as a run-time ramp;
    `play_chord`, `play_events`, and a ramp of `morph.mod_amount` with a numeric start after an instant set of it.
  - `glide_line`: `load_preset`, a `wait` of `settleMs`, a ramp of `note.portamento` and two overlapping notes.
  - Every narration entry has a `{ "catalog": ... }` and a `{ "manual": ... }` reference; `bass_morph_voice` carries
    `needsReview`.

The file validates with 0 errors under the snapshot copy, its SHA-256, the snapshot's `build` as the plugin build and no
`pluginFacts`; `conditionsNotChecked` is `plugin_has_no_audio_output`, `plugin_has_no_event_input` and `release_tail`.
The mutation table in the test edits copies of this file by JSON Pointer, so a change to the order of the actions here
moves the pointers the table uses.
