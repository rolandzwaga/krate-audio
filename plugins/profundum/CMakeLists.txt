# ==============================================================================
# Profundum VST3 Plugin
# ==============================================================================
# Constitution Principle VII: Modern CMake with target-based configuration
# Links against shared KrateDSP library (Profundum DSP = Phases 1-9 of dsp/).
# Phase 10 (specs/profundum-phase10-plugin-scaffold): plugin scaffold only.
cmake_minimum_required(VERSION 3.20)

# ==============================================================================
# Version + Generated Files (see cmake/KratePlugin.cmake)
# ==============================================================================
krate_plugin_read_version(PROFUNDUM)
krate_plugin_configure_generated_files()

# ==============================================================================
# Plugin Target
# ==============================================================================
set(PLUGIN_NAME "${PROFUNDUM_NAME}")

# Every translation unit but entry.cpp lives in profundum_core, linked by the
# bundle and by profundum_tests, so each compiles once (cmake/KratePlugin.cmake).
# This list is ENUMERATED, never globbed (FR-003).
krate_plugin_core(profundum_core
    LINKS hwy  # T040: the plugin-local Goertzel kernel (goertzel_bank_simd.cpp)
    SOURCES
    # Shared
    src/plugin_ids.h
    src/version.h

    # Processor (Audio Thread)
    src/processor/processor.h
    src/processor/processor.cpp
    src/processor/spectrum_frame.h
    src/processor/spectrum_producer.h
    src/processor/goertzel_bank_simd.h
    src/processor/goertzel_bank_simd.cpp

    # Controller (UI Thread)
    src/controller/controller.h
    src/controller/controller.cpp

    # UI (Phase 12)
    src/ui/harmonic_bar_view.h
    src/ui/harmonic_bar_view.cpp
    src/ui/spread_curve_view.h
    src/ui/spread_curve_view.cpp
    src/ui/offset_ring_knob.h
    src/ui/offset_ring_knob.cpp
    src/ui/morph_indicator_slider.h
    src/ui/morph_indicator_slider.cpp
    src/ui/panel_sub_controller.h
    src/ui/panel_sub_controller.cpp
    src/ui/macro_ui_map.h
    src/ui/endpoint_descriptor.h

    # Parameter Packs
    src/parameters/global_params.h
    src/parameters/macro_params.h
    src/parameters/sound_param_row.h
    src/parameters/sound_param_table.h
    src/parameters/core_params.h
    src/parameters/anchor_params.h
    src/parameters/note_params.h
    src/parameters/fold_shape_params.h
    src/parameters/character_params.h
    src/parameters/dynamics_params.h
    src/parameters/field_params.h
    src/parameters/motion_params.h
    src/parameters/morph_params.h
    src/parameters/morph_mod_params.h
    src/parameters/performance_params.h
    src/parameters/endpoint_names.h
    src/parameters/component_state.h

    # Prepare-time engine configuration (no DSP)
    src/engine/profundum_engine_config.h

    # Adapters to the shared library
    src/preset/profundum_preset_config.h
    src/update/profundum_update_config.h
)

# Krate Demo (user ruling R-OPT): the Presentation API, Windows presentation builds only.
if(KRATE_PRESENTATION_API)
    target_sources(profundum_core PRIVATE
        src/controller/presentation_schema.h
        src/controller/presentation_schema.cpp
        src/controller/presentation_parameter_texts.h
        src/controller/presentation_view_state.h
        src/controller/presentation_operations.h
        src/controller/presentation_operations.cpp
        src/controller/presentation_provider.h
        src/controller/presentation_provider.cpp
        src/controller/presentation_service.h
        src/controller/presentation_service.cpp
        src/controller/presentation_test_seams.h
        src/controller/presentation_test_seams.cpp
        src/ui/presentation_bindings.h
        src/ui/presentation_bindings.cpp
        src/ui/presentation_menus.h
        src/ui/presentation_menus.cpp
        src/ui/presentation_overlays.h
        src/ui/presentation_overlays.cpp
        src/ui/presentation_editor.h
        src/ui/presentation_editor.cpp
    )
    target_link_libraries(profundum_core PUBLIC krate_presentation_vst3)   # PUBLIC: controller.h's layout depends on it
endif()

smtg_add_vst3plugin(${PLUGIN_NAME}
    # Plugin Entry (defines the VST3 factory); every other TU comes from profundum_core.
    src/entry.cpp
    src/version.h
    # The SDK MemoryStream is a source here, not a core member: GNU ld pulls an archive member only for a
    # symbol needed before it, and the reference comes from libsdk.a, which links after the core.
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)

# Link the plugin's core, SDK, VSTGUI, and KrateDSP
target_link_libraries(${PLUGIN_NAME}
    PRIVATE
        profundum_core
        sdk
        vstgui_support
        KrateDSP
        KratePluginsShared
        hwy  # T040: the plugin-local Goertzel kernel (goertzel_bank_simd.cpp)
)

# Include directories
target_include_directories(${PLUGIN_NAME}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# Configure version file
smtg_target_configure_version_file(${PLUGIN_NAME})

# ==============================================================================
# Platform-Specific Configuration (macOS AU targets + Windows .rc)
# ==============================================================================
krate_plugin_platform_setup(${PLUGIN_NAME}
    TAG PROFUNDUM
    BUNDLE_BASE com.krateaudio.profundum
    ENTITLEMENTS Profundum.entitlements
    KIND instrument
)

# ==============================================================================
# VSTGUI Resources
# ==============================================================================
smtg_target_add_plugin_resources(${PLUGIN_NAME}
    RESOURCES
        resources/editor.uidesc
)

# ==============================================================================
# Post-Build: Copy to VST3 System Folder (see cmake/KratePlugin.cmake)
# ==============================================================================
krate_plugin_install_to_system(${PLUGIN_NAME})

# ==============================================================================
# Post-Build: Install Factory Presets to ProgramData
# ==============================================================================
krate_plugin_install_presets(${PLUGIN_NAME})

# ==============================================================================
# Compiler Warnings (see cmake/KratePlugin.cmake)
# ==============================================================================
# No warning is suppressed on this target (FR-006).
krate_plugin_set_warnings(${PLUGIN_NAME})

# ==============================================================================
# Plugin Tests
# ==============================================================================
if(VSTWORK_BUILD_TESTS)
    add_subdirectory(tests)
endif()
