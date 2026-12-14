# Compliance report: Krate Demo phase 1 (krate-demo-phase1)

**Overall status: AWAITING_MAIN_LOOP_LANES.** No item fails and none is partial. Open items: 27 pending-lane items (lanes L1 to L5 and the records close) and 2 pending-ci items (FR-002, SC-030). Every other item passed on verbatim evidence.

Caveat to read first: task T055 reported `blocked` (one red case in `check-records.test.mjs:138`, which still expected Q1's verdict to read `pending`). The later verification items in this report re-ran the node suites and read 388 tests, 388 pass, 0 fail, so that test appears fixed. T056's close list still carries it as an open defect, so the main loop re-checks it at records close.

## Compliance table

| ID | Verdict | Evidence |
|---|---|---|
| FR-001 | pass | `host-spike/CMakeLists.txt:16-20` defines `krate_demo_host_spike` from 15 sources and links only sdk_hosting, glue, nlohmann_json, ws2_32 and bcrypt. No plugin, KrateDSP or shared target and no `plugins/` or `dsp/` include in `src/`. `spike-isolation.mjs` printed `spike-isolation: clean` (exit 0, self-test 44 cases). SC-001 build log has no plugin or KrateDSP project. |
| FR-002 | pending-ci | Windows half verified: `git diff CMakeLists.txt` shows only 11 added lines at :1241-1250 (option OFF plus `if(... AND WIN32) add_subdirectory`). Local configure of base 35e99b85 vs head: PASS (`records/SC-030/local.md`). The macOS/Linux half is proven only by CI (see PENDING-CI). |
| FR-003 | pass | `krate_plugin_set_warnings(krate_demo_host_spike)`. `node tools/check-build-warnings.js F:/tmp/krate-demo-probes/build-spike-clean.log` printed `check-build-warnings: OK (no warnings ...)`, rc 0. The log is a clean rebuild made after the newest spike source. |
| FR-004 | pass | ODR table at `plan.md:1143-1167` covers every spike type. A grep of 71 `class/struct/enum/using` tokens under `apps/krate-demo/probes` found only comment words, template parameters and file-local aliases outside the table. `grep -rl "namespace KrateDemo"` over dsp, plugins, tools, tests and SDK public.sdk gives 0 files. |
| FR-005 | pass | `spike_options.cpp:56-57` flags are `--module --uid --mode --transport --log --stdout-guard --probe-version --title`. Parameter IDs, pitches and preset paths come as JSON-RPC params. A grep for Profundum, class ID and parameter literals over `host-spike/src` found nothing. |
| FR-006 | pass | ipc-probe entries name class ID `94C64960F7E844BEB439A0F395AF84C9` and plugin version `1.1.2.1` with their source (results.md:377, :390, :404). `env.json` of P1-20, P1-21 and P1-22 printed. check-records rule-2 errors name only lane entries that have not run (P1-05, 13, 14, 15, 17, 18, 19, 23), each reading "is pending". |
| FR-007 | pass | One JSON-RPC path, 26 methods (`rpc_methods.cpp:657-1180`), no step interpreter in the spike. P1-07 `p1-32-schedule`: 26/26 `scheduledSample == appliedSample`, 0 live calls. |
| FR-008 | pending-lane | Code in place (`clock_sync`, `analysis/clock.mjs` calibrate, 50 exchanges at lane start in L2, L3, L4). The recorded offset and bound exist only after lanes L2, L3 and L4 run. |
| FR-009 | pass | `build/krate-demo-probes/CMakeCache.txt:1122 VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=ON`; `grep` of `build/windows-x64-release/CMakeCache.txt` finds nothing. Build used `-m:2 /nr:false` in the probe tree only. |
| FR-010 | pass | `plugin_session.cpp:122 Module::create(utf8Path)`; `rpc_methods.cpp:666-669` refuses a path different from `--module`. No folder scan. All step files except `rects-profundum.json` (data) name the build-tree bundle. |
| FR-011 | pass | `module_path_guard.cpp:130-155` roots, GetFullPathNameW, GetFinalPathNameByHandleW, CompareStringOrdinal. `results.md:33`: 7/7 SC-005 cases (3 roots, upper-case, forward slashes, `..`, junction) exit 3 with 0 `module_create` lines. |
| FR-012 | pass | `launch-env.mjs:55-71` fresh marked probe APPDATA; `spike_app.cpp:148-154` refuses otherwise (exit 6); root deleted at exit. P1-01..P1-12 records read "probe root removed by the spike". |
| FR-013 | pending-lane | Listing and process code in place; headless records hold identical before/after listings. The window runs (lanes L1 to L4) have not run. |
| FR-014 | pass | `no-input-injection.mjs`: `no-input-injection: 0 hit(s)`, exit 0; `--self-test` 20/20. Only cross-thread post is `WM_APP + 1`. Capture is PrintWindow. |
| FR-015 | pass | Six-step stop sequence logged with threads (`rpc_methods.cpp:540`, `process_loop.cpp:512-539`, `:1090`). `makeSpikeKiller` records every kill with `wavMayBeTruncated`; a truncated WAV is never a result. `node --test --test-name-pattern "makeSpikeKiller" ...` : pass 1, fail 0. |
| FR-020 | pass | `plugin_session.cpp:191-232` setComponentHandler, state transfer, activateBus, setupProcessing (kRealtime, kSample32, 48 kHz/256), setActive, setProcessing. `results.md:31`: all `tresult 0` on thread ui except `setProcessing(true) = 0x80004001` kNotImplemented, recorded. |
| FR-021 | pass | Every line stamped with thread (`ui`, `ipc`, `audio`); handler and IMessage lines logged (`logging_component_handler.cpp:98-134`, `spike_plug_provider.cpp:38-56`). |
| FR-022 | pending-lane | Pacing code and functional record in place (11257 blocks, 2881792 frames = 11257 x 256). Lateness figures come only from lane L5 (`results.md:38/41/43` read `pending: L5`). |
| FR-023 | pass | `process_loop.cpp:67-68, :664-671`. `results.md:45-46`: block 0 state 9730, projectTimeSamples 0; block 11256 projectTimeSamples 2881536, projectTimeMusic 120.064. |
| FR-024 | pass | `wav_writer.cpp:9-24` format tag 3, 32 bit; `results.md:44,:47`: 48000 Hz, 2 ch, frames = blocks x 256, `wav_closed graceful`. |
| FR-025 | pending-lane | P1-09 routes 1-3 documented and cited (`results.md:148-204`, no rule-7 error). Its Answer is `pending`: the OBS audio assessment is FR-050 item 2 in lane L2. |
| FR-030 | pass | `rpc_methods.cpp:764-825` set_parameter; `results.md:59-64`: 6 sets in both orders, all on ui, applied blocks 1/2/5/6/9/10, 0 handler lines. |
| FR-031 | pending-lane | Checks 1, 2 and 6 recorded: MacroWeight 3.06 dB pass, MorphPosition 2.45 dB pass, **VoiceMode 47.41 dB FAIL** (pre >= 300 dB), recorded as fail. Checks 3, 4 and 5 (image pairs, CParamDisplay crop, gesture) need lane L1. |
| FR-032 | pass | `rpc_methods.cpp:828-833`; `results.md:60`: 100=0.75, 1=1, 105=0.6; readback within 1e-6. |
| FR-033 | pass | Job `p1-06-ramp` (`results.md:108-117`): withinBlock id 105 blocks [375] offsets 0/64/128/192; perBlock id 100 blocks [383..386]; handler lines 0. The host-gesture question is answered at `results.md:117`. |
| FR-034 | pending-lane | Non-injecting capture (PrintWindow) and `analysis/rect.mjs` rects match `editor.uidesc`. No image exists until lane L1. |
| FR-035 | pending-lane | Frame detector, threshold calibration and rect mapping in place and tested. No recording exists: P1-05 reads `pending: L2`. |
| FR-036 | pass | `results.md:128-130`: tail 64870; onsets 96048/232966/369788 (lag 48/96/48); spacing 88870 = tail + 24000. Note: release level about -18.2 to -18.8 dBFS 1.35 s after note off, so the sound has not died away by `getTailSamples()` (in `result.json`, not quoted in `results.md`). |
| FR-037 | pass | `results.md:142-145`: onsets 48/48, 136966/136966, 273788/273788; null over 903168 samples `>= 300` dB on both channels; `d4Repeatable true`. |
| FR-038 | pass | Retired in review (`spec.md:599-602`, `:1304`); nothing to implement. |
| FR-040 | pending-lane | Headless part recorded (`results.md:248-251`, restartComponent flags 4 on ui). Whether the CSegmentButton shows the selection needs lane L1. |
| FR-041 | pending-lane | Headless parts met: loadPreset results `[true,true,false]`, state calls checked against `vstpresetfile.cpp:122-155`, live equals fresh readback for all 3. Whether the editor shows them needs lane L1. |
| FR-042 | pass | `results.md:232-238`: set_state bytes equal initial, null 58.64 dB; preset null 31.07 dB; recreate bytes equal, null `>= 300` dB. Times recorded. |
| FR-043 | pass | Three transfer places logged and recorded (`plugin_session.cpp:320, :440, :523-524`); named in `results.md` P1-10/P1-11 and `hosting.md` R6. |
| FR-044 | pending-lane | `content_scale` and `ui_state.json` snapshot code in place. P1-13 is entirely `pending: L1`. |
| FR-045 | pending-lane | `steps/l1-dedicated-opening.json` ready. P1-23 is `pending: L1`. |
| FR-046 | pending-lane | `seedUpdateState` matches `update_checker.cpp:265-266`. Seeded-run SHA evidence comes from lanes L1 to L4. |
| FR-047 | pending-lane | Content-scale notification recorded and not forwarded (`spike_window_controller.cpp:156-158`). Per-capture scale and size records come from lane L1. |
| FR-050 | pending-lane | `obs-probe.mjs` implemented over `obs-client.mjs`; OBS not installed. P1-14 is `pending: L2`. |
| FR-051 | pending-lane | GetStats and ffprobe counting in place. P1-14 is `pending: L2`. |
| FR-052 | pending-lane | `ffmpeg-probe.mjs` gdigrab capture implemented; FFmpeg not installed. P1-15 is `pending: L3`. |
| FR-053 | pass | `results.md:277-336` P1-16 names Windows Graphics Capture `CreateForWindow`, its needs, PrintWindow and Desktop Duplication, with 16 cited pages; "Phase 1 notes this candidate and does not build it". |
| FR-054 | pending-lane | Budget arithmetic in `lane-l2-obs-capture.js:428-435`. P1-17 is `pending: L2`. |
| FR-055 | pending-lane | Menu/tooltip prompt in `lane-l2-obs-capture.js:736-741`. P1-18 is `pending: L2`. |
| FR-056 | pending-lane | `lane-l4-unattended.js` (two runs, locked after 15 s); `--dry-run` exit 0. P1-19 is `pending: L4`. |
| FR-060 | pending-lane | Functional record (`results.md:367-370`): 8 series x 10000, sent 10000, answered 10000, lost/late/duplicated/malformed 0. Round-trip times are lane L5 only. Caveat: `ipc-probe.mjs` mtime (21:17) is later than the P1-20 record (21:07), so that record came from an earlier script revision. |
| FR-061 | pending-lane | Headless record (`results.md:381`): stray bytes 0, subsystem 2 `windows-gui`. The window-mode session is lane L1 session C. |
| FR-062 | pass | Case 1: request with probe 2 got -32001 `probe version mismatch` {expected 1, got 2}, spike kept running. Case 2 (spike `--probe-version 2`): client rejected the ready line (`probe-driver.mjs:102-106`), stray bytes 0. |
| FR-063 | pass | `results.md:394-398`: hang detected by 2000 ms call timeout then killed; crash detected as channel closed, exit 3235774465 = 0xC0DE0001, logs kept; client pid 62660 alive; no new crash dumps. |
| FR-064 | pending-lane | echo on ipc and echo_ui on ui confirmed in the functional record. The transport and hop figures need lane L5. |
| FR-070 | pending-lane | `results.md` holds P1-01 to P1-25 with the six fields. `check-records.mjs` exits 1 with 112 errors (55 rule 1, 48 rule 2), all `pending: L1..L5` items. |
| FR-071 | pending-lane | `hosting.md` table, R1-R27 and Q1 present. Q2, Q3, Q5, Q12, Q15 read `pending`; Option A window-management and headless cells read `pending: L1/L4`. |
| FR-072 | pass | `check-records.mjs` implements rules 1-9; `--self-test` printed `check-records self-test: 32/32 ok`; exits 1 on current records as designed. |
| FR-073 | pass | `analysis/` modules each have a test; `node --test "apps/krate-demo/probes/**/*.test.mjs" specs/krate-demo-phase1/evidence/lane-common.test.js` -> tests 388, pass 388, fail 0. Imports are `node:` and relative only. |
| FR-074 | pass | `evidence/lanes.md` has L0 to L5 and CI sections; all six lane scripts exit 0 with `--dry-run`. |
| FR-080 | pass | `git status --porcelain --untracked-files=all -- plugins dsp tests extern` prints nothing. |
| FR-081 | pass | No `package.json`, `package-lock.json`, `tsconfig.json` or `node_modules` under `apps/krate-demo`; imports are `node:` only. |
| FR-082 | pass | `no-ai-no-network.mjs`: `0 hit(s)`, exit 0; self-test 26 cases, 0 failed. Socket binds 127.0.0.1 only. |
| FR-083 | pending-lane | Q1 is `open for the user` (P1-24 reads `has` for REAPER and Carla). Q2, Q3, Q5, Q12 and Q15 verdicts are pending on lanes L1 to L5. |
| FR-084 | pass | `hosting.md:17,:30` REAPER and Carla columns with an in-process row (both `has`, URLs and versions). P1-24 complete; no rule-4/5 errors. |
| SC-001 | pass | `check-build-warnings` on the clean-first log: OK, exit 0; log SHA-256 `ac9f3f27...c5f8` matches `records/SC-001/build.md`; each of 15 TUs compiled once; no plugin/KrateDSP/shared project in the log; `VSTWORK_BUILD_KRATE_DEMO_PROBES` absent from the user's cache. |
| SC-002 | pass | `no-input-injection: 0 hit(s)`; self-test 20/20; checks suite tests 261, pass 261, fail 0, with a caught case per FR-014 name. |
| SC-003 | pass | `node --test "apps/krate-demo/probes/analysis/*.test.mjs"`: tests 70, pass 70, fail 0, with every known-answer case present. |
| SC-004 | pending-lane | Self-test 32/32 and a fixture for every listed failure. Real records exit 1 with 112 errors (rule 1 55, rule 2 48, rule 3 2, rule 6 5, rule 9 2), all lane-pending. Closes at records close. |
| SC-005 | pass | All 7 bars pass, each `exit 3; 0 module_create line(s)`, stubs under the job's TEMP; listings `identical`. |
| SC-006 | pass | `git diff --name-only 35e99b85` lists only `.claude/workflows/krate-demo-phase.js` and `CMakeLists.txt`; no changes under plugins, dsp, tests, extern; no package or tsconfig files. |
| SC-007 | pass | `spike-isolation: clean` (self-test 44 cases); `no-ai-no-network: 0 hit(s)` (self-test 26). |
| SC-031 | pass | `node --test "apps/krate-demo/probes/driver/*.test.mjs"`: tests 32, pass 32, fail 0, covering the listed cases. |
| SC-010 | pass | P1-01, 02, 03, 07, 08 bars recomputed: readback within 1e-6; onset lags 48/96/48 samples; spacing 88870 >= 88870; WAV 2881792 frames = 11257 x 256; render pairs macro 3.06 dB pass, morph 2.45 dB pass, voice 47.41 dB fail (a recorded verdict, not an SC failure). |
| SC-012 | pass | Onsets equal in both runs; null recomputed over 903168 samples: ch0 `>= 300`, ch1 `>= 300` (bar 60 dB). |
| SC-013 | pass | `results.md:136-142` quotes the six stop steps of run 1; matches `result.json` `analysis.stopSteps`. |
| SC-014 | pass | P1-10 bars pass (`[true,true,false]`, live equals fresh for all 3); P1-11 set_state 58.64 dB, preset 31.07 dB, recreate `>= 300` dB; P1-12 set/get/fresh readback 2/2. |
| SC-015 | pass | P1-20 functional: all 8 series sent 10000, answered 10000, lost 0, dup 0, malformed 0. P1-21 headless: stray bytes 0, subsystem `windows-gui`; version cases 1 and 2 behave as FR-062. Times belong to SC-029. |
| SC-016 | pass | Hang: call timeout 2000 ms, killed. Crash: channel closed, exit 0xC0DE0001. Client pid 62660 alive; no new dumps in `f:/tmp/crashdumps` or LocalAppData CrashDumps. |
| SC-017 | pass | All 22 headless record directories: 6 roots listed, outcome `identical`, probe roots removed. |
| SC-032 | pass | Raw log recomputed: `applied 26 mismatch 0 first 96000 last 1920000`; `live between 0`; exactly one `upload_schedule` answer. Nit: `results.md:131` summarises the log lines rather than quoting them. |
| SC-020 | pending-lane | Lane L1. Checks 1, 2 and 6 done; checks 3-5 and `l1.md` not yet written. |
| SC-011 | pending-lane | Lane L1. Check 2 for MacroWeight done (post 3.06 dB, pass); checks 3 and 4 pending. |
| SC-021 | pending-lane | Lane L1 (UI part of P1-12, P1-13, P1-23, window count of P1-21). |
| SC-033 | pending-lane | Lanes L1 and L2; no capture taken yet. |
| SC-034 | pending-lane | Lanes L1 to L4 (P1-23 in L1 and seed hashes). Driver seed tests pass (32/32). |
| SC-022 | pending-lane | Lane L2 (P1-05, 14, 17, 18); OBS not installed. |
| SC-023 | pending-lane | Lane L3 (P1-15); FFmpeg not installed. |
| SC-024 | pending-lane | Lane L4 (P1-19). |
| SC-025 | pass | Bundle present: `Profundum.vst3` 5228544 bytes, mtime 2026-12-13 13:42:54, recorded in P1-01 `env.json`; L0 not needed. The optional "not needed" record is unwritten (close list item 1). |
| SC-029 | pending-lane | Lane L5, run alone; `records/L5` does not exist. P1-02 and P1-20 read `pending: L5`. |
| SC-026 | pending-lane | `hosting.md` exists with R1-R27 and Q1 `open for the user`; Q2, Q3, Q5, Q12, Q15 pending; R10 and R14 cite no entry. Closes at records close. |
| SC-027 | pending-lane | P1-09 and P1-16 have no rule-7 error; P1-09 Answer pending on lane L2 item 2. |
| SC-028 | pass | P1-24 (REAPER v7.86, Carla v2.5.10) and P1-25 (VST3 SDK 3.8.1 at `vsttypes.h:27`, `LICENSE.txt:1` MIT; JUCE, Carla, Tracktion, Pedalboard, DawDreamer with licences). External URLs not re-fetched. |
| SC-030 | pending-ci | Local half passes: no `krate_demo_host_spike.vcxproj`, cache `...PROBES:BOOL=OFF`, name lists 745 vs 746 differing only by that entry. CI half pending. |
| CC-coordinates | pass | No x/y field in any protocol method; `window_info` returns no screen position; the only rect data (`rects-profundum.json`) is never sent to the spike. |
| CC-no-ai | pass | `no-ai-no-network: 0 hit(s)`; no package files; every endpoint loopback. One known outbound call: Profundum's own update check in the single unseeded L1 opening. |
| CC-validate | pass | No engine or demo file in this phase; the probe analogue `validateSteps` runs before any replay (`probe-driver.mjs:412-413, :592-593`). |
| CC-param-path | pass | No plugin, parameter or process() change; sound changes use only `IParameterChanges` and `setParamNormalized`. |
| CC-threads | pass | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline`; controller methods are `On::Ui`; the audio thread only pushes to lock-free queues. |
| CC-generic | pass | No plugin name or ID literal in spike or driver sources; plugin values only in step files, tests and `spike-isolation.mjs`. |
| CC-contracts | pass | No versioned contract added; probe version checked at both ends; all 15 step files carry `"probe": 1`; node suite 388/388. |
| CC-state | pass | No plugin changed; `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left`; `lint-plugin-editor-baseline: OK - 9 plugins ...`. |
| CC-real-setup | pass | Plugin loaded by explicit build-tree path; the three system VST3 roots refused; tests use temp-dir environments only. |
| CC-warnings | pass | C++ log OK, rc 0, full build, no source newer than the log; no TypeScript tooling exists this phase; spike is Windows-only. |
| CC-lints | pass | `lint-serial-test-runs`, `lint-test-scope`, `lint-tidy-scope`, `lint-float-bit-goldens`, `lint-odr` each exit 0. These lints do not reach `apps/`; spike ODR rests on `namespace KrateDemo` and the plan's manual search. |
| CC-tidy | pass | clang-tidy not run on the 15 spike TUs. Exemption by spec DS3 (`spec.md:174-178`), confirmed by the user at plan review (`spec.md:1358-1360`); the roadmap's general CC says otherwise, and a ruling overrides it. The main loop may want to see this exemption. |
| CC-lanes | pass | `lanes.md` has L0 to L5 and CI, each with script, user first step and record; all six scripts exist. Open item: `lanes.md:203-206` records the stale `check-records.test.mjs:138` case, since appearing fixed (388/388). |

## Lanes for the main loop

Each lane's entry is in `specs/krate-demo-phase1/evidence/lanes.md`. Ask the user before each. None has run.

| Lane | Entry | The user does first | Record it writes | Items it closes |
|---|---|---|---|---|
| L0 | lanes.md:22-39 | Nothing needed: the bundle is present. Running writes only the "not needed" record. | `evidence/records/l0-profundum-bundle.md` | SC-025 optional record |
| L1 | lanes.md:41-59, `lane-l1-window-roundtrip.js` | Unload Profundum from every host; sit at the machine and answer prompts (editor open, R2 capture question). | `evidence/records/l1.md`; P1-04, 06, 10, 12, 13, 21, 23 UI parts | FR-031, 034, 040, 041, 044, 045, 046, 047, 061; SC-011, 020, 021, 033, 034 |
| L3 | lanes.md:79-93, `lane-l3-ffmpeg-capture.js` | Install FFmpeg n9.1 or newer on PATH or set `KRATE_DEMO_FFMPEG`. | `evidence/records/l3.md`; P1-15 | FR-052; SC-023 |
| L2 | lanes.md:61-77, `lane-l2-obs-capture.js` | Install OBS and FFmpeg, enable the websocket on 4455, set `KRATE_DEMO_OBS_PASSWORD`; answer the six-frame and menu prompts. | `evidence/records/l2.md`; P1-05, 14, 17, 18 | FR-008, 025, 035, 050, 051, 054, 055; SC-022, 027 |
| L4 | lanes.md:95-108, `lane-l4-unattended.js` | OBS running as for L2; lock the workstation (Win+L) when prompted before run 2. | `evidence/records/l4.md`; P1-19 | FR-056; SC-024 |
| L5 | lanes.md:110-127, `lane-l5-timing.js` | Idle machine, nothing else running. | `evidence/records/l5.md`; `records/L5/` (P1-02 lateness, P1-20 times) | FR-022, 060, 064; SC-029 |
| Records close | lanes.md:142-157 | Nothing. | Fills `results.md` and `hosting.md` (including Q2, Q3, Q5, Q12, Q15, R10, R14) and re-runs `check-records.mjs` to exit 0 | FR-070, 071, 083; SC-004, 026 |

Before records close, re-check `node --test` over the probes and `check-records.test.mjs:138` (the T055 defect). Re-run the T054 build checks if any lane edits a spike source. After the lanes ran, the main loop runs `{phase: 1, stage: "verify"}`.

## PENDING-CI list

The user pushes; nothing here pushed.

| Item | CI job and assertion |
|---|---|
| FR-002, SC-030 | `ci.yml` jobs `build-windows` (:468), `build-macos` (:813), `build-linux` (:1340) conclude green. Their "Configure CMake" (:545, :858, :1394) and "Build All Targets" (:553, :867, :1405) logs contain no `krate_demo_host_spike` line. The "Compiler warning check" steps (:618, :926, :1456) pass. |

## Implementation notes (deviations reported by task agents)

- T001: `bcrypt` linked (CNG SHA-256); `shcore`, `usediids.cpp` and `/ENTRY` not needed.
- T002 and T010 to T016: additive header members beyond the T002 list. `PathVerdict::lexical`, `IComponentHandler2`, `ModuleLoadError`, `LoadResult recreate()`, `deactivate()`/`markDeactivated()`, `freshReadback` overload, `ProcessLoop::setController`.
- T012: TCP_NODELAY set on the accepted socket so FR-060 measures the transport, not Nagle.
- T013: `recreate()` keeps the module loaded and re-creates only the instance.
- T014: `requestNoteOffsAndStop` performs FR-015 step 4 (`setProcessing(false)`, `setActive(false)`).
- T015: `onClose` does not call `IPlatform::quit`; every editorhost `kill` became a recorded result. Fallback if PrintWindow is black: plan R2 (Windows Graphics Capture).
- T016: absolute ns timestamps are decimal strings; `note` returns `appliedSample: null`.
- T020: the `step at 137` test uses a 16 x 16 step, not 8 x 8, because an 8 x 8 step cannot clear FR-035's 3 x p99 threshold. `tasks.md` still says 8 x 8.
- T024: each FR-013 reading costs about 12 s (tasklist, 9 plugins), not about one second; `ProgramData\Krate Audio` holds 681 files.
- T028: default repo root is four levels up; `pending` counts as unfilled; extra fixtures added.
- T031: `Amp Attack` is set after `process_start`; p1-07 has variants `run1` and `run2`; its final wait is a fixed 12 s because the driver cannot take two refs.
- T032: the change series starts at 1 so it has 20 real changes; `l2-l3-change-series.json` writes `P1-05/change-series.wav`, shared by L2, L3 and L4.
- T037 and T038: both REAPER and Carla rows 12 read `has`, so Q1 is `open for the user`; the "has" judgement depends on counting plugin-cooperating reach.
- T042: the second FR-062 case is indirect evidence (client timed out waiting for ready); a reply-level proof needs a `probe-driver.mjs` change.
- T046: `launchSpike` always makes its own launch env, so L1 uses a local `startSpike`; the cleaner fix is a `launch` option in `probe-driver.mjs`.
- T048: L3 moves the step file's WAV from the P1-05 location to `F:/tmp/krate-demo-probes/P1-15/`.
- T050: L5 computes the P1-02 figures itself because the spike marks block lateness provisional; it fails if the word "provisional" appears under `records/L5`. If T042's timing mode writes that word, the lane fails.
- T051: two harness defects fixed (CommonProgramW6432 not redirected; a missing SC-032 WAV directory), records over 1 MB moved to `F:/tmp`, and P1-01 and P1-22 times marked provisional. P1-06's headless facts are in `records/P1-06/headless.md`.
- T052: the new worktree needed its submodules filled from local checkouts (no network); head configure took 567 s against 298 s for base, not investigated.
- T053: P1-25 cites `vsttypes.h` lines corrected to :27 (define) and :30-32; `P1-25/entry.md` still has the old numbers. Inline `pending: L<n>` markers in some cells are invisible to `check-records` and are found by `grep`.
- T055: reported `blocked` on the stale `check-records.test.mjs:138` case, since appearing fixed (see header).
- T056: T056 left lanes.md `Script status` for the CI and records-close sections for the main loop.

## Remaining steps for the human loop

1. Review the spec, plan, tasks and this report, including the CC-tidy exemption and the Q1 "open for the user" ruling that needs a decision.
2. Run the lanes above: L0 record, L1, then L3, L2, L4, L5 alone, then records close.
3. Re-run `node apps/krate-demo/probes/checks/check-records.mjs` to exit 0 and the full node suite green.
4. Commit (nothing is committed yet; `CMakeLists.txt` is modified and `apps/krate-demo/`, `specs/krate-demo/`, `specs/krate-demo-phase1/` are untracked).
5. Push, so that CI proves FR-002 and SC-030, then run `{phase: 1, stage: "verify"}`.
