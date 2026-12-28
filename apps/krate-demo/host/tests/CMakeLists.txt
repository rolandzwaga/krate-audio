# Krate Demo host tests (specs/krate-demo-phase5 plan §7.1, §8 "CMake", PD12, PD13; FR-120, FR-124, FR-125, FR-127).
# The second C++ test executable under apps/krate-demo/, mirroring fixture-plugin/tests/CMakeLists.txt. Cases are
# tagged [krate-demo][host] plus a topic tag and run only through tools/run-gate.js. Added by ../CMakeLists.txt only
# when VSTWORK_BUILD_TESTS is ON (Catch2 and test_helpers exist only then).

# This list is ENUMERATED, not globbed: an unregistered TU silently drops out of the build.
add_executable(krate_demo_host_tests
    host_test_main.cpp
    host_alloc_overrides.cpp          # the ONLY TU that includes allocation_operator_overrides.h (FR-125)
    host_test_support.cpp
    host_test_access.cpp
    test_double_plugin.cpp
    protocol_test.cpp
    pipe_transport_test.cpp
    sync_test.cpp
    path_guard_test.cpp
    session_env_test.cpp
    load_test.cpp
    dump_test.cpp
    settings_test.cpp
    param_test.cpp
    handler_test.cpp
    state_test.cpp
    preset_test.cpp
    process_test.cpp
    stop_test.cpp
    cycles_test.cpp
    wav_test.cpp
    render_test.cpp
    schedule_test.cpp
    midi_test.cpp
    threads_test.cpp
    alloc_test.cpp
    mirror_test.cpp
    ipc_test.cpp
    window_headless_test.cpp
    window_test.cpp
    profundum_test.cpp
    pacing_test.cpp
    slate_test.cpp
    slate_pattern_test.cpp
    slate_drawn_test.cpp
    slate_window_test.cpp
    presentation_test.cpp
    presentation_wait_test.cpp
    presentation_audio_test.cpp
    presentation_window_test.cpp
    midi_mapping_test.cpp
    midi_upload_test.cpp
    midi_delivery_test.cpp
    midi_return_test.cpp
    run_table_test.cpp
    # PD13: FixtureTestAccess (the fixture's received record across the bundle boundary) and its support code.
    ${CMAKE_SOURCE_DIR}/apps/krate-demo/fixture-plugin/tests/fixture_test_access.cpp
    ${CMAKE_SOURCE_DIR}/apps/krate-demo/fixture-plugin/tests/fixture_test_support.cpp
)

# Host tests may include fixture test headers (PD13), never the reverse.
target_include_directories(krate_demo_host_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/apps/krate-demo/fixture-plugin/tests
)

# The fixture tests' set (fixture-plugin/tests/CMakeLists.txt) plus the host core. module_win32.cpp and
# memorystream.cpp come through krate_demo_host_core -> krate_demo_host_sdk_glue, so they are not listed again.
target_link_libraries(krate_demo_host_tests
    PRIVATE
        krate_demo_host_core
        krate_demo_fixture_core
        sdk_hosting
        Catch2::Catch2
        test_helpers
        nlohmann_json::nlohmann_json
)

target_compile_features(krate_demo_host_tests PRIVATE cxx_std_20)

# The fixture test TUs' definitions, copied from fixture-plugin/tests/CMakeLists.txt (PD7: the bundle of this
# executable's own configuration in the build tree).
target_compile_definitions(krate_demo_host_tests
    PRIVATE
        KRATE_DEMO_FIXTURE_UIDESC="${CMAKE_SOURCE_DIR}/apps/krate-demo/fixture-plugin/resources/editor.uidesc"
        KRATE_DEMO_FIXTURE_CONFIG="$<CONFIG>"
        KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR="$<TARGET_FILE_DIR:KrateDemoFixture>/../../.."
        KRATE_DEMO_REPO_ROOT="${CMAKE_SOURCE_DIR}"
)

# The fixture bundle must exist for the load cases; the host exe for the source checks and the real-host lanes.
add_dependencies(krate_demo_host_tests KrateDemoFixture krate_demo_host)

krate_plugin_set_warnings(krate_demo_host_tests)

catch_discover_tests(krate_demo_host_tests REPORTER console)
