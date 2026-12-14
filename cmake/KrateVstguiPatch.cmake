# ==============================================================================
# KrateVstguiPatch.cmake - a build-time fix to one VSTGUI source file
# ==============================================================================
# VSTGUI comes from the VST3 SDK submodule, pinned to upstream, so a VSTGUI bug that our code has no hook to work
# around is fixed here: the vstgui library compiles a corrected copy of the file, written to the build directory, in
# place of the original. The submodule's working tree is never touched. Configure fails unless the text to replace
# is there exactly once, so an SDK bump that changes or fixes the line is noticed, never silently left unpatched.
#
# The fix: an option menu's list in a zoomed editor, on Linux.
#   GenericOptionMenu is the only option menu Linux has (x11frame.cpp / waylandframe.cpp createPlatformOptionMenu).
#   Its popup() takes the menu's rectangle in window pixels (translateToGlobal applies the frame's zoom transform)
#   and gives it to a list inside a container that is a child of the frame, which uses the frame's unzoomed design
#   coordinates. In an editor zoomed through CFrame::setZoom (every Krate editor, specs/ui-zoom/plan.md) every list
#   opened at zoom x the menu's position, clamped to the window edge: user report 2026-12-14, Bitwig on Linux, Gradus
#   at 150 %. VSTGUI's own sub menu path already leaves the frame transform out (DataSource::openSubMenu,
#   translateToGlobal (cellRect, true)). The patch undoes the frame transform on the list's rectangle; `where`, which
#   CFrame::getViewAt takes in window pixels, keeps its value.
#   Windows and macOS use native menus and never run this code.
#   Test: plugins/shared/tests/test_x11_frame_lifecycle.cpp, "An option menu's list opens at the menu in a zoomed
#   X11 editor". Remove this file and its include when upstream VSTGUI carries the fix.
# ==============================================================================

function(krate_patch_vstgui_generic_option_menu)
    if(NOT TARGET vstgui)
        message(FATAL_ERROR "KrateVstguiPatch: there is no vstgui target to patch")
    endif()
    get_target_property(_vstgui_dir vstgui SOURCE_DIR)
    set(_original_dir "${_vstgui_dir}/platform/common")
    set(_original "${_original_dir}/genericoptionmenu.cpp")
    set(_patched "${CMAKE_BINARY_DIR}/krate_vstgui_patch/genericoptionmenu.cpp")

    # No line ending in the text to find: the checkout may hold LF or CRLF.
    set(_find "auto where = viewRect.getCenter ();")
    string(CONCAT _replace
        "${_find} impl->frame->getTransform ().inverse ().transform (viewRect);"
        " // Krate patch (cmake/KrateVstguiPatch.cmake): the list's container uses the frame's unzoomed coordinates")

    file(READ "${_original}" _text)
    string(FIND "${_text}" "${_find}" _first)
    string(FIND "${_text}" "${_find}" _last REVERSE)
    if(_first EQUAL -1 OR NOT _first EQUAL _last)
        message(FATAL_ERROR
            "KrateVstguiPatch: expected exactly one '${_find}' in ${_original}.\n"
            "The VST3 SDK changed this file. Read GenericOptionMenu::popup: if it now undoes the frame transform on "
            "the list's rectangle, remove cmake/KrateVstguiPatch.cmake and its include; otherwise update the patch.")
    endif()
    string(REPLACE "${_find}" "${_replace}" _text "${_text}")

    # Written only when it changes, so a reconfigure does not recompile it.
    set(_existing "")
    if(EXISTS "${_patched}")
        file(READ "${_patched}" _existing)
    endif()
    if(NOT _existing STREQUAL _text)
        file(WRITE "${_patched}" "${_text}")
    endif()
    # A submodule update reruns configure, and with it this patch.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_original}")

    # The original stays listed in the target but is no longer compiled; the copy takes its place. The copy lives
    # outside the VSTGUI tree, so its relative #includes resolve through the original's directory.
    set_source_files_properties("${_original}" TARGET_DIRECTORY vstgui PROPERTIES HEADER_FILE_ONLY TRUE)
    target_sources(vstgui PRIVATE "${_patched}")
    set_source_files_properties("${_patched}" TARGET_DIRECTORY vstgui
        PROPERTIES INCLUDE_DIRECTORIES "${_original_dir}")
endfunction()

krate_patch_vstgui_generic_option_menu()
