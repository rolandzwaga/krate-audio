# Krate Demo fixture plugin (specs/krate-demo-phase3 plan §3.3, §3.4). Added by the root CMakeLists.txt only when
# KRATE_PRESENTATION_API is ON, so every target below exists only in a Windows presentation build (FR-111). It is not a
# product: no install, no presets, no copy into a system folder (FR-002).
foreach(_opt SMTG_CREATE_PLUGIN_LINK SMTG_RUN_VST_VALIDATOR)
    if(${_opt})
        message(FATAL_ERROR "KrateDemoFixture: ${_opt} is ON; it writes outside the build tree (FR-002)")
    endif()
endforeach()

set(_fixture_core_sources src/fixture_processor.cpp src/fixture_controller.cpp src/fixture_editor.cpp
    src/fixture_provider.cpp src/fixture_ui_dispatcher.cpp src/fixture_operation_tracker.cpp
    src/fixture_snapshot.cpp src/fixture_overlays.cpp src/fixture_ui_thread_check.cpp src/fixture_test_seams.cpp
    src/fixture_live_objects.cpp)

function(krate_demo_fixture_core target)          # the core, compiled once per bundle variant (FR-103)
    add_library(${target} STATIC ${_fixture_core_sources})
    target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(${target} PUBLIC sdk vstgui_support KratePluginsShared krate_presentation_vst3)
    krate_plugin_set_warnings(${target})
endfunction()

krate_demo_fixture_core(krate_demo_fixture_core)
smtg_add_vst3plugin(KrateDemoFixture src/fixture_entry.cpp)
target_link_libraries(KrateDemoFixture PRIVATE krate_demo_fixture_core)
smtg_target_add_plugin_resources(KrateDemoFixture RESOURCES resources/editor.uidesc)
krate_plugin_set_warnings(KrateDemoFixture)

if(VSTWORK_BUILD_KRATE_DEMO_PROBES)
    krate_demo_fixture_core(krate_demo_fixture_probe_core)
    target_sources(krate_demo_fixture_probe_core PRIVATE src/fixture_probe_popups.cpp)   # FR-103 (a), (b), tooltip
    target_compile_definitions(krate_demo_fixture_probe_core PUBLIC KRATE_DEMO_FIXTURE_PROBE_POPUPS)
    smtg_add_vst3plugin(KrateDemoFixtureProbe src/fixture_entry.cpp)
    target_link_libraries(KrateDemoFixtureProbe PRIVATE krate_demo_fixture_probe_core)
    # The probe bundle's own editor.uidesc: the standard one plus the two probe.* views (FR-103).
    smtg_target_add_plugin_resources(KrateDemoFixtureProbe RESOURCES resources/probe/editor.uidesc)
    krate_plugin_set_warnings(KrateDemoFixtureProbe)
endif()

if(VSTWORK_BUILD_TESTS)            # Catch2 and test_helpers exist only then (root CMakeLists.txt:435-470)
    add_subdirectory(tests)
endif()
