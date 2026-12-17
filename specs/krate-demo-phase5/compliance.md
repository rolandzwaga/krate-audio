# Krate Demo Phase 5 (krate-demo-phase5) compliance report

Overall status: **AWAITING MAIN-LOOP LANES**

No item fails and none is partial. One item is pending-lane (SC-028, lane W5 re-run). Three items are pending-ci (FR-131, FR-138, SC-033). Counts: 129 pass, 1 pending-lane, 3 pending-ci, 0 fail, 0 partial.

## Compliance table

Evidence is condensed from the verifier output. Quoted strings are verbatim.

### Functional requirements

| ID | Verdict | Evidence |
|----|---------|----------|
| FR-001 | pass | host/CMakeLists.txt:42 `add_executable(krate_demo_host WIN32 src/app_main.cpp)`; SDK glue :12-16, platform.cpp OBJECT lib :23, `krate_plugin_set_warnings` :38. No 'probes' path in host CMake files. `git diff --stat 9ce9b9df6 HEAD -- apps/krate-demo/probes` empty. |
| FR-002 | pass | module_path_guard.cpp:105-155 (three roots, fail closed, separator-boundary match); check runs before Module::create at host_methods.cpp:368-375 and plugin_session.cpp:145-151 (create at :156). RefusesSystemVst3Folders and PathGuardResolvesSevenCases in the 70-case gate f:/tmp/gate/20261217-222013 (all shards exit 0). |
| FR-003 | pass | plugin_session.cpp:184-217 class pick; setPluginContext before PlugProvider :222, :257-259, nulled after release :427; setComponentHandler :273-276, state :279-295, activateBus :325-340, setupProcessing :370-373, setActive :375-378, setProcessing :381-384; calls logged :229, :244-249. |
| FR-004 | pass | setThisThreadRole Ui host_app.cpp:98, Ipc rpc_server.cpp:194, Audio process_loop.cpp:1609, Writer writer_thread.cpp:47; host_log.cpp:37-41 writes `line["thread"]`. |
| FR-005 | pass | plugin_session.cpp:452-469 loadReply: classInfo, parameterCount, tailSamples, latencySamples, buses, setupCalls. |
| FR-006 | pass | host_methods.cpp:365-366 plugin_already_loaded; unload :418-435; release order plugin_session.cpp:393-430. |
| FR-020 | pass | process_config.cpp:21-24, :77-97 refuse out-of-set values with invalid_configuration; defaults 48000 / 256; layout refusal process_loop.cpp:503-507; kSample32 :452. |
| FR-021 | pass | grep for waveOut/IAudioClient/mmdevice/dsound/asio/wasapi/xaudio/PortAudio in host/src and host CMake finds nothing. Output only to AudioRing and WAV writer (process_loop.cpp:1573-1594, :1036-1048). |
| FR-022 | pass | process_loop.cpp:89-92, :1620, :1631-1641; lane T5 records/lane-t5/result.json `"pass":true`, fixture case median 0.3171 ms, p99 1.013 ms, max 12.29 ms, 0 skipped. |
| FR-023 | pass | process_loop.cpp:1543-1551 transport fields, blockStart :1647; defaults 120 BPM, 4/4 (process_config.h:23-24). |
| FR-024 | pass | process_loop.cpp:1553-1561 zero-fills inputs, silenceFlags = silentMask. |
| FR-025 | pass | wav_writer.cpp:5-11, :28 (format tag 3, 32 bit, fact chunk); overflow counted process_loop.cpp:1590-1593, stats :1277, stop reply :998; adapter.ts:301, :629; wavRingBlocks down to 1 (process_config.cpp:133-136). |
| FR-026 | pass | process_loop.cpp:982-983, :1590, :1036-1048, :1060-1064; StopRunsStepsInOrder, WavFormatPerConfiguration, RunsSeveralCycles in the 70-case gate (70 cases, 8037 assertions, every exit 0). |
| FR-027 | pass | note-offs :1650-1672, tail blocks :1700-1706, WAV finalize :1060-1066, setProcessing(false)/setActive(false) :966-969; default tail :78-86 (spec B-10). |
| FR-028 | pass | process_loop.cpp:1260-1282 stats(); counters reset in beginStart :705-716. |
| FR-029 | pass | Audio path :1296-1715 atomics and SPSC only; one wait is the spec B-8 unpaced exception (:1578-1588, kBackoffLimitNs 50 ms :69). `KrateDemoHost_AudioThreadAllocatesNothing`: 'All tests passed (34 assertions in 1 test case)'. host-source-rules.test.mjs: '# tests 8 / pass 8 / fail 0'. |
| FR-141 | pass | beginStart process_loop.cpp:610-768, new WAV :679, counters :695-716, t0 :1620; adapter.ts:292, :565-567, :633. RunsSeveralCycles green. |
| FR-142 | pass | host_methods.cpp:297-311 refuses negative or non-integer startSample; process_loop.cpp:690, :1647, :1547. StartSampleSetsTransport green. |
| FR-143 | pass | stopped param.set upserts stoppedLive (process_loop.cpp:871-874); stopped panic released [] (host_methods.cpp:340-343); schedule_in_past :540-553; dropped at run end :1711-1713. |
| FR-144 | pass | stateCapture host_methods.cpp:536-547 flushes stopped live points (process_loop.cpp:812-842); lastBlock :1284-1290; preset.load :532 and state.apply/reset :596 drop queued values. |
| FR-030 | pass | parameter_dump.cpp:50-96 every index with the listed fields; refreshValues :98-108; host_methods.cpp:446. |
| FR-031 | pass | paramSet host_methods.cpp:459-501; token wait process_loop.cpp:868-898, written at fold :1482-1486. `KrateDemoHost_SetReplyNamesTheCarryingBlock`: 'All tests passed (20 assertions in 1 test case)' (spec B-7). |
| FR-032 | pass | paramGet host_methods.cpp:503-523, On::Ui protocol.cpp:29, unknown_parameter. |
| FR-033 | pass | schedule.cpp:149-157 transition required, :170-176, :189-247, :251-259, :262-273, ledger commit :275; process_loop.cpp:1082-1134. |
| FR-034 | pass | process_loop.cpp:1351-1392 FixedParamValueQueue::addPoint (:1367-1369), notes :1393-1434; stable_sort schedule.cpp:278-279. |
| FR-035 | pass | Fixed in the working tree. applyEntry (process_loop.cpp:1395-1424) no longer pushes to the mirror. AppliedParam (:216-220) holds applied entries in RunResources::appliedParams (sized :600, filled :1478-1483). Block loop: forEachInBlock :1713-1717, runProcess :1720, handHeldParamsToMirror :1721, progress.fetch_add after :1723-1724. New test KrateDemoHost_MirrorFollowsCarryingProcess (param_test.cpp:675-711) checks orderLog == {"process returned","setParamNormalized","completed"}; on a fresh exe: 'All tests passed (25 assertions in 1 test case)'. Red-first output in records/remediate-e2.md:23-25. Gate F:/tmp/gate/p5rem2-gate.log: 'GATE GREEN krate_demo_host_tests cases=71 assertions=8059 wall=12.8s workers=7'. |
| FR-036 | pass | schedule.cpp:190-209 unknown_parameter, value_out_of_range, parameter_read_only, ramp_not_automatable; host_methods.cpp:473-485. |
| FR-037 | pass | mirror.cpp:136-145 'transition' record with requested/first/last scheduled and applied samples; no smoothing field. |
| FR-038 | pass | process_loop.cpp:1148-1185, syncSchedule :1306-1331; reply {dropped} host_methods.cpp:186-187. |
| FR-039 | pass | mirror.cpp:26-61, :109-128; process_loop.cpp:999, :1278; adapter.ts:302, :629. MirrorCoalescesWhenFull green. |
| FR-050 | pass | process_loop.cpp:103-125 noteEvent; velocity v/127.0f (schedule.cpp:246). |
| FR-051 | pass | host_methods.cpp:253-255; schedule.cpp:158-161 unsupported_event_type. |
| FR-052 | pass | schedule.cpp:211-212 no_event_bus; plugin_session.cpp:387. |
| FR-053 | pass | process_loop.cpp:1393-1407 retrigger noteOff; :1422-1433 kAudioLogNoteUnmatched. |
| FR-054 | pass | process_loop.cpp:1662-1666, :1510-1537, :1214-1229, :1669-1672; host_methods.cpp:340-343, :428; rpc_server.cpp:245, :261; host_app.cpp:172. |
| FR-060 | pass | component_handler.cpp:83-152, :154-168, :108-111, :310. |
| FR-061 | pass | component_handler.cpp:206-236; host_methods.cpp:441-444. |
| FR-062 | pass | preset_loader.cpp:112-175 per spec B-9 amendment. `KrateDemoHost_FailedPresetLeavesStateUnchanged`: 'All tests passed (22 assertions in 1 test case)'. Lane P5 `KrateDemoHostProfundum_PresetsAndForeignRefusal`: 'All tests passed (616 assertions in 1 test case)'. |
| FR-063 | pass | host_methods.cpp:536-547; state_blob.cpp:153-155 {base64, sha256, bytes} plus lastBlock. |
| FR-064 | pass | host_methods.cpp:549-566, :598-604; plugin_session.cpp:299-319. |
| FR-065 | pass | host_methods.cpp:568-571; plugin_session.cpp:485-504, :279-295; adapter.ts:274-278. |
| FR-066 | pass | host_methods.cpp:576-592, :604. Lane W5 `KrateDemoHostWindow_ResetReopensAtScale`: 'All tests passed (30 assertions in 1 test case)'. |
| FR-070 | pass | editor_window.cpp:92-177, :281-294, :389-396. Lane W5 UserCloseKeepsProcessing: 'All tests passed (35 assertions)'. |
| FR-071 | pass | editor_window.cpp:179-189, :158 (B-14), :150 (B-13). Real-host vitest 'Tests 12 passed (12)'. |
| FR-072 | pass | editor_window.cpp:191-213; host_methods.cpp:629-636. Lane W5 ProfundumSizesAndScales: 'All tests passed (51 assertions)'. |
| FR-073 | pass | editor_window.cpp:215-240, :326-350. Lane W5 PluginResizeHonoured: 'All tests passed (38 assertions)'. |
| FR-074 | pass | editor_window.cpp:242-264, no position field. |
| FR-075 | pass | host_methods.cpp:652-653, :664-666 (spec B-5). host-protocol contract test '# tests 7 / pass 7 / fail 0'. |
| FR-076 | pass | host_methods.cpp:652-653; only editor.open creates an editor (:607-618). |
| FR-077 | pass | app_main.cpp:22 manifest dependency; built exe contains "Microsoft.Windows.Common-Controls' version='6.0.0.0'". |
| FR-078 | pass | WM_CLOSE/WM_DPICHANGED sent only from host/tests/window_test.cpp:195-229; only host/src hit is ui_dispatcher.cpp:97. |
| FR-150 | pass | editor_window.cpp:386-388, :474-482, :463-472, :307-313, :201. Lane W5 MonitorScaleNeverForwarded: 'All tests passed (47 assertions)'. |
| FR-080 | pass | protocol.cpp:60-70, :153-159, :79-130. |
| FR-081 | pass | host_app.cpp:125-133 host.ready first. |
| FR-082 | pass | protocol.cpp:103-116 code -32001; client.ts:267-270; adapter.ts:582-583. RefusesOtherProtocolMajor green. |
| FR-083 | pass | host_app.cpp:73-89, :103-104, :63, :143-153. |
| FR-084 | pass | errors.cpp:20-73; errors.ts:4-12; process.stop while stopped answers 'unsupported' (host_methods.cpp:329-330); adapter.ts:494-498. |
| FR-085 | pass | host.ready host_app.cpp:127; heartbeat rpc_server.cpp:330-334; host.log host_methods.cpp:271; schedule.applied process_loop.cpp:945-953; plugin.edit component_handler.cpp:147; plugin.restart :234; editor.closed editor_window.cpp:293; host.error rpc_server.cpp:189; host.exiting host_app.cpp:189. |
| FR-086 | pass | protocol.cpp:18-45; BusyScope host_methods.cpp:165; rpc_server.cpp:7. |
| FR-087 | pass | host_methods.cpp:670-678; host_app.cpp:168-189, :259; rpc_server.cpp:245. Real-host vitest 'Tests 12 passed (12)'. |
| FR-088 | pass | host/src grep finds only ui_dispatcher.cpp:97 PostMessageW(kDrainMessage); SWP_NOMOVE only (editor_window.cpp:158, :444). host-source-rules tests 5 and 7 pass. |
| FR-089 | pass | protocol.cpp:18-45 holds exactly the 26 methods; unknown gets -32601 (rpc_server.cpp:278). |
| FR-090 | pass | adapter.ts:610-648; session-record.ts:14-27. |
| FR-091 | pass | adapter.ts:578-596; client.ts:69-74. vitest host-adapter files: 7 files, 'Tests 205 passed (205)'. |
| FR-092 | pass | adapter.ts:642 wavMayBeTruncated; WAV never deleted (session-dir.ts:101-104). |
| FR-100 | pass | launcher.ts:29; adapter.ts:88-97, :676, :659, :215. |
| FR-101 | pass | adapter.ts:246-278, :397-407, :265-269; host-api-types cases pass within 205. |
| FR-102 | pass | adapter.ts:220-233 ParameterMapMismatch after plugin.unload. |
| FR-103 | pass | transitions.ts:35-49, :106-169; adapter.ts:457. |
| FR-104 | pass | transitions.ts:117-166; adapter.ts:455. |
| FR-105 | pass | midi.ts:42-51, :93-99, :115-128, :138-161. |
| FR-106 | pass | adapter.ts:282-379; abortPanicMs = 500 (client.ts line 50). |
| FR-107 | pass | src/presentation/index.ts:41-113; rungs {2:'not_available', 3:'refused', 4:'refused'}; rung 2 rejection carries name 'unsupported' with data.answer 'not_available'. |
| FR-108 | pass | session-dir.ts:37-83; adapter.ts:616, :674, :599-607, :636-640. |
| FR-109 | pass | adapter.ts:155-209, :388-395; session-dir.ts:58. |
| FR-110 | pass | child_process/worker_threads only in src/host/launcher.ts (:4-5). |
| FR-111 | pass | adapter.ts:298-300, :358-369, :375, :416-423. |
| FR-112 | pass | client.ts:45-57, :194-200; clock.ts; adapter.ts:662. |
| FR-145 | pass | adapter.ts:234, :338-340, :274-278, :333-336; host_methods.cpp:576-577. |
| FR-146 | pass | transitions.ts:55-89; adapter.ts:271, :335, :533. |
| FR-147 | pass | adapter.ts:246-255, :492-525, :535-550, :541-547, :565-571, :613. Completion follows the UI mirror (mirror.cpp:130-147); the FR-035 ordering caveat is closed by the FR-035 fix above. |
| FR-148 | pass | host_app.cpp:86-89 (kExitSessionDir = 6); session_env.cpp:195-199, :262-297. |
| FR-149 | pass | specs/krate-demo/decisions/hosting.md:143 'Verdict: ruled: the dedicated host ...'; :217 'D1: decided: the dedicated host ...'. |
| FR-120 | pass | host/tests/CMakeLists.txt:7-43; all 86 TEST_CASEs carry [krate-demo]; pacing_test.cpp:269 and :275 run only in lane T5. |
| FR-121 | pass | Last gate f:/tmp/gate/20261217-222013: 70 cases, 8037 assertions, every shard exit 0, [wallclock] pass included. Earlier: records/remediate-e1.md 'GATE GREEN krate_demo_host_tests cases=69 assertions=8012 \| krate_demo_fixture_tests cases=42 assertions=29777'. |
| FR-122 | pass | Lane P5 records/lane-p5/result.json pass true; SC-001, 003, 004, 005, 006, 010-014, 047, 027 'pass'; 9 hidden cases 'All tests passed'; host-profundum.adapter.test.ts 'Tests 8 passed (8)'. |
| FR-123 | pass | Lane W5 records/lane-w5/result.json pass true; ProfundumSizesAndScales 51, UserCloseKeepsProcessing 35, ResetReopensAtScale 30, PluginResizeHonoured 38, MonitorScaleNeverForwarded 47 assertions; host-window.test.ts 'Tests 2 passed (2)'; judgement.md 'yes' for four controls. |
| FR-124 | pass | host_sync.h, plugin_ui_calls.cpp; teardown CHECKs host_test_support.cpp:525-527; host-source-rules 'tests 8, pass 8, fail 0'. |
| FR-125 | pass | host_alloc_overrides.cpp:6; `KrateDemoHost_AudioThreadAllocatesNothing`: 'All tests passed (34 assertions in 1 test case)'. |
| FR-126 | pass | `npx vitest run tests/unit/host-`: 'Test Files 7 passed (7) Tests 205 passed (205)'; real host: 'Test Files 1 passed (1) Tests 12 passed (12)'. |
| FR-127 | pass | session-dir.ts:58, :101-104; ScopedSettingsDirRedirect/ScopedUserProfile; `ls %LOCALAPPDATA%\Temp \| grep -c krate-demo-session-` = 0; SC-027 listings 'identical'. |
| FR-128 | pass | fixture-isolation.test.mjs 'tests 17, pass 17, fail 0'; 'krate_demo_fixture_tests cases=42 assertions=29777'; no fixture-plugin file changed since that gate. |
| FR-130 | pass | CMakeLists.txt:687-689 under `if(KRATE_PRESENTATION_API)`; host/CMakeLists.txt:46-49 no install or copy step. |
| FR-131 | pending-ci | Needs demo-ci.yml job native-windows (:212-214, windows-2022) step check-build-warnings (:286) on a full-tree log. Local: `krate_plugin_set_warnings` (host/CMakeLists.txt:38, :44); lane P5 'check-build-warnings: OK (no warnings in ...records\lane-p5\build.log)'; remediate-e1.md 'check-build-warnings: OK (no warnings in F:/tmp/gate/p5rem-build.log)' (incremental). |
| FR-132 | pass | affected-tests.js:49, :235; tidy-changed-files.js:40; header-consumers.js:98. Self-tests: 'affected-tests self-test: 39 checks OK', 'tidy-changed-files self-test: 18 cases OK', 'header-consumers self-test: 9 checks OK'. |
| FR-133 | pass | run-clang-tidy.ps1:313-320, :345-363, :508-509; `git diff --stat 9ce9b9df6 HEAD -- tools/run-clang-tidy.sh` empty. |
| FR-134 | pass | FR amended to match measurement (spec.md:822-835); deviation recorded as B-15 (spec.md:1507-1513). records/lane-t5/result.json pass true, runnerSelectsProfundum true, selection ["KrateDemoHost_RealtimePacingBound","KrateDemoHostProfundum_RealtimePacingBound"]; lane-t5-check-1.log:452-453 'scope: krate_demo_host_tests: 2 of 2 timing case(s) affected' / 'READY krate_demo_host_tests'. Two open items: B-15 still awaits the main loop's confirmation, and lanes.md's T5 Status cell still reads "pending: lane T5" although the record passed. |
| FR-135 | pass | 'lint-demo-no-ai: OK (205 files)'. |
| FR-136 | pass | 'lint-demo-plugin-names: OK (159 files, 9 plugin names)'; 'lint-demo-plugin-names self-test: 11 cases OK'. |
| FR-137 | pass | source-scan.test.ts: 'Test Files 1 passed (1) Tests 9 passed (9)'. |
| FR-138 | pending-ci | Needs the roadmap PR CI run of demo-ci.yml native-windows. Local: demo-ci.yml:212-214, :276, :286, :318, :142, :159; `grep -c presentation-windows .github/workflows/ci.yml` = 0; 'lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)'. |
| FR-139 | pass | demo-ci.yml:106-111; host-protocol-contract 'tests 7, pass 7, fail 0'; host-session-contract 'tests 25, pass 25, fail 0'. |
| FR-140 | pass | odr.md "Addendum 2" (:227-249) records FoldHold, SeamGuard, AppliedParam, ParamOrderProbeProcessor; all 133 host class/struct names recorded, 0 missing; 'lint-odr: OK — 1160 definitions scanned, no cross-file name collisions.' |

### Success criteria

| ID | Verdict | Evidence |
|----|---------|----------|
| SC-001 | pass | `KrateDemoHost_LoadsFixtureByExplicitPath` exit=0 'All tests passed (46 assertions in 1 test case)'; lane P5 `KrateDemoHostProfundum_LoadsByExplicitPath` 'All tests passed (71 assertions in 1 test case)'; binary SHA-256 equals the lane record's. |
| SC-002 | pass | RefusesSystemVst3Folders 'All tests passed (64 assertions in 1 test case)'; PathGuardResolvesSevenCases 55 assertions; vitest 'Tests 219 passed (219)' over 9 host files. |
| SC-003 | pass | DumpsFixtureParameters 34, DumpReportsDoubleFlags 83, DumpBoundsValueStrings 22 assertions; oracle has 95 ids; lane P5 DumpMatchesEnum 'All tests passed (885 assertions in 1 test case)'. |
| SC-004 | pass | SetsAndReadsFixtureParameters 95 assertions; real host 'Tests 10 passed \| 2 skipped (12)'; lane P5 SetsEveryAutomatableParameter 'All tests passed (1849 assertions in 1 test case)'; adapter 'Tests 8 passed (8)'. |
| SC-005 | pass | RefusesQ15AndBadSets 72 assertions; vitest ramp_not_automatable cases; lane P5 Q15On1001 'All tests passed (46 assertions in 1 test case)'. |
| SC-006 | pass | host-transitions matrix all passed; RampDeliveredAtOffsets 'All tests passed (233 assertions in 1 test case)'; lane P5 adapter ramp case passed. |
| SC-007 | pass | vitest hold/sweep/together cases; SameSampleEntriesOneBlock 50 assertions. |
| SC-008 | pass | DeliversNotes 'All tests passed (585 assertions in 1 test case)'; RefusesNotesWithoutEventBus 24; host-midi cases all passed. |
| SC-009 | pass | UnpacedRunsDeliverIdentically 32 assertions; RealtimeRunsDeliverIdentically exit=0, 4361 ms, 38 assertions. |
| SC-010 | pass | `CHECK( nullDepthDb(first.wav, second.wav) <= kNullBarDb ) with expansion: -400.0 <= -80.0` (46 assertions); lane P5 RendersRepeatably 'All tests passed (425 assertions in 1 test case)'. The record does not hold the measured Profundum null depth (nullDepths is []); only the passing <= -80 dB assertion is evidenced. |
| SC-011 | pass | ReleasesNotesOnEveryEnd 228, EofShutsDownOnUiThread 57, FramingErrorShutsDownOnUiThread 57; lane P5 PanicLeavesSilence 'All tests passed (27 assertions in 1 test case)' (RMS <= 1e-5). |
| SC-012 | pass | LoadsFixturePreset 28, RefusesForeignPreset 69; lane P5 PresetsAndForeignRefusal 616. |
| SC-013 | pass | `nullDepthDb(fresh, afterReset) <= kNullBarDb ... -400.0 <= -80.0` (99 assertions); lane P5 ResetRestoresDefaults 49. No Profundum depth figure in the record. |
| SC-014 | pass | `-400.0 <= -80.0` (97 assertions); lane P5 ApplyRestoresState 63. |
| SC-015 | pass | ThreadSeamCatchesViolation 14, WaitSeamCatchesAudioWait 14; host-source-rules 'ℹ tests 8 ℹ pass 8 ℹ fail 0'. |
| SC-016 | pass | LoopNeverWaitsOnUi_CapacityHolds 1627, LoopNeverWaitsOnUi_Overflow 1086 assertions; vitest mirror_overflow case. |
| SC-017 | pass | AudioThreadAllocatesNothing 34 assertions; AllocationProbeSeesAudioThreadNew 13. |
| SC-018 | pass | WavFormatPerConfiguration 63; PacingModesRenderAlike -s '-400.0 <= -80.0' (46). |
| SC-019 | pass | Lane T5 results.md:1052 (P5-01), `"pass": true`; fixture case median 0.3171, p99 1.013, max 12.286667, last 0.0857, skipped 0, blocks 11250; Profundum case median 0.31255, p99 0.9217, max 10.957934, last 0.494, skipped 0. |
| SC-020 | pass | ForwardsPluginEdits 138, ReportsRestartFlags 16. |
| SC-021 | pass | WindowOpsNeedEditor 57; lane W5 (51, 35, 30, 38 assertions; host-window.test.ts 'Tests 2 passed (2)'). |
| SC-022 | pass | Lane W5 judgement.md no-change px / change px: MacroWeight 0 / 105, VoiceMode 0 / 2597, MorphIndicatorSlider 0 / 6324, MorphPosition read-out 0 / 101; all four 'yes'; mismatches 0. |
| SC-023 | pass | vitest host_crashed, hung (not killed before 2000 ms, killed by 2250 ms), 30 s allowance, abort killed, wav_ring_overflow; CountsWavRingOverflow 25; real-host abort and process.kill cases passed. The spec names state.reset; the adapter has no state.reset operation (host-adapter.test.ts:12-13). |
| SC-024 | pass | RefusesOtherProtocolMajor 19 assertions; vitest version_mismatch case. |
| SC-025 | pass | Real host cases (1) and (3) passed; (2) host-window.test.ts:309 passed; records/lane-w5/session/host-stderr.txt is 0 bytes. |
| SC-026 | pass | 'npm run test:contracts' '# tests 59 # pass 59 # fail 0'; MessagesMatchContractFixtures 80; host-gate-messages.test.ts 'Tests 3 passed (3)' over 72 logs from 'GATE GREEN krate_demo_host_tests cases=70 assertions=8037'. |
| SC-027 | pass | Native, lane-p5 and lane-w5 listings identical (three VST3 roots, ProgramData\Krate Audio 681 files, Roaming and Documents); 0 krate-demo-session-* dirs. The native listing is from 18:43, before the B-12 to B-14 commits. |
| SC-028 | pending-lane | See "Lanes for the main loop". Lane W5 has not been re-run since the sampler fix. |
| SC-029 | pass | 'lint-demo-no-ai: OK (205 files)'; self-test '165 cases OK'; source-scan and host-source-rules test 7 pass. |
| SC-030 | pass | 'lint-demo-plugin-names: OK (159 files, 9 plugin names)'; self-test '11 cases OK'. |
| SC-031 | pass | host-api-types.test.ts cases all passed. |
| SC-032 | pass | typecheck exit 0; lint exit 0; npm test 'Test Files 35 passed (35) / Tests 605 passed (605)'; clang-tidy `-Base 4dcce7065` 'Files analyzed: 3 / Errors: 0 / Warnings: 0' plus earlier 62 TUs 'Warnings: 0'; check-build-warnings OK on the final logs. The full-tree log is CI's (FR-131). |
| SC-033 | pending-ci | Needs the roadmap PR: demo-ci.yml native-windows and orchestrator-windows green, ci.yml build-windows green without presentation-windows. Local: fixture-isolation, host-source-rules (8/8), contracts (59/59) pass. Nothing pushed. |
| SC-034 | pass | HoldsOneInstance 18 assertions. |
| SC-035 | pass | PassesProcessContextAndSilentInput 1215 assertions. |
| SC-036 | pass | StopRunsStepsInOrder 113 assertions. |
| SC-037 | pass | RereadsDumpOnRestart 36, ReportsRestartFlags 16. |
| SC-038 | pass | RefusesStateWhileProcessing 46. |
| SC-039 | pass | Real-host vitest 'SC-039: the exe embeds a manifest naming Common Controls 6.0.0.0' passed. |
| SC-040 | pass | host-session-dir cases for `..\x`, `C:\x`, UNC and `a\..\..\x` pass; writes nothing. |
| SC-041 | pass | vitest 5 s plugin.load with heartbeats succeeds; 30 s timeout recorded hung; param.get 2000 ms host_hung. |
| SC-042 | pass | vitest ParameterMapMismatch case passed. |
| SC-043 | pass | fixture-isolation 'ℹ tests 17 ℹ pass 17 ℹ fail 0'. |
| SC-044 | pass | RunsSeveralCycles 123; vitest two-WAV record case. |
| SC-045 | pass | StartSampleSetsTransport 121 (kStart 96000, cycles_test.cpp:314-321). |
| SC-046 | pass | vitest immediate/ramp/not_processing/stop cases; SetReplyFollowsController 18, RampCompletionFollowsMirror 27; real-host ramp case passed. |
| SC-047 | pass | vitest baseline cases; native 'SC-047: resetToKnownState ...' passed (13055 ms); lane P5 adapter cases and result.json SC-047 pass. |
| SC-048 | pass | host-transitions cache cases all passed. |
| SC-049 | pass | vitest spawn env case; real-host unmarked-refusal cases and Documents case passed; InProcessEditorRedirectsProfile 17; lane W5 host-window.test.ts:309. |
| SC-050 | pass | Lane W5 MonitorScaleNeverForwarded.log 'All tests passed (47 assertions in 1 test case)'; binaries.json SHA matches. |
| SC-051 | pass | hosting.md:143 and :217; grep count 0 for open markers. |

### Constraints

| ID | Verdict | Evidence |
|----|---------|----------|
| CC-coordinates | pass | No x/y/screen/monitor property in the protocol or session schemas (only host-log.schema.json:150 "monitorScaleOffer", a scale). editor_window.cpp:15 'Sizes only: no screen position is read, set (SWP_NOMOVE) or reported (DS12)'; host-source-rules 'tests 8 pass 8 fail 0'. lane-w5-control-rects.json holds lane crop rectangles only, not metadata or protocol. |
| CC-no-ai | pass | Only runtime dependency "ajv": "8.20.0"; 'lint-demo-no-ai: OK (205 files)'; self-test '165 cases OK'; lane P5 'PASS 23/23 checks (9 cases, adapter, no non-loopback socket, listings identical)'. |
| CC-validate | pass | Phase adds no engine path and reads no demo file; engine/index.ts still a stub; validation gate is Phase 7 / Phase 10 work. |
| CC-param-path | pass | Scheduled and live points become IParameterChanges (process_loop.cpp:584, :826-827, :1369) and are mirrored on the UI thread (host_methods.cpp:487-489, mirror.cpp:91); presentation code holds no parameter state; `git diff --stat 9ce9b9df6 HEAD -- plugins dsp` empty. The fixture process() change is the ruled DS5 / FR-128 change. |
| CC-threads | pass | 'lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline'; plugin_ui_calls.cpp:19-23, :89; HandlerCallsFromOtherThreads 43, LoopNeverWaitsOnUi_Overflow 1086, StartAndPanicNeverBlockIpc 18 assertions. Unpaced back-off wait is the recorded ruling exception (spec B-8). |
| CC-generic | pass | 'lint-demo-plugin-names: OK (159 files, 9 plugin names)', self-test '11 cases OK'; no plugin-specific constants in host/src; zoom is descriptor data (types.ts:24, session-dir.ts:86). |
| CC-contracts | pass | Protocol const 1, session schemaVersion 1; checks at protocol.cpp:103-114, client.ts:267-268, session_env.cpp:304-306; `npm run test:contracts` '# tests 59 # pass 59 # fail 0 # skipped 0'; demo-file schema unchanged. |
| CC-state | pass | No plugin changed. 'lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left'; 'lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom'. |
| CC-real-setup | pass | Plugins load from the build tree by explicit path; host_test_support.cpp:634-637 'never a system folder'; settings redirected (profundum_test.cpp:145-146, window_test.cpp:138-139); lane P5 `"listingCompare": {"identical": true}`. |
| CC-warnings | pass | typecheck and lint exit 0; check-build-warnings OK on all final logs; two intermediate logs (p5g4-build.log 'FAILED, 2 distinct warning(s)', p5g4-fix-build.log 'FAILED, 1') were fixed at source and recompiled clean in p5g4-fix-build2.log; every host/src, host/tests and changed fixture TU appears compiled. |
| CC-lints | pass | 'lint-serial-test-runs: clean (76 files)'; 'lint-test-scope: OK'; 'lint-tidy-scope: OK'; 'lint-float-bit-goldens: clean (2305 files scanned)'; 'lint-odr: OK — 1160 definitions scanned'. lint-odr does not scan apps/krate-demo; the phase inventory listed 13 names missing from odr.md, none a collision; FoldHold and SeamGuard are now recorded in Addendum 2 (FR-140). |
| CC-tidy | pass | records/remediate-e2.md:42-56; F:/tmp/gate/p5rem2-tidy-base4dcce.log 'Files analyzed: 5', 'Errors: 0', 'Warnings: 0' covering the 5 C++ files changed since 4dcce7065, written after the last C++ edit. |
| CC-lanes | pass | lanes.md has an entry for P5, W5, T5 and CI with first steps, commands, records and pass rules; all three scripts exist; records for P5 (`PASS 23/23 checks`), W5 and T5 exist and pass. Stale: lanes.md Status rows for P5 / T5 still read `pending: lane P5` / `T5`; the main loop should write those results in. |

## Lanes for the main loop

| Item | lanes.md entry | User does first | Record it writes |
|------|----------------|-----------------|------------------|
| SC-028 | "Lane W5" (Status now reads 'pending: lane W5. Re-run needed for SC-028 (remediation e2)') | Whatever the W5 entry lists as the user's step (FFmpeg installed); nothing else is needed from the user. | `specs/krate-demo-phase5/evidence/records/lane-w5/` via `node specs/krate-demo-phase5/evidence/lane-w5-window.mjs`; pass needs samplesWhileAlive > 0 and intervalsOverPeriod === 0 at a 100 ms socket period. |

Why SC-028 is pending: the existing W5 record is the 2026-12-17 23:30 one, which sampled every 310-433 ms and got 0 test-exe samples in 4 of 5 cases. The sampler is fixed (lane-common.mjs:121 SAMPLERS = 8, startSampler :210-243 on a 50 ms schedule, intervalsOverPeriod recorded; lane-w5-window.mjs:110 SOCKET_PERIOD_MS = 100). Dry run in remediate-e2.md:58-69: 8 samplers on 50 ms, min 30 / median 47 / max 63-64 ms, intervalsOverPeriod 0. `node --check` passes on both scripts. Seed-epoch half: 'Tests 1 passed | 604 skipped (605)'.

After the lane has run, the main loop runs `{phase: 5, stage: "verify"}`. It should also write the P5 / W5 / T5 results into the stale lanes.md Status rows and confirm B-15.

## PENDING-CI list

Proved only by the one pull request into main that the user opens for the whole Krate Demo roadmap. A feature-branch push runs no CI, and nothing here was pushed.

| Item | CI job | Assertion |
|------|--------|-----------|
| FR-131 | demo-ci.yml `native-windows` (windows-2022), step check-build-warnings (:286) | Zero warnings in the full-tree build log of krate_demo_host and krate_demo_host_tests. |
| FR-138 | demo-ci.yml `native-windows` | Builds krate_demo_host, krate_demo_host_tests, KrateDemoFixture, krate_demo_fixture_tests, krate_presentation_vst3 and shared_tests (:276), runs host source rules (:142) and fixture isolation (:159), and writes the test manifest (:318); ci.yml has no presentation-windows job. |
| SC-033 | demo-ci.yml `native-windows` and `orchestrator-windows`; ci.yml `build-windows` | All three green, ci.yml build-windows green without presentation-windows. |

## Implementation notes

- FR-035 was fixed in this phase's remediation (records/remediate-e2.md): the mirror hand-off now follows the carrying process() call; the new test MirrorFollowsCarryingProcess went red first.
- B-15 (FR-134 amendment): the runner's filter selects the hidden Profundum timing case, so lane T5 times each case alone through the Phase 3 PD14 route; it still awaits the main loop's confirmation.
- Spec B-8: the unpaced audio-thread back-off wait is a recorded ruling exception to the no-wait rule.
- Spec B-9: preset loader follows the amended load steps. B-11: hidden parameters are excluded from the SC-004 sweep. B-12, B-13, B-14: view stored before attached(), window.focus no longer hides a host started hidden, editor window is topmost while open.
- FR-107: rung 2's rejection carries the name 'unsupported' with data.answer 'not_available'.
- SC-023: the adapter has no state.reset operation, so the 30 s allowance is tested with state.apply.
- SC-010 / SC-013: the lane record does not hold the measured Profundum null depth; only the passing <= -80 dB assertion is evidenced.
- odr.md gained Addendum 2 (FoldHold, SeamGuard, AppliedParam, ParamOrderProbeProcessor).
- The task agents reported no task notes (the verify-stage notes list is empty).

## Remaining steps for the human loop

1. Review the working-tree changes (process_loop.cpp, param_test.cpp, the lane scripts, lanes.md, odr.md, spec.md, records/remediate-e2.md).
2. Run lane W5 (SC-028), then `{phase: 5, stage: "verify"}`.
3. Update the stale lanes.md Status rows and confirm B-15.
4. Commit.

CI runs only on the single roadmap-wide pull request into main, never per phase.
