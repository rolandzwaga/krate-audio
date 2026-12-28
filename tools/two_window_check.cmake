# two_window_check -- two real editor windows of one plugin instance (specs/krate-demo-phase27 FR-068, FR-069; plan 3.9).
# Included by the root CMakeLists.txt, on Windows and only with VSTWORK_BUILD_TWO_WINDOW_CHECK=ON. A development tool:
# no install() and no copy step, nothing leaves the build tree.

# SDK sources that are in neither sdk_hosting nor sdk_common, at the SDK samples' own warning level and definitions, as
# krate_demo_host_sdk_glue has them (apps/krate-demo/host/CMakeLists.txt). A name of its own: one tree can hold both.
add_library(two_window_check_sdk_glue STATIC
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/plugprovider.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/module_win32.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/samples/vst-hosting/editorhost/source/platform/win32/window.cpp)
target_compile_definitions(two_window_check_sdk_glue PUBLIC UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(two_window_check_sdk_glue PUBLIC sdk_hosting userenv)   # userenv: GetUserProfileDirectoryW
target_compile_features(two_window_check_sdk_glue PUBLIC cxx_std_20)

add_executable(two_window_check ${CMAKE_SOURCE_DIR}/tools/two_window_check.cpp)
target_link_libraries(two_window_check PRIVATE two_window_check_sdk_glue)
krate_plugin_set_warnings(two_window_check)
