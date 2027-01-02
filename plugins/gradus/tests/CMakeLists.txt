# ==============================================================================
# Gradus Plugin Tests
# ==============================================================================

# macOS with Xcode: the AUv3 wrapper runs in gradus_tests, so a test can see what MIDI an AUv3 host gets (Gradus audit
# GRA-F201). The wrapper file that auv3_wrapper_macos compiles (a patched copy comes after the SDK's own in its sources)
# is compiled here again, because that library's GetPluginFactory looks for a bundle inside an app; here the factory is
# the plugin's own, entry.cpp, in place of the stub.
set(GRADUS_TEST_FACTORY vstgui_test_stubs.cpp)
set(GRADUS_TEST_AUV3_SOURCES)
if(TARGET auv3_wrapper_macos)
    get_target_property(_auv3_wrapper auv3_wrapper_macos SOURCES)
    list(FILTER _auv3_wrapper INCLUDE REGEX "/AUv3Wrapper\\.mm$")
    list(GET _auv3_wrapper -1 _auv3_wrapper)
    set(_auv3_sdk_sources
        ${_auv3_wrapper}
        ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/auwrapper/NSDataIBStream.mm
        ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/utility/mpeprocessor.cpp
    )
    # SDK sources we cannot modify: no warnings. ARC as in auv3_wrapper_macos.
    set_source_files_properties(${_auv3_sdk_sources} PROPERTIES
        COMPILE_OPTIONS "-w;-fobjc-arc"
        INCLUDE_DIRECTORIES "${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/auv3wrapper/Shared")
    set_source_files_properties(${_auv3_wrapper} PROPERTIES
        COMPILE_DEFINITIONS SMTG_AUV3_WRAPPER_EXTERNAL_PLUGIN_FACTORY=1)
    set_source_files_properties(unit/vst/auv3_midi_output_test.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    set(GRADUS_TEST_FACTORY ../src/entry.cpp)
    set(GRADUS_TEST_AUV3_SOURCES unit/vst/auv3_midi_output_test.mm ${_auv3_sdk_sources})
endif()

add_executable(gradus_tests
    unit/test_main.cpp

    # Ring geometry unit tests (no VSTGUI dependency)
    unit/ui/ring_geometry_tests.cpp

    # Pin flag strip (v1.6 Step Pinning UI) unit tests
    unit/ui/pin_flag_strip_tests.cpp

    # Markov matrix editor unit tests
    unit/ui/markov_matrix_editor_tests.cpp

    # Speed curve data model unit tests
    unit/ui/speed_curve_data_tests.cpp

    # The Euclidean ring shows the rhythm that plays (Gradus audit GRA-012)
    unit/ui/euclidean_center_test.cpp

    # Arp param save/load round-trip guardrail over the shared 3000-3372 range (D3)
    unit/parameters/arpeggiator_params_test.cpp

    # What the factory presets hold: curves, Markov cells, delay steps, chord lanes (Gradus audit T4.3, T4.5)
    unit/parameters/factory_preset_data_test.cpp

    # VST3 validation and parameter tests
    unit/vst/gradus_vst_tests.cpp

    # State v2 -> v3 migration tests (spec 142)
    unit/vst/state_v2_v3_migration_test.cpp

    # MANUAL.md: the direction of Rotation and the settings of the well-known rhythms (Gradus audit GRA-070)
    unit/docs/manual_euclidean_test.cpp

    # Factory presets and v1 state streams load (1.10.5)
    unit/vst/factory_preset_load_test.cpp
    unit/vst/preset_state_paths_test.cpp   # specs/state-path-audit: the shared one-writer / one-apply probe
    unit/process_allocation_test.cpp   # audio-thread allocation guard (process_allocation_probe.h)
    unit/block_rate_test.cpp           # block size and sample rate (B1..B4, block_rate_probe.h, block_rate_baseline.txt)
    # Factory presets come back from Processor::getState unchanged (state-path audit T4.1)
    unit/vst/factory_preset_round_trip_test.cpp
    unit/vst/state_one_reader_test.cpp   # specs/state-path-audit Phase 5: one reader (T9.2)

    # One preset-load path: browser load runs setState; speed-curve depth (T1.40)
    unit/vst/preset_browser_load_test.cpp
    # The SpeedCurveTable message, byte for byte (state-path audit T4, ruling B)
    unit/vst/speed_curve_message_test.cpp
    # The units of the continuous shared arp parameters (state-path audit T4, ruling 2b)
    unit/parameters/arp_continuous_units_test.cpp
    # The component-state bytes are pinned (state-path audit T4, route C)
    unit/vst/state_writer_pin_test.cpp

    # Sequencer Note lane (lane 10) tests (spec 142, Phase 3)
    unit/processor/arpeggiator_core_sequencer_test.cpp
    unit/processor/sequencer_polymetric_test.cpp
    unit/processor/sequencer_rests_advance_test.cpp
    unit/processor/live_mode_byte_identical_test.cpp

    # Held-note transposition semantics tests (spec 142, Phase 4, US2)
    unit/processor/source_mode_transpose_test.cpp

    # FR-022 inertness + source toggle hygiene tests (spec 142, Phase 7, US5)
    unit/processor/source_mode_toggle_test.cpp

    # Sequencer transport-gating tests (spec 142, FR-031 at the Processor boundary)
    unit/processor/sequencer_transport_gating_test.cpp

    # Live-mode transport Play-edge hygiene (audit F3)
    unit/processor/live_mode_play_edge_test.cpp

    # MIDI-delay lane metadata reaches the engine (audit F14)
    unit/processor/midi_delay_lane_metadata_test.cpp

    # Deactivation must not strand sounding notes (audit F4)
    unit/processor/set_active_flush_test.cpp

    # block-rate T6.12: getTailSamples (BR-136)
    unit/processor/tail_samples_test.cpp

    # Audition silence reporting + tempo validity (audit F18, F19)
    unit/processor/audition_and_tempo_test.cpp
    unit/processor/retrigger_beat_and_echo_step_test.cpp

    # Velocity-0 NoteOn must release, not hold (MIDI-flow audit GMF-004)
    unit/processor/velocity_zero_noteon_test.cpp

    # 128-event span cap: no phantom / stranded NoteOffs (MIDI-flow audit GMF-006)
    unit/processor/event_cap_overflow_test.cpp

    # Strummed offsets must stay inside the block (MIDI-flow audit GMF-007)
    unit/processor/strum_offset_range_test.cpp

    # A Slide step releases the note it slides from (Gradus audit GRA-001)
    unit/processor/slide_release_test.cpp

    # A loop wrap inside a host block plays the downbeat once (Gradus audit GRA-013)
    unit/processor/transport_loop_wrap_test.cpp

    # Each instance makes its own random choices, saved with the project (Gradus audit GRA-066)
    unit/processor/instance_seed_test.cpp

    # MIDI controllers: the panic (CC 120 / 123), the sustain pedal, and what passes through (Gradus audit GRA-F302 to F304)
    unit/processor/midi_controllers_test.cpp

    # The playhead parameters name the step that sounds (Gradus audit GRA-053)
    unit/processor/playhead_step_test.cpp

    # Automated Speed Curve Depth reaches the engine (Gradus audit GRA-043)
    unit/processor/speed_curve_depth_test.cpp

    # MIDI boundary representation guards (MIDI-flow audit GMF-013/015/017)
    unit/processor/boundary_metadata_test.cpp

    # No usable audio bus: the arp, the echoes and the MIDI output still run (block-rate T3.22, BR-134)
    unit/processor/no_audio_bus_test.cpp

    # Audition monitor must be polyphonic
    unit/processor/audition_polyphony_test.cpp

    # Audition voices render between events with a smoothed gain (block-rate T3.24: BR-073, BR-195, BR-197)
    unit/processor/audition_segmented_render_test.cpp

    # The audition glides on a Slide step in Slide Time (Gradus audit GRA-075)
    unit/processor/audition_slide_test.cpp

    # The audition voice keeps its level and spectrum at every rate (block-rate T5.40: BR-200)
    unit/processor/audition_rate_level_test.cpp

    # process() runs with FTZ / DAZ whatever the caller's floating-point mode ([gradus][numerics][denormal])
    unit/processor/denormal_mode_test.cpp

    # Piano-roll view tests (spec 142, Phase 6, US3)
    unit/ui/piano_roll_view_test.cpp
    unit/ui/piano_roll_playhead_test.cpp
    unit/ui/piano_roll_visibility_test.cpp

    # Scrolled-out columns of the Delay lane stay hidden (Gradus audit GRA-025)
    unit/ui/midi_delay_lane_editor_test.cpp

    # Delete in the speed curve removes the point that was dragged (Gradus audit GRA-062)
    unit/ui/speed_curve_editor_test.cpp

    # Copy and Paste on the Delay lane (Gradus audit GRA-026)
    unit/ui/lane_clipboard_test.cpp

    # Editor open/close lifecycle regression (willClose UAF guard)
    unit/ui/editor_lifecycle_test.cpp
    unit/ui/editor_screenshot_test.cpp
    unit/ui/editor_windows_hooks.h   # what the editor windows probe needs to know of the plugin
    unit/ui/editor_windows_test.cpp   # two editor windows at once (editor_windows_probe.h)
    unit/ui/state_fingerprint_test.cpp   # hidden: parameters and state bytes to a file (Krate Demo Phase 27)

    # The live update check: banner + manual button views and their uidesc placement
    unit/ui/update_check_test.cpp

    # Ring edit routing / geometry seeding lane-order guard (audit F11 + F12)
    unit/ui/ring_edit_routing_test.cpp

    # Playhead advance must repaint the ring (step animation)
    unit/ui/ring_playhead_invalidation_test.cpp

    # The plugin's own TUs come from gradus_core, linked below; the SDK MemoryStream is a source, as in the plugin.
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp

    # SDK hosting helpers (HostMessage, HostAttributeList) for IMessage tests
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp

    # Stubs for GetPluginFactory/moduleHandle + SDK module init (Linux linker)
    ${GRADUS_TEST_FACTORY}
    ${GRADUS_TEST_AUV3_SOURCES}
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
)

target_link_libraries(gradus_tests
    PRIVATE
        gradus_core
        KrateDSP
        KratePluginsShared
        Catch2::Catch2
        test_helpers
        vstgui_support
        sdk
)
if(GRADUS_TEST_AUV3_SOURCES)
    target_link_libraries(gradus_tests PRIVATE
        sdk_hosting
        "-framework AppKit" "-framework AudioToolbox" "-framework AVFoundation" "-framework CoreAudioKit")
endif()

target_include_directories(gradus_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/tests
        ${vst3sdk_SOURCE_DIR}
        ${vst3sdk_SOURCE_DIR}/vstgui4
)

target_compile_features(gradus_tests PRIVATE cxx_std_20)

# ==============================================================================
# Test Fixtures (spec 142: v2 migration regression artifacts)
# ==============================================================================
# Binary state fixtures + golden MIDI captures live in tests/fixtures/ and are
# committed to the repo (generated by tools/gen_v2_fixtures on the pre-feature
# parent commit). Pass the absolute path to the fixtures directory as a compile
# definition so tests can locate them regardless of the test executable's
# working directory.
target_compile_definitions(gradus_tests
    PRIVATE
        GRADUS_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        # Absolute path to the plugin's UI resources so the editor-lifecycle
        # harness can locate editor.uidesc without a plugin bundle.
        GRADUS_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources"
        GRADUS_BLOCK_RATE_BASELINE="${CMAKE_CURRENT_SOURCE_DIR}/block_rate_baseline.txt"
)

# Compiler warnings matching the plugin target
if(MSVC)
    target_compile_options(gradus_tests PRIVATE
        /W4
        /permissive-
        /Zc:__cplusplus
        /wd4100
        /wd4458
    )
else()
    target_compile_options(gradus_tests PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wno-unused-parameter
    )
endif()

# SDK source we cannot modify: memcpy / memset over PClassInfo structs (GCC -Wclass-memaccess, which -Wall enables).
set_source_files_properties(${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp
    PROPERTIES COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU>:-Wno-class-memaccess>")
# SDK source we cannot modify: virtual destructors inside final classes in hostclasses.h (clang
# -Wunnecessary-virtual-specifier, which -Wall enables; macOS CI). Probe: root CMakeLists.txt.
if(KRATE_CXX_HAS_WUNNECESSARY_VIRTUAL_SPECIFIER)
    set_source_files_properties(${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
        PROPERTIES COMPILE_OPTIONS "-Wno-unnecessary-virtual-specifier")
endif()

# CTest Integration
catch_discover_tests(gradus_tests REPORTER console)

# Precompiled Catch2 + STL when KRATE_TEST_PCH is ON (cmake/KrateTestPch.cmake); after the per-source flag blocks above.
krate_test_pch(gradus_tests)
krate_test_unity(gradus_tests)
