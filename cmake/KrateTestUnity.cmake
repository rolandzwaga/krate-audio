# ==============================================================================
# KrateTestUnity.cmake - unity build for the test executables
# ==============================================================================
# A test file's compile time is mostly the header-only DSP engine it uses: the
# optimiser re-runs over the same inline engine code in every file. Profiled with
# clang-cl -ftime-trace (2026-12-16): about 70 % of a slow plugin test file is
# back end, and Krate::DSP is the largest share of it. Compiled as one unit, five
# Vorago test files took 13.7 s against 28.6 s one by one.
#
# Only files that keep their own declarations in a per-file namespace join a
# batch (tools/wrap-test-unity.js puts everything after the last #include inside
# `namespace { namespace KRATE_UNITY_ID {`; CMake gives KRATE_UNITY_ID a unique
# value per file). Two files of one batch then cannot see each other's helpers:
# no clash, and no overload of one file silently chosen by another. A file
# without the wrapper (one the script left alone, or a new file nobody wrapped)
# compiles on its own, as before: slower, never wrong. Sources with their own
# compile flags (the -fno-fast-math lists) are never batched (CMake's rule).
#
# Usage: krate_test_unity(<test target>) after krate_test_pch(<test target>).
# OFF in the clang-tidy tree (the windows-ninja preset): a unity compile database
# names the batch files, not the test files, and both run-clang-tidy scripts
# refuse it. A file joins or leaves a batch at the next configure.

option(KRATE_TEST_UNITY "Compile wrapped test files in unity batches (tools/wrap-test-unity.js)" ON)
set(KRATE_TEST_UNITY_BATCH 8 CACHE STRING "Test files per unity batch")

function(krate_test_unity target)
    if(NOT KRATE_TEST_UNITY)
        return()
    endif()
    set_target_properties(${target} PROPERTIES
        UNITY_BUILD ON
        UNITY_BUILD_MODE BATCH
        UNITY_BUILD_BATCH_SIZE ${KRATE_TEST_UNITY_BATCH}
        UNITY_BUILD_UNIQUE_ID KRATE_UNITY_ID)
    if(MSVC)
        # Several Catch2 files in one object exceed the default section limit (C1128).
        target_compile_options(${target} PRIVATE /bigobj)
    endif()
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # GCC 13 false positive (GCC bug 105651 family): with the larger inlining budget of a batch, libstdc++'s
        # std::string move / operator+ and a std::vector fill read as a memcpy or memset past a 16-byte
        # small-string buffer. Six test sites tripped it on the first Linux CI run, none a real overflow
        # (2026-12-16). Test executables only: plugin and DSP code keep the warning.
        target_compile_options(${target} PRIVATE -Wno-stringop-overflow)
    endif()
    get_target_property(_sources ${target} SOURCES)
    get_target_property(_dir ${target} SOURCE_DIR)
    set(_batched 0)
    set(_alone 0)
    foreach(_source IN LISTS _sources)
        if(NOT _source MATCHES "\\.(cpp|cc|cxx)$")
            continue()
        endif()
        if(IS_ABSOLUTE "${_source}")
            set(_path "${_source}")
        else()
            set(_path "${_dir}/${_source}")
        endif()
        set(_wrapped FALSE)
        if(NOT _source MATCHES "\\$<" AND EXISTS "${_path}")
            file(READ "${_path}" _text)
            string(FIND "${_text}" "namespace { namespace KRATE_UNITY_ID {" _at)
            if(NOT _at EQUAL -1)
                set(_wrapped TRUE)
            endif()
        endif()
        if(_wrapped)
            math(EXPR _batched "${_batched} + 1")
        else()
            set_source_files_properties("${_source}" TARGET_DIRECTORY ${target} PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
            math(EXPR _alone "${_alone} + 1")
        endif()
    endforeach()
    message(STATUS "[KRATE] ${target}: unity batches of ${KRATE_TEST_UNITY_BATCH}: ${_batched} wrapped files, ${_alone} on their own")
endfunction()
