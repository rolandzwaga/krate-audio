# ==============================================================================
# Disrumpo Plugin Tests
# ==============================================================================
# Constitution Principle VIII: Testing Discipline
# - Plugin tests verify crossover network, band processing, and integration
# - Unit tests and integration tests for the Disrumpo plugin
# ==============================================================================

# ==============================================================================
# Plugin Unit Tests
# ==============================================================================
add_executable(disrumpo_tests
    # Test main
    unit/test_main.cpp

    # Unit tests - Parameter encoding (spec 004)
    unit/parameter_encoding_test.cpp

    # Unit tests - UI/Display (spec 004)
    unit/spectrum_display_test.cpp
    unit/spectrum_analyzer_test.cpp
    unit/display_format_test.cpp
    unit/global_controls_test.cpp
    unit/band_strip_test.cpp
    unit/param_display_test.cpp
    unit/band_state_test.cpp
    unit/visibility_test.cpp
    unit/crossover_interaction_test.cpp

    # Unit tests - DSP
    unit/crossover_network_test.cpp
    unit/band_processing_test.cpp
    unit/distortion_adapter_test.cpp

    # Unit tests - Morph System (005-morph-system)
    unit/morph_weight_computation_test.cpp
    unit/morph_mode_test.cpp
    unit/morph_transition_test.cpp
    unit/morph_interpolation_test.cpp
    unit/morph_processor_cap_test.cpp
    unit/morph_band_integration_test.cpp

    # Stack footprint guard: types tests build as locals stay under half the Windows thread stack
    unit/stack_footprint_test.cpp

    # Test support smoke: processor render rig (test_support/disrumpo_rig.h)
    unit/test_support_smoke_test.cpp

    # Approval tests - Morph artifact detection (005-morph-system SC-003)
    approval/morph_artifact_test.cpp

    # Unit tests - MorphPad UI (006-morph-ui)
    unit/morph_pad_test.cpp
    unit/morph_link_test.cpp

    # Unit tests - Sweep System (007-sweep-system)
    dsp/sweep_morph_link_tests.cpp
    dsp/custom_curve_tests.cpp
    dsp/sweep_intensity_tests.cpp
    dsp/sweep_processor_tests.cpp
    dsp/sweep_lfo_tests.cpp
    dsp/sweep_envelope_tests.cpp

    # Unit tests - Oversampling System (009-intelligent-oversampling)
    dsp/oversampling_utils_tests.cpp
    dsp/oversampling_single_type_tests.cpp
    dsp/oversampling_morph_tests.cpp
    dsp/oversampling_limit_tests.cpp
    dsp/oversampling_crossfade_tests.cpp
    dsp/oversampling_integration_tests.cpp
    dsp/oversampling_performance_tests.cpp

    # Per-type render matrix through the Processor (audit T6.01)
    dsp/type_render_matrix_test.cpp
    # Type rate rows: Tape_Warmth, Ring Saturation and Feedback residuals localised (block-rate audit T5.44)
    dsp/type_rate_localisation_test.cpp
    dsp/phase6_ruling_probes_test.cpp

    # Output safety clipper (drive re-stage ruling 2026-11-10)
    dsp/output_safety_clipper_tests.cpp

    # Morph continuity and on-node behaviour through the Processor (audit T6.06)
    dsp/morph_continuity_test.cpp

    # Unit tests - Preset Serialization (010-preset-system)
    unit/preset/serialization_round_trip_test.cpp
    # The component-state bytes are pinned (state-path audit T4, route C)
    unit/preset/state_writer_pin_test.cpp
    # The reader's normalized -> plain conversions, one copy (state-path audit T4, route C)
    unit/preset/state_reader_conversions_test.cpp
    # A default ComponentState is a fresh processor's state (state-path audit T4, route C)
    unit/preset/component_state_defaults_test.cpp
    # A saved state reloads to itself (state-path audit T4, route C)
    unit/preset/state_fixed_point_test.cpp
    unit/preset/state_one_reader_test.cpp
    # Factory presets come back from Processor::getState unchanged (state-path audit T4.1)
    unit/preset/factory_preset_round_trip_test.cpp

    # Unit tests - Preset Integration (010-preset-system)
    unit/controller/preset_integration_test.cpp

    # A browser preset load runs Processor::setState (fix plan T1.38, R-204)
    unit/controller/preset_browser_load_test.cpp
    unit/controller/preset_state_paths_test.cpp   # specs/state-path-audit: the shared one-writer / one-apply probe
    unit/process_allocation_test.cpp   # audio-thread allocation guard (process_allocation_probe.h)
    unit/block_rate_test.cpp           # block size and sample rate (B1..B4, block_rate_probe.h, block_rate_baseline.txt)
    unit/processor_reactivate_fresh_test.cpp   # a re-activated instance renders what a fresh one renders (block-rate T9.14)

    # Editor open/close lifecycle regression (willClose UAF guard)
    unit/controller/editor_lifecycle_test.cpp

    # Controller <-> processor state codec (audit T1.17)
    unit/controller/controller_state_codec_test.cpp

    # Type-specific shape-slot menus in the live editor (audit T1.19)
    unit/controller/menu_population_test.cpp

    # Proxy / node / pad / selector parameter wiring (audit T1.20)
    unit/controller/node_proxy_wiring_test.cpp

    # MIDI learn: event bus, IMidiLearn completion, persisted scope (audit T1.18)
    unit/controller/midi_learn_wiring_test.cpp

    # editor.uidesc control inventory (audit T2.22)
    unit/controller/uidesc_inventory_test.cpp

    # Editor screenshots for layout review (hidden [.][screenshots])
    unit/controller/editor_screenshot_test.cpp

    # MANUAL.md names every user-facing parameter, distortion type and factory preset ([disrumpo][docs]).
    unit/manual_coverage_test.cpp

    # DSP sources (needed for tests)
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/dsp/distortion_adapter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/dsp/morph_engine.cpp

    # Processor source (needed for serialization tests) -- split into
    # core/state/params/messaging (D2)
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/state/component_state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_params.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_messaging.cpp

    # VST3 SDK sources (needed for serialization round-trip tests)
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp

    # UI sources (needed for MorphPad tests)
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/morph_pad.cpp

    # Integration tests - Preset Browser (010-preset-system)
    integration/preset/preset_browser_e2e_test.cpp
    integration/preset/preset_save_test.cpp
    integration/preset/preset_search_test.cpp
    integration/preset/factory_preset_validation_test.cpp
    integration/preset/preset_description_test.cpp

    # Unit tests - MIDI CC Manager (012-progressive-disclosure)
    unit/midi_cc_manager_test.cpp

    # Level-meter windows: accumulation, merge, NaN input, Tier 3 (IEEE TU)
    unit/meter_window_test.cpp

    # Level-meter ballistics: attack, hold, release, RMS window, clip latch
    unit/meter_ballistics_test.cpp

    # Unit tests - Accessibility (012-progressive-disclosure)
    unit/accessibility_test.cpp

    # Unit tests - Keyboard Shortcuts (012-progressive-disclosure)
    unit/keyboard_shortcut_test.cpp

    # Unit tests - COptionMenu item population
    unit/menu_items_test.cpp

    # Integration tests
    integration/band_management_integration_test.cpp
    integration/expand_collapse_test.cpp
    integration/resize_test.cpp
    integration/modulation_panel_test.cpp
    integration/midi_learn_integration_test.cpp
    integration/state_persistence_test.cpp
    integration/node_editor_test.cpp
    integration/sweep_band_intensity_test.cpp
    integration/modulation_audio_path_test.cpp
    integration/host_transport_adoption_test.cpp
    integration/modulation_cell_test.cpp       # BR-014, BR-017, BR-019: modulation on the reference cell (T3.28)
    integration/automation_delivery_test.cpp   # BR-018: real automation policies, drive / tone smoothers (T3.29)
    integration/processor_audio_output_test.cpp
    integration/processor_lifecycle_state_test.cpp
    integration/processor_stereo_test.cpp
    integration/processor_sweep_test.cpp
    integration/chaos_distortion_wiring_test.cpp
    integration/multi_node_distortion_test.cpp
    integration/bitcrush_noise_repro_test.cpp
    integration/processor_cpu_test.cpp
    integration/processor_rate_parity_test.cpp
    integration/processor_automation_test.cpp

    # Integration tests - DataExchange spectrum pipeline
    integration/data_exchange_spectrum_test.cpp
    # Displays keep receiving audio across reactivations; teardown in any order is safe
    integration/display_delivery_test.cpp

    # Controller sources (needed for DataExchange integration tests)
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/parameter_registration.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/visibility_controllers.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/animated_expand_controller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/keyboard_shortcut_handler.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/spectrum_display.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/sweep_indicator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/custom_curve_editor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/dynamic_node_selector.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/node_editor_border.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/views/level_meter_view.cpp

    # Stubs for GetPluginFactory/moduleHandle + SDK symbols (needed by vstgui_support on Linux)
    vstgui_test_stubs.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
)

target_link_libraries(disrumpo_tests
    PRIVATE
        KrateDSP
        KratePluginsShared
        Catch2::Catch2
        test_helpers
        sdk
        sdk_hosting
        vstgui_support
)

target_include_directories(disrumpo_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_SOURCE_DIR}/tests
        ${vst3sdk_SOURCE_DIR}
)

target_compile_definitions(disrumpo_tests
    PRIVATE
        DISRUMPO_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources"
        DISRUMPO_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        DISRUMPO_BLOCK_RATE_BASELINE="${CMAKE_CURRENT_SOURCE_DIR}/block_rate_baseline.txt"
)

target_compile_features(disrumpo_tests PRIVATE cxx_std_20)

# ==============================================================================
# Disable -ffast-math for files requiring IEEE 754 compliance
# ==============================================================================
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(
        unit/crossover_network_test.cpp
        unit/band_processing_test.cpp
        unit/distortion_adapter_test.cpp
        unit/morph_weight_computation_test.cpp
        unit/morph_mode_test.cpp
        unit/morph_transition_test.cpp
        unit/morph_interpolation_test.cpp
        unit/morph_processor_cap_test.cpp
        unit/morph_band_integration_test.cpp
        unit/morph_pad_test.cpp
        approval/morph_artifact_test.cpp
        integration/band_management_integration_test.cpp
        dsp/sweep_morph_link_tests.cpp
        dsp/custom_curve_tests.cpp
        dsp/sweep_intensity_tests.cpp
        dsp/sweep_processor_tests.cpp
        dsp/sweep_lfo_tests.cpp
        dsp/sweep_envelope_tests.cpp
        integration/sweep_band_intensity_test.cpp
        integration/processor_audio_output_test.cpp
        integration/processor_lifecycle_state_test.cpp
        integration/processor_stereo_test.cpp
        integration/processor_sweep_test.cpp
        dsp/type_render_matrix_test.cpp
        dsp/morph_continuity_test.cpp
        integration/processor_rate_parity_test.cpp
        integration/processor_automation_test.cpp
        unit/spectrum_analyzer_test.cpp
        unit/test_support_smoke_test.cpp
        unit/meter_window_test.cpp
        PROPERTIES COMPILE_FLAGS "-fno-fast-math -fno-finite-math-only -ffp-contract=off"
    )
endif()

# CTest Integration
catch_discover_tests(disrumpo_tests REPORTER console)

# editor.uidesc geometry lint (audit T3.03, D-152): no overlap outside the audited allow list, nothing out of bounds.
find_program(KRATE_NODE_EXECUTABLE node)
if(KRATE_NODE_EXECUTABLE)
    add_test(NAME disrumpo_uidesc_inventory
        COMMAND ${KRATE_NODE_EXECUTABLE} tools/uidesc-inventory.js plugins/disrumpo/resources/editor.uidesc --check
                --allow plugins/disrumpo/tests/uidesc_overlaps_allowed.json
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

# Precompiled Catch2 + STL when KRATE_TEST_PCH is ON (cmake/KrateTestPch.cmake); after the per-source flag blocks above.
krate_test_pch(disrumpo_tests)
