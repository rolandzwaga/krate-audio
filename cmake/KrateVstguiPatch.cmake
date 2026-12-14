# ==============================================================================
# KrateVstguiPatch.cmake - build-time fixes to VSTGUI source files
# ==============================================================================
# VSTGUI comes from the VST3 SDK submodule, pinned to upstream, so a VSTGUI bug that our code has no hook to work
# around is fixed here: the vstgui library compiles a corrected copy of the file, written to the build directory, in
# place of the original. The submodule's working tree is never touched. Configure fails unless each text to replace
# is there exactly once, so an SDK bump that changes or fixes the line is noticed, never silently left unpatched.
#
# Fix 1: an option menu's list in a zoomed editor, on Linux (platform/common/genericoptionmenu.cpp).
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
#   X11 editor". Remove the fix when upstream VSTGUI carries it.
#
# Fix 2: the plugin must load in a host that ships a Pango older than 1.44 (platform/linux/cairofont.cpp).
#   Font::Font calls pango_font_metrics_get_height, which Pango added in 1.44, whenever the BUILD machine's Pango is
#   1.44 or newer. The plugin then imports that symbol, and a host that bundles an older libpango-1.0.so.0 (the
#   official Ardour 9.10 Linux build) satisfies the plugin's Pango dependency with its own copy, which lacks it:
#   "symbol lookup error: ... Gradus.so: undefined symbol: pango_font_metrics_get_height" (user report 2026-12-14).
#   The patch looks the function up at run time in the libpango-1.0.so.0 the process already has, and falls back to
#   VSTGUI's own pre-1.44 behaviour (leading 0) when it is missing.
#   Check: `nm -D --undefined-only <Plugin>.so | grep pango_font_metrics_get_height` prints nothing.
#   Linux only: Windows and macOS do not compile cairofont.cpp.
# ==============================================================================

if(NOT TARGET vstgui)
    message(FATAL_ERROR "KrateVstguiPatch: there is no vstgui target to patch")
endif()

# Replaces the one occurrence of `find` in the variable named by `text_var`; fails configure with `hint` otherwise.
function(_krate_vstgui_replace_once text_var original find replace hint)
    string(FIND "${${text_var}}" "${find}" _first)
    string(FIND "${${text_var}}" "${find}" _last REVERSE)
    if(_first EQUAL -1 OR NOT _first EQUAL _last)
        message(FATAL_ERROR
            "KrateVstguiPatch: expected exactly one '${find}' in ${original}.\n"
            "The VST3 SDK changed this file. ${hint}")
    endif()
    string(REPLACE "${find}" "${replace}" _text "${${text_var}}")
    set(${text_var} "${_text}" PARENT_SCOPE)
endfunction()

# Compiles `text` in place of `original` in the vstgui target.
function(_krate_vstgui_use_patched_copy original text)
    get_filename_component(_original_dir "${original}" DIRECTORY)
    get_filename_component(_name "${original}" NAME)
    set(_patched "${CMAKE_BINARY_DIR}/krate_vstgui_patch/${_name}")

    # Written only when it changes, so a reconfigure does not recompile it.
    set(_existing "")
    if(EXISTS "${_patched}")
        file(READ "${_patched}" _existing)
    endif()
    if(NOT _existing STREQUAL text)
        file(WRITE "${_patched}" "${text}")
    endif()
    # A submodule update reruns configure, and with it this patch.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")

    # The original stays listed in the target but is no longer compiled; the copy takes its place. The copy lives
    # outside the VSTGUI tree, so its relative #includes resolve through the original's directory.
    set_source_files_properties("${original}" TARGET_DIRECTORY vstgui PROPERTIES HEADER_FILE_ONLY TRUE)
    target_sources(vstgui PRIVATE "${_patched}")
    set_source_files_properties("${_patched}" TARGET_DIRECTORY vstgui
        PROPERTIES INCLUDE_DIRECTORIES "${_original_dir}")
endfunction()

get_target_property(_krate_vstgui_dir vstgui SOURCE_DIR)

# Fix 1
function(krate_patch_vstgui_generic_option_menu)
    set(_original "${_krate_vstgui_dir}/platform/common/genericoptionmenu.cpp")
    file(READ "${_original}" _text)
    # No line ending in the text to find: the checkout may hold LF or CRLF.
    set(_find "auto where = viewRect.getCenter ();")
    _krate_vstgui_replace_once(_text "${_original}" "${_find}"
        "${_find} impl->frame->getTransform ().inverse ().transform (viewRect); // Krate patch (cmake/KrateVstguiPatch.cmake): the list's container uses the frame's unzoomed coordinates"
        "Read GenericOptionMenu::popup: if it now undoes the frame transform on the list's rectangle, remove fix 1 from cmake/KrateVstguiPatch.cmake; otherwise update it.")
    _krate_vstgui_use_patched_copy("${_original}" "${_text}")
endfunction()

# Fix 2
function(krate_patch_vstgui_cairo_font)
    set(_original "${_krate_vstgui_dir}/platform/linux/cairofont.cpp")
    file(READ "${_original}" _text)
    set(_hint "Read Font::Font: if it no longer links pango_font_metrics_get_height directly, remove fix 2 from cmake/KrateVstguiPatch.cmake; otherwise update it.")

    set(_include "#include <fontconfig/fontconfig.h>")
    string(CONCAT _lookup
        "${_include}\n"
        "#include <dlfcn.h>\n"
        "\n"
        "// Krate patch (cmake/KrateVstguiPatch.cmake): pango_font_metrics_get_height came in Pango 1.44, so it is looked up\n"
        "// in the libpango the process has instead of imported: a host that bundles an older Pango could not load us.\n"
        "static double krateFontMetricsHeight (PangoFontMetrics* metrics, double fallback)\n"
        "{\n"
        "\tusing GetHeight = int (*) (PangoFontMetrics*);\n"
        "\tstatic const GetHeight getHeight = [] () -> GetHeight {\n"
        "\t\tvoid* pango = dlopen (\"libpango-1.0.so.0\", RTLD_LAZY | RTLD_NOLOAD);\n"
        "\t\tif (!pango)\n"
        "\t\t\treturn nullptr;\n"
        "\t\tauto fn = reinterpret_cast<GetHeight> (dlsym (pango, \"pango_font_metrics_get_height\"));\n"
        "\t\tdlclose (pango);\n"
        "\t\treturn fn;\n"
        "\t}();\n"
        "\treturn getHeight ? pango_units_to_double (getHeight (metrics)) : fallback;\n"
        "}")
    _krate_vstgui_replace_once(_text "${_original}" "${_include}" "${_lookup}" "${_hint}")

    # A missing function gives leading 0, VSTGUI's own value for a Pango older than 1.44.
    _krate_vstgui_replace_once(_text "${_original}"
        "pango_units_to_double (pango_font_metrics_get_height (metrics))"
        "krateFontMetricsHeight (metrics, impl->ascent + impl->descent)"
        "${_hint}")
    _krate_vstgui_use_patched_copy("${_original}" "${_text}")
endfunction()

krate_patch_vstgui_generic_option_menu()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    krate_patch_vstgui_cairo_font()
endif()
