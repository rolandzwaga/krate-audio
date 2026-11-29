# vstgui_init.cmake shim. On CMAKE_MODULE_PATH only for an MSVC build with a compiler launcher (root CMakeLists.txt,
# "MSVC PDB Workaround"), ahead of VSTGUI's own modules, so VSTGUI's include(vstgui_init) finds this file first.
#
# VSTGUI's vstgui_init.cmake appends /Zi to CMAKE_CXX_FLAGS in its directory. /Zi writes one PDB shared by every
# compile, which ccache cannot store ("Compiler option /Zi is unsupported": 166 VSTGUI compiles on every Windows CI
# build, windows-cache-probe run 46291176178), and no target option can remove a directory flag. This file runs in
# VSTGUI's directory scope: it includes the original, then swaps /Zi for /Z7 (debug info in each object).
set(_krate_vstgui_init "${CMAKE_CURRENT_SOURCE_DIR}/cmake/modules/vstgui_init.cmake")
if(NOT EXISTS "${_krate_vstgui_init}")
    message(FATAL_ERROR "[KRATE] vstgui_init shim: ${_krate_vstgui_init} not found; VSTGUI's layout changed")
endif()
include("${_krate_vstgui_init}")
string(REPLACE "/Zi" "/Z7" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
