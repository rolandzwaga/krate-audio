# Krate Demo Phase 27: open CI items (T243; SC-007, SC-014)

Written on 2026-12-28 on `feat/krate-demo` at `3e59bcff5`, with steps 16 to 18 not yet committed. **Nothing was pushed and no CI run exists.**
Every item in sections 2 to 4 is PENDING-CI. The user opens the roadmap's one pull request into `main`; the main loop then quotes the log lines
in `compliance.md`.

## 1. SC-007, local half: the job `generated-artifacts`

Every command of the job (`ci.yml:242-566`), in its order, in the working tree with its uncommitted files. 68 commands: 67 `node`, one `cmake`.
**All exit 0.** `git status` was the same before and after. The local Node is v24.23.0; CI uses Node 20 (`ci.yml:251-254`).

The `cmake` command was red on the first try, with exit 1 and no output: `cmake` on this machine's PATH is the Python wrapper that the root
`CLAUDE.md` says does not work. The table shows the run with `C:/Program Files/CMake/bin/cmake.exe`.

| `ci.yml` | Command | Exit | Last line |
|---|---|---|---|
| :256 | `node tools/gen-repo-map.js --check` | 0 | repo-map.json is up to date. |
| :258 | `node tools/gen-symbols.js --check` | 0 | symbols.json is up to date. |
| :260 | `node tools/gen-specs-index.js --check` | 0 | specs/INDEX.md is up to date. |
| :263 | `node tools/lint-layers.js` | 0 | lint-layers: OK — no layer-dependency violations in 5-layer DSP tree. |
| :265 | `node tools/lint-odr.js` | 0 | lint-odr: OK — 1228 definitions scanned, no cross-file name collisions. |
| :271 | `node tools/lint-arch-guarded-includes.js` | 0 | lint-arch-guarded-includes: OK — no krate includes behind architecture guards. |
| :277 | `node tools/lint-float-bit-goldens.js` | 0 | lint-float-bit-goldens: clean (2452 files scanned) |
| :284 | `node tools/lint-midi-timing-goldens.js` | 0 | lint-midi-timing-goldens: clean (2452 files scanned) |
| :293 | `node tools/lint-platform-type-literals.js` | 0 | lint-platform-type-literals: clean -- 2452 file(s) scanned. |
| :303 | `node tools/lint-plugin-editor-baseline.js --self-test` | 0 | lint-plugin-editor-baseline --self-test: OK - 30 cases |
| :304 | `node tools/lint-plugin-editor-baseline.js` | 0 | lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom, and test the preset browser and every view per window |
| :313 | `node tools/lint-plugin-editor-windows.js --self-test` | 0 | lint-plugin-editor-windows --self-test: OK - 75 cases |
| :314 | `node tools/lint-plugin-editor-windows.js` | 0 | lint-plugin-editor-windows: OK - 10 directories, 0 baseline entries left |
| :322 | `node tools/lint-plugin-state-paths.js --self-test` | 0 | lint-plugin-state-paths --self-test: OK - 52 cases |
| :323 | `node tools/lint-plugin-state-paths.js` | 0 | lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left |
| :333 | `node tools/lint-process-allocation-probe.js --self-test` | 0 | lint-process-allocation-probe --self-test: OK - 9 cases |
| :334 | `node tools/lint-process-allocation-probe.js` | 0 | lint-process-allocation-probe: OK - 9 plugins |
| :335 | `node tools/lint-audio-thread-allocations.js --self-test` | 0 | lint-audio-thread-allocations --self-test: OK - 24 cases |
| :336 | `node tools/lint-audio-thread-allocations.js` | 0 | lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline |
| :345 | `node tools/lint-plugin-presentation.js --self-test` | 0 | lint-plugin-presentation --self-test: OK - 35 cases |
| :346 | `node tools/lint-plugin-presentation.js` | 0 | lint-plugin-presentation: OK (9 plugins, 7 listed) |
| :352 | `node tools/lint-float-recursive-state.js --self-test` | 0 | lint-float-recursive-state --self-test: OK - 20 cases |
| :353 | `node tools/lint-float-recursive-state.js` | 0 | lint-float-recursive-state: OK - 199 site(s), all in the baseline |
| :356 | `node tools/lint-block-rate-probe.js --self-test` | 0 | lint-block-rate-probe --self-test: OK - 73 cases |
| :357 | `node tools/lint-block-rate-probe.js` | 0 | lint-block-rate-probe: OK - 9 plugins |
| :363 | `node tools/lint-option-menu-popup.js --self-test` | 0 | lint-option-menu-popup --self-test: OK - 10 cases |
| :364 | `node tools/lint-option-menu-popup.js` | 0 | lint-option-menu-popup: OK - 647 files, every option menu popup takes a callback |
| :370 | `node tools/lint-actions-cache-budget.js --self-test` | 0 | lint-actions-cache-budget self-test: 10 cases OK |
| :371 | `node tools/lint-actions-cache-budget.js` | 0 | lint-actions-cache-budget: OK |
| :377 | `node tools/check-au-plist.js` | 0 | OK   vorago: AUv2 plist version matches version.json and kAUcomponentVersion |
| :385 | `node tools/lint-allocation-operator-overrides.js` | 0 | lint-allocation-operator-overrides: clean -- 2575 file(s) scanned. |
| :395 | `node tools/lint-simd-aligned-loadstore.js` | 0 | lint-simd-aligned-loadstore: clean -- 2452 file(s) scanned. |
| :408 | `node tools/lint-nonfinite-symbols.js` | 0 | lint-nonfinite-symbols: all clear (17 guarded files) |
| :415 | `node tools/lint-finite-bitmask.js` | 0 | lint-finite-bitmask: clean |
| :421 | `node tools/lint-ieee-flag-sets.js` | 0 | lint-ieee-flag-sets: clean (15 IEEE flag sets) |
| :431 | `node tools/lint-serial-test-runs.js --self-test` | 0 | self-test OK (8 serial runs caught, 11 allowed) |
| :432 | `node tools/lint-serial-test-runs.js` | 0 | lint-serial-test-runs: clean (76 files) |
| :437 | `node tools/refresh-ci-test-times.js --self-test` | 0 | refresh-ci-test-times self-test passed |
| :444 | `node tools/lint-wallclock-tags.js` | 0 | lint-wallclock-tags: clean |
| :450 | `node tools/wrap-test-unity.js --check dsp/tests plugins` | 0 | unwrapped but wrappable 0, already wrapped 1245, left alone 76, wrongly wrapped 0 |
| :458 | `node tools/hooks/guard-tidy-scope.js --self-test` | 0 | guard-tidy-scope self-test: 15 cases OK |
| :459 | `node tools/tidy-changed-files.js --self-test` | 0 | tidy-changed-files self-test: 18 cases OK |
| :460 | `node tools/lint-tidy-scope.js --self-test` | 0 | lint-tidy-scope self-test: 5 cases OK |
| :461 | `node tools/lint-tidy-scope.js` | 0 | lint-tidy-scope: OK |
| :470 | `node tools/hooks/guard-test-scope.js --self-test` | 0 | guard-test-scope self-test: 16 cases OK |
| :471 | `node tools/lint-test-scope.js --self-test` | 0 | lint-test-scope self-test: 7 cases OK |
| :472 | `node tools/lint-test-scope.js` | 0 | lint-test-scope: OK |
| :478 | `node tools/hooks/commit-target.js --self-test` | 0 | commit-target self-test: 16 cases OK |
| :486 | `node tools/pre-pr-check.js --self-test` | 0 | pre-pr-check self-test: all cases OK |
| :487 | `node tools/hooks/guard-pre-pr.js --self-test` | 0 | guard-pre-pr self-test: 44 cases OK |
| :495 | `node tools/lint-apple-globals.js` | 0 | lint-apple-globals: OK — 1528 files, no macOS-only name collisions |
| :501 | `cmake -P tools/test-audiounit-sdk-guard.cmake` | 0 | AUDIOUNIT SDK GUARD: 8 cases OK |
| :509 | `node tools/lint-musical-time-truncation.js --self-test` | 0 | lint-musical-time-truncation self-test: 15 cases OK |
| :510 | `node tools/lint-musical-time-truncation.js` | 0 | lint-musical-time-truncation: OK (936 files) |
| :517 | `node tools/lint-unordered-serialization.js --self-test` | 0 | lint-unordered-serialization self-test: 6 cases OK |
| :518 | `node tools/lint-unordered-serialization.js` | 0 | lint-unordered-serialization: OK (936 files) |
| :525 | `node tools/lint-allocation-probes.js --self-test` | 0 | lint-allocation-probes self-test: 7 cases OK |
| :526 | `node tools/lint-allocation-probes.js` | 0 | lint-allocation-probes: OK (1504 files) |
| :533 | `node tools/lint-ci-runner-pins.js --self-test` | 0 | lint-ci-runner-pins self-test: 6 cases OK |
| :534 | `node tools/lint-ci-runner-pins.js` | 0 | lint-ci-runner-pins: OK (16 workflows) |
| :541 | `node tools/lint-nightly-change-gate.js --self-test` | 0 | lint-nightly-change-gate self-test: OK (9) |
| :542 | `node tools/lint-nightly-change-gate.js` | 0 | lint-nightly-change-gate: OK (16 workflows) |
| :549 | `node tools/lint-released-ports.js --self-test` | 0 | lint-released-ports self-test: 7 cases OK |
| :550 | `node tools/lint-released-ports.js` | 0 | lint-released-ports: OK (3376 files) |
| :557 | `node tools/lint-gate-mirrors-ci.js --self-test` | 0 | lint-gate-mirrors-ci self-test: 19 cases OK |
| :558 | `node tools/lint-gate-mirrors-ci.js` | 0 | lint-gate-mirrors-ci: OK (76 workflow checks, all mirrored) |
| :565 | `node tools/lint-workflow-triggers.js --self-test` | 0 | lint-workflow-triggers self-test: 12 cases OK |
| :566 | `node tools/lint-workflow-triggers.js` | 0 | lint-workflow-triggers: OK (16 workflows) |

| Also asked for by T243 | Result |
|---|---|
| The two-window program is in no workflow | yes: `git grep two_window -- .github` prints nothing |
| `sanitizers-nightly.yml`, `valgrind-nightly.yml`, `demo-ci.yml` have no diff | yes, against the phase base `db5955005`: only `ci.yml` differs, by the 10 lines of the new step (`126acfd28`) |
| `ci.yml` needs a repair | no; T243 did not change it |

## 2. SC-007, CI half

| Job | What must hold |
|---|---|
| `generated-artifacts` | The job is green. Its step "Plugin editor windows lint (nothing of one window in the controller)" (`ci.yml:311-314`) prints `lint-plugin-editor-windows --self-test: OK` and `lint-plugin-editor-windows: OK - 10 directories, 0 baseline entries left` |
| the same | "Plugin editor baseline lint" (`ci.yml:301-304`), which now has rule 9, prints `lint-plugin-editor-baseline: OK - 9 plugins ...` |
| the same | "Commit gate mirrors CI lint" (`ci.yml:555-558`) prints `lint-gate-mirrors-ci: OK` |

## 3. SC-014 on the pull request

The line numbers in plan 7.1 have moved; these are today's.

| Job | `ci.yml` | What must hold |
|---|---|---|
| `build-windows` | :568 | Green, with the step "Compiler warning check". `build/test-manifest.txt` names `shared_tests` and the nine plugin programs |
| `build-macos` | :940 | The same; also the AU validation and AUv3 steps of the nine plugins |
| `build-linux` | :1478 | The same as Windows |
| `test-windows` | :1814 | All 8 shards green; the cases below ran with 0 failed assertions |
| `test-macos` | :1854 | The same |
| `test-linux` | :1891 | The same, under `xvfb-run` |

The filter of these jobs is `~[performance]~[perf]~[benchmark]~[!benchmark]~[long]` (`tools/ci-test-shard.js`, `kFilter`). Every case below was
listed from the local Windows programs with that filter plus `[editor-windows]`, and none has a `[.]` tag, so the lane selects all of them.

### 3.1 Open point: a green shard log does not name its cases

SC-014 wants the case names **in the logs**. **As the lane is today, a green log cannot show them:**

- The per-push and sanitizer lanes start each program with `<filter> --skip-benchmarks --order decl` (`tools/ci-test-shard.js:328-331`). Only the
  `[long]` lane adds `--durations yes` (:322), which prints a line per case.
- Without it Catch2 names failed cases only. Seen locally with these arguments: `vorago_tests Vorago_EditorWindowsShort` printed
  `All tests passed (318 assertions in 1 test case)`; the name was only in the `Filters:` line, which in CI holds the lane's filter.
- `valgrind-nightly.yml` starts the programs with `'[lifecycle]'` alone, so its log does not name them either.

T243 may change only `ci.yml`, and only for a repair, so nothing was changed. **To be decided before the pull request opens:**

| Way | What it means |
|---|---|
| Add `'--durations', 'yes'` to the arguments at `tools/ci-test-shard.js:328` | The names are in the per-push and sanitizer logs, and SC-014 is proven as written. One line per case more in every log. Valgrind needs the same in its own workflow |
| Leave the script | SC-014 cannot be proven as written. A green shard would be read together with the case list of section 3.2, which is an inference, and `compliance.md` has to say so |

**Settled on 2026-12-28 with the first way** (correction 41): `tools/ci-test-shard.js` passes `--durations yes` in every lane, and `valgrind-nightly.yml` does the same. The local commands of section 1 that read these files were run again.

### 3.2 The cases

**SC-001**, 33 cases. For `Iterum` (`plugin_tests`), `Disrumpo`, `Ruinae`, `Innexus`, `Gradus`, `Membrum`, `Seraphis`, `Vorago` and `Profundum`
(`<plugin>_tests`): `<Plugin>_EditorWindows`, `<Plugin>_EditorWindowsShort`, `<Plugin>_TwoInstances`. Three plugins are split by close order and have
two more: `Disrumpo_`, `Gradus_` and `Ruinae_EditorWindows_FirstCloses` and `_SecondCloses`. Assertion: the list of findings is empty.

**SC-003**, `shared_tests`: `Shared_EditorWindowsProbe_FindsPlantedDefects` (each planted defect gives exactly its set of findings; the clean
controller gives none) and `Shared_EditorWindowsProbe_Exclusions`. The probe's ten other cases, same prefix: `Session`, `TerminateWithAWindowOpen`,
`ReportFormat`, `FindingLog`, `ViewKey`, `ClassNames`, `RetaggedControl`, `Parameters`, `CheckGroupNamesTheParameter`, `Events`.

**SC-004**, `shared_tests`, 37 cases. Assertion: exact counts and orders.

- `Shared_EditorWindows_`: `SetExistsBeforeOpen`, `StartSelection`, `OpenCloseOrder`, `UnpairedCalls`, `Tick`, `Watch`, `Listeners`,
  `KeptWhileOpen`, `WindowOfControl`, `Newest`, `RandomOrder`
- `Shared_BulkLoadGuardCoversEveryWindow`, `Shared_UpdateBannersInEveryWindow`, `Shared_ClosingWindowEndsItsEdits`
- `Shared_ClosingWindowEndsTheDrag_`: `AdsrDisplay`, `PitchEnvelope`, `StepPattern`, `ArpLane`, `XYMorphPad`
- `Shared_ViewSlot_`: `NullOnceTheViewIsDeleted`, `ARebuildFillsItAgain`, `TheOutgoingViewDiesAfterItsSuccessorWasSet`,
  `TheSameViewTwiceRegistersOnce`, `Array`, `AnInterfaceOfAView`, `TwoSlotsOnOneView`, `ThreeHundredSlots`, `ClearLeavesTheViewAlive`,
  `TheSlotDiesBeforeTheView`
- `Shared_WindowWatcher_`: `OneDependentPerParameterWhileItLives`, `ASecondDeactivateDoesNothing`,
  `AQueuedUpdateIsNotDeliveredAfterDeactivate`, `GivesTheIdOfTheParameterThatChanged`, `OnlyAChangeCounts`, `OneReferenceAfterOwned`,
  `TheLiveCountReturnsToItsFirstValue`, `ReleasedDuringADelivery`

With `Shared_PickerStaysOpenInAnotherInstance` (SC-005) these are the 50 `[editor-windows]` cases of `shared_tests`.

### 3.3 What is likely to differ on macOS and Linux

Read from the code; nothing here was run on either system.

| What | Where | What a red would look like |
|---|---|---|
| **Class names.** MSVC's `type_info::name()` is readable; GCC and Clang need `abi::__cxa_demangle`. View paths in hooks and exclusions are written once for all systems | `tests/test_helpers/editor_windows_snapshot.h:143-152`, `classFromTypeName` above it | `Shared_EditorWindowsProbe_ClassNames` red; or in a plugin's cases `exclusion_unused` with a `differs` for the excluded view |
| **No timer on Linux.** A bare test has no run loop, so `Timer::create` answers null. The tests tick by hand; `wantsTick()` is checked everywhere, the timer object on Windows and macOS only | `plugins/shared/tests/test_editor_windows.cpp:267-272` | A case that waits for a real tick fails on Linux only: tick by hand there. On macOS `hasTimerForTest() == anyOpen()` in `_OpenCloseOrder`, `_Tick` or `_RandomOrder` |
| **Comments in Linux-only files.** This phase added only `editor-window-ok` comments there, and no Windows build compiles them. T053 names the first two; the third is in the same CMake list | `plugins/shared/src/ui/x11_frame_lifecycle.cpp:23`, `src/update/libcurl_fetch.cpp:72, :74`, `src/ui/host_run_loop_bridge.cpp:118`; `plugins/shared/CMakeLists.txt:136-149` | `build-linux` red at compile, or its warning check |
| **Warnings of Clang and GCC** in the new headers and tests | `editor_windows.h`, `view_slot.h`, `window_watcher.h`, `tests/test_helpers/editor_windows_*.h` | The step "Compiler warning check" of `build-macos` or `build-linux` |
| **Fast-math and libc++** on macOS (plan R9) | compared numbers come from the same code | A `differs` on a number, on macOS only |
| **Run time.** `tools/ci-test-times.json` was measured before these cases existed | `disrumpo_tests` first: four long cases | A `stale tools/ci-test-times.json` warning, which is not a red |

A red is repaired at its cause. No case is skipped on one system, and no event, page or view is dropped.

## 4. SC-014 after the merge: the first nightly runs

Both start by schedule on `main` and are gated by `tools/nightly-change-gate.js`; the merge changes `plugins/`, so the next scheduled run tests.

| Workflow | Job | What must hold |
|---|---|---|
| `sanitizers-nightly.yml` (03:37 UTC) | `sanitizers`, which calls `ci.yml` with `sanitize: true`: `build-linux` and the 8 shards of `test-linux` | Green, with no AddressSanitizer or UBSan report. The filter also leaves out `[wallclock]`; no case of section 3.2 has that tag |
| `valgrind-nightly.yml` (05:17 UTC) | `valgrind-editor-lifecycle` | Green: no program ends with exit 99. It runs `[lifecycle]` of the nine plugin programs, so of this phase `<Plugin>_EditorWindowsShort`. It does not run `shared_tests`. Its nine programs share one 60-minute step (`timeout-minutes: 60`), and this phase adds a case to each |

## 5. Status

| SC | Local | CI |
|---|---|---|
| SC-007 | green, section 1 | PENDING-CI, section 2 |
| SC-014 | none possible | PENDING-CI, sections 3 and 4; section 3.1 needs a decision first |
