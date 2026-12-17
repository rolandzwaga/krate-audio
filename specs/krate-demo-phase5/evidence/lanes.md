# Krate Demo Phase 5: the lane register

- **Task:** T081 (`specs/krate-demo-phase5/tasks.md:1608-1634`). **Date:** 2026-12-17.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:1162-1209`); the SC rows each lane proves
  (`spec.md:852-1158`, cited per lane); plan §7.6 "SCs proved only by a lane" (`plan.md:1395-1399`) and §10 "Lanes that
  need the user or the main loop" (`plan.md:1485-1501`); Phase 3's form (`specs/krate-demo-phase3/evidence/lanes.md`).
- **Phase base:** `9ce9b9df6ef1d4247c0d0d6151a64906d8b8e98c` (commit `9ce9b9df6`, "docs(krate-demo): phase 5 plan,
  tasks and rulings"), the parent of Phase 5's first code commit, as T001 recorded it
  (`specs/krate-demo-phase5/evidence/records/start.md`, "## Phase base"). Lane T5 passes it as `--base` to
  `tools/run-cpu-tests.js` (FR-134); the script reads it from `start.md` through `phaseBase()` (`lane-common.mjs:47-53`),
  and SC-032 diffs `tools/run-clang-tidy.sh` against it (T082 step 7).
- **Order:** P5, then W5, then T5, then CI (`spec.md:1168-1169`, `plan.md:1491`). W5 and T5's Profundum half use the
  bundle and the binaries P5 builds, and both refuse to start until lane P5's record names the current HEAD.
- Lanes P5, W5 and T5 are run by the main loop, unattended, one at a time and alone. No build-stage agent runs any of
  them, and none is in a gate. Only lane CI needs the user (their account). Each script reads no stdin, asks nothing,
  opens no socket, and exits 0 only when its record is complete and its pass rule holds; a failed precondition ends it
  with exit 2 and the reason named, before anything is launched or written. The shared precondition is Phase 3's
  `busyMachine()` (re-exported by `lane-common.mjs:14` from `specs/krate-demo-phase3/evidence/lane-common.mjs`): a
  running `cmake.exe`, `MSBuild.exe`, `cl.exe`, `clang-tidy.exe`, a spike, any `*_tests.exe` or a node `run-gate.js`
  refuses the lane.
- A compliance row an SC below proves stays `pending-lane` until its lane's record exists (`spec.md:1164-1166`); its
  status in this file is `pending: lane <L>` until the main loop runs the lane and writes the result here.

## Lane P5: Profundum integration

| Field | Value |
|---|---|
| SC | The Profundum halves of SC-001 (`spec.md:852`), SC-003 (:861), SC-004 (:871), SC-005 (:882), SC-006 (:890), SC-010 (:923), SC-011 (:929), SC-012 (:935), SC-013 (:943), SC-014 (:946) and SC-047 (:1128); SC-027 for this lane (:1035) |
| Why a lane | A product plugin (`Profundum`) is built and loaded only here, never in a gate (spec "Lanes", `spec.md:1171-1179`; Safety, `spec.md:1249-1250`). The build runs in the phase tree `build/krate-demo-probes`, whose cache has `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` (line 988) and `VSTWORK_INSTALL_PRESETS:BOOL=OFF` (line 991) (`records/start.md`, "Phase tree"), so the build of `Profundum` installs nothing and the user unloads nothing (spec Review notes, `spec.md:1318-1320`; Phase 3 lane P precedent). It is still never an agent's step and never a gate, so the main loop runs it, not the user. |
| What the runner does first | 1. Nothing else running (`busyMachine()` null). 2. `C:/Program Files/CMake/bin/cmake.exe` answers (`requireTool`). 3. The phase tree's `CMakeCache.txt` holds both install lines OFF (`checkInstallsOff`), else the lane stops. 4. `specs/krate-demo-phase3/evidence/system-listing.mjs`, `tools/check-build-warnings.js`, `apps/krate-demo/tests/host-real/host-profundum.adapter.test.ts` and `apps/krate-demo/node_modules/vitest` exist (the lane installs nothing). 5. HEAD and the phase base resolve (`lane-p5-profundum.mjs:126-146`). |
| Exact command | `node specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs` |
| What it runs | Plan §10 row P5 (`plan.md:1495`), in order (`lane-p5-profundum.mjs:8-22`): (1) the SC-027 listing of the system locations before; (2) one capped build `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host krate_demo_host_tests -- -m:2 /nr:false` to a log, then `node tools/check-build-warnings.js <log>` (exit 0 required); (3) each hidden `[.][krate-demo-host-profundum]` case except `KrateDemoHostProfundum_RealtimePacingBound` (lane T5's), one by name, from `build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe` with `KRATE_DEMO_PROFUNDUM_VST3=<tree>/VST3/Release/Profundum.vst3` (each case holds the plan §6 rule-1 settings redirect itself), while the lane samples the test exe's TCP connections and UDP endpoints every 100 ms (any non-loopback row fails the lane): `KrateDemoHostProfundum_LoadsByExplicitPath` (SC-001), `_DumpMatchesEnum` (SC-003), `_SetsEveryAutomatableParameter` (SC-004), `_Q15On1001` (SC-005), `_RendersRepeatably` (SC-010), `_PanicLeavesSilence` (SC-011), `_PresetsAndForeignRefusal` (SC-012), `_ResetRestoresDefaults` (SC-013), `_ApplyRestoresState` (SC-014) (`lane-p5-profundum.mjs:59-69`); (4) from `apps/krate-demo`, `npm run test:host -- tests/host-real/host-profundum.adapter.test.ts` with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_PROFUNDUM_VST3` set to the phase tree's files (FR-122: SC-004, SC-006, SC-012 and SC-047 through the adapter, `lane-p5-profundum.mjs:70-71`); (5) the listing after (taken whenever the listing before was, even after a failed step) and the comparison. Profundum is loaded only from the build tree by explicit path, never from a system VST3 folder. |
| Record | `specs/krate-demo-phase5/evidence/records/lane-p5/` (replaced by each run that passes the preconditions): `build.log`, `cases/<case>.log`, `sockets.json`, `vitest-adapter.log`, `listing-before.json`, `listing-after.json`, and `result.json` holding HEAD, the phase base, the SHA-256 of the build-tree `Profundum.vst3` binary, `krate_demo_host.exe` and `krate_demo_host_tests.exe`, the null-depth lines per case and pass / fail per SC and per check (`lane-p5-profundum.mjs:24-28`). Lanes W5 and T5 read its `head` and `binaries.*.sha256`. |
| Pass | The script exits 0 with the last line `lane-p5-profundum: PASS <n>/<n> checks (9 cases, adapter, no non-loopback socket, listings identical)` (`lane-p5-profundum.mjs:284`): the build log is warning-free, all nine cases and the adapter file pass (each asserts its SC's bar as the spec row states it: class ID `94C64960F7E844BEB439A0F395AF84C9` and 95 parameters for SC-001, the 95-ID oracle for SC-003, readback within 1e-6 for SC-004, null at ≤ -80 dB for SC-010 / 013 / 014 / 047, ≤ -100 dBFS after the panic for SC-011), no non-loopback socket is sampled, and the two listings compare `identical` (SC-027). A bar is never relaxed. |
| Status | pass, 2026-12-18 at `bae5a83d8`: `lane-p5-profundum: PASS 23/23 checks (9 cases, adapter, no non-loopback socket, listings identical)` (`records/lane-p5/result.json`) |

## Lane W5: window

| Field | Value |
|---|---|
| SC | SC-021 (`spec.md:986`), SC-022 (:1001), SC-025 (2) (:1024), SC-028 (:1039), SC-049 preset-folder half (:1142), SC-050 (:1151); SC-027 for this lane (:1035) |
| Why a lane | It opens Profundum's real editor window on the interactive desktop and captures it with FFmpeg's `ddagrab` (ruling 2026-12-15, roadmap :623-625; spec "Lane W5", `spec.md:1180-1188`), which no gate may do. It builds nothing and installs nothing (lane P5 builds the phase tree), so the main loop runs it, not the user; the user's only step is installing FFmpeg if it is missing. |
| What the runner does first | In this order, each a refusal with exit 2 and nothing written (`lane-w5-window.mjs:12-23`): 1. an unlocked interactive desktop (`query user` shows this session Active and the input desktop is `Default`), else "desktop locked"; 2. nothing else running (`busyMachine()` null); 3. `build/krate-demo-probes/VST3/Release/Profundum.vst3`, `bin/Release/krate_demo_host.exe` and `bin/Release/krate_demo_host_tests.exe` exist and `records/lane-p5/result.json` names the current HEAD and the same SHA-256 for each, else "run lane P5 first" (lane P5 run for the current HEAD; the lane builds nothing); 4. FFmpeg with `ddagrab` on `PATH`: `ffmpeg -hide_banner -h filter=ddagrab` exits 0 and prints `Filter ddagrab` (Phase 3 lane W precondition 3), else "ffmpeg/ddagrab missing". FFmpeg was not installed at the 2026-12-13 survey, so installing it is the user's step; the Phase 1 and Phase 3 records name `ffmpeg version 9.1-full_build-www.gyan.dev` (`specs/krate-demo/probes/results.md:469`); 5. every `uidescLines` entry of `lane-w5-control-rects.json` still reads as recorded, in the working tree and at HEAD, else "control rects stale". |
| Exact command | `node specs/krate-demo-phase5/evidence/lane-w5-window.mjs` |
| What it runs | Plan §10 row W5 (`plan.md:1496`; `lane-w5-window.mjs:25-28`): the SC-027 listing before; the five hidden `[.][krate-demo-host-window]` cases by name, one per run, with `KRATE_DEMO_PROFUNDUM_VST3` set and the test exe's sockets sampled every 100 ms: `KrateDemoHostWindow_ProfundumSizesAndScales`, `_UserCloseKeepsProcessing`, `_ResetReopensAtScale`, `_PluginResizeHonoured` (SC-021) and `_MonitorScaleNeverForwarded` (SC-050) (`lane-w5-window.mjs:62-68`); from `apps/krate-demo`, `npm run test:host -- tests/host-real/host-window.test.ts` with `KRATE_DEMO_WINDOW_LANE=1` (the zoom steps of SC-021, SC-025 (2), the preset-folder half of SC-049); `sc022HostOriginatedChanges` (SC-022: the four controls MacroWeight, VoiceMode, MorphIndicatorSlider and MorphPosition read-out, rects from the lane data file, the window found by its title through `measureWindow`, never by the host, DS12; two no-change captures and one after a scheduled change per control), with the host PID's sockets sampled every 100 ms through the owner-PID tables `GetExtendedTcpTable` / `GetExtendedUdpTable` (spec B-16) and the `update_state.json` seed's SHA-256 checked before and after (SC-028); the listing after and the comparison. "Every 100 ms" (remediation e2): one cmdlet pair costs about 190 ms in one pwsh, so the first record read only every 310 to 433 ms while stating 100; `startSampler` (`lane-common.mjs`) reads the owner-PID tables in one pwsh process on absolute deadlines 50 ms apart (spec B-16: eight cmdlet samplers read 449 and 462 ms under a lane case), warmed before the host or test exe is spawned, and the records state the bar (`periodMs` 100), the schedule (`scheduleMs`, `samplers`), the measured intervals (`measuredIntervalMs` min / median / mean / max) and `intervalsOverPeriod` (`records/remediate-e2.md`). Every session runs with `APPDATA` and `USERPROFILE` in a marked temporary directory (DS8, FR-148). No input event is synthesised anywhere (FR-088). |
| Record | `specs/krate-demo-phase5/evidence/records/lane-w5/` (`lane-w5-window.mjs:30-34`): `result.json` (pass / fail per SC), `binaries.json`, `control-rects.json` (the rect file and the uidesc lines it was checked against), `cases/*.log`, `sockets-tests-exe.json`, `vitest-host-window.log`, `sc022.json` (no-change and change pixel counts per control, crop SHA-256), `crops/*.png`, `sockets-host.json`, `session/` (session record, protocol log, host stderr), `listing-before.json`, `listing-after.json`, and `judgement.md`, the template the main loop fills with its yes / no per control after viewing the crops. |
| Pass | The script exits 0 with the last line `lane-w5-window: PASS (crops to judge in judgement.md)` (`lane-w5-window.mjs:674`): every SC-021 case and the window vitest file pass; SC-022's two no-change captures differ in 0 pixels and the change capture in > 0 pixels for each of the four controls; SC-025 (2) counts 0 non-protocol stdout bytes and 0 stderr bytes; SC-028 samples 0 non-loopback TCP connections and UDP endpoints for the host and the test exe, every sampled run (the host and each test exe case) has samples while the process was alive, no interval between consecutive samples above 100 ms and no failed table read, and the seed's epoch is within 60 s of the session start and its SHA-256 unchanged; SC-049's session user-preset folder is empty and a seeded preset's SHA-256 unchanged; SC-050's `setContentScaleFactor` counter stays 0; the listings compare `identical` and the session directory is gone (SC-027). SC-022 then also needs the main loop's yes for each control in `records/lane-w5/judgement.md`. |
| Status | pass, 2026-12-18 at `bae5a83d8`: `lane-w5-window: PASS (crops to judge in judgement.md)`; SC-028 host 245 samples, maximum interval 76 ms, 0 over 100 ms, 0 non-loopback rows; the five test-exe cases 11 to 42 samples, maximum intervals 63 to 65 ms; SC-022 change pixels 81 / 2596 / 6324 / 101, no-change 0, all four judged yes (`records/lane-w5/judgement.md`). The run before it failed SC-028 and the SC-022 session (spec B-16). |

## Lane T5: CPU (the realtime pacing bound)

| Field | Value |
|---|---|
| SC | SC-019 (`spec.md:975-980`; FR-022, FR-120, FR-134; DS7) |
| Why a lane | `KrateDemoHost_RealtimePacingBound` and `KrateDemoHostProfundum_RealtimePacingBound` assert wall-clock pacing bars: they need an idle machine with nothing else executing, not straight after a heavy job (root `CLAUDE.md`, timing-sensitive tests), and the Profundum case needs lane P5's bundle. The performance filter keeps both out of every gate. |
| What the runner does first | 1. Nothing else running (`busyMachine()` empty), the machine idle (not straight after a heavy job). 2. `C:/Program Files/CMake/bin/cmake.exe` and `pwsh` answer (`requireTool`; `pwsh` for the PD14 route). 3. The phase tree's cache holds both install lines OFF (`checkInstallsOff`). 4. `records/lane-p5/result.json` exists and names the current HEAD and the SHA-256 of the build-tree Profundum binary, else "run lane P5 first" (`lane-t5-cpu.mjs:10-13`). |
| Exact command | `node specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs` |
| What it runs | Spec "Lane T5" steps (1) to (3) (`spec.md:1189-1204`) and plan §10 row T5 (`plan.md:1497`), from the phase tree only, never anything in `build/windows-x64-release` (`lane-t5-cpu.mjs:9-29`): (1) `node tools/run-cpu-tests.js --check --no-long --bin build/krate-demo-probes/bin/Release --base 9ce9b9df6ef1d4247c0d0d6151a64906d8b8e98c krate_demo_host_tests`; on `STALE` or `NOT BUILT`, one capped build of `krate_demo_host_tests` alone in the phase tree (`-- -m:2 /nr:false`), then `--check` again, and a second failure ends the lane non-zero; (2) the fixture case: `node tools/run-cpu-tests.js --no-long --bin build/krate-demo-probes/bin/Release --base 9ce9b9df6ef1d4247c0d0d6151a64906d8b8e98c krate_demo_host_tests`, alone; on `SKIP krate_demo_host_tests (no timing case affected`, or whenever step (1)'s selection names the hidden Profundum case (FR-134 as amended by spec B-15: Catch2 selects a hidden case a required tag pattern matches, so the runner's `[performance]` alternative takes it; the 2026-12-17 run's selection was `["KrateDemoHost_RealtimePacingBound","KrateDemoHostProfundum_RealtimePacingBound"]`, `records/lane-t5/result.json` `runnerSelectsProfundum: true`), the Phase 3 PD14 route `pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe -InputFile <file holding KrateDemoHost_RealtimePacingBound>` (`specs/krate-demo-phase3/evidence/lanes.md:40`); (3) a 20 s settle, then `KrateDemoHostProfundum_RealtimePacingBound` through the same `pin-perf-cores.ps1` route with `KRATE_DEMO_PROFUNDUM_VST3=build/krate-demo-probes/VST3/Release/Profundum.vst3`. A case counts as run only when its route selected it and its `P5-01-RESULT {json}` line is in the output. The script's additions to these command lines, each with its reason, are listed in its header (`lane-t5-cpu.mjs:31-47`). |
| Record | `P5-01` in `specs/krate-demo/probes/results.md` (Question, Procedure, Environment, Records, Result, Answer; both cases' figures; an existing `P5-01` is replaced, never duplicated) and `specs/krate-demo-phase5/evidence/records/lane-t5/result.json`, plus `records/lane-t5/lane-t5-<step>.log` per command (`lane-t5-cpu.mjs:27-52`). Both are written whenever step (2) was reached, so a fail is recorded too. |
| Pass | The script exits 0 with the last line `LANE-T5 PASS: KrateDemoHost_RealtimePacingBound, KrateDemoHostProfundum_RealtimePacingBound` (`lane-t5-cpu.mjs:139`): both cases ran and each meets DS7's bars as ruled on 2026-12-17 (median lateness ≤ 1 ms, p99 ≤ 20 ms, maximum ≤ 50 ms, last-block lateness ≤ 50 ms, 0 blocks skipped; `spec.md:977-978`). A case that did not run is a fail, never a pass. A failed case waits until `busyMachine()` has been empty for 60 s and is re-run once, alone, before it is treated as a defect; a bar is never relaxed. |
| Status | pass, 2026-12-18 at `bae5a83d8` (after the FR-035 change to the audio loop): `LANE-T5 PASS: KrateDemoHost_RealtimePacingBound, KrateDemoHostProfundum_RealtimePacingBound` (`records/lane-t5/result.json`, P5-01 in `specs/krate-demo/probes/results.md`) |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-033 (`spec.md:1067-1070`; FR-138) |
| Why a lane | Only the user triggers CI (their account). CI runs only on the single roadmap-wide pull request into `main`, which the user opens; the main loop commits, nothing in this phase pushes or triggers a workflow (T080 writes the workflows, not pushed). |
| What the runner does first | The user opens the roadmap-wide pull request into `main`. |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` and `.github/workflows/ci.yml` |
| What it runs | `demo-ci.yml` job `orchestrator-windows` (`demo-ci.yml:49`: typecheck, lint, vitest, `contract tests` over the three globs `contracts/project`, `contracts/host-protocol`, `contracts/host-session` (:106-111), `host source rules` over `apps/krate-demo/host/tests/*.test.mjs` (:139-142), `fixture isolation` (:156-159), the no-ai and plugin-names checks with their self-tests); `demo-ci.yml` job `native-windows` (:212: configure `KRATE_PRESENTATION_API=ON` with installs OFF, build the native targets, `check-build-warnings.js`, the positive bundle control, the native tests through `ci-test-shard.js`, `host gate messages` and `host real` through `npm run test:host` (:340-360)); `ci.yml` job `build-windows` (`ci.yml:480`), with `presentation-windows` removed. |
| Record | The job log lines quoted in `specs/krate-demo-phase5/compliance.md` |
| Pass | See the PENDING-CI list below. |
| Status | pending: lane CI |

## Order and stop rule

- The main loop runs P5, then W5, then T5, one at a time and alone, then lane CI whenever the user opens the pull
  request. W5 and T5 refuse with "run lane P5 first" unless lane P5's record names the current HEAD (and, for W5, the
  same SHA-256 for all three binaries; for T5, for the Profundum binary), so a commit after P5 means P5 runs again
  first.
- A lane that ends with exit 2 on a precondition (busy machine, missing tool, locked desktop, FFmpeg missing, stale
  control rects, no lane P5 record for HEAD) is re-run once the precondition holds; it is not a failure of an SC.
- A lane that ends with exit 1 names the failed step or SC on its last line; the finding goes to the user before any
  threshold or the code under test is touched, and a bar is never relaxed.
- Lane T5 runs last of the three because a timing run must not follow a heavy job: the script itself waits for 60 s of
  idle after any build it makes (`lane-t5-cpu.mjs:45-46`).

## PENDING-CI list

The SCs below are proved only by the Windows CI run on the roadmap-wide pull request into `main`, which the user opens;
nothing in this phase triggers CI. Each row closes when its jobs are green in that run, and the job log lines are
quoted in `specs/krate-demo-phase5/compliance.md`.

| SC | Job(s) | Assertion that proves it |
|---|---|---|
| SC-033 | `demo-ci.yml` `native-windows`, `demo-ci.yml` `orchestrator-windows`, `ci.yml` `build-windows` | `native-windows` and `orchestrator-windows` green on the pull request (`orchestrator-windows`' steps run `fixture-isolation` and the FR-124 / FR-125 host source rules, `demo-ci.yml:139-159`); `ci.yml` holds no `presentation-windows` job and no fixture path filter, and its `build-windows` is green without `presentation-windows` (`spec.md:1067-1070`, plan §7.6 `plan.md:1398-1399`) |

Not pending on CI: the CI runs of SC-026's gate half (`native-windows` "host gate messages", `demo-ci.yml:340-346`),
SC-043 (`orchestrator-windows` "fixture isolation", :156-159) and the host and fixture gate cases (`native-windows`
"Run native tests", :313) repeat what the native and orchestrator lanes of this phase's gates already prove locally
(T082 steps 1, 2 and 4), so their compliance rows close on the local evidence and do not wait for CI.

## Not in this phase

No pluginval and no `tools/gen-screenshots.js` (no product plugin's source, uidesc, view or resource changes, plan §9
`plan.md:1474-1481`), no voice files, no authoring trial and no recording (`spec.md:1208-1209`, `plan.md:1500-1501`).
