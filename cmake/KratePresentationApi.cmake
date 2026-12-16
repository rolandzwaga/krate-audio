# Included by the root CMakeLists.txt. Runnable alone for the SC-025 case:
#   cmake -DKRATE_PRESENTATION_API=ON -DWIN32=OFF -DCMAKE_SYSTEM_NAME=Linux -P cmake/KratePresentationApi.cmake
# cmake -P on a Windows host predefines WIN32=1 as a normal variable, which hides the -DWIN32 cache entry (CMake 3.31.3,
# measured 2026-12-16); in script mode only, the -D value decides.
if(CMAKE_SCRIPT_MODE_FILE AND DEFINED CACHE{WIN32})
    set(WIN32 "$CACHE{WIN32}")
endif()
if(KRATE_PRESENTATION_API AND NOT WIN32)
    message(FATAL_ERROR "KRATE_PRESENTATION_API=ON is Windows-only (user ruling R-OPT, 2026-12-15); "
                        "configure it OFF on ${CMAKE_SYSTEM_NAME}.")
endif()
