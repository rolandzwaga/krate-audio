# Identifier review (FR-055, DS13)

**Status: CLOSED, every verdict `passed`.** The first round failed line 3 for two regions and their tooltips. They were
renamed by the answer to Q9 of the spec (recommended answer, applied under the user's blanket approval of 2026-12-25), and
the list below was taken again from the rebuilt schema.

- Date: 2026-12-25
- Reviewer: T070, not the author of the table
- Source: the built schema, written by `Profundum_PresentationSchemaListingWrite` behind the test profile
  (`profundum_tests.exe` rebuilt after the rename):
  `schemaRevision 1`, 275 elements, 275 different identifiers: 5 tabs, 14 sections, 96 controls, 14 popups, 18 regions,
  128 tooltips
- Compared with: `plugins/profundum/resources/editor.uidesc` (captions, classes, labels), `plugins/profundum/MANUAL.md`,
  `plugins/profundum/demo/metadata.json`
- Standard: `specs/krate-demo/contracts/presentation-api.md:804-824`, and DS13 of the spec

## Verdicts

| Line | Checklist item | Verdict | Reason |
|---|---|---|---|
| 1 | Not derived from a GUI class name | passed | No segment equals one of the 13 view classes or 7 custom view names of the editor. Three come near one and are the feature's own name: `spread_curve`, `preset_browser`, `harmonic_display` (discussed below) |
| 2 | Not a widget hierarchy path | passed | Every identifier is `<area>.<element>`, `page.<page>` or `section.<area>`, plus `.tooltip` for a tooltip. No inner container of the view tree (`morph-anchor`, `tab-sections`) is a step in a name |
| 3 | Describes purpose, not appearance or position | passed | Second round. The first one failed `page_strip` and `tab_strip`, now `header.page_switch` and `advanced.tab_switch` (finding below). None of the 275 holds a side, a colour, a size word or a control kind such as knob, slider, button or menu |
| 4 | No coordinates, sizes or component indexes | passed | No identifier contains a digit. The `a` and `b` in the `endpoint_*` and `copy_*` names are the names of endpoint A and endpoint B, not a count |
| 5 | Not tied to the current layout's grouping where the feature has its own name; area prefix (DS13) | passed | Every prefix is a name that the manual or the editor gives the area (table below). The columns SOURCE, CYCLE and ENV & DRIFT of the MODULATION tab, and MACROS on Main, are not used as a grouping in any name |
| 6 | A meaning change takes a new identifier and raises `schemaRevision` | passed | Revision 1 is the first schema, so no identifier has an earlier meaning. Each of the 108 controls and popups that stand for one parameter is named after that parameter's semantic ID, and its related parameter in the built schema is the same one |
| 7 | A tooltip is `<parent id>.tooltip` | passed | Checked for all 128: each identifier equals its parent's plus `.tooltip`, the 128 parents are different, and every control, popup and region has one |
| 8 | A parameter-backed page, tab or mode switch is never a `tab` | passed | The only tabs, and the only elements with `select`, are the five `page.*`. They have no related parameter; their switches carry the session tags 9100 and 9110 (`panel_sub_controller.h:70-71`), and none of the 91 parameters selects a page. Voice Mode, Edit Target, Image Mode and Motion Source are controls |

## Finding, resolved: `header.page_strip` and `advanced.tab_strip` (line 3)

Failed identifiers: `header.page_strip`, `header.page_strip.tooltip`, `advanced.tab_strip`, `advanced.tab_strip.tooltip`.

- "Strip" says that the choices stand side by side. Shown as a menu, the control would have the same purpose and a wrong
  name, and an identifier has to survive a redesign (contract, "Stability", FR-003).
- The contract's own good example takes a strip and does not call it one: "Iterum's mode strip declared as one `control`,
  `delay.mode_selector`" (`presentation-api.md:821-822`).
- The word is that of the resource labels `page-strip` and `tab-strip` (`editor.uidesc:142`, `:208`). The user never sees
  it: the manual has no "strip" and says "the MAIN / ADVANCED page switch" (`MANUAL.md:70`), and the schema's own label
  of the first one is "Page Switch". The search of SC-036 does not report it, because it looks for the hyphenated spelling.
- On the other side: the contract's prose about Profundum also says "the page strip" and "the tab strip" (`:839-843`). That
  text describes today's editor with its line numbers; it does not define identifiers.

**Answer (Q9 of the spec):** `header.page_switch` and `advanced.tab_switch`, with their tooltips. Labels, descriptions,
parents and view keys stay. Changed in FR-014, `tasks.md`, `presentation_schema.cpp` and the seven files of
`plugins/profundum/tests/unit/presentation/` that spelled the names. After the rebuild SC-002
(`Profundum_PresentationSchemaMatchesEditor`), SC-003 (`Profundum_PresentationRelatedParameters`) and SC-036
(`Profundum_PresentationElementText`) passed.

## The area prefixes (DS13)

| Prefix | Name in the manual | Caption in the editor |
|---|---|---|
| `header` | "Header Controls" | none; the area is shown on both pages |
| `the_mass` | "The Mass" | THE MASS |
| `the_anchor` | "The Anchor" | THE ANCHOR |
| `bass_morph` | "Bass Morph" | BASS MORPH |
| `advanced` | "The Advanced Page" | ADVANCED (page switch) |
| `core_spectrum` | "Core Spectrum" | CORE SPECTRUM |
| `excitation_fold` | "Excitation & Fold" | EXCITATION & FOLD |
| `shape_character` | "Shape & Character" | SHAPE & CHARACTER |
| `mass` | "Mass" | MASS |
| `sub_anchor` | "Sub Anchor" | SUB ANCHOR |
| `stereo_output` | "Stereo & Output" | STEREO & OUTPUT |
| `pitch_envelopes` | "Pitch & Envelopes" | PITCH & ENVELOPES |
| `morph_behaviour` | "Morph Behaviour" | MORPH BEHAVIOUR |
| `motion` | "Motion", in "The MODULATION Tab" | MOTION on Main; the MODULATION tab captions only its columns |
| `morph_modulation` | "Morph Modulation" | MORPH MODULATION |
| `settings` | "The SETTINGS Tab" | SETTINGS |

`page` and `section` are the two other first segments: they say what kind of thing the element is.

## Names that were discussed and passed

- **`page.main`, `page.advanced`, `page.sections`, `page.modulation`, `page.settings`:** "sections" is a word about layout,
  but it is the tab's caption and only name, and DS8 keeps the five equal to the Phase 6 page identifiers.
- **`header`:** can be read as a position. It is the manual's name for the area, and the area has no other.
- **`advanced`, `settings`:** also the names of a page and a tab, which DS13 does not want as a prefix. Here they are the
  area's own name: the switch belongs to the Advanced page itself, and SETTINGS is the caption above the two controls.
- **`the_mass` and `mass`:** two areas with two headings in the manual, "The Mass" on Main and "Mass" on Advanced.
- **`stereo_output.spread_curve`:** near the class `SpreadCurveView` and equal to a resource label. The curve is what the
  view shows, width over frequency ("a small curve view", `MANUAL.md`, Stereo & Output), not how a control looks. The
  Curve parameter beside it is `stereo_output.field_curve`, so the two do not collide.
- **`header.preset_browser`:** near the class `PresetBrowserButton`. The manual calls what opens "the preset browser".
- **`the_mass.harmonic_display`, `core_spectrum.harmonic_display`, `pitch_envelopes.amp_envelope_display`, the three
  `*_readout`:** "harmonic display", "envelope display" and "readout" are the manual's words, and showing something is
  their purpose.
- **`bass_morph.endpoint_name_*`, `.endpoint_caption_*`:** the manual has "name fields" and "a three-word caption" for each
  endpoint.
- **`the_anchor.anchor_waveform`, `the_anchor.morph_anchor_mode`:** captioned CHARACTER and MORPH BEHAVIOUR on Main. The
  names follow the parameters, which keeps them apart from the Character stage and the Morph Behaviour area.
- **`the_mass.macro_mass`, `bass_morph.macro_morph_position`, `stereo_output.field_*`, `mass.dynamics_*`:** the manual does
  not count Mass or Morph Position among its four macros and has no "Field" or "Dynamics" heading. These parts come from the
  Phase 6 semantic parameter IDs (FR-013), not from a widget or a layout, and they join an element to its parameter.
- **`settings.update_check`:** the class is `CheckForUpdatesButton`, the caption "Updates". The name says what it does.

## The 275 identifiers

```text
page.main
page.advanced
page.sections
page.modulation
page.settings
section.header
section.the_mass
section.the_anchor
section.bass_morph
section.core_spectrum
section.excitation_fold
section.shape_character
section.mass
section.sub_anchor
section.stereo_output
section.pitch_envelopes
section.morph_behaviour
section.motion
section.morph_modulation
header.global_voice_mode
header.note_portamento
header.note_portamento_readout
header.page_switch
header.zoom
header.preset_browser
the_mass.harmonic_display
the_mass.core_depth
the_mass.core_body
the_mass.core_edge
the_mass.fold_amount
the_mass.macro_mass
the_mass.drop_amount
the_mass.macro_weight
the_mass.macro_dark_bright
the_mass.macro_clean_violent
the_mass.motion_source
the_anchor.anchor_level
the_anchor.anchor_waveform
the_anchor.morph_anchor_mode
bass_morph.endpoint_name_a
bass_morph.endpoint_name_b
bass_morph.endpoint_caption_a
bass_morph.endpoint_caption_b
bass_morph.macro_morph_position
bass_morph.macro_morph_position_readout
bass_morph.compare
bass_morph.copy_a_to_b
bass_morph.copy_b_to_a
bass_morph.morph_edit_target
bass_morph.morph_mod_source
bass_morph.morph_mod_amount
bass_morph.morph_mod_amount_readout
advanced.tab_switch
core_spectrum.harmonic_display
core_spectrum.core_depth
core_spectrum.core_body
core_spectrum.core_body_curvature
core_spectrum.core_body_emphasis
core_spectrum.core_edge
core_spectrum.core_shift
core_spectrum.core_stiffness
core_spectrum.core_phase
core_spectrum.fold_amount
core_spectrum.macro_tight_loose
excitation_fold.core_excitation_drive
excitation_fold.core_excitation_mix
excitation_fold.core_excitation_asymmetry
excitation_fold.fold_amount
shape_character.fold_shape
shape_character.character_type
shape_character.character_amount
shape_character.character_tone
mass.dynamics_transient_attack
mass.dynamics_transient_sustain
sub_anchor.anchor_waveform
sub_anchor.anchor_level
sub_anchor.anchor_fold_feed
sub_anchor.anchor_mode
sub_anchor.anchor_punch_boost
sub_anchor.anchor_punch_time
sub_anchor.anchor_ghost_time
sub_anchor.morph_anchor_mode
stereo_output.field_image_mode
stereo_output.spread_curve
stereo_output.field_spread
stereo_output.field_gravity
stereo_output.field_crossover
stereo_output.field_curve
stereo_output.field_motion_depth
stereo_output.field_motion_rate
stereo_output.field_motion_source
stereo_output.field_sync
stereo_output.field_sync_rate
stereo_output.global_output_gain
stereo_output.global_polyphony
stereo_output.global_output_ceiling
pitch_envelopes.drop_amount
pitch_envelopes.drop_time
pitch_envelopes.drop_shape
pitch_envelopes.drop_rebound
pitch_envelopes.amp_envelope_display
pitch_envelopes.amp_attack
pitch_envelopes.amp_decay
pitch_envelopes.amp_sustain
pitch_envelopes.amp_release
pitch_envelopes.amp_attack_curve
pitch_envelopes.amp_decay_curve
pitch_envelopes.amp_release_curve
pitch_envelopes.note_pitch_bend_range
pitch_envelopes.note_mono_priority
pitch_envelopes.note_legato
pitch_envelopes.note_portamento
pitch_envelopes.note_portamento_mode
pitch_envelopes.note_glide_mode
pitch_envelopes.note_memory
pitch_envelopes.note_retrigger
morph_behaviour.morph_anchor_mode
morph_behaviour.compare
morph_behaviour.morph_ramp_time
morph_behaviour.copy_a_to_b
morph_behaviour.copy_b_to_a
motion.motion_source
motion.motion_target
motion.motion_amount
motion.motion_depth
motion.motion_cycle_rate
motion.motion_cycle_phase
motion.motion_cycle_shape
motion.motion_cycle_sync
motion.motion_cycle_sync_rate
motion.motion_cycle_retrigger
motion.motion_cycle_fade_in
motion.motion_polarity
motion.motion_env_attack
motion.motion_env_decay
motion.motion_drift_smoothness
morph_modulation.morph_mod_source
morph_modulation.morph_mod_amount
morph_modulation.morph_mod_attack
morph_modulation.morph_mod_decay
morph_modulation.morph_mod_sustain
morph_modulation.morph_mod_cycle_shape
morph_modulation.morph_mod_cycle_rate
morph_modulation.morph_mod_cycle_sync
morph_modulation.morph_mod_cycle_sync_rate
settings.zoom
settings.update_check
header.global_voice_mode.tooltip
header.note_portamento.tooltip
header.note_portamento_readout.tooltip
header.page_switch.tooltip
header.zoom.tooltip
header.preset_browser.tooltip
the_mass.harmonic_display.tooltip
the_mass.core_depth.tooltip
the_mass.core_body.tooltip
the_mass.core_edge.tooltip
the_mass.fold_amount.tooltip
the_mass.macro_mass.tooltip
the_mass.drop_amount.tooltip
the_mass.macro_weight.tooltip
the_mass.macro_dark_bright.tooltip
the_mass.macro_clean_violent.tooltip
the_mass.motion_source.tooltip
the_anchor.anchor_level.tooltip
the_anchor.anchor_waveform.tooltip
the_anchor.morph_anchor_mode.tooltip
bass_morph.endpoint_name_a.tooltip
bass_morph.endpoint_name_b.tooltip
bass_morph.endpoint_caption_a.tooltip
bass_morph.endpoint_caption_b.tooltip
bass_morph.macro_morph_position.tooltip
bass_morph.macro_morph_position_readout.tooltip
bass_morph.compare.tooltip
bass_morph.copy_a_to_b.tooltip
bass_morph.copy_b_to_a.tooltip
bass_morph.morph_edit_target.tooltip
bass_morph.morph_mod_source.tooltip
bass_morph.morph_mod_amount.tooltip
bass_morph.morph_mod_amount_readout.tooltip
advanced.tab_switch.tooltip
core_spectrum.harmonic_display.tooltip
core_spectrum.core_depth.tooltip
core_spectrum.core_body.tooltip
core_spectrum.core_body_curvature.tooltip
core_spectrum.core_body_emphasis.tooltip
core_spectrum.core_edge.tooltip
core_spectrum.core_shift.tooltip
core_spectrum.core_stiffness.tooltip
core_spectrum.core_phase.tooltip
core_spectrum.fold_amount.tooltip
core_spectrum.macro_tight_loose.tooltip
excitation_fold.core_excitation_drive.tooltip
excitation_fold.core_excitation_mix.tooltip
excitation_fold.core_excitation_asymmetry.tooltip
excitation_fold.fold_amount.tooltip
shape_character.fold_shape.tooltip
shape_character.character_type.tooltip
shape_character.character_amount.tooltip
shape_character.character_tone.tooltip
mass.dynamics_transient_attack.tooltip
mass.dynamics_transient_sustain.tooltip
sub_anchor.anchor_waveform.tooltip
sub_anchor.anchor_level.tooltip
sub_anchor.anchor_fold_feed.tooltip
sub_anchor.anchor_mode.tooltip
sub_anchor.anchor_punch_boost.tooltip
sub_anchor.anchor_punch_time.tooltip
sub_anchor.anchor_ghost_time.tooltip
sub_anchor.morph_anchor_mode.tooltip
stereo_output.field_image_mode.tooltip
stereo_output.spread_curve.tooltip
stereo_output.field_spread.tooltip
stereo_output.field_gravity.tooltip
stereo_output.field_crossover.tooltip
stereo_output.field_curve.tooltip
stereo_output.field_motion_depth.tooltip
stereo_output.field_motion_rate.tooltip
stereo_output.field_motion_source.tooltip
stereo_output.field_sync.tooltip
stereo_output.field_sync_rate.tooltip
stereo_output.global_output_gain.tooltip
stereo_output.global_polyphony.tooltip
stereo_output.global_output_ceiling.tooltip
pitch_envelopes.drop_amount.tooltip
pitch_envelopes.drop_time.tooltip
pitch_envelopes.drop_shape.tooltip
pitch_envelopes.drop_rebound.tooltip
pitch_envelopes.amp_envelope_display.tooltip
pitch_envelopes.amp_attack.tooltip
pitch_envelopes.amp_decay.tooltip
pitch_envelopes.amp_sustain.tooltip
pitch_envelopes.amp_release.tooltip
pitch_envelopes.amp_attack_curve.tooltip
pitch_envelopes.amp_decay_curve.tooltip
pitch_envelopes.amp_release_curve.tooltip
pitch_envelopes.note_pitch_bend_range.tooltip
pitch_envelopes.note_mono_priority.tooltip
pitch_envelopes.note_legato.tooltip
pitch_envelopes.note_portamento.tooltip
pitch_envelopes.note_portamento_mode.tooltip
pitch_envelopes.note_glide_mode.tooltip
pitch_envelopes.note_memory.tooltip
pitch_envelopes.note_retrigger.tooltip
morph_behaviour.morph_anchor_mode.tooltip
morph_behaviour.compare.tooltip
morph_behaviour.morph_ramp_time.tooltip
morph_behaviour.copy_a_to_b.tooltip
morph_behaviour.copy_b_to_a.tooltip
motion.motion_source.tooltip
motion.motion_target.tooltip
motion.motion_amount.tooltip
motion.motion_depth.tooltip
motion.motion_cycle_rate.tooltip
motion.motion_cycle_phase.tooltip
motion.motion_cycle_shape.tooltip
motion.motion_cycle_sync.tooltip
motion.motion_cycle_sync_rate.tooltip
motion.motion_cycle_retrigger.tooltip
motion.motion_cycle_fade_in.tooltip
motion.motion_polarity.tooltip
motion.motion_env_attack.tooltip
motion.motion_env_decay.tooltip
motion.motion_drift_smoothness.tooltip
morph_modulation.morph_mod_source.tooltip
morph_modulation.morph_mod_amount.tooltip
morph_modulation.morph_mod_attack.tooltip
morph_modulation.morph_mod_decay.tooltip
morph_modulation.morph_mod_sustain.tooltip
morph_modulation.morph_mod_cycle_shape.tooltip
morph_modulation.morph_mod_cycle_rate.tooltip
morph_modulation.morph_mod_cycle_sync.tooltip
morph_modulation.morph_mod_cycle_sync_rate.tooltip
settings.zoom.tooltip
settings.update_check.tooltip
```
