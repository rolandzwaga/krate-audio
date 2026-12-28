# ==============================================================================
# KratePluginsShared - Shared Plugin Infrastructure Library
# ==============================================================================
# Constitution Principle VII: Modern CMake with target-based configuration
#
# Provides shared preset management, UI components, and platform abstractions
# used by all Krate Audio plugins (Iterum, Disrumpo, etc.).
#
# Namespace: Krate::Plugins
# ==============================================================================

set(SHARED_PLATFORM_SOURCES
    src/platform/preset_paths.h
    src/platform/preset_paths.cpp
    src/platform/accessibility_helper.h
    src/platform/accessibility_helper.cpp
)

# FR-025c/FR-027: macOS accessibility detection requires Objective-C++ (.mm)
if(APPLE)
    list(APPEND SHARED_PLATFORM_SOURCES
        src/platform/accessibility_helper.mm
    )
endif()

add_library(KratePluginsShared STATIC
    # Platform Abstraction
    ${SHARED_PLATFORM_SOURCES}

    # MIDI CC Management (Spec 012)
    src/midi/midi_cc_manager.h
    src/midi/midi_cc_manager.cpp

    # MIDI Event Dispatcher (shared processEvents boilerplate)
    src/midi/midi_event_dispatcher.h
    src/midi/sustain_latch.h
    src/processor/block_event_cursor.h  # block-rate design 2.2: the host block's event list as a cursor
    src/processor/block_automation.h    # block-rate design 2.3: the host block's parameter queues, read per point
    src/processor/host_transport.h      # block-rate design 2.5: one validity rule for the host transport
    src/processor/process_bus.h         # block-rate design 2.6: main-out guard, silent input, silence flags, tail
    src/processor/block_slicer.h        # block-rate design 2.4: renderSliced, renderAtItems, HostBlockSlicer

    # Preset Management
    src/preset/preset_manager_config.h
    src/preset/preset_info.h
    src/preset/preset_manager.h
    src/preset/preset_manager.cpp
    src/preset/preset_state_transport.h
    src/preset/preset_state_transport.cpp

    # Update Checker
    src/update/update_checker_config.h
    src/update/version_compare.h
    src/update/update_checker.h
    src/update/update_checker.cpp
    $<$<PLATFORM_ID:Darwin>:src/update/update_checker_mac.mm>

    # Update Banner UI
    src/ui/update_banner_view.h

    # Editor every createView returns (Linux: host run loop bridge, below)
    src/ui/krate_vst3_editor.h

    # Editor zoom: steps, ui_state.json store, the ZoomSegments / ZoomMenu controls (specs/ui-zoom)
    src/ui/editor_zoom.h
    src/ui/editor_zoom_store.cpp
    src/ui/zoom_control_view.h

    # Display Data Bridge (SharedDisplayBridge — Tier 3 visualizer fallback)
    src/display/shared_display_bridge.h
    src/display/shared_display_bridge.cpp
    src/display/display_bridge_log.h

    # UI Components
    src/ui/color_utils.h
    src/ui/arc_knob.h
    src/ui/fieldset_container.h
    src/ui/step_pattern_editor.h
    src/ui/xy_morph_pad.h
    src/ui/adsr_display.h
    src/ui/adsr_expanded_overlay.h
    src/ui/pitch_envelope_display.h
    src/ui/mod_matrix_types.h
    src/ui/mod_source_colors.h
    src/ui/bipolar_slider.h
    src/ui/mod_matrix_grid.h
    src/ui/mod_ring_indicator.h
    src/ui/mod_heatmap.h
    src/ui/oscillator_type_selector.h
    src/ui/lfo_shape_selector.h
    src/ui/toggle_button.h
    src/ui/search_debouncer.h
    src/ui/preset_browser_logic.h
    src/ui/category_tab_bar.h
    src/ui/category_tab_bar.cpp
    src/ui/preset_data_source.h
    src/ui/preset_data_source.cpp
    src/ui/preset_browser_view.h
    src/ui/preset_browser_view.cpp
    src/ui/preset_overlays.h
    src/ui/per_editor_views.h
    # Every editor window on its own (specs/krate-demo-phase27). No .cpp of this library may include window_watcher.h
    # or editor_windows.h: shared_tests compiles their class with KRATE_EDITOR_WINDOWS_TEST_COUNT (one definition).
    src/ui/view_slot.h
    src/ui/window_watcher.h
    src/ui/editor_windows.h
    src/ui/save_preset_dialog_view.h
    src/ui/save_preset_dialog_view.cpp
)

target_include_directories(KratePluginsShared
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
# SYSTEM: GCC otherwise reports -Wextra / -Wignored-qualifiers inside VSTGUI's own headers (vstguibase.h, cstring.h).
target_include_directories(KratePluginsShared SYSTEM
    PRIVATE
        ${vst3sdk_SOURCE_DIR}
        ${vst3sdk_SOURCE_DIR}/vstgui4
)

target_link_libraries(KratePluginsShared
    PUBLIC
        sdk
        vstgui
        KrateDSP
    PRIVATE
        nlohmann_json::nlohmann_json
)

# Windows: link WinHTTP for update checker HTTPS support
if(WIN32)
    target_link_libraries(KratePluginsShared PRIVATE winhttp)
endif()

# Linux: the update checker loads libcurl at runtime (dlopen) for HTTPS; no link-time dependency on it
if(UNIX AND NOT APPLE)
    target_sources(KratePluginsShared PRIVATE
        src/update/libcurl_fetch.h
        src/update/libcurl_fetch.cpp
        # VSTGUI's run loop for hosts that offer theirs only on IPlugFrame (Carla). The SDK defines the
        # Linux::IRunLoop / IEventHandler / ITimerHandler iids only on Linux.
        src/ui/host_run_loop_bridge.h
        src/ui/host_run_loop_bridge.cpp
        # Finishes cairo's state for VSTGUI's X connection before VSTGUI closes it (reopen crash, VSTGUI #376/#377)
        src/ui/x11_frame_lifecycle.h
        src/ui/x11_frame_lifecycle.cpp
    )
    target_link_libraries(KratePluginsShared PRIVATE ${CMAKE_DL_LIBS})
endif()

# FR-025c: macOS AppKit framework for accessibility detection (NSWorkspace API)
if(APPLE)
    find_library(APPKIT_FRAMEWORK AppKit)
    if(APPKIT_FRAMEWORK)
        target_link_libraries(KratePluginsShared PRIVATE ${APPKIT_FRAMEWORK})
    endif()
endif()

target_compile_features(KratePluginsShared PUBLIC cxx_std_20)

# macOS universal binary support (x86_64 + arm64)
# Uses VST3 SDK function - no-op on non-macOS platforms
smtg_target_setup_universal_binary(KratePluginsShared)

# ==============================================================================
# Compiler Warnings
# ==============================================================================
if(MSVC)
    target_compile_options(KratePluginsShared PRIVATE
        /W4
        /permissive-
        /Zc:__cplusplus
        /wd4100
        /wd4458
    )
    if(CMAKE_CXX_COMPILER_LAUNCHER OR CMAKE_C_COMPILER_LAUNCHER)
        target_compile_options(KratePluginsShared PRIVATE /Z7)
    endif()
else()
    target_compile_options(KratePluginsShared PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wno-unused-parameter
    )
endif()

# ==============================================================================
# Krate Demo: the Presentation API's VST3 transport (specs/krate-demo-phase3 plan §3.2, DS4; FR-111, FR-113)
# ==============================================================================
# Its own STATIC target, only in a Windows presentation build (cmake/KratePresentationApi.cmake); not part of
# KratePluginsShared and linked by no product plugin. MSVC flags inline: the option is Windows-only, and
# krate_plugin_set_warnings does not exist yet here (include(KratePlugin) follows add_subdirectory(plugins/shared)).
if(KRATE_PRESENTATION_API)
    add_library(krate_presentation_vst3 STATIC
        src/presentation/presentation_wire_codec.cpp
        src/presentation/vst3/presentation_transport.cpp
        src/presentation/vst3/presentation_controller_adapter.cpp
        src/presentation/vst3/presentation_host_adapter.cpp
        src/presentation/vst3/presentation_response_stream.cpp)
    target_include_directories(krate_presentation_vst3 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(krate_presentation_vst3 PUBLIC sdk PRIVATE nlohmann_json::nlohmann_json)
    target_compile_features(krate_presentation_vst3 PUBLIC cxx_std_20)
    target_compile_definitions(krate_presentation_vst3 PUBLIC KRATE_PRESENTATION_API=1)   # PD13
    target_compile_options(krate_presentation_vst3 PRIVATE /W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458)

    # Krate Demo Phase 17: what two plugins have in common of the Presentation API. Needs VSTGUI, so it is not part of the
    # transport library, which the headless demo host links.
    add_library(krate_presentation_helper STATIC
        src/presentation/helper/presentation_element_table.cpp
        src/presentation/helper/presentation_view_state.cpp
        src/presentation/helper/presentation_operations.cpp
        src/presentation/helper/presentation_provider.cpp
        src/presentation/helper/presentation_service.cpp
        src/presentation/helper/presentation_bindings.cpp
        src/presentation/helper/presentation_menus.cpp
        src/presentation/helper/presentation_highlight_styles.cpp
        src/presentation/helper/presentation_overlays.cpp
        src/presentation/helper/presentation_editor.cpp
        src/presentation/helper/presentation_test_seams.cpp)
    # SYSTEM PRIVATE, as for KratePluginsShared above: every user of the helper has VSTGUI's include folder itself.
    target_include_directories(krate_presentation_helper SYSTEM PRIVATE
        ${vst3sdk_SOURCE_DIR}
        ${vst3sdk_SOURCE_DIR}/vstgui4)
    target_link_libraries(krate_presentation_helper PUBLIC krate_presentation_vst3 KratePluginsShared)
    target_compile_features(krate_presentation_helper PUBLIC cxx_std_20)
    # /wd4100 /wd4458: the warning set of every plugin target (krate_plugin_set_warnings), whose code this is.
    target_compile_options(krate_presentation_helper PRIVATE /W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458)
endif()

# ==============================================================================
# Tests
# ==============================================================================
if(VSTWORK_BUILD_TESTS)
    add_subdirectory(tests)
endif()
