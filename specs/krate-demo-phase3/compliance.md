# Compliance report: Krate Demo phase 3 (krate-demo-phase3)

Overall status: COMPLETE (PENDING-CI)

- Items: 118 pass, 0 fail, 0 partial, 2 pending-ci (SC-012, SC-018), 0 pending-lane.
- Lanes W, T and P all read PASS in specs/krate-demo-phase3/evidence/lanes.md. Lane CI is "not run" and waits for the roadmap pull request.
- Open housekeeping, not verdicts: the freeze edits (presentation-api.md, lock.mjs, lock.test.mjs, v1.lock.json), the FR-103 probe-split edits, the P3-07 listings and the P3-09 *-whole.png frames are still uncommitted or untracked in the working tree. FR-012 and FR-103 evidence was checked on that uncommitted tree.

## Compliance table

Evidence is condensed from the item records; numbers and quotes are as observed.

### Functional requirements

| ID | Verdict | Evidence |
|----|---------|----------|
| FR-001 | pass | fixture CMakeLists.txt:23 `smtg_add_vst3plugin(KrateDemoFixture src/fixture_entry.cpp)`; own class IDs fixture_ids.h:19-20; KrateVST3Editor (fixture_editor.h:15); added from root CMakeLists.txt:674-676, outside plugins/. Bundle at build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3. |
| FR-002 | pass | CMakeLists.txt:4-8 FATAL_ERROR if SMTG_CREATE_PLUGIN_LINK or SMTG_RUN_VST_VALIDATOR is ON; no install/POST_BUILD. `node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs`: "tests 21 pass 21 fail 0". CMakeCache.txt:1138 and :1141 both OFF. |
| FR-003 | pass | fixture_ids.h:26-29 only kGainId, kBypassId; process() :179-222 audio only; getState :225-232 sole writer. Isolation test 1 passed. |
| FR-004 | pass | FixtureEditor derives KrateVST3Editor; no enableZoom; views by custom-view-name editor.uidesc:24-32, built in fixture_controller.cpp createCustomView :429-465; tab is UI state, no parameter. |
| FR-005 | pass | fixture_provider.cpp:80-101 element table and :241-249 eight capabilities, schemaRevision 1. Re-ran _GatedSchemaHasFiveElements: "All tests passed (18 assertions)". |
| FR-006 | pass | tests/CMakeLists.txt:6-27 krate_demo_fixture_tests, :56 catch_discover_tests; every case tagged [krate-demo][fixture][topic]; gate of record GATE GREEN cases=39. |
| FR-007 | pass | fixture_bundle_test.cpp:135-188 and :190-254; re-ran: "All tests passed (19 assertions in 1 test case)". |
| FR-008 | pass | FixtureSession's first member is ScopedSettingsDirRedirect (fixture_test_support.h:203); the only attached() is at fixture_test_support.cpp:529. |
| FR-009 | pass | No ofstream/fopen/fs::copy in fixture tests; the redirected settings dir is created and removed under temp. |
| FR-010 | pass | No UpdateChecker, VersionLabel or zoom in fixture src/resources; fixture lives under apps/. lint-plugin-editor-baseline: OK - 9 plugins. |
| FR-011 | pass | krate_plugin_set_warnings on core, bundle, probe and tests. Rebuild of krate_demo_fixture_tests in build-asan: exit 0, `grep -c warning` = 0. |
| FR-012 | pass | odr-search.md:122-204: 77 names, 66 with 0 hits, 11 scoped. `node specs/krate-demo-phase3/evidence/odr-names-at-base.mjs a7bcea25`: exit 0, "rows 77", "zero 66". Nit: record cites FixtureHighlight at :100 and IssuerRun at :235; uncommitted edits moved them 1-2 lines. |
| FR-013 | pass | results.md P3-01 (:806-839): candidates (a), (b), (c) implemented and measured (rows-stage2.jsonl, 31 rows); only (a) remains in shared presentation_transport.h:35-60. |
| FR-014 | pass | P3-01: 24 rows, (a) checks 1-8 pass, (b) fails 6 and 8, (c) fails 4. Re-ran _TransportChecks: "All tests passed (202 assertions in 1 test case)". |
| FR-015 | pass | P3-01 (b): connect on a connected controller = kResultFalse; message off the proxy thread kResultFalse / kInternalError; 4096-byte document survives setBinary/getBinary. |
| FR-016 | pass | P3-01 (c): with no IPlugView none of the six editor-independent operations has a route; queryInterface kResultOk before/after attached and after removed(). |
| FR-017 | pass | P3-01 (a): kResultOk on the fixture, kNoInterface 0x80004002 on a plain EditControllerEx1, ref count 1 before and after. Profundum half: lane P PASS 12/12. |
| FR-018 | pass | P3-01 Answer names the choice and each rejection; presentation-api.md '## VST3 transport' (:964). |
| FR-019 | pass | results.md has P3-02 (29 events all on thread ui), P3-13 and P3-14. |
| FR-020 | pass | presentation_transport.h:35-60 IPresentationTransport; adapter body noexcept and catches everything (.cpp:206-208). |
| FR-021 | pass | presentation_controller_adapter.cpp:170-225 step order; Presentation_TransportMalformedRequestIsDocument and _TransportOperationNames pass. |
| FR-022 | pass | Adapter takes no lock; lint-audio-thread-allocations over plugins/shared/src: "OK - 0 hit(s)". |
| FR-023 | pass | adapter .cpp:247-267 and :228-233; Presentation_EventReceiverClearedNeverCalled: "All tests passed (11 assertions)". |
| FR-024 | pass | presentation_wire_codec.h:7-12 std-only includes; plugins/shared/CMakeLists.txt:196 links nlohmann_json PRIVATE. |
| FR-025 | pass | test_presentation_vst3.cpp:759 and :796; "All tests passed (177 assertions)" and "(196 assertions)". |
| FR-026 | pass | presentation_host_adapter.cpp:133-139, :147-149; no plugin-specific names; Presentation_HostAdapterNotSupported: "All tests passed (41 assertions)". |
| FR-027 | pass | host-spike CMakeLists.txt:30-33; presentation_methods.cpp:257, :280, :164 behind KRATE_PRESENTATION_API. |
| FR-028 | pass | P3-07 Answer; lane P "PASS 12/12 checks (kNoInterface, not supported, still processing, listings identical)". |
| FR-029 | pass | presentation_call is On::Ipc (presentation_methods.cpp:278-283); P3-11 Answer: every call entered on the RPC thread, every event on the UI thread. |
| FR-030 | pass | fixture_snapshot.h, fixture_operation_tracker.h:106-123, fixture_ui_dispatcher.h:35-50 bounded queue (512); editor CVSTGUITimer; no Call::later. |
| FR-031 | pass | fixture_provider.cpp:626-715 steps 1-8 in order on the calling thread; apply in onUiTick :1108-1156; _ErrorPrecedence in gate of record. |
| FR-032 | pass | finish() :1091-1102 publishes before the terminal status; _CompletedAfterApplied in gate. |
| FR-033 | pass | finish() :1095-1101, failAtOnce :431-446, resolveAllCancelled :1477-1481; _EventEmission in gate. |
| FR-034 | pass | step() :1042-1052 state events only on change; _NoOpSuccess and _EventEmission in gate. |
| FR-035 | pass | fixture_controller.cpp:555-577; provider clearHiddenSubtree :1327-1358; fixture_state_test.cpp:589. |
| FR-036 | pass | fixture_controller.cpp:579-585, :654-655; fixture_state_test.cpp:549-563. |
| FR-037 | pass | _ResetToDefaults (fixture_state_test.cpp:508) in gate of record. |
| FR-038 | pass | fixture_provider.cpp:576-577; _CompleteState (:371) in gate. |
| FR-039 | pass | fixtureSchema() static (:287-291); _SchemaStableWithAndWithoutEditor in gate. |
| FR-040 | pass | _PresentationDoesNotChangeParameters (fixture_threads_test.cpp:747-800) in gate; by-name run "All tests passed (381 assertions)". |
| FR-041 | pass | fixture_provider.cpp:1173-1178 timeout path; _TimeoutPath in gate; P3-10 ends an expired op operation_timeout. |
| FR-042 | pass | editorUnavailableError :646-647; _EditorUnavailable under ASan: "All tests passed (365 assertions in 1 test case)", 0 ASan lines. |
| FR-043 | pass | fixture_lifecycle_test.cpp:526 inside _EditorUnavailable (passed under ASan and in the gate). |
| FR-044 | pass | fixture_controller.cpp:391-403, :486-495; _DestroyDuringRequests under ASan: "All tests passed (13465 assertions in 1 test case)", 0 ASan lines. |
| FR-045 | pass | onEditorClosing :1503-1518, onEditorOpened :1487-1501; _EditorDestructionCancels (333) and _OperationIdsAcrossEditors (636) passed under ASan. |
| FR-046 | pass | FixtureProvider::shutdown :1520-1529; _ShutdownResolves passed under ASan (124 assertions). |
| FR-047 | pass | _StateRestorationRoundTrip passed under ASan (208 assertions). |
| FR-048 | pass | uiCheck_.checkMutation at every view mutation; FixtureDs7DeltaGuard requires violationDelta==0; negative case _UiThreadCheckDetectsViolation requires 1. |
| FR-049 | pass | _AudioThreadTakesNoPresentationLock requires snapshotAudio==0 and dispatcherAudio==0; negative control passes; lane T p99.9 3.4 us vs bar 7.05 us. |
| FR-050 | pass | fixture_provider.cpp:1179-1185; _CompletedAfterApplied; P3-05. |
| FR-051 | pass | fixture_async_test.cpp _FailurePaths :454, _TimeoutPath :298, _CancelPath :361 in gate (GATE GREEN cases=39). |
| FR-052 | pass | requireStateEqualsViews (fixture_test_support.cpp:695-755) used after operations across lifecycle, popup and end-to-end cases. |
| FR-053 | pass | `check-case-list-and-hashes.mjs --cases`: "PASS 41 of 41 FR-053 case names listed"; "GATE GREEN krate_demo_fixture_tests cases=39 assertions=28599". Six (L) cases carry [lifecycle]. |
| FR-054 | pass | fixture_threads_test.cpp:62-63 (1000 operations, K=64), :563-616; negative control :618-657; isolation test 1 passed. |
| FR-055 | pass | fixture_timing_test.cpp:329 [performance]; lanes.md "LANE-T PASS ... (p99.9 3400 ns, bar 7050 ns)"; P3-06 records/P3-06/result.json. |
| FR-056 | pass | _EndToEndThroughTransport (fixture_transport_test.cpp:299); by-name run "All tests passed (369 assertions in 1 test case)". |
| FR-057 | pass | P3-03 gate on the older build, then I rebuilt build-asan on the current code and ran the six (L) cases: all passed (365/333/636/124/208/13465 assertions), 0 ASan lines. Note: P3-03's Environment still names the older build; asan.json (02:13-02:16) covers current sources. |
| FR-058 | pass | fixture_timer_test.cpp:92 _TimerDrivenCompletionWin32; P3-10: completed in 58 ms, drain on the UI thread. |
| FR-059 | pass | fixture_bundle_test.cpp:256 [.][krate-demo-profundum], allowed root build/krate-demo-probes; lane P PASS; P3-15 kNoInterface + not supported. |
| FR-060 | pass | lanes.md Lane W "PASS ... FR-060 completed"; records/P3-11/lane-w.json. |
| FR-061 | pass | fixture_popup_test.cpp:57-91; isolation test 7 (COptionMenu only in fixture_probe_popups.{h,cpp}). |
| FR-062 | pass | P3-08: (a) blocks (5004.8 ms), (b) does not block (16.5 ms, echo_ui p95 0.600 ms), (c) does not block (3.4 ms). |
| FR-063 | pass | P3-09 judgement.md: platform tooltip cannot be shown without input (FR-063 finding); in-frame tooltip and highlight overlay captured. |
| FR-064 | pass | judgement.md: 12 frames, cropped and whole, SHA-256 and yes/no each; viewed b-popup-cropped.png, generic menu visible. The six *-whole.png frames are untracked. |
| FR-065 | pass | P3-08 and P3-09 entries; presentation-api.md '## Popups, tooltips and highlights' (:1080), rule at :1117-1127 (uncommitted). |
| FR-066 | pass | No stop condition held: (b) does not block, DS8 holds, DS12 holds in both halves. |
| FR-067 | pass | presentation_contract.h:2, :39 kApiVersion {1,0}, :26-27 v1 UUID; std-only includes; isolation target plugins/shared/tests/CMakeLists.txt:145-151. |
| FR-068 | pass | presentation-api.md:3 "Status: v1 (API 1.0)", Versioning, '## Changes from v0' :939, '## VST3 transport' :964, reentrant_call, Proved-by rows. Working tree only. |
| FR-069 | pass | presentation-api.md Threads: DS9 kept unchanged, citing lane T numbers (uncommitted). |
| FR-070 | pass | 15 schemas with `$id urn:krate-demo:presentation:v1:<stem>`; `node --test apps/krate-demo/contracts/presentation/*.test.mjs`: tests 67 pass 67 fail 0; Presentation_ContractMatchesWireSchema "All tests passed (16 assertions)". |
| FR-071 | pass | test_presentation_contract.cpp:1059-1066 incl. FR-071 row; Presentation_VersionNegotiation "All tests passed (64 assertions)". |
| FR-072 | pass | v1.lock.json, lib/lock.mjs, lock.test.mjs; lock.test.mjs 15 pass 0 fail; `lock.mjs`: "lock: holds". All three untracked. |
| FR-073 | pass | presentation_transport.cpp:107-108 static_assert; Presentation_TransportIidMatchesUuid "All tests passed (3 assertions)". |
| FR-074 | pass | v0-remnants.test.mjs: seeded remnants fail in all five trees; "the real tree holds no v0 remnant". |
| FR-075 | pass | `lock: holds`; freeze (T170) is the last build task; its edits are uncommitted. |
| FR-076 | pass | results.md `### P3-01` to `### P3-15` (:806-1039); `check-records.mjs`: "0 error(s), 2 accepted pending". |
| FR-077 | pass | Only P3-12 pending ("Records pending: CI presentation-windows", "Result pending: CI build-windows"); every lane value filled. |
| FR-078 | pass | check-records.mjs rule 10; `--self-test`: "check-records self-test: 55/55 ok". |
| FR-079 | pass | affected-tests.js:48, :231; "affected-tests self-test: 29 checks OK". |
| FR-080 | pass | tidy-changed-files.js:39; "tidy-changed-files self-test: 11 cases OK"; probes dir absent from SCAN_ROOTS. |
| FR-081 | pass | header-consumers.js:40, :134, selfTest() :90-127; "header-consumers self-test: 4 checks OK". |
| FR-082 | pass | run-clang-tidy.ps1:87, :294-302, :324-340; .sh untouched. tidy.md: krate-demo 28 TUs and shared 8 TUs "Warnings: 0". |
| FR-083 | pass | run-cpu-tests.js `--bin` option, SUITE_DIRS entry, fixture left out of DEFAULT_TARGETS; lane T used `--bin build/krate-demo-probes/bin/Release`. |
| FR-084 | pass | lint-option-menu-popup.js:37, :101; "--self-test: OK - 10 cases", "OK - 601 files". |
| FR-085 | pass | Audio lint diff is the export line only, baseline unchanged; response stream allocates once in setStreamSize; "OK - 0 hit(s)", self-test "OK - 24 cases". |
| FR-086 | pass | spec.md:841-853 row and ci.yml agree: presentation-windows at :1726, ON configure :1785, only upload is the shard log. Running it is SC-018. |
| FR-087 | pass | `lint-odr.js`: "OK - 1160 definitions scanned, no cross-file name collisions." |
| FR-088 | pass | tasks.md:38 native targets; CMakeCache.txt:878 ON, :1138/:1141 OFF; phase-tree artefacts present. |
| FR-089 | pass | adapter .cpp:87-91 and :262-266; _SinkReentryRejected "All tests passed (80 assertions)". |
| FR-090 | pass | _AutomationDuringPresentation (fixture_threads_test.cpp:660-744) in gate (GATE GREEN cases=39). |
| FR-091 | pass | presentation-api.md 'Thread rule (Phase 3 DS12, FR-091)' :1048-1054. |
| FR-101 | pass | presentation-api.md:1117-1127 v1 realisation rule (uncommitted). |
| FR-102 | pass | P3-08 (b) does not block; P3-09 b-popup frames "yes"; rule frozen on those results. |
| FR-103 | pass | Checked on the uncommitted tree with build newer than sources. Probe code only inside KRATE_DEMO_FIXTURE_PROBE_POPUPS; probe bundle ships its own resources/probe/editor.uidesc. _GatedSchemaHasFiveElements "All tests passed (18 assertions in 1 test case)"; fixture-isolation.test.mjs "tests 17 pass 17 fail 0"; 'probe.native_popup' found 0 times in KrateDemoFixture.vst3, 0 in the test exe, 1 in KrateDemoFixtureProbe.vst3. |
| FR-104 | pass | adapter .cpp:173-179 kInvalidArgument before any provider call; Presentation_TransportOperationNames "All tests passed (76 assertions)". |
| FR-105 | pass | lane P: Profundum built with -m:2 /nr:false, listings identical, "PASS 12/12 checks"; listings-before/after.json on disk, untracked. |
| FR-106 | pass | No IMessage/IConnectionPoint in fixture src; `--hashes` PASS, six EQUAL (CRLF red fixed by .gitattributes:44 eol=lf); isolation tests 2 and 4-6 pass. |
| FR-107 | pass | Lane scripts read no stdin; busyMachine()/requireTool() preconditions; all three run alone 2026-12-17, PASS. |
| FR-108 | pass | editor_open topmost via SetWindowPos(HWND_TOPMOST), no coordinate in the RPC; output_idx 0 recorded; no input synthesised. |
| FR-109 | pass | KratePresentationApi.cmake:8-11 FATAL_ERROR off Windows; KRATE_PRESENTATION_API=ON only in presentation-windows (ci.yml:1785). FR-109's text still calls build-windows/test-windows "the only CI legs", which predates ruling R-2. |
| FR-110 | pass | CMakeLists.txt:145-146; shared CMakeLists.txt:198; presentation-option test 6 passes (21/21). |
| FR-111 | pass | All presentation targets gated by if(KRATE_PRESENTATION_API); OFF-tree record sc-026-off-tree.txt. |
| FR-112 | pass | Phase tree ON with installs OFF; build/windows-x64-release has no KRATE_PRESENTATION_API entry; build-asan ON with installs OFF. |
| FR-113 | pass | presentation-api.md '## Packaging' :1134; no product plugin source touched. |
| FR-114 | pass | lint-presentation-api-guard: "--self-test: OK - 15 cases", "OK - 889 files"; wired into guard-ci-gates.js and ci.yml. |
| FR-115 | pass | check-presentation-absent.js `--self-test`: "8 cases OK"; positive control exits 1 ("IID (COM order) at offset 3657688"). |
| FR-116 | pass | ci.yml build-windows keeps OFF + absence check; presentation-windows is Windows only; no other job sets the option. CI run pending (P3-12). |
| FR-117 | pass | `fr117-sentence-check.mjs`: "clean: 4 documents", exit 0. |
| FR-118 | pass | presentation-api.md Packaging; lane P loaded Profundum.vst3 by explicit build-tree path. |

### Success criteria

| ID | Verdict | Evidence |
|----|---------|----------|
| SC-001 | pass | Re-baseline triple (integration-close.md:214-224): `system-listing.mjs --compare` listing 4 vs 5 "identical", 4 vs 6 "identical", 6 vs lane P before/after "identical". check-build-warnings: "OK (no warnings in F:/tmp/gate/kd3-tidyfix-build1.log)". Listings 1-3 were disturbed by installs from the perf/build-speed branch (integration-close.md:183-200). |
| SC-002 | pass | "GATE GREEN krate_demo_fixture_tests cases=39 assertions=28599 wall=2.1s workers=7" and "assertions=28524 wall=2.7s" after re-baseline; C++ unchanged since; `--cases`: "PASS 41 of 41". |
| SC-003 | pass | "GATE GREEN shared_tests cases=26 assertions=10280"; Presentation_CodecRoundTripsValidFixtures "177 assertions", Presentation_TransportIidMatchesUuid "3 assertions"; 26 [presentation] cases listed. |
| SC-004 | pass | contracts node tests: tests 67 pass 67; fixture node tests: tests 21 pass 21. lock files untracked (committed set read 52/52). |
| SC-005 | pass | _UiThreadCheckDetectsViolation: `"violationDelta":1`, "All tests passed (7 assertions)"; per-case guard at fixture_test_support.cpp:688-690. |
| SC-006 | pass | _AudioThreadTakesNoPresentationLock "All tests passed (25 assertions)"; negative control "(11 assertions)". |
| SC-007 | pass | asan.json 02:13:25-02:16:20, pass true, Release; "GATE GREEN krate_demo_fixture_tests cases=6 assertions=15119 wall=52.1s"; 0 files with "ERROR: AddressSanitizer"; exe newer than every phase source. |
| SC-008 | pass | Lane T: baselines 4700/3900/4400 ns, barNs 7050, p999Ns 3400, completed 1000, rejected 0, pass true. |
| SC-009 | pass | _TimerDrivenCompletionWin32 "All tests passed (98 assertions)", violationDelta 0; P3-10 completionMs 58 vs deadline 10000. |
| SC-010 | pass | tidy: krate-demo "Files analyzed: 28 ... Warnings: 0", shared "Files analyzed: 8 ... Warnings: 0"; six tool self-tests exit 0. |
| SC-011 | pass | grep for pluginterfaces/public.sdk/vstgui/nlohmann in the contract and codec headers: 0 lines; isolation object built. |
| SC-012 | pending-ci | check-records default exit 0: "ACCEPTED-PENDING P3-12 Records pending: CI presentation-windows", "ACCEPTED-PENDING P3-12 Result pending: CI build-windows", "0 error(s), 2 accepted pending"; `--final` exits 1 on those two rows only. |
| SC-013 | pass | results.md:806-839; rows.jsonl a1-a8 true; (b) b6, b8, FR-015.1, FR-015.2 false; (c) c4 false. |
| SC-014 | pass | lane-p.json "PASS 12/12 checks (kNoInterface, not supported, still processing, listings identical)"; _ProfundumNotSupported `"queryInterface":"0x80004002"`, "All tests passed (15 assertions)". |
| SC-015 | pass | P3-08 verdicts blocks / does not block / does not block; judgement.md yes/no for 12 frames; P3-11 calls on RPC thread, events on ui. |
| SC-018 | pending-ci | Needs the presentation-windows job (ci.yml:1723-1785). Local: check-build-warnings OK, both gates GREEN (39 and 26 cases). lanes.md Lane CI "not run". |
| SC-019 | pass | `spike-headless.mjs --of-record`: "spike-headless: PASS 7/7 checks (apiVersion 1.0, schemas urn:krate-demo:presentation:v1:; DS12 holds)"; hold_ui answered at rxSeq 8 after 3005.6 ms. |
| SC-020 | pass | _GatedSchemaHasFiveElements "(18 assertions)"; probe define only at fixture CMakeLists.txt:31; probe build OK; P3-08 count 7. |
| SC-021 | pass | Presentation_TransportOperationNames "(76 assertions)"; unscoped dispatch sentence absent; scoped form at presentation-api.md:260-262. |
| SC-022 | pass | `--hashes`: "PASS", all six EQUAL; isolation test 2 passes. |
| SC-023 | pass | `git diff a7bcea25 --stat \| grep -cE "run-clang-tidy.sh\|tests/test_helpers/"` = 0; ci.yml hunks only in path filters, detect-changes, build-windows and the new job. |
| SC-024 | pass | presentation-api.md:1080 section holds `setupGenericOptionMenu(true)` (:1119) and the plugin-drawn in-frame tooltip rule (:1122-1123). |
| SC-025 | pass | `cmake -DKRATE_PRESENTATION_API=ON -DWIN32=OFF -DCMAKE_SYSTEM_NAME=Linux -P cmake/KratePresentationApi.cmake`: "KRATE_PRESENTATION_API=ON is Windows-only", exit 1; cache :878 ON in phase tree, 0 entries in release tree. |
| SC-026 | pass | OFF tree (since deleted): "0 matching test cases" for [presentation], 0 of 8 presentation .vcxproj files; OFF logs kd3-e1-off-*.log checked, check-build-warnings OK. ON half re-run: "26 matching test cases", 8 .vcxproj with KRATE_PRESENTATION_API. I could not repeat the OFF listing. |
| SC-027 | pass | "OK - 889 files"; `--self-test` "OK - 15 cases"; wired at guard-ci-gates.js:71-72 and ci.yml:551-552. |
| SC-028 | pass | `--self-test` "8 cases OK"; 9 OFF bundles "no presentation interface IID in 9 bundle(s)"; fixture bundle exits 1 at offset 3657688. CI execution is in the Lane CI list. |
| SC-029 | pass | KRATE_PRESENTATION_API=ON only at ci.yml:1723, :1782, :1785 in presentation-windows; fr117 "clean: 4 documents"; spike-headless.mjs:39 explicit build-tree path. |

### Constraints

| ID | Verdict | Evidence |
|----|---------|----------|
| CC-coordinates | pass | no-input-injection: "0 hit(s)"; no coordinate keys in the 15 wire schemas (scrollFraction is 0..1); editor_open topmost is z-order only. |
| CC-no-ai | pass | no-ai-no-network: "0 hit(s)", self-test "32 cases, 0 failed"; no orchestrator or new dependency in this phase. |
| CC-validate | pass | Not applicable: no demo-file schema, validator or engine exists yet. |
| CC-param-path | pass | No parameter call in the presentation adapter, codec, transport or provider; _PresentationDoesNotChangeParameters "(381 assertions)". |
| CC-threads | pass | Audio lint "OK - 0 hit(s)", self-test "OK - 24 cases"; `--why invokePresentationOperation` prints nothing; lane T p99.9 3400 ns vs 7050 ns. |
| CC-generic | pass | Host-side C++ search for plugin names and element ids found 0 hits. |
| CC-contracts | pass | 15 schemas at v1; Presentation_CodecRejectsOtherMajor "(98 assertions)"; contracts 67/67. Note: lock files and the freeze edit are uncommitted. |
| CC-state | pass | No product plugin changed; lint-plugin-state-paths "OK - 9 plugins, 0 baseline entries left"; editor baseline "OK - 9 plugins". |
| CC-real-setup | pass | Bundle locator refuses the three system roots and out-of-tree paths; both phase trees have installs OFF; lane P "listings identical". |
| CC-warnings | pass | check-build-warnings OK on all post-tidy logs. Across all 33 phase-3 logs it reports one stale warning (catch_decomposer.hpp:346 C4388, g4-build2.log:100) in a TU later recompiled with 0 warnings. |
| CC-lints | pass | lint-serial-test-runs "clean (76 files)", lint-test-scope OK, lint-tidy-scope OK, lint-float-bit-goldens "clean (2305 files scanned)", lint-odr OK. lint-odr does not scan apps/; the hand search covers it. |
| CC-tidy | pass | tidy.md:45-46: 28 TUs and 8 TUs, Errors 0, Warnings 0; no C++ changed since. Not tidied by plan: probes dir and fixture_probe_popups.cpp. |
| CC-lanes | pass | lanes.md registers W, T, P and CI plus the PENDING-CI table; scripts and record directories exist; check-records "0 error(s), 2 accepted pending". |

## Lanes for the main loop

No pending-lane items. Lanes W, T and P ran on 2026-12-17 and read PASS in lanes.md (W: records P3-08, P3-09, P3-11/lane-w.json; T: P3-06/result.json; P: P3-07, P3-15, P3-01/profundum-row.json). Nothing for the user to do first. The main loop need not run {phase: 3, stage: "verify"} for lane results; run it only if the working-tree edits below change anything.

## PENDING-CI list

Proved only by the one pull request into main that the user opens for the whole Krate Demo roadmap. A feature-branch push runs no CI. Nothing here was pushed.

- SC-012 / P3-12: jobs `presentation-windows` (Records) and `build-windows` (Result). Assertion: the records and result fill in from those runs and `check-records.mjs --final` exits 0.
- SC-018: job `presentation-windows` (ci.yml:1726). Assertions: zero-warning build of krate_presentation_vst3, KrateDemoFixture, krate_demo_fixture_tests, shared_tests; positive control exits exactly 1; ci-test-shard passes the fixture and [presentation] cases.
- CI halves of SC-027, SC-028 and SC-029: `build-windows` runs the guard lint and `check-presentation-absent.js` on the product bundles; the ON option appears only in `presentation-windows`.

## Implementation notes

- T001: sc001-listing-1.json records real paths on this machine (user profile name, installed bundle and preset names). Decide before committing the evidence.
- T002: CMake script mode sets WIN32=1 on Windows and hides the -D entry; KratePresentationApi.cmake carries a script-mode-only block so the SC-025 `cmake -P` case works. The FATAL_ERROR condition is unchanged.
- T005: the OFF tree's KRATE_PRESENTATION_API vcxproj grep could not tell the trees apart when written; the define is now emitted by krate_presentation_vst3, and the ON half was re-measured (8 .vcxproj).
- T030, T031: candidate-(a) responder state lived in a file-local table because the frozen header had no members; the off-UI-thread refusal could not be implemented without an accessor. Both files were deleted by T100.
- T040: candidate files were CRLF after checkout; fixed by .gitattributes:44 `eol=lf` so SC-022 hashes hold. Check 8 of (c) prints `createView=null` as a print-order artefact; P3-01 Result says so.
- T041, T160: lint-gate-mirrors-ci.js was green throughout; the "expected red" in tasks.md did not occur.
- T060 / T091: PresentationControllerAdapter inherits IPresentationEventSink privately, so the controller registers it with a C-style cast carrying NOLINT and a C4243 suppression. Making the base public would remove both.
- T061: negotiate-presentation-version.request.min-above-max.json is accepted by Ajv (no schema keyword compares min and max); the test asserts acceptance plus min > max, and only the codec enforces it. The 1e999 response fails on `type`, not `maximum`.
- T080: transport-level rejections (oversize, re-entry) are bare error documents, which decodeActionResponse refuses, so the host adapter reports MalformedResponse for those rather than the inner code.
- T090: tracker has no fields for elementId, action or results, so the provider keeps per-operation notes under its own mutex.
- T091: a real mouse click on a tab or the mode trigger changes views without the provider publishing a snapshot (no hook for user-driven changes). No headless test clicks.
- T092: reported blocked on private access to the drain trigger (needs `friend class FixtureEditor` in controller and provider). _TimerDrivenCompletionWin32 now passes in the gate of record, so it was resolved; no case asserts that Explicit mode creates no timer.
- T100: call threads counted at the controller's two IPresentationTransport entry points, not a provider seam; one build instead of two.
- T110: after `reset {route:"recreate"}` a cached spike adapter keeps the old controller; nothing in SC-019 recreates.
- T130: the spike's `popupReturned` refers to the operation before the open (timer armed before open); lane W decides from log order instead. The spike logs `editor_close`, not `editor_closed`.
- T132: "still processing" is read as P1-01's step-file setup calls; no audio blocks are rendered.
- T151: presentation-wire.test.mjs teeth case needed '(API 1.0)' to '(API 1.1)'; changed in T152. Some C++ comments cite presentation-api.md line numbers that have since moved.
- T161: reported blocked at epoch 0 (CRLF hashes, SC-001 listing 3 differing). Both were later resolved: .gitattributes eol=lf, and the re-baseline triple in integration-close.md:214-224.

## Remaining steps for the human loop

1. Review the working tree and commit the uncommitted and untracked files named above (freeze edits and lock files, FR-103 probe-split edits, odr-names-at-base.mjs, sc-026-off-tree.txt, listings-before/after.json, the six *-whole.png frames), after deciding on sc001-listing-1.json (T001 note).
2. Optionally decide whether P3-03's Environment should name the current ASan build (FR-057 note).
3. The user opens the single roadmap-wide pull request into main; CI then proves SC-012, SC-018 and the CI halves of SC-027, SC-028 and SC-029. CI runs only on that pull request, never per phase.
