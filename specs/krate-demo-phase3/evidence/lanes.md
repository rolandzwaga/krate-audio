# Krate Demo Phase 3: the lane register

- **Task:** T133 (`specs/krate-demo-phase3/tasks.md`, "T133"). **Date:** 2026-12-16.
- Platform: Windows only (user ruling 2026-12-15, FR-109).
- **Sources:** spec "Lanes (run by the main loop)" (`spec.md:1123-1139`), SC-008, SC-014, SC-015, SC-018
  (`spec.md:1083-1119`), FR-066 (`spec.md:727-731`), FR-077 (`spec.md:790-793`), FR-107 (`spec.md:911-916`), FR-108
  (`spec.md:917-924`); plan §3.13 first paragraph (`plan.md:1073-1081`) and §10 (`plan.md:1724-1745`); Phase 2's format
  (`specs/krate-demo-phase2/evidence/lanes.md`).
- Lanes W, T and P are run by the main loop, unattended, one at a time and alone (FR-107). No build-stage agent runs
  any of them. Only lane CI needs the user (their account). Each script reads no stdin, asks nothing, and exits 0 only
  when its record is complete and its pass rule holds. A failed precondition ends it non-zero with the reason named,
  checked before anything is launched: a busy machine (`busyMachine()`, `lane-common.mjs:32`: a running `cmake.exe`,
  `MSBuild.exe`, `cl.exe`, `clang-tidy.exe`, `krate_demo_host_spike.exe`, any `*_tests.exe`, or a node `run-gate.js`)
  or a missing tool (`requireTool()`, `lane-common.mjs:67`: the tool must exit 0 and print the expected line).
- `apps/krate-demo/probes/checks/check-records.mjs` (T140) reads the `## Lane <L>:` headings below: a field value
  `pending: lane <L>` is accepted only for a lane registered here (FR-077, FR-078).

## Lane W: window, popups, tooltips, highlight and capture

| Field | Value |
|---|---|
| SC | SC-015 (FR-060, FR-062 to FR-065, FR-102, FR-108); the seven-element probe schema of SC-020 is read here too |
| Why a lane | It needs a real editor window on the interactive desktop and a screen recording (FR-108), which no gate may open. It installs nothing and builds nothing, so the main loop runs it, not the user. |
| What the runner does first | 1. An unlocked interactive desktop on this machine (the spike's window must be found by `measureWindow`, `apps/krate-demo/probes/capture/window-rect.mjs:72`, and lie inside the chosen monitor, `regionOnMonitor` :57). 2. Nothing else running: no build, gate, clang-tidy, spike, test executable or agent run (`busyMachine()`). 3. FFmpeg 9.1 with the `ddagrab` filter on `PATH` (P1-15 recorded `ffmpeg version 9.1-full_build-www.gyan.dev`, `specs/krate-demo/probes/results.md:469`). The script checks it with `ffmpeg -hide_banner -h filter=ddagrab`, which must exit 0 and print a line starting `Filter ddagrab` (otherwise `ffmpeg/ddagrab missing`), then records the first line of `ffmpeg -hide_banner -version` in `P3-09`. 4. The build tree `build/krate-demo-probes` holds `VST3/Release/KrateDemoFixtureProbe.vst3`, `VST3/Release/KrateDemoFixture.vst3` and `bin/Release/krate_demo_host_spike.exe` from the closing G16 gate (the lane builds nothing). |
| Exact command | `node specs/krate-demo-phase3/evidence/lane-w-window.mjs` |
| What it runs | Plan §3.13 `lane-w-window.mjs` (`plan.md:1101-1122`), every step after the preconditions: the spike in window mode on the probe bundle `KrateDemoFixtureProbe.vst3`, loaded by explicit build-tree path; before the editor opens, `popup_close_timer {afterMs: 5000, close: "close_editor"}` must answer `kWrongState`; `get_presentation_schema` returns seven elements; `editor_open {topmost: true}`; `output_idx` and the crop rectangle from `regionOnMonitor`. Then, per realisation (a) `probe.native_popup` (closed by `end_menu`), (b) `probe.generic_popup` (closed by `close_editor`, then the editor reopens) and (c) `controls.mode_popup` (closed by the contract's `close`, terminal within 2 s): arm the close timer, send `open`, `echo_ui` every 100 ms for 5 s (p95 and maximum), at 2 s `highlight` then `clear_highlight` on `controls.gain_control` (each terminal within 2 s, read with `get_operation_status`), two `ddagrab` captures mid-window (cropped and whole monitor, `captureArgs`, `apps/krate-demo/probes/capture/ffmpeg-probe.mjs:91`), a PNG and its SHA-256 per frame, and the FR-062 verdict computed from the record alone (blocks when `popup()` has not returned at the end of the window while the menu is shown, or the `echo_ui` p95 exceeds 100 ms). A close that takes longer than 60 s is recorded "not closed" and the spike is ended by P1-22's containment. Then the platform tooltip on the probe bundle (`IPlatformFrame::showTooltip`, ruling 2026-12-15), then the standard bundle `KrateDemoFixture.vst3` for the FR-060 sequence with in-frame tooltip and highlight frames. No input event is synthesised anywhere (FR-062, FR-108). |
| FFmpeg documentation | `ddagrab` video source (Desktop Duplication API capture; options `output_idx`, `video_size`, `offset_x`, `offset_y`): https://ffmpeg.org/ffmpeg-filters.html#ddagrab (FFmpeg filters documentation, section 18.4 "ddagrab" under "Video Sources" in the page's table of contents, read 2026-12-16; the crop options as Phase 1 used them, `specs/krate-demo/decisions/hosting.md:202`). `-h filter=<name>` and `-hide_banner`: https://ffmpeg.org/ffmpeg.html "Generic options" (`plan.md:1103-1104`). The URLs live here, never in the script (tasks.md rule 4). |
| Record | `P3-08` (popup blocking, a, b, c), `P3-09` (capture of popup, tooltip, highlight; the `output_idx` and the FFmpeg version line), `P3-11` (window half: the transport called off the host's UI thread). Files: `specs/krate-demo/probes/records/P3-08/` and `specs/krate-demo/probes/records/P3-09/` (frames, SHA-256 hashes, timings, and a `judgement.md` table whose yes / no column the main loop fills after viewing each PNG, FR-064), `specs/krate-demo/probes/records/P3-11/lane-w.json`. |
| Pass | The script exits 0 only when every record is complete, the verdict for (b) is "does not block" and DS12 is not refuted. SC-015 then also needs: the FR-062 record complete for each of (a), (b), (c); (b)'s frame shows the menu (FR-102); the main loop's yes / no per frame for popup, tooltip and highlight, cropped and whole monitor, written into `P3-09` (FR-064); the FR-060 sequence completes. Thread part (plan §3.6, the stated substitution): every `presentation_call_entered` on the RPC thread and every event on thread `ui`; the record says "GUI-mutation threads: proved in-process by the FR-048 gate cases (Δ guard); the spike log shows call entry and event threads only", and `P3-11`'s Result records that the lane's mutation-thread evidence is inferred. A refutation of DS8 (an overlay not captured), a (b) verdict "blocks" or no menu in (b)'s frame, or a refutation of DS12 stops the run (see "Order and stop rule"). |
| Status | PASS, run 2026-12-17 by the main loop at 23aee2af: `lane-w-window: PASS ((b) does not block; DS12 holds; thread rule holds; FR-060 completed; 12 frames to judge)`; frames judged in `specs/krate-demo/probes/records/P3-09/judgement.md` (DS8 holds; the platform tooltip cannot be shown without input, FR-063) |

## Lane T: timing (presentation does not delay process())

| Field | Value |
|---|---|
| SC | SC-008 (FR-055, FR-083, FR-112) |
| Why a lane | `KrateDemoFixture_PresentationDoesNotDelayProcess` is a CPU-budget case (`[performance]`): it needs an idle machine with nothing else executing (root `CLAUDE.md`, timing-sensitive tests), and the CPU lane is not a build-stage step (`krate-demo-phase.js:419`, :708, as the spec cites them). The performance filter keeps it out of every gate (FR-055). |
| What the runner does first | 1. Nothing else running: no build, gate, clang-tidy, spike, test executable or agent run (`busyMachine()`). 2. The machine idle (not straight after a heavy job: boost clocks drop under sustained load, root `CLAUDE.md`). 3. `C:/Program Files/CMake/bin/cmake.exe` and `pwsh` present (`requireTool`; `pwsh` for the ruled fallback). |
| Exact command | `node specs/krate-demo-phase3/evidence/lane-t-timing.mjs` |
| What it runs | Spec SC-008 steps 1 to 4 (`spec.md:1083-1097`) through plan §3.13 (`plan.md:1083-1094`), from the ON tree only: (1) the busy-machine refusal; (2) `node tools/run-cpu-tests.js --check --no-long --bin build/krate-demo-probes/bin/Release --base a7bcea25 krate_demo_fixture_tests`; on `STALE` or `NOT BUILT`, `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_fixture_tests -- -m:2 /nr:false` (installs OFF), then `--check` again; a second failure ends the lane non-zero; never anything in `build/windows-x64-release`; (3) `node tools/run-cpu-tests.js --no-long --bin build/krate-demo-probes/bin/Release --base a7bcea25 krate_demo_fixture_tests`, alone; if its output says `SKIP krate_demo_fixture_tests (no timing case affected`, the ruled fallback (PD14, ruling 2026-12-15): `pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe -InputFile <file holding the case name>`; (4) it fails when neither run's output names `KrateDemoFixture_PresentationDoesNotDelayProcess` among the cases run (risk R3), and parses the case's `P3-06-RESULT {json}` line into the record. |
| Record | `P3-06` (audio bar); `specs/krate-demo/probes/records/P3-06/result.json` |
| Pass | `KrateDemoFixture_PresentationDoesNotDelayProcess` ran and passed: the measured p99.9 is at or below the DS9 bar (1.5 x the largest of the three baseline p99.9 values, N = 20,000, K = 64), 1,000 operations completed and 0 rejected (`spec.md:1094-1095`). A case that did not run is a fail, never a pass. On a fail the script waits until `busyMachine()` has been empty for 60 s and re-runs once, alone, before the result is treated as a defect; a budget is never relaxed. |
| Status | PASS, run 2026-12-17 by the main loop at 23aee2af, alone: `LANE-T PASS: KrateDemoFixture_PresentationDoesNotDelayProcess` (p99.9 3400 ns, bar 7050 ns; `specs/krate-demo/probes/records/P3-06/result.json`) |

## Lane P: Profundum not supported

| Field | Value |
|---|---|
| SC | SC-014 (FR-017 Profundum row, FR-028, FR-059, FR-105) |
| Why a lane | A product plugin is built and loaded only here, never in a gate (spec "Lanes", Safety). It builds in the phase tree `build/krate-demo-probes`, which has `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF`, so it installs nothing and the user unloads nothing (FR-105): the main loop runs it, not the user. |
| What the runner does first | 1. Nothing else running: no build, gate, clang-tidy, spike, test executable or agent run (`busyMachine()`). 2. `C:/Program Files/CMake/bin/cmake.exe` present (`requireTool`). |
| Exact command | `node specs/krate-demo-phase3/evidence/lane-p-profundum.mjs` |
| What it runs | Plan §3.13 `lane-p-profundum.mjs` (`plan.md:1095-1100`): the SC-001 listing of the system locations before (`system-listing.mjs`); `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum -- -m:2 /nr:false` (an up-to-date tree makes it a no-op); `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe "KrateDemoFixture_ProfundumNotSupported"` (one hidden case by name) and its `P3-15-ROW` line; the spike headless on the build-tree `build/krate-demo-probes/VST3/Release/Profundum.vst3` loaded by explicit path: `load`, `presentation_supported` = false, P1-01's process checks; the listing after; `compareListings` = `identical`. |
| Record | `P3-07` (Profundum not supported), `P3-15` (the FR-017 Profundum row of transport (a)); files `specs/krate-demo/probes/records/P3-07/`, `specs/krate-demo/probes/records/P3-15/` and `specs/krate-demo/probes/records/P3-01/profundum-row.json`, all from the same run |
| Pass | The case and the spike report `kNoInterface` and "not supported" (the adapter's `supported() == false`), the plugin still processes (P1-01's checks pass), and the listing of the system locations is identical before and after the lane (`spec.md:1098-1101`). |
| Status | PASS, run 2026-12-17 by the main loop at 23aee2af: `lane-p-profundum: PASS 12/12 checks (kNoInterface, not supported, still processing, listings identical)` |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-018; the CI halves of SC-027, SC-028 and SC-029 (plan §10, `plan.md:1735`, :1740-1745) |
| Why a lane | Only the user triggers CI (their account). `ci.yml` runs only on the single roadmap-wide pull request into `main`; nothing in this phase triggers it. |
| What the runner does first | The user opens the roadmap-wide pull request into `main` (the main loop commits; the user pushes and opens the PR). |
| Exact command | none: the pull request triggers `.github/workflows/ci.yml` |
| What it runs | Two jobs (plan R-2 as ruled 2026-12-16, encoded in FR-077, FR-086 and SC-018): `presentation-windows`, the new Windows-only ON job (T160; configures `KRATE_PRESENTATION_API=ON` with installs OFF, builds `krate_presentation_vst3`, `KrateDemoFixture`, `krate_demo_fixture_tests` and `shared_tests` in place, checks the log with `tools/check-build-warnings.js`, runs the positive bundle control, then the tests in place through `ci-test-shard.js`, one shard, the per-push filter); `build-windows` (`ci.yml:471`, OFF: the guard lint step with its self-test, and `tools/check-presentation-absent.js` on the product bundles it built). |
| Record | `P3-12`: `Records` = `pending: CI presentation-windows`, `Result` = `pending: CI build-windows` (plan `plan.md:1046`); the job log lines are quoted in the phase compliance file |
| Pass | Both jobs green: `presentation-windows` builds with zero warnings and every non-hidden fixture and `[presentation]` case passes there; the positive control finds the interface in the ON fixture bundle; `build-windows` runs the guard lint and its self-test green, and `check-presentation-absent.js` exits 0 on every product bundle built OFF. |
| Status | not run |

## Order and stop rule

- The main loop runs W, then T, then P, one at a time and alone (FR-107), **between G16 and T170**: the build stage
  returns BLOCKED at T170 after G16's gate (tasks.md "Planned stops", the G16 / G17 line of the group table), the main
  loop runs the three lanes, then resumes the build stage with `resumeFromRunId`, `args.retry_tasks: ["T170"]` and
  `args.retry_epochs: {"G17": 2}`.
- W runs first because its refutation stops the run before the freeze (plan §10, `plan.md:1726-1728`). A refutation
  of DS8 (an overlay not captured), a verdict "blocks" for (b) or no menu in (b)'s frame (FR-102), or a refutation of
  DS12 (a crash, a deadlock, a DS7 violation, or an answer that waits for the host's UI thread) stops the run before
  T170 (FR-066): T and P are not run, the finding goes to the user, and the user's ruling is written into the spec's
  FR row before T170 is retried.
- A lane that ends non-zero on a precondition (busy machine, missing tool, no interactive desktop) is re-run once the
  precondition holds; it is not a refutation.
- Lane CI runs whenever the user opens the roadmap pull request; T170 does not wait for it. `check-records.mjs
  --final` (SC-012) closes only after lanes W, T, P and CI have all run.

## PENDING-CI list

Added by T161 (2026-12-16; plan §10 "PENDING-CI", `plan.md:1737-1745`). The SCs below are proved only by the Windows
CI run on the roadmap-wide pull request into `main`, which the user opens; nothing in this phase triggers CI. Each row
closes when its job is green in that run, and the job log lines are quoted in the phase compliance file.

| SC | Job(s) | Assertion that proves it |
|---|---|---|
| SC-018 | `presentation-windows` | `krate_presentation_vst3`, `KrateDemoFixture`, `krate_demo_fixture_tests`, `shared_tests` build with `check-build-warnings.js` at 0 on the CI runner, and every non-hidden fixture and `[presentation]` case passes there, each fixture case's `FIXTURE-BUNDLE` line naming `build\VST3\Release\` |
| SC-027 (CI half) | `build-windows` | the guard lint step and its self-test run green on every push and pull request |
| SC-028 (CI half) | `build-windows`, `presentation-windows` | `check-presentation-absent.js` exits 0 on every product bundle built OFF; the positive control on the ON fixture bundle exits 1 |
| SC-029 (CI half) | `build-windows`, `build-macos`, `build-linux`, `presentation-windows` | only `presentation-windows` configures ON; the product legs and the macOS and Linux legs configure OFF |

The record rows that wait for it (`specs/krate-demo/probes/results.md`, `P3-12`; the only fields `check-records.mjs`
accepts as `pending: CI <job>`, `CI_ROWS`, `apps/krate-demo/probes/checks/check-records.mjs:46`):

| Entry | Field | Value until the CI run | Closed by |
|---|---|---|---|
| `P3-12` | Records | `pending: CI presentation-windows` | the green `presentation-windows` job (SC-018, the positive half of SC-028) |
| `P3-12` | Result | `pending: CI build-windows` | the green `build-windows` job (the CI halves of SC-027 and SC-028) |

## Agent-run, not lanes

These two runs build and run only the fixture, its tests and the spike, which install nothing and open no window, so
they are build-stage runs, each alone (`spec.md:1138-1139`):

- **SC-007** (T121): lifecycle under AddressSanitizer, `specs/krate-demo-phase3/evidence/asan-lifecycle.mjs`, the
  `[krate-demo][lifecycle]~[.]` cases of `krate_demo_fixture_tests` in `build-asan` through `tools/run-gate.js`, 0 lines
  of `ERROR: AddressSanitizer`; record `P3-03` (`specs/krate-demo/probes/records/P3-03/asan.json`). The configuration
  it builds follows T121's rulings of 2026-12-16 (tasks.md T121).
- **SC-019** (T120 early, T154 of record): the headless spike check, `specs/krate-demo-phase3/evidence/spike-headless.mjs`
  on the build-tree `KrateDemoFixture.vst3`. T120's run is the early DS12 check only
  (`specs/krate-demo/probes/records/P3-11/headless-stage5.json`, never SC-019's evidence); T154's run at the end of 9a
  is SC-019's run of record and writes the headless half of `P3-11` (plan §7.4, `plan.md:1630-1638`).
