set(_sdk "${vst3sdk_SOURCE_DIR}")
set(_eh  "${_sdk}/public.sdk/samples/vst-hosting/editorhost/source")

# SDK sample sources, compiled the way editorhost and validator compile them (warning level of the SDK samples, PD2).
# OBJECT, not STATIC: platform.cpp defines wWinMain, and its object must be linked into the exe as editorhost links it.
add_library(krate_demo_spike_sdk_glue OBJECT
    ${_sdk}/public.sdk/source/vst/hosting/plugprovider.cpp
    ${_sdk}/public.sdk/source/vst/hosting/module_win32.cpp
    ${_sdk}/public.sdk/source/common/memorystream.cpp
    ${_eh}/platform/win32/platform.cpp
    ${_eh}/platform/win32/window.cpp)
target_compile_definitions(krate_demo_spike_sdk_glue PUBLIC UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(krate_demo_spike_sdk_glue PUBLIC sdk_hosting)   # -> sdk_common -> base, pluginterfaces
target_compile_features(krate_demo_spike_sdk_glue PUBLIC cxx_std_20)

add_executable(krate_demo_host_spike
    src/spike_app.cpp src/spike_options.cpp src/module_path_guard.cpp src/thread_log.cpp
    src/spike_plug_provider.cpp src/logging_component_handler.cpp src/plugin_session.cpp
    src/process_loop.cpp src/wav_writer.cpp src/ui_dispatcher.cpp src/spike_window_controller.cpp
    src/client_capture.cpp src/rpc_server.cpp src/rpc_channels.cpp src/rpc_methods.cpp)
# bcrypt: SHA-256 through Windows CNG (record hashes, tasks T015 / T016).
target_link_libraries(krate_demo_host_spike PRIVATE
    krate_demo_spike_sdk_glue nlohmann_json::nlohmann_json ws2_32 bcrypt)
target_compile_features(krate_demo_host_spike PRIVATE cxx_std_20)
krate_plugin_set_warnings(krate_demo_host_spike)
set_target_properties(krate_demo_host_spike PROPERTIES LINK_FLAGS "/SUBSYSTEM:windows")   # as editorhost/CMakeLists.txt

# Krate Demo Phase 3 (specs/krate-demo-phase3 plan 3.6; FR-027, FR-111): the presentation RPC methods exist only in a
# presentation build. With KRATE_PRESENTATION_API OFF the spike builds exactly as Phase 1 left it.
if(KRATE_PRESENTATION_API)
    target_sources(krate_demo_host_spike PRIVATE src/presentation_methods.cpp)
    target_link_libraries(krate_demo_host_spike PRIVATE krate_presentation_vst3)   # brings KRATE_PRESENTATION_API=1
endif()
