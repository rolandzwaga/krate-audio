# ==============================================================================
# Iterum Plugin Tests
# ==============================================================================
# Constitution Principle VIII: Testing Discipline
# - Plugin tests verify controller, parameters, preset, and UI functionality
# - Unit tests and approval tests for the Iterum plugin
# ==============================================================================

# ==============================================================================
# Plugin Unit Tests
# ==============================================================================
add_executable(plugin_tests
    # Controller tests
    unit/controller/visibility_controller_multi_control_test.cpp
    unit/controller/visibility_controller_null_safety_test.cpp

    # Parameter tests
    unit/parameters/dropdown_mappings_test.cpp
    unit/parameters/bbd_params_test.cpp
    unit/parameters/digital_params_test.cpp
    unit/parameters/freeze_params_test.cpp
    unit/parameters/granular_params_test.cpp
    unit/parameters/mix_scale_consistency_test.cpp
    unit/parameters/mode_defaults_test.cpp
    unit/parameters/multitap_params_test.cpp
    unit/parameters/pingpong_params_test.cpp
    unit/parameters/readout_format_test.cpp
    unit/parameters/reverse_params_test.cpp
    unit/parameters/shimmer_params_test.cpp
    unit/parameters/spectral_params_test.cpp
    unit/parameters/tape_params_test.cpp

    # Preset tests
    unit/preset/platform_paths_test.cpp
    unit/preset/preset_data_source_test.cpp
    unit/preset/preset_info_test.cpp
    unit/preset/preset_loading_consistency_test.cpp
    unit/preset/preset_manager_test.cpp
    unit/preset/preset_mix_floor_test.cpp
    # A browser load runs the processor's setState ([iterum][presets][state]; fix plan T1.41, R-209)
    unit/preset/preset_browser_load_test.cpp
    unit/preset/preset_state_paths_test.cpp   # specs/state-path-audit: the shared one-writer / one-apply probe
    unit/process_allocation_test.cpp   # audio-thread allocation guard (process_allocation_probe.h)
    unit/block_rate_test.cpp           # block size / sample rate bars B1..B4 (block_rate_probe.h, block_rate_baseline.txt)
    # Factory presets come back from Processor::getState unchanged (state-path audit T4.1)
    unit/preset/factory_preset_round_trip_test.cpp
    # The component-state bytes are pinned (state-path audit T4, route C)
    unit/preset/state_writer_pin_test.cpp
    unit/preset/component_state_paths_test.cpp   # state-path Phase 5 T9.4: one state through both load paths

    # Processor tests
    unit/processor/mode_crossfade_tests.cpp
    unit/processor/mode_switch_buffer_retention_test.cpp
    unit/processor/mix_parameter_conversion_test.cpp
    # Processor::process driven through HostProcessData: the MultiTap Tempo output, the Custom Length tail and the
    # morph into Custom (specs/iterum-tap-editor/design.md row 4)
    unit/processor/multitap_tempo_output_test.cpp
    unit/processor/spectral_fft_and_inplace_test.cpp
    # Freeze through Processor::process: the song position, the capture state tail, a restored Hold, the infinite
    # tail and the Drones CPU budget (specs/iterum-freeze/design.md rows P4, P10, P11)
    unit/processor/freeze_transport_test.cpp
    unit/processor/freeze_preset_probe_test.cpp
    # process() runs with FTZ / DAZ whatever the caller's floating-point mode ([iterum][numerics][denormal])
    unit/processor/denormal_mode_test.cpp
    # A host block above the declared maximum stays inside every buffer (block-rate audit T3.25, BR-135 / BR-008)
    unit/processor/host_block_above_maximum_test.cpp
    # Host automation through the shared BlockAutomation rules: the smoothed output gain, a mode switch at its offset,
    # a pending value in getState (block-rate audit T3.26, BR-002 / BR-003)
    unit/processor/automation_delivery_test.cpp

    # UI tests
    unit/ui/preset_browser_logic_test.cpp
    unit/ui/preset_search_e2e_test.cpp
    unit/ui/preset_search_test.cpp
    unit/ui/preset_selection_test.cpp
    unit/ui/search_debounce_test.cpp
    unit/ui/search_integration_test.cpp
    unit/ui/tap_pattern_editor_test.cpp
    unit/ui/tap_pattern_editor_view_test.cpp

    # VST tests
    unit/vst/control_visibility_test.cpp
    unit/vst/controller_readout_test.cpp
    unit/vst/digital_width_param_test.cpp
    unit/vst/multitap_visibility_test.cpp
    unit/vst/pattern_button_style_test.cpp
    unit/vst/editor_lifecycle_test.cpp
    unit/vst/granular_tempo_sync_ui_test.cpp
    unit/vst/string_list_parameter_test.cpp
    unit/vst/toggle_control_test.cpp
    unit/vst/version_display_test.cpp
    unit/vst/editor_windows_hooks.h   # what the editor windows probe needs to know of the plugin
    unit/vst/editor_windows_test.cpp   # two editor windows at once (editor_windows_probe.h)
    unit/vst/state_fingerprint_test.cpp   # hidden: parameters and state bytes to a file (Krate Demo Phase 27)

    # Editor open/close lifecycle regression (willClose UAF guard) -- builds the
    # real view tree via IPlugView::attached() and runs verifyView/willClose.
    unit/vst/editor_open_close_test.cpp

    # One headless screenshot per delay mode (hidden [.][screenshots]; node tools/gen-screenshots.js iterum).
    unit/vst/editor_screenshot_test.cpp
    unit/vst/tap_editor_screenshot_test.cpp
    unit/vst/freeze_screenshot_test.cpp

    # MANUAL.md names every user-facing parameter, mode and factory preset ([iterum][docs]).
    unit/vst/manual_coverage_test.cpp

    # Every control of every mode live and of the designed widget, the conditional groups and the Sync retag
    # ([iterum][ui]; specs/iterum-ui-redesign/design-system.md 9.4 step 3).
    unit/vst/editor_panels_test.cpp

    # The tap pattern editor through the controller: Copy, the parameter bridge, placement, tempo, load paths
    # ([iterum][ui][tap-editor]; specs/iterum-tap-editor/design.md row 6).
    unit/vst/tap_editor_controller_test.cpp

    # The plugin's own TUs come from iterum_core, linked below; the SDK MemoryStream is a source, as in the plugin.
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp

    # Source files needed for linking
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/processdata.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp

    # Stubs for GetPluginFactory/moduleHandle + SDK module init (needed by
    # vstgui_support, esp. on the Linux/valgrind lane).
    vstgui_test_stubs.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
)

target_link_libraries(plugin_tests
    PRIVATE
        iterum_core
        KrateDSP
        KratePluginsShared
        Catch2::Catch2
        test_helpers
        # vstgui_support (the full uidescription + plugin-bindings stack) is
        # required for VST3Editor in the open/close lifecycle test. It must come
        # before sdk so GNU ld resolves the SDK module-init symbols.
        vstgui_support
        sdk
)

target_include_directories(plugin_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_SOURCE_DIR}/tests
        ${vst3sdk_SOURCE_DIR}
        ${vst3sdk_SOURCE_DIR}/vstgui4
)

target_compile_definitions(plugin_tests
    PRIVATE
        ITERUM_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources"
        ITERUM_BLOCK_RATE_BASELINE="${CMAKE_CURRENT_SOURCE_DIR}/block_rate_baseline.txt"
)

target_compile_features(plugin_tests PRIVATE cxx_std_20)

# ==============================================================================
# Disable -ffast-math for files requiring IEEE 754 compliance
# ==============================================================================
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(
        unit/parameters/bbd_params_test.cpp
        unit/parameters/digital_params_test.cpp
            unit/parameters/freeze_params_test.cpp
        unit/parameters/granular_params_test.cpp
        unit/parameters/mix_scale_consistency_test.cpp
        unit/parameters/multitap_params_test.cpp
        unit/parameters/pingpong_params_test.cpp
        unit/parameters/readout_format_test.cpp
        unit/parameters/reverse_params_test.cpp
        unit/parameters/shimmer_params_test.cpp
        unit/parameters/spectral_params_test.cpp
        unit/parameters/tape_params_test.cpp
        unit/preset/preset_info_test.cpp
        unit/preset/preset_loading_consistency_test.cpp
        unit/preset/preset_manager_test.cpp
        unit/processor/mode_crossfade_tests.cpp
        unit/processor/mode_switch_buffer_retention_test.cpp
        unit/processor/mix_parameter_conversion_test.cpp
        PROPERTIES COMPILE_FLAGS "-fno-fast-math -fno-finite-math-only -ffp-contract=off"
    )
endif()

# SDK source we cannot modify: virtual destructors inside final classes in hostclasses.h (clang
# -Wunnecessary-virtual-specifier, which -Wall enables; macOS CI). Probe: root CMakeLists.txt.
if(KRATE_CXX_HAS_WUNNECESSARY_VIRTUAL_SPECIFIER)
    set_source_files_properties(${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
        PROPERTIES COMPILE_OPTIONS "-Wno-unnecessary-virtual-specifier")
endif()

# CTest Integration
catch_discover_tests(plugin_tests REPORTER console)

# ==============================================================================
# Approval Tests
# ==============================================================================
add_executable(approval_tests
    approval/test_approvals_main.cpp
)

target_link_libraries(approval_tests
    PRIVATE
        KrateDSP
        Catch2::Catch2
        ApprovalTests::ApprovalTests
        test_helpers
)

target_include_directories(approval_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_SOURCE_DIR}/tests
)

target_compile_features(approval_tests PRIVATE cxx_std_20)

# ApprovalTests uses __FILE__ to locate .approved.txt files relative to the
# source, so the binary can live in the standard output directory.
# WORKING_DIRECTORY set for CTest convenience only.
catch_discover_tests(approval_tests
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/approval
    REPORTER console
)

# Precompiled Catch2 + STL when KRATE_TEST_PCH is ON (cmake/KrateTestPch.cmake); after the per-source flag blocks above.
krate_test_pch(plugin_tests)
krate_test_unity(plugin_tests)
krate_test_pch(approval_tests)
krate_test_unity(approval_tests)
