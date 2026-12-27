# Krate Demo Phase 18: review of the Seraphis sidecar (T041; FR-005, SC-002)

A second reader compared every statement of `plugins/seraphis/demo/metadata.json` with the lines cited here, 2026-12-27. A
parameter, page or feature row covers the description with its range, default and label, and a feature's demonstration hints. A
preset row covers the description, the tags and the use cases; the definition block holds the values, the manual row the character.
The preset values given on a logarithmic scale were also computed again from the normalized values; all agree with the comments
in the definitions.

## Corrected statements

Six statements failed on the first reading and were corrected from the source. Their rows below are written again.

- `hint.sweep_the_morph`: told the author to move Morph Position while a chord sounds, and left out that Morph Travel Rate limits
  how fast the sound follows it (schema :353). At the default rate one journey takes ten minutes, so the sweep would not have been
  heard. The hint now says to raise Morph Travel Rate first, and lists `morph.travel_rate` as required.
- `preset.textures.vellum`, use case "A thin, quiet texture": no source says quiet. Now "thin, papery".
- `preset.pads.blue_hour`, use case "A dim, calm pad": no source says calm. Now "dim, slowly orbiting".
- `preset.drones.continuum`, use case "A steady drone under a held note": no source says steady, and the held note is the drone. Now
  "A drone that is held for a long time".
- `preset.choirs.angelic_drift`, use case "A bright choir with a long tail": no source says bright. Now "A choir with shimmer in a
  long tail".
- `preset.cinematic.rising_dread`, use case "A slow build of tension": a guess from the title. Now "A slow swell into a dark sound".

## Where the sources disagree

The manual was corrected for all four on 2026-12-27, by the user's ruling ("Now, before the LLM trial"), and for Cloud Gravity. The sidecar's texts of `cloud.gravity` and `morph.travel_rate` were corrected with it. The points are kept as they were found:

- **The constellation in silence.** The manual says that the view is never empty (`MANUAL.md` :83-84). The presentation schema says that
  it needs a sounding note and can be empty in silence (:185). FR-006 asks for the second, and `plugins/seraphis/src/ui/cloud_view.cpp`
  :221-230 draws the slot's spectrum without a note only in Edit mode. `hint.constellation` follows the schema.
- **Distant Choir.** The manual calls Choir the second state (:424); the definition puts it in slot A (:513). The description follows the
  definition.
- **Vowel Field.** The manual says "blurred" (:450); the definition sets no blur. The description leaves the word out.
- **Morph Travel Rate.** The manual calls it the speed of autonomous travel (:237). FR-005 allows only the manual for a parameter, so
  `morph.travel_rate` says no more than that; the limit in External mode is in `hint.sweep_the_morph`.

`select_page` and `entry.panels` in `hint.open_the_drawer` are words of the demo-file format, not facts about Seraphis.

## Rows

180 rows: 107 parameters, 7 pages, 42 presets, 16 features, 8 hints.

| ID | Kind | Source | Verdict |
|---|---|---|---|
| global.master_gain | parameter | plugins/seraphis/MANUAL.md:189 | pass |
| global.polyphony | parameter | plugins/seraphis/MANUAL.md:190, plugins/seraphis/MANUAL.md:485-486 | pass |
| global.soft_limit | parameter | plugins/seraphis/MANUAL.md:191, plugins/seraphis/MANUAL.md:487-488 | pass |
| global.seed | parameter | plugins/seraphis/MANUAL.md:192, plugins/seraphis/MANUAL.md:505-506 | pass |
| macro.dream | parameter | plugins/seraphis/MANUAL.md:113-117, plugins/seraphis/MANUAL.md:119-133 | pass |
| macro.bloom | parameter | plugins/seraphis/MANUAL.md:113-117, plugins/seraphis/MANUAL.md:135-147 | pass |
| macro.dissolve | parameter | plugins/seraphis/MANUAL.md:113-117, plugins/seraphis/MANUAL.md:149-159 | pass |
| macro.gravity | parameter | plugins/seraphis/MANUAL.md:113-117, plugins/seraphis/MANUAL.md:161-171 | pass |
| macro.entropy | parameter | plugins/seraphis/MANUAL.md:113-117, plugins/seraphis/MANUAL.md:173-180 | pass |
| cloud.richness | parameter | plugins/seraphis/MANUAL.md:205-209 | pass |
| cloud.inharmonicity | parameter | plugins/seraphis/MANUAL.md:210 | pass |
| cloud.tilt | parameter | plugins/seraphis/MANUAL.md:211 | pass |
| cloud.mutation | parameter | plugins/seraphis/MANUAL.md:212 | pass |
| cloud.gravity | parameter | plugins/seraphis/MANUAL.md:213, plugins/seraphis/MANUAL.md:519-521 | pass |
| cloud.drift_depth | parameter | plugins/seraphis/MANUAL.md:214 | pass |
| cloud.drift_smoothness | parameter | plugins/seraphis/MANUAL.md:215 | pass |
| cloud.stereo_spread | parameter | plugins/seraphis/MANUAL.md:216 | pass |
| cloud.attack | parameter | plugins/seraphis/MANUAL.md:217 | pass |
| cloud.decay | parameter | plugins/seraphis/MANUAL.md:218 | pass |
| cloud.env_offset_spread | parameter | plugins/seraphis/MANUAL.md:219-222 | pass |
| morph.entropy | parameter | plugins/seraphis/MANUAL.md:233, plugins/seraphis/MANUAL.md:177 | pass |
| morph.bloom | parameter | plugins/seraphis/MANUAL.md:234 | pass |
| morph.position | parameter | plugins/seraphis/MANUAL.md:235-236, plugins/seraphis/MANUAL.md:245 | pass |
| morph.travel_mode | parameter | plugins/seraphis/MANUAL.md:236 | pass |
| morph.travel_rate | parameter | plugins/seraphis/MANUAL.md:237 | pass |
| morph.sync | parameter | plugins/seraphis/MANUAL.md:238-239 | pass |
| morph.sync_note | parameter | plugins/seraphis/MANUAL.md:239 | pass |
| morph.waypoint_interval | parameter | plugins/seraphis/MANUAL.md:240 | pass |
| morph.state_count | parameter | plugins/seraphis/MANUAL.md:241 | pass |
| morph.state_a | parameter | plugins/seraphis/MANUAL.md:242 | pass |
| morph.state_b | parameter | plugins/seraphis/MANUAL.md:242 | pass |
| morph.state_c | parameter | plugins/seraphis/MANUAL.md:242 | pass |
| morph.state_d | parameter | plugins/seraphis/MANUAL.md:242 | pass |
| life.spatial_depth | parameter | plugins/seraphis/MANUAL.md:376 | pass |
| life.spatial_rate | parameter | plugins/seraphis/MANUAL.md:377 | pass |
| life.spatial_coupling | parameter | plugins/seraphis/MANUAL.md:378 | pass |
| life.spatial_growth | parameter | plugins/seraphis/MANUAL.md:379, plugins/seraphis/MANUAL.md:381, plugins/seraphis/MANUAL.md:519-521 | pass |
| life.voice_width | parameter | plugins/seraphis/MANUAL.md:380 | pass |
| env.mode | parameter | plugins/seraphis/MANUAL.md:381, plugins/seraphis/MANUAL.md:387-388 | pass |
| env.growth_duration | parameter | plugins/seraphis/MANUAL.md:382, plugins/seraphis/MANUAL.md:387 | pass |
| env.stage_one | parameter | plugins/seraphis/MANUAL.md:383 | pass |
| env.stage_two | parameter | plugins/seraphis/MANUAL.md:384 | pass |
| env.release | parameter | plugins/seraphis/MANUAL.md:385 | pass |
| body.material | parameter | plugins/seraphis/MANUAL.md:261 | pass |
| body.resonance | parameter | plugins/seraphis/MANUAL.md:262 | pass |
| body.damping | parameter | plugins/seraphis/MANUAL.md:263 | pass |
| body.key_tracking | parameter | plugins/seraphis/MANUAL.md:264 | pass |
| body.drive | parameter | plugins/seraphis/MANUAL.md:265, plugins/seraphis/MANUAL.md:277-278 | pass |
| body.mix | parameter | plugins/seraphis/MANUAL.md:266, plugins/seraphis/MANUAL.md:275-276 | pass |
| body.cloud_mix | parameter | plugins/seraphis/MANUAL.md:267 | pass |
| body.cloud_decay | parameter | plugins/seraphis/MANUAL.md:268, plugins/seraphis/MANUAL.md:218 | pass |
| body.cloud_size | parameter | plugins/seraphis/MANUAL.md:269 | pass |
| body.cloud_damping | parameter | plugins/seraphis/MANUAL.md:270 | pass |
| body.width | parameter | plugins/seraphis/MANUAL.md:271 | pass |
| body.input_agc | parameter | plugins/seraphis/MANUAL.md:272, plugins/seraphis/MANUAL.md:277-278 | pass |
| body.resonator_bypass | parameter | plugins/seraphis/MANUAL.md:273, plugins/seraphis/MANUAL.md:276-277 | pass |
| atmos.level | parameter | plugins/seraphis/MANUAL.md:284-289 | pass |
| atmos.blur | parameter | plugins/seraphis/MANUAL.md:290 | pass |
| atmos.density | parameter | plugins/seraphis/MANUAL.md:291 | pass |
| atmos.grain_size | parameter | plugins/seraphis/MANUAL.md:292 | pass |
| atmos.drift_depth | parameter | plugins/seraphis/MANUAL.md:293, plugins/seraphis/MANUAL.md:299 | pass |
| atmos.pan_spread | parameter | plugins/seraphis/MANUAL.md:294 | pass |
| atmos.decorrelation | parameter | plugins/seraphis/MANUAL.md:295 | pass |
| atmos.freeze_mix | parameter | plugins/seraphis/MANUAL.md:296, plugins/seraphis/MANUAL.md:509-510 | pass |
| atmos.freeze | parameter | plugins/seraphis/MANUAL.md:297, plugins/seraphis/MANUAL.md:193, plugins/seraphis/MANUAL.md:198-199 | pass |
| atmos.drift_smoothness | parameter | plugins/seraphis/MANUAL.md:298 | pass |
| atmos.drift_range | parameter | plugins/seraphis/MANUAL.md:299 | pass |
| atmos.jitter | parameter | plugins/seraphis/MANUAL.md:300 | pass |
| atmos.position | parameter | plugins/seraphis/MANUAL.md:301, plugins/seraphis/MANUAL.md:307-308 | pass |
| atmos.position_spread | parameter | plugins/seraphis/MANUAL.md:302, plugins/seraphis/MANUAL.md:308-309 | pass |
| atmos.pitch | parameter | plugins/seraphis/MANUAL.md:303 | pass |
| atmos.pitch_spread | parameter | plugins/seraphis/MANUAL.md:304 | pass |
| atmos.grain_envelope | parameter | plugins/seraphis/MANUAL.md:305 | pass |
| aether.mix | parameter | plugins/seraphis/MANUAL.md:320 | pass |
| aether.size | parameter | plugins/seraphis/MANUAL.md:321 | pass |
| aether.density | parameter | plugins/seraphis/MANUAL.md:322 | pass |
| aether.decay | parameter | plugins/seraphis/MANUAL.md:323 | pass |
| aether.freeze | parameter | plugins/seraphis/MANUAL.md:324, plugins/seraphis/MANUAL.md:194, plugins/seraphis/MANUAL.md:198-199, plugins/seraphis/MANUAL.md:507-508 | pass |
| aether.dimensionality | parameter | plugins/seraphis/MANUAL.md:325 | pass |
| aether.damping | parameter | plugins/seraphis/MANUAL.md:326 | pass |
| aether.pre_delay | parameter | plugins/seraphis/MANUAL.md:327 | pass |
| aether.mod_depth | parameter | plugins/seraphis/MANUAL.md:328 | pass |
| aether.mod_smoothness | parameter | plugins/seraphis/MANUAL.md:329 | pass |
| aether.shimmer_octave | parameter | plugins/seraphis/MANUAL.md:330 | pass |
| aether.shimmer_fifth | parameter | plugins/seraphis/MANUAL.md:331, plugins/seraphis/MANUAL.md:455 | pass |
| aether.bloom_send | parameter | plugins/seraphis/MANUAL.md:332, plugins/seraphis/MANUAL.md:146 | pass |
| aether.bloom_decay | parameter | plugins/seraphis/MANUAL.md:333 | pass |
| aether.spectral_diffusion | parameter | plugins/seraphis/MANUAL.md:334 | pass |
| aether.size_breath | parameter | plugins/seraphis/MANUAL.md:335 | pass |
| aether.tide_depth | parameter | plugins/seraphis/MANUAL.md:336 | pass |
| aether.width | parameter | plugins/seraphis/MANUAL.md:337 | pass |
| fx.saturation | parameter | plugins/seraphis/MANUAL.md:347, plugins/seraphis/MANUAL.md:191, plugins/seraphis/MANUAL.md:487-488 | pass |
| fx.delay_mix | parameter | plugins/seraphis/MANUAL.md:348 | pass |
| fx.delay_time | parameter | plugins/seraphis/MANUAL.md:349 | pass |
| fx.delay_spread | parameter | plugins/seraphis/MANUAL.md:350, plugins/seraphis/MANUAL.md:364-365 | pass |
| fx.delay_spread_direction | parameter | plugins/seraphis/MANUAL.md:351 | pass |
| fx.delay_feedback | parameter | plugins/seraphis/MANUAL.md:352 | pass |
| fx.delay_tilt | parameter | plugins/seraphis/MANUAL.md:353, plugins/seraphis/MANUAL.md:519-521 | pass |
| fx.delay_diffusion | parameter | plugins/seraphis/MANUAL.md:354 | pass |
| fx.delay_width | parameter | plugins/seraphis/MANUAL.md:355 | pass |
| fx.delay_sync | parameter | plugins/seraphis/MANUAL.md:356-357 | pass |
| fx.delay_sync_note | parameter | plugins/seraphis/MANUAL.md:357 | pass |
| fx.spectral_freeze | parameter | plugins/seraphis/MANUAL.md:358, plugins/seraphis/MANUAL.md:195, plugins/seraphis/MANUAL.md:198-199 | pass |
| fx.stereo_width | parameter | plugins/seraphis/MANUAL.md:359 | pass |
| fx.wander_depth | parameter | plugins/seraphis/MANUAL.md:360 | pass |
| fx.wander_rate | parameter | plugins/seraphis/MANUAL.md:361, plugins/seraphis/MANUAL.md:522-523 | pass |
| fx.azimuth_depth | parameter | plugins/seraphis/MANUAL.md:362 | pass |
| page.cloud | page | plugins/seraphis/MANUAL.md:66-67, plugins/seraphis/MANUAL.md:205-219 | pass |
| page.morph | page | plugins/seraphis/MANUAL.md:66-67, plugins/seraphis/MANUAL.md:228-242 | pass |
| page.body | page | plugins/seraphis/MANUAL.md:66-67, plugins/seraphis/MANUAL.md:256-273 | pass |
| page.atmos | page | plugins/seraphis/MANUAL.md:66-67, plugins/seraphis/MANUAL.md:284-305 | pass |
| page.aether | page | plugins/seraphis/MANUAL.md:66-67, plugins/seraphis/MANUAL.md:315-337 | pass |
| page.fx | page | plugins/seraphis/MANUAL.md:66-67, plugins/seraphis/MANUAL.md:343-362 | pass |
| page.life_env | page | plugins/seraphis/MANUAL.md:66-67, plugins/seraphis/MANUAL.md:372-385 | pass |
| preset.textures.vellum | preset | plugins/seraphis/MANUAL.md:410, tools/seraphis_preset_defs.h:247-273 | pass |
| preset.textures.sea_glass | preset | plugins/seraphis/MANUAL.md:411, tools/seraphis_preset_defs.h:275-303 | pass |
| preset.textures.slow_snow | preset | plugins/seraphis/MANUAL.md:412, tools/seraphis_preset_defs.h:305-327 | pass |
| preset.textures.paper_sky | preset | plugins/seraphis/MANUAL.md:413, plugins/seraphis/MANUAL.md:211, tools/seraphis_preset_defs.h:329-350 | pass |
| preset.textures.rust_bloom | preset | plugins/seraphis/MANUAL.md:414, tools/seraphis_preset_defs.h:352-372 | pass |
| preset.textures.quiet_machine | preset | plugins/seraphis/MANUAL.md:415, tools/seraphis_preset_defs.h:374-403 | pass |
| preset.pads.first_light | preset | plugins/seraphis/MANUAL.md:420, plugins/seraphis/MANUAL.md:387-388, tools/seraphis_preset_defs.h:408-434 | pass |
| preset.pads.long_exhale | preset | plugins/seraphis/MANUAL.md:421, tools/seraphis_preset_defs.h:436-457 | pass |
| preset.pads.cathedral_moss | preset | plugins/seraphis/MANUAL.md:422, tools/seraphis_preset_defs.h:459-477 | pass |
| preset.pads.warm_static | preset | plugins/seraphis/MANUAL.md:423, plugins/seraphis/MANUAL.md:276-277, tools/seraphis_preset_defs.h:479-501 | pass |
| preset.pads.distant_choir | preset | plugins/seraphis/MANUAL.md:424, tools/seraphis_preset_defs.h:503-522 | pass |
| preset.pads.blue_hour | preset | plugins/seraphis/MANUAL.md:425, tools/seraphis_preset_defs.h:524-548 | pass |
| preset.drones.deep_well | preset | plugins/seraphis/MANUAL.md:430, tools/seraphis_preset_defs.h:553-578 | pass |
| preset.drones.stone_circle | preset | plugins/seraphis/MANUAL.md:431, plugins/seraphis/MANUAL.md:163-164, tools/seraphis_preset_defs.h:580-601 | pass |
| preset.drones.tectonic | preset | plugins/seraphis/MANUAL.md:432, tools/seraphis_preset_defs.h:603-622 | pass |
| preset.drones.iron_lung | preset | plugins/seraphis/MANUAL.md:433, plugins/seraphis/MANUAL.md:277-278, tools/seraphis_preset_defs.h:624-643 | pass |
| preset.drones.continuum | preset | plugins/seraphis/MANUAL.md:434, tools/seraphis_preset_defs.h:645-662 | pass |
| preset.drones.undertow | preset | plugins/seraphis/MANUAL.md:435, plugins/seraphis/MANUAL.md:336, tools/seraphis_preset_defs.h:664-684 | pass |
| preset.bells.frost_bell | preset | plugins/seraphis/MANUAL.md:440, tools/seraphis_preset_defs.h:689-708 | pass |
| preset.bells.temple_rim | preset | plugins/seraphis/MANUAL.md:441, tools/seraphis_preset_defs.h:710-729 | pass |
| preset.bells.glass_carillon | preset | plugins/seraphis/MANUAL.md:442, plugins/seraphis/MANUAL.md:235, tools/seraphis_preset_defs.h:731-752 | pass |
| preset.bells.struck_ice | preset | plugins/seraphis/MANUAL.md:443, tools/seraphis_preset_defs.h:754-770 | pass |
| preset.bells.bronze_halo | preset | plugins/seraphis/MANUAL.md:444, tools/seraphis_preset_defs.h:772-788 | pass |
| preset.bells.bell_garden | preset | plugins/seraphis/MANUAL.md:445, plugins/seraphis/MANUAL.md:95-96, plugins/seraphis/MANUAL.md:221-222, tools/seraphis_preset_defs.h:790-813 | pass |
| preset.choirs.vowel_field | preset | plugins/seraphis/MANUAL.md:450, tools/seraphis_preset_defs.h:818-837 | pass |
| preset.choirs.breath_chorus | preset | plugins/seraphis/MANUAL.md:451, tools/seraphis_preset_defs.h:839-857 | pass |
| preset.choirs.ghost_choir | preset | plugins/seraphis/MANUAL.md:452, tools/seraphis_preset_defs.h:859-879 | pass |
| preset.choirs.aeolian_voices | preset | plugins/seraphis/MANUAL.md:453, tools/seraphis_preset_defs.h:881-903 | pass |
| preset.choirs.whispered_mass | preset | plugins/seraphis/MANUAL.md:454, tools/seraphis_preset_defs.h:905-924 | pass |
| preset.choirs.angelic_drift | preset | plugins/seraphis/MANUAL.md:455, tools/seraphis_preset_defs.h:926-945 | pass |
| preset.motion.orbit_study | preset | plugins/seraphis/MANUAL.md:460, plugins/seraphis/MANUAL.md:236, plugins/seraphis/MANUAL.md:377, tools/seraphis_preset_defs.h:950-972 | pass |
| preset.motion.tide_pool | preset | plugins/seraphis/MANUAL.md:461, plugins/seraphis/MANUAL.md:235, tools/seraphis_preset_defs.h:974-999 | pass |
| preset.motion.wander_lamp | preset | plugins/seraphis/MANUAL.md:462, tools/seraphis_preset_defs.h:1001-1021 | pass |
| preset.motion.restless | preset | plugins/seraphis/MANUAL.md:463, tools/seraphis_preset_defs.h:1023-1045 | pass |
| preset.motion.spiral_arms | preset | plugins/seraphis/MANUAL.md:464, tools/seraphis_preset_defs.h:1047-1074 | pass |
| preset.motion.slow_weather | preset | plugins/seraphis/MANUAL.md:465, plugins/seraphis/MANUAL.md:235-237, tools/seraphis_preset_defs.h:1076-1096 | pass |
| preset.cinematic.approach_vector | preset | plugins/seraphis/MANUAL.md:470, plugins/seraphis/MANUAL.md:387-388, tools/seraphis_preset_defs.h:1101-1125 | pass |
| preset.cinematic.event_horizon | preset | plugins/seraphis/MANUAL.md:471, tools/seraphis_preset_defs.h:1127-1155 | pass |
| preset.cinematic.signal_lost | preset | plugins/seraphis/MANUAL.md:472, tools/seraphis_preset_defs.h:1157-1178 | pass |
| preset.cinematic.rising_dread | preset | plugins/seraphis/MANUAL.md:473, plugins/seraphis/MANUAL.md:387-388, plugins/seraphis/MANUAL.md:163-164, plugins/seraphis/MANUAL.md:211, tools/seraphis_preset_defs.h:1180-1201 | pass |
| preset.cinematic.vast | preset | plugins/seraphis/MANUAL.md:474, plugins/seraphis/MANUAL.md:337, tools/seraphis_preset_defs.h:1203-1226 | pass |
| preset.cinematic.aftermath | preset | plugins/seraphis/MANUAL.md:475, plugins/seraphis/MANUAL.md:301, tools/seraphis_preset_defs.h:1228-1249 | pass |
| feature.macro_dream | feature | plugins/seraphis/MANUAL.md:119-133 | pass |
| feature.macro_bloom | feature | plugins/seraphis/MANUAL.md:61-62, plugins/seraphis/MANUAL.md:135-147 | pass |
| feature.macro_dissolve | feature | plugins/seraphis/MANUAL.md:149-159 | pass |
| feature.macro_gravity | feature | plugins/seraphis/MANUAL.md:161-171 | pass |
| feature.macro_entropy | feature | plugins/seraphis/MANUAL.md:173-180 | pass |
| feature.harmonic_cloud | feature | plugins/seraphis/MANUAL.md:25-26, plugins/seraphis/MANUAL.md:57-60, plugins/seraphis/MANUAL.md:205-222 | pass |
| feature.spectral_morph | feature | plugins/seraphis/MANUAL.md:228-242 | pass |
| feature.continuous_body | feature | plugins/seraphis/MANUAL.md:31-32, plugins/seraphis/MANUAL.md:256-278 | pass |
| feature.granular_atmosphere | feature | plugins/seraphis/MANUAL.md:284-305 | pass |
| feature.aether | feature | plugins/seraphis/MANUAL.md:9-11, plugins/seraphis/MANUAL.md:315-337 | pass |
| feature.effects | feature | plugins/seraphis/MANUAL.md:40-41, plugins/seraphis/MANUAL.md:343-362 | pass |
| feature.spectral_delay | feature | plugins/seraphis/MANUAL.md:348-357, plugins/seraphis/MANUAL.md:364-366 | pass |
| feature.life_modulators | feature | plugins/seraphis/MANUAL.md:7-8, plugins/seraphis/MANUAL.md:372-380 | pass |
| feature.voice_envelope | feature | plugins/seraphis/MANUAL.md:381-388 | pass |
| feature.freeze_switches | feature | plugins/seraphis/MANUAL.md:193-199, plugins/seraphis/MANUAL.md:297, plugins/seraphis/MANUAL.md:324, plugins/seraphis/MANUAL.md:358 | pass |
| feature.seed | feature | plugins/seraphis/MANUAL.md:192, plugins/seraphis/MANUAL.md:505-506 | pass |
| hint.open_the_drawer | hint | plugins/seraphis/MANUAL.md:66-69, plugins/seraphis/tests/data/presentation-schema.r1.txt:2-16, specs/krate-demo-phase13/spec.md:109-111 | pass |
| hint.macros_need_a_closed_drawer | hint | plugins/seraphis/tests/data/presentation-schema.r1.txt:9, plugins/seraphis/tests/data/presentation-schema.r1.txt:161, plugins/seraphis/tests/data/presentation-schema.r1.txt:169, plugins/seraphis/tests/data/presentation-schema.r1.txt:177, plugins/seraphis/tests/data/presentation-schema.r1.txt:193, plugins/seraphis/tests/data/presentation-schema.r1.txt:201, plugins/seraphis/tests/data/presentation-schema.r1.txt:209, specs/krate-demo-phase13/spec.md:398-406 | pass |
| hint.slow_notes | hint | plugins/seraphis/MANUAL.md:383, plugins/seraphis/MANUAL.md:385, plugins/seraphis/tests/data/presentation-schema.r1.txt:999, plugins/seraphis/tests/data/presentation-schema.r1.txt:1015 | pass |
| hint.constellation | hint | plugins/seraphis/tests/data/presentation-schema.r1.txt:178-185, plugins/seraphis/MANUAL.md:57-60 | pass |
| hint.macros_from_neutral | hint | plugins/seraphis/MANUAL.md:113-117, plugins/seraphis/MANUAL.md:502-504 | pass |
| hint.freeze_a_chord | hint | plugins/seraphis/MANUAL.md:507-508 | pass |
| hint.compare_materials | hint | plugins/seraphis/MANUAL.md:261, plugins/seraphis/MANUAL.md:266, plugins/seraphis/MANUAL.md:275-276, plugins/seraphis/MANUAL.md:517-518 | pass |
| hint.sweep_the_morph | hint | plugins/seraphis/MANUAL.md:235-237, plugins/seraphis/MANUAL.md:242, plugins/seraphis/MANUAL.md:511-513, plugins/seraphis/tests/data/presentation-schema.r1.txt:345, plugins/seraphis/tests/data/presentation-schema.r1.txt:353 | pass |
