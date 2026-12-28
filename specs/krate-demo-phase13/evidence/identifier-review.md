# Identifier review (FR-019)

**Status: CLOSED, every verdict `passed`.** No identifier changed. Five descriptions were wrong or could be misread and
were corrected in the schema sources; the lists below are those of the rebuilt schema.

- Date: 2026-12-25
- Reviewer: T070, not the author of the table (T050)
- Source: the listing written by `Seraphis_PresentationSchemaListingWrite` behind the test profile, `seraphis_tests.exe`
  rebuilt after the corrections. `schemaRevision 1`, 245 different identifiers: 1 panel, 7 tabs, 96 controls, 15 popups,
  9 regions, 117 tooltips. SHA-256 `c06b693beb300eeb82e8d7159b230fb4bc9b3c00c7803c680445701203b72986`
- Compared with: `plugins/seraphis/resources/editor.uidesc` (captions, classes, tooltips), `plugins/seraphis/MANUAL.md`,
  Appendix A of the spec, and the code where a text says what something does
- Standard: `specs/krate-demo/contracts/presentation-api.md:804-824`; FR-017 and DS5 of the spec

## Verdicts

| Line | Checklist item | Verdict | Reason |
|---|---|---|---|
| 1 | Not derived from a GUI class name | passed | The segments were compared with the 16 classes and custom view names of `editor.uidesc`. One matches: `cloud_view`, which is also the manual's name of the area (discussed below). No other segment equals one |
| 2 | Not a widget hierarchy path | passed | Every identifier is `drawer`, `page.<page>` or `<area>.<element>`, plus `.tooltip` for a tooltip. No container of the view tree is a step in a name: a control on a page is `cloud.cloud_tilt`, not `drawer.page.tilt` |
| 3 | Describes purpose, not appearance or position | passed | None of the 352 names holds a side, a colour or a control kind such as knob, slider, button, menu, ring or strip. The strip is `drawer.tab_switch`, as Phase 11's review asked for. `size`, `width` and `position` occur only as properties of the sound. `header` and `drawer.handle` are discussed below |
| 4 | No coordinates, sizes or component indexes | passed | No identifier contains a digit. `state_a` to `state_d` are the names of the slots A to D; `stage_one` and `stage_two` are the first and second stage in time (discussed below) |
| 5 | Not tied to the current layout's grouping where the feature has its own name | passed | Every area is a name of the manual (table below), except `editor` for the one view that lies in none (DS5). The feature's own name follows in the second segment: `life_env.life_spatial_rate`, `life_env.env_release`, `header.atmos_freeze` |
| 6 | A meaning change takes a new identifier and raises `schemaRevision` | passed | Revision 1 is the first schema of Seraphis, and no `plugins/seraphis/demo/` exists yet, so no identifier has an earlier meaning. All 110 views of Appendix A follow the rule of DS5 and carry the semantic ID of their own parameter |
| 7 | A tooltip is `<parent id>.tooltip` | passed | Checked for all 117: each identifier equals its parent's plus `.tooltip`, and the 117 parents are different |
| 8 | A parameter-backed page, tab or mode switch is never a `tab` | passed | The only tabs, and the only elements with `select`, are the seven `page.*`. They have no related parameter; the strip has the session tag 9100 (`edit_sub_controller.h:73`), and none of the 107 parameters selects a page. Morph Travel Mode and Envelope Mode are popups; the EDIT toggle and the slot selector are regions without `select` |

Checked by script over the listing and Appendix A: the counts; the 110 views with type, title, parent and semantic ID in both
directions; the naming rule of DS5; that no element equals a parameter ID; the tooltip rule; `select` on tabs only; no digit.

## Findings on the texts, resolved

FR-017 was read over every label and description. The labels are right. Five descriptions were corrected:

| Element | It said | Why that was wrong | It says now |
|---|---|---|---|
| `cloud_view.constellation` | It shows the loudest voice. With no note held it shows the spectrum of the chosen morph slot | The manual says both (`MANUAL.md:57-58`, `:81-84`), the code does neither. The frame is the one of the voice allocated last (`Processor::publishCloudFrame`, step 3). The slot is drawn only in Edit mode and only before a frame with partials has arrived (`CloudView::buildPoints`), and a cloud always has at least one active partial (`harmonic_cloud.h:1499`). A partial without level is not painted (`CloudView::emit`) | It shows the newest sounding voice and needs a sounding note: in silence it can be empty |
| `drawer.handle`, `drawer.tab_switch` | "It shows whether or not the drawer is open" | Reads as if they indicate the drawer's state | "It stays in view while the drawer is collapsed" |
| `cloud.cloud_drift_smoothness` | Heard only when Cloud Drift Depth is above 0 | The Entropy macro adds drift depth as well (`seraphis_macro_matrix.h:457`) | Heard only while the partials drift: with Cloud Drift Depth or the Entropy macro above 0 |
| `fx.fx_delay_mix` | At 0 the delay is not heard | The Dissolve macro adds to the same send (`seraphis_macro_matrix.h:539`) | At 0 it is heard only as far as the Dissolve macro adds it |

After the rebuild (no warning) `Seraphis_PresentationSchemaMatchesEditor`, `Seraphis_PresentationRelatedParameters` and
`Seraphis_PresentationElementText` (SC-002, SC-003, SC-005) passed.

**Not changed here:** `MANUAL.md:57-58` and `:81-84` still make the two claims about the constellation. The manual is outside this
phase's files, and the authoring pack is written from it, so an author can still meet the wrong claim there.

## The areas

| Area | Name in the manual |
|---|---|
| `header` | "The header bar", "Header Controls" |
| `macros` | "Macros" |
| `cloud_view` | "The Cloud View" |
| `drawer` | "The drawer" |
| `cloud`, `morph`, `body`, `atmos`, `aether`, `fx`, `life_env` | "The Drawer: Cloud Tab" to "The Drawer: Life/Env Tab" |
| `editor` | none; the update button lies in no named area (DS5) |

`page` says what kind of thing the element is.

## Names that were discussed and passed

- **`cloud_view`:** equal to the class `CloudView` in this spelling. It is also what the user reads: "the whole central area is
  the **cloud view**", and a chapter of the manual has that title. A renamed class would not change it, and `cloud` alone is
  taken by the drawer's Cloud page.
- **`drawer`, `drawer.handle`:** both are words for a look. The manual has no other name for either ("Click the **DEEP** handle").
  This is the test that Phase 11's `page_strip` failed: its manual never said "strip".
- **`header`:** can be read as a position. It is the manual's name for the area, and it passed in Phase 11 too.
- **`cloud_view.constellation`:** the manual's name for the picture, not for a kind of view.
- **`env.stage_one`, `env.stage_two`:** ordinals, but of the envelope's stages in time, not of components. The words differ from
  the titles "Env Stage 0" and "Env Stage 1" on purpose (spec, "Clarifications", Q4).
- **`morph.state_a` to `morph.state_d`:** the titles count from 1 to 4, the editor and the manual say slots A to D (Q4).
- **`header.atmos_freeze`, `header.aether_freeze`, `header.fx_spectral_freeze`:** the second views of three parameters. The area
  keeps them apart from `atmos.atmos_freeze`, `aether.aether_freeze` and `fx.fx_spectral_freeze`.
- **`life.spatial_depth`, `life.spatial_rate`:** captioned "Orbit Depth" and "Orbit Rate". The names follow the registered titles.
- **`aether.shimmer_fifth`:** the musical interval, not a count.
- **`editor.update_check`:** the class is `CheckForUpdatesButton`. The name says what it does.

## The 245 element identifiers

In the order of the listing.

| # | Element | Type | Parent | Related parameter | Verdict |
|---|---|---|---|---|---|
| 1 | `drawer` | panel | - | - | passed |
| 2 | `page.cloud` | tab | `drawer` | - | passed |
| 3 | `page.morph` | tab | `drawer` | - | passed |
| 4 | `page.body` | tab | `drawer` | - | passed |
| 5 | `page.atmos` | tab | `drawer` | - | passed |
| 6 | `page.aether` | tab | `drawer` | - | passed |
| 7 | `page.fx` | tab | `drawer` | - | passed |
| 8 | `page.life_env` | tab | `drawer` | - | passed |
| 9 | `header.zoom` | region | - | - | passed |
| 10 | `header.global_master_gain` | control | - | `global.master_gain` | passed |
| 11 | `header.global_polyphony` | popup | - | `global.polyphony` | passed |
| 12 | `header.global_soft_limit` | control | - | `global.soft_limit` | passed |
| 13 | `header.global_seed` | popup | - | `global.seed` | passed |
| 14 | `header.atmos_freeze` | control | - | `atmos.freeze` | passed |
| 15 | `header.aether_freeze` | control | - | `aether.freeze` | passed |
| 16 | `header.fx_spectral_freeze` | control | - | `fx.spectral_freeze` | passed |
| 17 | `header.preset_browser` | popup | - | - | passed |
| 18 | `macros.macro_dream` | control | - | `macro.dream` | passed |
| 19 | `macros.macro_bloom` | control | - | `macro.bloom` | passed |
| 20 | `macros.macro_gravity` | control | - | `macro.gravity` | passed |
| 21 | `macros.macro_dissolve` | control | - | `macro.dissolve` | passed |
| 22 | `macros.macro_entropy` | control | - | `macro.entropy` | passed |
| 23 | `cloud_view.constellation` | region | - | - | passed |
| 24 | `cloud_view.edit_mode` | region | - | - | passed |
| 25 | `cloud_view.blend` | region | - | - | passed |
| 26 | `cloud_view.tilt` | region | - | - | passed |
| 27 | `drawer.handle` | region | - | - | passed |
| 28 | `drawer.tab_switch` | region | - | - | passed |
| 29 | `cloud.cloud_richness` | control | `page.cloud` | `cloud.richness` | passed |
| 30 | `cloud.cloud_inharmonicity` | control | `page.cloud` | `cloud.inharmonicity` | passed |
| 31 | `cloud.cloud_tilt` | control | `page.cloud` | `cloud.tilt` | passed |
| 32 | `cloud.cloud_mutation` | control | `page.cloud` | `cloud.mutation` | passed |
| 33 | `cloud.cloud_gravity` | control | `page.cloud` | `cloud.gravity` | passed |
| 34 | `cloud.cloud_drift_depth` | control | `page.cloud` | `cloud.drift_depth` | passed |
| 35 | `cloud.cloud_drift_smoothness` | control | `page.cloud` | `cloud.drift_smoothness` | passed |
| 36 | `cloud.cloud_stereo_spread` | control | `page.cloud` | `cloud.stereo_spread` | passed |
| 37 | `cloud.cloud_attack` | control | `page.cloud` | `cloud.attack` | passed |
| 38 | `cloud.cloud_decay` | control | `page.cloud` | `cloud.decay` | passed |
| 39 | `cloud.cloud_env_offset_spread` | control | `page.cloud` | `cloud.env_offset_spread` | passed |
| 40 | `morph.morph_entropy` | control | `page.morph` | `morph.entropy` | passed |
| 41 | `morph.morph_bloom` | control | `page.morph` | `morph.bloom` | passed |
| 42 | `morph.morph_position` | control | `page.morph` | `morph.position` | passed |
| 43 | `morph.morph_travel_mode` | popup | `page.morph` | `morph.travel_mode` | passed |
| 44 | `morph.morph_travel_rate` | control | `page.morph` | `morph.travel_rate` | passed |
| 45 | `morph.morph_sync` | control | `page.morph` | `morph.sync` | passed |
| 46 | `morph.morph_sync_note` | popup | `page.morph` | `morph.sync_note` | passed |
| 47 | `morph.morph_waypoint_interval` | control | `page.morph` | `morph.waypoint_interval` | passed |
| 48 | `morph.morph_state_count` | popup | `page.morph` | `morph.state_count` | passed |
| 49 | `morph.morph_state_a` | popup | `page.morph` | `morph.state_a` | passed |
| 50 | `morph.morph_state_b` | popup | `page.morph` | `morph.state_b` | passed |
| 51 | `morph.morph_state_c` | popup | `page.morph` | `morph.state_c` | passed |
| 52 | `morph.morph_state_d` | popup | `page.morph` | `morph.state_d` | passed |
| 53 | `morph.edit_slot` | region | `page.morph` | - | passed |
| 54 | `body.body_material` | popup | `page.body` | `body.material` | passed |
| 55 | `body.body_resonance` | control | `page.body` | `body.resonance` | passed |
| 56 | `body.body_damping` | control | `page.body` | `body.damping` | passed |
| 57 | `body.body_key_tracking` | control | `page.body` | `body.key_tracking` | passed |
| 58 | `body.body_drive` | control | `page.body` | `body.drive` | passed |
| 59 | `body.body_mix` | control | `page.body` | `body.mix` | passed |
| 60 | `body.body_cloud_mix` | control | `page.body` | `body.cloud_mix` | passed |
| 61 | `body.body_cloud_decay` | control | `page.body` | `body.cloud_decay` | passed |
| 62 | `body.body_cloud_size` | control | `page.body` | `body.cloud_size` | passed |
| 63 | `body.body_cloud_damping` | control | `page.body` | `body.cloud_damping` | passed |
| 64 | `body.body_width` | control | `page.body` | `body.width` | passed |
| 65 | `body.body_input_agc` | control | `page.body` | `body.input_agc` | passed |
| 66 | `body.body_resonator_bypass` | control | `page.body` | `body.resonator_bypass` | passed |
| 67 | `atmos.atmos_level` | control | `page.atmos` | `atmos.level` | passed |
| 68 | `atmos.atmos_blur` | control | `page.atmos` | `atmos.blur` | passed |
| 69 | `atmos.atmos_density` | control | `page.atmos` | `atmos.density` | passed |
| 70 | `atmos.atmos_grain_size` | control | `page.atmos` | `atmos.grain_size` | passed |
| 71 | `atmos.atmos_drift_depth` | control | `page.atmos` | `atmos.drift_depth` | passed |
| 72 | `atmos.atmos_pan_spread` | control | `page.atmos` | `atmos.pan_spread` | passed |
| 73 | `atmos.atmos_decorrelation` | control | `page.atmos` | `atmos.decorrelation` | passed |
| 74 | `atmos.atmos_freeze_mix` | control | `page.atmos` | `atmos.freeze_mix` | passed |
| 75 | `atmos.atmos_freeze` | control | `page.atmos` | `atmos.freeze` | passed |
| 76 | `atmos.atmos_drift_smoothness` | control | `page.atmos` | `atmos.drift_smoothness` | passed |
| 77 | `atmos.atmos_drift_range` | control | `page.atmos` | `atmos.drift_range` | passed |
| 78 | `atmos.atmos_jitter` | control | `page.atmos` | `atmos.jitter` | passed |
| 79 | `atmos.atmos_position` | control | `page.atmos` | `atmos.position` | passed |
| 80 | `atmos.atmos_position_spread` | control | `page.atmos` | `atmos.position_spread` | passed |
| 81 | `atmos.atmos_pitch` | control | `page.atmos` | `atmos.pitch` | passed |
| 82 | `atmos.atmos_pitch_spread` | control | `page.atmos` | `atmos.pitch_spread` | passed |
| 83 | `atmos.atmos_grain_envelope` | popup | `page.atmos` | `atmos.grain_envelope` | passed |
| 84 | `aether.aether_mix` | control | `page.aether` | `aether.mix` | passed |
| 85 | `aether.aether_size` | control | `page.aether` | `aether.size` | passed |
| 86 | `aether.aether_density` | control | `page.aether` | `aether.density` | passed |
| 87 | `aether.aether_decay` | control | `page.aether` | `aether.decay` | passed |
| 88 | `aether.aether_freeze` | control | `page.aether` | `aether.freeze` | passed |
| 89 | `aether.aether_dimensionality` | control | `page.aether` | `aether.dimensionality` | passed |
| 90 | `aether.aether_damping` | control | `page.aether` | `aether.damping` | passed |
| 91 | `aether.aether_pre_delay` | control | `page.aether` | `aether.pre_delay` | passed |
| 92 | `aether.aether_mod_depth` | control | `page.aether` | `aether.mod_depth` | passed |
| 93 | `aether.aether_mod_smoothness` | control | `page.aether` | `aether.mod_smoothness` | passed |
| 94 | `aether.aether_shimmer_octave` | control | `page.aether` | `aether.shimmer_octave` | passed |
| 95 | `aether.aether_shimmer_fifth` | control | `page.aether` | `aether.shimmer_fifth` | passed |
| 96 | `aether.aether_bloom_send` | control | `page.aether` | `aether.bloom_send` | passed |
| 97 | `aether.aether_bloom_decay` | control | `page.aether` | `aether.bloom_decay` | passed |
| 98 | `aether.aether_spectral_diffusion` | control | `page.aether` | `aether.spectral_diffusion` | passed |
| 99 | `aether.aether_size_breath` | control | `page.aether` | `aether.size_breath` | passed |
| 100 | `aether.aether_tide_depth` | control | `page.aether` | `aether.tide_depth` | passed |
| 101 | `aether.aether_width` | control | `page.aether` | `aether.width` | passed |
| 102 | `fx.fx_saturation` | control | `page.fx` | `fx.saturation` | passed |
| 103 | `fx.fx_delay_mix` | control | `page.fx` | `fx.delay_mix` | passed |
| 104 | `fx.fx_delay_time` | control | `page.fx` | `fx.delay_time` | passed |
| 105 | `fx.fx_delay_spread` | control | `page.fx` | `fx.delay_spread` | passed |
| 106 | `fx.fx_delay_spread_direction` | popup | `page.fx` | `fx.delay_spread_direction` | passed |
| 107 | `fx.fx_delay_feedback` | control | `page.fx` | `fx.delay_feedback` | passed |
| 108 | `fx.fx_delay_tilt` | control | `page.fx` | `fx.delay_tilt` | passed |
| 109 | `fx.fx_delay_diffusion` | control | `page.fx` | `fx.delay_diffusion` | passed |
| 110 | `fx.fx_delay_width` | control | `page.fx` | `fx.delay_width` | passed |
| 111 | `fx.fx_delay_sync` | control | `page.fx` | `fx.delay_sync` | passed |
| 112 | `fx.fx_delay_sync_note` | popup | `page.fx` | `fx.delay_sync_note` | passed |
| 113 | `fx.fx_spectral_freeze` | control | `page.fx` | `fx.spectral_freeze` | passed |
| 114 | `fx.fx_stereo_width` | control | `page.fx` | `fx.stereo_width` | passed |
| 115 | `fx.fx_wander_depth` | control | `page.fx` | `fx.wander_depth` | passed |
| 116 | `fx.fx_wander_rate` | control | `page.fx` | `fx.wander_rate` | passed |
| 117 | `fx.fx_azimuth_depth` | control | `page.fx` | `fx.azimuth_depth` | passed |
| 118 | `life_env.life_spatial_depth` | control | `page.life_env` | `life.spatial_depth` | passed |
| 119 | `life_env.life_spatial_rate` | control | `page.life_env` | `life.spatial_rate` | passed |
| 120 | `life_env.life_spatial_coupling` | control | `page.life_env` | `life.spatial_coupling` | passed |
| 121 | `life_env.life_spatial_growth` | control | `page.life_env` | `life.spatial_growth` | passed |
| 122 | `life_env.life_voice_width` | control | `page.life_env` | `life.voice_width` | passed |
| 123 | `life_env.env_mode` | popup | `page.life_env` | `env.mode` | passed |
| 124 | `life_env.env_growth_duration` | control | `page.life_env` | `env.growth_duration` | passed |
| 125 | `life_env.env_stage_one` | control | `page.life_env` | `env.stage_one` | passed |
| 126 | `life_env.env_stage_two` | control | `page.life_env` | `env.stage_two` | passed |
| 127 | `life_env.env_release` | control | `page.life_env` | `env.release` | passed |
| 128 | `editor.update_check` | region | - | - | passed |
| 129 | `header.zoom.tooltip` | tooltip | `header.zoom` | - | passed |
| 130 | `header.global_master_gain.tooltip` | tooltip | `header.global_master_gain` | - | passed |
| 131 | `header.global_polyphony.tooltip` | tooltip | `header.global_polyphony` | - | passed |
| 132 | `header.global_soft_limit.tooltip` | tooltip | `header.global_soft_limit` | - | passed |
| 133 | `header.global_seed.tooltip` | tooltip | `header.global_seed` | - | passed |
| 134 | `header.atmos_freeze.tooltip` | tooltip | `header.atmos_freeze` | - | passed |
| 135 | `header.aether_freeze.tooltip` | tooltip | `header.aether_freeze` | - | passed |
| 136 | `header.fx_spectral_freeze.tooltip` | tooltip | `header.fx_spectral_freeze` | - | passed |
| 137 | `macros.macro_dream.tooltip` | tooltip | `macros.macro_dream` | - | passed |
| 138 | `macros.macro_bloom.tooltip` | tooltip | `macros.macro_bloom` | - | passed |
| 139 | `macros.macro_gravity.tooltip` | tooltip | `macros.macro_gravity` | - | passed |
| 140 | `macros.macro_dissolve.tooltip` | tooltip | `macros.macro_dissolve` | - | passed |
| 141 | `macros.macro_entropy.tooltip` | tooltip | `macros.macro_entropy` | - | passed |
| 142 | `cloud_view.edit_mode.tooltip` | tooltip | `cloud_view.edit_mode` | - | passed |
| 143 | `cloud_view.blend.tooltip` | tooltip | `cloud_view.blend` | - | passed |
| 144 | `cloud_view.tilt.tooltip` | tooltip | `cloud_view.tilt` | - | passed |
| 145 | `drawer.handle.tooltip` | tooltip | `drawer.handle` | - | passed |
| 146 | `drawer.tab_switch.tooltip` | tooltip | `drawer.tab_switch` | - | passed |
| 147 | `cloud.cloud_richness.tooltip` | tooltip | `cloud.cloud_richness` | - | passed |
| 148 | `cloud.cloud_inharmonicity.tooltip` | tooltip | `cloud.cloud_inharmonicity` | - | passed |
| 149 | `cloud.cloud_tilt.tooltip` | tooltip | `cloud.cloud_tilt` | - | passed |
| 150 | `cloud.cloud_mutation.tooltip` | tooltip | `cloud.cloud_mutation` | - | passed |
| 151 | `cloud.cloud_gravity.tooltip` | tooltip | `cloud.cloud_gravity` | - | passed |
| 152 | `cloud.cloud_drift_depth.tooltip` | tooltip | `cloud.cloud_drift_depth` | - | passed |
| 153 | `cloud.cloud_drift_smoothness.tooltip` | tooltip | `cloud.cloud_drift_smoothness` | - | passed |
| 154 | `cloud.cloud_stereo_spread.tooltip` | tooltip | `cloud.cloud_stereo_spread` | - | passed |
| 155 | `cloud.cloud_attack.tooltip` | tooltip | `cloud.cloud_attack` | - | passed |
| 156 | `cloud.cloud_decay.tooltip` | tooltip | `cloud.cloud_decay` | - | passed |
| 157 | `cloud.cloud_env_offset_spread.tooltip` | tooltip | `cloud.cloud_env_offset_spread` | - | passed |
| 158 | `morph.morph_entropy.tooltip` | tooltip | `morph.morph_entropy` | - | passed |
| 159 | `morph.morph_bloom.tooltip` | tooltip | `morph.morph_bloom` | - | passed |
| 160 | `morph.morph_position.tooltip` | tooltip | `morph.morph_position` | - | passed |
| 161 | `morph.morph_travel_mode.tooltip` | tooltip | `morph.morph_travel_mode` | - | passed |
| 162 | `morph.morph_travel_rate.tooltip` | tooltip | `morph.morph_travel_rate` | - | passed |
| 163 | `morph.morph_sync.tooltip` | tooltip | `morph.morph_sync` | - | passed |
| 164 | `morph.morph_sync_note.tooltip` | tooltip | `morph.morph_sync_note` | - | passed |
| 165 | `morph.morph_waypoint_interval.tooltip` | tooltip | `morph.morph_waypoint_interval` | - | passed |
| 166 | `morph.morph_state_count.tooltip` | tooltip | `morph.morph_state_count` | - | passed |
| 167 | `morph.morph_state_a.tooltip` | tooltip | `morph.morph_state_a` | - | passed |
| 168 | `morph.morph_state_b.tooltip` | tooltip | `morph.morph_state_b` | - | passed |
| 169 | `morph.morph_state_c.tooltip` | tooltip | `morph.morph_state_c` | - | passed |
| 170 | `morph.morph_state_d.tooltip` | tooltip | `morph.morph_state_d` | - | passed |
| 171 | `morph.edit_slot.tooltip` | tooltip | `morph.edit_slot` | - | passed |
| 172 | `body.body_material.tooltip` | tooltip | `body.body_material` | - | passed |
| 173 | `body.body_resonance.tooltip` | tooltip | `body.body_resonance` | - | passed |
| 174 | `body.body_damping.tooltip` | tooltip | `body.body_damping` | - | passed |
| 175 | `body.body_key_tracking.tooltip` | tooltip | `body.body_key_tracking` | - | passed |
| 176 | `body.body_drive.tooltip` | tooltip | `body.body_drive` | - | passed |
| 177 | `body.body_mix.tooltip` | tooltip | `body.body_mix` | - | passed |
| 178 | `body.body_cloud_mix.tooltip` | tooltip | `body.body_cloud_mix` | - | passed |
| 179 | `body.body_cloud_decay.tooltip` | tooltip | `body.body_cloud_decay` | - | passed |
| 180 | `body.body_cloud_size.tooltip` | tooltip | `body.body_cloud_size` | - | passed |
| 181 | `body.body_cloud_damping.tooltip` | tooltip | `body.body_cloud_damping` | - | passed |
| 182 | `body.body_width.tooltip` | tooltip | `body.body_width` | - | passed |
| 183 | `body.body_input_agc.tooltip` | tooltip | `body.body_input_agc` | - | passed |
| 184 | `body.body_resonator_bypass.tooltip` | tooltip | `body.body_resonator_bypass` | - | passed |
| 185 | `atmos.atmos_level.tooltip` | tooltip | `atmos.atmos_level` | - | passed |
| 186 | `atmos.atmos_blur.tooltip` | tooltip | `atmos.atmos_blur` | - | passed |
| 187 | `atmos.atmos_density.tooltip` | tooltip | `atmos.atmos_density` | - | passed |
| 188 | `atmos.atmos_grain_size.tooltip` | tooltip | `atmos.atmos_grain_size` | - | passed |
| 189 | `atmos.atmos_drift_depth.tooltip` | tooltip | `atmos.atmos_drift_depth` | - | passed |
| 190 | `atmos.atmos_pan_spread.tooltip` | tooltip | `atmos.atmos_pan_spread` | - | passed |
| 191 | `atmos.atmos_decorrelation.tooltip` | tooltip | `atmos.atmos_decorrelation` | - | passed |
| 192 | `atmos.atmos_freeze_mix.tooltip` | tooltip | `atmos.atmos_freeze_mix` | - | passed |
| 193 | `atmos.atmos_freeze.tooltip` | tooltip | `atmos.atmos_freeze` | - | passed |
| 194 | `atmos.atmos_drift_smoothness.tooltip` | tooltip | `atmos.atmos_drift_smoothness` | - | passed |
| 195 | `atmos.atmos_drift_range.tooltip` | tooltip | `atmos.atmos_drift_range` | - | passed |
| 196 | `atmos.atmos_jitter.tooltip` | tooltip | `atmos.atmos_jitter` | - | passed |
| 197 | `atmos.atmos_position.tooltip` | tooltip | `atmos.atmos_position` | - | passed |
| 198 | `atmos.atmos_position_spread.tooltip` | tooltip | `atmos.atmos_position_spread` | - | passed |
| 199 | `atmos.atmos_pitch.tooltip` | tooltip | `atmos.atmos_pitch` | - | passed |
| 200 | `atmos.atmos_pitch_spread.tooltip` | tooltip | `atmos.atmos_pitch_spread` | - | passed |
| 201 | `atmos.atmos_grain_envelope.tooltip` | tooltip | `atmos.atmos_grain_envelope` | - | passed |
| 202 | `aether.aether_mix.tooltip` | tooltip | `aether.aether_mix` | - | passed |
| 203 | `aether.aether_size.tooltip` | tooltip | `aether.aether_size` | - | passed |
| 204 | `aether.aether_density.tooltip` | tooltip | `aether.aether_density` | - | passed |
| 205 | `aether.aether_decay.tooltip` | tooltip | `aether.aether_decay` | - | passed |
| 206 | `aether.aether_freeze.tooltip` | tooltip | `aether.aether_freeze` | - | passed |
| 207 | `aether.aether_dimensionality.tooltip` | tooltip | `aether.aether_dimensionality` | - | passed |
| 208 | `aether.aether_damping.tooltip` | tooltip | `aether.aether_damping` | - | passed |
| 209 | `aether.aether_pre_delay.tooltip` | tooltip | `aether.aether_pre_delay` | - | passed |
| 210 | `aether.aether_mod_depth.tooltip` | tooltip | `aether.aether_mod_depth` | - | passed |
| 211 | `aether.aether_mod_smoothness.tooltip` | tooltip | `aether.aether_mod_smoothness` | - | passed |
| 212 | `aether.aether_shimmer_octave.tooltip` | tooltip | `aether.aether_shimmer_octave` | - | passed |
| 213 | `aether.aether_shimmer_fifth.tooltip` | tooltip | `aether.aether_shimmer_fifth` | - | passed |
| 214 | `aether.aether_bloom_send.tooltip` | tooltip | `aether.aether_bloom_send` | - | passed |
| 215 | `aether.aether_bloom_decay.tooltip` | tooltip | `aether.aether_bloom_decay` | - | passed |
| 216 | `aether.aether_spectral_diffusion.tooltip` | tooltip | `aether.aether_spectral_diffusion` | - | passed |
| 217 | `aether.aether_size_breath.tooltip` | tooltip | `aether.aether_size_breath` | - | passed |
| 218 | `aether.aether_tide_depth.tooltip` | tooltip | `aether.aether_tide_depth` | - | passed |
| 219 | `aether.aether_width.tooltip` | tooltip | `aether.aether_width` | - | passed |
| 220 | `fx.fx_saturation.tooltip` | tooltip | `fx.fx_saturation` | - | passed |
| 221 | `fx.fx_delay_mix.tooltip` | tooltip | `fx.fx_delay_mix` | - | passed |
| 222 | `fx.fx_delay_time.tooltip` | tooltip | `fx.fx_delay_time` | - | passed |
| 223 | `fx.fx_delay_spread.tooltip` | tooltip | `fx.fx_delay_spread` | - | passed |
| 224 | `fx.fx_delay_spread_direction.tooltip` | tooltip | `fx.fx_delay_spread_direction` | - | passed |
| 225 | `fx.fx_delay_feedback.tooltip` | tooltip | `fx.fx_delay_feedback` | - | passed |
| 226 | `fx.fx_delay_tilt.tooltip` | tooltip | `fx.fx_delay_tilt` | - | passed |
| 227 | `fx.fx_delay_diffusion.tooltip` | tooltip | `fx.fx_delay_diffusion` | - | passed |
| 228 | `fx.fx_delay_width.tooltip` | tooltip | `fx.fx_delay_width` | - | passed |
| 229 | `fx.fx_delay_sync.tooltip` | tooltip | `fx.fx_delay_sync` | - | passed |
| 230 | `fx.fx_delay_sync_note.tooltip` | tooltip | `fx.fx_delay_sync_note` | - | passed |
| 231 | `fx.fx_spectral_freeze.tooltip` | tooltip | `fx.fx_spectral_freeze` | - | passed |
| 232 | `fx.fx_stereo_width.tooltip` | tooltip | `fx.fx_stereo_width` | - | passed |
| 233 | `fx.fx_wander_depth.tooltip` | tooltip | `fx.fx_wander_depth` | - | passed |
| 234 | `fx.fx_wander_rate.tooltip` | tooltip | `fx.fx_wander_rate` | - | passed |
| 235 | `fx.fx_azimuth_depth.tooltip` | tooltip | `fx.fx_azimuth_depth` | - | passed |
| 236 | `life_env.life_spatial_depth.tooltip` | tooltip | `life_env.life_spatial_depth` | - | passed |
| 237 | `life_env.life_spatial_rate.tooltip` | tooltip | `life_env.life_spatial_rate` | - | passed |
| 238 | `life_env.life_spatial_coupling.tooltip` | tooltip | `life_env.life_spatial_coupling` | - | passed |
| 239 | `life_env.life_spatial_growth.tooltip` | tooltip | `life_env.life_spatial_growth` | - | passed |
| 240 | `life_env.life_voice_width.tooltip` | tooltip | `life_env.life_voice_width` | - | passed |
| 241 | `life_env.env_mode.tooltip` | tooltip | `life_env.env_mode` | - | passed |
| 242 | `life_env.env_growth_duration.tooltip` | tooltip | `life_env.env_growth_duration` | - | passed |
| 243 | `life_env.env_stage_one.tooltip` | tooltip | `life_env.env_stage_one` | - | passed |
| 244 | `life_env.env_stage_two.tooltip` | tooltip | `life_env.env_stage_two` | - | passed |
| 245 | `life_env.env_release.tooltip` | tooltip | `life_env.env_release` | - | passed |

## The 107 parameter IDs

In the order of Appendix A.

| # | Parameter ID | VST ID | Title | Verdict |
|---|---|---|---|---|
| 1 | `global.master_gain` | 0 | Master Gain | passed |
| 2 | `global.polyphony` | 1 | Polyphony | passed |
| 3 | `global.soft_limit` | 2 | Soft Limit | passed |
| 4 | `global.seed` | 3 | Seed | passed |
| 5 | `macro.dream` | 100 | Dream | passed |
| 6 | `macro.bloom` | 101 | Bloom | passed |
| 7 | `macro.dissolve` | 102 | Dissolve | passed |
| 8 | `macro.gravity` | 103 | Gravity | passed |
| 9 | `macro.entropy` | 104 | Entropy | passed |
| 10 | `cloud.richness` | 200 | Cloud Richness | passed |
| 11 | `cloud.inharmonicity` | 201 | Cloud Inharmonicity | passed |
| 12 | `cloud.tilt` | 202 | Cloud Tilt | passed |
| 13 | `cloud.mutation` | 203 | Cloud Mutation | passed |
| 14 | `cloud.gravity` | 204 | Cloud Gravity | passed |
| 15 | `cloud.drift_depth` | 205 | Cloud Drift Depth | passed |
| 16 | `cloud.drift_smoothness` | 206 | Cloud Drift Smoothness | passed |
| 17 | `cloud.stereo_spread` | 207 | Cloud Stereo Spread | passed |
| 18 | `cloud.attack` | 208 | Cloud Attack | passed |
| 19 | `cloud.decay` | 209 | Cloud Decay | passed |
| 20 | `cloud.env_offset_spread` | 210 | Cloud Env Offset Spread | passed |
| 21 | `morph.entropy` | 400 | Morph Entropy | passed |
| 22 | `morph.bloom` | 401 | Morph Bloom | passed |
| 23 | `morph.position` | 402 | Morph Position | passed |
| 24 | `morph.travel_mode` | 403 | Morph Travel Mode | passed |
| 25 | `morph.travel_rate` | 404 | Morph Travel Rate | passed |
| 26 | `morph.sync` | 405 | Morph Sync | passed |
| 27 | `morph.sync_note` | 406 | Morph Sync Note | passed |
| 28 | `morph.waypoint_interval` | 407 | Morph Waypoint Interval | passed |
| 29 | `morph.state_count` | 408 | Morph State Count | passed |
| 30 | `morph.state_a` | 409 | Morph State 1 | passed |
| 31 | `morph.state_b` | 410 | Morph State 2 | passed |
| 32 | `morph.state_c` | 411 | Morph State 3 | passed |
| 33 | `morph.state_d` | 412 | Morph State 4 | passed |
| 34 | `life.spatial_depth` | 600 | Spatial Depth | passed |
| 35 | `life.spatial_rate` | 601 | Spatial Rate | passed |
| 36 | `life.spatial_coupling` | 602 | Spatial Coupling | passed |
| 37 | `life.spatial_growth` | 603 | Spatial Growth | passed |
| 38 | `life.voice_width` | 604 | Voice Width | passed |
| 39 | `env.mode` | 700 | Envelope Mode | passed |
| 40 | `env.growth_duration` | 701 | Growth Duration | passed |
| 41 | `env.stage_one` | 702 | Env Stage 0 | passed |
| 42 | `env.stage_two` | 703 | Env Stage 1 | passed |
| 43 | `env.release` | 704 | Env Release | passed |
| 44 | `body.material` | 800 | Body Material | passed |
| 45 | `body.resonance` | 801 | Body Resonance | passed |
| 46 | `body.damping` | 802 | Body Damping | passed |
| 47 | `body.key_tracking` | 803 | Body Key Tracking | passed |
| 48 | `body.drive` | 804 | Body Drive | passed |
| 49 | `body.mix` | 805 | Body Mix | passed |
| 50 | `body.cloud_mix` | 806 | Body Cloud Mix | passed |
| 51 | `body.cloud_decay` | 807 | Body Cloud Decay | passed |
| 52 | `body.cloud_size` | 808 | Body Cloud Size | passed |
| 53 | `body.cloud_damping` | 809 | Body Cloud Damping | passed |
| 54 | `body.width` | 810 | Body Width | passed |
| 55 | `body.input_agc` | 811 | Body Input AGC | passed |
| 56 | `body.resonator_bypass` | 812 | Body Resonator Bypass | passed |
| 57 | `atmos.level` | 1000 | Atmos Level | passed |
| 58 | `atmos.blur` | 1001 | Atmos Blur | passed |
| 59 | `atmos.density` | 1002 | Atmos Density | passed |
| 60 | `atmos.grain_size` | 1003 | Atmos Grain Size | passed |
| 61 | `atmos.drift_depth` | 1004 | Atmos Drift Depth | passed |
| 62 | `atmos.pan_spread` | 1005 | Atmos Pan Spread | passed |
| 63 | `atmos.decorrelation` | 1006 | Atmos Decorrelation | passed |
| 64 | `atmos.freeze_mix` | 1007 | Atmos Freeze Mix | passed |
| 65 | `atmos.freeze` | 1008 | Atmos Freeze | passed |
| 66 | `atmos.drift_smoothness` | 1009 | Atmos Drift Smoothness | passed |
| 67 | `atmos.drift_range` | 1010 | Atmos Drift Range | passed |
| 68 | `atmos.jitter` | 1011 | Atmos Jitter | passed |
| 69 | `atmos.position` | 1012 | Atmos Position | passed |
| 70 | `atmos.position_spread` | 1013 | Atmos Position Spread | passed |
| 71 | `atmos.pitch` | 1014 | Atmos Pitch | passed |
| 72 | `atmos.pitch_spread` | 1015 | Atmos Pitch Spread | passed |
| 73 | `atmos.grain_envelope` | 1016 | Atmos Grain Envelope | passed |
| 74 | `aether.mix` | 1200 | Aether Mix | passed |
| 75 | `aether.size` | 1201 | Aether Size | passed |
| 76 | `aether.density` | 1202 | Aether Density | passed |
| 77 | `aether.decay` | 1203 | Aether Decay | passed |
| 78 | `aether.freeze` | 1204 | Aether Freeze | passed |
| 79 | `aether.dimensionality` | 1205 | Aether Dimensionality | passed |
| 80 | `aether.damping` | 1206 | Aether Damping | passed |
| 81 | `aether.pre_delay` | 1207 | Aether Pre-Delay | passed |
| 82 | `aether.mod_depth` | 1208 | Aether Mod Depth | passed |
| 83 | `aether.mod_smoothness` | 1209 | Aether Mod Smoothness | passed |
| 84 | `aether.shimmer_octave` | 1210 | Aether Shimmer Octave | passed |
| 85 | `aether.shimmer_fifth` | 1211 | Aether Shimmer Fifth | passed |
| 86 | `aether.bloom_send` | 1212 | Aether Bloom Send | passed |
| 87 | `aether.bloom_decay` | 1213 | Aether Bloom Decay | passed |
| 88 | `aether.spectral_diffusion` | 1214 | Aether Spectral Diffusion | passed |
| 89 | `aether.size_breath` | 1215 | Aether Size Breath | passed |
| 90 | `aether.tide_depth` | 1216 | Aether Tide Depth | passed |
| 91 | `aether.width` | 1217 | Aether Width | passed |
| 92 | `fx.saturation` | 1400 | FX Saturation | passed |
| 93 | `fx.delay_mix` | 1410 | Delay Mix | passed |
| 94 | `fx.delay_time` | 1411 | Delay Time | passed |
| 95 | `fx.delay_spread` | 1412 | Delay Spread | passed |
| 96 | `fx.delay_spread_direction` | 1413 | Delay Spread Dir | passed |
| 97 | `fx.delay_feedback` | 1414 | Delay Feedback | passed |
| 98 | `fx.delay_tilt` | 1415 | Delay Tilt | passed |
| 99 | `fx.delay_diffusion` | 1416 | Delay Diffusion | passed |
| 100 | `fx.delay_width` | 1417 | Delay Width | passed |
| 101 | `fx.delay_sync` | 1418 | Delay Sync | passed |
| 102 | `fx.delay_sync_note` | 1419 | Delay Sync Note | passed |
| 103 | `fx.spectral_freeze` | 1430 | Spectral Freeze | passed |
| 104 | `fx.stereo_width` | 1440 | Stereo Width | passed |
| 105 | `fx.wander_depth` | 1441 | Wander Depth | passed |
| 106 | `fx.wander_rate` | 1442 | Wander Rate | passed |
| 107 | `fx.azimuth_depth` | 1443 | Azimuth Depth | passed |
