# The Profundum reference demo file

The Profundum reference project of Krate Demo Phase 10 (spec FR-064, DS14; plan section 3.14
"`profundum-reference/`"; tasks.md T043): a hand-written demo file and the run configuration lane C10 replays it with.
`tests/unit/reference-files.test.ts` validates it, reads the run configuration and checks every choice below. This
directory is under `tests/fixtures/`, which `tools/lint-demo-plugin-names.js` skips (`SKIP_DIRS`, :29).

## Files

- `demo.json`: three segments, validated against the lane-P6 snapshot copy
  `../profundum/plugin-metadata.json` (Profundum 1.1.3.1, `../profundum/README.md` :9-14).
  Snapshot SHA-256: `d76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8`
  (the test checks the copy against it; never edit the snapshot, a new snapshot is a new copy and a new hash here).
  It validates with 0 errors under that snapshot, its SHA-256, the snapshot's `build` as the plugin build, the
  `process` below and no `pluginFacts`.
- `run-configuration.json`: `urn:krate-demo:run-configuration:v1`, read by `readRunConfiguration`
  (`src/engine/run-configuration.ts`).

## Choices and their sources

- `pluginVersion` `1.1.3.1`: the snapshot's `build.pluginVersion`. `targetDurationMs` 18000; the segments run
  5500 + 5000 + 7600 = 18100 ms.
- **DS14 entry values**, in every segment's `entry.parameters` (IDs from the snapshot), so nothing free-running moves
  the sound differently from run to run:
  - `motion.source` 0, Off (`plugins/profundum/MANUAL.md:405`, "Motion Source ... Off").
  - `field.motion_depth` 0, 0 % (`plugins/profundum/MANUAL.md:325`, "Field Motion Depth ... 0 %").
  - `motion.cycle_retrigger` 1, On (`plugins/profundum/MANUAL.md:414`, "Cycle Retrigger ... On").
  - `morph.mod_source` 0, Off (`plugins/profundum/MANUAL.md:433`), so no preset's free-running Morph Mod Cycle
    (`plugins/profundum/MANUAL.md:461`, "It is **free-running**") runs.
- `the_mass` (0, 5500): entry `preset.sub.heavy_mass` plus the four values; the actions of the Phase 7 fixture's
  `the_mass` unchanged (`../profundum/demo.json`): `play_pattern` `pattern.low_octave_walk`, a run-time ramp of
  `macro.mass` (the entry preset clears every known value), `play_note`, a sweep of `core.edge`, waits, and the
  holdable `capture_marker` `mass_heavy` at 5500.
- `bass_morph` (5500, 5000): the four values (no preset); the fixture's `bass_morph` actions unchanged: the instant
  set of `morph.edit_target` (not automatable, so a mid-segment clearing action with no live load), a run-time ramp of
  `macro.morph_position`, `play_chord`, `play_events`, an instant set of `morph.mod_amount` and its numeric-start
  ramp.
- `preset_change` (10500, 7600): entry `preset.resonant.glide_path` plus the four values; the one mid-segment live
  action, `load_preset` `preset.resonant.legato_line` at cursor 3000. Its actions (cursor ms):
  j0 0 `play_note` 36 v100 600 ms; j1 0 ramp `note.portamento` to 0.4 over 400 (run-time start, span 0); j2 `wait`
  3000; j3 3000 `load_preset` `preset.resonant.legato_line`; j4 `wait` 300; j5 to j8 3300 instant sets of the four
  DS14 values again (the loaded preset may set them; four distinct parameters in one 500 ms window is the limit,
  `LIMITS.simultaneousParametersMax`, `src/validator/limits.ts:11`); j9 `wait` 600; j10 3900 ramp `note.portamento`
  to 0.6 over 500 (run-time start, span 1, cleared by j3); j11 3900 `play_note` 36 v100 1100 ms; j12 `wait` 1000; j13
  4900 `play_note` 43 v100 700 ms (overlaps j11: a legato join); j14 `wait` 2700. It references
  `hint.mono_glide_line` and the manual section `header-controls`, as the fixture's `glide_line` does.
- The narration and `documentationReferences` of `the_mass` and `bass_morph` are copied from the fixture
  (`bass_morph_voice` keeps its `needsReview`); `preset_change_voice` is new.

## The release used for every silence computation

Stage 1 has no plugin facts, so `releaseModel` gives `LIMITS.releaseAllowanceMs` = 2000 ms
(`src/validator/timeline.ts:23-31`, `src/validator/limits.ts:12`). Stage 2 uses the plugin's `tailSamples`: Profundum
reported 64870 at load (`specs/krate-demo/probes/results.md:32`), `ceil(64870 * 1000 / 48000)` = 1352 ms at 48 kHz, and
its `getTailSamples` reads the amp release of the state in effect (`plugins/profundum/src/processor/processor.cpp:51`,
:632). Every window below uses the larger, 2000 ms.

The preset in effect before the live load is the entry preset, defined at `tools/profundum_preset_defs.h:1643`
(`.name = "Glide Path",`); both endpoints set `{kAmpReleaseId, 0.720412},     // 400 ms` (:1665 and :1688).
Amp Release of `preset.resonant.glide_path`: **400 ms**. So 600 + 400 = 1000 lies before the load's cursor, 3000, and
the `wait` before the load needs no lengthening.

## The silent window of j3 (DS14)

| Quantity | Value | Source |
|---|---|---|
| last earlier note-off | 600 (j0) | j0 `durationMs` |
| plus the release allowance | 600 + 2000 = **2600** | the release paragraph above |
| last earlier transition end | 400 (j1) | j1 `rampDurationMs` |
| the load's cursor | **3000**, settle end 3300 | j2; `LIMITS.settleMs` 300 |
| the next note's start | **3900** (j11) | at or after 3000 + 300, FORMAT.md's settle rule |

So the plugin is silent over `[2600, 3900)` and the load and its settle lie inside it. `segment_not_ended`: the last
note-off 5600 (j13) + 2000 = 7600 = the segment's end (`src/validator/timeline.ts:320`).

## `run-configuration.json`

- `schemaVersion` 1; `process` `{sampleRate: 48000, blockSize: 256, channels: "stereo"}`, the
  `DEFAULT_RUN_CONFIGURATION` (`src/validator/host-profile.ts:33`), so `gridMs` is 1.
- `capture.videoSize` 960 x 600 (`specs/krate-demo-phase9/evidence/lane-c9-takes.json`, the Profundum `videoSize`:
  the editor template size, `plugins/profundum/resources/editor.uidesc:133`).
- `seeds`: lane C9's Profundum `seeds` entry member for member
  (`specs/krate-demo-phase9/evidence/lane-c9-takes.json:58-61`, the entry and its `seedsWhy`): `relativePath`
  `Krate Audio/Profundum/update_state.json`, `content` `{"last_check_epoch": 0}\n`, `sessionStartKeys`
  `["last_check_epoch"]`, so the editor's UpdateChecker finds its cooldown running and never fetches.
- `retries` 1; `audibleWindowMs` 250.
