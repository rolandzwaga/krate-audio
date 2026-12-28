# Krate Demo host (specs/krate-demo-phase5 FR-130). Windows only, KRATE_PRESENTATION_API=ON only, installs nothing.
# Plan §3.1 and PD2 (binding); tasks T002 item 2 resolves its open points: sdk_hosting already compiles connectionproxy,
# eventlist, hostclasses, module, parameterchanges, pluginterfacesupport, processdata, stringconvert and vstinitiids
# (extern/vst3sdk/cmake/modules/SMTG_VST3_SDK.cmake:344-366) and sdk_common compiles vstpresetfile.cpp (:218), so the
# glue below holds only the four sources neither library has.
set(_sdk "${vst3sdk_SOURCE_DIR}")
set(_eh  "${_sdk}/public.sdk/samples/vst-hosting/editorhost/source")

# SDK sample sources at the SDK samples' own warning level and definitions (PD2; Phase 1 PD2). Never
# krate_plugin_set_warnings: window.cpp calls CreateWindowEx with a WCHAR* class name (UNICODE), and the SDK builds its
# samples with _CRT_SECURE_NO_WARNINGS (SMTG_PlatformToolset.cmake:76-78).
add_library(krate_demo_host_sdk_glue STATIC
    ${_sdk}/public.sdk/source/vst/hosting/plugprovider.cpp
    ${_sdk}/public.sdk/source/vst/hosting/module_win32.cpp
    ${_sdk}/public.sdk/source/common/memorystream.cpp
    ${_eh}/platform/win32/window.cpp)
target_include_directories(krate_demo_host_sdk_glue PUBLIC ${_eh})
target_compile_definitions(krate_demo_host_sdk_glue PUBLIC UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(krate_demo_host_sdk_glue PUBLIC sdk_hosting)   # -> sdk_common -> base, pluginterfaces
target_compile_features(krate_demo_host_sdk_glue PUBLIC cxx_std_20)

# platform.cpp owns wWinMain: an OBJECT library linked into the exe only, never into the tests (the spike's reason).
add_library(krate_demo_host_platform_glue OBJECT ${_eh}/platform/win32/platform.cpp)
target_link_libraries(krate_demo_host_platform_glue PUBLIC krate_demo_host_sdk_glue)

# The host's own sources: the repo warning posture (/W4 /permissive-, cmake/KratePlugin.cmake:440-450).
# This list is ENUMERATED, not globbed: every host/src .cpp except app_main.cpp.
add_library(krate_demo_host_core STATIC
    src/host_sync.cpp src/host_log.cpp src/errors.cpp src/protocol.cpp src/rpc_server.cpp src/pipe_transport.cpp
    src/module_path_guard.cpp src/session_env.cpp src/wav_writer.cpp src/writer_thread.cpp src/ui_dispatcher.cpp
    src/plugin_session.cpp src/parameter_dump.cpp src/plugin_ui_calls.cpp src/component_handler.cpp
    src/state_blob.cpp src/preset_loader.cpp src/process_config.cpp src/schedule.cpp src/capacity_ledger.cpp
    src/mirror.cpp src/process_loop.cpp src/editor_window.cpp src/host_methods.cpp src/host_app.cpp
    src/slate_overlay.cpp src/presentation_bridge.cpp src/presentation_methods.cpp
    src/midi_mapping.cpp)
target_include_directories(krate_demo_host_core PUBLIC src)
# comctl32: SetWindowSubclass (PD11). bcrypt: SHA-256 through BCryptHash (plan §3.9). No ws2_32 (tools/lint-demo-no-ai.js).
# d3d11 dxgi dcomp dwmapi: PD1: the slate overlay (DirectComposition, DwmFlush).
# krate_presentation_vst3: the Presentation API's contract, wire codec and host adapter (specs/krate-demo-phase12 §3.3).
target_link_libraries(krate_demo_host_core PUBLIC krate_demo_host_sdk_glue nlohmann_json::nlohmann_json comctl32 bcrypt
    d3d11 dxgi dcomp dwmapi krate_presentation_vst3)
target_compile_definitions(krate_demo_host_core PUBLIC KRATE_DEMO_HOST_VERSION="0.4.0")
krate_plugin_set_warnings(krate_demo_host_core)

# WIN32: /SUBSYSTEM:windows (FR-001, P1-21). The Common Controls v6 manifest dependency is the linker pragma in
# app_main.cpp (FR-077; tasks correction 5), so no .manifest source is listed.
add_executable(krate_demo_host WIN32 src/app_main.cpp)
target_link_libraries(krate_demo_host PRIVATE krate_demo_host_core krate_demo_host_platform_glue)
krate_plugin_set_warnings(krate_demo_host)

# No install() and no copy step: nothing leaves the build tree (FR-130).
if(VSTWORK_BUILD_TESTS)            # Catch2 and test_helpers exist only then (root CMakeLists.txt)
    add_subdirectory(tests)
endif()
