# Compliance report: Krate Demo phase 1 (krate-demo-phase1)

**Overall status: AWAITING_MAIN_LOOP_LANES.** No item fails and none is partial. Open items: 5 pending-lane items (FR-006, FR-044, FR-046, SC-021, SC-034), all closed by a re-run of lane L1; SC-022 is closed by the user ruling of 2026-12-15 (no further OBS run), and 2 pending-ci items (FR-002, SC-030). Every other item passed on the evidence quoted below. Nothing was pushed.

## Compliance table

Verdicts: pass, pending-lane, pending-ci. Evidence is condensed from the verifying agents' output; figures and command output are quoted as observed.

### Functional requirements

| ID | Verdict | Evidence |
|----|---------|----------|
| FR-001 | pass | `host-spike/CMakeLists.txt` defines `krate_demo_host_spike` (15 src/*.cpp) linking only `krate_demo_spike_sdk_glue` + sdk_hosting, nlohmann_json, ws2_32, bcrypt; no add_dependencies, no POST_BUILD, no plugin/KrateDSP target. Every TU opens `namespace KrateDemo::Probe`. `spike-isolation.mjs` -> `spike-isolation: clean` rc=0, self-test `44 cases passed`. |
| FR-002 | pending-ci | Windows half: `git diff 5aae84ac HEAD --stat -- CMakeLists.txt plugins dsp tests extern` -> only `CMakeLists.txt | 11 +++` (CMakeLists.txt:1244-1253, option OFF, `if(VSTWORK_BUILD_KRATE_DEMO_PROBES AND WIN32)`); build/windows-x64-release cache has no ON entry; comparison in records/SC-030/. macOS/Linux half: CI only (see PENDING-CI). |
| FR-003 | pass | `node tools/check-build-warnings.js F:/tmp/krate-demo-probes/build-spike-clean.log` -> `check-build-warnings: OK (no warnings ...)` rc=0; log ends with the exe link; spike sources unchanged since 22774d40. |
| FR-004 | pass | plan.md:1143-1167 section 11 ODR table covers every class/struct name in host-spike/src (46 names); ScheduleEntry renamed TimedEntry. |
| FR-005 | pass | spike_options.cpp:56-57 kFlags only module/uid/mode/transport/log/stdout-guard/probe-version/title; IDs, pitches, presets arrive as JSON-RPC params. grep for plugin names/IDs -> one comment hit (plugin_session.cpp:249). |
| FR-006 | pending-lane | L1 entries still lack FR-006 fields: P1-13 (results.md:378) and P1-23 (:712) say "not recorded by lane L1"; L1 parts at :92, :178, :299, :352, :675 have no module size, mtime, Windows build or node. Tightened check-records prints "check-records: 6 error(s)" (rule 2 on P1-13 and P1-23: module, Windows build, tools). Lane script writes `records/l1-env.json` (envRecord test: pass 1, fail 0); `l1-env.json` does not exist yet. Pending: lanes.md:60-74, L1 re-run, then rewrite the P1-04/06/10/12/13/21/23 Environment fields from it; rule 2 must reach 0 errors. |
| FR-007 | pass | rpc_methods.cpp:657-1180 registers 26 methods; spike reads no step file; probe-driver.mjs:257-294 validateSteps, :450 one upload_schedule per schedule. P1-07 p1-32-schedule: 26 applied, scheduledSample === appliedSample for all 26 (results.md:211). |
| FR-008 | pass | thread_log.cpp:70-73 steady_clock ns; analysis/clock.mjs calibrate = s-(t0+t1)/2 of min-RTT exchange. P1-05/P1-17: 50 exchanges, offset -5300 ns, min RTT 41800 ns, bound 20900 ns. |
| FR-009 | pass | build/krate-demo-probes/CMakeCache.txt:1122 `VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=ON`; no hit in build/windows-x64-release cache. |
| FR-010 | pass | plugin_session.cpp:243 `Module::create(utf8Path, error)`; rpc_methods.cpp:667-669 refuses a different modulePath; no folder scan. |
| FR-011 | pass | module_path_guard.cpp:130-155 three system roots; spike_app.cpp:163-182 exits PathRefused. results.md:33: 7 of 7 SC-005 cases exit 3 with 0 module_create lines. |
| FR-012 | pass | launch-env.mjs:56-71 private marked APPDATA; spike_app.cpp:154-160 / :365 guard and remove_all; "probe root removed by the spike" in the records. |
| FR-013 | pass | launch-env.mjs:146-158 six roots, :219-232 `tasklist /m`; outcome "identical" in l1.md:5, l2.md:18, l3.md:7, l3-ddagrab.md:7, l3-ddagrab-crop.md:7, l4.md:6, l5.md:6 and every headless listings pair. |
| FR-014 | pass | `no-input-injection.mjs` -> `no-input-injection: 0 hit(s)` rc=0; `--self-test` -> `20/20 ok`. Exemption (2026-12-15 ruling) is exactly {window-rect.mjs, node-user32-ffi}. Nit: window-rect.mjs:24 also P/Invokes SetThreadDpiAwarenessContext, not in the ruling's list of six read-only calls (not an input API). |
| FR-015 | pass | rpc_methods.cpp:569-625 six stop steps logged; probe-driver.mjs:483-490 kills recorded with wavMayBeTruncated:true; results.md:204-210 quotes the six steps in order. |
| FR-020 | pass | plugin_session.cpp:312-345 handler, getState->setComponentState, bus activation, setupProcessing; results.md:31: each tresult 0 on ui except setProcessing(true) = 0x80004001 kNotImplemented, recorded. |
| FR-021 | pass | threads named ui/ipc/audio; LoggingConnectionProxy logs every IMessage; P1-03: 6 controller calls, 0 off the ui thread (results.md:73). |
| FR-022 | pass | process_loop.cpp:592-607 absolute block schedule. L5 P1-02: latenessMedianNs 369767, latenessP99Ns 7974034, latenessMaxNs 18759367, lateBlocks 169, wavFramesEqualsBlocksTimes256 true; idle confirmation 2026-12-13T22:04:28.314Z. Nit: spike stamps every block line `provisional: true` (thread_log.cpp:155), not lane-aware; L5 figures come from the lane's own computation. |
| FR-023 | pass | results.md:54-55: block 0 state 9730, projectTimeSamples 0; block 11256 projectTimeSamples 2881536 (=11256x256), projectTimeMusic 120.064, 48000 Hz, 120 BPM, 4/4. |
| FR-024 | pass | wav_writer.cpp:24-26 format tag 3, 32 bit; results.md:53: WAV 2881792 frames = 11257 x 256, 48000 Hz, 2 ch, wav_closed graceful. |
| FR-025 | pass | results.md:238-278 P1-09 three routes with dated Microsoft Learn / VB-Audio / OBS citations; Answer :279-284 filled; check-records rule 7 no error. |
| FR-030 | pass | rpc_methods.cpp:764-825 set_parameter both orders; results.md:68-73 P1-03: six sets, sample offset 0, applied blocks 1/2/5/6/9/10, handler lines 0, output parameter changes 0. |
| FR-031 | pass | results.md:117-125 six checks x four controls, each cell pass or "not applicable: <reason>". l1-window.json imagePairs: VoiceMode 0/2597, MacroWeight 0/104, slider 0/6324, read-out 0/101, all pass; check4 paramString "60%", userAnswer "y". VoiceMode check 2 re-run per the schedule rule: `p1-04-check2-voice.json` entries 8/7, preNullDb ">= 300", postNullDb 1.4355337043844674, verdict pass. Earlier 47.41 dB failure explained at results.md:135 from profundum_engine.h:783-785 and :843-850. |
| FR-032 | pass | results.md:69-70: 100 = 0.75, 1 = 1, 105 = 0.6; fresh readback 105 0.6000000238418579 within 1e-6; VoiceMode exactly 1 and 0. |
| FR-033 | pass | results.md:183-186 P1-06: ramp 105 four points in block 375 at offsets 0/64/128/192, 100 one point per block 383-386, scheduled === applied, 0 handler calls; cap 5 points per param per block. |
| FR-034 | pass | client_capture.cpp:178 `PrintWindow(window, memDc, PW_CLIENTONLY | PW_RENDERFULLCONTENT)`; rect arithmetic in l1-window.json; rects used by analysis only. |
| FR-035 | pass | results.md:146-158 P1-05: 20 scheduled changes, scheduledEqualsApplied true; threshold 1341; delay count 19/20, median -2.05 ms, max 1131.43 ms; budget 138.42 ms. Changes 1-10 overlapped the FR-055 interaction (contains missed change 6 and the 1131 ms outlier). See SC-022 for the re-run. |
| FR-036 | pass | tail 64870, onsets 96048/232966/369788, rise ~90 dB, spacing 88870 = tail + 24000 (results.md:201). Nit: results.md does not quote release figures (-18.2 to -18.8 dBFS at getTailSamples() after note off), an unremarked finding about Profundum's tail. |
| FR-037 | pass | results.md:222-225 P1-08: onsets 48/48, 136966/136966, 273788/273788 equal; null over 903168 samples ">= 300" dB; d4Repeatable true. |
| FR-038 | pass | Retired in review (spec.md:605-608); nothing to implement; no abort probe exists. |
| FR-040 | pass | results.md:353-363 P1-12: 1001 = 1 then 0, restartComponent flags 4 on ui, MorphEditTarget rect 2596 px on set, 2596 back; edittarget-a equals the pre-set frame SHA. |
| FR-041 | pass | results.md:300-316 P1-10: loadPreset [true, true, false]; live equals fresh readback 3/3; rect diffs VoiceMode 2597, MacroWeight 104, slider 6248, read-out 101 after Bedrock. |
| FR-042 | pass | results.md:330-337 P1-11: set_state bytes equal, null 58.64 dB; preset null 31.07 dB; recreate null >= 300 dB; times marked provisional. |
| FR-043 | pass | results.md:335 lists state transfers after initialize (626 bytes), after IComponent::setState, inside PresetFile::loadPreset, after recreated initialize, all tresult 0 on ui; hosting.md R6. |
| FR-044 | pending-lane | Met: IPlugViewContentScaleSupport offered; setContentScaleFactor(1.0) tresult 0 at 766x479 -> 766x479, (2.0) tresult 0 at 766x479 -> 1532x958; redirected ui_state.json absent at three readings; real one absent before and after, unchanged true. Starting zoom step stated (results.md:382) but derived, not a recorded field; `P1-13/l1-ui.json` has no startingZoomStep or windowBeforeScale key (checked: false, false). Lane script now writes both (startingZoomStep(), window_info step). Pending: lanes.md:60-74, L1 re-run. |
| FR-045 | pass | results.md:709-721 P1-23: update_state.json absent before, 66 bytes after (SHA b0eb432f...), written by update_checker.cpp:178-195 only after a fetch answered; banner answer n. |
| FR-046 | pending-lane | Seeding unchanged; `seedEvidence()` in launch-env.mjs returns {path, content, sha256Before, sha256After, equal}; `node --test --test-name-pattern "seedEvidence"` pass 1, fail 0. Current records lack it: `'seed' in` P1-04/l1-window.json and P1-21/l1-window.json both false; results.md:726 says so. L2, L3, L4 seed evidence equal. Pending: lanes.md:60-74, L1 re-run; both records then carry seed.equal true. |
| FR-047 | pass | spike_window_controller.cpp:156-161 content_scale_offered forwarded false; results.md:377-393: monitor scale 1.25, offers 1.25 and 1 not forwarded, only explicit calls 1 then 2, every capture 960x600 at content scale 1. |
| FR-050 | pass | results.md:409-421 P1-14 (OBS 33.0.3 / websocket 5.7.6): item 1 pass, item 2 assessment, items 3-6 pass, ffprobe 1920x1080 60/1. |
| FR-051 | pass | results.md:422-430: outputActive 121.7315 ms; ffprobe 3997 frames, 66.616667 s, 60/1 over 66.6087218 s. |
| FR-052 | pass | results.md:471-498 P1-15: gdigrab 4040 frames, 4 dropped, 0 duplicated, start delay 598.47 ms, visible false; ddagrab visible true; crop 4034 frames, 2 dropped, visible true. |
| FR-053 | pass | results.md:522-559 P1-16: Windows Graphics Capture design with 16 dated citations, "not built". Nit: D4 (:552) still says FFmpeg is not installed, which L3 contradicts. |
| FR-054 | pass | results.md:571-587 P1-17: 20 values median -9901.931633 ms, spread 0.482 ms; frame cross-check -9904 ms; budget 138.419 ms, plusMinusOneFrame false. |
| FR-055 | pass | results.md:598-607 P1-18: OBS menu "no", tooltip "no"; ddagrab menu yes / tooltip yes. |
| FR-056 | pass | results.md:620-627 P1-19: run 1 and locked run 2 exit 0, WAV complete (3289344 / 3287040 frames), 'editor' 6/6; lock confirmed in the Winlogon log 23:54:09-00:00:06. |
| FR-060 | pass | spawn stdio:'pipe'; socket binds 127.0.0.1 only; P1-20 eight series x 10000, lost/late/duplicated/malformed 0; e.g. stdio/none/echo 32600/143100/494600/110500 ns. |
| FR-061 | pass | `/SUBSYSTEM:windows`; P1-21 stray/non-protocol bytes 0, subsystem 2 windows-gui, no console window. |
| FR-062 | pass | ipc-version.json (2026-12-15T11:43:26.874Z): case1 reply -32001 `{expected 1, got 2}` spike kept running; case2.clientRejections[0] error "probe version mismatch: expected 1, got 2", pass true. ipc-probe.test.mjs 3/3 and the probe-driver test pass. |
| FR-063 | pass | results.md:693-696 P1-22: hang detected by 2000 ms call timeout then killed; crash exit 3235774465 = 0xC0DE0001; client pid 64804 alive; no new dump. |
| FR-064 | pass | results.md:644-646: reply thread ipc for every echo, ui for every echo_ui (10000 each); transport medians stdio 32600/36800, socket 63800/63800 ns; uiHop reported separately. |
| FR-070 | pass | results.md has 25 `### P1-` headings; `check-records.mjs` -> `check-records: 0 error(s)` rc=0 (field content gaps are FR-006's). |
| FR-071 | pass | hosting.md: 10-criteria table, R1-R10, R14, R15, R26, R27; Q1 "open for the user", Q2/Q3/Q5/Q15 held, Q12 overturned; D1 pending the user's Q1 decision. |
| FR-072 | pass | check-records rules 1-9; `--self-test` -> `check-records self-test: 35/35 ok`. |
| FR-073 | pass | `node --test "apps/krate-demo/probes/**/*.test.mjs" specs/krate-demo-phase1/evidence/lane-common.test.js` -> tests 400, pass 400, fail 0; imports are `node:` or relative. |
| FR-074 | pass | lanes.md has L0 (:22), L1 (:41), L2 (:61), L3 (:79), L3b (:95), L3c (:111), L4 (:128), L5 (:143), CI (:162), Records close (:175); all six lane scripts exit 0 with --dry-run. |
| FR-080 | pass | `git diff 5aae84ac HEAD --stat -- CMakeLists.txt plugins dsp tests extern` lists only CMakeLists.txt (11 insertions). |
| FR-081 | pass | no package.json, package-lock.json, tsconfig.json or node_modules under apps/krate-demo. |
| FR-082 | pass | `no-ai-no-network.mjs` -> `no-ai-no-network: 0 hit(s)` rc=0; `--self-test` -> `26 cases, 0 failed`; loopback only. |
| FR-083 | pass | hosting.md Rulings apply the criteria (Q1 open: P1-24 reads "has" for REAPER and Carla; Q12 overturned toward ddagrab, OBS share 0.98875 vs ddagrab 0.682). |
| FR-084 | pass | results.md:723-733 P1-24 and hosting.md table: REAPER v7.86 and Carla v2.5.10 columns with URLs; Q1 Mechanism names both routes. |

### Success criteria

| ID | Verdict | Evidence |
|----|---------|----------|
| SC-001 | pass | `check-build-warnings.js F:/tmp/krate-demo-probes/build-spike-clean.log` -> `check-build-warnings: OK (no warnings in F:/tmp/krate-demo-probes/build-spike-clean.log)` rc=0; SHA-256 `dcf428e3...a1c1` matches records/SC-001/build.md; no plugin/KrateDSP/KratePluginsShared in the log; `git diff --stat 0b4ba3f4 HEAD -- apps/krate-demo/probes/host-spike` empty. |
| SC-002 | pass | `no-input-injection: 0 hit(s)`, `20/20 ok`; `node --test "apps/krate-demo/probes/checks/*.test.mjs"` tests 265, pass 265, fail 0; window-rect.mjs exempt from `node-user32-ffi` only (spec.md:385 ruling), test proves its input calls are still caught. |
| SC-003 | pass | `node --test "apps/krate-demo/probes/analysis/*.test.mjs"` tests 70, pass 70, fail 0, with known-answer cases (rms of a sine within 0.01 dB, onset exact, null depth, clock calibrate within bound). |
| SC-004 | pass | `check-records: 0 error(s)`; self-test 35/35 ok; fixtures c, d, e, f, g, h, i, j, m, n, o, p, q, u cover every SC-004 case. |
| SC-005 | pass | P1-01/sc005-refusals/result.json: 7 cases, exitCode 3, moduleCreateLines 0, stderr `refused: <path> is under <root> (system VST3 folder)`; roots are stubs under the job's TEMP. |
| SC-006 | pass | Literal `git diff --name-only 35e99b85` lists 34 plugins/ paths because 35e99b85 is not an ancestor of HEAD (rebase; those paths come from main PRs #340 and #341). Against the rebased base 033f2e86 only .claude/workflows/krate-demo-phase.js, CMakeLists.txt, specs/INDEX.md and files under apps/krate-demo and specs/krate-demo* appear; the plugins/dsp/tests/extern grep exits 1; porcelain prints 0 lines. The spec's base SHA should be updated to 033f2e86. |
| SC-007 | pass | `spike-isolation: clean` (44 cases), `no-ai-no-network: 0 hit(s)` (26 cases, 0 failed); `node --test --test-name-pattern "spike-isolation|no-ai"` tests 5, pass 5. |
| SC-010 | pass | P1-01..P1-08 records: explicit-path load; readback 0.75/1/0.6000000238418579; onsets 96048/232966/369788, lag 48/96/48 (bar 480), rise 89.92-90.53 dB (bar 40); WAV 2881792 = 11257 x 256; ProcessContext block 0 state 9730. Render pairs: macro post 3.0626317201124897 dB pass, morph 2.4503865847180286 pass, voice 47.41423382146023 fail (recorded FR-031 verdict, superseded by the re-run above, not an SC-010 failure). |
| SC-011 | pass | SC-002 and SC-007 pass; check 3 passes (MacroWeight 0/104, VoiceMode 0/2597, slider 0/6324), check 4 read-out 0/101 user y; check 2 MacroWeight postNullDb 3.0626317201124897 (< 20), preNullDb ">= 300". |
| SC-012 | pass | p1-08-repeatability.json onsets equal in both runs; null over 903168 samples ">= 300" dB per channel (bar 60 dB). |
| SC-013 | pass | Retired in review; hygiene evidence exists: the six FR-015 stop steps in order (results.md:204-210; analysis.stopSteps). |
| SC-014 | pass | P1-10 [true, true, false], 3/3 live = fresh; P1-11 null 58.64445564026912 dB / 31.07442766367801 dB / ">= 300"; P1-12 1001 set and back, flags 4 on ui. |
| SC-015 | pass | P1-20 8 x 10000, lost/duplicated/malformed 0; P1-21 non-protocol bytes 0, subsystem 2; both FR-062 cases in ipc-version.json (case2 pass true with a recorded client rejection). |
| SC-016 | pass | results.md:693-697: hang detected by call timeout after 2000 ms, crash exit 3235774465 = 0xC0DE0001 exitCodeMatches true, client pid 64804 alive, newFiles []. |
| SC-017 | pass | All 23 headless record directories with listings-before.json: 6 listing roots, fr013.outcome "identical", checkRemoved true; appData entries are full paths (P1-22/ipc-containment, P1-21/ipc-version); `run-headless.test.mjs` pass 2, fail 0. |
| SC-020 | pass | results.md:117-125 every cell pass or "not applicable: <reason>"; l1-window.json pairs 0/2597, 0/104, 0/6324, 0/101; check 2 voice pass 1.4355337043844674 dB; check 5 P1-06 38 performEdit all forwarded; check 6 getState around blocks 4, 8, 12. |
| SC-021 | pending-lane | Met: P1-12 1001 segment 2596 px; P1-13 setContentScaleFactor 1 -> tresult 0 at 766x479, 2 -> 1532x958; redirected ui_state.json absent x3, real one unchanged; P1-23 banner n; P1-21 window bytes 0. Starting zoom step given as step 0 / 1.0 (results.md:382) but not a recorded field: `P1-13/l1-ui.json` has no startingZoomStep key. Pending: lanes.md:60-74, L1 re-run (writes startingZoomStep and windowBeforeScale). |
| SC-022 | closed by ruling | User ruling 2026-12-15 (spec SC-022): Q12 rules OBS out, no further OBS run; the gaps stay recorded. Record unchanged: records/P1-05/result.json fr035.delay = {count 19, of 20, medianMs -2.0506, maxMs 1131.43} (results.md:153), not "at least 20 changes"; results.md:445 and :453 say the profile list read after RemoveProfile still named krate-demo-probe. Rest met (start delay 121.7315 ms, skipped frames 0, ffprobe 3997 vs 3996.52, P1-17, P1-18). Remediation in scripts and tested: lane-l2-obs-capture.js fr055TargetSample (:84, :730), obs-probe.mjs waitUntilProfileGone (:78, :481-483); obs-probe.test.mjs 2/2, fr055TargetSample test 1/1. Pending: lanes.md:93-102, L2 re-run; must show P1-05 fr035.delay.count 20 of 20 with median and max, and P1-14 removedProfile true with profileListAfterRemove not naming krate-demo-probe. |
| SC-023 | pass | P1-15 gdigrab: wall clock 66.5740863 s, file 67.434000 s, start delay 598.4662 ms, dropped 4, duplicated 0, 4040 frames, editor visible false (user "other" 6/6); ddagrab and crop variants recorded. |
| SC-024 | pass | P1-19: hands-off exit 0, WAV 3289344 = 12849 x 256, 3995 frames, editor 6/6; locked run exit 0, WAV 3287040 = 12840 x 256; lock 23:54:09, run 2 start 23:54:17, unlock 00:00:06. |
| SC-025 | pass | Bundle present branch: binary 5228544 bytes, mtime 2026-12-13T12:42:54.197Z (results.md:25); lanes.md L0 "Not needed: the bundle is present". |
| SC-026 | pass | hosting.md exists; check-records 0 errors; REAPER/Carla columns, Q1 "open for the user" with Mechanism, Q2/Q3/Q5/Q15 held, Q12 overturned; only `pending` is D1 (the user's Q1 decision). |
| SC-027 | pass | check-records rule 7 0 errors; fixtures r and s prove it fires; P1-16 lists 16 dated Microsoft Learn pages. |
| SC-028 | pass | P1-24 and P1-25 exist; `extern/vst3sdk/pluginterfaces/vst/vsttypes.h:27` reads `#define kVstVersionString "VST 3.8.1"` (spec says :26, the comment line); LICENSE.txt:1 "MIT License"; every other library has URL, version, licence. External URLs not re-fetched. |
| SC-029 | pass | L5 ran (l5.md): confirmation 2026-12-13T22:04:28.314Z; tasklist.csv 437 rows with no cl, link, MSBuild, ninja or cmake; P1-02 lateness figures; P1-20 per-series median/p99/max/jitter; check-records rule 8 passes. No numeric threshold. |
| SC-030 | pending-ci | Local half: records/SC-030/local.md:3 "Verdict: PASS", no krate_demo_host_spike.vcxproj under cfg-head, `VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=OFF`, cache name lists 745 vs 746 entries differing only by that entry. CI half pending (see PENDING-CI). |
| SC-031 | pass | `node --test "apps/krate-demo/probes/driver/*.test.mjs"` tests 33, pass 33, fail 0 (three untimed + two timed: three live calls then one upload_schedule; pause; unknown method refused; fresh APPDATA; seed within 2 s; unseeded writes nothing). |
| SC-032 | pass | Recomputed from P1-07/p1-32-schedule/result.json: appliedLines 26 (6 notes + 20 MorphPosition), scheduledSample !== appliedSample: 0; first 96000/96000, last 1920000/1920000; uploadCalls 1, liveAppliedBetween [], liveCallsAfterUpload []. |
| SC-033 | pass | All 13 L1 captures 960 x 600 contentScale 1; L2 client 960 x 600, monitor 1.25, forwardedScale null; offers 1.25 and 1 not forwarded; explicit calls 1 then 2 after every capture pair. |
| SC-034 | pending-lane | Complete for L2 to L4 (P1-14 seed SHA 396a0e71... equal; P1-15, P1-19 .seed) and P1-23. Gap: L1 sessions A and C have no seed field (`'seed' in` P1-04/l1-window.json false, P1-21/l1-window.json false; results.md:726). Lane script now writes it; seedEvidence test 1/1. Pending: lanes.md:60-74, L1 re-run. |

### Constraint checks

| ID | Verdict | Evidence |
|----|---------|----------|
| CC-coordinates | pass | Phase 1 changed no metadata, demo file, catalog, host protocol or Presentation API; probe JSON-RPC carries no screen position (spike_window_controller.cpp:354-359, rpc_methods.cpp:1119). Rects in `steps/rects-profundum.json` are analysis-only; ClientToScreen and ddagrab offset_x/offset_y crop the recording, allowed by the 2026-12-15 ruling. `no-input-injection: 0 hit(s)`, 20/20. |
| CC-no-ai | pass | No package.json, lockfile, tsconfig or node_modules; imports `node:` or relative; `no-ai-no-network: 0 hit(s)`, 26 cases 0 failed; endpoints loopback only. Profundum's own update check recorded in the single unseeded L1 opening (FR-082 / CQ6). |
| CC-validate | pass | Not applicable (no demo file or validator until Phase 7); probe-driver.mjs:412-413 validates steps before any call, :608 on the CLI path. |
| CC-param-path | pass | `git diff --name-only main...HEAD -- plugins dsp tests extern` printed nothing; spike changes sound only through IParameterChanges or `controller()->setParamNormalized`; spike-isolation clean. |
| CC-threads | pass | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` rc=0; set_parameter registered `On::Ui`, audio thread never blocked. |
| CC-generic | pass | No plugin-name or class-ID in host-spike/src or CMakeLists.txt or non-test .mjs in driver/ipc/capture/analysis; values live in steps/*.json (FR-005). |
| CC-contracts | pass | No versioned contract touched (spec.md:1210-1218); probe version checked at spike (rpc_server.cpp:190-192) and client (probe-driver.mjs:102-106); 400/400 node tests. |
| CC-state | pass | No plugin change; `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left`; `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom`. |
| CC-real-setup | pass | Every step file names the build-tree bundle; spike refuses other paths; tests use temp fake environments (launch-env.test.mjs:32-46, lane-common.test.js:123-130). |
| CC-warnings | pass | `check-build-warnings: OK (no warnings in F:/tmp/krate-demo-probes/build-spike-clean.log)` rc=0; clean build of all 15 spike TUs. No TypeScript this phase. macOS/Linux half is SC-030. |
| CC-lints | pass | 'lint-serial-test-runs: clean (76 files)'; 'lint-test-scope: OK'; 'lint-tidy-scope: OK'; 'lint-float-bit-goldens: clean (2290 files scanned)'; 'lint-odr: OK — 1121 definitions scanned, no cross-file name collisions.'; `check-portability.js` on the 15 spike TUs: 'check-portability: all clear -- 15 compiled.' |
| CC-tidy | pass | Explicit exemption: spec.md:174-178 (DS3), confirmed at spec.md:1381-1382, plan.md:1099, lanes.md:200. Nit: compliance cite of spec.md:1358-1360 was the CQ6 answer; correct lines are 1381-1383. |
| CC-lanes | pass | Every lane in spec.md:1191-1199 has a lanes.md entry (L0 :22-39, L1 :41-59, L2 :61-77, L3 :79-93, L3b :95-109, L3c :111-126, L4 :128-141, L5 :143-160, CI :162-173) and a script; "Not needed" list (:194-201) gives reasons. Nits: every 'Script status' line still says 'Not run' although records exist; the optional L0 record is absent (not required by SC-025's bundle-present branch). |

## Lanes for the main loop

All entries are in `specs/krate-demo-phase1/evidence/lanes.md`. After the lanes below have run, the main loop runs `{phase: 1, stage: "verify"}`.

1. **Lane L1 re-run** (lanes.md:60-74). Closes FR-006, FR-044, FR-046, SC-021, SC-034.
   - User does first: the L1 preconditions in the entry (Profundum bundle built, nothing else holding the editor, user available for the L1 prompts and answers).
   - Records it writes: `records/l1-env.json` (`missing` must be []), `records/l1.md` Environment line, `records/P1-13/l1-ui.json` (startingZoomStep, windowBeforeScale, contentScaleOffered), `P1-04/l1-window.json` and `P1-21/l1-window.json` (`seed` {path, content, sha256Before, sha256After, equal true}).
   - Afterwards: rewrite the P1-04/06/10/12/13/21/23 Environment fields from `l1-env.json`; `check-records.mjs` rule 2 must reach 0 errors.
2. ~~Lane L2 re-run~~: dropped by the user ruling of 2026-12-15 (spec SC-022); OBS is ruled out by Q12.
   - User does first: the L2 preconditions in the entry (OBS running, and the FR-055 menu/tooltip interaction at the prompt, now placed 2 s after the last change).
   - Records it writes: `records/P1-05/result.json` (fr035.delay.count must be 20 of 20, with median and max) and the P1-14 record (removedProfile true, profileListAfterRemove not naming krate-demo-probe).

## PENDING-CI

The user pushes and opens the PR; nothing here pushed.

- **FR-002 and SC-030** (macOS/Linux half): in `.github/workflows/ci.yml`, jobs build-windows (:468), build-macos (:813) and build-linux (:1340) must conclude green. Assertion: their Configure steps (:545 / :858 / :1394) and Build All Targets steps (:553 / :867 / :1405) contain no `krate_demo_host_spike` line, and their "Compiler warning check" steps (:618 / :926 / :1456) pass.

## Implementation notes

- SC-006: the spec's base SHA 35e99b85 is not an ancestor of HEAD after a rebase; the rebased base is 033f2e86. Update the spec.
- FR-014: window-rect.mjs:24 also P/Invokes SetThreadDpiAwarenessContext, which is outside the ruling's list of six read-only calls (it is not an input API).
- FR-022: spike stamps every block line `provisional: true` (thread_log.cpp:155), also in L5; L5 figures are computed by the lane.
- FR-036: Profundum release still at about -18.6 dBFS after getTailSamples() following note off, then 100 ms silence; not remarked in results.md.
- FR-053: results.md:552 (D4) says FFmpeg is not installed, which L3 later contradicts.
- FR-035: changes 1-10 overlapped the FR-055 interaction; the L2 re-run supersedes.
- CC-tidy: cite spec.md:1381-1383, not 1358-1360; CC-lanes: lanes.md 'Script status' lines still read 'Not run'.
- SC-028: vsttypes.h version line is :27, not :26 as the spec says.
- No task-note deviations were reported by build agents (the task notes list was empty).

## Remaining steps for the human loop

1. Review the working tree changes (probes, evidence scripts, records, tasks.md, this report).
2. Run lanes L1 and L2 above (the user drives the prompts); the main loop then runs `{phase: 1, stage: "verify"}`.
3. Update the spec's base SHA to 033f2e86 and the nit items above if wanted.
4. Commit (the user decides; nothing committed here).
5. The user pushes and opens the PR so the CI proof for FR-002 and SC-030 runs.
