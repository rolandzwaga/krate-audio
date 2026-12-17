# Krate Demo Phase 5 (krate-demo-phase5) compliance report

Overall status: **INCOMPLETE**

Nothing is recorded as "fail", but three FR rows are "partial" (FR-029, FR-031, FR-062). The status rules make any partial row INCOMPLETE, whatever else is pending.

## Honest gap list (first)

1. **FR-029 partial.** In unpaced mode the audio thread waits on the writer thread. `process_loop.cpp:1523-1533` has `while (r.pushedBlocks - poppedBlocks.load(std::memory_order_acquire) >= r.ringBlocks) { ... timer.waitUntil(now + kBackoffStepNs); }` for up to `kBackoffLimitNs` = 50 ms (:68). `poppedBlocks` is advanced by the writer thread (:991). FR-029 (spec.md:363) says the audio thread "waits on no other thread". No ruling records the exception. The allocation-free half holds (`KrateDemoHost_AudioThreadAllocatesNothing` green, `failed_cases=0`). Needs a user ruling, or the loop must go.
2. **FR-031 partial.** The `param.set` reply's block and sample are still predicted after the push from `loop_.lastBlock() + 1` (`host_methods.cpp:506-522`). The audio thread folds live points at block start (`process_loop.cpp:1603`) and publishes `lastBlock` only after process() (:1638). A point pushed after block k+1's fold but before k+1 publishes is applied at k+2 and reported as k+1. FR-031 (spec.md:401-405) requires "the block and absolute sample that will carry the point".
3. **FR-062 partial.** The state-rollback half is fixed (`KrateDemoHost_FailedPresetLeavesStateUnchanged`: "All tests passed (22 assertions in 1 test case)"). The spec (spec.md:485-501) and plan (plan.md:881) still require a call to `PresetFile::loadPreset(stream, classId, component, controller, nullptr)`. The host runs loadPreset's steps itself (`preset_loader.cpp:7-16`, because of the PD10 call wrapper). No ruling or amendment records this deviation.
4. **Open decisions reported by task agents, unresolved in the notes below** (T031, T032/T057, T039, T082). See "Implementation notes". Later rows (SC-026, SC-039 and others) record passes on current binaries. T082's D-A and D-B blockers are not recorded as resolved in the notes. The main loop must confirm that the items they affect (SC-026 and the SC-039/SC-047/SC-049 native cases) still hold.
5. 21 items are pending-lane and 3 are pending-ci (below). None of them is a failure.

## Compliance table

Evidence is condensed from the verification pass. Quoted strings are verbatim run output.

### Functional requirements

| ID | Verdict | Evidence |
|---|---|---|
| FR-001 | pass | `host/CMakeLists.txt:41` `add_executable(krate_demo_host WIN32 src/app_main.cpp)`, SDK hosting glue linked (:11-20), platform.cpp OBJECT lib (:23-24). No probes path in host CMake files; `apps/krate-demo/probes` unchanged. |
| FR-002 | pass | `host_methods.cpp:383-390` guard before load; `plugin_session.cpp:144-155` re-check before `Module::create`; `module_path_guard.cpp:104-155` resolves the three roots through junctions and case. `KrateDemoHost_PathGuardResolvesSevenCases` is in the green gate. |
| FR-003 | pass | `plugin_session.cpp:228-229` writes `setup_calls` after every load. `load_test.cpp:93-111` checks it. `KrateDemoHost_LoadsFixtureByExplicitPath`: "All tests passed (46 assertions in 1 test case)". Red before fix (`0 > 0`). |
| FR-004 | pass | Roles set at `host_app.cpp:95` (UI), `rpc_server.cpp:194` (IPC), `process_loop.cpp:1554` (audio). `host_log.cpp:37-41` records the thread per line. |
| FR-005 | pass | `plugin_session.cpp:449-466` loadReply carries classInfo, parameterCount, tail, latency, buses, setupCalls. |
| FR-006 | pass | Second load refused `plugin_already_loaded`; unload releases in order (`plugin_session.cpp:390-427`). "All tests passed (38 assertions in 1 test case)". |
| FR-020 | pass | `process_config.cpp:77-97` refuses values outside the sets by name; `process_loop.cpp:484-497`. |
| FR-021 | pass | grep for device APIs in host/src and CMake: no hit. Output goes to a WAV ring (`process_loop.cpp:1518-1539`). |
| FR-022 | pass | `process_loop.cpp:86-89`, :1575-1583 exact integer pacing; late blocks run at once and are counted. |
| FR-023 | pass | `process_loop.cpp:1484-1496` ProcessContext state, time and tempo fields. |
| FR-024 | pass | `process_loop.cpp:1498-1506` input zero-filled, silence flags set. |
| FR-025 | pass | `adapter.ts:358-369` shutdown() stops a run through stop() first. `npx vitest run -t "a run ended by shutdown"`: "Tests  2 passed \| 603 skipped (605)". Red before fix ("Tests  2 failed"). Host side unchanged (`process_loop.cpp:1227`, :948). |
| FR-026 | pass | `process_loop.cpp:932-947`, :986-997. `KrateDemoHost_StopRunsStepsInOrder`: "All tests passed (113 assertions in 1 test case)". |
| FR-027 | pass | Note-offs, tail blocks, WAV finalised, setProcessing(false)/setActive(false) (`process_loop.cpp:1595-1649`, :916-918). 113 assertions pass. |
| FR-028 | pass | `process_loop.cpp:1210-1232` stats fields, reset at start (:692-703). |
| FR-029 | **partial** | See gap 1. |
| FR-141 | pass | `process_loop.cpp:600-603`, :666, :692-703; adapter records every run. `KrateDemoHost_RunsSeveralCycles`: "All tests passed (123 assertions)". |
| FR-142 | pass | `host_methods.cpp:312-326`; `process_loop.cpp:1592`; `schedule.cpp:174-176`. |
| FR-143 | pass | Stopped `param.set` queues to stoppedLive (`process_loop.cpp:842-846`); start refuses `schedule_in_past` (:530-543); panic/clear drop the queue. |
| FR-144 | pass | `host_methods.cpp:558-569` flushes stopped live points before capture; reply carries lastBlock. |
| FR-030 | pass | `host_methods.cpp:452-464` `dump.refreshValues`. `KrateDemoHost_DumpListsCurrentValue`: "All tests passed (22 assertions in 1 test case)". Red before fix (`"1.0000" == "0.2500"`). |
| FR-031 | **partial** | See gap 2. |
| FR-032 | pass | `host_methods.cpp:525-545` param.get on UI thread; `unknown_parameter` for absent IDs. |
| FR-033 | pass | `schedule.cpp:149-275` per-entry checks; ledger committed only after every check. |
| FR-034 | pass | `process_loop.cpp:1617-1621`, :1317-1319, :1358-1374; stable sort `schedule.cpp:278-279`. |
| FR-035 | pass | `process_loop.cpp:1322-1324`; `mirror.cpp:88-147`. |
| FR-036 | pass | `schedule.cpp:189-209`, `host_methods.cpp:495-498`. |
| FR-037 | pass | `mirror.cpp:136-145` one `transition` record per completed transition. |
| FR-038 | pass | `process_loop.cpp:1098-1135`, :1262-1266; reply `{dropped}`. |
| FR-039 | pass | `adapter.ts:363`, :302. "Tests  2 passed \| 603 skipped (605)". `KrateDemoHost_MirrorCoalescesWhenFull` in the 69-case gate, `failed_cases=0`. |
| FR-050 | pass | `process_loop.cpp:100-122`; velocity v/127 (`schedule.cpp:246`). |
| FR-051 | pass | `host_methods.cpp:268-270`; `schedule.cpp:158-161`. |
| FR-052 | pass | `schedule.cpp:211-212` `no_event_bus`. |
| FR-053 | pass | `process_loop.cpp:1343-1383` retrigger and unmatched noteOff handling. |
| FR-054 | pass | Panic at next block (`process_loop.cpp:1605-1609`, :1455-1482); stopped panic returns `[]`; also on stop, unload, EOF, framing error. |
| FR-060 | pass | `component_handler.cpp:83-168`, :256-310. |
| FR-061 | pass | `component_handler.cpp:206-236`. |
| FR-062 | **partial** | See gap 3. |
| FR-063 | pass | `state_blob.cpp:81-156`; `host_methods.cpp:558-569`. |
| FR-064 | pass | `host_methods.cpp:571-627`; `plugin_session.cpp:294-316`, :372-381. |
| FR-065 | pass | `host_methods.cpp:590-593`; `plugin_session.cpp:482-501`; `adapter.ts:234`, :274-278. |
| FR-066 | pass | `host_methods.cpp:598-626` refuses processing_active, closes and reopens the editor. |
| FR-070 | pass | `editor_window.cpp:92-163`, :267-280, :375-382. |
| FR-071 | pass | `editor_window.cpp:165-175` reports observed state. |
| FR-072 | pass | `host_methods.cpp:651-658`; `editor_window.cpp:177-199`. |
| FR-073 | pass | `editor_window.cpp:201-226`, :312-336. |
| FR-074 | pass | `editor_window.cpp:228-250`; no position field. |
| FR-075 | pass | `host_methods.cpp:674-688`; contract allows `error_unsupported` or `error_editor_unavailable`. `npm run test:contracts`: "# pass 59 / # fail 0". |
| FR-076 | pass | `host_methods.cpp:674-675`; editor_window guards. |
| FR-077 | pass | `app_main.cpp:22` manifest dependency; assemblyIdentity found in the exe. |
| FR-078 | pass | WM_CLOSE / WM_DPICHANGED senders exist only in `window_test.cpp:195-229`. |
| FR-150 | pass | `editor_window.cpp:363-474` offers logged, never forwarded. |
| FR-080 | pass | `protocol.cpp:60-116`, :153-159. |
| FR-081 | pass | `host_app.cpp:119-127` host.ready written before the threads start. |
| FR-082 | pass | `protocol.cpp:103-116`; `rpc_server.cpp:264`; `client.ts:266-270`; `adapter.ts:576-577`. |
| FR-083 | pass | `ui_dispatcher.cpp:65-75` diagnostics go to a sink; `host_app.cpp:63`, :102. `KrateDemoHost_DispatcherDiagnosticsGoToLog`: "All tests passed (10 assertions in 1 test case)". Red before fix (`0 == 1`). |
| FR-084 | pass | `errors.cpp:37-71`; `client.ts:97-100`; `adapter.ts:488-491`. |
| FR-085 | pass | All nine notifications emitted (`host_app.cpp:121`, `rpc_server.cpp:189`, :322-335, `host_methods.cpp:282-290`, `process_loop.cpp:895-903`, `component_handler.cpp:147`, :234, `editor_window.cpp:279`, `host_app.cpp:183`). |
| FR-086 | pass | `protocol.cpp:18-45`; `host_methods.cpp:126-210`; `rpc_server.cpp:308`. |
| FR-087 | pass | `host_methods.cpp:692-700`; `host_app.cpp:151-187`; EOF path `rpc_server.cpp:244-246`. "14 passed". |
| FR-088 | pass | Only `PostMessageW(kDrainMessage)` at `ui_dispatcher.cpp:92`. host-source-rules: "# tests 8 # pass 8 # fail 0". |
| FR-089 | pass | `protocol.cpp:18-45` exactly 26 methods; others get -32601. |
| FR-090 | pass | `adapter.ts:604-642` writes the session record. Unit run: "244 passed". |
| FR-091 | pass | `adapter.ts:572-590`; `client.ts:69-74`, :364-393. |
| FR-092 | pass | `adapter.ts:636`; `session-dir.ts:101-104`. |
| FR-100 | pass | `launcher.ts:29`; `adapter.ts:88-97`, :215, :653, :670. |
| FR-101 | pass | `adapter.ts:246-278`, :391-401. |
| FR-102 | pass | `adapter.ts:220-233` `ParameterMapMismatch`. |
| FR-103 | pass | `transitions.ts:27-169`. |
| FR-104 | pass | `transitions.ts:116-137`; `adapter.ts:433-450`. |
| FR-105 | pass | `midi.ts:8-161`. |
| FR-106 | pass | `adapter.ts:282-373`; `client.ts:50`. |
| FR-107 | pass | `presentation/index.ts:41-112`; `session-dir.ts:82-90`. |
| FR-108 | pass | `session-dir.ts:39-83`; `adapter.ts:593-668`. |
| FR-109 | pass | `adapter.ts:155`, :382-389; `session-dir.ts:58`. |
| FR-110 | pass | `child_process` only in `src/host/launcher.ts`; `source-scan.test.ts:240-260`. 10 files, 244 passed. |
| FR-111 | pass | `adapter.ts:298-300`, :354-370, :410-417. |
| FR-112 | pass | `client.ts:45-62`, :195-200, :309-336. Hang cases `host-adapter.test.ts:613-712` pass. |
| FR-145 | pass | `adapter.ts:234`, :274-278, :333-340. |
| FR-146 | pass | `transitions.ts:55-89`; `adapter.ts:271`, :335, :527. |
| FR-147 | pass | `adapter.ts:246-255`, :486-565. |
| FR-148 | pass | `host_app.cpp:83-86`; `session_env.cpp:262-312`. |
| FR-149 | pass | `hosting.md:143` "Verdict: ruled: the dedicated host"; :217 D1 decided. |
| FR-120 | pass | `host/tests/CMakeLists.txt:6-40`; 82 cases tagged; timing cases `pacing_test.cpp:269`, :275. |
| FR-121 | pass | "GATE GREEN krate_demo_host_tests cases=66 assertions=7954 wall=10.2s workers=7" (closing.md). Five cases re-run by name passed. |
| FR-122 | pending-lane | Lane P5. See lanes below. |
| FR-123 | pending-lane | Lane W5. See lanes below. |
| FR-124 | pass | `host_sync.h`, `plugin_ui_calls.h` wrappers; teardown CHECKs (`host_test_support.cpp:524-538`). host-source-rules "# pass 8". |
| FR-125 | pass | `alloc_test.cpp:139-184`. "All tests passed (34 assertions in 1 test case)". |
| FR-126 | pass | `tests/unit/host-*.test.ts`. "Test Files 10 passed (10) Tests 244 passed (244)". |
| FR-127 | pass | Per-case temp dirs, `ScopedSettingsDirRedirect`, `ScopedUserProfile`; closing.md step 6 "identical". |
| FR-128 | pass | `fixture_processor.cpp:58`, :100-202. `krate_demo_fixture_tests "[voice]"`: "All tests passed (1092 assertions in 3 test cases)". fixture-isolation "# tests 17 # pass 17 # fail 0". |
| FR-130 | pass | `CMakeLists.txt:687-690`; `host/CMakeLists.txt:46-49`, no install step. |
| FR-131 | pending-ci | See PENDING-CI. |
| FR-132 | pass | SCAN_ROOTS in affected-tests.js:49, tidy-changed-files.js:40, header-consumers.js:98. Self-tests: "39 checks OK", "18 cases OK", "9 checks OK". |
| FR-133 | pass | `run-clang-tidy.ps1` adds host/src and host/tests; `run-clang-tidy.sh` diff exit 0 (DS14). |
| FR-134 | pass | `run-cpu-tests.js:41-42`, :91; affected-tests self-test (e). 39 checks OK. |
| FR-135 | pass | "lint-demo-no-ai: OK (205 files)". |
| FR-136 | pass | "lint-demo-plugin-names self-test: 11 cases OK"; "OK (159 files, 9 plugin names)". |
| FR-137 | pass | `source-scan.test.ts:219-260`; 244 passed. |
| FR-138 | pending-ci | See PENDING-CI. |
| FR-139 | pass | `npm run test:contracts`: "# tests 59 # pass 59 # fail 0". |
| FR-140 | pass | `odr.md:113-131` addendum, 90 names. `node tools/lint-odr.js`: "lint-odr: OK — 1160 definitions scanned, no cross-file name collisions." The 11 names missing from odr.md already exist at HEAD (Phase 3). |

### Success criteria

| ID | Verdict | Evidence |
|---|---|---|
| SC-001 | pending-lane | Fixture half: "All tests passed (38 assertions in 1 test case)". Profundum half (class ID 94C64960F7E844BEB439A0F395AF84C9, 95 params) needs lane P5. `records/lane-p5/result.json` does not exist yet. |
| SC-002 | pass | `RefusesSystemVst3Folders` (64 assertions), `PathGuardResolvesSevenCases` (55). vitest SC-002 TS case passed (10 files, 244 passed). |
| SC-003 | pending-lane | Gate halves pass (34, 22, 83 assertions). Oracle holds 95 ids. Profundum dump needs lane P5. |
| SC-004 | pending-lane | `SetsAndReadsFixtureParameters` (95 assertions); native host-real "Tests 11 passed (11)". Profundum halves need lane P5. |
| SC-005 | pending-lane | `RefusesQ15AndBadSets` (72 assertions); vitest SC-005 TS cases pass. Profundum 1001 half needs lane P5. |
| SC-006 | pending-lane | vitest ramp matrix passes; `RampDeliveredAtOffsets` (233 assertions). Profundum 500 ms ramps need lane P5. |
| SC-007 | pass | vitest SC-007 cases; `SameSampleEntriesOneBlock` (50 assertions). |
| SC-008 | pass | `DeliversNotes` (585 assertions), `RefusesNotesWithoutEventBus` (24); vitest host-midi SC-008 cases. |
| SC-009 | pass | `UnpacedRunsDeliverIdentically` (32), `RealtimeRunsDeliverIdentically` (38). |
| SC-010 | pending-lane | Fixture half: peak "0.1275585f > 0.001f", null "-400.0 <= -80.0". Profundum realtime half needs lane P5. |
| SC-011 | pending-lane | Gate cases pass (228, 57, 57 assertions). Profundum -100 dBFS window needs lane P5. |
| SC-012 | pending-lane | `LoadsFixturePreset` (28), `RefusesForeignPreset` (69). Profundum presets need lane P5. |
| SC-013 | pending-lane | `ResetRestoresDefaults` (101), "-400.0 <= -80.0". Profundum half needs lane P5. |
| SC-014 | pending-lane | `ApplyRestoresState` (95), "-400.0 <= -80.0". Profundum half needs lane P5. |
| SC-015 | pass | `ThreadSeamCatchesViolation` (14), `WaitSeamCatchesAudioWait` (14); host-source-rules "# pass 8 # fail 0"; gate "GATE GREEN krate_demo_host_tests cases=66 assertions=7954 \| krate_demo_fixture_tests cases=42 assertions=29755". |
| SC-016 | pass | `LoopNeverWaitsOnUi_CapacityHolds` (1627 assertions); Overflow case "10125 (0x278d) >= 10000 (0x2710)", "136 == 136". |
| SC-017 | pass | "getAllocationCount() == 0  0 == 0"; positive control "1 >= 1"; host-source-rules test 6. |
| SC-018 | pass | `WavFormatPerConfiguration` (63), `PacingModesRenderAlike` "-400.0 <= -80.0". |
| SC-019 | pending-lane | Lane T5. P5-01 not in results.md; `records/lane-t5/` absent. |
| SC-020 | pass | `ForwardsPluginEdits` (138), `ReportsRestartFlags` (16). |
| SC-021 | pending-lane | Headless half passes (`WindowOpsNeedEditor`, 57 assertions). Window half needs lane W5. |
| SC-022 | pending-lane | Needs lane W5 (`sc022HostOriginatedChanges`). Nothing automatable outside the lane. |
| SC-023 | pass | vitest crash/hang/abort cases; `CountsWavRingOverflow` (25); real host abort and kill cases passed. |
| SC-024 | pass | `RefusesOtherProtocolMajor` (19); vitest version_mismatch case. |
| SC-025 | pending-lane | (1) and (3) pass natively. (2) editor-open half needs lane W5. |
| SC-026 | pass | Gate ran 69 cases with `KRATE_DEMO_HOST_MESSAGE_DIR`: "GATE GREEN krate_demo_host_tests cases=69 assertions=8012 \| krate_demo_fixture_tests cases=42 assertions=29777". Then 'Test Files  2 passed (2)', 'Tests  14 passed (14)' (records/remediate-e1.md). Contracts "# pass 59 # fail 0". |
| SC-027 | pending-lane | Native half: fresh listing `--compare` -> "identical"; no krate-demo-session-* left. Lane P5/W5 listings not yet written. |
| SC-028 | pending-lane | vitest half passes. Socket sampling and seed SHA-256 need lane W5. |
| SC-029 | pass | "lint-demo-no-ai: OK (205 files)"; self-test "165 cases OK"; source-scan and host-source-rules test 7 pass. |
| SC-030 | pass | "lint-demo-plugin-names: OK (159 files, 9 plugin names)"; "11 cases OK". |
| SC-031 | pass | vitest host-api-types SC-031 type-level, source-scan and runtime cases pass. |
| SC-032 | pass | check-build-warnings OK on the current build logs; tidy "Files analyzed: 62 / Errors: 0 / Warnings: 0"; self-tests OK; typecheck and lint exit 0; vitest "Tests 603 passed (603)". |
| SC-033 | pending-ci | See PENDING-CI. |
| SC-034 | pass | `HoldsOneInstance` (18). |
| SC-035 | pass | `PassesProcessContextAndSilentInput` (1215). |
| SC-036 | pass | `StopRunsStepsInOrder` (113). |
| SC-037 | pass | `RereadsDumpOnRestart` (36), `ReportsRestartFlags` (16). |
| SC-038 | pass | `RefusesStateWhileProcessing` (46). |
| SC-039 | pass | `<assemblyIdentity type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' ... />` in the built exe; host-real SC-039 case passes. |
| SC-040 | pass | vitest host-session-dir SeedPathRefused and cleanup cases. |
| SC-041 | pass | vitest SC-041 cases. |
| SC-042 | pass | vitest ParameterMapMismatch case. |
| SC-043 | pass | fixture-isolation "# tests 17 # pass 17 # fail 0". |
| SC-044 | pass | `RunsSeveralCycles` (123); vitest start/stop/start. |
| SC-045 | pass | `StartSampleSetsTransport` (121). |
| SC-046 | pass | vitest setParameter cases; `SetReplyFollowsController` (18), `RampCompletionFollowsMirror` (27); real host ramp case. |
| SC-047 | pending-lane | vitest fake host and native fixture cases pass. Profundum half needs lane P5. |
| SC-048 | pass | vitest SC-048 current-value cache cases. |
| SC-049 | pending-lane | vitest and native cases pass; `InProcessEditorRedirectsProfile` (17). Preset-folder half with Profundum's editor needs lane W5. |
| SC-050 | pending-lane | Needs lane W5 (`KrateDemoHostWindow_MonitorScaleNeverForwarded`). |
| SC-051 | pass | `hosting.md:143`, :217; "open for the user" count 0. |

### Constraint checks

| ID | Verdict | Evidence |
|---|---|---|
| CC-coordinates | pass | No x/y/rect/position key in any Phase 5 contract (contract test `ok 6`); only `SetWindowPos(... SWP_NOMOVE ...)` and a private WM_APP+1 drain. host-source-rules `ok 7`. `lane-w5-control-rects.json` holds pixel rects as lane measurement data only; it drives no input. |
| CC-no-ai | pass | Only dependency `ajv 8.20.0`; no network code in host or src. "lint-demo-no-ai: OK (205 files)", "165 cases OK". |
| CC-validate | pass | No path from a demo file into an engine; `run` is still a stub (`stubs.ts:5`, `run.ts:55-58`). |
| CC-param-path | pass | Sound changes only through `setParamNormalized` plus IParameterChanges (`host_methods.cpp:500-503`, `process_loop.cpp:812`, :821). No plugin changed (0 paths under plugins/). |
| CC-threads | pass | Controller and view calls only via `plugin_ui_calls.cpp`; off-UI counts zero in tests; host-source-rules `ok 3,4,6`; "lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline". |
| CC-generic | pass | "lint-demo-plugin-names: OK (159 files, 9 plugin names)"; own grep of host/src and src/host found no plugin names. |
| CC-contracts | pass | Two versioned contracts; host checks `protocol` (`protocol.cpp:103-114`), adapter (`client.ts:266-268`); `npm run test:contracts` "# pass 59". |
| CC-state | pass | No plugin changed. "lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left"; "lint-plugin-editor-baseline: OK - 9 plugins ...". |
| CC-real-setup | pass | Plugins load only from build tree or explicit env; system folders refused; settings redirected. Listing compare "identical". |
| CC-warnings | pass | `F:/tmp/gate/p5rem-build.log` compiled the six lacking TUs; "check-build-warnings: OK (no warnings in F:/tmp/gate/p5rem-build.log)"; typecheck and lint exit 0. |
| CC-lints | pass | "lint-serial-test-runs: clean (76 files)", "lint-test-scope: OK", "lint-tidy-scope: OK", "lint-float-bit-goldens: clean (2305 files scanned)", "lint-odr: OK ...". lint-odr cannot see apps/krate-demo/host; ODR rests on `evidence/odr.md`. |
| CC-tidy | pass | `F:/tmp/gate/p5rem-tidy.log`: "Files analyzed: 62", "Errors: 0", "Warnings: 0"; postdates the last edits. |
| CC-lanes | pass | `lanes.md` lists P5, W5, T5, CI with command, record and pass line; `node --check` passes on all four lane scripts. |

## Lanes for the main loop

Each runs from `specs/krate-demo-phase5/evidence/lanes.md`. After they have run, the main loop runs `{phase: 5, stage: "verify"}`.

| Lane | Entry | User does first | Record it writes | Items it closes |
|---|---|---|---|---|
| P5 (Profundum integration) | `lanes.md` "Lane P5", `node specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs` | Nothing. The Profundum build installs nothing (phase tree has both install options OFF). | `records/lane-p5/` (`result.json`, vitest-adapter.log, listings) | FR-122, SC-001, 003, 004, 005, 006, 010, 011, 012, 013, 014, 047; SC-027 Profundum listings |
| W5 (window) | `lanes.md` "Lane W5", `node specs/krate-demo-phase5/evidence/lane-w5-window.mjs` | Install FFmpeg with ddagrab if missing; unlocked, active desktop. Needs lane P5's `result.json`. | `records/lane-w5/` (`result.json`, `sc022.json`, `judgement.md`, case logs, sockets-host.json, listings) | FR-123, SC-021, 022, 025(2), 028, 049, 050 |
| T5 (CPU, realtime pacing) | `lanes.md` "Lane T5", `node specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs` | Idle machine, nothing else running. Needs lane P5's `result.json`. | P5-01 in `specs/krate-demo/probes/results.md`, `records/lane-t5/result.json` | SC-019 |

Known issue for lane T5: Catch2 can select the hidden `[.][krate-demo-host-profundum][performance]` case through the runner's `[performance]` filter, contrary to FR-134. The script then times the fixture case through the PD14 `pin-perf-cores.ps1` route and records why.

## PENDING-CI list

Proved only by the single roadmap-wide pull request into main that the user opens. A feature-branch push runs no CI, and nothing here was pushed.

- **FR-131** (zero warnings, full tree): job `native-windows` (windows-2022, `demo-ci.yml:214`), step `check-build-warnings` (:286) on a full-tree log. Local: "check-build-warnings: OK (no warnings ...)", but that log was incremental.
- **FR-138** (CI wiring): `demo-ci.yml` `native-windows` builds krate_demo_host, krate_demo_host_tests, KrateDemoFixture, krate_demo_fixture_tests, krate_presentation_vst3 and shared_tests (:276), runs the three suites via ci-test-shard (:318), host gate messages and real-host vitest (:346, :357-360). `ci.yml` has no `presentation-windows`. Local: "lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)".
- **SC-033**: `demo-ci.yml` jobs `orchestrator-windows` (:49) and `native-windows` (:212) green, and `ci.yml` `build-windows` green without presentation-windows.

## Implementation notes (deviations reported by task agents)

These are as the task agents reported them. Several are older than the final verification rows.

- **T031 blocked:** `KrateDemoHostWindow_PluginResizeHonoured` needs a test-only `HostTestAccess` accessor (`editorFrame`, `editorView`). Until one exists, `windowEditorParts()` returns nulls and the hidden case fails by assertion. Not recorded as resolved.
- **T032 and T057, controller/view rule clash:** host-source-rules flags any `.setParamNormalized(`, `getState(` and similar outside `plugin_ui_calls.cpp`, even on a wrapper receiver. T057 reported a hit at `mirror.cpp:91`. Later runs report "# tests 8 # pass 8", so this was resolved, but the notes do not say how.
- **T039 blocked:** the SC-031 scan conflicts with plan §3.21's `ExpandContext.resolve` returning `VstParamId` (`transitions.ts:64-70`). Options: allow it as a third exception, change the signature, or stop re-exporting `expandTransitions`. The later run reports the SC-031 cases passing; the resolution is not stated.
- **T082 blocked** on two decisions: D-A, `window.setTheme` without an editor (host answers `editor_unavailable` per FR-076 and T030; the contract allows only `unsupported`); and D-B, three host-real cases (the SC-039 quote regex, SC-047 stopped-capture, SC-049 tmpdir assertion). The rows above record SC-026 and SC-039 as passing on current binaries, but the resolution of D-A and D-B is not in the notes.
- T082 also edited `host/tests/protocol_test.cpp` (string id "major-2" changed to integer 9002, assertions unchanged), outside its file list. The main loop may revert it.
- T082 step 3: the literal `grep -c "apps/krate-demo/host"` on compile_commands prints 0 because Ninja writes escaped backslashes. The backslash pattern gives 188 and the database holds 58 host TUs.
- T028 followed tasks.md for the SC-008 note and chord placement (6000/18000 and 24000), not plan §7.1 (1000/5000 and 2000).
- T027: spec FR-027 and plan §3.15 disagree on the default tail for a finite tail over 10 s. Tests cover only the cases where both agree. Needs a ruling.
- T021: Catch2 hidden-case selection by the runner's filter (see lanes). T019: the 100 ms socket sampling period cannot be met on this box (one pass took 0.5 to 1.1 s); the script records the measured interval.
- T020: lane W5 captures use raw frames, and one parameter upload serves both MorphPosition controls.
- T062: a method whose `$defs.response` requires `error` (`window.setTheme`) has every reply checked against its own response schema.
- T073: the unpaced WAV-ring backoff (FR-029, gap 1) and uploads arriving after a stop request going to the next start are interpretations.
- T076: `process.stop` while not processing is refused `unsupported`, because FR-084 forbids `not_processing` as a host error.
- T072 and FR-062: the host replays loadPreset's steps itself (gap 3).
- T071: the conversion of the audio-thread handler record into a `handler_call_on_audio_thread` log line and `host.error` had no named owner. `KrateDemoHost_ForwardsPluginEdits` and the handler cases are in the green gate, so it was handled.
- T080: fixture isolation is a one-file glob in `demo-ci.yml` and the guard, because `lint-gate-mirrors-ci.js:73` accepts only glob forms. host-real paths are absolute.
- T005: `HostPresentationPort` gained a `sessionDir` member.

## Remaining steps for the human loop

1. Review the three partial rows (FR-029, FR-031, FR-062) and rule: change the code, or amend the spec or plan to record the deviation.
2. Confirm the T031, T039 and T082 decisions above are closed, and whether to keep the `protocol_test.cpp` edit.
3. Run lanes P5, then W5, then T5 (the order in the lane table), then `{phase: 5, stage: "verify"}`.
4. Commit. CI runs only on the single roadmap-wide pull request into main, never per phase.
