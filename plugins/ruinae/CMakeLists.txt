# ==============================================================================
# Ruinae VST3 Plugin
# ==============================================================================
# Constitution Principle VII: Modern CMake with target-based configuration
# Links against shared KrateDSP library

# ==============================================================================
# Version + Generated Files (see cmake/KratePlugin.cmake)
# ==============================================================================
krate_plugin_read_version(RUINAE)
krate_plugin_configure_generated_files()

# ==============================================================================
# Plugin Target
# ==============================================================================
set(PLUGIN_NAME "${RUINAE_NAME}")

# Every translation unit but entry.cpp lives in ruinae_core, linked by the bundle and
# by ruinae_tests, so each compiles once (cmake/KratePlugin.cmake).
krate_plugin_core(ruinae_core
    SOURCES

    # Processor (Audio Thread)
    src/processor/processor.h
    src/processor/processor.cpp
    src/processor/processor_state.cpp
    src/processor/processor_params.cpp
    src/processor/processor_midi.cpp
    src/processor/processor_messaging.cpp

    # Controller (UI Thread)
    src/controller/controller.h
    src/controller/controller.cpp
    src/controller/controller_adsr.cpp
    src/controller/controller_arp.cpp
    src/controller/controller_mod_matrix.cpp
    src/controller/controller_param_display.cpp
    src/controller/controller_presets.cpp
    src/controller/controller_settings.cpp
    src/controller/controller_verify_view.cpp
    src/controller/controller_view_sync.cpp
    src/controller/editor_views.h
    src/controller/parameter_helpers.h

    # Shared
    src/plugin_ids.h
    src/version.h

    # Parameter Packs (19 sections)
    src/parameters/dropdown_mappings.h
    src/parameters/note_value_ui.h
    src/parameters/global_params.h
    src/parameters/osc_a_params.h
    src/parameters/osc_b_params.h
    src/parameters/mixer_params.h
    src/parameters/filter_params.h
    src/parameters/distortion_params.h
    src/parameters/trance_gate_params.h
    src/parameters/amp_env_params.h
    src/parameters/filter_env_params.h
    src/parameters/mod_env_params.h
    src/parameters/lfo_params.h
    src/parameters/lfo1_params.h
    src/parameters/lfo2_params.h
    src/parameters/chaos_mod_params.h
    src/parameters/mod_matrix_params.h
    src/parameters/global_filter_params.h
    src/parameters/delay_params.h
    src/parameters/reverb_params.h
    src/parameters/mono_mode_params.h

    # Preset Configuration (adapter to shared library)
    src/preset/ruinae_preset_config.h

    # Engine (plugin-specific composition)
    src/engine/ruinae_engine.h
    src/engine/ruinae_voice.h
    src/engine/ruinae_effects_chain.h
)

smtg_add_vst3plugin(${PLUGIN_NAME}
    # Plugin Entry (defines the VST3 factory); every other TU comes from ruinae_core.
    src/entry.cpp
    src/version.h
    # The SDK MemoryStream is a source here, not a core member: GNU ld pulls an archive member only for a
    # symbol needed before it, and the reference comes from libsdk.a, which links after the core.
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)

# Link SDK, VSTGUI, and KrateDSP
target_link_libraries(${PLUGIN_NAME}
    PRIVATE
        ruinae_core
        sdk
        vstgui_support
        KrateDSP
        KratePluginsShared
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
    TAG RUINAE
    BUNDLE_BASE com.krateaudio.ruinae
    ENTITLEMENTS Ruinae.entitlements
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
# Copies generated factory presets from resources/presets/ to the system factory
# preset directory so PresetManager can locate them at runtime (Windows only).
# Presets are generated by the ruinae_preset_generator tool (see root CMakeLists.txt).
krate_plugin_install_presets(${PLUGIN_NAME})

# ==============================================================================
# Compiler Warnings (see cmake/KratePlugin.cmake)
# ==============================================================================
krate_plugin_set_warnings(${PLUGIN_NAME})

# ==============================================================================
# Plugin Tests
# ==============================================================================
if(VSTWORK_BUILD_TESTS)
    add_subdirectory(tests)
endif()
