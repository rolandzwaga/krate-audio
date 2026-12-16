# Krate Demo Phase 3: clang-tidy record (SC-010)

- **Task:** T161 step 1 (`specs/krate-demo-phase3/tasks.md`, "T161"). **Date:** 2026-12-16.
- **Tree:** `feat/krate-demo` at `45f567b0` plus the phase's uncommitted work (tidy's change set is "since HEAD", so every
  Phase 3 file is in it).
- **Rules:** plan PD15 and decision R-1 (`plan.md:233-251`, `plan.md:1819`), plan §7.4 "SC-010 tidy precondition"
  (`plan.md:1622-1624`); vacuity guard `specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs` (T016).
- **Verdict: RED.** The database is ON and the vacuity guard passes on the database and on both logs, so the runs are
  not vacuous; but the two "Warnings:" lines read 1839 and 309, not 0 (SC-010). 419 distinct warnings across 25 files.
  None of those files is in T161's file list, so none was fixed here (see "What is red, and who owns it").

## 1. The compile database (PD15, configure only)

Shell: PowerShell with the MSVC environment from
`C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\Launch-VsDevShell.ps1 -Arch amd64 -HostArch amd64`
(the preset needs it: `CMakePresets.json:50-52`, "Run from VS Developer Command Prompt"; as Phase 2's lane did,
`specs/krate-demo-phase2/evidence/lane-t-tidy.js:6-7`).

```
"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
```

- Log `F:/tmp/gate/krate-demo-phase3-T161-ninja-configure.log`; exit 0; last line
  `-- Build files have been written to: F:/projects/iterum/build/windows-ninja`.
- Compiler found: `CMAKE_CXX_COMPILER_ID = MSVC`, `CMAKE_CXX_COMPILER_VERSION = 19.44.35230.0` (log lines 17-18).
  Before the reconfigure the cache held `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=ON` (`CMakeCache.txt:1142`) and
  `VSTWORK_INSTALL_PRESETS:BOOL=ON` (:1145); the reconfigure sets both OFF (FR-112). Nothing was built in this tree.

```
node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json
--db build/windows-ninja/compile_commands.json: PASS
  2336 entries; 82 with KRATE_PRESENTATION_API=1
  plugins/shared/src/presentation/vst3/presentation_transport.cpp: present
[exit 0]
```

## 2. The two tidy runs (changed files, no `-Quiet`, no `-Full`), each from the MSVC environment

| Run | Command | Log | Files analysed | Summary lines | Vacuity guard on the log |
|---|---|---|---|---|---|
| krate-demo | `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4` | `F:/tmp/gate/krate-demo-phase3-T161-tidy-krate-demo.log` (3558 lines) | 28 (log :35, "Found 28 source files to analyze") | `[OK]   Errors: 0` (:3556), `[WARN]   Warnings: 1839` (:3557) | PASS, exit 0: 1 skipped TU line, the allowed `apps/krate-demo/fixture-plugin/src/fixture_probe_popups.cpp` (log :4) |
| shared | `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4` | `F:/tmp/gate/krate-demo-phase3-T161-tidy-shared.log` (638 lines) | 8 (log :19): `presentation_response_stream.cpp`, `presentation_transport.cpp`, `presentation_controller_adapter.cpp`, `presentation_host_adapter.cpp`, `presentation_wire_codec_isolation.cpp`, `presentation_wire_codec.cpp`, `test_presentation_contract.cpp`, `test_presentation_vst3.cpp` | `[OK]   Errors: 0` (:636), `[WARN]   Warnings: 309` (:637) | PASS, exit 0: 6 skipped TU lines (log :4-9), all Linux-only or libcurl files (`host_run_loop_bridge`, `x11_frame_lifecycle`, `libcurl_fetch` and their tests), none under a forbidden prefix |

Both process exits were 0 (`run-clang-tidy.ps1` reports warnings without failing). The counts include every repeat of
a header warning per TU; `sort -u` over the `warning:` lines gives 384 (krate-demo) and 104 (shared), 419 together.

## 3. What is red, and who owns it (distinct warnings per file and check)

| File | Count | Checks |
|---|---|---|
| `plugins/shared/src/presentation/presentation_contract.h` | 67 | 66 modernize-use-designated-initializers, 1 readability-use-anyofallof |
| `plugins/shared/src/presentation/vst3/presentation_transport.h` | 2 | cppcoreguidelines-virtual-class-destructor (`IPresentationEventReceiver` :22, `IPresentationTransport` :30) |
| `plugins/shared/src/presentation/presentation_wire_codec.cpp` | 6 | 2 designated-initializers, 2 use-integer-sign-comparison, 1 return-const-ref-from-parameter, 1 simplify-boolean-expr |
| `plugins/shared/src/presentation/vst3/presentation_response_stream.cpp` | 1 | readability-avoid-nested-conditional-operator |
| `plugins/shared/tests/test_presentation_vst3.cpp` | 28 | 15 designated-initializers, 7 unchecked-optional-access, 5 use-starts-ends-with, 1 suspicious-stringview-data-usage |
| `apps/krate-demo/fixture-plugin/src/fixture_provider.cpp` | 35 | 14 use-scoped-lock, 7 designated-initializers, 5 empty-catch, 5 unchecked-optional-access, 2 loop-convert, 1 convert-member-functions-to-static, 1 simplify-boolean-expr |
| `apps/krate-demo/fixture-plugin/src/fixture_operation_tracker.cpp` | 5 | use-scoped-lock |
| `apps/krate-demo/fixture-plugin/src/fixture_controller.cpp` | 3 | bugprone-unhandled-exception-at-new |
| `apps/krate-demo/fixture-plugin/src/fixture_snapshot.cpp` | 2 | use-scoped-lock |
| `apps/krate-demo/fixture-plugin/tests/fixture_events_test.cpp` | 43 | 22 unchecked-optional-access, 19 designated-initializers, 1 avoid-endl, 1 use-anyofallof |
| `apps/krate-demo/fixture-plugin/tests/fixture_async_test.cpp` | 40 | 25 unchecked-optional-access, 12 designated-initializers, 2 avoid-endl, 1 use-integer-sign-comparison |
| `apps/krate-demo/fixture-plugin/tests/fixture_lifecycle_test.cpp` | 38 | 17 designated-initializers, 12 unchecked-optional-access, 5 raw-string-literal, 1 exception-escape, 1 avoid-endl, 1 unnecessary-value-param, 1 use-anyofallof |
| `apps/krate-demo/fixture-plugin/tests/fixture_threads_test.cpp` | 26 | 14 designated-initializers, 5 unchecked-optional-access, 3 raw-string-literal, 3 implicit-bool-conversion, 1 avoid-endl |
| `apps/krate-demo/fixture-plugin/tests/fixture_timer_test.cpp` | 19 | 14 unchecked-optional-access, 4 raw-string-literal, 1 avoid-endl |
| `apps/krate-demo/fixture-plugin/tests/fixture_test_support.cpp` | 18 | 8 designated-initializers, 3 unchecked-optional-access, 3 raw-string-literal, 2 unnecessary-value-param, 1 return-braced-init-list, 1 avoid-endl |
| `apps/krate-demo/fixture-plugin/tests/fixture_transport_test.cpp` | 17 | unchecked-optional-access |
| `apps/krate-demo/fixture-plugin/tests/fixture_state_test.cpp` | 14 | 13 unchecked-optional-access, 1 designated-initializers |
| `apps/krate-demo/fixture-plugin/tests/fixture_errors_test.cpp` | 12 | 7 designated-initializers, 5 unchecked-optional-access |
| `apps/krate-demo/fixture-plugin/tests/fixture_bundle_test.cpp` | 11 | 7 designated-initializers, 3 unchecked-optional-access, 1 return-braced-init-list |
| `apps/krate-demo/fixture-plugin/tests/fixture_transport_checks_test.cpp` | 11 | 7 unchecked-optional-access, 3 designated-initializers, 1 avoid-endl |
| `apps/krate-demo/fixture-plugin/tests/fixture_schema_test.cpp` | 7 | 5 designated-initializers, 2 unchecked-optional-access |
| `apps/krate-demo/fixture-plugin/tests/fixture_timing_test.cpp` | 5 | 3 implicit-bool-conversion, 1 designated-initializers, 1 avoid-endl |
| `apps/krate-demo/fixture-plugin/tests/fixture_popup_test.cpp` | 2 | 1 unchecked-optional-access, 1 designated-initializers |
| `apps/krate-demo/fixture-plugin/tests/fixture_test_support.h` | 1 | designated-initializers |
| MSVC `<thread>` :56 (reported against thread lambdas in `fixture_errors_test.cpp:55`, `fixture_events_test.cpp:180`, `fixture_lifecycle_test.cpp:174` and three more) | 6 | bugprone-exception-escape; the fix is in the test lambdas, not the system header |

The full distinct lists: `F:/tmp/gate/t161-tidy-kd-unique.txt` and `F:/tmp/gate/t161-tidy-shared-unique.txt`.

T161's file list (tasks.md, "T161", **Files**) holds only evidence files, so the fixes belong to the tasks that own
these sources (G8 and G9 for the fixture and the shared library, G7 for the tests, T050 / T151 for
`presentation_contract.h`). They must land before T170 freezes `presentation_contract.h` and
`presentation/vst3/presentation_transport.h` (FR-075): two of the red files are lock-manifest files.
