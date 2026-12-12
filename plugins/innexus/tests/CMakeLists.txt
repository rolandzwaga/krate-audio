# ==============================================================================
# Innexus Plugin Tests
# ==============================================================================

add_executable(innexus_tests
    unit/test_main.cpp

    # --- Unit tests (isolated DSP components) ---

    # VST3 validation and parameter tests
    unit/vst/innexus_vst_tests.cpp
    unit/vst/preset_state_paths_test.cpp   # specs/state-path-audit: the shared probe and T7.2
    unit/process_allocation_test.cpp   # audio-thread allocation guard (process_allocation_probe.h)
    unit/block_rate_test.cpp           # block size and sample rate (B1..B4, block_rate_probe.h, block_rate_baseline.txt)
    unit/vst/musical_control_vst_tests.cpp
    unit/vst/harmonic_memory_vst_tests.cpp
    unit/vst/test_state_v6.cpp

    # DSP component unit tests
    unit/processor/pre_processing_pipeline_tests.cpp
    unit/processor/sample_analyzer_tests.cpp
    unit/processor/live_analysis_pipeline_tests.cpp
    unit/processor/live_analysis_rate_tests.cpp
    unit/processor/test_harmonic_modulator.cpp
    unit/processor/test_harmonic_blender.cpp

    # Spectral decay envelope unit tests
    unit/processor/test_spectral_decay_envelope.cpp

    # Harmonic Physics unit tests (Spec A)
    unit/processor/test_harmonic_physics.cpp

    # ADSR Envelope Detection unit tests (Spec 124)
    unit/processor/test_envelope_detector.cpp
    unit/processor/test_memory_slot_adsr.cpp

    # State v7 tests (Spec A)
    unit/vst/test_state_v7.cpp

    # State v8 tests (Spec B: Analysis Feedback Loop)
    unit/vst/test_state_v8.cpp

    # State v9 tests (Spec 124: ADSR Envelope Detection)
    unit/vst/test_state_v9.cpp

    # ADSR VST parameter registration tests (Spec 124: T026)
    unit/vst/test_adsr_vst_params.cpp

    # Waveguide string parameter tests (Spec 129)
    unit/vst/waveguide_param_test.cpp

    # Bow exciter parameter and voice tests (Spec 130)
    unit/vst/bow_parameters_test.cpp
    unit/vst/bow_oversampling_test.cpp
    unit/processor/innexus_voice_bow_test.cpp
    unit/processor/bow_adsr_time_test.cpp
    unit/processor/bow_exciter_switch_test.cpp

    # Body resonance integration tests (Spec 131)
    unit/processor/body_resonance_integration_tests.cpp

    # Sympathetic resonance integration tests (Spec 132)
    unit/processor/sympathetic_resonance_integration_test.cpp

    # block-rate T6.12: getTailSamples (BR-136)
    unit/processor/tail_samples_test.cpp

    # State v10 tests (Modulator Tempo Sync)
    unit/vst/test_state_v10.cpp

    # Controller state round-trip (WI-4: sympathetic params + instance-id trailer)
    unit/vst/controller_state_tests.cpp
    # Factory presets come back from Processor::getState unchanged (state-path audit T4.1)
    unit/vst/factory_preset_round_trip_test.cpp
    # The component-state bytes are pinned (state-path audit T4, route C)
    unit/vst/state_writer_pin_test.cpp
    unit/vst/component_state_paths_test.cpp   # state-path Phase 5 T9.8: one state through both load paths
    # A saved state reloads to itself (state-path audit T4, route C)
    unit/vst/state_fixed_point_test.cpp
    # Innexus parameter ranges, one copy (state-path audit T4, route C)
    unit/vst/state_ranges_test.cpp

    # --- Integration tests (real Processor, full pipeline) ---

    # Core processor integration (MIDI, state, parameter application)
    integration/innexus_processor_tests.cpp

    # Residual pipeline integration (M2)
    integration/residual_integration_tests.cpp

    # Sidechain / live analysis integration (M3)
    integration/sidechain_integration_tests.cpp

    # Musical control integration (M4)
    integration/musical_control_tests.cpp

    # Freeze / source / anti-click two-signal crossfades (block-rate audit BR-191)
    integration/transition_crossfade_tests.cpp

    # Harmonic memory integration (M5)
    integration/harmonic_memory_tests.cpp

    # Creative extensions integration (M6)
    integration/test_evolution_engine.cpp
    integration/test_stereo_spread_integration.cpp
    integration/test_m6_pipeline_integration.cpp

    # Output quality diagnostics
    integration/test_output_noise.cpp
    integration/test_real_sample_noise.cpp

    # Harmonic Physics integration tests (Spec A)
    integration/test_harmonic_physics_integration.cpp

    # Analysis Feedback Loop integration tests (Spec B)
    integration/test_analysis_feedback.cpp

    # Modulator Tempo Sync integration tests
    integration/test_modulator_sync.cpp

    # ADSR Envelope Detection integration tests (Spec 124)
    integration/test_adsr_envelope.cpp
    integration/test_adsr_phase8_verification.cpp

    # Reset trap regression tests (per-block setter safety)
    integration/reset_trap_tests.cpp

    # Sidechain signal end behavior (graceful decay)
    integration/test_sidechain_signal_end.cpp

    # Sidechain WAV quality diagnostics (real audio files)
    integration/test_sidechain_wav_quality.cpp

    # Physical model output level & distortion diagnostics
    integration/test_physical_model_output_levels.cpp

    # Enable/disable while playing + degraded host conditions
    integration/enable_disable_tests.cpp

    # End-to-end: WAV file → SampleAnalyzer → Processor → pitched audio
    integration/sample_load_e2e_tests.cpp

    # Block-rate landing 2 (T3.31): per-cell control work, master gain smoothing
    integration/control_cell_test.cpp

    # Block-rate landing 3b (T3.33): the live sidechain path per slice, frame at its emitting sample, feedback ring
    integration/sidechain_slice_test.cpp

    # Block-rate T5.39 (BR-190): physical-model pitch and envelope times across rates, attributed to a stage
    integration/physical_model_rate_attribution_test.cpp

    # Block-rate T6.11 (BR-129): a state load hands the analysis-dependent work to the audio thread
    integration/state_load_threading_tests.cpp

    # Processor/Controller implementation (needed by plugin shell tests)
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_params.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_midi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_messages.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_param_display.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_presets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_view_sync.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_adsr.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp

    # Sample analyzer implementation
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/dsp/sample_analyzer.cpp

    # Live analysis pipeline implementation
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/dsp/live_analysis_pipeline.cpp

    # SDK hosting helpers (HostMessage, HostAttributeList) for IMessage tests
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp

    # DataExchange API tests (Processor side)
    unit/processor/test_data_exchange.cpp

    # DataExchange API tests (Controller side)
    unit/controller/test_data_exchange_receiver.cpp

    # DataExchange pipeline integration test
    integration/test_data_exchange_pipeline.cpp

    # Physical Model tests (Spec 127)
    unit/processor/test_physical_model.cpp

    # Waveguide String integration tests (Spec 129)
    unit/processor/waveguide_integration_test.cpp

    # Polyphonic MPE integration tests
    integration/test_polyphonic_mpe.cpp

    # UI controller tests (M7)
    unit/controller/test_harmonic_display_view.cpp
    unit/controller/test_confidence_indicator_view.cpp
    unit/controller/test_memory_slot_status_view.cpp
    unit/controller/test_evolution_position_view.cpp
    unit/controller/test_modulator_activity_view.cpp
    unit/controller/test_modulator_sub_controller.cpp
    unit/controller/test_controller_ui.cpp
    unit/controller/test_sample_drop.cpp
    unit/controller/test_adsr_display_wiring.cpp

    # Editor open/close lifecycle regression (willClose UAF guard)
    unit/controller/editor_lifecycle_test.cpp
    unit/controller/editor_screenshot_test.cpp

    # UI custom view implementations (needed by controller tests)
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/harmonic_display_view.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/confidence_indicator_view.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/memory_slot_status_view.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/evolution_position_view.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/modulator_activity_view.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/modulator_sub_controller.cpp

    # Stubs for GetPluginFactory/moduleHandle + SDK module init (Linux linker)
    vstgui_test_stubs.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
)

target_link_libraries(innexus_tests
    PRIVATE
        KrateDSP
        KratePluginsShared
        Catch2::Catch2
        test_helpers
        vstgui_support
        sdk
)

target_include_directories(innexus_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/tests
        ${CMAKE_SOURCE_DIR}/tools
        ${CMAKE_SOURCE_DIR}/extern/dr_libs
        ${vst3sdk_SOURCE_DIR}
        ${vst3sdk_SOURCE_DIR}/vstgui4
)

target_compile_definitions(innexus_tests
    PRIVATE
        INNEXUS_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources"
        INNEXUS_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"  # state-path T9.8: the version-2 factory presets, frozen
        INNEXUS_BLOCK_RATE_BASELINE="${CMAKE_CURRENT_SOURCE_DIR}/block_rate_baseline.txt"
)

target_compile_features(innexus_tests PRIVATE cxx_std_20)

# Disable -ffast-math for files requiring IEEE 754 compliant NaN/Inf handling.
# The VST3 SDK enables -ffast-math globally (see SMTG_PlatformToolset.cmake),
# which breaks std::isnan / std::isinf. Only needed for GCC/Clang; MSVC is unaffected.
if(NOT MSVC)
    set_source_files_properties(
        integration/test_adsr_envelope.cpp
        integration/test_adsr_phase8_verification.cpp
        integration/musical_control_tests.cpp
        integration/enable_disable_tests.cpp
        integration/test_physical_model_output_levels.cpp
        integration/reset_trap_tests.cpp
        integration/sidechain_integration_tests.cpp
        integration/test_sidechain_wav_quality.cpp
        unit/processor/test_physical_model.cpp
        unit/processor/waveguide_integration_test.cpp
        PROPERTIES COMPILE_FLAGS "-fno-fast-math -fno-finite-math-only -ffp-contract=off"
    )
endif()

# CTest Integration
catch_discover_tests(innexus_tests REPORTER console)

# Precompiled Catch2 + STL when KRATE_TEST_PCH is ON (cmake/KrateTestPch.cmake); after the per-source flag blocks above.
krate_test_pch(innexus_tests)
