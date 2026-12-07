# ==============================================================================
# Ruinae Plugin Tests
# ==============================================================================
# Engine tests (moved from dsp/tests/) and plugin-specific tests.
# ==============================================================================

# ==============================================================================
# Engine Tests (RuinaeEngine, RuinaeVoice, RuinaeEffectsChain)
# ==============================================================================
add_executable(ruinae_tests
    unit/test_main.cpp
    unit/ruinae_engine_test.cpp
    unit/allvoice_morph_cell_rate_test.cpp  # BR-049: AllVoice Morph cell staircase at six rates (hidden, run by name)
    unit/ruinae_engine_integration_test.cpp
    unit/ruinae_voice_test.cpp
    unit/sound_source_regression_test.cpp
    unit/ruinae_effects_chain_test.cpp

    # Harmonizer Parameter Tests (067-ruinae-harmonizer)
    unit/harmonizer_params_test.cpp

    # Flanger Parameter Tests (126-ruinae-flanger)
    unit/parameters/flanger_params_test.cpp

    # Oscillator Type-Specific Parameter Tests (068-osc-type-params)
    unit/parameters/osc_params_test.cpp
    unit/parameters/osc_state_test.cpp
    unit/vst/voice_osc_param_test.cpp
    unit/vst/engine_osc_param_test.cpp
    unit/vst/osc_ab_independence_test.cpp

    # Skip Event IMessage Tests (081-interaction-polish)
    unit/vst/skip_event_test.cpp

    # Plugin Shell Tests (045-plugin-shell)
    unit/processor_bus_test.cpp
    unit/processor_host_contract_test.cpp
    unit/dropdown_mappings_include_test.cpp
    unit/param_denorm_test.cpp
    unit/state_roundtrip_test.cpp
    unit/state_migration_test.cpp
    unit/state_one_reader_test.cpp
    unit/controller_params_test.cpp
    unit/controller_display_test.cpp

    # Macro/Rungler Parameter Tests (057-macros-rungler)
    unit/macro_params_test.cpp
    unit/rungler_params_test.cpp

    # Settings Parameter Tests (058-settings-drawer)
    unit/settings_params_test.cpp

    # Mod Matrix Tests (049-mod-matrix-grid)
    unit/mod_matrix_params_test.cpp
    integration/mod_matrix_grid_test.cpp
    integration/mod_ring_indicator_test.cpp
    integration/processor_audio_test.cpp
    # BR-181: the 12.47-16 kHz band at 96 / 192 kHz vs 44.1 kHz, per stage ([ruinae][sample_rate][attribution])
    integration/hf_band_rate_attribution_test.cpp
    # BR-182: the Xenoform / Glass_Automaton / Vowel_Ghost rate outliers, per section ([ruinae][sample_rate][attribution])
    integration/preset_rate_outlier_attribution_test.cpp
    # process() runs with FTZ / DAZ whatever the caller's floating-point mode ([ruinae][numerics][denormal])
    integration/denormal_mode_test.cpp
    integration/midi_events_test.cpp
    # R-052: the Arp Pitch source returns to zero when the arp leaves a Mod mode (moved out of block_size_invariance_test.cpp)
    integration/arp_pitch_source_reset_test.cpp
    # BR-139: a free-rate arp walks its pattern while the host is stopped (T3.19)
    integration/arp_stopped_transport_test.cpp
    # BR-034: note expression at the same 64-sample cell at every block size; policyOf vs the registration (T3.20)
    integration/controller_cell_timing_test.cpp
    # BR-175: arp rate / gate modulation read at every engine cell, the same at every block size (T3.21)
    integration/arp_modulation_timing_test.cpp
    integration/tempo_sync_test.cpp
    integration/param_flow_test.cpp
    integration/trance_gate_param_flow_test.cpp
    integration/harmonizer_param_flow_test.cpp
    integration/controller_state_test.cpp
    integration/mod_source_pipeline_test.cpp
    integration/morph_pad_modulation_test.cpp
    integration/reverb_volume_test.cpp
    integration/chorus_reverb_artifact_test.cpp

    # Voice Modulation → Filter Cutoff End-to-End Test
    integration/voice_mod_filter_test.cpp

    # Voice Modulation All Targets Regression Test
    integration/voice_mod_all_targets_test.cpp

    # Arpeggiator Tests (071-arp-engine-integration)
    unit/parameters/arpeggiator_params_test.cpp
    unit/processor/arp_integration_test.cpp
    unit/processor/arp_mod_integration_test.cpp
    unit/controller/arp_controller_test.cpp

    # Bottom Bar Tests (081-interaction-polish, Phase 8)
    unit/controller/bottom_bar_test.cpp

    # Arp Lane Parameter Flow Tests (079-layout-framework)
    integration/arp_lane_param_flow_test.cpp

    # Arp Step Count Dropdown Regression Tests
    integration/arp_step_count_dropdown_test.cpp

    # Arp Performance & Stress Tests (082-presets-polish)
    unit/arp_performance_test.cpp

    # Parameter-apply cost with unchanged envelope curves (ruinae audit R-001)
    unit/params_apply_performance_test.cpp

    # Arp End-to-End Preset Playback Test (082-presets-polish)
    unit/arp_preset_e2e_test.cpp

    # Preset Browser Tests (083-ruinae-preset-browser)
    unit/controller/preset_browser_test.cpp
    unit/controller/preset_state_paths_test.cpp   # specs/state-path-audit: the shared one-writer / one-apply probe
    unit/process_allocation_test.cpp   # audio-thread allocation guard (process_allocation_probe.h)
    unit/block_rate_test.cpp           # block size and sample rate (B1..B4, block_rate_probe.h, block_rate_baseline.txt)

    # Chord/Inversion Lane Disabled State Tests (arp-chord-lane)
    unit/controller/chord_lane_disabled_test.cpp

    # Editor open/close lifecycle regression (willClose UAF guard)
    unit/controller/editor_lifecycle_test.cpp
    unit/controller/editor_screenshot_test.cpp
    unit/controller/mod_source_view_teardown_test.cpp
    unit/controller/view_switch_lifecycle_test.cpp

    # Preset Format Compatibility Tests (generator ↔ processor)
    unit/preset_format_compat_test.cpp
    unit/factory_preset_round_trip_test.cpp   # state-path audit T4: factory presets are fixed points of load and save

    # SC-004b: byte-identical MIDI regression after ArpeggiatorCore kNumLanes 9->10 (spec 142)
    unit/ruinae_byte_identical_post_lane10_test.cpp

    # Every factory preset must actually make a sound
    unit/factory_preset_audio_test.cpp

    # Preset Safety Tests (RTTransferT crash-proof loading)
    unit/preset_safety_test.cpp
    integration/preset_switch_safety_test.cpp

    # Voice Route RT Safety Tests (race condition fixes)
    unit/vst/voice_route_rt_safety_test.cpp

    # Chaos Wind Preset Audio Test (silence bug investigation)
    integration/chaos_wind_audio_test.cpp

    # Abyssal Preset Level Analysis Test (faint output investigation)
    integration/abyssal_level_test.cpp

    # Cathedral_Organ Preset Envelope Analysis Test (phantom boost investigation)
    integration/cathedral_organ_envelope_test.cpp

    # Euclidean_Bells Preset Level Analysis Test (faint output investigation)
    integration/euclidean_bells_level_test.cpp

    # MPE (MIDI Polyphonic Expression) Support Tests
    integration/mpe_test.cpp

    # Voice lifecycle and timing regression (audit fix plan T6.2)
    integration/voice_lifecycle_regression_test.cpp

    # Effects regression (audit fix plan T6.4)
    integration/fx_regression_test.cpp

    # Modulation Type Switching Tests (126-ruinae-flanger)
    unit/processor/modulation_type_test.cpp

    # Reverb Type Selection Tests (125-dual-reverb)
    unit/processor/reverb_type_test.cpp

    # Arpeggiator and modulation regression (audit fix plan T6.5)
    unit/processor/arp_regression_test.cpp
    integration/mod_regression_test.cpp

    # Block-rate audit T3.15: process() on the shared HostBlockSlicer (adoption step 1)
    unit/processor/slicer_wiring_test.cpp

    # Processor/Controller implementation (needed by plugin shell tests)
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_params.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_midi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/processor/processor_messaging.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_adsr.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_arp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_mod_matrix.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_param_display.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_presets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_settings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_verify_view.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/controller/controller_view_sync.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp

    # SDK hosting helpers (HostMessage, HostAttributeList) for IMessage tests
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp

    # Stubs for GetPluginFactory/moduleHandle + SDK module init (Linux linker)
    vstgui_test_stubs.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
)

target_link_libraries(ruinae_tests
    PRIVATE
        KrateDSP
        KratePluginsShared
        Catch2::Catch2
        test_helpers
        vstgui_support
        sdk
)

target_include_directories(ruinae_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/tests
        ${CMAKE_SOURCE_DIR}/tools
        ${vst3sdk_SOURCE_DIR}
        ${vst3sdk_SOURCE_DIR}/vstgui4
)

target_compile_features(ruinae_tests PRIVATE cxx_std_20)

# ==============================================================================
# Test Fixtures (spec 142: SC-004b Ruinae factory-preset golden MIDI)
# ==============================================================================
# Golden MIDI captures live in tests/fixtures/ and are committed to the repo
# (generated by tools/gen_v2_fixtures on the pre-feature parent commit). Pass
# the absolute path as a compile definition so tests can locate them.
target_compile_definitions(ruinae_tests
    PRIVATE
        RUINAE_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        RUINAE_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources"
        RUINAE_BLOCK_RATE_BASELINE="${CMAKE_CURRENT_SOURCE_DIR}/block_rate_baseline.txt"
)

# Disable -ffast-math for IEEE 754 compliant NaN handling
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(
        unit/ruinae_engine_test.cpp
        unit/ruinae_engine_integration_test.cpp
        unit/ruinae_voice_test.cpp
        unit/ruinae_effects_chain_test.cpp
        integration/processor_audio_test.cpp
        integration/midi_events_test.cpp
        integration/tempo_sync_test.cpp
        integration/param_flow_test.cpp
        integration/trance_gate_param_flow_test.cpp
        integration/harmonizer_param_flow_test.cpp
        integration/controller_state_test.cpp
        integration/mod_source_pipeline_test.cpp
        integration/morph_pad_modulation_test.cpp
        integration/reverb_volume_test.cpp
        integration/chorus_reverb_artifact_test.cpp
        integration/voice_mod_filter_test.cpp
        integration/voice_mod_all_targets_test.cpp
        unit/controller_params_test.cpp
        unit/controller_display_test.cpp
        unit/processor/arp_mod_integration_test.cpp
        integration/preset_switch_safety_test.cpp
        integration/chaos_wind_audio_test.cpp
        integration/abyssal_level_test.cpp
        integration/cathedral_organ_envelope_test.cpp
        integration/euclidean_bells_level_test.cpp
        unit/vst/voice_route_rt_safety_test.cpp
        unit/processor/reverb_type_test.cpp
        unit/processor/modulation_type_test.cpp
        integration/mpe_test.cpp
        unit/state_migration_test.cpp
        PROPERTIES COMPILE_FLAGS "-fno-fast-math -fno-finite-math-only -ffp-contract=off"
    )
endif()

# CTest Integration
catch_discover_tests(ruinae_tests REPORTER console)

# editor.uidesc geometry lint (audit T3.3, R-163..R-166): no overlap outside the audited allow list, nothing out of bounds.
find_program(KRATE_NODE_EXECUTABLE node)
if(KRATE_NODE_EXECUTABLE)
    add_test(NAME ruinae_uidesc_inventory
        COMMAND ${KRATE_NODE_EXECUTABLE} tools/uidesc-inventory.js plugins/ruinae/resources/editor.uidesc --check
                --allow plugins/ruinae/tests/uidesc_overlaps_allowed.json
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    # Counts quoted in MANUAL.md / README.md / docs/index.html (filter types, global sources, presets) match the code (audit T4.2, R-103).
    add_test(NAME ruinae_doc_counts
        COMMAND ${KRATE_NODE_EXECUTABLE} tools/lint-ruinae-doc-counts.js
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

# Precompiled Catch2 + STL when KRATE_TEST_PCH is ON (cmake/KrateTestPch.cmake); after the per-source flag blocks above.
krate_test_pch(ruinae_tests)
