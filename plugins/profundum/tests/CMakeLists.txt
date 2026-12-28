# ==============================================================================
# Profundum Plugin Tests
# ==============================================================================

# This list is ENUMERATED, not globbed - an unregistered TU silently drops out of
# the build and its cases never run (Catch2 reports "No tests ran", exit code 0).
add_executable(profundum_tests
    unit/test_main.cpp
    unit/processor_bus_test.cpp
    unit/param_denorm_test.cpp
    unit/state_roundtrip_test.cpp
    unit/midi_event_test.cpp
    unit/lifecycle_test.cpp
    unit/controller/editor_lifecycle_test.cpp
    unit/controller/editor_screenshot_test.cpp
    unit/controller/editor_windows_test.cpp   # two editor windows at once
    unit/controller/editor_windows_hooks.h   # what the editor windows probe needs to know of the plugin
    unit/controller/state_fingerprint_test.cpp   # hidden: parameters and state bytes to a file (Krate Demo Phase 27)
    integration/processor_audio_test.cpp
    integration/param_flow_test.cpp
    integration/processor_cpu_test.cpp

    # Phase 11
    unit/param_table_test.cpp
    unit/state_v2_test.cpp
    unit/midi_mapping_test.cpp
    unit/phase11_alloc_test.cpp
    integration/param_wiring_test.cpp
    integration/state_restore_render_test.cpp
    integration/restore_handoff_order_test.cpp   # block-rate T3.2 (BR-244)
    integration/copy_compare_test.cpp
    integration/tail_test.cpp
    integration/param_path_audibility_test.cpp
    integration/mono_sum_params_test.cpp
    integration/determinism_test.cpp
    integration/band_level_metric_test.cpp

    # Phase 12
    integration/main_page_render_set_test.cpp   # [.listen] FR-006 render set (T010; P-1 ruling, spec FR-001)
    unit/spectrum_producer_test.cpp
    unit/state_v3_test.cpp
    unit/component_state_paths_test.cpp   # state-path Phase 5 T9.7: one state through both load paths
    unit/controller/editor_layout_test.cpp
    unit/controller/morph_component_test.cpp
    unit/controller/macro_ui_test.cpp
    unit/controller/spread_curve_test.cpp
    unit/controller/editor_sync_test.cpp
    unit/controller/custom_view_laws_test.cpp
    unit/controller/ui_views_test.cpp
    integration/spectrum_frame_test.cpp
    integration/main_page_sanity_test.cpp
    integration/main_page_audibility_test.cpp   # SC-006 (a) rows (T039, ruled 2026-10-24)

    # Phase 13
    unit/preset/preset_library_test.cpp
    unit/preset/preset_description_test.cpp   # FR-065 / SC-033 (b) (T037)
    unit/manual_coverage_test.cpp
    integration/preset_browser_test.cpp
    integration/preset_state_paths_test.cpp   # state-path-audit: the shared probe
    unit/process_allocation_test.cpp   # audio-thread allocation guard (process_allocation_probe.h)
    unit/block_rate_test.cpp           # block-size / sample-rate probe (block_rate_probe.h)
    integration/rate_stage_attribution_test.cpp   # block-rate T5.43 (BR-228, BR-242, BR-230)
    integration/preset_rt_test.cpp
    integration/preset_probe_test.cpp
    integration/preset_showcase_test.cpp
    integration/preset_sweep_test.cpp

    # Phase 14
    integration/morph_mod_processor_test.cpp
    integration/morph_mod_preset_test.cpp

    # The plugin's own TUs come from profundum_core, linked below; the SDK MemoryStream is a source, as in the plugin.
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp

    # SDK hosting helpers (HostApplication, HostMessage, HostAttributeList)
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp

    # Stubs for GetPluginFactory/moduleHandle + SDK module init (Linux linker)
    vstgui_test_stubs.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
)

# `sdk` AFTER `vstgui_support` - see the comment in vstgui_test_stubs.cpp.
target_link_libraries(profundum_tests
    PRIVATE
        profundum_core
        KrateDSP
        hwy  # T040: goertzel_bank_simd.cpp
        KratePluginsShared
        Catch2::Catch2
        test_helpers
        vstgui_support
        sdk
)

target_include_directories(profundum_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/tests
        ${vst3sdk_SOURCE_DIR}
        ${vst3sdk_SOURCE_DIR}/vstgui4
        # read-only Phase 9 test helpers for SC-018 / SC-019 (plan 6.4; FR-070 forbids edits, not includes)
        ${CMAKE_SOURCE_DIR}/dsp/tests/unit/systems
        # Phase 13
        ${CMAKE_SOURCE_DIR}/tools
        ${CMAKE_SOURCE_DIR}/tests/test_helpers
)

target_compile_features(profundum_tests PRIVATE cxx_std_20)

# Tests locate resources/editor.uidesc through PROFUNDUM_RESOURCES_DIR.
target_compile_definitions(profundum_tests
    PRIVATE
        PROFUNDUM_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources"
        PROFUNDUM_BLOCK_RATE_BASELINE="${CMAKE_CURRENT_SOURCE_DIR}/block_rate_baseline.txt"
        # Phase 13: auEvidenceDir (moved header) and the factory preset tree
        KRATE_DSP_TESTS_DIR="${CMAKE_SOURCE_DIR}/dsp/tests"
        PROFUNDUM_PRESETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources/presets"
)

# Disable -ffast-math for IEEE 754 compliant NaN/Inf handling.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(
        unit/param_denorm_test.cpp         # normalized NaN
        unit/state_roundtrip_test.cpp      # NaN / +Inf per float field
        unit/lifecycle_test.cpp            # NaN sample rate; bit-pattern finiteness
        unit/midi_event_test.cpp           # bit-pattern finiteness over renders
        integration/processor_audio_test.cpp
        integration/param_flow_test.cpp
        # Phase 11 (build non-finite values or compare bits)
        unit/param_table_test.cpp
        unit/state_v2_test.cpp
        unit/midi_mapping_test.cpp
        unit/phase11_alloc_test.cpp
        integration/param_wiring_test.cpp
        integration/state_restore_render_test.cpp
        integration/copy_compare_test.cpp
        integration/tail_test.cpp
        integration/param_path_audibility_test.cpp
        integration/mono_sum_params_test.cpp
        integration/determinism_test.cpp
        integration/band_level_metric_test.cpp
        # Phase 12
        integration/main_page_render_set_test.cpp  # bit-pattern finiteness over renders
        unit/spectrum_producer_test.cpp            # NaN f0 / NaN sample; bit-pattern normal check
        unit/state_v3_test.cpp
        integration/spectrum_frame_test.cpp
        integration/main_page_sanity_test.cpp
        integration/main_page_audibility_test.cpp
        # Phase 13 (bit-pattern finiteness)
        unit/preset/preset_library_test.cpp
        unit/manual_coverage_test.cpp
        integration/preset_browser_test.cpp
        integration/preset_rt_test.cpp
        integration/preset_probe_test.cpp
        integration/preset_showcase_test.cpp
        integration/preset_sweep_test.cpp
        # Phase 14 (bit comparisons, bit-pattern finiteness)
        integration/morph_mod_processor_test.cpp
        integration/morph_mod_preset_test.cpp
        PROPERTIES COMPILE_FLAGS "-fno-fast-math -fno-finite-math-only -ffp-contract=off"
    )
    # integration/processor_cpu_test.cpp is DELIBERATELY ABSENT: the timed code must
    # run in the shipping FP mode (plugins/vorago/tests/CMakeLists.txt:159-160).
endif()

# CTest Integration
catch_discover_tests(profundum_tests REPORTER console)

# Krate Demo Phase 11: the Presentation API's cases, Windows presentation builds only (before the PCH and unity calls).
if(KRATE_PRESENTATION_API)
    target_sources(profundum_tests PRIVATE
        unit/presentation/presentation_test_window.h
        unit/presentation/presentation_test_window.cpp   # the only one that includes windows.h; never wrapped
        unit/presentation/presentation_session.h
        unit/presentation/presentation_session.cpp
        unit/presentation/presentation_test_access.h
        unit/presentation/presentation_test_access.cpp
        unit/presentation/presentation_oracle.h
        unit/presentation/presentation_oracle.cpp
        unit/presentation/presentation_menus_test.cpp
        unit/presentation/presentation_schema_test.cpp
        unit/presentation/presentation_errors_test.cpp
        unit/presentation/presentation_tabs_test.cpp
        unit/presentation/presentation_highlight_test.cpp
        unit/presentation/presentation_popup_test.cpp
        unit/presentation/presentation_tooltip_test.cpp
        unit/presentation/presentation_state_test.cpp
        unit/presentation/presentation_lifecycle_test.cpp
        unit/presentation/presentation_threads_test.cpp
        unit/presentation/presentation_two_editors_test.cpp
        unit/presentation/presentation_conformance_test.cpp
        unit/presentation/presentation_highlight_look_test.cpp    # Krate Demo Phase 23
        unit/presentation/presentation_reference_rects_test.cpp   # Krate Demo Phase 23
    )
    target_link_libraries(profundum_tests PRIVATE nlohmann_json::nlohmann_json)
    target_compile_definitions(profundum_tests PRIVATE
        PROFUNDUM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
        PROFUNDUM_DEMO_METADATA="${CMAKE_CURRENT_SOURCE_DIR}/../demo/metadata.json"
    )
endif()

# Precompiled Catch2 + STL when KRATE_TEST_PCH is ON (cmake/KrateTestPch.cmake); after the per-source flag blocks above (P-9).
krate_test_pch(profundum_tests)
krate_test_unity(profundum_tests)
