# Krate Demo fixture tests (specs/krate-demo-phase3 plan §7.1, PD7; FR-006). The first C++ test executable under
# apps/krate-demo/. Cases are tagged [krate-demo][fixture] plus a topic tag and run only through tools/run-gate.js.
# Added by ../CMakeLists.txt only when VSTWORK_BUILD_TESTS is ON (Catch2 and test_helpers exist only then).

# This list is ENUMERATED, not globbed: an unregistered TU silently drops out of the build.
add_executable(krate_demo_fixture_tests
    fixture_test_main.cpp
    fixture_test_support.cpp
    fixture_test_access.cpp
    fixture_bundle_test.cpp
    fixture_schema_test.cpp
    fixture_state_test.cpp
    fixture_events_test.cpp
    fixture_errors_test.cpp
    fixture_async_test.cpp
    fixture_threads_test.cpp
    fixture_lifecycle_test.cpp
    fixture_timer_test.cpp
    fixture_popup_test.cpp
    fixture_timing_test.cpp
    fixture_transport_test.cpp
    fixture_transport_checks_test.cpp
    fixture_voice_test.cpp
    fixture_panel_scroll_test.cpp
    fixture_midi_test.cpp
    fixture_conformance_support.cpp
    fixture_conformance_test.cpp
    fixture_conformance_negatives_interface_test.cpp
    fixture_conformance_negatives_behaviour_test.cpp
    fixture_conformance_negatives_schema_test.cpp
    fixture_conformance_negatives_lifecycle_test.cpp
    fixture_conformance_negatives_threading_test.cpp
    fixture_conformance_negatives_hooks_test.cpp
    fixture_render_support.cpp
    fixture_measure_styles_test.cpp
    # VST3::Hosting::Module for the bundle cases (FR-007), as apps/krate-demo/probes/host-spike does.
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/module_win32.cpp
    # Steinberg::MemoryStream for the processor-state round trips (fixture_threads_test.cpp), as plugins/*/tests do.
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)

# nlohmann_json: the candidate cases parse response documents themselves. krate_presentation_vst3 arrives through the
# core from T050. No allocation-override TU.
target_link_libraries(krate_demo_fixture_tests
    PRIVATE
        krate_demo_fixture_core
        sdk_hosting
        Catch2::Catch2
        test_helpers
        nlohmann_json::nlohmann_json
)

target_compile_features(krate_demo_fixture_tests PRIVATE cxx_std_20)

# PD7: the bundle of this executable's own configuration, with the build-time bundle directory as the fallback.
target_compile_definitions(krate_demo_fixture_tests
    PRIVATE
        KRATE_DEMO_FIXTURE_UIDESC="${CMAKE_CURRENT_SOURCE_DIR}/../resources/editor.uidesc"
        KRATE_DEMO_FIXTURE_CONFIG="$<CONFIG>"
        KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR="$<TARGET_FILE_DIR:KrateDemoFixture>/../../.."
        KRATE_DEMO_REPO_ROOT="${CMAKE_SOURCE_DIR}"
)

# The bundle must exist for FR-007's module-loading case.
add_dependencies(krate_demo_fixture_tests KrateDemoFixture)

krate_plugin_set_warnings(krate_demo_fixture_tests)
# fixture_conformance_support.cpp exceeds the default section limit with the flags of demo-ci.yml (C1128).
target_compile_options(krate_demo_fixture_tests PRIVATE /bigobj)

catch_discover_tests(krate_demo_fixture_tests REPORTER console)
