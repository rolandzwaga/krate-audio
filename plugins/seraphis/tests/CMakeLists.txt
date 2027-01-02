# ==============================================================================
# Seraphis Plugin Tests
# ==============================================================================

add_executable(seraphis_tests
    unit/test_main.cpp
    unit/processor_bus_test.cpp
    unit/param_denorm_test.cpp
    unit/state_roundtrip_test.cpp
    unit/component_state_paths_test.cpp   # state-path Phase 5 T9.5: one state through both load paths
    unit/midi_event_test.cpp
    unit/lifecycle_test.cpp
    unit/class_b_grid_delivery_test.cpp   # block-rate T3.8: class-(b) values on the engine's grid (BR-090, BR-131)
    unit/controller/editor_lifecycle_test.cpp
    unit/controller/editor_screenshot_test.cpp
    unit/controller/editor_windows_test.cpp   # two editor windows at once
    unit/controller/editor_windows_hooks.h   # what the editor windows probe needs to know of the plugin
    unit/controller/state_fingerprint_test.cpp   # hidden: parameters and state bytes to a file (Krate Demo Phase 27)
    integration/processor_audio_test.cpp
    integration/param_flow_test.cpp

    # Seraphis Phase 9 (specs/seraphis-phase9-parameters): full parameter
    # surface + v2 state. This list is ENUMERATED, not globbed - an unregistered
    # TU silently drops out of the build and its cases never run.
    unit/parameter_surface_test.cpp
    unit/state_v2_test.cpp
    unit/morph_sync_test.cpp
    integration/param_reach_test.cpp
    integration/param_cadence_test.cpp
    integration/param_continuity_test.cpp
    integration/macro_wiring_test.cpp
    integration/param_character_test.cpp
    integration/param_perf_test.cpp

    # Seraphis Phase 10 (specs/seraphis-phase10-effects): effects chain + v3
    # state. Same rule as Phase 9 above - this list is ENUMERATED, not globbed,
    # so an unregistered TU silently drops out of the build and its cases never
    # run (Catch2 reports "No tests ran" rather than a failure).
    unit/state_v3_test.cpp
    integration/effects_chain_test.cpp
    integration/effects_send_grid_test.cpp   # block-rate T3.9: the send on the cell and the absolute chunk grid
    integration/bloom_wander_grid_test.cpp   # block-rate T3.10: bloom hand-off at cell ticks / events, walks on the engine clock
    integration/effects_perf_test.cpp

    # Seraphis Phase 11 (specs/seraphis-phase11-ui): the organism-first editor.
    # Same rule as Phases 9 and 10 above - this list is ENUMERATED, not globbed,
    # so an unregistered TU silently drops out of the build and its cases never
    # run (Catch2 reports "No tests ran" rather than a failure).
    #
    # T027 audit: all five Phase 11 TUs are present here EXACTLY ONCE. Verify this
    # list by the rebuilt `M test cases` count against T001's baseline, never by
    # the exit code - an unregistered TU exits 0.
    integration/cloud_frame_test.cpp
    unit/controller/custom_view_test.cpp
    integration/partial_edit_test.cpp
    integration/ui_negative_control_test.cpp
    # ui_perf_test.cpp carries SC-011's RT-safety arms now and the [.perf] CPU
    # arms (SC-009/SC-010) later, so it is created BEFORE any baseline is pinned
    # and must NOT appear in the -fno-fast-math block below - see the note there.
    integration/ui_perf_test.cpp

    # Seraphis Phase 12 (specs/seraphis-phase12-presets-release): the factory
    # preset library + release readiness. Same rule as Phases 9, 10 and 11 above
    # - this list is ENUMERATED, not globbed, so an unregistered TU silently
    # drops out of the build and its cases never run (Catch2 reports "No tests
    # ran" rather than a failure, and the exit code stays 0).
    unit/preset/factory_preset_test.cpp
    integration/preset_render_sweep_test.cpp
    # Phase 12 hotfix (2026-08-05): the browser double-click -> load-provider
    # seam, which none of the above drives (they all call Processor::setState
    # directly). See the TU banner.
    integration/preset_load_test.cpp
    # state-path-audit: one state writer, one apply path (the shared probe), T7.1
    integration/preset_state_paths_test.cpp
    unit/process_allocation_test.cpp   # audio-thread allocation guard (process_allocation_probe.h)
    unit/block_rate_test.cpp           # block-size / sample-rate probe (block_rate_probe.h)
    unit/tail_samples_test.cpp         # block-rate T6.12: getTailSamples (BR-136)
    unit/reverb_config_test.cpp        # audit T1.11: the reverb in makeSeraphisReverbConfig()'s configuration
    integration/automation_reconfigure_attribution_test.cpp  # block-rate T9.18: the reconfigure leftover (BR-213)

    # The plugin's own TUs come from seraphis_core, linked below; the SDK MemoryStream is a source, as in the plugin.
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp

    # SDK hosting helpers (HostApplication, HostMessage, HostAttributeList)
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp

    # Stubs for GetPluginFactory/moduleHandle + SDK module init (Linux linker)
    vstgui_test_stubs.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
)

# `sdk` AFTER `vstgui_support` — see the comment in vstgui_test_stubs.cpp.
target_link_libraries(seraphis_tests
    PRIVATE
        seraphis_core
        KrateDSP
        KratePluginsShared
        Catch2::Catch2
        test_helpers
        vstgui_support
        sdk
)

target_include_directories(seraphis_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/tests
        ${CMAKE_SOURCE_DIR}/tools
        ${vst3sdk_SOURCE_DIR}
        ${vst3sdk_SOURCE_DIR}/vstgui4
)

target_compile_features(seraphis_tests PRIVATE cxx_std_20)

# FR-063: tests locate resources/editor.uidesc through this definition.
#
# SC-011's "locks and exceptions" clause is instrumented in
# integration/effects_perf_test.cpp by scanning the Phase 10 audio-thread source
# set for lock and throw primitives. That scan needs the two roots those sources
# live under, so they are handed to the TU the same way the resources path is.
target_compile_definitions(seraphis_tests
    PRIVATE
        SERAPHIS_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources"
        SERAPHIS_SRC_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../src"
        SERAPHIS_BLOCK_RATE_BASELINE="${CMAKE_CURRENT_SOURCE_DIR}/block_rate_baseline.txt"
        KRATE_DSP_INCLUDE_DIR="${CMAKE_SOURCE_DIR}/dsp/include"
)

# FR-064: disable -ffast-math for IEEE 754 compliant NaN/Inf handling.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(
        unit/lifecycle_test.cpp
        integration/processor_audio_test.cpp
        integration/param_flow_test.cpp
        # Seraphis Phase 9: SC-012 injects non-finite payloads in state_v2_test
        # and SC-005's per-sample step statistic in param_continuity_test must
        # not be reshaped by fast-math contraction. ONLY these two of the nine
        # Phase 9 TUs are listed; the other seven must NOT be.
        # integration/param_perf_test.cpp in particular must stay out:
        # -fno-fast-math would move the figures its baselines are pinned to
        # (same rule as dsp/tests/CMakeLists.txt:735-740).
        integration/param_continuity_test.cpp
        unit/state_v2_test.cpp
        # Seraphis Phase 10: effects_chain_test checks non-finite payloads by
        # bit pattern and measures per-sample step statistics that fast-math
        # contraction would reshape; state_v3_test round-trips raw floats.
        # ONLY these two of the three Phase 10 TUs are listed.
        # integration/effects_perf_test.cpp must stay out for the same reason
        # param_perf_test.cpp does: -fno-fast-math would move the figures its
        # baselines are pinned to.
        integration/effects_chain_test.cpp
        unit/state_v3_test.cpp
        # Seraphis Phase 11: integration/cloud_frame_test.cpp and
        # unit/controller/custom_view_test.cpp are DELIBERATELY ABSENT. They
        # inject no non-finite payloads and measure no per-sample step statistic
        # - every number they assert is an integer count, a comparison of two
        # reads of the same live DSP/UI state, or (SC-008) a RELATIVE 1e-5
        # comparison of two frame sequences the SAME compiled path produced in
        # the same process, which fast-math contraction reshapes identically on
        # both sides. integration/ui_perf_test.cpp is ABSENT for the same reason
        # param_perf_test.cpp and effects_perf_test.cpp are: it carries the
        # phase's [.perf] CPU arms, and -fno-fast-math would move the figures
        # their baselines are pinned to. Its RT-safety arms assert integer counts
        # only and inject no non-finite value. Only
        # partial_edit_test.cpp and ui_negative_control_test.cpp get the flag in
        # this phase (plan section 10.3). T027 audit: EXACTLY those two Phase 11
        # entries are present below, and cloud_frame_test.cpp / ui_perf_test.cpp /
        # custom_view_test.cpp are confirmed absent.
        #
        # partial_edit_test.cpp DOES get it: SC-018 fuzzes Processor::notify with
        # bit-pattern NaN/Inf EditMessage payloads and asserts on the rejection,
        # and SC-029 measures a per-chunk step statistic that fast-math
        # contraction would reshape.
        integration/partial_edit_test.cpp
        # ui_negative_control_test.cpp DOES get it: SC-001 compares two renders
        # per-sample at EXACTLY 0.0f, and fast-math contraction is free to fuse
        # the two arms' arithmetic differently once anything around the call site
        # changes.
        integration/ui_negative_control_test.cpp
        # Seraphis Phase 12: FR-009 checks stored floats for non-finiteness by
        # bit pattern.
        unit/preset/factory_preset_test.cpp
        # preset_render_sweep_test.cpp DOES get it too: bit-pattern non-finite
        # checks over every rendered sample and per-second RMS statistics.
        integration/preset_render_sweep_test.cpp
        PROPERTIES COMPILE_FLAGS "-fno-fast-math -fno-finite-math-only -ffp-contract=off"
    )
endif()

# CTest Integration (FR-065)
catch_discover_tests(seraphis_tests REPORTER console)

# Krate Demo Phase 13: the Presentation API's cases, Windows presentation builds only (before the PCH and unity calls).
if(KRATE_PRESENTATION_API)
    target_sources(seraphis_tests PRIVATE
        unit/presentation/presentation_test_window.h
        unit/presentation/presentation_test_window.cpp   # the only one that includes windows.h; never wrapped
        unit/presentation/presentation_session.h
        unit/presentation/presentation_session.cpp
        unit/presentation/presentation_test_access.h
        unit/presentation/presentation_test_access.cpp
        unit/presentation/presentation_oracle.h
        unit/presentation/presentation_oracle.cpp
        unit/presentation/presentation_schema_test.cpp
        unit/presentation/presentation_errors_test.cpp
        unit/presentation/presentation_panel_test.cpp
        unit/presentation/presentation_tabs_test.cpp
        unit/presentation/presentation_highlight_test.cpp
        unit/presentation/presentation_menus_test.cpp
        unit/presentation/presentation_popup_test.cpp
        unit/presentation/presentation_tooltip_test.cpp
        unit/presentation/presentation_state_test.cpp
        unit/presentation/presentation_lifecycle_test.cpp
        unit/presentation/presentation_two_editors_test.cpp
        unit/presentation/presentation_threads_test.cpp
        unit/presentation/presentation_conformance_test.cpp
        unit/presentation/presentation_highlight_look_test.cpp   # Krate Demo Phase 23
    )
    target_link_libraries(seraphis_tests PRIVATE nlohmann_json::nlohmann_json)
    target_compile_definitions(seraphis_tests PRIVATE SERAPHIS_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
endif()

# Precompiled Catch2 + STL when KRATE_TEST_PCH is ON (cmake/KrateTestPch.cmake); after the per-source flag blocks above.
krate_test_pch(seraphis_tests)
krate_test_unity(seraphis_tests)
