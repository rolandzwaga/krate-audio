# ==============================================================================
# KrateTestPch.cmake - precompiled header for the test executables
# ==============================================================================
# The CI Windows build is 70 % test translation units (1093 of 1571 in the CI
# target closure, measured 2026-10-09), each re-parsing Catch2 and the standard
# library. A PCH needs no cache between runs (the Windows CI job's ccache, since
# 2026-11-29, stores these compiles too): measured on dsp_systems_tests (98 TUs, clean, MSVC
# 2022, capped to four compile processes like the 4-vCPU runner) 115 s without
# and 87 s with.
#
# Catch2 and the STL only. No krate header goes in, so no TU's per-source
# fast-math setting or test-hook definition can leak into another. Sources that
# carry their own COMPILE_FLAGS / COMPILE_OPTIONS (the -fno-fast-math blocks)
# are excluded: a PCH compiled with different options is rejected by MSVC
# (C2855) and silently unused by GCC, so those files keep the plain path.
#
# Usage: krate_test_pch(<test target>) AFTER every set_source_files_properties()
# call for that target's sources. With KRATE_TEST_PCH OFF, MSVC only gets Catch2 as the first header.
#
# ON by default (2026-12-16): every local preset and every CI leg builds tests
# with it. Only a clang-tidy tree turns it OFF (the windows-ninja preset), since
# clang-tidy cannot read the compiler's .pch / .gch files; both run-clang-tidy
# scripts refuse a compile database that carries them. ccache caches these
# compiles only with sloppiness pch_defines,time_macros (ci.yml env).

option(KRATE_TEST_PCH "Precompile Catch2 + the standard library for every test executable" ON)

function(krate_test_pch target)
    if(NOT KRATE_TEST_PCH)
        # The PCH puts Catch2 before every other header. Keep that order without it: vstguibase.h switches C4388 on for
        # all code after it, and Catch2's comparison templates then warn for each size compared with a literal.
        if(MSVC)
            target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/FIcatch2/catch_test_macros.hpp>")
        endif()
        return()
    endif()
    target_precompile_headers(${target} PRIVATE
        <catch2/catch_all.hpp>
        <algorithm> <array> <chrono> <cmath> <cstddef> <cstdint> <cstring>
        <iomanip> <limits> <memory> <numeric> <span> <sstream> <string> <vector>)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # Clang stamps the header's mtime into the PCH and rejects the PCH when it differs. A ccache hit restores a
        # .gch built in an earlier run, whose cmake_pch.hxx was written at another time: the macOS leg failed with
        # "has been modified since the precompiled header ... was built" (2026-12-16). ccache's documented fix.
        target_compile_options(${target} PRIVATE "SHELL:-Xclang -fno-pch-timestamp")
    endif()
    get_target_property(_sources ${target} SOURCES)
    foreach(_source IN LISTS _sources)
        get_source_file_property(_flags "${_source}" COMPILE_FLAGS)
        get_source_file_property(_options "${_source}" COMPILE_OPTIONS)
        if((_flags AND NOT _flags STREQUAL "NOTFOUND") OR (_options AND NOT _options STREQUAL "NOTFOUND"))
            set_source_files_properties("${_source}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
        endif()
    endforeach()
endfunction()
