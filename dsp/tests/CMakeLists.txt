# ==============================================================================
# KrateDSP Test Configuration
# ==============================================================================
# Constitution Principle VIII: Testing Discipline
# - DSP algorithms MUST be pure functions testable without VST infrastructure
# - Unit tests MUST cover all DSP algorithms
# - Tests MUST run in CI/CD pipeline
# ==============================================================================

# ==============================================================================
# DSP Unit Tests
# ==============================================================================
# Constitution Principle VIII: DSP algorithms must be independently testable

# Split into one executable per DSP layer so a leaf edit relinks only its
# layer's tests, not the whole ~250-TU monolith. The source list below is the
# same set that used to build dsp_tests, partitioned by layer (union unchanged).
# NOTE: sources are listed explicitly (no GLOB) — a new test file MUST be added
#       to the right target here or it silently drops from the build.

# Layer 0 (core) + root dsp_utils + test-helper self-tests
add_executable(dsp_core_tests
    # Shared Catch2 main + FTZ/DAZ setup (see dsp_test_main.cpp)
    dsp_test_main.cpp
    # Root test file
    unit/test_dsp_utils.cpp

    # Layer 0: Core
    unit/core/db_utils_test.cpp
    unit/core/math_constants_test.cpp
    unit/core/window_functions_test.cpp
    unit/core/random_test.cpp
    unit/core/note_value_test.cpp
    unit/core/note_value_mapping_test.cpp
    unit/core/block_context_test.cpp
    unit/core/scoped_denormal_mode_test.cpp
    unit/core/fast_math_test.cpp
    unit/core/interpolation_test.cpp
    unit/core/stereo_utils_test.cpp
    unit/core/pitch_utils_test.cpp
    unit/core/scale_harmonizer_test.cpp
    unit/core/grain_envelope_test.cpp
    unit/core/crossfade_utils_test.cpp
    unit/core/sigmoid_test.cpp
    unit/core/chebyshev_test.cpp
    unit/core/test_wavefold_math.cpp
    unit/core/pattern_freeze_types_test.cpp
    unit/core/rate_reference_test.cpp
    unit/core/control_clock_test.cpp
    unit/core/noise_color_test.cpp
    unit/core/test_euclidean_pattern.cpp
    unit/core/filter_design_test.cpp
    unit/core/filter_tables_test.cpp
    unit/core/midi_utils_tests.cpp
    unit/core/modulation_types_test.cpp
    unit/core/modulation_curves_test.cpp
    unit/core/polyblep_test.cpp
    unit/core/phase_utils_test.cpp
    unit/core/wavetable_data_test.cpp
    unit/core/spectral_simd_test.cpp
    unit/core/curve_table_test.cpp
    unit/core/transport_sync_test.cpp
    unit/core/musical_step_clock_test.cpp
    unit/core/chord_generator_test.cpp
    unit/core/hungarian_algorithm_test.cpp
    unit/core/xorshift32_test.cpp
    # Profundum Phase 5 (specs/profundum-phase5-shape-character) - ENUMERATED, not globbed:
    #   closed_form_adaa2_test.cpp  ClosedFormAdaa2 / DiodeAdaaLaw / diodeH1Coefficient (C-1, C-11)
    unit/core/closed_form_adaa2_test.cpp

    # Test Helpers tests
    ${CMAKE_SOURCE_DIR}/tests/test_helpers/spectral_analysis_test.cpp
    unit/test_helpers/statistical_utils_tests.cpp
    unit/test_helpers/artifact_detection_tests.cpp
    unit/test_helpers/signal_metrics_tests.cpp
    unit/test_helpers/parameter_sweep_tests.cpp
    unit/test_helpers/lpc_detection_tests.cpp
    unit/test_helpers/spectral_anomaly_tests.cpp
    unit/test_helpers/golden_reference_tests.cpp
    unit/test_helpers/artifact_detection_integration_tests.cpp
    unit/test_helpers/uidesc_reachability_tests.cpp
    unit/test_helpers/dsp_partition_check_tests.cpp
)

target_link_libraries(dsp_core_tests
    PRIVATE
        KrateDSP
        Catch2::Catch2
        test_helpers
)

target_compile_features(dsp_core_tests PRIVATE cxx_std_20)

# Layer 1 (primitives)
add_executable(dsp_primitives_tests
    # Shared Catch2 main + FTZ/DAZ setup (see dsp_test_main.cpp)
    dsp_test_main.cpp
    # Layer 1: Primitives
    unit/primitives/envelope_utils_test.cpp
    unit/primitives/adsr_envelope_test.cpp
    unit/primitives/delay_line_test.cpp
    unit/primitives/reference_latency_pad_test.cpp   # block-rate T5.1: 44.1 kHz latency in ms
    unit/primitives/streaming_resampler_test.cpp   # block-rate T5.60: arbitrary-ratio streaming resampler
    unit/primitives/crossfading_delay_line_test.cpp
    unit/primitives/lfo_test.cpp
    unit/primitives/biquad_test.cpp
    unit/primitives/biquad_section_d_test.cpp   # block-rate T5.24: double section, low corners at 768 kHz
    unit/primitives/smoother_test.cpp
    unit/primitives/grid_delivered_value_test.cpp
    unit/primitives/dc_blocker_test.cpp
    unit/primitives/oversampler_test.cpp
    # Profundum Phase 2 (specs/profundum-phase2-edge-fold): PolyphaseHalfbandOversampler (L1) - plan S3
    unit/primitives/polyphase_halfband_oversampler_test.cpp
    unit/primitives/fft_test.cpp
    unit/primitives/spectral_buffer_test.cpp
    unit/primitives/spectral_utils_tests.cpp
    unit/primitives/stft_test.cpp
    unit/primitives/bit_crusher_test.cpp
    unit/primitives/bit_crusher_symmetric_quantization_test.cpp
    unit/primitives/bit_crusher_rng_bias_test.cpp
    unit/primitives/sample_rate_reducer_test.cpp
    unit/primitives/reverse_buffer_test.cpp
    unit/primitives/grain_pool_test.cpp
    unit/primitives/waveshaper_test.cpp
    unit/primitives/hard_clip_adaa_test.cpp
    unit/primitives/tanh_adaa_test.cpp
    unit/primitives/wavefolder_test.cpp
    unit/primitives/chebyshev_shaper_test.cpp
    unit/primitives/pitch_detector_test.cpp
    unit/primitives/pitch_tracker_test.cpp
    unit/primitives/test_rolling_capture_buffer.cpp
    unit/primitives/test_slice_pool.cpp
    unit/primitives/one_pole_test.cpp
    unit/primitives/svf_test.cpp
    unit/primitives/sample_rate_converter_test.cpp
    unit/primitives/allpass_1pole_test.cpp
    unit/primitives/comb_filter_test.cpp
    unit/primitives/ladder_filter_test.cpp
    unit/primitives/two_pole_lp_test.cpp
    unit/primitives/hilbert_transform_test.cpp
    unit/primitives/sequencer_core_tests.cpp
    unit/primitives/chaos_waveshaper_test.cpp
    unit/primitives/hard_clip_polyblamp_test.cpp
    unit/primitives/stochastic_shaper_test.cpp
    unit/primitives/ring_saturation_test.cpp
    unit/primitives/bitwise_mangler_test.cpp
    unit/primitives/sweep_position_buffer_test.cpp
    unit/primitives/spectrum_fifo_test.cpp
    unit/primitives/polyblep_oscillator_test.cpp
    unit/primitives/polyblep_reference_rate_test.cpp
    unit/primitives/wavetable_generator_test.cpp
    unit/primitives/wavetable_oscillator_test.cpp
    unit/primitives/minblep_table_test.cpp
    unit/primitives/pink_noise_filter_test.cpp
    unit/primitives/noise_oscillator_test.cpp
    unit/primitives/spectral_transient_detector_test.cpp
    unit/primitives/held_note_buffer_test.cpp
    unit/primitives/arp_lane_test.cpp
    # Profundum Phase 4 (specs/profundum-phase4-drop-note-behaviour) - ENUMERATED, not globbed:
    #   retrigger_declick_test.cpp  RetriggerDeclick_* (SC-011)
    unit/primitives/retrigger_declick_test.cpp
)

target_link_libraries(dsp_primitives_tests
    PRIVATE
        KrateDSP
        Catch2::Catch2
        test_helpers
)

target_compile_features(dsp_primitives_tests PRIVATE cxx_std_20)

# Layer 2 (processors)
add_executable(dsp_processors_tests
    # Shared Catch2 main + FTZ/DAZ setup (see dsp_test_main.cpp)
    dsp_test_main.cpp
    # Layer 2: Processors
    unit/processors/markov_matrices_test.cpp
    unit/processors/multimode_filter_test.cpp
    unit/processors/saturation_processor_test.cpp
    unit/processors/envelope_follower_test.cpp
    unit/processors/dynamics_processor_test.cpp
    unit/processors/true_peak_limiter_test.cpp
    unit/processors/true_peak_limiter_partition_test.cpp   # block-rate T3.13: Membrum's bus limiter, cut per slice
    unit/processors/ducking_processor_test.cpp
    unit/processors/noise_generator_test.cpp
    unit/processors/noise_generator_reset_test.cpp   # block-rate T6.3: reset() restores one fixed state (BR-159)
    unit/processors/midside_processor_test.cpp
    unit/processors/diffusion_network_test.cpp
    unit/processors/pitch_shift_processor_test.cpp
    unit/processors/pitch_shift_processor_partition_test.cpp
    unit/processors/pitch_sync_rate_test.cpp
    unit/processors/phase_locking_test.cpp
    unit/processors/phase_reset_test.cpp
    unit/processors/reverse_feedback_processor_test.cpp
    unit/processors/grain_scheduler_test.cpp
    unit/processors/grain_processor_test.cpp
    unit/processors/tube_stage_test.cpp
    unit/processors/diode_clipper_test.cpp
    unit/processors/wavefolder_processor_test.cpp
    unit/processors/tape_saturator_test.cpp
    unit/processors/fuzz_processor_test.cpp
    unit/processors/bitcrusher_processor_test.cpp
    unit/processors/test_pattern_scheduler.cpp
    unit/processors/crossover_filter_test.cpp
    unit/processors/formant_filter_test.cpp
    unit/processors/envelope_filter_test.cpp
    unit/processors/phaser_test.cpp
    unit/processors/fx_type_rate_drift_test.cpp
    unit/processors/chorus_test.cpp
    unit/processors/flanger_test.cpp
    unit/processors/spectral_morph_filter_test.cpp
    unit/processors/spectral_gate_test.cpp
    unit/processors/spectral_tilt_test.cpp
    unit/processors/resonator_bank_test.cpp
    unit/processors/karplus_strong_test.cpp
    unit/processors/waveguide_resonator_test.cpp
    unit/processors/modal_resonator_test.cpp
    unit/processors/stochastic_filter_test.cpp
    unit/processors/self_oscillating_filter_tests.cpp
    unit/processors/sample_hold_filter_test.cpp
    unit/processors/sidechain_filter_test.cpp
    unit/processors/transient_filter_test.cpp
    unit/processors/pitch_tracking_filter_test.cpp
    unit/processors/note_selective_filter_test.cpp
    unit/processors/audio_rate_filter_fm_test.cpp
    unit/processors/frequency_shifter_test.cpp
    unit/processors/multistage_env_filter_tests.cpp
    unit/processors/spectral_distortion_test.cpp
    unit/processors/formant_distortion_test.cpp
    unit/processors/temporal_distortion_test.cpp
    # allpass_saturator_tests.cpp is in dsp_ieee_tests (D-084 bit-identity against its pre-T4.16 copy)
    unit/processors/feedback_distortion_test.cpp
    unit/processors/aliasing_effect_test.cpp
    unit/processors/granular_distortion_test.cpp
    unit/processors/fractal_distortion_test.cpp
    unit/processors/random_source_test.cpp
    unit/processors/chaos_mod_source_test.cpp
    unit/processors/transient_detector_test.cpp
    unit/processors/sample_hold_source_test.cpp
    unit/processors/pitch_follower_source_test.cpp
    unit/processors/sync_oscillator_test.cpp
    unit/processors/sub_oscillator_test.cpp
    unit/processors/fm_operator_test.cpp
    unit/processors/phase_distortion_oscillator_test.cpp
    unit/processors/additive_oscillator_test.cpp
    unit/processors/chaos_oscillator_test.cpp
    unit/processors/formant_oscillator_test.cpp
    unit/processors/particle_oscillator_test.cpp
    unit/processors/rungler_test.cpp
    unit/processors/spectral_freeze_oscillator_test.cpp
    unit/processors/multi_stage_envelope_test.cpp
    unit/processors/mono_handler_test.cpp
    # Block-rate audit T5.28 (BR-247): ConstantTime glides last llround(T x fs) samples at every rate
    unit/processors/mono_handler_glide_time_test.cpp
    unit/processors/note_processor_test.cpp
    unit/processors/trance_gate_test.cpp
    # arpeggiator_core_test.cpp split into spec-area siblings (D1) sharing
    # arpeggiator_core_test_helpers.h
    unit/processors/arpeggiator_core_core_test.cpp
    unit/processors/arpeggiator_core_lanes_test.cpp
    unit/processors/arpeggiator_core_baseline_test.cpp
    unit/processors/arpeggiator_core_perstepmods_test.cpp
    unit/processors/arpeggiator_core_ratcheting_test.cpp
    unit/processors/arpeggiator_core_euclidean_test.cpp
    unit/processors/arpeggiator_core_conditional_test.cpp
    unit/processors/arpeggiator_core_spicehuman_test.cpp
    unit/processors/arpeggiator_core_dawloop_test.cpp
    unit/processors/arpeggiator_core_scalechord_test.cpp
    unit/processors/arpeggiator_core_curve_race_test.cpp
    # Block-rate audit T2.17: the step clock on MusicalStepClock, bar lines in musical time
    unit/processors/arpeggiator_core_step_clock_test.cpp
    # Block-rate audit T2.18: time kept at the event cap, late strum / humanize NoteOns deferred, under partitions
    unit/processors/arpeggiator_core_partition_test.cpp
    # Block-rate audit T6.5 (BR-199, BR-128): prepare / the activation reset start the PRNGs from their seeds
    unit/processors/arpeggiator_core_reconfigure_test.cpp
    # Ruinae audit T3.5 (R-106, R-015): tempo-derived step lengths round; built here under the executable's
    # fast-math flags (deliberately not in the per-file IEEE list) and again in dsp_ieee_tests
    unit/processors/step_duration_rounding_test.cpp
    unit/processors/midi_note_delay_test.cpp
    unit/processors/ring_modulator_test.cpp
    unit/processors/harmonic_types_tests.cpp
    unit/processors/yin_pitch_detector_tests.cpp
    unit/processors/dual_stft_tests.cpp
    unit/processors/partial_tracker_tests.cpp
    unit/processors/harmonic_oscillator_bank_tests.cpp
    # Profundum Phase 1 (specs/profundum-phase1-harmonic-core): recipe-only SCs
    # Profundum Phase 2 (specs/profundum-phase2-edge-fold): HarmonicFold (L2) - SC-006/007/008/010/011/012(d)/013(a)(c)/015/016/017/019/024/025/026
    unit/processors/harmonic_fold_test.cpp
    # Profundum Phase 4 (specs/profundum-phase4-drop-note-behaviour) - ENUMERATED, not globbed:
    #   drop_envelope_test.cpp                SC-001-SC-005, SC-024(a), DropEnvelope_Lifecycle
    #   drop_phase_lock_test.cpp              SC-024(b), SC-025 allocation, SC-026 bypass
    #   note_memory_test.cpp                  SC-009(a)
    #   mono_handler_glide_test.cpp           SC-006-SC-008 (MonoHandler glide modes)
    #   drop_note_behaviour_nonfinite_test.cpp SC-017 - the ONE Phase 4 entry in
    #                                         the -fno-fast-math block below
    #   drop_note_behaviour_perf_test.cpp     SC-019, SC-025 cost  [.perf]
    unit/processors/drop_envelope_test.cpp
    unit/processors/note_memory_test.cpp
    unit/processors/drop_note_behaviour_perf_test.cpp
    # Profundum Phase 5 (specs/profundum-phase5-shape-character) - ENUMERATED, not globbed:
    #   keytracked_tilt_test.cpp                 SC-028(a)(b) parts (KeytrackedTilt)
    #   oversampled_residual_path_test.cpp       C-1 constants, round trip
    #   shape_character_metric_helpers_test.cpp  metric helper self-tests (tasks deviation 3)
    #   rectifier_test.cpp                       SC-014; Rectifier arms of SC-010/011/016/018/019/021
    #   rectifier_nonfinite_test.cpp             SC-017 Rectifier arm - in the -fno-fast-math block below
    unit/processors/keytracked_tilt_test.cpp
    unit/processors/oversampled_residual_path_test.cpp
    unit/processors/shape_character_metric_helpers_test.cpp
    unit/processors/rectifier_test.cpp
    # Profundum Phase 6 (specs/profundum-phase6-mass-dynamics) - ENUMERATED, not globbed:
    #   period_peak_detector_test.cpp         PeriodPeakDetector (plan C-4, S3)
    #   transient_shaper_helpers_test.cpp     transient helper self-tests (tasks deviation 3)
    #   transient_shaper_test.cpp             SC-008, SC-009, SC-011, SC-025; shaper arms of SC-012/013/016/018/021
    #   transient_shaper_nonfinite_test.cpp   SC-019 shaper arm - in the -fno-fast-math block below
    unit/processors/period_peak_detector_test.cpp
    unit/processors/transient_shaper_helpers_test.cpp
    unit/processors/transient_shaper_test.cpp
    unit/processors/residual_types_tests.cpp
    unit/processors/residual_analyzer_tests.cpp
    unit/processors/residual_synthesizer_tests.cpp
    unit/processors/spectral_coring_estimator_tests.cpp
    unit/processors/subharmonic_validator_tests.cpp
    unit/processors/harmonic_frame_utils_tests.cpp
    unit/processors/harmonic_snapshot_tests.cpp
    unit/processors/test_harmonic_oscillator_bank_stereo.cpp
    unit/processors/multi_pitch_detector_tests.cpp
    unit/processors/multi_source_sieve_tests.cpp
    unit/processors/partial_tracker_polyphonic_tests.cpp
    unit/processors/test_modal_resonator_bank.cpp
    unit/processors/test_modal_bank_stretch.cpp
    unit/processors/impact_exciter_test.cpp
    unit/processors/waveguide_string_test.cpp
    unit/processors/bow_exciter_test.cpp
    unit/processors/bow_exciter_oversampling_test.cpp
    unit/processors/modal_resonator_bank_bow_test.cpp
    unit/processors/waveguide_string_dc_blocker_test.cpp
    unit/processors/bow_waveguide_coupling_test.cpp
    unit/processors/body_resonance_tests.cpp
    unit/processors/test_modal_bank_frequency.cpp
    unit/processors/test_modal_bank_rate_invariance.cpp
    unit/processors/brownian_drift_test.cpp
    unit/processors/breathing_modulator_test.cpp
    unit/processors/tidal_modulator_test.cpp
    unit/processors/orbit_modulator_test.cpp
    unit/processors/spline_trajectory_test.cpp
    unit/processors/growth_envelope_test.cpp
    unit/processors/life_modulators_perf_test.cpp
    unit/processors/spectral_state_test.cpp
    unit/processors/entropy_processor_test.cpp
    # Seraphis Phase 4 (specs/seraphis-phase4-continuous-body): shared Layer 2 amendments
    unit/processors/waveguide_string_retune_test.cpp
    # Membrum audit T4.4 (MB-209): opt-in one-pole loss filter, HF decay in seconds
    unit/processors/waveguide_string_hf_decay_test.cpp
    unit/processors/diffusion_network_zeromod_test.cpp
    # Vorago Phase 1 (specs/vorago-phase1-events-modulation)
    unit/processors/perlin_noise_source_test.cpp
    unit/processors/chaos_mod_source_aizawa_test.cpp
    unit/processors/slow_event_scheduler_test.cpp
    unit/processors/vorago_p1_perf_test.cpp
    unit/processors/vorago_p1_longrun_test.cpp
    unit/processors/vorago_p1_harness.cpp
    # Vorago Phase 4 (specs/vorago-phase4-spectral-smear): SpectralSmear.
    # This list is ENUMERATED, not globbed - an unregistered TU silently drops
    # out of the build and its cases never run.
    #   spectral_smear_test.cpp           SC-002, SC-003, SC-007, SC-008, SC-009,
    #                                     SC-011, SC-012 (c), SC-017, SC-018 (a)
    #                                     + geometry / clamps / boundaries /
    #                                       pole-bounds / output-clamp cases
    #   spectral_smear_spectral_test.cpp  SC-001, SC-004, SC-005, SC-006, SC-010,
    #                                     SC-012 (a)(b), SpectralSmear_TimeConstantLaw,
    #                                     SpectralSmear_DcNyquistSmear, the flux
    #                                     helper sanity case  -- the [long] set
    #   spectral_smear_perf_test.cpp      SC-013 (a)-(d), [.perf] only
    #   spectral_smear_nonfinite_test.cpp SC-016, SC-018 (b), FR-009's non-finite
    #                                     setter arm -- the ONE -fno-fast-math TU
    unit/processors/spectral_smear_test.cpp
    unit/processors/spectral_smear_spectral_test.cpp
    unit/processors/spectral_smear_perf_test.cpp
)

target_link_libraries(dsp_processors_tests
    PRIVATE
        KrateDSP
        Catch2::Catch2
        test_helpers
)

target_compile_features(dsp_processors_tests PRIVATE cxx_std_20)

# Layer 3 (systems)
add_executable(dsp_systems_tests
    # Shared Catch2 main + FTZ/DAZ setup (see dsp_test_main.cpp)
    dsp_test_main.cpp
    # Layer 3: Systems
    unit/systems/delay_engine_test.cpp
    unit/systems/feedback_network_test.cpp
    unit/systems/feedback_network_dc_blocking_test.cpp
    unit/systems/modulation_matrix_test.cpp
    unit/systems/character_processor_test.cpp
    unit/systems/character_processor_partition_test.cpp
    unit/systems/character_processor_digital_ramping_test.cpp
    unit/systems/character_processor_bbd_stereo_test.cpp
    unit/systems/character_processor_reset_test.cpp   # block-rate T6.3: noise after reset() (BR-159)
    # Vorago lever bounds sentinels, shard-balance slot 1 of 5: the part TUs sit at spread
    # positions on purpose (see unit/systems/vorago_lever_bounded_arms.h); keep them apart.
    unit/systems/vorago_lever_bounded_part1_test.cpp
    unit/systems/stereo_field_test.cpp
    unit/systems/tap_manager_test.cpp
    unit/systems/flexible_feedback_network_test.cpp
    unit/systems/granular_engine_test.cpp
    unit/systems/granular_reset_equals_fresh_test.cpp
    unit/systems/amp_channel_test.cpp
    unit/systems/tape_machine_test.cpp
    unit/systems/fuzz_pedal_test.cpp
    unit/systems/vorago_lever_bounded_part2_test.cpp   # shard-balance slot (vorago_lever_bounded_arms.h)
    unit/systems/distortion_rack_tests.cpp
    unit/systems/filter_feedback_matrix_tests.cpp
    unit/systems/filter_step_sequencer_tests.cpp
    unit/systems/vowel_sequencer_tests.cpp
    unit/systems/granular_filter_test.cpp
    unit/systems/timevar_comb_bank_tests.cpp
    unit/systems/modulation_engine_test.cpp
    unit/systems/modulation_engine_cells_test.cpp
    unit/systems/modulation_engine_perf_test.cpp
    unit/systems/unison_engine_test.cpp
    unit/systems/fm_voice_test.cpp
    unit/systems/vorago_lever_bounded_part3_test.cpp   # shard-balance slot (vorago_lever_bounded_arms.h)
    unit/systems/vector_mixer_tests.cpp
    unit/systems/voice_allocator_test.cpp
    unit/systems/synth_voice_test.cpp
    unit/systems/poly_synth_engine_test.cpp
    unit/systems/selectable_oscillator_test.cpp
    unit/systems/voice_mod_router_test.cpp
    unit/systems/ext_modulation_test.cpp
    unit/systems/vorago_lever_bounded_part4_test.cpp   # shard-balance slot (vorago_lever_bounded_arms.h)
    unit/systems/harmonizer_engine_test.cpp
    unit/systems/harmonizer_engine_partition_test.cpp
    unit/systems/harmonic_model_builder_tests.cpp
    unit/systems/sympathetic_resonance_test.cpp
    unit/systems/harmonic_cloud_test.cpp
    unit/systems/pitch_reset_equals_fresh_test.cpp
    unit/systems/harmonic_cloud_spectral_test.cpp
    unit/systems/harmonic_cloud_perf_test.cpp
    unit/systems/spectral_morph_engine_test.cpp
    unit/systems/spectral_morph_render_test.cpp
    unit/systems/spectral_morph_perf_test.cpp
    # Seraphis Phase 4 (specs/seraphis-phase4-continuous-body): ContinuousBody
    unit/systems/continuous_body_test.cpp
    unit/systems/continuous_body_spectral_test.cpp
    unit/systems/vorago_lever_bounded_part5_test.cpp   # shard-balance slot (vorago_lever_bounded_arms.h)
    unit/systems/continuous_body_perf_test.cpp
    # Seraphis Phase 5 (specs/seraphis-phase5-atmosphere): AtmosphereEngine
    unit/systems/atmosphere_engine_test.cpp
    unit/systems/atmosphere_engine_spectral_test.cpp
    unit/systems/atmosphere_engine_perf_test.cpp
    # Seraphis Phase 7 (specs/seraphis-phase7-voice-engine): SeraphisVoice,
    # SeraphisEngine, SeraphisMacroMatrix. This list is ENUMERATED, not globbed -
    # an unregistered TU silently drops out of the build and its cases never run.
    unit/systems/seraphis_voice_test.cpp
    unit/systems/seraphis_engine_test.cpp
    unit/systems/seraphis_macro_test.cpp
    unit/systems/seraphis_perf_test.cpp
    # Seraphis Phase 9 (specs/seraphis-phase9-parameters): the broadcast POD,
    # applyVoiceParams / applySpectralStates, the macro base overrides, the new
    # SeraphisVoice forwarders and ContinuousBody accessors.
    unit/systems/seraphis_param_broadcast_test.cpp
    # Seraphis Phase 11 (specs/seraphis-phase11-ui): the SeraphisEngine
    # per-partial fan-outs and their SeraphisVoice pass-throughs (T003).
    unit/systems/seraphis_partial_fanout_test.cpp
    # Seraphis Phase 11 (specs/seraphis-phase11-ui): SC-012's acceptance arm and
    # SC-013's four audibility arms for the SpectralState authoring mutators
    # (T005). Layer 3 because every arm needs SpectralMorphEngine/HarmonicCloud;
    # the Layer 2 preservation table stays in
    # unit/processors/spectral_state_test.cpp. Deliberately NOT in the
    # -fno-fast-math block below: its non-finite arguments are built from bit
    # patterns and the mutators' guards are detail::isNaN/isInf, so the file must
    # build in the FP mode the header actually ships in.
    #
    # T027 audit: these are the ONLY two dsp/ TUs Phase 11 adds, both here in
    # dsp_systems_tests, each exactly once, and neither in the -fno-fast-math
    # block below. unit/processors/spectral_state_test.cpp (T002's Layer 2
    # preservation table) was already registered to dsp_processors_tests and stays
    # there. SC-030 needs NO new TU - it is a re-run of the existing
    # spectral_morph_* cases in this same executable.
    unit/systems/spectral_state_authoring_test.cpp
    # Vorago Phase 2 (specs/vorago-phase2-noise-organism): NoiseOrganism.
    # This list is ENUMERATED, not globbed - an unregistered TU silently drops
    # out of the build and its cases never run.
    #   noise_organism_test.cpp          SC-003, SC-005(a), SC-006, SC-007, SC-010,
    #                                    SC-013, SC-014, SC-016, SC-017, SC-018, SC-021
    #   noise_organism_spectral_test.cpp SC-001, SC-002, SC-005(b), SC-008, SC-009,
    #                                    SC-019, SC-020   (the [long] set)
    #   noise_organism_perf_test.cpp     SC-004(a)-(e) + the T002 stage probe   [.perf]
    #   noise_organism_nonfinite_test.cpp SC-015 only
    unit/systems/noise_organism_test.cpp
    unit/systems/noise_organism_spectral_test.cpp
    unit/systems/noise_organism_perf_test.cpp
    # Vorago Phase 3 (specs/vorago-phase3-resonance-drift): ResonanceDriftNetwork.
    # This list is ENUMERATED, not globbed - an unregistered TU silently drops
    # out of the build and its cases never run.
    #   resonance_drift_network_test.cpp          SC-005, SC-006, SC-007, SC-008,
    #                                             SC-010, SC-011, SC-014, SC-017,
    #                                             SC-018, SC-019, SC-020, SC-021,
    #                                             SC-022 + the clamps/clamp-engages cases
    #   resonance_drift_network_spectral_test.cpp SC-001, SC-002, SC-003 [long],
    #                                             SC-015 [long], SC-016 [long]
    #   resonance_drift_network_perf_test.cpp     SC-004 + the FR-060 stage probe [.perf]
    #   resonance_drift_network_nonfinite_test.cpp SC-009 only
    unit/systems/resonance_drift_network_test.cpp
    unit/systems/resonance_drift_network_spectral_test.cpp
    unit/systems/resonance_drift_network_perf_test.cpp
    # Vorago Phase 5 (specs/vorago-phase5-feedback-ecology): FeedbackEcology.
    # This list is ENUMERATED, not globbed - an unregistered TU silently drops
    # out of the build and its cases never run.
    #   feedback_ecology_test.cpp           SC-005, SC-006, SC-007, SC-008, SC-009,
    #                                       SC-010, SC-011, SC-013, SC-014, SC-015,
    #                                       SC-016, SC-017, SC-018, SC-022, SC-023,
    #                                       SC-024, SC-025
    #   feedback_ecology_spectral_test.cpp  SC-001, SC-002, SC-003, SC-021   (the [long] set)
    #   feedback_ecology_perf_test.cpp      SC-004 (a)-(f) + the FR-080 stage probe   [.perf]
    #   feedback_ecology_nonfinite_test.cpp SC-012 only
    unit/systems/feedback_ecology_test.cpp
    unit/systems/feedback_ecology_spectral_test.cpp
    unit/systems/feedback_ecology_perf_test.cpp
    # Vorago Phase 6 (specs/vorago-phase6-subharmonic): SubharmonicEngine.
    # This list is ENUMERATED, not globbed - an unregistered TU silently drops
    # out of the build and its cases never run.
    #   subharmonic_engine_test.cpp           SC-001, SC-006, SC-007, SC-008, SC-010,
    #                                         SC-011, SC-012, SC-014, SC-019, SC-020,
    #                                         SC-021, SC-022
    #   subharmonic_engine_spectral_test.cpp  SC-002, SC-003, SC-004, SC-005,
    #                                         SC-017 (A)+(B)   (the [long] set)
    #   subharmonic_engine_perf_test.cpp      SC-013 + the FR-071 stage/placement probe [.perf]
    #   subharmonic_engine_nonfinite_test.cpp SC-009 only
    unit/systems/subharmonic_engine_test.cpp
    unit/systems/subharmonic_engine_spectral_test.cpp
    unit/systems/subharmonic_engine_perf_test.cpp
    # Vorago Phase 7 (specs/vorago-phase7-harmonic-bloom): BloomEngine.
    # This list is ENUMERATED, not globbed - an unregistered TU silently drops
    # out of the build and its cases never run.
    #   bloom_engine_test.cpp           SC-003, SC-005, SC-006, SC-007, SC-008,
    #                                   SC-012, SC-014, SC-016, SC-017, SC-018
    #   bloom_engine_spectral_test.cpp  SC-001, SC-002, SC-004, SC-010, SC-015
    #                                   (the [long] set)
    #   bloom_engine_perf_test.cpp      SC-011 + the FR-073 stage probe   [.perf]
    #   bloom_engine_nonfinite_test.cpp SC-009 only
    unit/systems/bloom_engine_test.cpp
    unit/systems/bloom_engine_spectral_test.cpp
    unit/systems/bloom_engine_perf_test.cpp
    # Vorago Phase 8 (specs/vorago-phase8-ecosystem): EcosystemEngine.
    # This list is ENUMERATED, not globbed - an unregistered TU silently drops
    # out of the build and its cases never run.
    #   ecosystem_engine_test.cpp           SC-002, SC-004, SC-006, SC-007, SC-008,
    #                                       SC-009 (d), SC-010 (b), SC-014, SC-015, SC-019,
    #                                       SC-020, SC-021, plus the FR-011/FR-021/FR-064
    #                                       and perturb-edge cases (S14 D-O, D-P)
    #   ecosystem_engine_longrun_test.cpp   SC-001 (a)-(d), SC-003, SC-005, SC-010 (a)(c),
    #                                       SC-012, SC-013, SC-017, SC-018  (the [long] set)
    #   ecosystem_engine_perf_test.cpp      SC-011 + the stage probe   [.perf]
    #   ecosystem_engine_nonfinite_test.cpp SC-009 only
    unit/systems/ecosystem_engine_test.cpp
    unit/systems/ecosystem_engine_longrun_test.cpp
    unit/systems/ecosystem_engine_perf_test.cpp
    # Vorago Phase 13 (specs/vorago-phase13-ui): SC-019 pair accessors (strength/cooldown/partner).
    unit/systems/ecosystem_engine_pair_accessors_test.cpp
    # Vorago Phase 10 (specs/vorago-phase10-voice-engine): VoragoVoice, VoragoEngine,
    # VoragoMacroMatrix + the six dark ContinuousBody materials.
    # This list is ENUMERATED, not globbed - an unregistered TU silently drops out of
    # the build and its cases never run.
    #   vorago_voice_test.cpp           SC-007(voice), SC-017, SC-017a, SC-018a, SC-019a,
    #                                   SC-019b, SC-020a, SC-023(voice), SC-028(voice)
    #   vorago_voice_longrun_test.cpp   SC-018, SC-019, SC-020            (the [long] set)
    #   vorago_engine_test.cpp          SC-004a, SC-006, SC-007(engine), SC-011, SC-012,
    #                                   SC-013a, SC-014, SC-021a, SC-022, SC-023, SC-026,
    #                                   SC-027, SC-028, SC-030, SC-031
    #   vorago_engine_longrun_test.cpp  SC-004b, SC-005, SC-013b, SC-021b (the [long] set)
    #   vorago_macro_test.cpp           SC-008 (eleven macros), SC-009, SC-010, SC-023(matrix),
    #                                   SC-028, FR-067's VoragoMacro_ApplyIsIdempotent
    #   vorago_dark_materials_test.cpp  SC-015, SC-016 (3)(4)
    #   vorago_nonfinite_test.cpp       SC-029 only, + the probe definition
    #   vorago_perf_test.cpp            SC-001a, SC-001b, SC-002 (+ the advanceLifeOnly/L arm),
    #                                   SC-003, VoragoVoice_ClearingPathCost      [.perf]
    unit/systems/vorago_voice_test.cpp
    unit/systems/vorago_voice_longrun_test.cpp
    unit/systems/vorago_engine_test.cpp
    unit/systems/vorago_engine_longrun_test.cpp
    unit/systems/vorago_macro_test.cpp
    unit/systems/vorago_dark_materials_test.cpp
    unit/systems/vorago_nonfinite_test.cpp
    unit/systems/vorago_perf_test.cpp
    # Vorago Phase 10a (specs/vorago-phase10a-ghost-extension): the AtmosphereEngine
    # ghost extension (reverse grains + triggerGrain). ENUMERATED, not globbed -
    # an unregistered TU silently drops out of the build and its cases never run.
    #   atmosphere_ghost_test.cpp          SC-001, SC-002, SC-004 (short arm, never
    #                                      [long]), SC-005, SC-006, SC-007 (a)-(c),
    #                                      SC-008 (a)(c)(d)(e), SC-011, SC-012,
    #                                      FR-049's short twin
    #   atmosphere_ghost_longrun_test.cpp  SC-003, SC-007 (d), SC-004's sweep
    #                                      sibling            (the [long] set)
    #   atmosphere_ghost_nonfinite_test.cpp SC-008 (b) only - the ONE TU that
    #                                      injects NaN/Inf bit patterns, and the
    #                                      only Phase 10a entry in the
    #                                      -fno-fast-math block below
    #   atmosphere_ghost_perf_test.cpp     SC-009 only        [.perf]
    #   vorago_ghost_ext_test.cpp          SC-010 only (the vorago_engine.h side)
    unit/systems/atmosphere_ghost_test.cpp
    unit/systems/atmosphere_ghost_longrun_test.cpp
    unit/systems/atmosphere_ghost_perf_test.cpp
    unit/systems/vorago_ghost_ext_test.cpp
    # Vorago Phase 12 (specs/vorago-phase12-parameters): the DSP side of the full
    # parameter surface (VoragoMacroMatrix base overrides, VoragoVoiceParams /
    # applyVoiceParams, per-tone sub level, re-prepare-proof ghost setters, the
    # seven VoragoVoice forwarders). ENUMERATED, not globbed - an unregistered TU
    # silently drops out of the build and its cases never run.
    #   vorago_param_surface_test.cpp       SC-006, SC-019 (+ its [long] arms and
    #                                       their short twins), SC-022, SC-023 (1),
    #                                       FR-004's forwarder unit case - the
    #                                       only Phase 12 entry in the
    #                                       -fno-fast-math block below
    #   vorago_macro_retune_probe_test.cpp  FR-060 retune probe  [.probe] - prints
    #                                       only, never in CI
    unit/systems/vorago_param_surface_test.cpp
    unit/systems/vorago_macro_retune_probe_test.cpp
    # Vorago Phase 13b (specs/vorago-phase13b-ecosystem-audibility): ecosystem levers.
    # ENUMERATED, not globbed - an unregistered TU silently drops out of the build.
    #   vorago_ecosystem_lever_test.cpp          SC-006..SC-009, SC-010 (a), SC-011, SC-012,
    #                                            SC-013, SC-018, SC-020, SC-021, the
    #                                            LaneSurvey [.probe]; + the ONE definition of
    #                                            detail::VoragoEcosystemLeverProbe
    #   vorago_ecosystem_lever_longrun_test.cpp  SC-010 (b)            (the [long] set)
    #   vorago_lever_bounded_part1..5_test.cpp   the per-(arm, rate) LeverBounded cases, listed
    #                                            at spread positions above (shard balance)
    unit/systems/vorago_ecosystem_lever_test.cpp
    unit/systems/vorago_ecosystem_lever_longrun_test.cpp
    # Block-rate audit T5.42 (BR-223): the dry-pitched rate attribution, per depth.
    unit/systems/vorago_rate_attribution_test.cpp
    # Profundum Phase 1 (specs/profundum-phase1-harmonic-core): ProfundumCore.
    # ENUMERATED, not globbed - an unregistered TU silently drops out of the build.
    #   profundum_core_test.cpp           SC-003 (render), SC-010 (a)(d), SC-012,
    #                                     SC-014 (a)-(c), SC-015, SC-016 (partial
    #                                     count), SC-017 (determinism), SC-018,
    #                                     SC-020 (a)-(c), SC-021 (b)-(e), SC-023,
    #                                     FR-041/E-6, FR-043, FR-061/E-2, E-7, E-11,
    #                                     plan-internal DetuneShadowNoDrift and
    #                                     FirstNoteSeedsPhases
    #   profundum_core_spectral_test.cpp  SC-001, SC-002/004/006/007/019/022 render
    #                                     arms, SC-005, SC-008, SC-009, SC-010 (b),
    #                                     SC-011 (a), SC-017 (rate change)
    #                                     ([long] grids + per-push smoke siblings)
    #                                     + ListeningRenders [.listen] (not a gate)
    #   profundum_core_nonfinite_test.cpp SC-016 (non-finite), SC-020 (d), FR-002 -
    #                                     the ONE Phase 1 entry in the
    #                                     -fno-fast-math block below
    #   profundum_core_perf_test.cpp      SC-013, OQ-3 figures  [.perf]
    # Renames against plan S8.3 (the recipe TU in dsp_processors_tests holds the
    # recipe-vector arms):
    #   SC-004 recipe arm  -> SpectralShapeRecipe_AudibilityGate_BodyEdgeShift
    #                         (recipe TU); render arm keeps
    #                         ProfundumCore_AudibilityGate_BodyEdgeShift
    #   SC-010 (b)         -> ProfundumCore_NoZipperControlSweepsSidebands
    #   SC-019 render arm  -> ProfundumCore_BodyColoursDistinctRendered; the
    #                         recipe arm keeps ProfundumCore_BodyColoursDistinct
    #                         (recipe TU)
    #   [long] cases gain per-push siblings: ...Smoke (SC-001/002/003/004/008/
    #   009/022, DetuneShadowNoDrift); SC-021 (b) keeps MaskNeverSlewedBend
    #   per-push with a MaskNeverSlewedBendLong sibling
    unit/systems/profundum_core_test.cpp
    unit/systems/profundum_core_spectral_test.cpp
    unit/systems/profundum_core_perf_test.cpp
    # Profundum Phase 15 (specs/Profundum-roadmap.md): Stiffness + Phase alignment.
    unit/systems/profundum_core_stiffness_phase_test.cpp
    # Profundum Phase 2 (specs/profundum-phase2-edge-fold): ProfundumCore
    # excitation + the HarmonicFold chain. ENUMERATED, not globbed - an
    # unregistered TU silently drops out of the build and its cases never run.
    #   profundum_core_excitation_test.cpp           SC-002 (EdgeDriveLaw),
    #                                                SC-004 (a), SC-009, SC-013
    #                                                (excitation arms), SC-014,
    #                                                SC-015, SC-017, SC-026
    #                                                (excitation)
    #   profundum_core_excitation_spectral_test.cpp  SC-001, SC-002 (rendered
    #                                                arms), SC-003, SC-011
    #                                                (ExcitationDcFree), SC-012
    #                                                (excitation), SC-020
    #   profundum_edge_fold_chain_test.cpp           SC-005 grid + positive
    #                                                control, core-input arms of
    #                                                SC-010/011/012/013, SC-017
    #                                                (SampleRateChange), SC-019
    #                                                (excitation), SC-022,
    #                                                HelperParity, [.listen]
    #   profundum_core_excitation_nonfinite_test.cpp SC-016 (excitation),
    #                                                ExcitationTableLookupAtCorners
    #                                                - the ONE Phase 2 systems
    #                                                entry in the -fno-fast-math
    #                                                block below
    #   profundum_edge_fold_perf_test.cpp            SC-018  [.perf]
    unit/systems/profundum_core_excitation_test.cpp
    unit/systems/profundum_core_excitation_spectral_test.cpp
    unit/systems/profundum_edge_fold_chain_test.cpp
    unit/systems/profundum_edge_fold_perf_test.cpp
    # Profundum Phase 3 (specs/profundum-phase3-anchor): AnchorOscillator + the
    # core/Fold chain. ENUMERATED, not globbed - an unregistered TU silently
    # drops out of the build and its cases never run.
    #   anchor_oscillator_test.cpp           SC-004, SC-005, SC-006, SC-007
    #                                        (helper), SC-013, SC-014, SC-016,
    #                                        SC-017, SC-026, SC-027; enum
    #                                        static_asserts; MirrorTracksCore
    #   anchor_oscillator_spectral_test.cpp  SC-001, SC-002, SC-008 (a)(b)(c),
    #                                        SC-010, SC-011, SC-012, SC-025
    #   anchor_oscillator_nonfinite_test.cpp SC-015 - the ONE Phase 3 entry in
    #                                        the -fno-fast-math block below
    #   profundum_anchor_chain_test.cpp      SC-003 (all arms), SC-008 (r),
    #                                        SC-009, SC-022, SC-024
    #                                        [anchor-chain]; 60 s cases [long]
    #   anchor_oscillator_perf_test.cpp      SC-018  [.perf]
    unit/systems/anchor_oscillator_test.cpp
    unit/systems/anchor_oscillator_spectral_test.cpp
    unit/systems/profundum_anchor_chain_test.cpp
    unit/systems/anchor_oscillator_perf_test.cpp
    # Profundum Phase 4 (specs/profundum-phase4-drop-note-behaviour) - ENUMERATED, not globbed:
    #   profundum_note_behaviour_test.cpp          SC-009(b)(c), SC-011, SC-012,
    #                                              SC-016, SC-018, SC-023, SC-026 - in dsp_ieee_tests
    #   profundum_note_behaviour_spectral_test.cpp SC-010, SC-013, SC-014, SC-015,
    #                                              SC-021; full grids [long]
    unit/systems/profundum_note_behaviour_spectral_test.cpp
    #   profundum_core_pitch_continuity_test.cpp   SC-028 (2026-10-13 ruling): spectrum preserved across a Drop
    unit/systems/profundum_core_pitch_continuity_test.cpp
    # Profundum Phase 5 (specs/profundum-phase5-shape-character) - ENUMERATED, not globbed:
    #   shape_morph_test.cpp                 SC-003, SC-008/SC-013(a) (Shape), lifecycle
    #   shape_morph_spectral_test.cpp        SC-001, SC-002, SC-004, SC-010/SC-011 (Shape)
    #   bass_character_stage_test.cpp        SC-008, SC-009, SC-013, SC-021, SC-026, SC-027, SC-029
    #   bass_character_spectral_test.cpp     SC-005, SC-006, SC-007, SC-010, SC-011, SC-022, SC-028
    #   bass_character_rlaw_test.cpp         SC-012(a)(b)(c)(d)(f)(g), SC-024; grids [long]
    #   shape_character_chain_test.cpp       SC-012(e), SC-016, SC-018, SC-019, SC-020, SC-025
    #   shape_character_nonfinite_test.cpp   SC-017 - in the -fno-fast-math block below
    #   shape_character_perf_test.cpp        SC-015  [.perf]
    unit/systems/shape_morph_test.cpp
    unit/systems/shape_morph_spectral_test.cpp
    unit/systems/bass_character_stage_test.cpp
    unit/systems/bass_character_spectral_test.cpp
    unit/systems/bass_character_rlaw_test.cpp
    unit/systems/shape_character_chain_test.cpp
    unit/systems/shape_character_perf_test.cpp
    # Profundum Phase 6 (specs/profundum-phase6-mass-dynamics) - ENUMERATED, not globbed:
    #   k_weighting_helper_test.cpp          SC-026 (BS.1770 K-weighting reference)
    #   mass_compressor_test.cpp             SC-007, SC-024(a)(b)(c)(e); compressor arms of SC-012/013/016/018/021
    #   mass_law_test.cpp                    SC-001(a), SC-004, SC-016 law, SC-023 law, SC-025 law
    #   mass_dynamics_test.cpp               SC-012, SC-013, SC-016, SC-018 (MassDynamics)
    #   mass_dynamics_helpers_test.cpp       chain helper self-tests (tasks deviation 5)
    #   mass_chain_test.cpp                  SC-014, SC-015, SC-018, SC-021, FR-035
    #   mass_compressor_chain_test.cpp       SC-006, SC-011 compressor, SC-022, SC-024(d)
    #   mass_law_spectral_test.cpp           SC-001(b)(c), SC-003; grids [long]
    #   mass_law_automation_test.cpp         SC-002, SC-005, SC-011 Mass, SC-023 rendered; grids [long]
    #   mass_dynamics_aliasing_test.cpp      SC-010; grids [long]
    #   mass_dynamics_nonfinite_test.cpp     SC-019 - in the -fno-fast-math block below
    #   mass_dynamics_perf_test.cpp          SC-017  [.perf]
    unit/systems/k_weighting_helper_test.cpp
    unit/systems/mass_compressor_test.cpp
    unit/systems/mass_law_test.cpp
    unit/systems/mass_dynamics_test.cpp
    unit/systems/mass_dynamics_helpers_test.cpp
    unit/systems/mass_chain_test.cpp
    unit/systems/mass_compressor_chain_test.cpp
    unit/systems/mass_law_spectral_test.cpp
    unit/systems/mass_law_automation_test.cpp
    unit/systems/mass_dynamics_aliasing_test.cpp
    unit/systems/mass_dynamics_perf_test.cpp
    # Profundum Phase 7 (specs/profundum-phase7-stereo-field) - ENUMERATED, not globbed:
    #   bass_stereo_field_test.cpp           FR-011, FR-034, FR-053, SC-004(b)(c), SC-005 gates, SC-009(a')(c), SC-011, SC-012,
    #                                        SC-013(c), SC-017, SC-018/019/020/021 law
    #   bass_stereo_field_helpers_test.cpp   helper self-tests, C-12 chain equality
    #   bass_stereo_field_nonfinite_test.cpp SC-014 - in the -fno-fast-math block below
    #   bass_stereo_field_monosum_test.cpp   SC-001, SC-002, SC-020 rendered; shards [long]
    #   bass_stereo_field_spectral_test.cpp  SC-003, SC-005 record, SC-006, SC-010, SC-016; grids [long]
    #   bass_stereo_field_motion_test.cpp    SC-008, SC-009(a); [long]
    #   bass_stereo_field_chain_test.cpp     SC-004(a), SC-007 [long], SC-009(b), SC-018/019 rendered
    #   bass_stereo_field_harvest_test.cpp   S9.1 harvest, hidden
    #   bass_stereo_field_perf_test.cpp      SC-013  [.perf]
    unit/systems/bass_stereo_field_test.cpp
    unit/systems/bass_stereo_field_helpers_test.cpp
    unit/systems/bass_stereo_field_monosum_test.cpp
    unit/systems/bass_stereo_field_spectral_test.cpp
    unit/systems/bass_stereo_field_motion_test.cpp
    unit/systems/bass_stereo_field_chain_test.cpp
    unit/systems/bass_stereo_field_harvest_test.cpp
    unit/systems/bass_stereo_field_perf_test.cpp
    # Profundum Phase 8 (specs/profundum-phase8-bass-morph) - ENUMERATED, not globbed:
    #   morph_state_test.cpp              FR-001 - FR-007, SC-007(a)(b), SC-019(a)(c)
    #   bass_morph_engine_test.cpp        SC-001 - SC-003, SC-004(c)(d) engine, SC-005 engine, SC-006(a), SC-007(c)(d),
    #                                     SC-011, SC-013, SC-014, SC-019(b), SC-020 - SC-022, SC-024 engine
    #   bass_morph_nonfinite_test.cpp     SC-012 - in the -fno-fast-math block below
    #   bass_morph_helpers_test.cpp       fixture self-tests
    #   bass_morph_probe_test.cpp         C-9 / R-2 probes, hidden
    #   bass_morph_chain_test.cpp         SC-005/006 rendered [long], SC-009, SC-010, SC-015, SC-023, SC-024 render, FR-039
    #   bass_morph_click_test.cpp         SC-004(a)(b)(d) [long]
    #   bass_morph_trajectory_test.cpp    SC-008 [long]
    #   bass_morph_monosum_test.cpp       SC-016 [long]
    #   bass_morph_aliasing_test.cpp      SC-017 [long]
    #   bass_morph_perf_test.cpp          SC-018, FR-083 record [.perf]
    unit/systems/morph_state_test.cpp
    unit/systems/bass_morph_engine_test.cpp
    unit/systems/bass_morph_helpers_test.cpp
    unit/systems/bass_morph_probe_test.cpp
    unit/systems/bass_morph_chain_test.cpp
    unit/systems/bass_morph_click_test.cpp
    unit/systems/bass_morph_trajectory_test.cpp
    unit/systems/bass_morph_monosum_test.cpp
    unit/systems/bass_morph_aliasing_test.cpp
    unit/systems/bass_morph_perf_test.cpp
    # Profundum Phase 9 (specs/profundum-phase9-voice-engine) - ENUMERATED, not globbed:
    #   profundum_voice_engine_helpers_test.cpp  fixture self-tests, observer defaults
    #   profundum_motion_test.cpp                FR-040 - FR-049, SC-026 unit
    #   profundum_macro_matrix_test.cpp          FR-050 - FR-056, SC-008 unit
    #   profundum_voice_test.cpp                 SC-019, SC-020, SC-033, SC-034, FR-010 / FR-015 - in dsp_ieee_tests
    #   profundum_engine_test.cpp                SC-008, SC-011, SC-012, SC-022, SC-024, SC-026 - SC-029, SC-031, SC-032,
    #                                            SC-036 - in dsp_ieee_tests
    #   profundum_engine_nonfinite_test.cpp      SC-023 - in the -fno-fast-math block below
    #   profundum_engine_click_test.cpp          SC-005, SC-006, SC-025 [long]
    #   profundum_engine_audibility_test.cpp     SC-007, SC-009, SC-010 [long]
    #   profundum_engine_chain_test.cpp          SC-015/016 [long], SC-017, SC-018
    #   profundum_engine_aliasing_test.cpp       SC-021 [long]
    #   profundum_engine_soak_test.cpp           SC-013/014 [long]
    #   profundum_engine_probe_test.cpp          P-1 - P-4, H-13, harvests, listening renders - hidden
    #   profundum_engine_perf_test.cpp           SC-001 - SC-004 [.perf]
    #   mass_dynamics_oversampling_test.cpp      FR-082 opt-in
    #   profundum_engine_display_test.cpp        Phase 12 SC-022 accessor neutrality
    unit/systems/profundum_voice_engine_helpers_test.cpp
    unit/systems/profundum_motion_test.cpp
    unit/systems/profundum_macro_matrix_test.cpp
    unit/systems/profundum_engine_click_test.cpp
    unit/systems/profundum_engine_audibility_test.cpp
    unit/systems/profundum_engine_chain_test.cpp
    unit/systems/profundum_engine_aliasing_test.cpp
    unit/systems/profundum_engine_soak_test.cpp
    unit/systems/profundum_engine_probe_test.cpp
    unit/systems/profundum_engine_perf_test.cpp
    unit/systems/mass_dynamics_oversampling_test.cpp
    unit/systems/profundum_engine_display_test.cpp
    # Profundum Phase 14 (specs/profundum-phase14-morph-modulation) - ENUMERATED, not globbed:
    #   profundum_morph_modulator_test.cpp   SC-001 (a), SC-002, SC-003 (a)(b)(c)(e) + modulator half of (d); FR-006, FR-007
    #   profundum_engine_morphmod_test.cpp   SC-001 (b), SC-003 (d), SC-004, SC-005, SC-006, SC-010, SC-011,
    #                                        SC-012 (b)(c)(c'), SC-013 (e)(h), SC-019 engine
    unit/systems/profundum_morph_modulator_test.cpp
    unit/systems/profundum_engine_morphmod_test.cpp
)

target_link_libraries(dsp_systems_tests
    PRIVATE
        KrateDSP
        Catch2::Catch2
        test_helpers
        # Profundum Phase 3 SC-003 ISA arm: hwy::SetSupportedTargetsForTest pins the bank's
        # dispatch to each supported target in turn (profundum_anchor_chain_test.cpp).
        hwy
)

target_compile_features(dsp_systems_tests PRIVATE cxx_std_20)

# Layer 4 (effects)
add_executable(dsp_effects_tests
    # Shared Catch2 main + FTZ/DAZ setup (see dsp_test_main.cpp)
    dsp_test_main.cpp
    # Layer 4: Effects
    unit/effects/tape_delay_test.cpp
    unit/effects/tape_delay_params_diagnostic_test.cpp
    unit/effects/tape_delay_reset_test.cpp   # block-rate T6.21: prepare / reset equal fresh (RULE-1210)
    unit/effects/bbd_delay_test.cpp
    unit/effects/iterum_engine_partition_test.cpp
    unit/effects/digital_delay_test.cpp
    unit/effects/digital_delay_reset_test.cpp   # block-rate T6.4: reset equals fresh (BR-161)
    unit/effects/digital_width_processing_test.cpp
    unit/effects/digital_delay_age0_ramping_test.cpp
    unit/effects/ping_pong_delay_test.cpp
    unit/effects/multi_tap_delay_test.cpp
    unit/effects/multi_tap_morph_test.cpp
    unit/effects/multi_tap_morph_partition_test.cpp
    unit/effects/shimmer_delay_test.cpp
    unit/effects/shimmer_delay_partition_test.cpp
    unit/effects/shimmer_delay_rate_test.cpp
    unit/effects/reverse_delay_test.cpp
    unit/effects/freeze_mode_test.cpp
    unit/effects/ducking_delay_test.cpp
    unit/effects/spectral_delay_test.cpp
    unit/effects/granular_delay_test.cpp
    unit/effects/granular_delay_tempo_sync_test.cpp
    unit/effects/granular_delay_dry_signal_test.cpp
    unit/effects/test_pattern_freeze_mode.cpp
    unit/effects/reverb_test.cpp
    unit/effects/reverb_partition_test.cpp
    unit/effects/fdn_reverb_test.cpp
    unit/effects/aether_reverb_test.cpp
    unit/effects/aether_reverb_matrix_test.cpp
    unit/effects/aether_reverb_spectral_test.cpp
    unit/effects/aether_reverb_perf_test.cpp
    # Vorago Phase 9 (specs/vorago-phase9-cavern-space)
    unit/effects/cavern_verb_test.cpp
    unit/effects/cavern_verb_freeze_test.cpp
    unit/effects/cavern_verb_soak_test.cpp
    unit/effects/cavern_verb_perf_test.cpp
    unit/effects/aether_reverb_damper_offset_test.cpp
    # Vorago Phase 10 (specs/vorago-phase10-voice-engine): the composed
    # engine -> CavernVerb -> processOutputStage chain. It lives HERE, not in
    # dsp_systems_tests, so it compiles under this target's KRATE_DSP_AETHER_TEST_HOOKS
    # consistently with every other TU in this executable (FR-084a / OQ3).
    unit/effects/vorago_composed_chain_test.cpp
)

target_link_libraries(dsp_effects_tests
    PRIVATE
        KrateDSP
        Catch2::Catch2
        test_helpers
)

# Seraphis Phase 6: compiles AetherReverb's FR-083 fault-injection hook
# (injectNonFiniteStateForTest). Target-wide, NOT per-source: the hook changes
# the class definition, so every TU linked into this executable must see the
# same one or it is an ODR violation. KrateDSP itself never compiles
# aether_reverb.h (header-only, no .cpp), and dsp_lint_stub is a separate
# EXCLUDE_FROM_ALL object library, so no other image sees a differently-defined
# AetherReverb. The shipping build never defines this.
target_compile_definitions(dsp_effects_tests PRIVATE KRATE_DSP_AETHER_TEST_HOOKS)

target_compile_features(dsp_effects_tests PRIVATE cxx_std_20)

# IEEE-only TUs (2026-10-25). Two kinds: the fault-injection TUs, which poison DSP state with NaN / Inf bit patterns
# and assert on the result, and the bit-exactness TUs at the end of the list, which assert that two separately
# compiled computations agree bit for bit (MonoHandler against its frozen pre-Phase-4 copy, DropPhaseLock's
# pass-through, SpectralShapeRecipe's equality at the neutral point; the Profundum engine, voice and note-behaviour
# TUs, which compare the engine's taps with the test's own recomputation and harvested references). Under the macOS
# SDK's -ffast-math, clang reassociates each inlined call site on its own ((s - 69) / 12 became s * (1/12) - 5.75: A4
# read 440.00007 Hz in one copy and 440 in the other; VoiceEngine_MassSplit's receivers missed MassLaw::evaluate in
# 410 of 2250 intervals, VoiceEngine_AnchorJoin's POLY sum missed the re-sum in 956 samples), so those claims hold
# only under IEEE, where Windows and Linux already check them.
# Both kinds need IEEE semantics in EVERY function they run, not only in their own bodies. In a mixed binary
# that is not guaranteed: an inline header function (EnvelopeFollower::processSample, DCBlocker::process, ...) that
# is not inlined into the -fno-fast-math TU is a COMDAT symbol, and the linker keeps ONE copy for the whole image -
# from whichever TU came first, usually a -ffast-math one. Apple clang on the macOS arm64 runner then folded the NaN
# out of that copy (FeedbackEcology_NonFinite (c2) red, 2026-10-25). Here every TU is -fno-fast-math, so every copy
# is IEEE. The per-source entries in the -fno-fast-math block below stay (they keep these files out of the PCH).
# The target defines the union of the three source executables' target-wide macros; KRATE_DSP_AETHER_TEST_HOOKS is
# target-wide for the same ODR reason as in dsp_effects_tests (aether_reverb_nonfinite_test.cpp needs it).
add_executable(dsp_ieee_tests
    # Shared Catch2 main + FTZ/DAZ setup (see dsp_test_main.cpp)
    dsp_test_main.cpp
    # The image's one owner of the operator new/delete replacements (allocation_detector.h)
    dsp_ieee_alloc_overrides.cpp
    unit/systems/atmosphere_engine_nonfinite_test.cpp
    unit/systems/atmosphere_ghost_nonfinite_test.cpp
    unit/effects/aether_reverb_nonfinite_test.cpp
    unit/systems/seraphis_nonfinite_test.cpp
    unit/systems/noise_organism_nonfinite_test.cpp
    unit/systems/resonance_drift_network_nonfinite_test.cpp
    unit/processors/spectral_smear_nonfinite_test.cpp
    unit/systems/feedback_ecology_nonfinite_test.cpp
    unit/systems/subharmonic_engine_nonfinite_test.cpp
    unit/systems/bloom_engine_nonfinite_test.cpp
    unit/systems/ecosystem_engine_nonfinite_test.cpp
    unit/systems/profundum_core_nonfinite_test.cpp
    unit/processors/harmonic_fold_nonfinite_test.cpp
    unit/systems/profundum_core_excitation_nonfinite_test.cpp
    unit/systems/anchor_oscillator_nonfinite_test.cpp
    unit/processors/drop_note_behaviour_nonfinite_test.cpp
    unit/processors/rectifier_nonfinite_test.cpp
    unit/systems/shape_character_nonfinite_test.cpp
    unit/processors/transient_shaper_nonfinite_test.cpp
    unit/systems/mass_dynamics_nonfinite_test.cpp
    unit/systems/bass_stereo_field_nonfinite_test.cpp
    unit/systems/bass_morph_nonfinite_test.cpp
    unit/systems/profundum_engine_nonfinite_test.cpp
    # Profundum Phase 14: the morph-modulation NaN-injection arms (FR-006, FR-001 sanitising)
    unit/systems/profundum_morph_mod_nonfinite_test.cpp
    # Disrumpo audit T2.17 (D-013, D-162): one NaN/Inf sample must not latch the state
    unit/primitives/dc_blocker_nonfinite_test.cpp
    unit/processors/envelope_follower_nonfinite_test.cpp
    # Disrumpo audit T4.14 (D-166): fastTanh returns the incoming NaN, not a NaN constant
    unit/core/fast_math_nonfinite_test.cpp
    # Disrumpo audit T4.15 (D-167): Asymmetric::diode maps -Inf to its -2 limit, not NaN
    unit/core/sigmoid_nonfinite_test.cpp
    # Disrumpo audit T5.09: BiquadCascade block / pair paths and the stereo IIR oversampler, bit for bit
    unit/primitives/biquad_cascade_block_test.cpp
    # Ruinae audit T2.1 (R-170..R-174): setters across layers ignore NaN/Inf arguments
    unit/systems/nonfinite_setters_test.cpp
    # Iterum Freeze P11: the PitchSync splice search without per-sample division, against its frozen copy, bit for bit
    unit/core/ring_splice_search_test.cpp
    # Innexus M6 SC-008: HarmonicOscillatorBank::applyPanOffsets' cache against the frozen loop, bit for bit
    unit/processors/harmonic_oscillator_bank_pan_cache_test.cpp
    # FeedbackEcology SC-004 (a): CrossfadingDelayLine's cached live tap against its frozen copy, bit for bit
    unit/primitives/crossfading_delay_line_tap_cache_test.cpp
    # bit-exactness TUs (moved from dsp_processors_tests)
    unit/processors/spectral_shape_recipe_test.cpp
    unit/processors/drop_phase_lock_test.cpp
    unit/processors/mono_handler_glide_test.cpp
    # Disrumpo audit T4.16 (D-084): AllpassSaturator against its frozen pre-T4.16 copy, bit for bit. Under the
    # macOS repro's -ffast-math the two copies are reassociated apart (AllpassChain, 44.1 kHz: 84869 of 88200 samples,
    # max |diff| 1.03e-3); the TU's NaN / Inf injection arms (FR-026) are IEEE-only claims too.
    unit/processors/allpass_saturator_tests.cpp
    # Vorago FR-011 / B-2 (VoragoVoice_SpectralTargetIsNeutral): the test's exp2 law supplied as a target against the
    # cloud's untargeted render, bit for bit. Under the macOS repro's -ffast-math the two are reassociated apart
    # (red at richness 0.6346, tilt -12 dB/oct; green with -fno-associative-math added). The voice's other cases stay
    # in dsp_systems_tests (vorago_voice_test.cpp, fast-math); vorago_voice_test_helpers.h is shared by both.
    unit/systems/vorago_voice_spectral_target_neutral_test.cpp
    # Profundum bit-exactness TUs (moved from dsp_systems_tests)
    unit/systems/profundum_note_behaviour_test.cpp
    unit/systems/profundum_voice_test.cpp
    unit/systems/profundum_engine_test.cpp
    # Ruinae audit T3.5 (R-106, R-015): tempo-derived step lengths round; the same TU runs fast-math in
    # dsp_processors_tests
    unit/processors/step_duration_rounding_test.cpp
)

target_link_libraries(dsp_ieee_tests
    PRIVATE
        KrateDSP
        Catch2::Catch2
        test_helpers
        hwy
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(dsp_ieee_tests PRIVATE -fno-fast-math -fno-finite-math-only -ffp-contract=off)
endif()
target_compile_definitions(dsp_ieee_tests
    PRIVATE
        KRATE_DSP_AETHER_TEST_HOOKS
        KRATE_DSP_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        VORAGO_P1_HARNESS_DIR="${CMAKE_BINARY_DIR}/vorago_p1/")

target_compile_features(dsp_ieee_tests PRIVATE cxx_std_20)

# MSVC builds this target /fp:fast. These TUs compare an optimised path against a frozen copy of the original; that is
# an IEEE claim: under /fp:fast MSVC reassociated ring_splice_search_test.cpp's frozen energy sum (one ulp off at a
# periodic input, score 0.99999999999999933 vs 1).
# They build /fp:precise as their own object library, swapped in for them in the target's sources (the list above stays
# the one place they are named, which tools/lint-nonfinite-symbols.js and tools/tsan-scope.js read). A per-source
# /fp:precise on top of the target's /fp:fast made cl print D9025 under Ninja, which the CI warning check fails on and
# /wd cannot silence; a target's own /fp:precise replaces the SDK's /fp:fast there instead (root CMakeLists.txt,
# krate_msvc_drop_overridden_flags). Under the Visual Studio generator the last /fp wins, as before.
if(MSVC)
    set(_ieee_fp_precise
        unit/core/ring_splice_search_test.cpp
        unit/processors/allpass_saturator_tests.cpp
        unit/processors/harmonic_oscillator_bank_pan_cache_test.cpp
        unit/primitives/crossfading_delay_line_tap_cache_test.cpp)
    add_library(dsp_ieee_tests_fp_precise OBJECT ${_ieee_fp_precise})
    target_link_libraries(dsp_ieee_tests_fp_precise PRIVATE KrateDSP Catch2::Catch2 test_helpers hwy)
    target_compile_definitions(dsp_ieee_tests_fp_precise PRIVATE $<TARGET_PROPERTY:dsp_ieee_tests,COMPILE_DEFINITIONS>)
    target_compile_features(dsp_ieee_tests_fp_precise PRIVATE cxx_std_20)
    target_compile_options(dsp_ieee_tests_fp_precise PRIVATE /fp:precise)
    get_target_property(_ieee_sources dsp_ieee_tests SOURCES)
    list(REMOVE_ITEM _ieee_sources ${_ieee_fp_precise})
    list(APPEND _ieee_sources $<TARGET_OBJECTS:dsp_ieee_tests_fp_precise>)
    set_property(TARGET dsp_ieee_tests PROPERTY SOURCES "${_ieee_sources}")
endif()


# ==============================================================================
# Fixture location (must not depend on the launch working directory)
# ==============================================================================
# A few tests read/write committed golden fixtures under dsp/tests/ (the
# ArpeggiatorCore SC-002 baselines and the HarmonizerEngine phase-vocoder
# golden). They used to build those paths relative to the process working
# directory, so the fstream only opened when the executable happened to be
# launched from the repo root: under `ctest` (cwd = the build tree) or from any
# other directory the open failed silently and the test reported an EMPTY
# fixture — a "0 >= 1000" failure that looks like a DSP regression but is not.
# Hand the tests the absolute source path instead, matching the
# <PLUGIN>_FIXTURES_DIR convention already used by the plugin test targets
# (e.g. plugins/gradus/tests/CMakeLists.txt:135).
target_compile_definitions(dsp_processors_tests
    PRIVATE KRATE_DSP_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(dsp_systems_tests
    PRIVATE KRATE_DSP_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# Vorago Phase 1 FR-081: the [.harness] trajectory writer resolves its output
# directory from this macro, so CSVs land in the build tree regardless of the
# launch working directory (same rationale as KRATE_DSP_TESTS_DIR above).
target_compile_definitions(dsp_processors_tests
    PRIVATE VORAGO_P1_HARNESS_DIR="${CMAKE_BINARY_DIR}/vorago_p1/")


# ==============================================================================
# Disable -ffast-math for files that require IEEE 754 compliant NaN handling
# ==============================================================================
# The VST3 SDK enables -ffast-math globally (see SMTG_PlatformToolset.cmake)
# which causes isnan() and __builtin_isnan() to be optimized out.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(
        unit/test_dsp_utils.cpp
        unit/core/db_utils_test.cpp
        unit/core/math_constants_test.cpp
        unit/core/window_functions_test.cpp
        unit/core/note_value_test.cpp
        unit/core/note_value_mapping_test.cpp
        unit/core/block_context_test.cpp
        # Denormal flush behaviour is only observable under IEEE semantics:
        # -ffast-math implies -ffinite-math-only and can enable FTZ itself,
        # which would make the "denormal survives" baseline unobservable.
        unit/core/scoped_denormal_mode_test.cpp
        unit/core/fast_math_test.cpp
        unit/core/interpolation_test.cpp
        unit/core/pitch_utils_test.cpp
        unit/core/scale_harmonizer_test.cpp
        unit/core/grain_envelope_test.cpp
        unit/core/crossfade_utils_test.cpp
        unit/core/sigmoid_test.cpp
        unit/core/chebyshev_test.cpp
        unit/core/test_wavefold_math.cpp
        unit/core/pattern_freeze_types_test.cpp
        unit/core/test_euclidean_pattern.cpp
        unit/core/spectral_simd_test.cpp
        unit/core/filter_design_test.cpp
        unit/core/filter_tables_test.cpp
        unit/core/midi_utils_tests.cpp
        unit/core/modulation_types_test.cpp
        unit/core/modulation_curves_test.cpp
        unit/core/polyblep_test.cpp
        unit/core/phase_utils_test.cpp
        unit/core/wavetable_data_test.cpp
        unit/core/curve_table_test.cpp
        unit/core/transport_sync_test.cpp
        unit/core/chord_generator_test.cpp
        unit/core/hungarian_algorithm_test.cpp
        unit/core/xorshift32_test.cpp
        unit/primitives/envelope_utils_test.cpp
        unit/primitives/adsr_envelope_test.cpp
        unit/primitives/smoother_test.cpp
        unit/primitives/dc_blocker_test.cpp
        unit/primitives/oversampler_test.cpp
        unit/primitives/delay_line_test.cpp
        unit/primitives/lfo_test.cpp
        unit/primitives/biquad_test.cpp
        unit/primitives/fft_test.cpp
        unit/primitives/spectral_buffer_test.cpp
        unit/primitives/spectral_utils_tests.cpp
        unit/primitives/stft_test.cpp
        unit/primitives/bit_crusher_test.cpp
        unit/primitives/bit_crusher_symmetric_quantization_test.cpp
        unit/primitives/bit_crusher_rng_bias_test.cpp
        unit/primitives/sample_rate_reducer_test.cpp
        unit/primitives/reverse_buffer_test.cpp
        unit/primitives/grain_pool_test.cpp
        unit/primitives/waveshaper_test.cpp
        unit/primitives/hard_clip_adaa_test.cpp
        unit/primitives/tanh_adaa_test.cpp
        unit/primitives/wavefolder_test.cpp
        unit/primitives/chebyshev_shaper_test.cpp
        unit/primitives/pitch_detector_test.cpp
        unit/primitives/pitch_tracker_test.cpp
        unit/primitives/test_rolling_capture_buffer.cpp
        unit/primitives/test_slice_pool.cpp
        unit/primitives/one_pole_test.cpp
        unit/primitives/svf_test.cpp
        unit/primitives/sample_rate_converter_test.cpp
        unit/primitives/allpass_1pole_test.cpp
        unit/primitives/comb_filter_test.cpp
        unit/primitives/ladder_filter_test.cpp
        unit/primitives/two_pole_lp_test.cpp
        unit/primitives/hilbert_transform_test.cpp
        unit/primitives/sequencer_core_tests.cpp
        unit/primitives/chaos_waveshaper_test.cpp
        unit/primitives/hard_clip_polyblamp_test.cpp
        unit/primitives/stochastic_shaper_test.cpp
        unit/primitives/ring_saturation_test.cpp
        unit/primitives/bitwise_mangler_test.cpp
        unit/primitives/sweep_position_buffer_test.cpp
        unit/primitives/spectrum_fifo_test.cpp
        unit/primitives/polyblep_oscillator_test.cpp
        unit/primitives/wavetable_generator_test.cpp
        unit/primitives/wavetable_oscillator_test.cpp
        unit/primitives/minblep_table_test.cpp
        unit/primitives/pink_noise_filter_test.cpp
        unit/primitives/noise_oscillator_test.cpp
        unit/primitives/spectral_transient_detector_test.cpp
        unit/processors/multimode_filter_test.cpp
        unit/processors/saturation_processor_test.cpp
        unit/processors/envelope_follower_test.cpp
        unit/processors/dynamics_processor_test.cpp
        unit/processors/ducking_processor_test.cpp
        unit/processors/noise_generator_test.cpp
        unit/processors/midside_processor_test.cpp
        unit/processors/diffusion_network_test.cpp
        # T5.72: the same FP mode as diffusion_network_test.cpp, whose DiffusionNetwork::process the linker
        # may keep; clause 2 compares it with this TU's transcription through an allpass-interpolated delay.
        unit/processors/diffusion_network_zeromod_test.cpp
        unit/processors/pitch_shift_processor_test.cpp
        unit/processors/phase_locking_test.cpp
        unit/processors/phase_reset_test.cpp
        unit/processors/reverse_feedback_processor_test.cpp
        unit/processors/grain_scheduler_test.cpp
        unit/processors/grain_processor_test.cpp
        unit/processors/tube_stage_test.cpp
        unit/processors/diode_clipper_test.cpp
        unit/processors/wavefolder_processor_test.cpp
        unit/processors/tape_saturator_test.cpp
        unit/processors/fuzz_processor_test.cpp
        unit/processors/bitcrusher_processor_test.cpp
        unit/processors/test_pattern_scheduler.cpp
        unit/processors/crossover_filter_test.cpp
        unit/processors/formant_filter_test.cpp
        unit/processors/envelope_filter_test.cpp
        unit/processors/phaser_test.cpp
        unit/processors/chorus_test.cpp
        unit/processors/flanger_test.cpp
        unit/processors/spectral_morph_filter_test.cpp
        unit/processors/spectral_gate_test.cpp
        unit/systems/delay_engine_test.cpp
        unit/systems/feedback_network_test.cpp
        unit/systems/modulation_matrix_test.cpp
        unit/systems/character_processor_test.cpp
        unit/systems/stereo_field_test.cpp
        unit/systems/tap_manager_test.cpp
        unit/systems/flexible_feedback_network_test.cpp
        unit/systems/granular_engine_test.cpp
        unit/systems/feedback_network_dc_blocking_test.cpp
        unit/systems/character_processor_digital_ramping_test.cpp
        unit/systems/character_processor_bbd_stereo_test.cpp
        unit/systems/amp_channel_test.cpp
        unit/systems/tape_machine_test.cpp
        unit/systems/fuzz_pedal_test.cpp
        unit/systems/distortion_rack_tests.cpp
        unit/systems/filter_feedback_matrix_tests.cpp
        unit/systems/filter_step_sequencer_tests.cpp
        unit/systems/vowel_sequencer_tests.cpp
        unit/systems/granular_filter_test.cpp
        unit/systems/timevar_comb_bank_tests.cpp
        unit/systems/modulation_engine_test.cpp
        unit/systems/modulation_engine_perf_test.cpp
        unit/systems/unison_engine_test.cpp
        unit/systems/fm_voice_test.cpp
        unit/systems/vector_mixer_tests.cpp
        unit/systems/voice_allocator_test.cpp
        unit/systems/synth_voice_test.cpp
        unit/systems/poly_synth_engine_test.cpp
        unit/systems/selectable_oscillator_test.cpp
        unit/systems/voice_mod_router_test.cpp
        unit/systems/ext_modulation_test.cpp
        unit/systems/harmonizer_engine_test.cpp
        unit/systems/sympathetic_resonance_test.cpp
        unit/effects/tape_delay_test.cpp
        unit/effects/tape_delay_params_diagnostic_test.cpp
        unit/effects/bbd_delay_test.cpp
        unit/effects/digital_delay_test.cpp
        unit/effects/digital_width_processing_test.cpp
        unit/effects/digital_delay_age0_ramping_test.cpp
        unit/effects/ping_pong_delay_test.cpp
        unit/effects/multi_tap_delay_test.cpp
        unit/effects/multi_tap_morph_test.cpp
        unit/effects/shimmer_delay_test.cpp
        unit/effects/reverse_delay_test.cpp
        unit/effects/freeze_mode_test.cpp
        unit/effects/ducking_delay_test.cpp
        unit/effects/spectral_delay_test.cpp
        unit/effects/granular_delay_test.cpp
        unit/effects/granular_delay_tempo_sync_test.cpp
        unit/effects/granular_delay_dry_signal_test.cpp
        unit/effects/test_pattern_freeze_mode.cpp
        unit/effects/reverb_test.cpp
        unit/effects/fdn_reverb_test.cpp
        ${CMAKE_SOURCE_DIR}/tests/test_helpers/spectral_analysis_test.cpp
        unit/test_helpers/statistical_utils_tests.cpp
        unit/test_helpers/artifact_detection_tests.cpp
        unit/test_helpers/signal_metrics_tests.cpp
        unit/test_helpers/parameter_sweep_tests.cpp
        unit/test_helpers/lpc_detection_tests.cpp
        unit/test_helpers/spectral_anomaly_tests.cpp
        unit/test_helpers/golden_reference_tests.cpp
        unit/test_helpers/artifact_detection_integration_tests.cpp
        unit/processors/spectral_gate_test.cpp
        unit/processors/spectral_tilt_test.cpp
        unit/processors/resonator_bank_test.cpp
        unit/processors/karplus_strong_test.cpp
        unit/processors/waveguide_resonator_test.cpp
        unit/processors/modal_resonator_test.cpp
        unit/processors/stochastic_filter_test.cpp
        unit/processors/self_oscillating_filter_tests.cpp
        unit/processors/sample_hold_filter_test.cpp
        unit/processors/sidechain_filter_test.cpp
        unit/processors/transient_filter_test.cpp
        unit/processors/pitch_tracking_filter_test.cpp
        unit/processors/note_selective_filter_test.cpp
        unit/processors/audio_rate_filter_fm_test.cpp
        unit/processors/frequency_shifter_test.cpp
        unit/processors/multistage_env_filter_tests.cpp
        unit/processors/spectral_distortion_test.cpp
        unit/processors/formant_distortion_test.cpp
        unit/processors/temporal_distortion_test.cpp
        unit/processors/allpass_saturator_tests.cpp
        unit/processors/feedback_distortion_test.cpp
        unit/processors/aliasing_effect_test.cpp
        unit/processors/granular_distortion_test.cpp
        unit/processors/fractal_distortion_test.cpp
        unit/processors/random_source_test.cpp
        unit/processors/chaos_mod_source_test.cpp
        unit/processors/transient_detector_test.cpp
        unit/processors/sample_hold_source_test.cpp
        unit/processors/pitch_follower_source_test.cpp
        unit/processors/sync_oscillator_test.cpp
        unit/processors/sub_oscillator_test.cpp
        unit/processors/fm_operator_test.cpp
        unit/processors/phase_distortion_oscillator_test.cpp
        unit/processors/additive_oscillator_test.cpp
        unit/processors/chaos_oscillator_test.cpp
        unit/processors/formant_oscillator_test.cpp
        unit/processors/particle_oscillator_test.cpp
        unit/processors/rungler_test.cpp
        unit/processors/spectral_freeze_oscillator_test.cpp
        unit/processors/multi_stage_envelope_test.cpp
        unit/processors/mono_handler_test.cpp
        unit/processors/note_processor_test.cpp
        unit/processors/trance_gate_test.cpp
        # arpeggiator_core_test.cpp split into spec-area siblings (D1)
        unit/processors/arpeggiator_core_core_test.cpp
        unit/processors/arpeggiator_core_lanes_test.cpp
        unit/processors/arpeggiator_core_baseline_test.cpp
        unit/processors/arpeggiator_core_perstepmods_test.cpp
        unit/processors/arpeggiator_core_ratcheting_test.cpp
        unit/processors/arpeggiator_core_euclidean_test.cpp
        unit/processors/arpeggiator_core_conditional_test.cpp
        unit/processors/arpeggiator_core_spicehuman_test.cpp
        unit/processors/arpeggiator_core_dawloop_test.cpp
        unit/processors/arpeggiator_core_scalechord_test.cpp
        unit/processors/arpeggiator_core_curve_race_test.cpp
        unit/processors/ring_modulator_test.cpp
        unit/processors/harmonic_types_tests.cpp
        unit/processors/dual_stft_tests.cpp
        unit/processors/partial_tracker_tests.cpp
        unit/processors/harmonic_oscillator_bank_tests.cpp
        unit/processors/residual_types_tests.cpp
        unit/processors/residual_analyzer_tests.cpp
        unit/processors/residual_synthesizer_tests.cpp
        unit/processors/spectral_coring_estimator_tests.cpp
        unit/processors/subharmonic_validator_tests.cpp
        unit/processors/harmonic_frame_utils_tests.cpp
        unit/processors/harmonic_snapshot_tests.cpp
        unit/processors/test_harmonic_oscillator_bank_stereo.cpp
        unit/processors/multi_pitch_detector_tests.cpp
        unit/processors/multi_source_sieve_tests.cpp
        unit/processors/partial_tracker_polyphonic_tests.cpp
        unit/processors/test_modal_resonator_bank.cpp
        unit/processors/test_modal_bank_stretch.cpp
        unit/processors/impact_exciter_test.cpp
        unit/processors/waveguide_string_test.cpp
        unit/processors/bow_exciter_test.cpp
        unit/processors/bow_exciter_oversampling_test.cpp
        unit/processors/modal_resonator_bank_bow_test.cpp
        unit/processors/waveguide_string_dc_blocker_test.cpp
        unit/processors/bow_waveguide_coupling_test.cpp
        unit/processors/body_resonance_tests.cpp
        unit/processors/test_modal_bank_frequency.cpp
        # Seraphis Phase 4: T014 injects NaN/Inf via bit patterns in this TU
        # (SC-013). Only this one of the five Phase 4 TUs does so - the other
        # four must NOT be listed here.
        unit/systems/continuous_body_test.cpp
        # Seraphis Phase 5: SC-014's clauses (a)-(c) inject NaN/Inf via bit patterns
        # in this TU and need the FP semantics preserved to assert on them.
        # ONLY this one of the four Phase 5 TUs is listed. The other three must NOT
        # be, and for atmosphere_engine_test.cpp that is DELIBERATE AND LOAD-BEARING,
        # not an omission: SC-014's fourth clause
        # (AtmosphereEngine_NonFiniteGuardSurvivesFastMath) and SC-012's sub-case 6
        # live there precisely so the ITERUM_NOINLINE guard and the
        # ordered-comparison clamp are proved under the /fp:fast + -ffast-math
        # settings the header actually ships in. Adding it here would silently
        # disable the only check that has teeth. The perf TU must stay out too:
        # -fno-fast-math would change the figures the baselines are pinned to.
        unit/systems/atmosphere_engine_nonfinite_test.cpp
        # Vorago Phase 10a: SC-008 (b) injects NaN/Inf via bit patterns in this TU.
        # ONLY this one of the five Phase 10a TUs is listed - the perf TU in
        # particular must stay out, or -fno-fast-math would move the figures it
        # measures. Listed here, beside the Phase 5 AtmosphereEngine entry above,
        # because it is the same component's non-finite TU. atmosphere_ghost_test.cpp
        # stays out DELIBERATELY: SC-004's detection-only NaN/Inf check lives there
        # on the fast-math path and uses the bit-pattern predicate
        # VoragoGhostFix::isNonFiniteBits, so the ITERUM_NOINLINE isFinite guards are
        # proved in the FP mode the header actually ships in.
        unit/systems/atmosphere_ghost_nonfinite_test.cpp
        # Seraphis Phase 6: SC-014 injects NaN/Inf via bit patterns in this TU and
        # needs IEEE semantics to assert on them. ONLY this one of the five Phase 6
        # TUs is listed; the other four must NOT be. For aether_reverb_test.cpp and
        # aether_reverb_spectral_test.cpp that is DELIBERATE AND LOAD-BEARING, not
        # an omission: SC-012's non-finite clause, FR-082's input guard and SC-015
        # live there precisely so the ITERUM_NOINLINE guards are proved in the
        # /fp:fast + -ffast-math mode the header actually ships in. The perf TU
        # must stay out too: -fno-fast-math would change the figures its baselines
        # are pinned to.
        unit/effects/aether_reverb_nonfinite_test.cpp
        # Seraphis Phase 7: SC-018 injects NaN/Inf via bit patterns in this TU and
        # needs IEEE semantics to assert on them. ONLY this one of the five Phase 7
        # TUs is listed; the other four must NOT be. seraphis_voice_test.cpp,
        # seraphis_engine_test.cpp and seraphis_macro_test.cpp stay out so the
        # FR-035/FR-072 guards they exercise are proved in the /fp:fast +
        # -ffast-math mode the headers actually ship in. The perf TU must stay out
        # too: -fno-fast-math would change the figures its baselines are pinned to.
        unit/systems/seraphis_nonfinite_test.cpp
        # Vorago Phase 2: SC-015 injects NaN/Inf via bit patterns in this TU and
        # needs IEEE semantics to assert on them. ONLY this one of the four Phase 2
        # TUs is listed; the other three must NOT be. noise_organism_test.cpp and
        # noise_organism_spectral_test.cpp stay out so the FR-008 guards are proved
        # in the /fp:fast + -ffast-math mode the header actually ships in. The perf
        # TU must stay out too: -fno-fast-math would change the figures its
        # baselines are pinned to.
        unit/systems/noise_organism_nonfinite_test.cpp
        # Vorago Phase 3: SC-009 injects NaN/Inf via bit patterns in this TU and
        # needs IEEE semantics to assert on them. ONLY this one of the four Phase 3
        # TUs is listed; the other three must NOT be. resonance_drift_network_test.cpp
        # and resonance_drift_network_spectral_test.cpp stay out so the FR-008/FR-009
        # guards are proved in the /fp:fast + -ffast-math mode the header actually
        # ships in. The perf TU must stay out too: -fno-fast-math would change the
        # figures its baselines are pinned to.
        unit/systems/resonance_drift_network_nonfinite_test.cpp
        # Vorago Phase 4: this TU owns EVERY non-finite value in the phase -
        # SC-016's NaN/Inf audio injection, SC-018 (b)'s poison-then-reprime arm,
        # and FR-009's non-finite setter arm - because all three build their values
        # from bit patterns through a volatile sink and need IEEE semantics to
        # assert on them. ONLY this one of the four Phase 4 TUs is listed; the
        # other three must NOT be, and none of them may name a non-finite value:
        # std::numeric_limits<float>::quiet_NaN()/infinity() fold to finite garbage
        # on the -ffast-math legs, so such a test passes vacuously or reds at
        # random. spectral_smear_test.cpp and spectral_smear_spectral_test.cpp stay
        # out so the FR-008/FR-009 guards are proved in the /fp:fast + -ffast-math
        # mode the header actually ships in (the
        # resonance_drift_network_test.cpp:38-42 precedent). The perf TU stays out
        # too: -fno-fast-math would change the figures its baselines are pinned to.
        unit/processors/spectral_smear_nonfinite_test.cpp
        # Vorago Phase 5: SC-012 injects NaN/Inf via bit patterns in this TU and
        # needs IEEE semantics to assert on them; it is also the only definition
        # of detail::FeedbackEcologyNonFiniteProbe. ONLY this one of the four
        # Phase 5 TUs is listed; the other three must NOT be.
        # feedback_ecology_test.cpp and feedback_ecology_spectral_test.cpp stay
        # out so the FR-008/FR-009 guards are proved in the /fp:fast +
        # -ffast-math mode the header actually ships in. The perf TU stays out
        # too: -fno-fast-math would change the figures its baselines are pinned
        # to.
        unit/systems/feedback_ecology_nonfinite_test.cpp
        # Vorago Phase 6: SC-009 injects NaN/Inf via bit patterns in this TU and
        # needs IEEE semantics to assert on them; it is also the only definition
        # of detail::SubharmonicEngineNonFiniteProbe. ONLY this one of the four
        # Phase 6 TUs is listed. subharmonic_engine_test.cpp and
        # subharmonic_engine_spectral_test.cpp stay out so the FR-008/FR-009
        # guards are proved in the /fp:fast + -ffast-math mode the header
        # actually ships in. The perf TU stays out too: -fno-fast-math would
        # change the figures its baselines are pinned to.
        unit/systems/subharmonic_engine_nonfinite_test.cpp
        # Vorago Phase 7: SC-009 injects NaN/Inf via bit patterns in this TU and
        # needs IEEE semantics to assert on them; it is also the only definition
        # of detail::BloomEngineNonFiniteProbe. ONLY this one of the four Phase 7
        # TUs is listed. bloom_engine_test.cpp and bloom_engine_spectral_test.cpp
        # stay out so the FR-008/FR-009 guards are proved in the /fp:fast +
        # -ffast-math mode the header actually ships in. The perf TU stays out
        # too: -fno-fast-math would change the figures its baselines are pinned to.
        unit/systems/bloom_engine_nonfinite_test.cpp
        # Vorago Phase 8: SC-009 injects NaN/Inf via bit patterns in this TU and
        # needs IEEE semantics to assert on them; it is also the only definition
        # of detail::EcosystemEngineNonFiniteProbe. ONLY this one of the four
        # Phase 8 TUs is listed - the other three stay out so the FR-064/FR-083
        # guards are proved in the /fp:fast + -ffast-math mode the header actually
        # ships in, and so the perf TU's figures are not changed by the flag.
        unit/systems/ecosystem_engine_nonfinite_test.cpp
        # Vorago Phase 13: SC-019 recomputes the reference exchange and must
        # associate the arithmetic exactly as the engine does.
        unit/systems/ecosystem_engine_pair_accessors_test.cpp
        # Vorago Phase 12: injects NaN/Inf bit patterns into the Phase 12 setters.
        unit/systems/vorago_param_surface_test.cpp
        # Profundum Phase 1: injects NaN/Inf bit patterns (SC-016, SC-020(d), FR-002). The perf TU stays out so its figures reflect the shipping FP mode.
        unit/systems/profundum_core_nonfinite_test.cpp
        # Profundum Phase 2: injects NaN/Inf bit patterns and NaN table sentinels (SC-016, S4.3/S5.3 lookups). The perf TU stays out.
        unit/processors/harmonic_fold_nonfinite_test.cpp
        unit/systems/profundum_core_excitation_nonfinite_test.cpp
        # Profundum Phase 3: injects NaN/Inf bit patterns (SC-015). The perf and chain TUs stay out (shipping FP mode, plan S7).
        unit/systems/anchor_oscillator_nonfinite_test.cpp
        # Profundum Phase 4: injects NaN/Inf/subnormal bit patterns (SC-017). The perf TU stays out (shipping FP mode).
        unit/processors/drop_note_behaviour_nonfinite_test.cpp
        # Profundum Phase 5: injects NaN/Inf bit patterns (SC-017, FR-066). The perf TU stays out (shipping FP mode).
        unit/processors/rectifier_nonfinite_test.cpp
        unit/systems/shape_character_nonfinite_test.cpp
        # Profundum Phase 6: injects NaN/Inf bit patterns (SC-019). The perf TU stays out (shipping FP mode).
        unit/processors/transient_shaper_nonfinite_test.cpp
        unit/systems/mass_dynamics_nonfinite_test.cpp
        # Profundum Phase 7: injects NaN/Inf bit patterns (SC-014, FR-072). The perf TU stays out (shipping FP mode).
        unit/systems/bass_stereo_field_nonfinite_test.cpp
        # Profundum Phase 8: injects NaN/Inf bit patterns (SC-012, FR-081). The perf TU stays out (shipping FP mode).
        unit/systems/bass_morph_nonfinite_test.cpp
        # Profundum Phase 9: injects NaN/Inf bit patterns (SC-023, FR-061). The perf TU stays out (shipping FP mode).
        unit/systems/profundum_engine_nonfinite_test.cpp
        # Profundum Phase 14: injects NaN bit patterns (FR-006, FR-001 sanitising). The morphmod / modulator TUs stay out.
        unit/systems/profundum_morph_mod_nonfinite_test.cpp
        # Disrumpo audit T2.17: injects NaN/Inf bit patterns (D-013, D-162).
        unit/primitives/dc_blocker_nonfinite_test.cpp
        unit/processors/envelope_follower_nonfinite_test.cpp
        # Disrumpo audit T4.14: injects NaN/Inf bit patterns (D-166).
        unit/core/fast_math_nonfinite_test.cpp
        # Disrumpo audit T4.15: injects -Inf/NaN bit patterns (D-167).
        unit/core/sigmoid_nonfinite_test.cpp
        # Disrumpo audit T5.09: bit-exactness against Biquad::process, NaN/Inf bit patterns.
        unit/primitives/biquad_cascade_block_test.cpp
        # Ruinae audit T2.1: injects NaN/Inf bit patterns into DSP setters (R-170..R-174).
        unit/systems/nonfinite_setters_test.cpp
        PROPERTIES COMPILE_FLAGS "-fno-fast-math -fno-finite-math-only -ffp-contract=off"
    )

    # GCC 13+ -O3 causes pathological performance regression in the reverb
    # processing loop (100x+ slower than -O2). This is a known class of GCC
    # auto-vectorization bug. Cap these files at -O2 on GCC/Clang.
    set_source_files_properties(
        unit/effects/reverb_test.cpp
        # Block-rate audit T2.14: renders the same reverb loop.
        unit/effects/reverb_partition_test.cpp
        unit/effects/fdn_reverb_test.cpp
        PROPERTIES COMPILE_FLAGS "-fno-fast-math -fno-finite-math-only -ffp-contract=off -O2"
    )

    # Seraphis Phase 6: same GCC 13+ -O3 reverb pathology as reverb_test.cpp /
    # fdn_reverb_test.cpp above (an N-channel recirculating delay network), and
    # B-1's 60 s always-on wall budget is a requirement. -fno-fast-math is
    # DELIBERATELY ABSENT here: these two TUs must build in the header's shipping
    # FP mode so the ITERUM_NOINLINE finiteness guards are proved under
    # -ffast-math on the macOS leg. Only aether_reverb_nonfinite_test.cpp gets
    # IEEE semantics, and it is listed in the block above -- not here, because
    # COMPILE_FLAGS is a single string property and a file may appear in only one
    # set_source_files_properties() call.
    set_source_files_properties(
        unit/effects/aether_reverb_test.cpp
        unit/effects/aether_reverb_spectral_test.cpp
        PROPERTIES COMPILE_FLAGS "-O2"
    )
endif()

# ==============================================================================
# CTest Integration
# ==============================================================================
catch_discover_tests(dsp_core_tests REPORTER console)
catch_discover_tests(dsp_primitives_tests REPORTER console)
catch_discover_tests(dsp_processors_tests REPORTER console)
catch_discover_tests(dsp_systems_tests REPORTER console)
catch_discover_tests(dsp_effects_tests REPORTER console)
catch_discover_tests(dsp_ieee_tests REPORTER console)

# ==============================================================================
# Precompiled Catch2 + STL per executable when KRATE_TEST_PCH is ON
# (cmake/KrateTestPch.cmake). After the set_source_files_properties() blocks
# above, so the -fno-fast-math sources are excluded from the PCH.
foreach(_t dsp_core_tests dsp_primitives_tests dsp_processors_tests dsp_systems_tests dsp_effects_tests)
    krate_test_pch(${_t})
    krate_test_unity(${_t})
endforeach()
