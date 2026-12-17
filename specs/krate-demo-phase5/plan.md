# Implementation Plan: Krate Demo Phase 5, Demo Host v1 and the Host Control Protocol

**Spec:** `specs/krate-demo-phase5/spec.md` (DS1 to DS15, FR-001 to FR-150, SC-001 to SC-051, Clarifications Q1 to Q8,
DS6, DS9, DS14 of 2026-12-17).
**Branch:** `feat/krate-demo`. HEAD at writing: `309fec997` (the phase 5 spec draft); the working tree holds the
reviewed spec and an uncommitted `specs/krate-demo/decisions/hosting.md` edit that this plan finishes (G11). The build
stage records its phase base (the parent of Phase 5's first code commit) in `evidence/lanes.md` (FR-134, lane T5).
**Status:** plan, not implemented. Windows only (user ruling 2026-12-15). No product plugin changes. The host, its tests
and the fixture install nothing, so agents build and run them; lanes P5, W5, T5 and CI are never an agent step
(section 10). Six decisions are the user's (section 13); the plan is written to each recommendation.
**Date:** 2026-12-17.

Read for this plan: the spec in full; roadmap Phase 5 (`specs/Krate-demo-roadmap.md:940-999`), Decisions (:46-99),
Architecture (:284-338), Repository Layout (:526-560), Workflow Hand-off (:597-626); plan §7.2 to §8
(`specs/ai_vst_demo_production_system_plan.md:390-517`); `specs/krate-demo/probes/results.md` P1-01, P1-02 (:38-60),
P1-03, P1-06, P1-07, P1-08, P1-10 to P1-13, P1-20 to P1-23, P3-12 (:1002-1008); `specs/krate-demo/decisions/hosting.md`;
the Phase 1 spike `apps/krate-demo/probes/host-spike/` (read, never compiled into the host, FR-001); the Phase 3 fixture
and its tests; the Phase 4 orchestrator package, its lints and `demo-ci.yml`; the repo and SDK files cited below, each
opened this session.

---

## 1. Build order

Each group writes its failing tests first (root `CLAUDE.md` canonical todo list). Lanes are those of
`.claude/workflows/krate-demo-phase.js`: NATIVE (:646-698: header-consumers, a capped build `-m:2 /nr:false`,
`run-gate.js --share 4`, closing `lint-odr` + tidy), ORCH (typecheck, lint, vitest, `node --test`, the two Phase 4
checks) and TOOLING (`node --check`, self-tests, `yaml valid`, the three scope lints).

| Group | Files | Lanes | Proves |
|---|---|---|---|
| G1 contracts | `apps/krate-demo/contracts/host-protocol/**`, `apps/krate-demo/contracts/host-session/**` (the session record and the session marker, PD16), `apps/krate-demo/package.json` (`test:contracts` globs) | orchestrator | SC-026 schema half (FR-080 to FR-089, FR-090 shape, FR-139) |
| G2 fixture DS5 | `apps/krate-demo/fixture-plugin/src/{fixture_processor.h,fixture_processor.cpp,fixture_received_record.h}`, `fixture-plugin/tests/{fixture_test_support.h,fixture_test_access.cpp,fixture_voice_test.cpp,CMakeLists.txt}` | native (`krate_demo_fixture_tests`), orchestrator (`node --test fixture-isolation.test.mjs`) | FR-128, SC-043 |
| G3 host core, no plugin | `apps/krate-demo/host/CMakeLists.txt`, root `CMakeLists.txt`, `host/src/{host_sync.h,host_sync.cpp,spsc_ring.h,host_clock.h,host_log.*,errors.*,protocol.*,rpc_server.*,pipe_transport.*,module_path_guard.*,session_env.*,wav_writer.*,writer_thread.*,ui_dispatcher.*,test_seams.h}`; `host/tests/{CMakeLists.txt,host_test_main.cpp,host_alloc_overrides.cpp,host_test_support.*,host_test_access.cpp,protocol_test.cpp,path_guard_test.cpp,session_env_test.cpp,pipe_transport_test.cpp,wav_test.cpp,sync_test.cpp}`; `host/tests/host-source-rules.test.mjs` | native, orchestrator (`node --test`) | SC-002 (C++), SC-015 source half, SC-017 source half, SC-024 (C++), SC-025 refusal unit, part of SC-023, FR-148 (marker, short names, junctions), PD9 pipe reads |
| G4 session and dump | `host/src/{plugin_session.*,parameter_dump.*,plugin_ui_calls.*,component_handler.*,state_blob.*,preset_loader.*}`, `host/tests/{test_double_plugin.*,scoped_user_profile.h,load_test.cpp,dump_test.cpp,handler_test.cpp,state_test.cpp,preset_test.cpp,settings_test.cpp}` | native | SC-001, SC-003 (gate), SC-012 (gate), SC-013, SC-014, SC-020, SC-034, SC-037, SC-038, SC-049 gate clause |
| G5 process loop, schedule, MIDI, mirror | `host/src/{process_config.*,fixed_param_changes.h,schedule.*,capacity_ledger.*,note_tracker.h,mirror.*,process_loop.*,audio_ring.h}`, `host/tests/{process_test.cpp,schedule_test.cpp,midi_test.cpp,mirror_test.cpp,render_test.cpp,stop_test.cpp,alloc_test.cpp,threads_test.cpp,cycles_test.cpp,null_depth.h}` | native | SC-005 (C++), SC-006 to SC-011 (C++), SC-015, SC-016, SC-017, SC-018, SC-023 (C++), SC-035, SC-036, SC-044, SC-045, SC-046 (C++) |
| G6 window and app | `host/src/{editor_window.*,host_methods.*,host_app.*,app_main.cpp,krate_demo_host.manifest}`, `host/tests/{window_headless_test.cpp,ipc_test.cpp,window_test.cpp}` (`window_test.cpp` hidden) | native | SC-021 headless half, FR-070 to FR-078, FR-150 code (SC-050 is lane W5), DS11 heartbeat during long requests, FR-087 end-of-file shutdown on the UI thread |
| G7 orchestrator host | `apps/krate-demo/src/host/*.ts`, `src/presentation/index.ts`, `tests/unit/host-*.test.ts`, `tests/unit/presentation-adapter.test.ts`, `tests/helpers/{fake-host-core.ts,fake-host.ts,fake-host-process.ts}`, `tests/unit/source-scan.test.ts`, `tests/unit/interfaces.test.ts` | orchestrator | SC-002 (TS), SC-005 to SC-008 (TS), SC-011 (TS), SC-016 (TS), SC-023, SC-024 (TS), SC-028 (TS), SC-029, SC-031, SC-040 to SC-042, SC-044 (TS), SC-046 to SC-049 (TS) |
| G8 real-host opt-in cases | `apps/krate-demo/vitest.host.config.ts`, `tests/host-real/{host-real.test.ts,host-gate-messages.test.ts,host-window.test.ts,host-profundum.adapter.test.ts,real-host-env.ts}`, `package.json` (`test:host`), `tsconfig.json` (`include`) | orchestrator, then native-lane opt-in run (fixture only, and the gate's message logs) | SC-004 (native half), SC-023 (real), SC-025 (1) and (3), SC-026 (gate sessions and real sessions), SC-039, SC-046 (native), SC-047 (native), SC-049 (native), FR-087 over a real pipe |
| G9 hidden Profundum and pacing cases | `host/tests/{profundum_test.cpp,pacing_test.cpp,data/profundum-parameter-ids.json,data/profundum-parameter-ids.md}` | native (build only; the cases are hidden or `[performance]`) | compiles; lanes P5 / T5 run them |
| G10 tools and CI | `tools/{affected-tests.js,tidy-changed-files.js,header-consumers.js,run-clang-tidy.ps1,lint-demo-plugin-names.js,lint-plugin-roster.js}`, `tools/hooks/guard-ci-gates.js`, `.github/workflows/{demo-ci.yml,ci.yml}` | tooling, orchestrator | SC-030, SC-032 self-tests, SC-033 (PENDING-CI) structure |
| G11 records and lanes | `specs/krate-demo/decisions/hosting.md`, `specs/krate-demo/probes/results.md` (P3-12 pointer, P5-01 placeholder), `specs/krate-demo-phase5/evidence/{lanes.md,lane-p5-profundum.mjs,lane-w5-window.mjs,lane-w5-control-rects.json,lane-t5-cpu.mjs,lane-common.mjs}` | tooling (`node --check`) | SC-051; the lane records' paths; SC-022's driver `sc022HostOriginatedChanges` and its rect data (run by lane W5) |
| G12 closing | none (logs under `F:/tmp/gate/krate-demo-phase5/closing/`) | closing: `lint-odr`, tidy on changed files, `git diff --exit-code <phase base> -- tools/run-clang-tidy.sh` (SC-032, DS14), the opt-in vitest real-host run on the fixture, the gate message-log validation (section 8), SC-027 listings of the native lane | SC-026 (gate messages), SC-027 (native lane), SC-032, SC-039 |

G1 to G3 are independent and may run in that order or interleave; G4 needs G3, G5 needs G4, G6 needs G5, G7 needs G1
only (the fake host speaks the schemas), G8 needs G6 and G7, G9 needs G5, G10 needs G3 (the reach tools need the
directory), G11 any time, G12 last.

---

## 2. Plan decisions (PD)

- **PD1, the phase tree.** `build/krate-demo-probes` (Visual Studio 17 2022; `KRATE_PRESENTATION_API:BOOL=ON` cache line
  779, `VSTWORK_BUILD_TESTS:BOOL=ON` :985, `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` :988, `VSTWORK_INSTALL_PRESETS:BOOL=OFF`
  :991, read this session). Its configure command is Phase 3's (`specs/krate-demo-phase3/plan.md:113-116`). Passed to the
  workflow as `args.build_tree = { dir: 'build/krate-demo-probes', configure: <that command> }`. A new target needs one
  reconfigure, which the NATIVE lane does itself (`krate-demo-phase.js`, step 2 text). clang-tidy uses
  `build/windows-ninja` (Ninja, `KRATE_PRESENTATION_API:BOOL=ON` :886, `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` :1146,
  `compile_commands.json` present), regenerated by `cmake --preset windows-ninja` only if it lacks the host TUs.
- **PD2, three targets from one static core, SDK sample sources in their own glue targets.** `krate_demo_host_core`
  (STATIC: every `host/src/*.cpp` except `app_main.cpp`, built with `krate_plugin_set_warnings`), linking
  `krate_demo_host_sdk_glue` (STATIC: `plugprovider.cpp`, `module_win32.cpp`, `memorystream.cpp` and the editorhost
  `window.cpp`, built at the SDK samples' own warning level with `UNICODE`, `_UNICODE`, `_CRT_SECURE_NO_WARNINGS`, never
  `krate_plugin_set_warnings`); `krate_demo_host` (WIN32 executable: `app_main.cpp` + `krate_demo_host_platform_glue`,
  an OBJECT library holding the editorhost `platform.cpp`, which owns `wWinMain`, `platform.cpp:148-160`, with the
  glue's definitions) and `krate_demo_host_tests` (core + tests + its own `main`). This is Phase 1's split
  (`specs/krate-demo-phase1/plan.md` PD1, PD2; `apps/krate-demo/probes/host-spike/CMakeLists.txt:4-12`, where one
  OBJECT library holds all five files; here `platform.cpp` is split off so the tests never link `wWinMain`): `window.cpp`
  calls the `CreateWindowEx` macro with a `WCHAR*` class name, so it needs `UNICODE`, and the SDK compiles its own
  samples with `_CRT_SECURE_NO_WARNINGS` (Phase 1 PD2, `SMTG_PlatformToolset.cmake:76-78`); CI already builds the same
  files in `editorhost` at zero warnings. The repo posture `/W4 /permissive-` (`cmake/KratePlugin.cmake:440-450`)
  applies only to the host's own sources, which the spike proved compile clean against the SDK headers at that level
  (`host-spike/CMakeLists.txt:25`). `platform.cpp` stays an OBJECT library, as in the spike (:5-6), so its `wWinMain`
  is linked into the exe and never into the tests. `window.cpp` is self-contained (it uses `User32Library` /
  `ShcoreLibrary` from `window.h:104`, :143), so tests open real windows without `platform.cpp`. No file is built twice
  with different definitions, so the exe and the tests run the same object code (FR-078's hook lives in `tests/`,
  PD12). Nothing in the core names `IPlatform` (defined in `platform.cpp`, absent from the tests): `HostApp` receives its
  quit function from `app_main.cpp` (section 3.20).
- **PD3, method names of protocol v1** (FR-089, "names fixed by the plan stage"): `host.capabilities`, `host.ping`,
  `plugin.load`, `plugin.unload`, `plugin.listParameters`, `process.configure`, `process.start`, `process.stop`,
  `process.stats`, `param.set`, `param.get`, `schedule.upload`, `schedule.clear`, `transport.panic`, `preset.load`,
  `state.capture`, `state.apply`, `state.reset`, `editor.open`, `editor.close`, `window.focus`,
  `window.setContentScale`, `window.setSize`, `window.info`, `window.setTheme`, `host.shutdown` (26). Notifications:
  `host.ready`, `host.heartbeat`, `host.log`, `schedule.applied`, `plugin.edit`, `plugin.restart`, `editor.closed`,
  `host.error`, `host.exiting` (9).
- **PD4, host-owned fixed-capacity parameter changes.** The SDK's `ParameterValueQueue` reserves 5 points
  (`parameterchanges.cpp:26`), `addPoint` grows its vector past that (:68-91), and `addParameterData` `emplace_back`s a
  new queue when its pool is exhausted (:155-183; the pool is filled by `setMaxParameters`, :114-121). The host
  therefore implements `IParameterChanges` / `IParamValueQueue` itself over arrays sized at `process.configure`
  (`fixed_param_changes.h`, section 3.11): `maxParams = dump size`, `maxPointsPerBlock` per parameter (default 32,
  configurable 6..256). Events use the SDK `EventList` with `setMaxSize(maxEventsPerBlock)` at configure
  (`eventlist.cpp:39-50`; `addEvent` refuses when full, :64-72; default 512). The spike's 5-point rule
  (`process_loop.cpp:374-400`) is replaced, not copied.
- **PD5, capacity is validated without the block grid.** While stopped the next run's `startSample`, and so the block
  grid, is unknown (FR-143). The IPC thread therefore validates per parameter that no window of `blockSize` consecutive
  samples holds more than `maxPointsPerBlock - 1` scheduled points (one slot is kept for a live set, PD6), and for events
  that no such window holds more than `maxEventsPerBlock / 2` scheduled events (the other half is kept for panic
  note-offs and FR-053's inserted note-offs). Windows are checked over all
  entries of the current run or queue (`CapacityLedger`, section 3.12). A violation refuses the whole upload with
  `block_capacity_exceeded` and the first offending entry's index; any block alignment then fits. The window width and
  both limits come from the configuration, so a `process.configure` while stopped that changes `blockSize`,
  `maxPointsPerBlock` or `maxEventsPerBlock` re-runs the ledger over every queued batch with the new values and is
  refused whole (`block_capacity_exceeded`, `data.uploadId`, `data.index`, configuration unchanged) when one no longer
  fits (section 3.15). Tests: `KrateDemoHost_RefusesUploadOverCapacity`, `KrateDemoHost_RefusesUploadTooCloseDuringRun`,
  `KrateDemoHost_ConfigureRevalidatesQueue` (section 7.1).
- **PD6, live points.** (Spec B-4: a stopped `state.capture` first flushes the held points to the processor with a
  zero-sample `process`; `state.apply`, `state.reset` and `preset.load` drop them. Spec B-7: a `param.set` point carries a
  token; the fold that takes it writes its block index for that token, and the UI thread waits for it, at most one
  block period, before replying; such a point never goes to the pending slot.) `param.set` and the handler's `performEdit` go to the audio thread through an SPSC ring (UI to
  audio, capacity 1024 at configure). The audio thread folds every live point of one parameter received for one block
  into one point at offset 0 (the last value wins), placed before the block's scheduled points; scheduled entries of one
  sample keep their upload order (FR-034). A full live ring is impossible to reach from one UI thread between two blocks
  of the configured size without the UI thread outrunning the audio thread by 1024 calls; if it happens the UI thread
  holds the extra values in a per-parameter pending slot and retries on its next drain (never the audio thread). The
  UI thread is the ring's only producer: a `performEdit` the plugin makes on any other thread is marshalled or
  recorded as section 3.17 says, never pushed from that thread.
- **PD7, ramp density** (FR-103: "the plan stage fixes the point density above one per block"). Step
  `s = min(blockSize, max(64, ceil(blockSize / 16)))` samples: 32 at block 32 (one per block), 64 at 256 (four per
  block), 256 at 4096 (sixteen per block). Points at `start, start + s, start + 2s, ...` and always one at exactly
  `start + L` with exactly the target. At most `ceil(blockSize / s) + 1 ≤ 17` points per block per parameter, inside
  PD4's default 32. `rampPointStep(blockSize)` in `transitions.ts` is the one implementation.
- **PD8, threads.** `ui` (the editorhost `GetMessage` loop in the exe, `platform.cpp:108-134`; a `TestUiThread` loop in
  tests), `audio` (created at `process.start`, joined at `process.stop`), `ipc` (stdin poll, request dispatch, stdout
  writes, heartbeat), `writer` (drains the audio log ring and the audio ring, writes the WAV, triggers mirror drains). Each
  names itself with `SetThreadDescription` and `sync::setThisThreadRole`. The audio thread never posts, signals or
  writes stdout: the writer thread polls every 1 ms and, when the mirror queue or a dirty slot holds work and no drain is
  pending, posts one `drainMirror` closure to the UI thread (an atomic flag gates repost).
  **The IPC thread never blocks.** Its loop (poll stdin, dispatch, heartbeat) runs every handler to completion without
  waiting on another thread: a request whose work takes longer (`process.start`, `process.stop`, `transport.panic`
  while processing) records a pending continuation `{method, id, startedNs}` and returns to the loop; the thread that
  finishes the last step sends the reply (section 3.15). So `host.heartbeat` keeps its 250 ms period through a 10 s stop
  tail, and DS11 rule (1) can only fire on a host that is really stuck. The synchronisation wrapper counts every blocking
  wait on the IPC thread (`ipcWaits`, section 3.2); the loop's own idle poll is not one. A case that issues a long stop
  proves it (`KrateDemoHost_HeartbeatContinuesDuringLongStop`, section 7.1).
- **PD9, IPC transport.** Node gives the child three pipes (spawn `stdio` default, spec external references). The IPC
  thread polls stdin with `PeekNamedPipe` and reads with `ReadFile` only the bytes available, so it never blocks and can
  emit `host.heartbeat` every 250 ms from the same loop (DS11). `ERROR_BROKEN_PIPE` is end of file (FR-087). A stdin that
  is not a pipe (`GetFileType != FILE_TYPE_PIPE`) refuses the start with exit 2 (usage). `PipeTransport` takes its two
  handles in its constructor (production: `GetStdHandle(STD_INPUT_HANDLE)` / `STD_OUTPUT_HANDLE`), so
  `pipe_transport_test.cpp` drives it over a `CreatePipe` pair: a line split across two writes, a line over 64 KiB, a
  broken pipe read as end of file, a non-pipe handle refused. Host-session tests drive the server through an in-memory
  `LineTransport`; the real stdin end-of-file path runs in `host-real.test.ts` (section 7.4).
- **PD10, the synchronisation wrapper is `host/src/host_sync.h`** (FR-124 "its name fixed by the plan"), with
  `host_sync.cpp`. The controller / view call wrapper is `host/src/plugin_ui_calls.{h,cpp}`. The audio-loop TUs of FR-125
  are `process_loop.cpp`, `schedule.cpp` (the audio-side cursor), `mirror.cpp`, `fixed_param_changes.h`, `audio_ring.h`,
  `spsc_ring.h`, `note_tracker.h`, `host_log.cpp` (the audio ring writer half), `host_sync.cpp`.
- **PD11, the monitor-scale guard is a window subclass.** The editorhost window handles `WM_GETDPISCALEDSIZE` by
  forwarding the offered scale to `onContentScaleFactorChanged` and `WM_DPICHANGED` by applying the suggested rectangle
  (`window.cpp:184-205`, :208-221). The host installs `SetWindowSubclass` on its editor window's HWND (from
  `Window::getNativePlatformWindow`, `window.cpp:290-292`) on the UI thread ("You cannot use the subclassing helper
  functions to subclass a window across threads", https://learn.microsoft.com/en-us/windows/win32/api/commctrl/nf-commctrl-setwindowsubclass,
  updated 2024-02-22; `comctl32.lib`, Comctl32 5.8 or later). Its subclass procedure answers `WM_GETDPISCALEDSIZE` with
  the window size for the view's `getSize` at the new DPI (`AdjustWindowRectExForDpi`) and `WM_DPICHANGED` (wParam
  LOWORD = new X DPI, lParam = suggested RECT, return 0; https://learn.microsoft.com/en-us/windows/win32/hidpi/wm-dpichanged,
  updated 2025-07-16) by logging `{offeredDpi, offeredScale = dpi / 96}`, storing the offer for `window.info`, and
  resizing the client area to the view's `getSize` with `SetWindowPos` (`SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE`);
  neither message reaches the editorhost procedure, so nothing calls `setContentScaleFactor` (FR-150). The host's
  `IWindowController::onContentScaleFactorChanged` (called by `Window::show`, `window.cpp:255-260`) only logs.
- **PD12, test seams.** The core holds `TestSeams` (section 3.20): atomic function pointers and flags, default null, set
  only through `HostTestAccess`, a struct the core declares a friend of and defines nowhere; `tests/host_test_access.cpp`
  defines it (the fixture's `FixtureTestAccess` pattern, `fixture_test_seams.h`). No parameter, environment variable,
  command-line argument or protocol field reaches a seam. FR-078's `WM_CLOSE` / `WM_DPICHANGED` hook is test code that
  reads the HWND through `HostTestAccess` and runs `SendMessageW` on the UI thread (posted through the test UI loop), so
  no `krate_demo_host` build contains it.
- **PD13, the fixture's received record is read across the bundle boundary through `FixtureTestAccess`.** The host
  tests link `krate_demo_fixture_core` and compile `fixture-plugin/tests/{fixture_test_access.cpp,fixture_test_support.cpp}`
  for the accessor; the bundle's processor is reached by `static_cast<FixtureProcessor*>(IComponent*)` after the test
  checks the loaded class ID equals `kFixtureProcessorUID` (`fixture_ids.h:19`). The record starts with a magic and a
  layout version, both asserted before any read, so a layout mismatch fails loudly (risk R4).
- **PD14, the adapter validates every message where it reads it.** `src/host/schemas.ts` compiles every
  `contracts/host-protocol/*.schema.json` with `Ajv2020` (strict) once per process; the client treats a message that
  fails as a contract failure of the same kind as FR-082's: it kills the host, rejects pending calls with
  `host_protocol_violation`, and records outcome `version_mismatch` with `endReason` `"protocol_violation: <instance
  path> <Ajv message>"` (FR-091's `version_mismatch` is "the adapter killed the child on FR-082", and FR-082 is the
  adapter refusing a host whose messages break the contract; `crashed` would misstate a kill the adapter requested).
  A seventh outcome is the alternative (section 13, D-6). The session record carries `endReason` for every outcome the
  adapter caused (`version_mismatch`, `hung`, `killed`; section 4), so FR-082's "records the reason" has a field. The
  host validates requests by hand in C++ (field by field, `-32602` with the JSON pointer path).
  `KrateDemoHost_MessagesMatchContractFixtures` is a fast key-set smoke check only; SC-026's "every message the gate's
  host sessions wrote validates" is proved by Ajv over the gate's message logs (section 8, `host-gate-messages.test.ts`).
- **PD15, the session record schema lives at `apps/krate-demo/contracts/host-session/host-session.schema.json`** (spec
  Contracts: "location per plan"), beside its fixtures and `host-session-contract.test.mjs`.
- **PD16, the settings directory and its marker.** `fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-session-'))`
  holding `.krate-demo-session` (JSON `{ "schemaVersion": 1, "createdEpochSeconds": n, "adapterPid": n }`). The host
  accepts `APPDATA` and `USERPROFILE` only when each is a directory whose base name starts `krate-demo-session-`, lies
  directly under one of the process's temp roots and holds a marker that passes the marker contract (exit 6, one stderr
  line, FR-148). **Both sides are resolved by one function, `resolvePath`:** `GetFullPathNameW`, then
  `CreateFileW(..., FILE_FLAG_BACKUP_SEMANTICS)` + `GetFinalPathNameByHandleW(FILE_NAME_NORMALIZED)` (long names, junctions
  followed), then the `\\?\` prefix stripped; the comparison is `CompareStringOrdinal(..., TRUE)`. The temp roots are
  `resolvePath(GetTempPathW())`, `resolvePath(%TEMP%)` and `resolvePath(%TMP%)` (each when set and existing): Node's
  `os.tmpdir()` reads `TEMP` before `TMP` on Windows (`lib/os.js` `tmpdir()`,
  https://github.com/nodejs/node/blob/v24.x/lib/os.js), while `GetTempPathW` checks `TMP` first, then `TEMP`, then
  `USERPROFILE` (https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-gettemppathw, "Remarks",
  updated 2025-07-01), so
  the check does not depend on which of the two is set or on their order, and a root given as an 8.3 short name
  (GitHub's `windows-2022` runners set `TEMP` to `C:\Users\RUNNER~1\AppData\Local\Temp`) resolves to the same long path
  as the candidate's parent. The marker is the versioned contract `urn:krate-demo:session-marker:v1` (section 4): the
  adapter validates it with Ajv before writing it, the host checks the same fields by hand (`schemaVersion` = 1,
  `createdEpochSeconds` and `adapterPid` non-negative integers, no other key). The check is
  `checkSessionDirectories(appData, userProfile, tempRoots)` with an environment-reading wrapper, so
  `session_env_test.cpp` drives it without touching the process environment. The spike's rule (`spike_app.cpp:94-160`:
  APPDATA's parent named `krate-demo-appdata-*` with `.krate-demo-probe-appdata`) is the model; the names are new so a
  probe directory is never accepted.
- **PD17, opt-in vitest cases live outside the default include.** `demo-ci.yml`'s vitest step fails on any skipped test
  (its count script, `numPendingTests + numTodoTests`). Opt-in files are therefore not skipped but not collected:
  `tests/host-real/*.test.ts` run only through `vitest.host.config.ts` (`npm run test:host`), and each file throws at
  collection when its environment variables are missing, so a lane that forgot them fails instead of passing empty.
- **PD18, defaults** (FR-025, FR-039, FR-112 "the plan fixes the default"): `wavRingBlocks` = blocks covering 2 s at the
  configured rate and block size (`ceil(2 · sr / bs)`, minimum 1); `mirrorCapacity` 4096 entries; `maxPointsPerBlock` 32;
  `maxEventsPerBlock` 512; `liveRingCapacity` 1024; `maxBatchesPerRun` 256 uploads; heartbeat 250 ms; adapter timeouts
  2000 ms, 30 000 ms for `plugin.load`, `state.apply`, `state.reset`, `preset.load`, `editor.open`, `editor.close`,
  `process.stop`, `host.shutdown` (the last two because stop runs tail blocks, up to 10 s, FR-027).
- **PD19, the native CI job is `native-windows`** in `demo-ci.yml` (SC-033 "the plan names it").
- **PD20, the host's own version** is the CMake compile definition `KRATE_DEMO_HOST_VERSION="0.1.0"`, reported in
  `host.ready` and `host.capabilities`; the record's host SHA-256 identifies the binary.

---

## 3. Module-by-module design

Namespace `Krate::DemoHost` for every C++ class. "Thread" is where the code runs; every function not marked runs on the
thread its section names. Error model in C++: no exception crosses a module boundary; fallible calls return
`Outcome<T>` (section 3.3), and an exception escaping a request handler is caught in `rpc_server.cpp` and answered
`-32603` with `host.error` logged.

### 3.1 `host/CMakeLists.txt` and root wiring (FR-130, FR-131)

Root `CMakeLists.txt:687-689` today:
```cmake
if(KRATE_PRESENTATION_API)
    add_subdirectory(apps/krate-demo/fixture-plugin)
endif()
```
gains `add_subdirectory(apps/krate-demo/host)` after the fixture line (the tests need the fixture targets). The spec
cites :674-676; the block moved to :687-689.

```cmake
# Krate Demo host (specs/krate-demo-phase5 FR-130). Windows only, KRATE_PRESENTATION_API=ON only, installs nothing.
set(_sdk "${vst3sdk_SOURCE_DIR}")
set(_eh  "${_sdk}/public.sdk/samples/vst-hosting/editorhost/source")

# SDK sample sources at the SDK samples' own warning level and definitions (PD2; Phase 1 PD2). Never
# krate_plugin_set_warnings: window.cpp calls CreateWindowEx with a WCHAR* class name (UNICODE), and the SDK builds its
# samples with _CRT_SECURE_NO_WARNINGS (SMTG_PlatformToolset.cmake:76-78).
add_library(krate_demo_host_sdk_glue STATIC
    ${_sdk}/public.sdk/source/vst/hosting/plugprovider.cpp
    ${_sdk}/public.sdk/source/vst/hosting/module_win32.cpp
    ${_sdk}/public.sdk/source/common/memorystream.cpp
    ${_eh}/platform/win32/window.cpp)
target_include_directories(krate_demo_host_sdk_glue PUBLIC ${_eh})
target_compile_definitions(krate_demo_host_sdk_glue PUBLIC UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(krate_demo_host_sdk_glue PUBLIC sdk_hosting)
target_compile_features(krate_demo_host_sdk_glue PUBLIC cxx_std_20)

# platform.cpp owns wWinMain: an OBJECT library linked into the exe only, never into the tests (the spike's reason).
add_library(krate_demo_host_platform_glue OBJECT ${_eh}/platform/win32/platform.cpp)
target_link_libraries(krate_demo_host_platform_glue PUBLIC krate_demo_host_sdk_glue)

# The host's own sources: the repo warning posture (/W4 /permissive-, cmake/KratePlugin.cmake:440-450).
add_library(krate_demo_host_core STATIC
    src/host_sync.cpp src/host_log.cpp src/errors.cpp src/protocol.cpp src/rpc_server.cpp src/pipe_transport.cpp
    src/module_path_guard.cpp src/session_env.cpp src/wav_writer.cpp src/writer_thread.cpp src/ui_dispatcher.cpp
    src/plugin_session.cpp src/parameter_dump.cpp src/plugin_ui_calls.cpp src/component_handler.cpp
    src/state_blob.cpp src/preset_loader.cpp src/process_config.cpp src/schedule.cpp src/capacity_ledger.cpp
    src/mirror.cpp src/process_loop.cpp src/editor_window.cpp src/host_methods.cpp src/host_app.cpp)
target_include_directories(krate_demo_host_core PUBLIC src)
target_link_libraries(krate_demo_host_core PUBLIC krate_demo_host_sdk_glue nlohmann_json::nlohmann_json comctl32 bcrypt)
target_compile_definitions(krate_demo_host_core PUBLIC KRATE_DEMO_HOST_VERSION="0.1.0")
krate_plugin_set_warnings(krate_demo_host_core)

add_executable(krate_demo_host WIN32 src/app_main.cpp src/krate_demo_host.manifest)
target_link_libraries(krate_demo_host PRIVATE krate_demo_host_core krate_demo_host_platform_glue)
krate_plugin_set_warnings(krate_demo_host)
if(VSTWORK_BUILD_TESTS)
    add_subdirectory(tests)
endif()
```
The exact source list of the spike's glue (`krate_demo_spike_sdk_glue`: plugprovider, module_win32, memorystream,
editorhost platform and window) is the model; whether `sdk_hosting` already holds `plugprovider.cpp`, `hostclasses.cpp`,
`parameterchanges.cpp`, `eventlist.cpp`, `processdata.cpp` and `vstpresetfile.cpp` is checked at G3 against the SDK's
`public.sdk/CMakeLists.txt` and only the missing ones are listed (a duplicate symbol is a link error, not silent). No
`ws2_32`: the spike linked it, the no-AI check forbids socket headers in `apps/krate-demo/host/`
(`tools/lint-demo-no-ai.js:63`). `bcrypt` is for SHA-256 (`BCryptHash`, section 3.9). The manifest file declares
`Microsoft.Windows.Common-Controls` 6.0.0.0 (FR-077; the spike used `#pragma comment(linker, "/manifestdependency:...")`,
`spike_app.cpp:32`; the plan keeps the same pragma in `app_main.cpp` instead of a `.manifest` file if MSVC's merge of a
listed `.manifest` source warns; either way SC-039 reads the embedded XML). No `install()` and no copy step: nothing
leaves the build tree.

### 3.2 `host_sync.h` / `host_sync.cpp`: thread roles, the wrapper, the seam counters (FR-004, FR-029, FR-124)

The only host file that names a standard or Win32 synchronisation primitive or a blocking wait (FR-124 list).
```cpp
namespace Krate::DemoHost::sync {
enum class ThreadRole : std::uint8_t { Other, Ui, Audio, Ipc, Writer };
void setThisThreadRole(ThreadRole role, const wchar_t* name) noexcept;   // + SetThreadDescription
[[nodiscard]] ThreadRole thisThreadRole() noexcept;                       // thread_local
[[nodiscard]] const char* roleName(ThreadRole) noexcept;                  // "ui" "audio" "ipc" "writer" "other"

class Mutex {                     // lock() on the audio thread increments audioWaits before locking
public:  void lock(); void unlock() noexcept; bool try_lock() noexcept;
private: std::mutex mutex_;
};
using Lock = std::unique_lock<Mutex>;

class Event {                     // set / wait, counted on the audio thread
public:  void set(); void reset(); void wait(); bool waitFor(std::chrono::milliseconds timeout);
private: Mutex mutex_; std::condition_variable_any cv_; bool signalled_ = false;
};
void sleepFor(std::chrono::microseconds d);                               // counted on the audio thread

// Audio-thread pacing only (FR-022): waits on a timer, never on another thread (FR-029), so NOT counted.
class PacingTimer {
public:  PacingTimer();  ~PacingTimer();                                  // CreateWaitableTimerExW(HIGH_RESOLUTION)
         void waitUntil(std::int64_t steadyNs) noexcept;                  // SetWaitableTimer + WaitForSingleObject
private: void* handle_ = nullptr;
};

// The IPC loop's idle poll (PD8): the one wait on the ipc thread that is not counted.
void ipcIdlePoll(std::chrono::milliseconds d);

struct SeamCounts { std::uint64_t offUiCalls = 0; std::uint64_t audioWaits = 0; std::uint64_t ipcWaits = 0; };
[[nodiscard]] SeamCounts seamCounts() noexcept;
void resetSeamCounts() noexcept;
void noteOffUiCall(const char* what) noexcept;   // called by plugin_ui_calls.cpp
void joinThread(std::thread&);                   // counted as a wait on the audio and ipc threads
}
```
`Event::wait`, `Event::waitFor`, `sleepFor` and `joinThread` increment `ipcWaits` when called on the ipc thread, as they
increment `audioWaits` on the audio thread (PD8: the IPC thread never blocks); `Mutex::lock` is not counted on the ipc
thread (the write and busy mutexes guard a few field copies). Every `HostSessionFixture` teardown CHECKs all three
counters at 0. Counters are process-wide `std::atomic<std::uint64_t>` (FR-124: per process, reset at each fixture start). `PacingTimer`
is the spike's `waitUntilNs` (`process_loop.cpp:80-110`: `CreateWaitableTimerExW(CREATE_WAITABLE_TIMER_HIGH_RESOLUTION)`
then `WaitForSingleObject`) moved behind the wrapper. Thread: any.

### 3.3 `errors.h` / `errors.cpp`: names and codes (FR-084)

```cpp
enum class HostErrorName : std::uint8_t { ProtocolVersionMismatch, ModulePathRefused, ModuleLoadFailed, ClassNotFound,
  NoPluginLoaded, PluginAlreadyLoaded, UnknownParameter, ValueOutOfRange, ParameterReadOnly, RampNotAutomatable,
  UnsupportedEventType, NoEventBus, ScheduleInPast, BlockCapacityExceeded, NotProcessing, ProcessingActive,
  PresetRefused, EditorUnavailable, Unsupported, InvalidConfiguration };
struct HostError { HostErrorName name; std::string message; std::string path; nlohmann::json data = nlohmann::json::object(); };
struct RpcError  { int code; std::string message; nlohmann::json data; };          // reserved codes too
template <class T> struct Outcome { std::optional<T> value; std::optional<HostError> error; /* ok(), take() */ };
[[nodiscard]] int codeOf(HostErrorName) noexcept;          // the table below
[[nodiscard]] std::string_view nameOf(HostErrorName) noexcept;
```

| Code | `data.name` | Code | `data.name` |
|---|---|---|---|
| -32001 | `protocol_version_mismatch` (`data.expected`, `data.got`) | -32011 | `unsupported_event_type` |
| -32002 | `module_path_refused` (`data.root`) | -32012 | `no_event_bus` |
| -32003 | `module_load_failed` (`data.reason`: `Module::create`'s text) | -32013 | `schedule_in_past` (`data.index`, `data.sample`, `data.loopSample`) |
| -32004 | `class_not_found` | -32014 | `block_capacity_exceeded` (`data.index`, `data.limit`) |
| -32005 | `no_plugin_loaded` | -32015 | `not_processing` (reserved; no host method answers it, FR-084) |
| -32006 | `plugin_already_loaded` | -32016 | `processing_active` |
| -32007 | `unknown_parameter` (`data.id`) | -32017 | `preset_refused` (`data.reason`: `missing`, `unreadable`, `foreign_class`, `not_vstpreset`, `load_failed`) |
| -32008 | `value_out_of_range` | -32018 | `editor_unavailable` |
| -32009 | `parameter_read_only` | -32019 | `unsupported` |
| -32010 | `ramp_not_automatable` (`data.transition`) | -32020 | `invalid_configuration` |

Every host error carries `data.name` and `data.path` (a JSON pointer into the request, e.g. `/params/entries/3/value`).
JSON-RPC reserved codes (https://www.jsonrpc.org/specification): -32700 parse error (and then a framing error, FR-054:
the IPC thread posts the shutdown chain of section 3.20 with reason `framing_error` to the UI thread, which panics,
stops, unloads, writes `host.exiting {reason: "framing_error"}` and quits; exit 0), -32600 invalid request (missing `jsonrpc`,
`id` of a wrong type), -32601 unknown method, -32602 invalid params (a missing `transition`, SC-005), -32603 internal.

### 3.4 `protocol.h` / `protocol.cpp`: framing and the method table (FR-080 to FR-089)

```cpp
inline constexpr int kProtocolMajor = 1;
enum class On : std::uint8_t { Ipc, Ui };
struct MethodSpec { std::string_view name; On thread; bool needsPlugin; };
[[nodiscard]] std::span<const MethodSpec> methodTable() noexcept;            // the 26 of PD3, in that order
struct Request { nlohmann::json id; std::string method; nlohmann::json params; };
[[nodiscard]] std::variant<Request, RpcError> parseRequestLine(std::string_view line);   // checks jsonrpc, protocol
[[nodiscard]] std::string responseLine(const nlohmann::json& id, const nlohmann::json& result);
[[nodiscard]] std::string errorLine(const nlohmann::json& id, const RpcError& error);
[[nodiscard]] std::string notificationLine(std::string_view method, const nlohmann::json& params);
```
Every emitted object holds `"jsonrpc": "2.0"` and `"protocol": 1`. `parseRequestLine` answers a request whose
`protocol` is not 1 with -32001 (`data.expected = 1`, `data.got`) and the server keeps running (FR-082). A
notification from the client (no `id`) is ignored and logged (JSON-RPC: a notification gets no reply). Lines are
`\n`-terminated UTF-8; a trailing `\r` is dropped. Maximum line length 64 MiB (a `state.apply` carries base64 state);
longer is a framing error.

**IPC-thread methods** (FR-086): `host.capabilities`, `host.ping`, `process.stats`, `schedule.upload`,
`schedule.clear`, and the first step of `transport.panic`, `process.start` and `process.stop` (these touch no
controller or view). None of them waits (PD8). The rest of those three runs as a continuation, and the thread that
finishes the last step sends the reply:

| Method | IPC step (returns to the loop at once) | Continuation | Replied by |
|---|---|---|---|
| `process.start` | parse `wavPath` / `startSample`; record the pending start | posted to UI: re-check the run state (UI owns it), check every queued entry against `startSample` and the current dump, `setActive(true)`, `setProcessing(true)`, hand the batches over, open the WAV through the writer, start the audio thread | UI |
| `process.stop` | refuse when not running; set the stop request (release); record the pending stop | audio: note-offs, tail blocks, then `audioDone` (release) and the thread returns; writer: sees `audioDone`, drains the rings, finalises the WAV, posts to UI; UI: `joinThread(audio)` (already returned), `setProcessing(false)`, `setActive(false)`, final mirror drain | UI |
| `transport.panic` | stopped: reply `{released: []}` at once; processing: set the panic flag, record the pending panic | audio: next block emits the note-offs and pushes the released list, then an end marker, onto the audio-to-ipc ring (section 3.13) | IPC loop, on the iteration that pops the end marker |

While a continuation runs, the heartbeat keeps its period and the request is covered by DS11 rule (3) with its own
timeout (PD18: 30 s for `process.stop`); the UI steps mark `uiBusyWith` as every UI method does. A second
`process.start` / `process.stop` / `transport.panic` while one of the same kind is pending is refused
`processing_active` (start) or is answered with the pending one's result when it completes (stop, panic).
**UI-thread methods**: every other.

### 3.5 Request / response / notification payloads (protocol v1)

Envelope examples:
```json
{"jsonrpc":"2.0","protocol":1,"id":7,"method":"param.set","params":{"id":0,"value":0.5}}
{"jsonrpc":"2.0","protocol":1,"id":7,"result":{"id":0,"value":0.5,"block":12,"sample":3072}}
{"jsonrpc":"2.0","protocol":1,"id":8,"error":{"code":-32008,"message":"value 1.5 is outside [0, 1]","data":{"name":"value_out_of_range","path":"/params/value"}}}
{"jsonrpc":"2.0","protocol":1,"method":"host.heartbeat","params":{"seq":41,"nowNs":"10250000000","audioBlock":2001,"uiPumpNs":"10249100000","uiBusyWith":null}}
```
Nanosecond times and 64-bit counters are decimal strings (JSON numbers above 2^53 lose precision in JavaScript).

| Method | `params` | `result` |
|---|---|---|
| `host.capabilities` | `{}` | `{hostVersion, methods[26], midi: {supported: ["noteOn","noteOff"], unsupported: ["controlChange","pitchBend"]}, sampleRates: [44100,48000,88200,96000,176400,192000], blockSize: {min: 32, max: 4096}, pacing: ["realtime","unpaced"], presentation: {rung: 1}}` |
| `host.ping` | `{}` | `{nowNs, audioBlock, uiPumpNs}` |
| `plugin.load` | `{path: abs .vst3, classId?: 32-hex}` | `{classInfo: {name, vendor, version, sdkVersion, category, classId, controllerClassId}, parameterCount, tailSamples: string, latencySamples, buses: {audioInputs: [{name, channels}], audioOutputs: [...], eventInputs: n}, setupCalls: [{call, result: int, resultName, thread}]}` |
| `plugin.unload` | `{}` | `{steps: [{step, thread}]}` |
| `plugin.listParameters` | `{}` | `{parameters: [{index, id, title, shortTitle, units, stepCount, defaultNormalizedValue, unitId, flags, canAutomate, isReadOnly, isWrapAround, isList, isHidden, isProgramChange, isBypass, value, valueString, valueStrings?: string[], valueStringsOmitted?: true}]}` (DS13) |
| `process.configure` | `{sampleRate?, blockSize?, channels?: "stereo"\|"mono", tempo?: 20..999, timeSignature?: {numerator 1..32, denominator 1\|2\|4\|8\|16\|32}, pacing?: "realtime"\|"unpaced", wavRingBlocks?: ≥1, mirrorCapacity?: ≥1, tailBlocks?: ≥0, maxPointsPerBlock?: 6..256, maxEventsPerBlock?: 64..8192}` | the full effective configuration; refused `processing_active` while a run is processing or a start is pending, `invalid_configuration` with the field's path for a value outside FR-020's sets or a layout the plugin refuses, `block_capacity_exceeded` (`data.uploadId`, `data.index`) when a queued batch no longer fits (PD5) |
| `process.start` | `{wavPath: abs path, startSample?: integer ≥ 0}` | `{run: n, startSample, queuedEntries}` |
| `process.stop` | `{}` | `{steps: [{step: "note_offs"\|"tail_blocks"\|"wav_closed"\|"setProcessing(false)"\|"setActive(false)", thread}], tailBlocks, blocks, frames, wavFrames, wavRingOverflows, mirrorOverflows, releasedNotes: [{channel, note}]}` |
| `process.stats` | `{}` | `{run, processing, blocks, samples, wavFrames, lateBlocks, lastLatenessNs, maxLatenessNs, wavRingOverflows, mirrorOverflows, droppedLogRecords, latencySamples, lastBlock: {index, projectTimeSamples} \| null}` |
| `param.set` | `{id, value}` | `{id, value, block: n \| null, sample: string \| null}` (FR-031) |
| `param.get` | `{id}` | `{id, value, valueString}` |
| `schedule.upload` | `{baseSample: string\|integer, entries: [{sample, kind: "param", id, value, transition} \| {sample, kind: "noteOn", channel, note, velocity} \| {sample, kind: "noteOff", channel, note, velocity?}]}` | `{uploadId, accepted, firstSample, lastSample, transitions: [indices]}` |
| `schedule.clear` | `{}` | `{dropped}` |
| `transport.panic` | `{}` | `{released: [{channel, note}]}` |
| `preset.load` | `{path}` | `{loaded: true}` |
| `state.capture` | `{}` | `{component: {base64, sha256, bytes}, controller: {...}, lastBlock: {run, index, projectTimeSamples} \| null}` |
| `state.apply` | `{component: base64, controller: base64}` | `{component: {...}, controller: {...}, editorReopened: bool}` |
| `state.reset` | `{}` | as `state.apply` |
| `editor.open` | `{title}` | `{width, height, contentScale}` |
| `editor.close` | `{}` | `{closed: true}` |
| `window.focus` | `{}` | `{visible, foreground: bool}` (`GetForegroundWindow() == hwnd`, FR-071) |
| `window.setContentScale` | `{factor: 0.5..4.0}` | `{width, height, contentScale}` |
| `window.setSize` | `{width, height}` | `{width, height, accepted: bool}` |
| `window.info` | `{}` | `{open, visible, width, height, contentScale, contentScaleSupported, canResize, offeredMonitorScale: number \| null}` |
| `window.setTheme` | `{theme?}` | always error `unsupported` |
| `host.shutdown` | `{}` | `{exiting: true}`, then `host.exiting` |

| Notification | `params` |
|---|---|
| `host.ready` | `{hostVersion, pid, capabilities: <host.capabilities result>}` |
| `host.heartbeat` | `{seq, nowNs, audioBlock: string, uiPumpNs, uiBusyWith: {method, id, startedNs} \| null}` |
| `host.log` | `{event, thread, fields}` (lifecycle lines only). `fields` is closed per event (section 4): `load` `{path, classId, result}`, `unload` `{steps}`, `start` `{run, startSample, wavPath}`, `stop` `{run, blocks, frames}`, `restart` `{flags, named}`, `editor_open` `{width, height, contentScale}`, `editor_close` `{byUser}`, `monitor_scale_offer` `{offeredDpi, offeredScale}`, `resize_view` `{width, height, accepted}`, `dump_reread` `{count}`, `shutdown` `{reason}`. No event carries a rectangle or a position; the suggested `WM_DPICHANGED` rectangle is never reported (PD11). |
| `schedule.applied` | `{uploadId, applied, dropped, firstAppliedSample, lastAppliedSample, mismatches, completedTransitions: [n], final: bool}` |
| `plugin.edit` | `{phase: "begin"\|"perform"\|"end", id, value?, thread, origin: "plugin"}` |
| `plugin.restart` | `{flags, named: [...], unhandled: [int]}` |
| `editor.closed` | `{byUser: bool}` |
| `host.error` | `{name, message}` |
| `host.exiting` | `{reason: "shutdown"\|"stdin_closed"\|"framing_error"}` |

`schedule.applied` is emitted by the UI thread after a mirror drain that completed at least one transition of an
upload, and once with `final: true` when every entry of the upload was applied or dropped; `completedTransitions` are
the transitions whose last `param` entry was applied and mirrored (FR-035, FR-085, FR-147).

### 3.6 `rpc_server.h` / `rpc_server.cpp` and `pipe_transport.*`: the IPC thread (FR-080 to FR-087, DS11)

```cpp
class LineTransport {                         // production: PipeTransport; tests: InMemoryTransport
public:
  virtual ~LineTransport() = default;
  enum class Read : std::uint8_t { Line, NoData, Eof };
  virtual Read tryReadLine(std::string& out) = 0;     // never blocks
  virtual bool writeLine(std::string_view line) = 0;  // called under RpcServer::writeMutex_
};
class PipeTransport final : public LineTransport { /* PeekNamedPipe + ReadFile on STD_INPUT_HANDLE, WriteFile on STD_OUTPUT_HANDLE */ };

class RpcServer {
public:
  RpcServer(LineTransport&, UiDispatcher&, HostMethods&, HostLog&);
  void start();                                // creates the ipc thread
  void requestStop();  void join();
  void notify(std::string_view method, nlohmann::json params);   // any thread except audio
  void reply(const nlohmann::json& id, Outcome<nlohmann::json>);  // any thread except audio
  struct Busy { std::string method; nlohmann::json id; std::int64_t startedNs; };
  void setUiBusy(std::optional<Busy>) noexcept;                    // UI thread, around each UI method
private:
  void loop();                                  // ipcIdlePoll 2 ms; read; dispatch; pending panic ring; heartbeat every 250 ms
  sync::Mutex writeMutex_;  sync::Mutex busyMutex_;
};
```
Requests are answered in arrival order per thread; UI-thread methods are posted to `UiDispatcher` and replied by the UI
thread when done (the host never times a request out, FR-086). No handler on the IPC thread waits on another thread
(PD8, section 3.4's continuation table), so every loop iteration reaches the heartbeat check. The heartbeat reads
`ProcessLoop::blockCounter()` (atomic), `UiDispatcher::lastPumpNs()` (atomic, written by every UI loop iteration through
a `WM_TIMER`-free hook: the dispatcher's message-only window receives a 50 ms `SetTimer` tick so an idle UI thread
still advances its pump time) and the busy record.
**End of file and framing error never run the shutdown on the IPC thread.** `Platform::quit` closes every window,
calls `application->terminate()` and then `PostQuitMessage(0)` on its calling thread (`platform.cpp:78-91`), and
`PostQuitMessage` "posts a WM_QUIT message to the thread's message queue"
(https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-postquitmessage, "Remarks", updated
2025-08-27): called on the IPC thread it would unload the plugin and destroy the editor window off the UI thread
(FR-004, FR-086) and quit the wrong thread, so the UI loop (`platform.cpp:127-132`) would never end. On end of file
(FR-087) or a framing error (FR-054) the IPC thread therefore only `UiDispatcher::post`s the shutdown chain of
section 3.20 with the reason, stops reading stdin, keeps its heartbeat, and leaves its loop when
`HostApp::terminate` calls `requestStop` on the UI thread, which then joins it. Thread: `ipc`.

### 3.7 `ui_dispatcher.h` / `.cpp` (FR-004)

```cpp
class UiDispatcher {
public:
  void createOnUiThread();                     // message-only window (HWND_MESSAGE), 50 ms pump tick
  void post(std::function<void()> fn);         // ipc / writer / ui; refuses (assert + log) on the audio thread
  [[nodiscard]] std::int64_t lastPumpNs() const noexcept;
  void destroyOnUiThread();
};
```
`post` pushes under `sync::Mutex` and `PostMessageW(WM_APP + 1)`. The spike's `ui_dispatcher.h` is the model.

### 3.8 `module_path_guard.*` (FR-002)

```cpp
struct SystemRoots { std::vector<std::wstring> roots; };           // resolved, case-folded, no \\?\ prefix
[[nodiscard]] Outcome<SystemRoots> systemRootsFromEnvironment();    // LOCALAPPDATA\Programs\Common\VST3, CommonProgramFiles\VST3, CommonProgramFiles(x86)\VST3; a missing variable fails closed
[[nodiscard]] Outcome<std::wstring> checkModulePath(std::wstring_view path, const SystemRoots&);
```
Resolution: refuse a relative path; `GetFullPathNameW` (`..`, separators); `CreateFileW(..., FILE_FLAG_BACKUP_SEMANTICS)`
+ `GetFinalPathNameByHandleW(FILE_NAME_NORMALIZED)` on the deepest existing ancestor (junctions); strip `\\?\` and
`\\?\UNC\`; `CompareStringOrdinal(..., TRUE)` prefix test at a separator boundary against each resolved root. The refusal
happens before `Module::create` and logs no `Module::create` line (SC-002). The seven P1-01 cases
(results.md:20-26) are the test table. Thread: UI (inside `plugin.load`).

### 3.9 `session_env.*`: the marker check and SHA-256 (FR-148, FR-083)

```cpp
[[nodiscard]] Outcome<std::wstring> resolvePath(std::wstring_view);           // PD16: full, final, no \\?\ prefix
[[nodiscard]] std::vector<std::wstring> tempRootsFromEnvironment();          // GetTempPathW, %TEMP%, %TMP%, each resolved
[[nodiscard]] Outcome<void> checkSessionDirectories(std::wstring_view appData, std::wstring_view userProfile,
                                                    std::span<const std::wstring> tempRoots);   // PD16, the testable core
[[nodiscard]] Outcome<void> checkSessionDirectories();   // reads APPDATA, USERPROFILE and the temp roots, then the above
[[nodiscard]] Outcome<void> checkSessionMarker(const std::filesystem::path& markerFile);   // session-marker v1 fields
[[nodiscard]] std::string sha256Hex(std::span<const std::byte>);   // BCryptHash(BCRYPT_SHA256_ALG_HANDLE)
```
`session_env_test.cpp` (`[session]`): every invalid marker fixture of `contracts/host-session/fixtures/invalid/marker-*`
(read from `KRATE_DEMO_REPO_ROOT`) is refused and every valid one accepted by `checkSessionMarker`; a session dir
accepted when the temp root is given by its 8.3 short name (`GetShortPathNameW` of the case's temp dir) and when it is
reached through a junction (the SC-002 junction helper); a parent that is not a temp root refused; APPDATA marked and
USERPROFILE not, and the reverse, refused. The 8.3 half runs where `GetShortPathNameW` returns a name that differs from
the long one; where the volume has 8.3 names disabled the case `WARN`s that and the junction half still runs (CI's
runner `TEMP` is a short name, PD16, so the CI run exercises it).
Called first in `HostApp::init`, before anything is written to stdout. Exit codes (`host_app.h`): 0 ok, 2 usage (bad
arguments, stdin not a pipe), 5 internal, 6 settings directory not marked. Refusal: one line on stderr through
`GetStdHandle(STD_ERROR_HANDLE)` + `WriteFile`, nothing on stdout, then `std::exit(code)` (the spike's route).

### 3.10 `host_log.*` and `writer_thread.*` (FR-004, FR-083)

```cpp
struct AudioLogRecord { std::int64_t tNs; std::uint32_t kind; std::uint32_t run; std::int64_t block;
                        std::int64_t a, b; double v; std::uint32_t id; std::int32_t offset; };   // POD, 64 bytes
class HostLog {
public:
  bool open(const std::filesystem::path& file);                 // path from --log; JSONL
  void line(std::string_view event, nlohmann::json fields);     // non-audio threads; adds tNs and thread
  bool pushAudio(const AudioLogRecord&) noexcept;               // audio thread; false = dropped (counted)
  void drainAudio();                                            // writer thread
  [[nodiscard]] std::uint64_t droppedRecords() const noexcept;
};
```
The audio ring holds 65 536 records (4 MiB), sized at construction. Kinds: `block` (start, scheduled, lateness),
`apply_param` (scheduled sample, applied sample, offset, id, value, upload, transition), `apply_event`, `live_point`
(origin host or plugin), `note_unmatched`, `panic`. The delivery log the tests read is these lines (and, in tests, the
same records collected in memory through `HostTestAccess::deliveryRecords`, so a case need not parse the file).

**The transition record (FR-037)** is a non-audio line the UI thread writes when it reports a transition complete
(section 3.14): `{event: "transition", uploadId, transition, entries, requestedSamples, firstScheduled, lastScheduled,
firstApplied, lastApplied, mirroredUiNs}`. `firstScheduled` / `lastScheduled` come from the batch (known at validation);
`firstApplied` / `lastApplied` are the absolute samples at which the audio thread applied the transition's first and
last `param` entry (block start + offset), stored on the batch per transition (relaxed stores before the release of
`transitionApplied`, section 3.12) and read after the acquire. `requestedSamples = lastScheduled − firstScheduled`: the
requested duration in samples, exact by construction, because PD7 always places the first point at the ramp start and
one at exactly `start + L` (0 for an immediate set). The requested milliseconds stay in the adapter's protocol log, whose
`schedule.upload` line is sent from the form that holds them. The record holds nothing about when the plugin's own
smoothing or display reached the value (FR-037). `KrateDemoHost_RampDeliveredAtOffsets` asserts one record per
transition with these values; the same records are in memory through `HostTestAccess::transitionRecords`.

`WriterThread` loops every 1 ms (`sync::sleepFor`): drains the audio log, the `AudioRing` into `WavWriter`, and triggers
the mirror drain (PD8). A test seam holds it (`TestSeams::holdWriter`, SC-023 C++ half). Thread: `writer`.

### 3.11 `wav_writer.*`, `audio_ring.h`, `spsc_ring.h`, `fixed_param_changes.h`

```cpp
template <class T> class SpscRing {                  // spike spsc_ring.h shape: 64-byte padded indices
public: explicit SpscRing(std::size_t capacity);    // allocates here (configure), never later; capacity >= 1
        bool tryPush(const T&) noexcept;  bool tryPop(T&) noexcept;  [[nodiscard]] std::size_t sizeApprox() const noexcept;
        [[nodiscard]] std::size_t capacity() const noexcept;   // exactly the configured count
};
class AudioRing {                                    // blocks of interleaved float, capacity wavRingBlocks
public: AudioRing(std::uint32_t blocks, std::uint32_t blockSize, std::uint32_t channels);
        bool tryPushBlock(const float* const* channels, std::uint32_t frames) noexcept;  // false = overflow, counted
        bool tryPopBlock(std::vector<float>& interleaved, std::uint32_t& frames);
        [[nodiscard]] std::uint64_t overflows() const noexcept;
};
class WavWriter {                                    // RIFF/WAVE, tag 3, 32-bit float (FR-025)
public: bool open(const std::filesystem::path&, std::uint32_t sampleRate, std::uint16_t channels);
        bool write(const float* interleaved, std::uint32_t frames);
        bool finalize();                             // patches RIFF and data sizes
        [[nodiscard]] std::uint64_t frames() const noexcept;
};
class FixedParamValueQueue final : public Steinberg::Vst::IParamValueQueue { /* id, count, offsets[], values[] */ };
class FixedParameterChanges final : public Steinberg::Vst::IParameterChanges {
public: void configure(std::int32_t maxParams, std::int32_t maxPointsPerParam);   // allocates (configure only)
        void clear() noexcept;
        FixedParamValueQueue* queueFor(Steinberg::Vst::ParamID, std::int32_t dumpIndex) noexcept;
        // IParameterChanges: getParameterCount, getParameterData, addParameterData (fails when full; never grows)
};
```
**The configured capacity is the exact usable count.** Storage is the next power of two at or above it (so indices
mask), and the head and tail are monotonically increasing 64-bit counters: `tryPush` refuses when
`head − tail == capacity`, so no slot is sacrificed to tell full from empty and no capacity is rounded up. A ring of 1
holds 1, a ring of 64 holds 64 (SC-016 case B's `N − 64 = 136` overflows), a ring of 100 holds 100. `AudioRing` uses the
same rule per block (`wavRingBlocks` 1 holds one block, SC-023). `sync_test.cpp` `KrateDemoHost_RingsHoldExactCapacity`
`[sync]`: `SpscRing` of 1, 64 and 100 each accepts exactly that many pushes and refuses the next, pops them in order,
then accepts that many again (wrap); `AudioRing` of 1 and 3 blocks likewise.
The two fixed classes implement `queryInterface` for their IID and `FUnknown`, and `addRef` / `release` return 1 (they
live inside `ProcessLoop`, never handed out for keeping). `addPoint` refuses an offset below the last one (VST3 requires
ascending offsets) and when full; both are impossible after PD5's validation and are counted as `mismatches` if hit.
Thread: `audio` (all methods except `configure`, `open`, `finalize`).

### 3.12 `schedule.*` and `capacity_ledger.*` (FR-033, FR-034, FR-036, FR-038, FR-143)

```cpp
struct ScheduleEntry {
  std::int64_t sample;          // absolute transport sample (FR-142)
  enum class Kind : std::uint8_t { Param, NoteOn, NoteOff } kind;
  std::uint32_t uploadOrder;    // index in the upload (ties keep it)
  std::int32_t  dumpIndex;      // Param only
  Steinberg::Vst::ParamID id;  double value;  std::uint32_t transition;  bool lastOfTransition;
  std::int16_t channel, pitch;  float velocity;   // notes
};
struct ScheduleBatch {                             // built on ipc, read on audio, retired on ipc after stop
  std::uint32_t uploadId;  std::vector<ScheduleEntry> entries;       // sorted by (sample, uploadOrder)
  std::unique_ptr<std::atomic<std::uint8_t>[]> transitionApplied;    // set by audio (release) on the last entry
  std::vector<std::uint32_t> transitionIndices;  std::atomic<std::uint32_t> appliedCount{0}, droppedCount{0};
  std::unique_ptr<std::int64_t[]> firstAppliedSample, lastAppliedSample;   // per transition, audio writes (FR-037)
};
struct UploadContext { std::shared_ptr<const DumpSnapshot> dump;   // null = no plugin loaded
                       std::optional<std::int64_t> loopSample;
                       std::uint32_t blockSize; std::uint32_t maxPointsPerBlock, maxEventsPerBlock; };
[[nodiscard]] Outcome<std::unique_ptr<ScheduleBatch>> validateUpload(const nlohmann::json& params,
    const UploadContext&, CapacityLedger&);      // ipc thread; the whole upload or nothing
class CapacityLedger {                            // per-parameter and event sample multisets of the run / queue
public: [[nodiscard]] std::optional<std::size_t> firstOverflow(const std::vector<ScheduleEntry>&, std::uint32_t blockSize,
             std::uint32_t pointLimit, std::uint32_t eventLimit) const;
        void commit(const std::vector<ScheduleEntry>&);  void clear();
};
class ScheduleCursor {                            // audio thread: k-way merge over ≤ maxBatchesPerRun batches
public: void adopt(ScheduleBatch*) noexcept;      // from an SpscRing<ScheduleBatch*>
        template <class Fn> void forEachInBlock(std::int64_t blockStart, std::uint32_t frames, Fn&&) noexcept;
        std::uint32_t dropAll() noexcept;         // schedule.clear / panic / run end
};
```
Validation order and names (FR-033, FR-036, FR-051, FR-052): a `param` entry without `transition` → -32602 with
`/params/entries/<i>/transition`; `kind` `controlChange` / `pitchBend` → `unsupported_event_type`; an unknown kind
→ -32602; an ID absent from the dump → `unknown_parameter`; value outside [0, 1] or NaN → `value_out_of_range`;
`isReadOnly` → `parameter_read_only`; more than one entry of one non-automatable parameter inside one transition →
`ramp_not_automatable`; a note entry with no event bus → `no_event_bus`; channel / note / velocity outside DS10's ranges
(velocity 0 refused for `noteOn`) → `value_out_of_range`; while processing, `baseSample < loopSample + blockSize` →
`schedule_in_past` (FR-033: at least one block ahead); capacity → `block_capacity_exceeded`. `lastOfTransition` is set
on the last `param` entry of each transition index. While stopped the batch joins the queue for the next start
(FR-143); `process.start` checks every queued entry against its `startSample` (`schedule_in_past`, nothing started) and
hands the batches to the audio thread before the thread starts. Run end drops what is left (FR-143, FR-038).

**The dump the IPC thread reads is an immutable snapshot.** `ParameterDump` (owned and rebuilt by the UI thread,
section 3.16) publishes a `std::shared_ptr<const DumpSnapshot>` (`{id → dumpIndex, flags}` for every parameter, and
`hasEventBus`) through `ParameterDump::publish`, which swaps the pointer under a `sync::Mutex`; `validateUpload` takes
`ParameterDump::snapshot()` once per upload (copy of the pointer under the same mutex, a few instructions, never on the
audio thread) and validates against that copy, so a rebuild, `recreate` or unload on the UI thread can never free what
the IPC thread reads. Before `plugin.unload` or `recreate` tears the plugin down, the UI thread publishes null, so an
upload arriving meanwhile is refused `no_plugin_loaded`; after `recreate` it publishes the new dump. `process.start`
re-checks every queued entry's ID against the snapshot current at start (`unknown_parameter`, nothing started).
`std::atomic<std::shared_ptr>` is not used: MSVC implements it with an internal lock, which would hide a lock outside
the FR-124 wrapper. Test: `KrateDemoHost_UploadDuringResetNeverReadsFreedDump` `[schedule]`, below.

**Capacity tests** (`schedule_test.cpp`, `[schedule]`; PD5, FR-033, the spec's edge case "Schedule entry in the past,
block over capacity: whole upload refused, nothing applied"):
- `KrateDemoHost_RefusesUploadOverCapacity` (unpaced, fixture, `blockSize` 256, `maxPointsPerBlock` 32,
  `maxEventsPerBlock` 512): 31 points of one parameter inside one 256-sample window accepted; 32 refused
  `block_capacity_exceeded` with `data.index` = the 32nd entry's index and `data.limit` = 31, the delivery log and the
  fixture's received record holding 0 points of that upload after a 10-block run; the same 32 points spread across two
  windows accepted; 256 note entries inside one window accepted, 257 refused with the 257th index; a PD7 ramp of
  L ∈ {255, 256, 257, 48000} samples at block sizes 32, 256 and 4096 accepted, alone and as a `together` of two ramps on
  two parameters and a two-half-cycle sweep (shared endpoints).
- `KrateDemoHost_RefusesUploadTooCloseDuringRun`: (1) the exact boundary on `validateUpload` itself, a pure function of
  its `UploadContext`: with `loopSample = S`, `baseSample = S + blockSize − 1` is refused `schedule_in_past`
  (`data.loopSample` = `S`, the ledger unchanged) and `S + blockSize` accepted, for block sizes 32, 256 and 4096; (2) in a
  realtime run at block 4096 (no wall-clock assertion), the test reads the loop sample `S0` through `process.stats` and
  uploads at `S0 + blockSize − 1`: the loop only moves forward, so it is refused whatever happened meanwhile, and the
  delivery log, queue and ledger are unchanged; an upload at `S0 + 8 · blockSize` is accepted and delivered on its
  sample. The audio thread is never paused for a test (FR-029).
- `KrateDemoHost_ConfigureRevalidatesQueue`: while stopped, a queued batch of 31 points in one 256-sample window; a
  `process.configure {blockSize: 512, maxPointsPerBlock: 16}` is refused `block_capacity_exceeded` (`data.uploadId`,
  `data.index`) and the effective configuration is unchanged; `{blockSize: 512}` alone is accepted. While processing,
  any `process.configure` is refused `processing_active` and the run continues (block counter advances, 0 mismatches).
- `KrateDemoHost_UploadDuringResetNeverReadsFreedDump`: while stopped, a test thread sends 2000 `schedule.upload`
  requests while the UI thread runs `state.reset` ten times; every upload is answered either accepted or
  `no_plugin_loaded`, the host keeps answering, and the seam counters stay 0.

### 3.13 `note_tracker.h` (FR-053, FR-054)

`std::array<std::bitset<128>, 16>` on the audio thread. A `noteOn` of a sounding note inserts a `noteOff` (velocity 0)
at the same offset first; a `noteOff` of a silent note is delivered and logged `note_unmatched`. `panicEvents(EventList&,
offset 0)` emits a `noteOff` per sounding note and clears the set; the released list goes back to the requester through
an SPSC ring (audio to ipc, capacity 2049 entries: at most 16 × 128 notes plus the end marker), which the IPC loop polls
while a panic is pending (section 3.4).

### 3.14 `mirror.*` (FR-035, FR-039)

```cpp
struct MirrorEntry { std::int64_t sample; std::int64_t block; std::int32_t dumpIndex; Steinberg::Vst::ParamID id;
                     double value; std::uint32_t uploadId; std::uint32_t transition; };
class Mirror {
public:
  void configure(std::uint32_t capacity, std::int32_t params);     // ui thread, allocates
  void pushFromAudio(const MirrorEntry&) noexcept;                  // queue, else latest-value slot (seqlock) + overflow++
  std::uint32_t drainOnUi(PluginUiCalls&, HostLog&);                // queue in order, then dirty slots; returns applied
  [[nodiscard]] bool hasWork() const noexcept;  [[nodiscard]] std::uint64_t overflows() const noexcept;
};
```
Slot write: `seq` odd, fields, `seq` even (release); the UI reader retries while `seq` is odd or changed. Transition
completion: the UI thread first reads (acquire) every live batch's `transitionApplied` flags, then drains the queue and
the slots, then reports the transitions whose flags it read as set (their mirror entries were pushed before the flag,
so they were applied in this drain), writing one FR-037 transition record each (section 3.10). Mirror log line per
entry: `{block, uiNs, tresult}`. Thread: `audio` push, `ui` drain.

### 3.15 `process_config.*` and `process_loop.*` (FR-020 to FR-029, FR-141 to FR-144, DS6)

```cpp
struct ProcessConfig { std::uint32_t sampleRate = 48000, blockSize = 256; bool mono = false; double tempo = 120.0;
  std::int32_t tsNum = 4, tsDen = 4; enum class Pacing : std::uint8_t { Realtime, Unpaced } pacing = Pacing::Realtime;
  std::uint32_t wavRingBlocks = 0 /* 0 = PD18 */, mirrorCapacity = 4096, maxPointsPerBlock = 32, maxEventsPerBlock = 512;
  std::optional<std::uint32_t> tailBlocks; };
[[nodiscard]] Outcome<ProcessConfig> parseConfigure(const nlohmann::json&, const ProcessConfig& current);   // names the field
class ProcessLoop {
public:
  Outcome<nlohmann::json> configure(PluginSession&, const ProcessConfig&);     // ui: refuse processing_active (run state checked HERE, on UI); re-run the ledger over the queue (PD5); then setProcessing(false)/setActive(false) if active, setBusArrangements, setupProcessing, allocate everything
  void beginStart(PendingReply, const std::filesystem::path& wav, std::int64_t startSample);  // ui continuation of process.start (section 3.4); replies
  void requestStop(PendingReply);                                              // ipc: sets the stop request; the writer and UI finish it (section 3.4)
  Outcome<std::uint32_t> upload(std::unique_ptr<ScheduleBatch>);              // ipc
  std::uint32_t clear();  void requestPanic(PendingReply);                    // ipc; the panic reply comes from the IPC loop's ring poll
  void enqueueLivePoint(std::int32_t dumpIndex, Steinberg::Vst::ParamID, double value, Origin);   // ui
  [[nodiscard]] nlohmann::json stats() const;  [[nodiscard]] std::int64_t blockCounter() const noexcept;
private:
  void audioMain();   // the audio thread
};
```
Block loop (audio thread): compute `scheduledNs = t0 + k · blockSize · 1e9 / sampleRate` in integers without overflow:
with `n = k · blockSize` (samples since start), `scheduledNs = t0 + (n / sr) · 1e9 + (n % sr) · 1e9 / sr` in
`std::int64_t` (the remainder term is below `sr · 1e9 < 2^63`), so lateness never accumulates (the spike's absolute
schedule, `process_loop.cpp:592-600`); wait with `PacingTimer` in `realtime`, run at once in `unpaced` (spec B-8: in `unpaced` a full WAV ring makes the audio thread step its own timer, at most 50 ms per block, then push and count an overflow); record lateness; fill `ProcessContext` (`sampleRate`, `tempo`,
time signature, `kPlaying | kTempoValid | kTimeSigValid | kProjectTimeMusicValid`, `projectTimeSamples = startSample +
k · blockSize`, `projectTimeMusic = projectTimeSamples · tempo / (60 · sampleRate)`, P1-02's state 9730); clear inputs
and set `silenceFlags` (FR-024); fold live points (PD6); apply the schedule cursor (param points into
`FixedParameterChanges`, notes through `NoteTracker` into `EventList`); call `process`; push output to `AudioRing`, each
applied param entry to `Mirror`, log records; increment the block counter (release). Stop request: next block carries
the note-offs (offset 0), then `tailBlocks` more (default: `ceil(min(tail, 10 s) / blockSize)` when
`getTailSamples()` is finite and not `kInfiniteTail`, else 2), then the audio thread sets `audioDone` (release) and
returns. Nothing on the IPC thread waits for any of it (PD8): the writer sees `audioDone`, drains the rings, finalises
the WAV (step `wav_closed`, thread `writer`) and posts the last step to the UI thread, which joins the already-returned
audio thread, calls `setProcessing(false)` and `setActive(false)`, runs the final mirror drain and replies with the steps
and threads SC-036 expects (`audio`, `audio`, `writer`, `ui`, `ui`). The `process` mode is `kRealtime` in both pacings
(`ivstaudioprocessor.h:149`). `setProcessing`'s `kNotImplemented` is logged, not an error (FR-003).

**`process.configure` and the run state.** The run state (`stopped`, `starting`, `running`, `stopping`) is written only on
the UI thread (the `beginStart` continuation and the stop's last step), so `configure`, which runs on the UI thread,
reads it without a race: anything other than `stopped` is refused `processing_active` and nothing is reallocated. A
check on the IPC thread alone would not do: a `process.start` posted before the `process.configure` runs first on the
UI queue and starts the audio thread before the configure's closure would free the buffers it uses. While stopped, a
change of `blockSize`, `maxPointsPerBlock` or `maxEventsPerBlock` re-runs `CapacityLedger::firstOverflow` over every
queued batch with the new values before anything changes (PD5). The ledger, the queue and the three values the IPC
thread validates against (`blockSize`, `maxPointsPerBlock`, `maxEventsPerBlock`) sit behind one `sync::Mutex`
(`scheduleMutex_`), held by `validateUpload`'s ledger check and commit on the IPC thread and by this revalidation and the
configuration swap on the UI thread; the audio thread never takes it (it reads batches handed over at start or through
the batch ring).

### 3.16 `plugin_session.*`, `parameter_dump.*`, `plugin_ui_calls.*` (FR-002 to FR-006, FR-030, FR-061, DS4, DS15)

```cpp
struct LoadedClass { VST3::Hosting::ClassInfo info; };
class PluginSession {
public:
  explicit PluginSession(HostLog&, HostComponentHandler&);
  Outcome<nlohmann::json> loadFromModule(const std::wstring& checkedPath, std::optional<std::string> classId);  // Module::create (module.h:160), getFactory (:170)
  Outcome<nlohmann::json> loadFromFactory(const VST3::Hosting::PluginFactory&, std::optional<std::string> classId);  // DS15 seam; the shared tail
  void unload();                                                                  // stop, editor close, terminate, release, setPluginContext(nullptr)
  Outcome<void> recreate(const StateBlobs* apply);                                // DS4; editor handled by the caller (FR-066)
  [[nodiscard]] bool loaded() const noexcept;
  Steinberg::Vst::IComponent* component() const; Steinberg::Vst::IAudioProcessor* processor() const;
  PluginUiCalls& ui();  ParameterDump& dump();
private:
  VST3::Hosting::Module::Ptr module_; std::optional<VST3::Hosting::PluginFactory> factory_;
  Steinberg::IPtr<Steinberg::Vst::PlugProvider> provider_; Steinberg::Vst::HostApplication hostApp_;
};
class PluginComponentCalls {   // IComponent::getState / setState, so `getState` / `setState` stay unambiguous (7.5)
public:
  explicit PluginComponentCalls(Steinberg::Vst::IComponent*);
  Steinberg::tresult getState(Steinberg::IBStream*);  Steinberg::tresult setState(Steinberg::IBStream*);   // logged with the thread
};
class PluginUiCalls {          // the ONE wrapper of every IEditController / IEditController2 / IPlugView / scale call
public:
  explicit PluginUiCalls(Steinberg::Vst::IEditController*);
  Steinberg::int32 getParameterCount();  Steinberg::tresult getParameterInfo(Steinberg::int32, Steinberg::Vst::ParameterInfo&);
  Steinberg::tresult getParamStringByValue(Steinberg::Vst::ParamID, double, Steinberg::Vst::String128);
  double getParamNormalized(Steinberg::Vst::ParamID);  Steinberg::tresult setParamNormalized(Steinberg::Vst::ParamID, double);
  Steinberg::tresult setComponentState(Steinberg::IBStream*);  Steinberg::tresult setControllerState(Steinberg::IBStream*);
  Steinberg::tresult getControllerState(Steinberg::IBStream*);  Steinberg::tresult setComponentHandler(Steinberg::Vst::IComponentHandler*);
  Steinberg::IPlugView* createEditorView();
  // views: isPlatformTypeSupported, attached, removed, getSize, onSize, onFocus, canResize, checkSizeConstraint, setFrame
  enum class ScaleOrigin : std::uint8_t { HostRequest, Other };
  Steinberg::tresult setContentScaleFactor(Steinberg::IPlugView*, float factor, ScaleOrigin);   // counted per origin
  struct ScaleCalls { std::uint64_t hostRequest = 0, other = 0; };
  [[nodiscard]] ScaleCalls scaleCalls() const noexcept;                        // read by tests through HostTestAccess
};
```
Both classes live in `plugin_ui_calls.{h,cpp}`. Each `PluginUiCalls` wrapper first calls `requireUi(name)`: when
`sync::thisThreadRole() != Ui` it calls `sync::noteOffUiCall(name)` and logs it, then makes the call (FR-124 counts, it
does not refuse). **`setContentScaleFactor` carries its origin** (SC-050): `ScaleOrigin::HostRequest` only from
`EditorWindow::setContentScale` (the `window.setContentScale` method, and the remembered scale a reopen restores);
every other call path, of which PD11 leaves none, passes `Other`. Each origin has its own counter;
`KrateDemoHostWindow_MonitorScaleNeverForwarded` asserts `other == 0` after the two `WM_DPICHANGED` offers and
`hostRequest == 1` after `window.setContentScale 2`, so the case can call the scale method and still prove the monitor
scale was never forwarded. Load order (FR-003, `plugprovider.cpp:127-224`
`setupPlugin`, :226-237 `connectComponents`): pick the class (`kVstAudioEffectClass`, the given ID, or the only one;
several and none given → `class_not_found` naming them); `PluginContextFactory::instance().setPluginContext(&hostApp_)`
(`plugprovider.h:99`); `PlugProvider(factory, classInfo, true)` (:44); `initialize()` (:47); `setComponentHandler`;
`getState` → `setComponentState` (P1-01); `activateBus` on event input 0 and audio output 0 (skipped when absent);
`setBusArrangements`; `setupProcessing`; `setActive(true)`; `setProcessing(true)`. Each call is a `setupCalls` row with
its `tresult` and thread. `IComponent` and `IAudioProcessor` calls are made on the UI thread too, except `process`
(audio). One instance per process: a second load → `plugin_already_loaded` (FR-006).

`ParameterDump` (UI): per index `getParameterInfo`, `getParamNormalized`, `getParamStringByValue`, and the
`stepCount + 1` value strings when `1 ≤ stepCount ≤ 256` (DS13), else `valueStringsOmitted: true` and no list.
`markStale()` on `kParamValuesChanged` / `kParamTitlesChanged`; the next `plugin.listParameters` re-reads once, logs
`dump_reread` (SC-037) and publishes a new snapshot (section 3.12). `IComponent::getState` / `setState` go through
`PluginComponentCalls` (`state_blob.cpp` and the load's `getState` → `setComponentState` included).

### 3.17 `component_handler.*` (FR-060, FR-061)

`HostComponentHandler : IComponentHandler, IComponentHandler2` (`ivsteditcontroller.h:217`, :307). `beginEdit` /
`performEdit` / `endEdit` log `{id, value, thread, tNs, origin: "plugin"}` and notify `plugin.edit`; `performEdit`
enqueues a live point (`ProcessLoop::enqueueLivePoint`, origin plugin), and while stopped joins the start queue
(FR-143). `restartComponent(flags)`: names `kReloadComponent`, `kParamValuesChanged`, `kLatencyChanged`,
`kParamTitlesChanged` and the rest of the `RestartFlags` enum; handled: `kParamValuesChanged` / `kParamTitlesChanged`
(dump stale), `kLatencyChanged` (re-read `getLatencySamples` on UI into stats); every other set bit goes to
`unhandled` (SC-020's `1 << 30`). `setDirty`, `requestOpenEditor`, `startGroupEdit`, `finishGroupEdit` (handler 2) are
logged and answer `kResultOk` / `kNotImplemented` as the SDK's editorhost does.

**Thread of a handler call.** Plugins are not trusted, and the live-point ring has one producer (PD6), so every
handler method first reads `sync::thisThreadRole()`:
- `Ui`: as above (log, notify, enqueue the live point).
- `Audio` (the plugin called back from inside `process()`): only a POD `AudioLogRecord` (`live_point`, origin plugin,
  flag `from_audio`) is pushed to the audio log ring, and `handlerCallsOnAudio` (an atomic counter in the seam counts)
  is incremented; no lock is taken, nothing is written to stdout, nothing is posted and the edit is not forwarded (the
  writer turns the record into a `handler_call_on_audio_thread` log line and a `host.error`). FR-029 holds for the
  host's own code even when the plugin breaks the rules.
- Any other thread (a plugin worker, an unregistered thread): the call is counted (`handlerCallsOffUi`) and the log line,
  the `plugin.edit` notification and the live-point enqueue are `UiDispatcher::post`ed to the UI thread with the
  values captured, so the UI thread stays the ring's only producer.

`restartComponent` follows the same three rules (dump marking and latency re-read happen on the UI thread).
`handler_test.cpp` `KrateDemoHost_HandlerCallsFromOtherThreads` `[handler]`: the test double's controller calls
`performEdit` from a `std::thread` of its own (the value reaches the audio thread at offset 0 of a later block, the
notification names thread `other` and is emitted after the post, `handlerCallsOffUi` = 1), and the
double's processor calls `performEdit` from inside `process()` through a test hook (`handlerCallsOnAudio` = 1, one
`handler_call_on_audio_thread` line, `audioWaits` 0, no notification). The fixture teardown CHECK on `audioWaits` stays
in force; `handlerCallsOnAudio` and `handlerCallsOffUi` are 0 in every other case.

### 3.18 `state_blob.*` and `preset_loader.*` (FR-062 to FR-066)

`StateBlobs { std::vector<std::byte> component, controller; }` read through `MemoryStream`. `state.capture` (any time,
FR-144): `IComponent::getState` (UI) and `getControllerState`, base64 + SHA-256 + bytes; `lastBlock` from the loop's
atomics. `state.apply` / `state.reset`: refused `processing_active` while a run processes (FR-066); close the editor
(remember its content scale), `recreate`, then for apply: component `setState`, controller `setComponentState`,
controller `setState`; reopen the editor at the remembered scale; reply with the state read back and `editorReopened`.
`preset.load` (UI): refuse a path not ending `.vstpreset` (case-insensitive) `not_vstpreset`; `FileStream::open(path,
"rb")` (`vstpresetfile.h:216`, which calls `fopen`, `vstpresetfile.cpp:664-666`; null → `missing` when
`GetFileAttributesW` says absent, else `unreadable`); a `PresetFile` over the stream, `readChunkList` (:118) false →
`load_failed` (a `.vstpreset` whose structure does not read), `getClassID` (:109) compared with the loaded class →
`foreign_class`; rewind; `PresetFile::loadPreset(stream, classId, component, controller, nullptr)` (:186-188) false →
`load_failed`. (Spec B-9: `loadPreset` calls the raw component and controller past the PD10 wrapper, so the host runs its
steps itself over the checked chunk list, in its order and with its acceptance, each through the wrapper, and re-applies
the state captured before the first call when a later one refuses.) Nothing is written; no preset save or browser path is reachable (safety, section 6).

### 3.19 `editor_window.*` (FR-070 to FR-078, FR-150, DS9)

```cpp
class EditorWindow final : public Steinberg::Vst::EditorHost::IWindowController, public Steinberg::IPlugFrame {
public:
  EditorWindow(PluginUiCalls&, RpcServer&, HostLog&, HINSTANCE);
  Outcome<nlohmann::json> open(const std::string& title);    // createView(kEditor), Window::make (window.cpp:60), attached(HWND), show
  Outcome<nlohmann::json> close();                           // byUser false
  Outcome<nlohmann::json> focus();  Outcome<nlohmann::json> setContentScale(double);
  Outcome<nlohmann::json> setSize(std::int32_t w, std::int32_t h);  nlohmann::json info() const;
  [[nodiscard]] bool isOpen() const noexcept;  [[nodiscard]] double contentScale() const noexcept;
  // IWindowController (iwindow.h:85-121): onClose (byUser true when no host close is pending), onResize, onContentScaleFactorChanged (log only)
  // IPlugFrame::resizeView: checkSizeConstraint, resize the window, onSize, log (FR-073)
private:
  static LRESULT CALLBACK subclassProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);   // PD11
  friend struct HostTestAccess;   // FR-078: the HWND for the test hook
};
```
`focus`: `ShowWindow(SW_SHOW)`, `BringWindowToTop`, `SetForegroundWindow`, then report `GetForegroundWindow() == hwnd`
(FR-071; the denial rule is the spec's external reference). `setContentScale`: needs `IPlugViewContentScaleSupport`
(`queryInterface`), else `unsupported`; `setContentScaleFactor`, then `getSize`, resize. `setSize`: FR-073 order.
`setTheme`: `unsupported`. Every method without an open editor → `editor_unavailable` (FR-076). User close: the
editorhost turns `WM_CLOSE` into `closeImmediately` → `onClose` (`window.cpp:180-183`, :227-234); the host then calls
`removed()` and releases the view on the UI thread, emits `editor.closed {byUser: true}` once. A host-initiated close
(`editor.close`, `state.apply` / `state.reset`, the shutdown chain) sets `hostClosePending_` before it closes, so
`onClose` reports `byUser: false`; the shutdown chain closes the editor itself before it calls `quit()`, so
`Platform::quit`'s `closeImmediately` loop (`platform.cpp:84-85`) finds no window of the host's. FR-073's plugin-originated
`IPlugFrame::resizeView` is exercised in lane W5 (`KrateDemoHostWindow_PluginResizeHonoured`, section 7.1). Never a `SendInput`,
`mouse_event`, `keybd_event` or a mouse / key message (FR-088). Thread: `ui`.

### 3.20 `host_methods.*`, `host_app.*`, `app_main.cpp`, `test_seams.h`

`HostMethods` maps each PD3 method to the modules above, validates `params` by hand (JSON pointer paths), and marks UI
busy around each UI method (DS11). `HostApp : IApplication` (`iapplication.h:30-37`) is constructed with a
`std::function<std::unique_ptr<LineTransport>()>` and a `QuitFn` (`std::function<void()>`): production passes a
`PipeTransport` over the standard handles and `[] { IPlatform::instance().quit(); }`, tests pass an
`InMemoryTransport` and `TestUiThread::quit` (the core never names `IPlatform`, PD2). `init(args)` parses `--log
<abs path>` (the only argument; anything else exit 2), checks stdin is a pipe (PD9), runs `checkSessionDirectories`
(exit 6), sets thread role `ui`, creates the dispatcher, log, server, writer; writes `host.ready` as the first stdout
line.

**The shutdown chain** (FR-087, FR-054; always on the UI thread): `beginShutdown(reason)` is entered from the
`host.shutdown` handler (UI, after replying `{exiting: true}`) or from the closure the IPC thread posts on end of file or
a framing error (section 3.6). It marks UI busy (`{method: "host.shutdown"` or `"stdin_closed"` / `"framing_error"`,
...}), closes the editor with `hostClosePending_` set, and, when a run is processing, issues `requestStop` with a
completion that continues the chain (the panic note-offs are the stop's first step, FR-027); then, on the UI thread,
unload (stop, `terminate`, release, `setPluginContext(nullptr)`, each step logged thread `ui`), `host.exiting
{reason}`, and finally the `QuitFn`. The UI thread never waits for the tail: the chain resumes from the stop's last UI
step, so the UI loop keeps pumping and the IPC thread keeps its heartbeat. `IPlatform::quit` then runs on the UI thread
(`platform.cpp:78-91`): its window loop finds none of the host's windows, `terminate()` runs, and `PostQuitMessage`
reaches the UI thread's own queue, so `GetMessage` (`platform.cpp:128`) returns 0 and `wWinMain` returns 0.
`terminate()` is idempotent and runs on the UI thread: after the chain it only calls `RpcServer::requestStop`, joins
the IPC thread and the writer (the UI thread joins other threads, never itself) and closes the log; if it runs without
the chain (a `WM_QUIT` from elsewhere), it runs the chain's steps synchronously first, stopping the run with the audio
thread's tail before unloading. `IPlatform::kill` (`platform.cpp:94-99`, a `MessageBox`) is never called: it would block
an unattended run. `app_main.cpp`: `static Steinberg::Vst::EditorHost::AppInit gInit(std::make_unique<HostApp>(...));`
(`appinit.h:29-35`), the Common Controls v6 manifest dependency, `SetErrorMode(SEM_FAILCRITICALERRORS |
SEM_NOGPFAULTERRORBOX)` so a plugin crash ends the process without a dialog (the spike's setting).

```cpp
struct TestSeams {                                  // all default off; set only via HostTestAccess (tests/)
  std::atomic<void (*)()> onAudioBlock{nullptr};    // SC-017 positive control: one new on the audio thread
  std::atomic<bool> holdWriter{false};              // SC-023: WAV ring overflow
  std::atomic<bool> holdUi{false};  std::atomic<std::int64_t> releaseUiAtBlock{-1};   // SC-016
  std::atomic<bool> audioThreadOptedIn{false};      // FR-125: the audio thread's tAllocationTrackThisThread readback
  std::atomic<void (*)()> onAudioThreadStart{nullptr};   // tests opt the audio thread into the detector here
};
TestSeams& testSeams() noexcept;
```

### 3.21 Orchestrator: `apps/krate-demo/src/host/` (FR-100 to FR-112, FR-145 to FR-147)

Node 24 type stripping, `.ts` imports, no enums (`erasableSyntaxOnly`, `tsconfig.json`). Files and public API:

- `index.ts` (public entry; SC-031 reads it):
```ts
export type { PluginControl, HostAdapter, HostSessionOptions, HostTimeouts, ParameterIdMap, PresetPathMap, SeedFile,
  ZoomSeedDescriptor, ScheduleItem, ProcessConfiguration, ProcessStats, StateBlob, ParameterDumpEntry, HostOutcome }
  from './types.ts';
export { openHostSession } from './adapter.ts';
export { HostAdapterError } from './errors.ts';
export { expandMidi } from './midi.ts';
```
  `transitions.ts` is internal like `protocol.ts` (spec B-1, user ruling 2026-12-17): `index.ts` re-exports nothing
  from it, because `ExpandContext.resolve` returns a `VstParamId`; Phase 7's compiler imports `transitions.ts` directly.
- `types.ts`:
```ts
export type VstParamId = number & { readonly __vstParamId: unique symbol };
export interface ParameterIdMap { readonly entries: readonly { readonly semanticId: string; readonly vstId: VstParamId }[] }
export interface PresetPathMap { readonly entries: readonly { readonly presetId: string; readonly path: string }[] }
export interface SeedFile { readonly relativePath: string; readonly content: string;
  /** JSON keys (top level) the adapter sets to the session start time in epoch seconds (DS8). */
  readonly sessionStartKeys?: readonly string[] }
export interface ZoomSeedDescriptor { readonly relativePath: string; readonly key: string; readonly steps: readonly number[] }
export interface HostTimeouts { readonly defaultMs: number; readonly longMs: number; readonly heartbeatGapMs: number; readonly uiPumpGapMs: number; readonly abortPanicMs: number }
export interface HostSessionOptions {
  readonly hostExe: string; readonly modulePath: string; readonly classId?: string;
  readonly parameterMap: ParameterIdMap; readonly presetMap: PresetPathMap; readonly seeds?: readonly SeedFile[];
  readonly zoomSeed?: ZoomSeedDescriptor; readonly recordDir: string; readonly workDir: string;
  readonly timeouts?: Partial<HostTimeouts>; readonly clock?: Clock; readonly launcher?: HostLauncher;
  readonly env?: NodeJS.ProcessEnv }
export interface PluginControl {
  setParameter(semanticParameterId: string, normalizedValue: number, options?: { readonly rampDurationMs?: number }): Promise<void>;
  getParameter(semanticParameterId: string): Promise<number>;
  loadPreset(presetId: string): Promise<void>;
  resetToKnownState(): Promise<void>;
}
export type ScheduleItem = TransitionForm | MidiForm;     // from transitions.ts / midi.ts
export interface HostAdapter extends PluginControl {
  readonly component: 'host';
  configure(config: ProcessConfiguration): Promise<ProcessConfiguration>;
  start(wavPath: string, options?: { readonly startSample?: number }): Promise<void>;
  stop(): Promise<StopSummary>;  stats(): Promise<ProcessStats>;
  uploadSchedule(items: readonly ScheduleItem[], options: { readonly atSample: number }): Promise<UploadSummary>;
  clearSchedule(): Promise<number>;  panic(): Promise<readonly NoteRef[]>;
  captureState(): Promise<StateBlob>;  applyState(state: StateBlob): Promise<void>;  registerBaseline(state: StateBlob): void;
  listParameters(): Promise<readonly ParameterDumpEntry[]>;  capabilities(): Promise<HostCapabilities>;
  shutdown(): Promise<HostOutcome>;  abort(reason: string): Promise<HostOutcome>;
  readonly presentation: HostPresentationPort;       // the rung-1 calls PresentationAdapter delegates to
  onEvent(listener: (event: HostEvent) => void): () => void;
}
```
- `protocol.ts`: `PROTOCOL_MAJOR = 1`, `METHODS` (the PD3 tuple `as const`), wire request / result types per method
  (internal; carry `VstParamId`).
- `schemas.ts`: `loadProtocolValidators(): ProtocolValidators` (Ajv2020 strict, `addSchema` each file of
  `../../contracts/host-protocol/` and `../../contracts/host-session/` resolved from `import.meta.url`),
  `validateIncoming(msg)`, `validateSessionRecord(r)`, `validateSessionMarker(m)`.
- `launcher.ts`: the only `child_process` import (FR-110):
  `export interface HostProcessLike { readonly pid: number | undefined; readonly stdin: Writable; readonly stdout: Readable; readonly stderr: Readable; kill(): boolean; once(event: 'exit', l: (code: number | null, signal: NodeJS.Signals | null) => void): this }`;
  `export type HostLauncher = (exe: string, args: readonly string[], env: NodeJS.ProcessEnv) => HostProcessLike;`
  `export const spawnHost: HostLauncher` (`spawn(exe, args, { stdio: ['pipe','pipe','pipe'], windowsHide: true, env })`).
- `clock.ts`: `export interface Clock { now(): number; setTimeout(fn: () => void, ms: number): unknown; clearTimeout(h: unknown): void; setInterval(fn: () => void, ms: number): unknown; clearInterval(h: unknown): void }`;
  `systemClock` (Node `performance.now()` and timers). vitest fake timers drive `systemClock` in the gate cases
  (`vi.useFakeTimers({ toFake: ['setTimeout','clearTimeout','setInterval','clearInterval','performance'] })`).
- `client.ts`: `HostClient` (line framing over `stdout`, `request(method, params, timeoutMs)`, pending map keyed by
  `id`, every incoming line through `validateIncoming`, protocol major check on `host.ready` and on every message
  (FR-082), heartbeat watchdog with DS11's three rules, the protocol log (every sent and received line to
  `<workDir>/protocol.jsonl`), stderr captured to `<workDir>/host-stderr.txt`).
- `session-dir.ts`: `createSessionDir(seeds, now)` (writes `.krate-demo-session` only after
  `validateSessionMarker` accepts it, PD16), `checkSeedPath(relative)` (refuses `..` segments, absolute,
  drive-letter, UNC and root-relative paths before writing anything: `SeedPathRefused`), `rewriteSeedKey(dir, desc,
  value)`, `removeSessionDir(dir)`, `seedHashes(dir, seeds)`.
- `session-record.ts`: `writeSessionRecord(recordDir, record)`; validates with `validateSessionRecord` before writing.
- `adapter.ts`: `openHostSession(options)`: check the module path with Phase 4's `checkModulePath`
  (`src/project/module-path.ts:64`, throws `E_MODULE_SYSTEM_FOLDER` before any spawn, SC-002); create the session dir;
  spawn with `APPDATA` and `USERPROFILE` set to it and `PROGRAMDATA` inherited (FR-100); wait for `host.ready`;
  `plugin.load`; map check (FR-102: every mapped `vstId` in the dump, else `ParameterMapMismatch` listing
  `{semanticId, vstId}` and `plugin.unload`); `state.capture` as the baseline (FR-145). `setParameter` without ramp →
  `param.set`, resolves on the reply; with ramp → refused `not_processing` with no message when not processing,
  otherwise one `schedule.upload` at `atSample = loop sample + 1 s` (realtime) or the next block (unpaced) and resolves on
  `schedule.applied.completedTransitions` naming its transition; rejects on stop / host end (FR-147). `stop`,
  `shutdown` and the session end send `transport.panic` first while alive (FR-111). `abort(reason)`: panic with a 500 ms
  timeout, `kill()`, outcome `killed` (FR-106). Outcome decision (FR-091): exit after an adapter `shutdown` with code 0 →
  `stopped`; adapter killed on a DS11 rule → `hung` (`endReason` names the rule and, for rule 3, the method and id); on
  FR-082 or a message that fails the schemas (PD14) → `version_mismatch` (`endReason` `"protocol_major: expected 1, got
  n"` or `"protocol_violation: <instance path> <Ajv message>"`); on `abort` → `killed` (`endReason` `"abort: <reason>"`);
  non-zero exit before `host.ready` with a stderr line → `refused`; any other exit or stdout close → `crashed`.
  `host-adapter.test.ts` covers each: a fake host that emits a `plugin.edit` with `phase: "drag"` (fails its enum) is
  killed, the record says `version_mismatch` with an `endReason` starting `protocol_violation: /params/phase`, and
  pending calls reject `host_protocol_violation`.
  One session, one host (FR-109): `openHostSession` creates its own session dir, spawns once, and never respawns; after
  any end every call rejects with the end's error and the launcher is not called again.
- `errors.ts`: `HostAdapterError extends Error { readonly name_: HostErrorName; readonly data?: unknown }` where
  `HostErrorName` is the union of FR-084's names plus `UnknownParameter`, `UnknownPreset`, `ParameterMapMismatch`,
  `SeedPathRefused`, `host_crashed`, `host_hung`, `host_aborted`, `host_protocol_violation`, `not_processing`,
  `missing_note_off` (adapter-side, `midi.ts`).
- `transitions.ts` (DS3, FR-103, FR-104, FR-146):
```ts
export type TransitionForm =
  | { readonly kind: 'immediate'; readonly parameter: string; readonly value: number; readonly atMs: number }
  | { readonly kind: 'ramp'; readonly parameter: string; readonly to: number; readonly durationMs: number; readonly atMs: number; readonly from?: number }
  | { readonly kind: 'hold'; readonly durationMs: number }
  | { readonly kind: 'sweep'; readonly parameter: string; readonly from: number; readonly to: number; readonly durationMs: number; readonly halfCycles: number; readonly atMs: number }
  | { readonly kind: 'together'; readonly items: readonly (TransitionForm & { readonly kind: 'immediate' | 'ramp' | 'sweep' })[] };
export function msToSamples(ms: number, sampleRate: number): number;          // Math.round(ms * sr / 1000), ms ≥ 0 (DS10)
export function rampPointStep(blockSize: number): number;                     // PD7
export function rampPoints(startSample: number, from: number, to: number, lengthSamples: number, blockSize: number): readonly { sample: number; value: number }[];
export class CurrentValueCache { get(id: string): number | undefined; set(id: string, v: number): void; drop(id: string): void; dropAll(): void; onHostEvent(e: HostEvent): void }
export interface ExpandContext { readonly sampleRate: number; readonly blockSize: number; readonly firstTransition: number;
  resolve(semanticId: string): { vstId: VstParamId; canAutomate: boolean }; current(semanticId: string): Promise<number> }
export function expandTransitions(forms: readonly TransitionForm[], ctx: ExpandContext): Promise<readonly WireParamEntry[]>;
```
  A hold advances the millisecond cursor; a sweep is `halfCycles` consecutive ramps alternating ends; `together` shares
  sample positions (every member uses the same `rampPointStep` grid from the same start). A ramp or sweep on a
  parameter whose dump entry lacks `canAutomate` throws `ramp_not_automatable` before sending (FR-104).
  `CurrentValueCache.onHostEvent` drops all on `preset.load`, `state.apply`, `state.reset` replies and a
  `plugin.restart` with `kParamValuesChanged`, and one parameter on its `plugin.edit` (FR-146).
- `midi.ts` (FR-105, DS10):
```ts
export interface MidiEvent { readonly timeMs: number; readonly type: 'noteOn' | 'noteOff' | 'controlChange' | 'pitchBend';
  readonly channel?: number; readonly note?: number; readonly velocity?: number; readonly controller?: number; readonly value?: number }
export type MidiForm =
  | { readonly kind: 'note'; readonly atMs: number; readonly note: number; readonly velocity: number; readonly durationMs: number; readonly channel?: number }
  | { readonly kind: 'chord'; readonly atMs: number; readonly notes: readonly number[]; readonly velocity: number; readonly durationMs: number; readonly channel?: number }
  | { readonly kind: 'sequence'; readonly atMs: number; readonly steps: readonly ({ readonly kind: 'event'; readonly event: MidiEvent } | { readonly kind: 'wait'; readonly durationMs: number })[] }
  | { readonly kind: 'wait'; readonly durationMs: number };
export function expandMidi(forms: readonly MidiForm[], options: { readonly sampleRate: number }): readonly WireNoteEntry[];
```
  The cursor advances in milliseconds and each event is rounded once (`msToSamples(cursorMs + timeMs)`), so waits do not
  accumulate rounding error (SC-008). `controlChange` / `pitchBend` throw `unsupported_event_type` with the host's
  capability reason; a `noteOn` with velocity 0, a channel outside 0..15, a note outside 0..127, a velocity outside
  1..127 (`noteOn`) or 0..127 (`noteOff`), and a `sequence` whose `noteOn` has no later `noteOff` of the same channel
  and note (FR-105 "a note with no note-off when the form requires one") throw `value_out_of_range` /
  `missing_note_off` naming the form index and step, before anything is sent.

### 3.22 Orchestrator: `src/presentation/index.ts` (FR-107)

```ts
export interface PresentationAdapter {
  readonly component: 'presentation';
  readonly rungs: { readonly 1: 'host'; readonly 2: 'not_available'; readonly 3: 'refused'; readonly 4: 'refused' };
  openEditor(title: string): Promise<EditorSize>;  closeEditor(): Promise<void>;
  focusWindow(): Promise<{ readonly foreground: boolean }>;
  setWindowSize(width: number, height: number): Promise<{ readonly accepted: boolean } & EditorSize>;
  setContentScale(factor: number): Promise<EditorSize>;  editorSize(): Promise<EditorInfo>;
  setTheme(theme: string): Promise<never>;                // always rejects 'unsupported'
  setZoomStep(step: number): Promise<EditorInfo>;         // close, rewrite seed key to round(steps[step]·100), reopen
  requestRung(rung: 2 | 3 | 4): Promise<never>;           // 2 → not_available, 3 and 4 → refused by name
}
export function createHostPresentationAdapter(host: HostAdapter, zoomSeed?: ZoomSeedDescriptor): PresentationAdapter;
```
`setZoomStep` without a descriptor rejects `unsupported`. Window sizes and scales only; no position.

### 3.23 Fixture DS5 (FR-128)

- `fixture_received_record.h` (new; includes only `<array>`, `<atomic>`, `<cstdint>`):
```cpp
struct FixtureReceivedPoint { std::uint64_t processCall; std::int32_t offset; std::uint32_t id; double value; };
struct FixtureReceivedEvent { std::uint64_t processCall; std::int32_t offset; std::uint16_t type; std::int16_t channel, pitch; float velocity; };
struct FixtureReceivedRecord {
  static constexpr std::uint32_t kMagic = 0x4B44'5235u;  static constexpr std::uint32_t kLayout = 1;
  std::uint32_t magic = kMagic, layout = kLayout;
  std::array<FixtureReceivedPoint, 32768> points{}; std::array<FixtureReceivedEvent, 8192> events{};
  std::atomic<std::uint32_t> pointCount{0}, eventCount{0}, overflow{0};
};
```
- `FixtureProcessor`: `initialize` adds `addEventInput(STR16("Event In"), 16)`; `setBusArrangements` unchanged (audio
  buses only); `process` records every point of every queue and every event (audio thread, relaxed stores, count
  `release`), then renders: output = input · gain (bypass: input) plus a 16-voice sine bank (`440 · 2^((n - 69) / 12)`,
  per-voice `double` phase, amplitude `0.1 · velocity · gain`, silent under bypass), each voice gated on and off at its
  event's `sampleOffset`; `silenceFlags` cleared when any voice sounds. No allocation, lock or presentation include
  (`fixture-isolation.test.mjs` rule 1). State format, parameters, controller, editor, class IDs unchanged.
- `FixtureTestAccess` gains `static const FixtureReceivedRecord& received(FixtureProcessor&)` and
  `static void clearReceived(FixtureProcessor&)` (stopped only).

### 3.24 Records (G11; FR-149, SC-051)

`specs/krate-demo/decisions/hosting.md`: Q1's verdict (:143) and D1 (:217) already read "ruled" / "decided" in the
working tree; G11 rewrites the three places that still say otherwise: :10 (the layout note naming the verdict
`open for the user` becomes a note that Q1 was ruled on 2026-12-13 and held on 2026-12-17), :15 ("D1 waits for the
user's Q1 decision" becomes "D1 decided per the Q1 ruling"), :48 (R2's "verdict \"open for the user\", below" becomes
"ruled, below"). SC-051's search for "open for the user" and "pending: the user's Q1" then finds neither.
`specs/krate-demo/probes/results.md`: P3-12's Records line per D-1; `P5-01` is written only by lane T5.

---

## 4. Contracts

| Contract | Version | Files | Written by | Read by | Checked where read |
|---|---|---|---|---|---|
| Host control protocol | 1 | `apps/krate-demo/contracts/host-protocol/common.schema.json` (`$id urn:krate-demo:host-protocol:v1:common`: envelope, `protocol` const 1, `jsonrpc` const "2.0", error object, `data.name` enum, decimal-string type) and one file per method and notification, stem = name with `.` → `-` and camelCase kept (`plugin-load.schema.json`, `$id urn:krate-demo:host-protocol:v1:plugin-load`, `$defs.request` / `$defs.response`; notifications `$defs.notification`); `fixtures/valid/<stem>/*.json`, `fixtures/invalid/<stem>/*.json`; `host-protocol-contract.test.mjs`; `host-protocol.lock.json` (method and notification lists) | host (responses, notifications), adapter (requests) | host: every request (`protocol` member, field validation, FR-082); adapter: every message through Ajv (PD14) and `host.ready`'s `protocol`; contract test: `$id` major = `v1` for every file |
| Session record | 1 | `apps/krate-demo/contracts/host-session/host-session.schema.json` (`$id urn:krate-demo:host-session:v1`), `fixtures/{valid,invalid}/*.json`, `host-session-contract.test.mjs` | adapter | Phase 10, tests | `schemaVersion` const 1, checked by `validateSessionRecord` before writing and by every reader (Ajv 8.20.0) |
| Session marker | 1 | `apps/krate-demo/contracts/host-session/session-marker.schema.json` (`$id urn:krate-demo:session-marker:v1`; `type: object`, `additionalProperties: false`, required `schemaVersion` const 1, `createdEpochSeconds` and `adapterPid` integers ≥ 0), `fixtures/valid/marker-*.json`, `fixtures/invalid/marker-*.json` (wrong version, missing field, extra key, string pid), tested in `host-session-contract.test.mjs`; the file itself is `.krate-demo-session` in the session dir (PD16) | adapter | host | adapter: `validateSessionMarker` (Ajv) before writing; host: `checkSessionMarker`, the same fields by hand (exit 6 otherwise), and `session_env_test.cpp` runs every marker fixture through it, so writer and reader are tied to one schema |
| `profundum-parameter-ids.json` (test data) | 1 | `apps/krate-demo/host/tests/data/` | hand, derived once | lane P5 case | `{"schemaVersion":1,"source":"plugins/profundum/src/plugin_ids.h:132-250","ids":[...95]}`, the case checks `schemaVersion` and `ids.length == 95` |

Schema fragments:
```json
{ "$schema": "https://json-schema.org/draft/2020-12/schema", "$id": "urn:krate-demo:host-protocol:v1:schedule-upload",
  "$defs": {
    "paramEntry": { "type": "object", "additionalProperties": false, "required": ["sample","kind","id","value","transition"],
      "properties": { "sample": { "$ref": "urn:krate-demo:host-protocol:v1:common#/$defs/sampleCount" }, "kind": { "const": "param" },
        "id": { "type": "integer", "minimum": 0, "maximum": 4294967295 }, "value": { "type": "number", "minimum": 0, "maximum": 1 },
        "transition": { "type": "integer", "minimum": 0 } } },
    "noteEntry": { "type": "object", "additionalProperties": false, "required": ["sample","kind","channel","note"],
      "properties": { "sample": { "$ref": "urn:krate-demo:host-protocol:v1:common#/$defs/sampleCount" }, "kind": { "enum": ["noteOn","noteOff"] },
        "channel": { "type": "integer", "minimum": 0, "maximum": 15 }, "note": { "type": "integer", "minimum": 0, "maximum": 127 },
        "velocity": { "type": "integer", "minimum": 0, "maximum": 127 } } },
    "request": { "type": "object", "required": ["jsonrpc","protocol","id","method","params"],
      "properties": { "method": { "const": "schedule.upload" }, "params": { "type": "object", "additionalProperties": false,
        "required": ["baseSample","entries"], "properties": { "baseSample": { "$ref": "urn:krate-demo:host-protocol:v1:common#/$defs/sampleCount" },
          "entries": { "type": "array", "items": { "oneOf": [ { "$ref": "#/$defs/paramEntry" }, { "$ref": "#/$defs/noteEntry" } ] } } } } } } } }
```
```json
{ "$schema": "https://json-schema.org/draft/2020-12/schema", "$id": "urn:krate-demo:host-session:v1", "type": "object",
  "additionalProperties": false,
  "required": ["schemaVersion","hostExe","hostSha256","modulePath","protocol","startedAt","endedAt","outcome","exit","ok","failures",
               "hostLog","protocolLog","runs","lastStats","lastPanicReleased","seeds","wavMayBeTruncated"],
  "properties": { "schemaVersion": { "const": 1 },
    "outcome": { "enum": ["stopped","crashed","hung","killed","refused","version_mismatch"] },
    "exit": { "type": "object", "properties": { "code": { "type": ["integer","null"] }, "signal": { "type": ["string","null"] } } },
    "ok": { "type": "boolean" },
    "failures": { "type": "array", "items": { "type": "object", "required": ["name","count"],
      "properties": { "name": { "enum": ["wav_ring_overflow","mirror_overflow"] }, "count": { "type": "integer", "minimum": 1 } } } },
    "runs": { "type": "array", "items": { "type": "object", "required": ["wavPath","frames"] } },
    "seeds": { "type": "array", "items": { "type": "object", "required": ["relativePath","sha256Before","sha256After"] } },
    "sessionStartEpochSeconds": { "type": "integer" }, "endReason": { "type": "string", "minLength": 1 } },
  "allOf": [ { "if": { "properties": { "ok": { "const": true } } },
               "then": { "properties": { "outcome": { "const": "stopped" }, "failures": { "maxItems": 0 } } } },
             { "if": { "properties": { "outcome": { "enum": ["version_mismatch","hung","killed"] } } },
               "then": { "required": ["endReason"] } } ] }
```
`endReason` replaces the earlier draft's `abortReason` (an abort's reason is `endReason` `"abort: <reason>"`); it is
required for every outcome the adapter caused, so FR-082's "records the reason" and DS11's rule are in the record
(PD14). Invalid fixtures: `version_mismatch` without `endReason`, `hung` without `endReason`.

The `sampleCount` def accepts a non-negative integer or a decimal string of one (`^[0-9]{1,19}$`), so transport samples
above 2^53 stay exact. **No open object anywhere.** A field holding a screen position cannot validate because every
object in every schema is `additionalProperties: false`, including the two that were open in the first draft:
- `host-log.schema.json`'s notification is a `oneOf` keyed on `event` (`const` per branch), one branch per event of
  section 3.5's `host.log` row, each with a closed `fields` object;
- `common.schema.json`'s error object has `data` (optional only for the JSON-RPC reserved codes -32700 to -32603, where
  it is `{path}` closed when present) as a `oneOf` keyed on `data.name`, one closed branch per FR-084 name
  holding `name`, `path` and exactly the extras of section 3.3's table (`expected`/`got`, `root`, `reason` with its
  enum for `preset_refused`, `index`/`sample`/`loopSample`, `index`/`limit`/`uploadId`, `id`, `transition`);
  `host.error` is `{name, message}` closed.
No schema defines `x`, `y`, `left`, `top`, `right`, `bottom`, `rect` or `position`. Invalid fixtures prove it for every
message kind that carries an object: `window-info/position.json`, `host-log/position.json` (a `monitor_scale_offer`
whose `fields` add `left` and `top`), `error/position.json` (an `editor_unavailable` error whose `data` adds `rect`),
`host-error/position.json`, plus `host-log/unknown-event.json` (SC-026). No demo-file schema, `FORMAT.md`,
Presentation API wire schema or project schema changes.

---

## 5. Dependencies

| Dependency | Version | Where / docs |
|---|---|---|
| VST3 SDK (hosting classes, editorhost platform) | 3.8.1, vendored | `extern/vst3sdk/`; `module.h:110-170`, `plugprovider.h:36-99`, `plugprovider.cpp:127-237`, `parameterchanges.cpp:26`, :114-121, :155-183, `eventlist.cpp:39-72`, `processdata.h` (`HostProcessData::prepare`), `vstpresetfile.h:92-216`, `pluginfactory.h:41-60`, editorhost `iapplication.h:30-37`, `appinit.h:29-35`, `iwindow.h:85-121`, `platform.cpp:78-160`, `window.cpp:60-292` |
| nlohmann/json | v3.12.0, FetchContent | root `CMakeLists.txt:566-575` |
| Catch2 | v3.16.1, FetchContent | root `CMakeLists.txt:453-460` |
| `tests/test_helpers` | repo | `allocation_detector.h:41`, :74-80, :95; `allocation_operator_overrides.h`; `scoped_settings_dir.h:65-91`; `simd_dispatch.h:21` |
| Win32: comctl32 (`SetWindowSubclass`), bcrypt (`BCryptHash`), kernel32 (`CreateWaitableTimerExW`, `PeekNamedPipe`, `GetFinalPathNameByHandleW`) | Windows SDK of the VS 2022 toolchain | learn.microsoft.com pages cited in PD11 and the spike's waitable-timer use (`process_loop.cpp:80-110`) |
| Node.js stdlib: `node:child_process` (src/host/launcher.ts only), `node:crypto` (SHA-256), `node:fs`, `node:os`, `node:path`, `node:stream`, `node:test` | Node ^24.12.0 (`apps/krate-demo/package.json` `engines`) | https://nodejs.org/docs/latest-v24.x/api/child_process.html (spawn `stdio`, `windowsHide`, `env`, `kill`, `'exit'`) |
| Ajv | 8.20.0 (`apps/krate-demo/package.json` dependencies) | `Ajv2020` as Phase 4 uses it (`contracts/project/project-contract.test.mjs`) |
| vitest | 5.1.2 (devDependencies) | `vi.useFakeTimers`, `expectTypeOf`; https://vitest.dev/api/vi.html |
| TypeScript 6.0.3, eslint 10.17.0, typescript-eslint 8.76.0 | `apps/krate-demo/package.json` | unchanged |

Nothing new is added to any `package.json` dependency list. No model, speech, MCP or network library, and no socket or
HTTP header in `apps/krate-demo/host/` (`tools/lint-demo-no-ai.js:63-65`).

---

## 6. Safety design

- **Plugins load from** an absolute `.vst3` path the caller names; refused before `Module::create` inside a system VST3
  folder by the host (section 3.8) and before spawning by the adapter (`checkModulePath`). Tests name only
  `<phase tree>/VST3/Release/KrateDemoFixture.vst3` (the fixture tests' `KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR` pattern,
  `fixture-plugin/tests/CMakeLists.txt`), and lane P5 / W5 / T5 `<phase tree>/VST3/Release/Profundum.vst3` through
  `KRATE_DEMO_PROFUNDUM_VST3`. No search of a plugin folder exists.
- **Settings redirection.** Every real host process runs with `APPDATA` and `USERPROFILE` set to one marked session dir
  (PD16) the adapter creates under `os.tmpdir()` and removes after exit; the host refuses otherwise (exit 6). Seeds
  (`update_state.json` with `last_check_epoch` = session start, `ui_state.json` with `zoom_percent`) are data from the
  caller.
- **In-process C++ cases** (the host's code in the test process, so the test process's environment is what the plugin
  reads). Three rules:
  1. **Every case that loads a product plugin** (every `[.][krate-demo-host-profundum]` and `[.][krate-demo-host-window]`
     case, and the Profundum timing case) holds, before `plugin.load`, a `ScopedSettingsDirRedirect`
     (`tests/test_helpers/scoped_settings_dir.h:65-98`, `APPDATA`) and a `ScopedUserProfile` (`host/tests/
     scoped_user_profile.h`: sets `USERPROFILE` to the same directory with the header's `readEnv` / `writeEnv`,
     :28-60, and restores it in its destructor), declared before every object that can start a settings thread
     (the header's own rule, :80-81). It then writes the seeds the adapter writes (DS8), through
     `seedProductSettings(root, plugin, {zoomPercent?})` in `host_test_support`: `Krate Audio/<Plugin>/update_state.json`
     with `last_check_epoch` = now, and `ui_state.json` with `zoom_percent` where the case sets zoom. Why: Profundum's
     `Controller::initialize` builds its `UpdateChecker` (`plugins/profundum/src/controller/controller.cpp:117`), whose
     constructor reads the state file (`plugins/shared/src/update/update_checker.cpp:23-26`, `loadState` :252-281) from
     `getAppSettingsDirectory` = `%APPDATA%\Krate Audio\<plugin>` (`plugins/shared/src/platform/preset_paths.cpp:53-60`);
     without the redirect a lane case reads the user's real file, and with an empty redirect `didOpen`'s
     `checkForUpdate(false)` (`controller.cpp:923-925`) finds the 24 h cooldown (`update_checker.h:100`,
     `update_checker.cpp:40-45`) passed and `performCheck` fetches the update endpoint (`update_checker.cpp:178-179`): an
     outbound call from `krate_demo_host_tests.exe`. A teardown `CHECK` reads the seed back and requires the same
     `last_check_epoch` (and the same SHA-256 of the file), so a check that ran is a failure.
  2. **Every case that opens an editor in-process**, product or fixture, holds the same pair (FR-127).
  3. **Gate cases** load only the fixture and the test double, which read no settings; the one gate case that opens an
     editor, `KrateDemoHost_InProcessEditorRedirectsProfile` (`settings_test.cpp`, `[settings]`, SC-049's gate clause),
     opens the fixture's editor headless through `PluginUiCalls` (`createEditorView`, `attached(nullptr, ...)`, the Phase 3
     fixture tests' method, `fixture-plugin/tests/fixture_test_support.cpp:526-531`; no top-level window, no desktop)
     under the pair, and asserts that while the view is attached `USERPROFILE` and `APPDATA` both name the case's temp
     directory, that after `removed()` and the scopes' end both read their previous values again, and that nothing
     outside the temp directory was written (the temp directory's own listing is the only one that changes).
  Lanes P5 and W5 also sample the sockets of `krate_demo_host_tests.exe` while its hidden cases run (section 10).
- **Files written:** WAVs, host logs, protocol logs, stderr captures, session records and session dirs, all under a
  per-case temp dir (`std::filesystem::temp_directory_path() / "krate-demo-host-<pid>-<case>"` in C++, `useTempDir` in
  vitest) removed at case end. The host writes only to paths it is given (`--log`, `wavPath`) and never deletes what it
  did not create. No preset save path is reachable from any method.
- **Stopping the host and its notes:** graceful = `host.shutdown` or EOF → panic, stop (note-offs, tail, WAV finalised),
  unload, `host.exiting`, exit 0. Forced = adapter `kill()` on hang, version mismatch or `abort`; nothing sounds because
  nothing plays to a device (FR-021); the WAV is kept with `wavMayBeTruncated: true`. Every adapter end path panics first
  while the host answers (FR-111).
- **What never runs in a test:** an installed plugin, a system VST3 folder, the real `%APPDATA%\Krate Audio` or
  `%USERPROFILE%\Documents\Krate Audio`, a write under `%PROGRAMDATA%`, an audio device, the network, the desktop
  outside lane W5, a product bundle build outside lane P5, pluginval, `gen-screenshots.js`, CI. `IPlatform::kill`
  (a `MessageBox`) is never called.

---

## 7. Test plan

### 7.1 `krate_demo_host_tests` (C++, Catch2)

Executable rules: exactly one TU includes `allocation_operator_overrides.h` (`host_alloc_overrides.cpp`;
`dsp/CLAUDE.md:230`); `host_test_main.cpp` calls `Krate::DSP::pinSimdDispatchForTests()` (the exe links KrateDSP through
`krate_demo_fixture_core` → `KratePluginsShared`), `enableFTZDAZ`, `WarnAbout::NoAssertions`, and
`SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)` through `User32Library` (window.h). Tags
`[krate-demo][host]` plus a topic. Gate command:
`node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '[krate-demo]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_host_tests krate_demo_fixture_tests`.
Every case that opens a host session uses `HostSessionFixture` (owns a `TestUiThread`, an `InMemoryTransport`, the
temp dir, the seam-count teardown `CHECK`s on `offUiCalls`, `audioWaits`, `ipcWaits`, `handlerCallsOnAudio`,
`handlerCallsOffUi`; FR-124). **Message log for SC-026:** when `KRATE_DEMO_HOST_MESSAGE_DIR` is set (test code only,
never read by the host core, PD12), the fixture appends every line its `InMemoryTransport` carries in either direction
to `<dir>/<case name>-<pid>-<n>.jsonl` as `{"dir": "out"|"in", "line": <the line>}`; the NATIVE lane creates that
directory under the OS temp directory before `run-gate.js`, validates it afterwards (section 8) and removes it. Null depth: `null_depth.h` (`20·log10(rms(a-b)/rms(a))` per channel
over overlapping frames, worst channel; never a digest).

| SC | File | Case (tags after `[krate-demo][host]`) | Assertion |
|---|---|---|---|
| SC-001 | `load_test.cpp` | `KrateDemoHost_LoadsFixtureByExplicitPath` `[load]` | class ID `E6E4FE57C136AA06A827A45704697E0B`, 2 params, setup calls `kResultOk` / `kNotImplemented`, thread `ui`; unload then load succeeds |
| FR-003 | `load_test.cpp` | `KrateDemoHost_PicksClassById` `[load]` | a test-double factory with two audio-module classes (DS15 `loadFromFactory`): no `classId` → `class_not_found` whose message names both IDs, nothing created; each ID → that class loaded (`classInfo.classId`); an unknown ID → `class_not_found` |
| SC-002 | `path_guard_test.cpp` | `KrateDemoHost_RefusesSystemVst3Folders` `[load]` | 7 cases (env stand-ins under the temp dir; the junction is made by a test helper with `DeviceIoControl(FSCTL_SET_REPARSE_POINT)`, which needs no privilege) → `module_path_refused`, 0 `Module::create` log lines |
| SC-003 | `dump_test.cpp` | `KrateDemoHost_DumpsFixtureParameters`, `KrateDemoHost_DumpReportsDoubleFlags` `[dump]` | fixture 2 entries, bypass 2 strings; double: every flag as reported |
| DS13 | `dump_test.cpp` | `KrateDemoHost_DumpBoundsValueStrings` `[dump]` | double parameters with `stepCount` 256 (257 strings, no `valueStringsOmitted`) and 300 (`valueStringsOmitted: true`, no `valueStrings`, and 0 `getParamStringByValue` calls for its steps in the call log) |
| SC-004 | `param_test.cpp` | `KrateDemoHost_SetsAndReadsFixtureParameters` `[param]` | 0.25 / 0.75 (bypass: steps), 2 blocks, `param.get` and a fresh controller's readback of `state.capture` within 1e-6 |
| SC-005 | `param_test.cpp` | `KrateDemoHost_RefusesQ15AndBadSets` `[param]` | double: instant set applied; ramp → `ramp_not_automatable`, 0 applied; read-only → `parameter_read_only`; 1.5, unknown ID; missing `transition` → -32602 `/params/entries/0/transition` |
| SC-006, FR-037 | `schedule_test.cpp` | `KrateDemoHost_RampDeliveredAtOffsets` `[schedule]` | every point in its block at `sample - blockStart` (delivery records), fixture record matches, mirror last = target, span within one block; one `transition` record per transition (section 3.10) with `requestedSamples` = L, `firstScheduled` = start, `lastScheduled` = start + L, `firstApplied` / `lastApplied` equal to the first and last delivery record's applied sample, and no key outside the record's list |
| PD5, FR-033 | `schedule_test.cpp` | `KrateDemoHost_RefusesUploadOverCapacity`, `KrateDemoHost_RefusesUploadTooCloseDuringRun`, `KrateDemoHost_ConfigureRevalidatesQueue`, `KrateDemoHost_UploadDuringResetNeverReadsFreedDump` `[schedule]` | section 3.12's capacity tests |
| FR-038 | `schedule_test.cpp` | `KrateDemoHost_ClearReportsDropped` `[schedule]` | 40 entries queued over 40 blocks, `schedule.clear` after block 10 while processing: `dropped` + the entries the delivery log shows applied = 40, `dropped` ≥ 1, the final `schedule.applied` of the upload has `dropped` equal to it, and no entry is delivered after the clear's block; while stopped, a clear of 2 queued uploads reports their total and the next start delivers nothing |
| SC-007 | `schedule_test.cpp` | `KrateDemoHost_SameSampleEntriesOneBlock` `[schedule]` | one block, one offset, upload order |
| SC-008 | `midi_test.cpp` | `KrateDemoHost_DeliversNotes`, `KrateDemoHost_RefusesNotesWithoutEventBus` `[midi]` | one note on at sample 1000 and off at 5000 (block 256): each in the block FR-034 gives at offset `sample − blockStart` in the delivery log and the fixture's received record, 0 mismatches in `schedule.applied`; a 3-note chord at sample 2000: three `noteOn` events in one block at one offset, upload order kept; P1-07 shape (26 of 26 over ≥ 7000 unpaced blocks); velocities 1/127 and 1.0; channels 0 and 15; CC / pitch bend refused `unsupported_event_type`; repeated note-on preceded by note-off at the same offset; `note_unmatched`; double without bus: `no_event_bus`, 0 events. The note, chord and sequence uploads are read from the checked-in `host/tests/data/midi-expected.json` (`{schemaVersion: 1, sampleRate, forms: MidiForm[], entries: wire entries}`), the file the vitest half compares `expandMidi(forms)` with, so `midi.ts` and the Catch2 schedule are the same entries (read-only; no case writes it) |
| SC-009 | `schedule_test.cpp` | `KrateDemoHost_UnpacedRunsDeliverIdentically`, `KrateDemoHost_RealtimeRunsDeliverIdentically` `[schedule]` | identical delivery samples; realtime 2 s each, second upload ≥ 1 s ahead, 0 `schedule_in_past` |
| SC-010 | `render_test.cpp` | `KrateDemoHost_FixtureRendersRepeatably` `[render]` | two fresh sessions, unpaced, null ≤ -80 dB, identical delivery |
| SC-011 | `midi_test.cpp` | `KrateDemoHost_ReleasesNotesOnEveryEnd` `[midi]` | panic, stop, clear+stop, EOF, framing error: note-off per held note in the next block, sounding set empty |
| SC-012, FR-062 | `preset_test.cpp` | `KrateDemoHost_LoadsFixturePreset`, `KrateDemoHost_RefusesForeignPreset` `[preset]` | `PresetFile::savePreset` in the temp dir, load, readback; double-class preset → `foreign_class`; `.txt` → `not_vstpreset`; missing → `missing`; a preset the test holds open with share mode 0 (`CreateFileW`, so `fopen` fails while `GetFileAttributesW` sees the file) → `unreadable`; the saved preset truncated by 16 bytes (its chunk list no longer reads) → `load_failed`; state bytes unchanged after every refusal |
| SC-013 | `state_test.cpp` | `KrateDemoHost_ResetRestoresDefaults` `[state]` | component bytes equal the initial capture; 2 s render nulls ≤ -80 dB against a fresh session |
| SC-014 | `state_test.cpp` | `KrateDemoHost_ApplyRestoresState` `[state]` | readback = S byte for byte; renders null ≤ -80 dB |
| SC-015 | `threads_test.cpp` | `KrateDemoHost_ThreadSeamCatchesViolation`, `KrateDemoHost_WaitSeamCatchesAudioWait`, `KrateDemoHost_WaitSeamCatchesIpcWait` `[threads]`; every fixture teardown | seeded counts 1 (the ipc one: a test-only handler that calls `sync::Event::waitFor` on the ipc thread); teardown counts 0 |
| DS11, PD8 | `ipc_test.cpp` | `KrateDemoHost_HeartbeatContinuesDuringLongStop` `[ipc][wallclock]` (the heartbeat count is relative to elapsed time, so the case runs in run-gate's quiet `[wallclock]` pass, root `CLAUDE.md` "Wall-clock bars") | the test double with `getTailSamples` = 3 s at 48 kHz, realtime pacing, block 256, `tailBlocks` default (563 blocks); `process.stop` sent, then `host.ping` 20 ms later: the ping's reply is written before the stop's reply (the IPC loop was not blocked; ordering, not time); between the stop request and its reply the transport carries ≥ ⌊elapsed / 250 ms⌋ − 2 `host.heartbeat` lines (≥ 10 for the 3 s tail), `elapsed` measured by the case on the same steady clock (a count relative to the elapsed time, no wall-clock bar); `ipcWaits` 0; the stop's steps and threads as SC-036 |
| DS11, PD8 | `ipc_test.cpp` | `KrateDemoHost_StartAndPanicNeverBlockIpc` `[ipc]` | `process.start` and `transport.panic` (three notes held) each followed at once by `host.ping`: every reply arrives, `ipcWaits` 0, the panic reply lists the three notes |
| FR-087, FR-054 | `ipc_test.cpp` | `KrateDemoHost_EofShutsDownOnUiThread`, `KrateDemoHost_FramingErrorShutsDownOnUiThread` `[ipc]` | the fixture loaded, editor-less, a run processing with three notes held; the in-memory transport is closed (or fed a line that is not JSON): note-offs in the next block, every `unload` / `terminate` / release step logged with thread `ui`, `host.exiting {reason: "stdin_closed"}` (or `"framing_error"`) is the last line written, the `QuitFn` ran on the UI thread, the test UI loop returned, the IPC and writer threads joined, seam counters 0 |
| SC-016 | `threads_test.cpp` | `KrateDemoHost_LoopNeverWaitsOnUi_CapacityHolds`, `KrateDemoHost_LoopNeverWaitsOnUi_Overflow` `[threads]` | 10 000 blocks while UI held (60 s safety, no bar); A: 0 overflows, all N in order; B: 136 overflows, first 64 in order, finals equal last applied |
| SC-017 | `alloc_test.cpp` | `KrateDemoHost_AudioThreadAllocatesNothing`, `KrateDemoHost_AllocationProbeSeesAudioThreadNew` `[alloc]` | 0 with `audioThreadOptedIn` true; seeded `new` ≥ 1 |
| SC-018 | `render_test.cpp` | `KrateDemoHost_WavFormatPerConfiguration`, `KrateDemoHost_PacingModesRenderAlike` `[render]` | tag 3, 32 bit, rate, channels, frames = blocks·bs for 44100/32, 48000/256, 96000/4096; mono refused `invalid_configuration` (the fixture accepts only stereo in and out, `fixture_processor.cpp:50-55`); realtime 2 s vs unpaced ≤ -80 dB, identical delivery |
| SC-020 | `handler_test.cpp` | `KrateDemoHost_ForwardsPluginEdits`, `KrateDemoHost_ReportsRestartFlags` `[handler]` | logs and notifications, 5 values at offset 0 of following blocks; `restartComponent` names two flags, `unhandled` 1<<30 |
| SC-021 headless | `window_headless_test.cpp` | `KrateDemoHost_WindowOpsNeedEditor` `[window]` | every window method → `editor_unavailable` |
| SC-023 | `wav_test.cpp` | `KrateDemoHost_CountsWavRingOverflow` `[wav]` | ring 1 block, writer held: stats and stop reply `wavRingOverflows > 0` |
| SC-024 | `protocol_test.cpp` | `KrateDemoHost_RefusesOtherProtocolMajor` `[protocol]` | -32001 then a valid request succeeds |
| smoke (not SC-026 evidence) | `protocol_test.cpp` | `KrateDemoHost_MessagesMatchContractFixtures` `[protocol]` | every message kind a gate session emits has the key set and JSON types of its valid contract fixture (read-only from `KRATE_DEMO_REPO_ROOT`); a fast early warning. SC-026's gate half is Ajv over the message logs (section 8) |
| FR-148, PD16 | `session_env_test.cpp` | `KrateDemoHost_RefusesInvalidSessionMarker`, `KrateDemoHost_SessionDirThroughShortNameAndJunction` `[session]` | section 3.9 |
| PD9 | `pipe_transport_test.cpp` | `KrateDemoHost_PipeTransportReadsLines` `[ipc]` | over a `CreatePipe` pair: a line written in two halves 5 ms apart is read once, whole; a 1 MiB line is read whole; `NoData` while the pipe is empty, never a block; closing the write end gives `Eof` (`ERROR_BROKEN_PIPE`); a file handle is refused as not a pipe (exit-2 path) |
| SpscRing | `sync_test.cpp` | `KrateDemoHost_RingsHoldExactCapacity` `[sync]` | section 3.11 |
| SC-049 gate clause, FR-127 | `settings_test.cpp` | `KrateDemoHost_InProcessEditorRedirectsProfile` `[settings]` | section 6, rule 3 |
| FR-061, PD6 | `handler_test.cpp` | `KrateDemoHost_HandlerCallsFromOtherThreads` `[handler]` | section 3.17 |
| SC-034 | `load_test.cpp` | `KrateDemoHost_HoldsOneInstance` `[load]` | `plugin_already_loaded`, instance still answers |
| SC-035 | `process_test.cpp` | `KrateDemoHost_PassesProcessContextAndSilentInput` `[process]` | double record per block, 100 blocks |
| FR-020 | `process_test.cpp` | `KrateDemoHost_RefusesConfigurationOutsideSets` `[process]` | `sampleRate` 22050 → `invalid_configuration` `/params/sampleRate`; `blockSize` 16 and 8192 → `/params/blockSize`; `channels: "mono"` on the fixture → `/params/channels`; `maxPointsPerBlock` 5, `maxEventsPerBlock` 63 → their paths; after each refusal `process.configure {}` returns the unchanged effective configuration; each of the six FR-020 rates and block sizes 32 and 4096 accepted |
| SC-036 | `stop_test.cpp` | `KrateDemoHost_StopRunsStepsInOrder` `[process]` | five steps and threads, tail count, frame count |
| SC-037, FR-061 | `dump_test.cpp` | `KrateDemoHost_RereadsDumpOnRestart` `[dump]` | `kParamValuesChanged`: new value and string, one `dump_reread`; `kParamTitlesChanged` alone (the double renames a parameter, then restarts): the dump is marked stale, the next `plugin.listParameters` shows the new title and logs one more `dump_reread`, and a `schedule.upload` after it validates against the new snapshot; `kLatencyChanged`: latency in stats |
| SC-038 | `state_test.cpp` | `KrateDemoHost_RefusesStateWhileProcessing` `[state]` | `processing_active`, bytes unchanged; after stop both succeed |
| SC-044 | `cycles_test.cpp` | `KrateDemoHost_RunsSeveralCycles` `[process]` | three WAVs, stats reset, queued entries in cycle 2 only, start refused while running, empty panic list while stopped, capture names last block, one component creation |
| SC-045 | `cycles_test.cpp` | `KrateDemoHost_StartSampleSetsTransport` `[process]` | `96000 + k·256`, entry at 97000 in block 3 offset 232, tail re-run identical, `schedule_in_past`, negative refused |
| SC-046 C++ | `param_test.cpp` | `KrateDemoHost_SetReplyFollowsController`, `KrateDemoHost_RampCompletionFollowsMirror` `[param]` | reply after `setParamNormalized` (call order log); completion after the UI mirror of the last point |
| FR-031 (spec B-7) | `param_test.cpp` | `KrateDemoHost_SetReplyNamesTheCarryingBlock` `[param]` | `TestSeams::onAfterLiveFold` holds the audio thread between a block's fold and its publish while `param.set` is sent; the reply's block equals the delivery record's block of that point, and its sample is `block · 256` |
| SC-050 code | `window_test.cpp` (hidden) | see lane W5 | — |

Hidden and timing cases (never in a gate):

| SC | File | Case and tags | Lane |
|---|---|---|---|
| SC-001, 003, 004, 005, 010, 011, 012, 013, 014 on Profundum | `profundum_test.cpp` | `KrateDemoHostProfundum_LoadsByExplicitPath`, `_DumpMatchesEnum`, `_SetsEveryAutomatableParameter`, `_Q15On1001`, `_RendersRepeatably` (realtime, ≤ -80 dB), `_PanicLeavesSilence` (≤ -100 dBFS), `_PresetsAndForeignRefusal`, `_ResetRestoresDefaults`, `_ApplyRestoresState`; `[.][krate-demo-host-profundum]`. Each holds the section 6 rule-1 redirect and seeds, and CHECKs the seed unchanged at teardown | P5 |
| SC-021, SC-050, FR-073 | `window_test.cpp` | `KrateDemoHostWindow_ProfundumSizesAndScales`, `_UserCloseKeepsProcessing`, `_ResetReopensAtScale`, `_MonitorScaleNeverForwarded` (asserts `scaleCalls().other == 0` after the 1.25 and 1.5 offers and `hostRequest == 1` after `window.setContentScale 2`, section 3.16), `_PluginResizeHonoured` (the test calls the editor window's `IPlugFrame::resizeView` on the UI thread with the view, both reached through `HostTestAccess::editorFrame` / `editorView` (spec B-2), and a rect the view's `checkSizeConstraint` accepts, as a plugin's zoom change does: the window's client size, `onSize`'s argument and `window.info` all equal it, one `resize_view` log line with `accepted: true`; a rect `checkSizeConstraint` changes is applied as changed and logged so; the record also lists any `resizeView` Profundum itself sent during the five zoom steps, an observation, not a condition); `[.][krate-demo-host-window]`. Each holds the section 6 rule-1 redirect and seeds (zoom per case) | W5 |
| SC-022 | `specs/krate-demo-phase5/evidence/lane-w5-window.mjs`, function `sc022HostOriginatedChanges` (lane code, never a gate) | the lane imports `openHostSession` from `apps/krate-demo/src/host/index.ts` (Node 24 type stripping, section 3.21) and drives the real host: Profundum by explicit build-tree path, a lane-side parameter map `{macroWeight: 100, voiceMode: 1, morphPosition: 105}`, zoom seed 100, `presentation.openEditor("krate-demo-w5-<pid>")` at content scale 1, a realtime run. Per control (MacroWeight knob, VoiceMode segment control, MorphIndicatorSlider, MorphPosition read-out): two captures of the control's rect with no change; one `uploadSchedule` of an immediate transition one second ahead (P1-04's values: 100 → 0.8, 1 → 1.0, 105 → 0.6; results.md P1-04 "Check 3" / "Check 4"); wait for the `schedule.applied` event with `final: true` naming that transition (FR-147: the UI thread has mirrored it), then 200 ms for the redraw; one capture. Captures: Phase 3 lane W's method, `measureWindow(title)` (`apps/krate-demo/probes/capture/window-rect.mjs:72`) and `regionOnMonitor` (:57) for the client origin, then `captureArgs` with `ddagrab` (`ffmpeg-probe.mjs:91`) on the control's rect offset by that origin. **Rects are lane data only** (DS12: nothing positional in the host or the protocol): `evidence/lane-w5-control-rects.json` holds each control's client-relative rect at zoom 100 / scale 1, summed from `plugins/profundum/resources/editor.uidesc` origins as P1-04 did (VoiceMode `:135` + `:138` = 170, 24, 120 × 24; MacroWeight `:148` + `:149` + `:166` = 648, 110, 40 × 40; slider `:148` + `:174` + `:184` + `:191` = 344, 458, 476 × 24; read-out `... + :193` = 848, 460, 96 × 20; lines re-read this session), with those line numbers and the `origin` / `size` strings; the lane re-reads the named lines at its HEAD and stops with "control rects stale" when a string differs. Pass: no-change pair 0 pixels, change pair > 0 pixels, for all four; no input synthesised | W5 |
| SC-019 | `pacing_test.cpp` | `KrateDemoHost_RealtimePacingBound` `[krate-demo][host][performance]`; `KrateDemoHostProfundum_RealtimePacingBound` `[.][krate-demo-host-profundum][performance]` (prints `P5-01-RESULT {json}`) | T5 |

### 7.2 `krate_demo_fixture_tests` additions (FR-128)

`fixture_voice_test.cpp`: `KrateDemoFixture_HasEventInput` (one event bus, 16 channels), `KrateDemoFixture_NoteGatesTone`
(note on at offset 100: samples before 0, after non-zero; off at 300: silent after), `KrateDemoFixture_RecordsReceivedPoints`
(points and events recorded with offsets, magic and layout set, overflow 0), all `[krate-demo][fixture][voice]`. Every
Phase 3 case stays green (run in the same gate).

### 7.3 vitest gate (`tests/unit/`, default config)

| SC | File | Cases |
|---|---|---|
| SC-002 TS | `host-module-path.test.ts` | the seven paths refused, launcher called 0 times |
| SC-005, 006, 007, 048 TS | `host-transitions.test.ts` | ramps 0, 1, 255, 256, 257, 48000 samples × blocks 32, 256, 4096; hold, sweep, together; non-automatable ramp 0 messages; cache rules |
| SC-008 TS, FR-105 | `host-midi.test.ts` | `llround` placement at 44.1 / 48 kHz, D ∈ {1, 250, 1000}, T ∈ {0, 333}, waits W ∈ {1, 500}; `expandMidi(forms)` deep-equals the `entries` of `apps/krate-demo/host/tests/data/midi-expected.json`, the file the Catch2 `KrateDemoHost_DeliversNotes` uploads (SC-008 "midi.ts produces the same entries"); rejections, each before any message: `controlChange` and `pitchBend` (`unsupported_event_type`), `noteOn` velocity 0, channel 16, note 128, velocity 128 (`value_out_of_range`), a `sequence` with a `noteOn` and no matching `noteOff` (`missing_note_off`) |
| SC-011, 016, 023, 024, 041, 042, 044, 046, 047 TS | `host-adapter.test.ts` (in-memory fake host, fake timers) | panic first on stop / shutdown; mirror_overflow and wav_ring_overflow → `ok: false`; exit 3235774465 → `crashed`; heartbeat gap 2250 / not 2000 → `hung`; frozen pump → `hung`; 5 s `state.reset` inside 30 s not hung; `abort` → `killed` with `endReason` `abort: <reason>`; protocol 2 → `version_mismatch` with `endReason` `protocol_major: ...`; a schema-invalid `plugin.edit` (`phase: "drag"`) → `version_mismatch` with `endReason` `protocol_violation: /params/phase ...` and pending calls rejected `host_protocol_violation`; DS11 kills carry `endReason`; heartbeats every 250 ms through a 10 s pending `process.stop` (the fake host keeps beating while the stop is pending, PD8) → `stopped`, not `hung`, and a fake host that stops beating during the stop → `hung` at 2000 ms; per-method timeouts; map mismatch → unload; start / stop / start record; setParameter resolution; baseline |
| SC-028 TS, 040, 049 TS, FR-109 | `host-session-dir.test.ts` | epochs 2 apart on fake timers; caller content never used for a start-time key; seed path refusals; env of the spawn; the marker written validates against `session-marker.schema.json`; two `openHostSession` calls get two distinct session dirs and the launcher is called once per session; after a session's host ends (crash, kill, shutdown) every further call rejects and the launcher count stays 1 |
| SC-031 | `host-api-types.test.ts` | `expectTypeOf` on every `PluginControl` and `PresentationAdapter` ID parameter = `string`; a type-level `ContainsVstParamId<T>` is `false` for `PluginControl`, `PresentationAdapter`, `HostAdapter`'s method signatures except `listParameters`; a text scan of `src/host/*.ts` and `src/presentation/*.ts` exports lists `VstParamId` only in `ParameterIdMap`, `ParameterDumpEntry` and the internal `protocol.ts` and `transitions.ts`, which the scan skips; a second case asserts no entry module re-exports from either (section 13, D-3; spec B-1) |
| SC-021 headless | `presentation-adapter.test.ts` | `setZoomStep` without descriptor → `unsupported`; rungs 3 and 4 refused, rung 2 `not_available`; `setTheme` rejects |
| framing | `host-fake-spawn.test.ts` | the fake host as a real child (`node tests/helpers/fake-host.ts`): spawn, ready, request, exit code delivery (no timers faked) |
| SC-029 | `source-scan.test.ts` (changed) | `child_process` allowed only in `src/host/`; a planted import elsewhere fails; `worker_threads` everywhere fails |

The fake host: `tests/helpers/fake-host-core.ts` (protocol behaviour, scriptable), `fake-host-process.ts` (an in-memory
`HostProcessLike` for fake-timer cases), `fake-host.ts` (a script over stdin / stdout for the spawn case).

### 7.4 Opt-in vitest (`tests/host-real/`, `npm run test:host`, PD17)

| File | Needs | Lane | SC |
|---|---|---|---|
| `host-real.test.ts` | `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_FIXTURE_VST3` | native lane (G8, G12), CI `native-windows` | SC-004 native half, SC-023 real (abort → killed, external `process.kill(pid)` → crashed), SC-025 (1) and (3), SC-026 (every message Ajv-valid), SC-039 (manifest XML in the exe bytes), SC-046 native, SC-047 native, SC-049 native; **FR-087 over a real pipe**: a session on the fixture runs a `state.capture` / `state.apply` round trip and a `schedule.upload` of 4000 `param` entries (one line of more than 64 KiB, which the pipe delivers in several reads; accepted, `accepted` = 4000), starts a run with three notes held, then the adapter's launcher handle closes the child's stdin without `host.shutdown`: the last stdout line is `host.exiting {reason: "stdin_closed"}`, the exit code is 0, the outcome is `stopped`, the WAV is finalised and the host log shows the three note-offs and every unload step on thread `ui` |
| `host-gate-messages.test.ts` | `KRATE_DEMO_HOST_MESSAGE_DIR` (the gate's message logs, section 7.1) | native lane right after `run-gate.js`, CI `native-windows` after the shard run | SC-026 gate half: every `.jsonl` line of every file validates with `validateIncoming` (`out` lines) or the request schemas (`in` lines), Ajv2020 strict over the real schemas; the case fails when the directory is missing, empty, or holds no `host.ready`, no `host.heartbeat`, no error response or no `schedule.applied` (so a lane that lost the logs cannot pass); failures name file, line number and Ajv path |
| `host-window.test.ts` | the above + `KRATE_DEMO_PROFUNDUM_VST3` + `KRATE_DEMO_WINDOW_LANE=1` | W5 | SC-021 zoom steps, SC-025 (2), SC-049 preset-folder half |
| `host-profundum.adapter.test.ts` | `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_PROFUNDUM_VST3` | P5 | SC-004, SC-006, SC-012, SC-047 on Profundum |

### 7.5 `node --test`

| File | SC |
|---|---|
| `contracts/host-protocol/host-protocol-contract.test.mjs` | SC-026 (valid and invalid fixtures, the position fixtures of every object-carrying kind included, section 4; lock file lists the 26 methods and 9 notifications; every `$id` v1; a scan of every schema finds no object without `additionalProperties: false` and no property named `x`, `y`, `left`, `top`, `right`, `bottom`, `rect` or `position`) |
| `contracts/host-session/host-session-contract.test.mjs` | SC-026 (six outcomes, `ok` / `failures` required, `ok: true` only with `stopped` and no failures, `endReason` required for `version_mismatch` / `hung` / `killed`); the session marker's valid and invalid fixtures |
| `host/tests/host-source-rules.test.mjs` | SC-015, SC-017 source halves, SC-029 input injection: FR-124 names only in `host_sync.{h,cpp}`; controller / view / component-state method names called (as `->name(` or `.name(`) only in `plugin_ui_calls.cpp`: `setParamNormalized`, `getParamNormalized`, `getParameterInfo`, `getParamStringByValue`, `getParameterCount`, `setComponentState`, `setComponentHandler`, `setState`, `getState` (IComponent and IEditController alike, which is why both state wrappers live in that file, section 3.16), `createView`, `isPlatformTypeSupported`, `attached`, `removed`, `onSize`, `getSize`, `onFocus`, `canResize`, `checkSizeConstraint`, `setFrame`, `setContentScaleFactor`; `onKeyDown`, `onKeyUp`, `onWheel` called nowhere in `host/src`, `plugin_ui_calls.cpp` included (FR-088: the host never delivers a key or wheel event to a view); malloc family absent from PD10's audio-loop TUs; `SendInput`, `mouse_event`, `keybd_event`, `WM_(L\|R\|M)BUTTON*`, `WM_MOUSE*`, `WM_KEY*`, `WM_CHAR` absent; `IPlatform` absent from `host/src` except `app_main.cpp` (PD2); a call whose receiver is declared with a wrapper type (`PluginUiCalls` / `PluginComponentCalls`) and never with a raw controller / view / component type is the sanctioned route, not a hit (spec B-3); self-tests on planted copies, one per name: a `controller->setState(` in `state_blob.cpp`, a `component->getState(` in `plugin_session.cpp`, a `view->onFocus(` in `editor_window.cpp`, `isPlatformTypeSupported` in `editor_window.cpp`, and `onKeyDown` / `onKeyUp` / `onWheel` in `plugin_ui_calls.cpp` and in `editor_window.cpp` are each one hit |
| `fixture-plugin/tests/fixture-isolation.test.mjs` | SC-043 |

### 7.6 SCs proved only by a lane

SC-019 (T5), SC-021 window half, SC-022 (`lane-w5-window.mjs` `sc022HostOriginatedChanges`, section 7.1), SC-025 (2), SC-028 sockets, SC-050 (W5), the Profundum halves of SC-001,
003 to 006, 010 to 014, 047 (P5), SC-027 (native lane G12, P5, W5 each record listings), SC-033 (CI: job
`native-windows` and `orchestrator-windows` green, `ci.yml` `build-windows` green).

---

## 8. Build integration

- **`apps/krate-demo/package.json` scripts:** `test:contracts` →
  `node --test --test-reporter=tap "contracts/project/*.test.mjs" "contracts/host-protocol/*.test.mjs" "contracts/host-session/*.test.mjs"`
  (the `contract-globs.test.ts` rule: every glob matches files); `test:host` → `vitest run --config vitest.host.config.ts`.
  The host source check runs from the repo root (below), not through a package script. `tsconfig.json` `include` gains
  `vitest.host.config.ts`.
- **CMake:** section 3.1; `host/tests/CMakeLists.txt` mirrors the fixture's (enumerated TU list; links
  `krate_demo_host_core`, `krate_demo_fixture_core`, `sdk_hosting`, `Catch2::Catch2`, `test_helpers`,
  `nlohmann_json::nlohmann_json`; compile defs `KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR`, `KRATE_DEMO_REPO_ROOT`;
  `add_dependencies(... KrateDemoFixture krate_demo_host)`; `krate_plugin_set_warnings`; `catch_discover_tests`).
- **Reach tools (FR-132, FR-134):** `tools/affected-tests.js` `SCAN_ROOTS` (:48) gains `apps/krate-demo/host`; `OWN_AREA`
  (:51) gains `apps\/krate-demo\/host`; `includeGraph` (:209-226) gains one allowance: an includer under
  `apps/krate-demo/host/tests/` may resolve into `apps/krate-demo/fixture-plugin` (PD13), never the reverse;
  `suiteOf` (:230-237) maps `apps/krate-demo/host/tests/` to `krate_demo_host_tests`; self-test (e) mirrors (d)
  (:642-679): host scanned, probes not, a host source change reaches `krate_demo_host_tests`, a fixture header change
  reaches both suites, a host header never resolves into a product TU, and `timingVerdict` of a host `[performance]` TU is
  timing true. `tools/tidy-changed-files.js` (`SCAN_ROOTS` :39, area regex :58, self-test :188-216) and
  `tools/header-consumers.js` (:40, :47, :83, :88-118, :134) get the same root, area and allowance, each with a self-test
  case.
- **clang-tidy (FR-133, DS14):** `tools/run-clang-tidy.ps1` target `krate-demo` (:307-319) and `all` (:337-353) gain
  `apps/krate-demo/host/src`, `apps/krate-demo/host/tests` as sources and include dirs plus the editorhost source dir;
  the filter (:494-499) adds `apps[/\\]krate-demo[/\\]host[/\\]`; the `-Target` help (:33) names the host.
  `run-clang-tidy.sh` unchanged. Run: `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4`.
- **`tools/lint-demo-plugin-names.js` (FR-136):** `targetFiles` (:59-67) adds `walk(repoRoot, `${APP}/host/src`, any, out)`;
  the header comment (:9-12) and one self-test case (a planted `profundum` in `host/src/x.cpp` is one hit; one in
  `host/tests/x.cpp` is none).
- **`tools/lint-demo-no-ai.js`:** unchanged (FR-135); its native rules already read `apps/krate-demo/host/`.
- **`tools/lint-plugin-roster.js`:** its ci.yml check expects 4 `hashFiles(...)` keys (:183-188, the fourth is
  `presentation-windows`'s); it becomes 3 for `ci.yml`, and the lint also reads `demo-ci.yml` and expects 1 key there
  listing every plugin's `CMakeLists.txt`, so the moved cache key keeps its roster guard. Self-test updated.
- **`.github/workflows/demo-ci.yml` (FR-138, FR-139):** the contract step runs `npm run test:contracts` (now three
  globs); new steps in `orchestrator-windows`: `host source rules` (`node --test --test-reporter=tap "apps/krate-demo/host/tests/*.test.mjs"`)
  and `fixture isolation` (`node --test --test-reporter=tap "apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs"`),
  each with the TAP count script. New job `native-windows` (`windows-2022`, `timeout-minutes: 60`): the
  `presentation-windows` steps moved verbatim (FetchContent cache, MSVC dev cmd, pinned ccache, restore-only ccache,
  configure ON with installs OFF), build `krate_demo_host krate_demo_host_tests KrateDemoFixture krate_demo_fixture_tests
  krate_presentation_vst3 shared_tests`, `check-build-warnings.js`, the positive bundle control (exit 1 expected), tests
  through `tools/ci-test-shard.js` with the manifest `krate_demo_host_tests`, `krate_demo_fixture_tests`, `shared_tests`
  (the per-push filter drops `[.]`, `[long]` and timing cases; `shared_tests` runs whole as `presentation-windows` did
  today, a superset of its `[presentation]` cases) with `KRATE_DEMO_HOST_MESSAGE_DIR` set to a directory under
  `${{ runner.temp }}`, then `npm ci`, `npm run test:host -- tests/host-real/host-gate-messages.test.ts` with that
  directory (SC-026 gate half) and `npm run test:host -- tests/host-real/host-real.test.ts`
  with `KRATE_DEMO_HOST_EXE=build/bin/krate_demo_host.exe` and `KRATE_DEMO_FIXTURE_VST3=build/VST3/Release/KrateDemoFixture.vst3`
  (Ninja layout, as the moved job's paths). Neither is a `node --test` glob, so `lint-gate-mirrors-ci.js` (which mirrors
  `node --test "<glob>"`, `node tools/lint-*.js` and `gen-*.js --check` commands, its header :8-12) asks for no commit-gate
  entry for them; they need build output, which a commit hook does not have. Path filters already include
  `apps/krate-demo/**`, `plugins/**`, `tools/**`, `tests/**`.
- **`.github/workflows/ci.yml`:** delete `presentation-windows` (:1735-1830); delete the fixture and contract-presentation
  entries at :10-11, :23-24 and in the `shared` filter :109-110; the comment at :763 names `demo-ci.yml native-windows`.
- **Commit-gate mirror (`tools/hooks/guard-ci-gates.js` NODE_SUITES :117-127, `tools/lint-gate-mirrors-ci.js`):** the
  `contracts/project` entry becomes the three-glob argument list; two new entries (`cwd: '.'`) for
  `apps/krate-demo/host/tests/*.test.mjs` and `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs`
  (`deps: []`); `node tools/lint-gate-mirrors-ci.js` green.
- **Gate lanes:** NATIVE: build `krate_demo_host krate_demo_host_tests KrateDemoFixture krate_demo_fixture_tests` in
  `build/krate-demo-probes` capped; create `<OS temp>/krate-demo-host-messages-<run>` and set
  `KRATE_DEMO_HOST_MESSAGE_DIR` to it; the run-gate command of 7.1 (its shards inherit the environment:
  `run-gate.js:254-255` spawns with `crashDumps.wrap`'s `env`, which defaults to `process.env`,
  `tools/test-crash-dumps.js:60-64`; CI's `ci-test-shard.js:283` spawns without `env`, so Node's default, the parent's);
  then `npm run test:host -- tests/host-real/host-gate-messages.test.ts` from `apps/krate-demo` with the same variable
  (SC-026's gate half; the message logs exist only after the shards, so this runs in the NATIVE lane, not ORCH); then
  remove the directory. ORCH: `npm run typecheck`, `npm run lint`, `npm
  test`, `npm run test:contracts`, the two `node --test` files above, `npm run check:no-ai`, `npm run
  check:plugin-names`. TOOLING: the changed tools' self-tests, `yaml valid` on both workflows, the scope lints. The
  native lane after G8 also runs `npm run test:host -- tests/host-real/host-real.test.ts` with the phase tree's paths
  (fixture only, installs nothing).

---

## 9. Plugin-side changes

None to any product plugin's source, parameters, state, presets, `process()` or `plugins/shared/src/` (spec Non-goals).
The only plugin-shaped change is the fixture's processor (DS5, section 3.23), which is not a product. Lints that stay
green and why: `lint-plugin-editor-baseline`, `lint-plugin-state-paths`, `lint-audio-thread-allocations`,
`lint-process-allocation-probe`, `lint-block-rate-probe` (they walk `plugins/`; nothing there changes);
`lint-presentation-api-guard` and `check-presentation-absent` (no product bundle gains the interface); `lint-odr`
(section 12); `lint-demo-no-ai` (no socket header or call in the host); `lint-plugin-roster` (updated with the move,
section 8). The default look of every plugin cannot change: no uidesc, view or resource is touched, so no screenshot
refresh, pluginval or XSLT step is needed.

---

## 10. Lanes that need the user or the main loop

Each is a script under `specs/krate-demo-phase5/evidence/` with an entry in `evidence/lanes.md` (Phase 3's table form:
SC, why a lane, what the runner does first, exact command, what it runs, record, pass, status). Shared helpers in
`lane-common.mjs`: `busyMachine()` (Phase 3's process list), the SC-027 listing (path, size, mtime, SHA-256 of the three
system VST3 folders, `%PROGRAMDATA%\Krate Audio`, the real `%APPDATA%\Krate Audio`, `%USERPROFILE%\Documents\Krate Audio`),
SHA-256 of binaries, the HEAD commit. Order: P5, W5, T5, then CI.

| Lane | First | Command | Runs | Record |
|---|---|---|---|---|
| P5 Profundum integration (main loop, unattended) | nothing else running (`busyMachine()` empty) | `node specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs` | listing before; `cmake --build build/krate-demo-probes --config Release --target Profundum krate_demo_host krate_demo_host_tests -- -m:2 /nr:false` (installs OFF, cache lines 988 / 991 checked first, else the lane stops); each `[.][krate-demo-host-profundum]` case except the `[performance]` one by name from `bin/Release/krate_demo_host_tests.exe` with `KRATE_DEMO_PROFUNDUM_VST3=<tree>/VST3/Release/Profundum.vst3` (each case holds the section 6 rule-1 redirect and seeds itself; the lane samples the test exe's sockets every 100 ms while it runs, as SC-028 samples the host, and fails on any non-loopback TCP connection or UDP endpoint); `npm run test:host -- tests/host-real/host-profundum.adapter.test.ts`; listing after | `specs/krate-demo-phase5/evidence/records/lane-p5/` (case output, null depths, listings, HEAD, SHA-256 of `Profundum.vst3` binary, `krate_demo_host.exe`, `krate_demo_host_tests.exe`) |
| W5 window (main loop, unattended) | unlocked interactive desktop; nothing else running; the three binaries exist and lane P5's record names HEAD and the same SHA-256s, else "run lane P5 first" (builds nothing); FFmpeg with `ddagrab`, checked as Phase 3 lane W precondition 3 does (`ffmpeg -hide_banner -h filter=ddagrab` exits 0 and prints `Filter ddagrab`, else "ffmpeg/ddagrab missing"; FFmpeg was not installed at the 2026-12-13 survey, so this is the user's install step); `lane-w5-control-rects.json`'s uidesc lines still read as recorded | `node specs/krate-demo-phase5/evidence/lane-w5-window.mjs` | the `[.][krate-demo-host-window]` cases by name (each holds the section 6 rule-1 redirect and seeds; the test exe's sockets sampled every 100 ms while they run, so `didOpen`'s update check would be seen); `npm run test:host -- tests/host-real/host-window.test.ts` with `KRATE_DEMO_WINDOW_LANE=1`; `sc022HostOriginatedChanges` (section 7.1, SC-022: the four controls, rects from the lane data file, window found by its title through `measureWindow`, never by the host, DS12); socket sampling of the host PID every 100 ms through the owner-PID tables `GetExtendedTcpTable` / `GetExtendedUdpTable` (SC-028, spec B-16); listings | `records/lane-w5/` (binaries' SHA-256, the four controls' crops and SHA-256, no-change and change pixel counts per control (SC-022), the rect file and the uidesc lines it was checked against, socket samples of the host and of the test exe, session records, listings, `judgement.md` the main loop fills) |
| T5 CPU (main loop, alone, idle) | nothing else running, not straight after a heavy job; lane P5's record for HEAD | `node specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs` | `node tools/run-cpu-tests.js --check --no-long --bin build/krate-demo-probes/bin/Release --base <phase base> krate_demo_host_tests` (on STALE / NOT BUILT one capped build of `krate_demo_host_tests`, then `--check` again; a second failure ends the lane); then the same without `--check`, alone; on `SKIP krate_demo_host_tests (no timing case affected` the PD14 fallback `pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe <tree>/bin/Release/krate_demo_host_tests.exe -InputFile <file: KrateDemoHost_RealtimePacingBound>`; then the Profundum case through `pin-perf-cores.ps1` with its name and `KRATE_DEMO_PROFUNDUM_VST3`, after a 20 s settle; fails unless both case names appear among the cases run; a fail is re-run once after 60 s of idle | `P5-01` in `specs/krate-demo/probes/results.md` (Question, Procedure, Environment, Records, Result, Answer), `records/lane-t5/result.json` |
| CI (the user) | the user opens the roadmap-wide pull request into `main` | none | `demo-ci.yml` `native-windows` and `orchestrator-windows`; `ci.yml` `build-windows` | job log lines quoted in `specs/krate-demo-phase5/compliance.md` |

`<phase base>` = the parent of Phase 5's first code commit, written into `lanes.md` by the build stage. Not needed:
pluginval, `gen-screenshots.js`, voice files, an authoring trial, a recording.

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | `sdk_hosting` already compiles some hosting sources, so the core's source list duplicates symbols | G3 reads the SDK's hosting target list and lists only the missing files; a duplicate is a link error caught by the first build |
| R2 | The audio thread allocates inside SDK code it calls (`EventList::addEvent` copies, `HostProcessData`) | Only fixed-size SDK paths are called after configure (`eventlist.cpp:64-72`); parameter changes are the host's own (PD4); SC-017's case runs over the test double, which allocates nothing, so any count is host or SDK code on the audio path |
| R3 | `WM_DPICHANGED` sent by the test hook is not what the OS sends on a real monitor move | The subclass handles both messages the OS sends (`WM_GETDPISCALEDSIZE`, `WM_DPICHANGED`); lane W5 can add a real move if a second monitor exists, recorded as an extra, never required |
| R4 | `static_cast` from the bundle's `IComponent*` to the test exe's `FixtureProcessor` reads a different layout | Same headers and compiler for both; the record's magic and layout version are asserted before any read; the class ID is checked first (PD13) |
| R5 | Fake-timer cases and real child processes mix badly | Fake-timer cases use the in-memory process only; the one spawn case uses real timers and no wall-clock bar |
| R6 | The Windows exit code 3235774465 is not representable through `process.exit` in a script | SC-023's crash case runs on the in-memory process, which reports that code; the real-host crash case uses `process.kill(pid)` |
| R7 | Removing `presentation-windows` breaks a lint or record that names it | `lint-plugin-roster.js` updated (section 8); `results.md` P3-12's `pending: CI presentation-windows` and `check-records.mjs` rule 10 (a pending CI job must be a `ci.yml` job, :267-276) need a decision (section 13, D-1) |
| R8 | A gate shard holds 4 s for the realtime cases and 10 000-block cases are slow | Unpaced everywhere except SC-009 / SC-018's 2 s runs; no case asserts wall clock; a case above 15 s on the dev box is split |
| R9 | Heartbeat starvation under a heavy gate makes the adapter's vitest real-host case flaky | Real-host vitest cases run in the native lane alone, never beside a gate; the hang rules apply only in the adapter, and gate cases on fake timers prove them |
| R10 | The host's per-session `USERPROFILE` makes a plugin create `Documents\Krate Audio` inside the session dir | Expected and removed with the dir; SC-049 checks it holds nothing the run did not seed |
| R11 | The fixture's added event bus changes a Phase 3 case's bus count assertion | `grep` found no `getBusCount` / `kEvent` assertion in `fixture-plugin/tests/*.cpp`; the full fixture suite runs in G2's gate |
| R13 | A continuation (`process.start`, `process.stop`, `transport.panic`, section 3.4) is never answered, so the adapter sees a 30 s hang instead of an error | Every pending record is owned by `RpcServer` and answered on every path: completion, a refusal at any step (the error goes to the pending id), and the shutdown chain, which answers every pending request with the reserved `-32603` (message "host shutting down", no `data`, which the
common schema allows for reserved codes) before `host.exiting`; `HostSessionFixture`'s teardown CHECKs that no pending record is left |
| R12 | `hosting.md` FR-149 wording fails `check-records.mjs` rule 6 (`Q1_VERDICTS = ['held','overturned','open for the user']`, :50, :419-443) | `check-records.mjs` is run by no gate, CI job or workflow (grep this session); section 13, D-1 |

---

## 12. ODR and name record (FR-140)

Before G3, G4, G5, G6 and G2 each run `grep -rn "class <Name>\|struct <Name>" dsp/ plugins/ apps/ tools/` for every new
name and record the result in `specs/krate-demo-phase5/evidence/odr.md`; `node tools/lint-odr.js` closes G12. Names:
the `Krate::DemoHost::sync` types (`ThreadRole`, `Mutex`, `Event`, `PacingTimer`, `SeamCounts`), `HostError`, `RpcError`,
`Outcome`, `MethodSpec`, `Request`, `LineTransport`, `PipeTransport`, `InMemoryTransport`, `RpcServer`, `UiDispatcher`,
`SystemRoots`, `HostLog`, `AudioLogRecord`, `WriterThread`, `SpscRing`, `AudioRing`, `WavWriter`,
`FixedParamValueQueue`, `FixedParameterChanges`, `ScheduleEntry`, `ScheduleBatch`, `UploadContext`, `CapacityLedger`,
`ScheduleCursor`, `NoteTracker`, `MirrorEntry`, `Mirror`, `ProcessConfig`, `ProcessLoop`, `PluginSession`,
`PluginUiCalls`, `PluginComponentCalls`, `ParameterDump`, `DumpSnapshot`, `PendingReply`, `HostComponentHandler`,
`StateBlobs`, `EditorWindow`, `HostMethods`, `HostApp`, `TestSeams`, `HostTestAccess`, `HostSessionFixture`,
`TestUiThread`, `ScopedUserProfile`, `TestDoubleProcessor`, `TestDoubleController`,
`FixtureReceivedPoint`, `FixtureReceivedEvent`, `FixtureReceivedRecord`. All in `Krate::DemoHost` (fixture names in
`Krate::DemoFixture`); the spike's `Krate::...` names under `apps/krate-demo/probes/` are a different namespace and are
never linked into the same binary.

---

## 13. Decisions needed

**Ruled 2026-12-17:** every item as recommended (spec Clarifications, "Session 2026-12-17 (plan rulings)").

- **D-1, the Phase 1 records checker.** FR-149 makes `hosting.md` Q1 read "ruled: the dedicated host" (already in the
  working tree at :143); `apps/krate-demo/probes/checks/check-records.mjs` rule 6 accepts only `held`, `overturned` or
  `open for the user` (:50, :419-443), and rule 10 rejects `results.md` P3-12's `pending: CI presentation-windows` once
  that job leaves `ci.yml`. FR-001 forbids editing `apps/krate-demo/probes/`. No gate, CI job or workflow runs the
  checker. Recommendation: leave the checker as Phase 1 / 3 history and record in `hosting.md` and in P3-12 (its Records
  line becomes `pending: CI native-windows (demo-ci.yml)`) that the checker predates these rulings; alternative: allow a
  two-line probes edit (`Q1_VERDICTS` gains a `ruled:` prefix; rule 10 also reads `demo-ci.yml` jobs) with self-test
  cases.
- **D-2, the host tests link the fixture core and read the bundle's record through a cast** (PD13, R4), and the reach
  tools gain a one-way host-to-fixture include allowance (section 8). Alternative: a fixture-only extra interface on the
  processor queried with `queryInterface`, which changes the fixture's interface list. Recommendation: PD13.
- **D-3, SC-031's reading.** DS2's `ParameterIdMap` and FR-030's dump (`listParameters`, which Phase 6 joins) must carry
  VST `ParamID`s, so "no exported type has a member typed as a VST ParamID" cannot hold for them. The plan brands the
  type (`VstParamId`) and checks that no operation of `PluginControl`, `PresentationAdapter` or `HostAdapter` (except
  `listParameters`) takes or returns it, with `ParameterIdMap` and `ParameterDumpEntry` as the named exceptions.
  Recommendation: accept this reading and add it to SC-031's row.
- **D-4, `ci.yml`'s `shared` filter.** Removing `apps/krate-demo/contracts/presentation/**` and `fixture-plugin/**`
  from the `shared` filter (:109-110) means a fixture-only change no longer runs `ci.yml`'s shared jobs; `demo-ci.yml`
  covers it. Recommendation: remove them (FR-138 says the fixture's legs leave `ci.yml`).
- **D-5, `lint-plugin-roster.js` gains `demo-ci.yml`** (section 8), a tool outside the spec's list of changed files, so
  the moved FetchContent cache key keeps its plugin-roster guard. Recommendation: yes; the alternative is a demo-ci key
  without the per-plugin `CMakeLists.txt` list, which can serve a stale `_deps` cache.
- **D-6, the outcome of a schema-invalid host message.** FR-091 has six outcomes and none names a protocol violation.
  The plan records it as `version_mismatch` with `endReason` `protocol_violation: ...` (PD14): FR-082 is the adapter
  refusing a host whose messages break the contract, FR-091's `version_mismatch` is "the adapter killed the child on
  FR-082", and `crashed` is reserved for exits the adapter did not request. Alternative: a seventh outcome
  `protocol_violation` in FR-091, SC-026's outcome list and the session schema's enum (a spec change). Recommendation:
  the plan's mapping, with the spec's FR-091 sentence for `version_mismatch` gaining "or on a message that fails the
  host protocol schemas (PD14)" and FR-090 gaining `endReason` so the record holds the reason FR-082 asks for.

---

## Review notes

- Citations that moved since the spec was verified: the fixture's CMake block is at `CMakeLists.txt:687-689` (spec
  :674-676); nlohmann/json at :566-575 (spec :555-568); `presentation-windows` at `ci.yml:1735-1830` and its filters at
  :10-11, :23-24, :109-110 (spec :1723-1785, :22-23, :104-105); the tidy target at `run-clang-tidy.ps1:307-319` and its
  filter at :494-499 (spec :294-302, :480-484); `Module::create` at `module.h:160`.
- PD5's event limit is half of `maxEventsPerBlock` per window of `blockSize` samples, so panic and inserted note-offs
  always fit; with the default 512, 256 scheduled events per block window is far above any demo's density.
- Review round of 2026-12-17 (22 issues). None rejected. Where the plan took a different route from the suggested
  resolution, the reason:
  - Heartbeat during long requests: the IPC thread never blocks (continuations, PD8, section 3.4) instead of a separate
    heartbeat thread. A separate thread would keep DS11 rule (1) quiet even while the IPC loop was stuck on a wait,
    hiding the stall the rule exists to find. No `ipcBusyWith` field was added: with no blocking step on the IPC
    thread there is nothing for it to name, and a pending `process.stop` is already covered by DS11 rule (3) with its
    30 s timeout (PD18); the UI steps of the stop set `uiBusyWith` as every UI method does. `ipcWaits` makes a future
    blocking step a gate failure.
  - SC-026 gate half: the message logs are validated by an opt-in vitest file (`host-gate-messages.test.ts`), not a
    `node --test` file, because `lint-gate-mirrors-ci.js` requires every CI `node --test "<glob>"` to run in the commit
    gate (its header :8-12), which has no build output.
  - FR-037: `requestedSamples` is derived (`lastScheduled − firstScheduled`), exact by PD7's construction, so the upload
    schema needs no per-transition duration field; the requested milliseconds stay in the adapter's protocol log.
  - PD14: a schema violation maps to `version_mismatch` with `endReason`; the seventh outcome is raised as D-6 rather
    than adopted, because it changes FR-091, SC-026 and the session schema's enum.
  - The two end-of-file shutdown issues (contract-safety and dep-reality lenses) are one defect; both are resolved by
    the shutdown chain of section 3.20 and the `ipc_test.cpp` cases.
  - FR-073's plugin-originated `resizeView` is driven by the test through the frame interface in the hidden window
    case, because nothing guarantees Profundum itself calls `resizeView` during the lane; what Profundum sends is
    recorded as an observation.
  - `schedule_in_past` while processing: the exact boundary is tested on `validateUpload` with a given loop sample,
    and the live run only with a base that is refused whatever the loop did meanwhile, because pausing the audio thread
    for a test would itself break FR-029.
