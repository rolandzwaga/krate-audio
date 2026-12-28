# ==============================================================================
# Shared Plugin Tests
# ==============================================================================
# Tests for shared UI components (ColorUtils, StepPatternEditor, etc.)
# ==============================================================================

add_executable(shared_tests
    test_main.cpp
    test_color_utils.cpp
    test_step_pattern_editor.cpp
    test_arp_lane_editor.cpp
    test_arp_lane_container.cpp
    test_arp_lane_header.cpp
    test_arp_modifier_lane.cpp
    test_arp_condition_lane.cpp
    test_icon_segment_button_font.cpp
    test_parameter_helpers_defaults.cpp
    test_playhead_trail.cpp
    test_transform.cpp
    test_copy_paste.cpp
    test_euclidean_dot_display.cpp
    test_color_scheme.cpp
    test_toggle_button.cpp
    test_xy_morph_pad.cpp
    test_adsr_display.cpp
    test_adsr_expanded_overlay.cpp   # Membrum audit T6.6 (MB-114)
    test_oscillator_type_selector.cpp
    test_lfo_shape_selector.cpp
    test_midi_event_dispatcher.cpp
    test_sustain_latch.cpp
    test_block_event_cursor.cpp      # specs/block-rate-audit T2.2: the shared BlockEventCursor (design 2.2)
    test_block_automation.cpp        # specs/block-rate-audit T2.3: the shared BlockAutomation (design 2.3)
    test_host_transport.cpp          # specs/block-rate-audit T2.4: the shared HostTransport (design 2.5)
    test_process_bus.cpp             # specs/block-rate-audit T2.5: the shared process bus view (design 2.6)
    test_block_slicer.cpp            # specs/block-rate-audit T2.7: renderSliced, renderAtItems, HostBlockSlicer (design 2.4)
    test_version_compare.cpp
    test_update_checker.cpp
    test_editor_zoom.cpp             # specs/ui-zoom Phase 0: steps, store, KrateVST3Editor zoom, controls, probe
    test_shared_display_bridge.cpp

    # Seraphis Phase 12 (T013 / FR-028a). This TU is the SINGLE owner of the
    # global allocation-operator replacements in shared_tests (it includes
    # <allocation_operator_overrides.h>); no other file in this list may include
    # that header, or the binary fails to link on duplicate symbols.
    test_allocation_detector.cpp
    test_preset_description.cpp   # FR-065 / SC-033 (Profundum Phase 13 T037)
    test_preset_save_failure.cpp  # specs/state-path-audit T0 (F9)
    test_preset_state_transport.cpp  # specs/state-path-audit T1 / T5 shared step
    test_preset_state_paths_probe.cpp  # specs/state-path-audit T8 part A: the probe's own self-test
    test_block_rate_probe.cpp  # specs/block-rate-audit T1.1: the block-rate probe's own self-test
    # specs/krate-demo-phase27: every editor window on its own
    test_view_slot.cpp
    test_window_watcher.cpp
    test_editor_windows.cpp
    test_picker_instances.cpp
    test_editor_windows_probe.cpp

    # Stubs for GetPluginFactory and moduleHandle (needed by vstgui_support on Linux)
    vstgui_test_stubs.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp   # T037: component stream for savePreset
    # state-path-audit T1: HostApplication gives the test pair a host context, so allocateMessage() works
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp
)

target_link_libraries(shared_tests
    PRIVATE
        KratePluginsShared
        KrateDSP
        Catch2::Catch2
        test_helpers
        sdk
        vstgui_support
        nlohmann_json::nlohmann_json
)

target_include_directories(shared_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_SOURCE_DIR}/tests
        ${vst3sdk_SOURCE_DIR}
)

target_compile_features(shared_tests PRIVATE cxx_std_20)

# SDK source we cannot modify: memcpy / memset over PClassInfo structs (GCC -Wclass-memaccess).
set_source_files_properties(${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
    PROPERTIES COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU>:-Wno-class-memaccess>")

# SDK source we cannot modify: virtual destructors inside final classes in hostclasses.h (clang
# -Wunnecessary-virtual-specifier, which -Wall enables; macOS CI). Probe: root CMakeLists.txt.
if(KRATE_CXX_HAS_WUNNECESSARY_VIRTUAL_SPECIFIER)
    set_source_files_properties(${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
        PROPERTIES COMPILE_OPTIONS "-Wno-unnecessary-virtual-specifier")
endif()

# Krate Manager Phase 3 (FR-046): the committed feed fixtures the "one v2 plugin among eight v1 plugins" case reads.
target_compile_definitions(shared_tests
    PRIVATE
        SHARED_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tools/feed-contract/fixtures"
)

# specs/krate-demo-phase27: the count of living window watchers exists in this program only (window_watcher.h).
target_compile_definitions(shared_tests PRIVATE KRATE_EDITOR_WINDOWS_TEST_COUNT=1)

# Compiler warnings
if(MSVC)
    target_compile_options(shared_tests PRIVATE
        /W4
        /permissive-
        /Zc:__cplusplus
        /wd4100
        /wd4458
    )
else()
    target_compile_options(shared_tests PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wno-unused-parameter
    )
endif()

# Linux: the update checker's libcurl fetch, tested against a loopback httplib server
if(UNIX AND NOT APPLE)
    target_sources(shared_tests PRIVATE
        test_libcurl_fetch.cpp
        test_host_run_loop_bridge.cpp   # Carla's IPlugFrame-only run loop (Linux iids)
        test_x11_frame_lifecycle.cpp    # editor reopen / queued X events on a real X display (CI: xvfb-run)
    )
    target_link_libraries(shared_tests PRIVATE httplib::httplib)
endif()

# IEEE 754 compliance: test_oscillator_type_selector.cpp uses std::isnan/std::isinf
# which are broken by -ffast-math (VST3 SDK enables it globally)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(
        test_oscillator_type_selector.cpp
        test_lfo_shape_selector.cpp
        PROPERTIES COMPILE_FLAGS "-fno-fast-math -fno-finite-math-only -ffp-contract=off"
    )
endif()

# Krate Demo (FR-111, user ruling R-OPT): presentation cases exist only in a Windows presentation build.
if(KRATE_PRESENTATION_API)
    target_sources(shared_tests PRIVATE
        test_presentation_contract.cpp   # Krate Demo Phase 2 (FR-060)
        test_presentation_vst3.cpp       # Phase 3 (7.2)
        # Phase 17 (7.2): the helper that two plugins share, against a made-up editor
        presentation_helper_editor.cpp
        test_presentation_helper.cpp
        test_presentation_helper_bindings.cpp
        test_presentation_helper_panels.cpp
        test_presentation_helper_styles.cpp)   # Krate Demo Phase 23
    target_link_libraries(shared_tests PRIVATE krate_presentation_vst3 krate_presentation_helper)
    target_compile_definitions(shared_tests PRIVATE
        KRATE_PRESENTATION_WIRE_DIR="${CMAKE_SOURCE_DIR}/apps/krate-demo/contracts/presentation"
        KRATE_PRESENTATION_HELPER_DIR="${CMAKE_SOURCE_DIR}/plugins/shared/src/presentation/helper")
    foreach(_iso presentation_contract_isolation presentation_wire_codec_isolation)   # SC-011
        add_library(${_iso} OBJECT ${_iso}.cpp)
        target_include_directories(${_iso} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
        target_compile_features(${_iso} PRIVATE cxx_std_20)
        target_compile_options(${_iso} PRIVATE /W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458)   # shared_tests' flags
        add_dependencies(shared_tests ${_iso})
    endforeach()
endif()

# CTest Integration
catch_discover_tests(shared_tests REPORTER console)

# Precompiled Catch2 + STL when KRATE_TEST_PCH is ON (cmake/KrateTestPch.cmake); after the per-source flag blocks above.
krate_test_pch(shared_tests)
krate_test_unity(shared_tests)
