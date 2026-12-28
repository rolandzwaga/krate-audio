# ==============================================================================
# Membrum Plugin Tests
# ==============================================================================

add_executable(membrum_tests
    unit/test_main.cpp

    # VST3 validation and parameter tests
    unit/vst/membrum_vst_tests.cpp
    unit/vst/test_membrum_parameters_v2.cpp

    # Phase 3: VST3 parameter + state tests (scaffolded Phase 3.0)
    unit/vst/test_phase3_params.cpp

    # Processor tests
    unit/processor/membrum_processor_tests.cpp
    unit/processor/test_slicer_wiring.cpp   # block-rate T3.12: the slicer wiring (bus guard, sorted events, coupling cap)
    unit/processor/test_post_voice_slices.cpp   # block-rate T3.13: post-voice stage per slice, voice grid clock
    unit/processor/test_param_point_order.cpp   # block-rate T3.14: real policies, a point at a note-on's offset applies first
    unit/processor/test_morph_host_simulation.cpp
    unit/processor/test_snare_body_balance.cpp
    unit/processor/test_note_off_policy.cpp

    # Phase 2: architecture refactor tests
    unit/architecture/test_exciter_bank.cpp
    unit/architecture/test_body_bank.cpp

    # Phase 2: exciter tests
    unit/exciters/test_impulse_exciter.cpp
    unit/exciters/test_mallet_contact_hint.cpp
    unit/exciters/test_mallet_exciter.cpp
    unit/exciters/test_noise_burst_exciter.cpp
    unit/exciters/test_clap_exciter.cpp
    unit/exciters/test_friction_exciter.cpp
    unit/exciters/test_sustained_bow_and_inject.cpp
    unit/exciters/test_friction_clap_rate_level.cpp
    unit/exciters/test_fm_impulse_exciter.cpp
    unit/exciters/test_feedback_exciter.cpp
    unit/exciters/test_velocity_mapping.cpp
    unit/exciters/test_exciter_filter_mode.cpp

    # Phase 2: body tests
    unit/bodies/test_membrane_body.cpp
    unit/bodies/test_membrane_air_loading.cpp
    unit/bodies/test_plate_body.cpp
    unit/bodies/test_shell_body.cpp
    unit/bodies/test_string_body.cpp
    unit/bodies/test_bell_body.cpp
    unit/bodies/test_bell_modes.cpp
    unit/bodies/test_noise_body.cpp

    # Phase 2: tone shaper tests
    unit/tone_shaper/test_tone_shaper.cpp
    unit/tone_shaper/test_pitch_envelope_808.cpp
    unit/tone_shaper/test_tone_shaper_bypass.cpp
    # Fix plan T4.27: no sub-audio DC-blocker tail on Drive / Fold pads
    unit/tone_shaper/test_dc_tail.cpp

    # Phase 2: unnatural zone tests
    unit/unnatural/test_mode_stretch.cpp
    unit/unnatural/test_decay_skew.cpp
    unit/unnatural/test_decay_skew_all_bodies.cpp
    unit/unnatural/test_mode_inject.cpp
    unit/unnatural/test_mode_inject_envelope.cpp
    unit/unnatural/test_nonlinear_coupling.cpp
    unit/unnatural/test_coupling_no_homogenization.cpp
    unit/unnatural/test_material_morph.cpp
    unit/unnatural/test_material_morph_audibility.cpp
    unit/unnatural/test_morph_diagnose.cpp

    # Phase 2: top-level cross-cutting tests
    unit/test_exciter_body_matrix.cpp
    unit/test_stability_guard.cpp
    unit/test_allocation_matrix.cpp

    # Phase 2: approval (Phase 1 regression golden)
    approval/test_phase1_regression.cpp

    # Phase 2: CPU benchmarks (tagged [.perf], skipped by default)
    perf/test_benchmark_144.cpp
    perf/test_noise_body_cpu.cpp

    # Phase 3: voice pool unit tests (scaffolded Phase 3.0)
    unit/voice_pool/test_per_pad_pitch_env.cpp
    unit/voice_pool/test_bench_patch_config.cpp
    unit/voice_pool/test_voice_pool_scaffold.cpp
    unit/voice_pool/test_voice_pool_allocate.cpp
    unit/voice_pool/test_voice_pool_stealing_policies.cpp
    unit/voice_pool/test_voice_pool_allocation_free.cpp
    unit/voice_pool/test_steal_click_free.cpp
    unit/voice_pool/test_fast_release_denormals.cpp
    unit/voice_pool/test_fast_release_double_steal.cpp
    unit/voice_pool/test_fast_release_resteal_collision.cpp
    unit/voice_pool/test_shadow_ghost_voices.cpp
    unit/voice_pool/test_fast_release_no_voice_move.cpp
    unit/voice_pool/test_per_pad_pan.cpp
    unit/voice_pool/test_choke_group.cpp
    unit/voice_pool/test_choke_click_free.cpp
    unit/voice_pool/test_choke_allocation_free.cpp
    unit/voice_pool/test_polyphony_allocation_matrix.cpp
    unit/voice_pool/test_phase2_regression_maxpoly1.cpp
    unit/voice_pool/test_secondary_shell_paths.cpp
    unit/voice_pool/test_poly_change_live.cpp
    unit/voice_pool/test_oversized_block.cpp

    # Phase 4: PadConfig, per-pad parameters, multi-bus, presets
    unit/vst/test_pad_config.cpp
    unit/vst/test_pad_parameters.cpp
    unit/vst/test_proxy_automation.cpp
    unit/voice_pool/test_per_pad_dispatch.cpp
    unit/voice_pool/test_dead_exciter_params.cpp
    unit/voice_pool/test_live_param_while_ringing.cpp
    unit/voice_pool/test_strike_norm.cpp
    unit/voice_pool/test_multi_bus_output.cpp
    unit/voice_pool/test_voice_retirement.cpp
    unit/voice_pool/test_voice_pool_allocator_lifecycle.cpp
    unit/voice_pool/test_auto_release_block_size.cpp
    # Block-rate T4.7 (BR-206, BR-083): retirement in voice time, freed in its call
    unit/voice_pool/test_retirement_voice_time.cpp
    # Fix plan T8.7 (retirement ruling): retirement relative to the tail's own level
    unit/voice_pool/test_retirement_tail_relative.cpp
    unit/voice_pool/test_resonant_filter_headroom.cpp
    # Fix plan T4.29 (MB-277): no factory pad reaches the bus limiter alone
    unit/voice_pool/test_factory_pad_limiter_headroom.cpp
    # Fix plan T2.23 (MB-025): per-hit noise seeding policy
    unit/voice_pool/test_noise_seeding.cpp
    unit/processor/test_filter_slot_history.cpp
    unit/vst/test_bus_activation.cpp
    unit/processor/test_default_kit.cpp
    # Fix plan T5.8 (MB-062 / MB-086): the default kit's 32 pads are 32 voices
    unit/processor/test_default_kit_distinct.cpp
    unit/processor/test_tom_body_depth.cpp
    unit/preset/test_pad_preset.cpp

    # Phase 5: cross-pad coupling tests
    unit/dsp/test_pad_category.cpp
    unit/dsp/test_coupling_matrix.cpp
    unit/dsp/test_pad_receivers_partition.cpp
    unit/dsp/test_voice_partition_invariance.cpp
    unit/processor/test_coupling_integration.cpp
    unit/processor/test_coupling_receivers.cpp
    unit/processor/test_coupling_state.cpp
    unit/processor/test_coupling_energy.cpp
    unit/processor/test_coupling_fuzz.cpp
    unit/processor/test_processor_host_contract.cpp
    unit/vst/test_stepped_param_decode.cpp
    unit/processor/test_kit_preset_load_render.cpp
    unit/processor/test_output_level_measure.cpp
    unit/processor/test_kit_switch_infinite_ring.cpp
    unit/processor/test_macro_preset_load_regression.cpp
    unit/processor/test_coupling_phase9_verification.cpp
    unit/processor/test_dc_offset_trace.cpp

    # Phase 3: CPU benchmarks / 16-voice stress (tagged [.perf], scaffolded)
    perf/test_polyphony_benchmark.cpp
    perf/test_polyphony_stress_16.cpp

    # Phase 6: macros, session-scoped params, publishers, custom editor, lifecycle
    unit/processor/test_macro_mapper.cpp
    # Fix plan T1.22: macros are offsets on stored base values
    unit/processor/test_macro_offsets.cpp
    unit/processor/test_state_version.cpp
    # Fix plan T1.23: body damping B1/B3 relative to the derived law
    unit/processor/test_body_damping_encoding.cpp
    unit/processor/test_pad_glow_publisher.cpp
    unit/processor/test_macro_automation_extreme.cpp
    unit/processor/test_publisher_lock_freedom.cpp
    unit/processor/test_preset_load_handoff.cpp
    # Fix plan T2.3: a kit load fades ringing voices, the coupling tail, the limiter and the master gain
    unit/processor/test_kit_switch_click.cpp
    # Block-rate T4.8 (BR-084): the kit-fade end and the limiter reset land on their sample at every block size
    unit/processor/test_kit_fade_block_invariance.cpp
    # Fix plan T2.4: audition pad-down / pad-up go through an SPSC queue
    unit/processor/test_audition_queue.cpp
    # Fix plan T2.10: the master gain ramps over 10 ms instead of stepping per block
    unit/processor/test_master_gain_ramp.cpp
    unit/controller/test_phase6_parameters.cpp
    unit/controller/test_ui_mode_session_scope.cpp
    unit/controller/test_param_reachability_in_editor.cpp
    unit/controller/test_voice_management_ui.cpp
    unit/controller/test_output_routing_ui.cpp
    unit/controller/test_pitch_env_body_gate.cpp
    unit/controller/test_adsr_persist.cpp
    unit/controller/test_audit_ui_controller_batch.cpp
    unit/controller/test_polyphony_slider_binding.cpp
    unit/controller/test_xy_morph_pad_sync.cpp
    # Fix plan T2.7: a fresh controller shows and defaults to the default kit
    unit/controller/test_controller_default_kit.cpp
    # Fix plan T6.3: proxy and per-pad registrations come from one table
    unit/controller/test_param_registration_defaults.cpp
    # Fix plan T2.18: parameter readouts mirror the DSP's laws
    unit/controller/test_param_readouts.cpp
    # Fix plan T2.31: meter peaks survive between UI ticks, bus activation reaches the controller
    unit/controller/test_meters_bridge.cpp
    unit/diagnose/test_orchestral_distortion.cpp
    unit/diagnose/test_body_resonant_peak.cpp
    unit/diagnose/test_snare_body_diagnose.cpp
    unit/diagnose/test_snare_audition.cpp
    unit/dsp/test_body_headroom_budget.cpp
    unit/dsp/test_feedback_exciter_headroom.cpp
    # Fix plan T4.30: Feedback pads are not chaotic at shipped settings (MB-278)
    unit/dsp/test_feedback_loop_determinism.cpp
    unit/dsp/test_friction_velocity_response.cpp
    unit/dsp/test_fm_strike_velocity.cpp
    # Fix plan T4.12: Impulse / Mallet level rises up to full velocity (Hertz contact model)
    unit/dsp/test_strike_velocity_law.cpp
    # Fix plan T4.25: strike normalisation is a ceiling; position and size move the level (MB-218, MB-220)
    unit/dsp/test_strike_level_ceiling.cpp
    # Fix plan T4.26: bus limiter look-ahead, reported latency, aligned aux buses (MB-241)
    unit/processor/test_bus_limiter_lookahead.cpp
    unit/ui/test_pad_grid_view.cpp
    unit/ui/test_pitch_envelope_display.cpp
    unit/ui/test_inline_preset_browser.cpp
    unit/preset/test_kit_uimode_roundtrip.cpp
    unit/preset/test_kit_browser_load.cpp
    unit/preset/test_preset_state_paths.cpp   # specs/state-path-audit: the shared one-writer / one-apply probe
    unit/process_allocation_test.cpp   # audio-thread allocation guard (process_allocation_probe.h)
    unit/block_rate_test.cpp           # block-size / sample-rate probe (block_rate_probe.h)
    integration/test_editor_asan_lifecycle.cpp
    integration/test_param_audibility.cpp
    integration/test_velocity_timbre.cpp
    integration/test_factory_kit_render.cpp
    integration/test_factory_tails.cpp

    # Editor open/close lifecycle regression (willClose UAF guard) -- unlike the
    # ASan stress test above, this one DOES call IPlugView::attached(), building
    # the full view tree and running verifyView/willClose via the shared harness.
    unit/controller/editor_lifecycle_test.cpp
    unit/controller/editor_screenshot_test.cpp
    unit/controller/editor_windows_hooks.h   # what the editor windows probe needs to know of the plugin
    unit/controller/editor_windows_test.cpp   # two editor windows at once (editor_windows_probe.h)
    unit/controller/state_fingerprint_test.cpp   # hidden: parameters and state bytes to a file (Krate Demo Phase 27)

    # The live update check: banner + manual button views and their uidesc placement
    unit/controller/update_check_test.cpp

    # Shared state/preset codec unit tests
    unit/state/test_state_codec.cpp
    # T2.2 (MB-010, MB-154): non-finite / out-of-range state and the NaN rails
    unit/state/test_nonfinite_state_sanitise.cpp
    # Fix plan T4.36 (MB-284): per-pad Body Trim and the pre-ceiling state migration
    unit/state/test_body_trim.cpp
    # Fix plan T6.1 (MB-092, MB-146, MB-164): one sound-slot descriptor table,
    # every slot through every route
    unit/state/test_sound_slot_table.cpp

    # Fix plan T6.8 (MB-121, MB-060): MANUAL.md states the engine that ships
    unit/docs/test_docs_match_engine.cpp

    # Phase 7: parallel noise layer + always-on click transient
    unit/dsp/test_noise_layer.cpp
    unit/dsp/test_click_layer.cpp
    unit/dsp/gain_staging_balance_test.cpp

    # Phase 8A: per-mode damping law
    unit/dsp/test_per_mode_damping.cpp

    # Wire coupling: modal-energy-coupled snare wire buzz
    unit/dsp/test_wire_coupling.cpp

    # Physical-modelling audit: body-aware natural fundamental frequency
    unit/dsp/test_natural_fundamental_hz.cpp

    # Signal-path audit H-3 / M-1: pitch envelope + Material Morph on all bodies
    unit/dsp/test_pitch_env_all_bodies.cpp

    # Fix plan T4.28 (MB-276): a pad's octave-band spectrum at 44.1 / 48 / 96 kHz
    unit/dsp/test_sample_rate_spectrum.cpp

    # Fix plan T4.39: every factory pad's octave bands at 96 kHz against its
    # own 48 kHz hit-to-hit spread
    integration/test_kit_rate_invariance.cpp

    # Fix plan T1.11 (MB-008, MB-026, MB-151, MB-159, MB-237): retunes on a
    # fixed control grid, independent of the host block size
    unit/dsp/test_pitch_env_block_path.cpp

    # Fix plan T2.1 (MB-041): process() and processBlock are one renderer
    unit/dsp/test_renderer_equivalence.cpp

    # Wave 2 V26: perceptual render test (default-kit pads sound like what they are)
    unit/dsp/test_render_perceptual.cpp

    # Crash-cymbal acceptance tests (CRASH-REDESIGN-PLAN.md)
    unit/dsp/test_crash_acceptance.cpp

    # Hand-clap acceptance tests (HAND-CLAP-PLAN)
    unit/dsp/test_clap_acceptance.cpp

    # Fix plan T1.10 (MB-269, MB-107, MB-012, MB-034): note-off release in seconds
    unit/dsp/test_note_off_release.cpp

    # Fix plan T2.13 (MB-024, MB-172): noise exciters, click and noise layer
    # keep their level across sample rates
    unit/dsp/test_layer_level_sample_rate.cpp

    # Fix plan T2.17 (MB-068): coupling resonators at the settled body frequencies
    unit/dsp/test_coupling_partials.cpp

    # Fix plan T4.20 (MB-231): two-mass head pair doublet and beating
    unit/dsp/test_head_pair_coupling.cpp

    # Factory kit preset round-trip
    unit/preset/test_factory_kit_presets.cpp
    # Fix plan T6.1: the processor state bytes of every factory kit are pinned
    unit/preset/test_factory_kit_state_pin.cpp
    # State-path audit T4: every factory kit comes back from getState byte for byte
    unit/preset/test_factory_kit_round_trip.cpp
    # Fix plan T5.7-T5.13: pads of a factory kit are not near-duplicates
    unit/preset/test_factory_kit_sameness.cpp
    # Fix plan T5.10 (MB-239): the 808, 909 and Trap kicks settle at distinct pitches
    unit/preset/test_factory_kick_pitch.cpp

    # Fix plan T5.6 (MB-156): the generator's Pad defaults are PadConfig's
    unit/preset/test_generator_pad_defaults.cpp

    # Processor/Controller/UI/voice-pool implementation now comes from the
    # membrum_core static lib (linked below) so these TUs compile once, not twice.
    # state_codec.cpp stays here (it also lives in membrum_preset_io, as before).
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/state/state_codec.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp

    # SDK hosting helpers (HostMessage, HostAttributeList) for IMessage tests
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp

    # Stub for GetPluginFactory
    vstgui_test_stubs.cpp
)

target_link_libraries(membrum_tests
    PRIVATE
        KrateDSP
        KratePluginsShared
        Catch2::Catch2
        test_helpers
        membrum_core
        membrum_preset_io
        # NOTE: vstgui_support MUST come before sdk so GNU ld can resolve
        # ModuleInitializer/ModuleTerminator/getPlatformModuleHandle symbols
        # referenced by vstguieditor.cpp against libsdk.a. Other plugin test
        # targets follow the same convention.
        vstgui_support
        sdk
)

target_include_directories(membrum_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/tests
        ${vst3sdk_SOURCE_DIR}
        # Fix plan T5.6: tools/membrum_preset_generator_pad.h (the generator's Pad)
        ${CMAKE_SOURCE_DIR}/tools
)

target_compile_definitions(membrum_tests
    PRIVATE
        MEMBRUM_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources"
        MEMBRUM_BLOCK_RATE_BASELINE="${CMAKE_CURRENT_SOURCE_DIR}/block_rate_baseline.txt"
)

target_compile_features(membrum_tests PRIVATE cxx_std_20)

# Compiler warnings matching the plugin target
if(MSVC)
    target_compile_options(membrum_tests PRIVATE
        /W4
        /permissive-
        /Zc:__cplusplus
        /wd4100
        /wd4458
    )
else()
    target_compile_options(membrum_tests PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wno-unused-parameter
    )
endif()

# NaN/Inf guards in Membrum's fast-math test TUs (membrum_processor_tests.cpp and the rest) call
# Krate::DSP::detail::isFinite / isNaN / isInf (core/db_utils.h), which read the bits through an
# optimisation barrier. A local memcpy + mask is NOT safe: Apple clang under -ffast-math folds it to
# "finite" (Membrum audit T3.1, MB-014 / MB-132). Those TUs therefore need no per-file IEEE flags.

# Phase 3.2 (T3.2.2): test_fast_release_denormals.cpp classifies denormals from the
# IEEE-754 exponent bits (read through detail::opaqueFloatBits), and tasks.md §NaN
# Detection Pattern mandates that any test reasoning about non-finite or denormal
# floats be compiled IEEE so downstream optimisers cannot elide the checks. The IEEE
# set is all three flags on one line (tools/lint-ieee-flag-sets.js). This is a no-op
# on MSVC (which does not enable -ffast-math by default) but required for Clang/GCC.
if(NOT MSVC)
    set_source_files_properties(
        unit/voice_pool/test_fast_release_denormals.cpp
        unit/processor/test_coupling_energy.cpp
        PROPERTIES
            COMPILE_OPTIONS "-fno-fast-math;-fno-finite-math-only;-ffp-contract=off"
    )
endif()

# T2.2 (MB-010, MB-154): test_nonfinite_state_sanitise.cpp injects NaN and Inf
# (built from bit patterns) into state blobs and pad configs: an IEEE TU.
if(NOT MSVC)
    set_source_files_properties(
        unit/state/test_nonfinite_state_sanitise.cpp
        PROPERTIES
            COMPILE_OPTIONS "-fno-fast-math;-fno-finite-math-only;-ffp-contract=off"
    )
endif()

# SDK source we cannot modify: virtual destructors inside final classes in hostclasses.h (clang
# -Wunnecessary-virtual-specifier, which -Wall enables; macOS CI). Probe: root CMakeLists.txt.
if(KRATE_CXX_HAS_WUNNECESSARY_VIRTUAL_SPECIFIER)
    set_source_files_properties(${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
        PROPERTIES COMPILE_OPTIONS "-Wno-unnecessary-virtual-specifier")
endif()

# CTest Integration
catch_discover_tests(membrum_tests REPORTER console)

# editor.uidesc geometry lint (Membrum audit T3.2, MB-195): no overlap outside the audited allow list, nothing out of bounds.
find_program(KRATE_NODE_EXECUTABLE node)
if(KRATE_NODE_EXECUTABLE)
    add_test(NAME membrum_uidesc_inventory
        COMMAND ${KRATE_NODE_EXECUTABLE} tools/uidesc-inventory.js plugins/membrum/resources/editor.uidesc --check
                --allow plugins/membrum/tests/uidesc_overlaps_allowed.json
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

# Precompiled Catch2 + STL when KRATE_TEST_PCH is ON (cmake/KrateTestPch.cmake); after the per-source flag blocks above.
krate_test_pch(membrum_tests)
krate_test_unity(membrum_tests)
