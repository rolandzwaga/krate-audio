# Krate Demo Phase 5: ODR and name record (FR-140, plan §12)

Written by T001 (`specs/krate-demo-phase5/tasks.md` "T001" step 3, rule 11) on 2026-12-17 at the phase base
`9ce9b9df6ef1d4247c0d0d6151a64906d8b8e98c`, before any Phase 5 type exists. A task that introduces a namespace-scope
class, struct, enum or alias name not in this table searches it first (rule 11) and puts the result in its notes.
`node tools/lint-odr.js` closes the phase (T082).

## Method

- **Names:** every name of plan §12; the names T001 step 3 adds (`StartOptions`, `HostReply`, `InMemoryTransport`,
  `TestUiThread`, `HostSessionFixture`, `HostTestAccess`, `ScopedUserProfile`, `TestDoubleOptions`, `TestDoubleParam`,
  `TestDoubleBlockRecord`, `TestDoubleHandle`, `WavInfo`, `PendingReply`, `DumpSnapshot`, `FixtureVoice`); and the
  namespace-scope names the plan's §3 signature blocks declare that §12 omits: `HostErrorName` (plan §3.3, :335),
  `LoadedClass` (§3.16, :780), `Lock` (§3.2, :300, `Krate::DemoHost::sync`) and `On` (§3.4, :369). Class-nested names
  of the plan (`Busy`, `Kind`, `Read`, `Pacing`, `ScaleOrigin`, `ScaleCalls`, `HostApp::TransportFactory`,
  `HostApp::QuitFn`) are member names, not namespace-scope names, and are not listed.
- **Grep (rule 11), per name:** `grep -rnw "<Name>" dsp plugins tests tools apps --include=*.h --include=*.hpp
  --include=*.cpp --exclude-dir=node_modules`, from the repository root. A name with at most 12 word hits lists every
  hit; a name with more gives the count per area.
- **Declarations:** of those word hits, the lines that declare the name as a type (`class|struct|union <Name>`
  followed by `:`, `{`, `;` or the end of the line; `enum [class] <Name>`; `using <Name> =`; `typedef ... <Name>;`).
  Each declaration's enclosing scope was then read in its file; the verdict cites it.
- **Planned namespace:** host names in `Krate::DemoHost` (`Krate::DemoHost::sync` for `host_sync.h`), host test support
  in `Krate::DemoHost::Test`, fixture names in `Krate::DemoFixture` (tasks.md rule 11; `HostTestAccess` in
  `Krate::DemoHost`, T003 step 4).
- **Existing namespaces:** `Krate::DemoHost` does not exist anywhere in `dsp plugins tests tools apps` today (grep for
  `namespace (Krate::)?DemoHost` finds nothing). `Krate::DemoFixture` exists only in
  `apps/krate-demo/fixture-plugin/{src,tests}` (Phase 3), and none of the four new fixture names
  (`FixtureReceivedPoint`, `FixtureReceivedEvent`, `FixtureReceivedRecord`, `FixtureVoice`) has a single word hit there.
- **The spike:** every named namespace under `apps/krate-demo/probes/` is `KrateDemo::Probe` (for example
  `host-spike/src/rpc_server.h:16`, `ui_dispatcher.h:7`, `wav_writer.h:11`, `process_loop.h:26`,
  `plugin_session.h:23`, `spike_app.h:29`), not `Krate::...` as plan §12 words it. Plan §12 and FR-001: the spike is
  never linked into a Phase 5 binary, so its same-named classes are a different qualified name in a different
  binary.

## Result

**No hit in `Krate::DemoHost` or `Krate::DemoFixture`. No STOP.** 67 names searched; 54 have no word hit at all; the
13 with hits are either spike-only (`KrateDemo::Probe`) or defined in another namespace or a test-local scope.

## Record

| Name | Planned namespace | Word hits (rule-11 grep) | Type declarations among them (file:line) | Verdict |
|---|---|---|---|---|
| `ThreadRole` | `Krate::DemoHost::sync` | none | none | No hit. Clear. |
| `Mutex` | `Krate::DemoHost::sync` | none | none | No hit. Clear. |
| `Event` | `Krate::DemoHost::sync` | 890 word hits: dsp 52, plugins/disrumpo/src 3, plugins/disrumpo/tests 11, plugins/gradus/src 9, plugins/gradus/tests 60, plugins/innexus/src 5, plugins/innexus/tests 16, plugins/iterum/src 3, plugins/iterum/tests 1, plugins/membrum/src 7, plugins/membrum/tests 137, plugins/profundum/src 9, plugins/profundum/tests 10, plugins/ruinae/src 24, plugins/ruinae/tests 112, plugins/seraphis/src 9, plugins/seraphis/tests 126, plugins/shared/src 32, plugins/shared/tests 160, plugins/vorago/src 12, plugins/vorago/tests 25, tests 33, tools 24, apps/krate-demo/fixture-plugin 1, apps/krate-demo/probes 9 | `dsp/include/krate/dsp/processors/slow_event_scheduler.h:187` `struct Event {`<br>`dsp/tests/unit/systems/mass_compressor_test.cpp:94` `struct Event {`<br>`plugins/membrum/tests/unit/voice_pool/test_retirement_voice_time.cpp:129` `struct Event`<br>`plugins/profundum/tests/integration/main_page_render_set_test.cpp:335` `using Event = ProcessorFixture::ScriptedEvent;`<br>`plugins/ruinae/tests/integration/mod_matrix_grid_test.cpp:1485` `struct Event {`<br>`tests/test_helpers/seraphis_chain.h:72` `struct Event {` | Every definition is in another scope: `Krate::DSP::SlowEventScheduler::Event` (nested), anonymous / unity namespaces of test TUs, `TestUtils::SeraphisChainScript::Event` (nested), a function-local alias, a class-nested struct in a test. None in `Krate::DemoHost`. Clear. Caution (not an ODR hit): `Steinberg::Vst::Event` (`extern/vst3sdk/pluginterfaces/vst/ivstevents.h:142`) shares the name; a host TU that names both must qualify one (no `using namespace` of both). |
| `PacingTimer` | `Krate::DemoHost::sync` | none | none | No hit. Clear. |
| `SeamCounts` | `Krate::DemoHost::sync` | none | none | No hit. Clear. |
| `HostError` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `RpcError` | `Krate::DemoHost` | 53 word hits: apps/krate-demo/probes 53 | `apps/krate-demo/probes/host-spike/src/rpc_server.h:24` `struct RpcError { int code; std::string message; nlohmann::json data; };` | Spike only (`KrateDemo::Probe`, never linked into a Phase 5 binary, plan §12). Clear. |
| `Outcome` | `Krate::DemoHost` | dsp/tests/unit/systems/profundum_note_behaviour_test_helpers.h:32, plugins/disrumpo/tests/unit/preset/serialization_round_trip_test.cpp:1651, plugins/disrumpo/tests/unit/preset/serialization_round_trip_test.cpp:1657, plugins/membrum/tests/unit/voice_pool/test_fast_release_denormals.cpp:64, plugins/membrum/tests/unit/voice_pool/test_fast_release_denormals.cpp:73, plugins/membrum/tests/unit/voice_pool/test_fast_release_denormals.cpp:96, plugins/membrum/tests/unit/voice_pool/test_fast_release_denormals.cpp:144, plugins/membrum/tests/unit/voice_pool/test_fast_release_denormals.cpp:169, plugins/seraphis/tests/integration/param_perf_test.cpp:45 | `plugins/disrumpo/tests/unit/preset/serialization_round_trip_test.cpp:1651` `struct Outcome {`<br>`plugins/membrum/tests/unit/voice_pool/test_fast_release_denormals.cpp:64` `struct Outcome` | Both definitions are test-local: a function-local struct (`serialization_round_trip_test.cpp:1651`, inside a `TEST_CASE`) and a struct in the anonymous / unity namespace of `test_fast_release_denormals.cpp` (:30-32). The other hits are comments. Clear. |
| `MethodSpec` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `Request` | `Krate::DemoHost` | 30 word hits: dsp 6, plugins/disrumpo/src 4, plugins/innexus/tests 1, plugins/membrum/src 4, plugins/membrum/tests 4, plugins/ruinae/tests 1, plugins/shared/src 4, plugins/shared/tests 4, apps/krate-demo/fixture-plugin 2 | `plugins/membrum/src/voice_pool/strike_norm_table.h:184` `struct Request` | The one definition is class-nested `Membrum::StrikeNormTable::Request` (`strike_norm_table.h:72`, :74). `presentation_controller_adapter.cpp:41` is a template parameter; `test_libcurl_fetch.cpp` names `httplib::Request`; the rest are comments. Clear. |
| `LineTransport` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `PipeTransport` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `InMemoryTransport` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `RpcServer` | `Krate::DemoHost` | 35 word hits: apps/krate-demo/probes 35 | `apps/krate-demo/probes/host-spike/src/rpc_server.h:21` `class RpcServer;`<br>`apps/krate-demo/probes/host-spike/src/rpc_server.h:33` `friend class RpcServer;`<br>`apps/krate-demo/probes/host-spike/src/rpc_server.h:46` `class RpcServer {`<br>`apps/krate-demo/probes/host-spike/src/spike_app.h:34` `class RpcServer;` | Spike only (`KrateDemo::Probe`, never linked into a Phase 5 binary, plan §12). Clear. |
| `UiDispatcher` | `Krate::DemoHost` | 30 word hits: apps/krate-demo/probes 30 | `apps/krate-demo/probes/host-spike/src/process_loop.h:29` `class UiDispatcher;`<br>`apps/krate-demo/probes/host-spike/src/rpc_server.h:20` `class UiDispatcher;`<br>`apps/krate-demo/probes/host-spike/src/spike_app.h:33` `class UiDispatcher;`<br>`apps/krate-demo/probes/host-spike/src/ui_dispatcher.cpp:36` `struct UiDispatcher::State {`<br>`apps/krate-demo/probes/host-spike/src/ui_dispatcher.h:9` `class UiDispatcher {` | Spike only (`KrateDemo::Probe`, never linked into a Phase 5 binary, plan §12). Clear. (The fixture plugin's dispatcher file `fixture_ui_dispatcher.h` declares no `UiDispatcher`: zero word hits there.) |
| `SystemRoots` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `HostLog` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `AudioLogRecord` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `WriterThread` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `SpscRing` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `AudioRing` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `WavWriter` | `Krate::DemoHost` | 17 word hits: apps/krate-demo/probes 17 | `apps/krate-demo/probes/host-spike/src/process_loop.h:30` `class WavWriter;`<br>`apps/krate-demo/probes/host-spike/src/wav_writer.h:13` `class WavWriter {` | Spike only (`KrateDemo::Probe`, never linked into a Phase 5 binary, plan §12). Clear. |
| `FixedParamValueQueue` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `FixedParameterChanges` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `ScheduleEntry` | `Krate::DemoHost` | dsp/tests/unit/systems/profundum_core_excitation_test.cpp:219, dsp/tests/unit/systems/profundum_core_excitation_test.cpp:227, dsp/tests/unit/systems/profundum_core_excitation_test.cpp:555, dsp/tests/unit/systems/profundum_core_excitation_test.cpp:573, dsp/tests/unit/systems/profundum_core_excitation_test.cpp:632, dsp/tests/unit/systems/profundum_core_excitation_test.cpp:644 | `dsp/tests/unit/systems/profundum_core_excitation_test.cpp:219` `struct ScheduleEntry {` | Test-local struct in the anonymous / unity namespace of a DSP test TU (`profundum_core_excitation_test.cpp:51`, :57). Clear. |
| `ScheduleBatch` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `UploadContext` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `CapacityLedger` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `ScheduleCursor` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `NoteTracker` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `MirrorEntry` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `Mirror` | `Krate::DemoHost` | 19 word hits: dsp 12, plugins/membrum/src 1, plugins/membrum/tests 4, plugins/ruinae/tests 1, tools 1 | none | Comments only (no declaration). Clear. |
| `ProcessConfig` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `ProcessLoop` | `Krate::DemoHost` | 49 word hits: apps/krate-demo/probes 49 | `apps/krate-demo/probes/host-spike/src/process_loop.h:44` `class ProcessLoop {` | Spike only (`KrateDemo::Probe`, never linked into a Phase 5 binary, plan §12). Clear. |
| `PluginSession` | `Krate::DemoHost` | 35 word hits: apps/krate-demo/probes 35 | `apps/krate-demo/probes/host-spike/src/plugin_session.h:32` `class PluginSession {`<br>`apps/krate-demo/probes/host-spike/src/spike_app.h:35` `class PluginSession;` | Spike only (`KrateDemo::Probe`, never linked into a Phase 5 binary, plan §12). Clear. |
| `PluginUiCalls` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `PluginComponentCalls` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `ParameterDump` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `DumpSnapshot` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `PendingReply` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `HostComponentHandler` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `StateBlobs` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `EditorWindow` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `HostMethods` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `HostApp` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `TestSeams` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `HostTestAccess` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `HostSessionFixture` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `TestUiThread` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `ScopedUserProfile` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `TestDoubleProcessor` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `TestDoubleController` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `FixtureReceivedPoint` | `Krate::DemoFixture` | none | none | No hit. Clear. |
| `FixtureReceivedEvent` | `Krate::DemoFixture` | none | none | No hit. Clear. |
| `FixtureReceivedRecord` | `Krate::DemoFixture` | none | none | No hit. Clear. |
| `StartOptions` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `HostReply` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `TestDoubleOptions` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `TestDoubleParam` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `TestDoubleBlockRecord` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `TestDoubleHandle` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `WavInfo` | `Krate::DemoHost::Test` | none | none | No hit. Clear. |
| `FixtureVoice` | `Krate::DemoFixture` | none | none | No hit. Clear. |
| `HostErrorName` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `LoadedClass` | `Krate::DemoHost` | none | none | No hit. Clear. |
| `Lock` | `Krate::DemoHost::sync` | 281 word hits: dsp 230, plugins/disrumpo/src 2, plugins/membrum/src 3, plugins/profundum/src 7, plugins/profundum/tests 22, plugins/ruinae/src 1, tools 16 | none | No `Lock` type declared anywhere in the scanned trees (word hits are enumerators such as `Krate::DSP::AnchorOscillator::Mode::Lock` (`anchor_oscillator.h:59`) and comments). Clear. |
| `On` | `Krate::DemoHost` | 350 word hits: dsp 115, plugins/disrumpo/src 9, plugins/disrumpo/tests 6, plugins/gradus/src 2, plugins/gradus/tests 1, plugins/innexus/src 7, plugins/innexus/tests 3, plugins/iterum/src 9, plugins/iterum/tests 8, plugins/membrum/src 13, plugins/membrum/tests 19, plugins/profundum/src 8, plugins/profundum/tests 5, plugins/ruinae/src 15, plugins/ruinae/tests 10, plugins/seraphis/src 8, plugins/seraphis/tests 7, plugins/shared/src 9, plugins/shared/tests 2, plugins/vorago/src 10, plugins/vorago/tests 33, tests 2, tools 7, apps/krate-demo/fixture-plugin 1, apps/krate-demo/probes 41 | `apps/krate-demo/probes/host-spike/src/presentation_methods.cpp:43` `using On = RpcServer::On;`<br>`apps/krate-demo/probes/host-spike/src/rpc_methods.cpp:58` `using On = RpcServer::On;`<br>`apps/krate-demo/probes/host-spike/src/rpc_server.h:48` `enum class On : uint8_t { Ipc, Ui };` | The only declarations are the spike's `KrateDemo::Probe::RpcServer::On` and two aliases of it (spike only, never linked into a Phase 5 binary). All other hits are enumerators (for example `SlotFadeState::On`, `EventKind::On`) and comments. Clear. |

## Addendum (remediation, 2026-12-17): every other new type name

The table above covers the names of plan §12 and T001's list. FR-140 asks for every new class or struct name under
`apps/krate-demo/host/` and in the fixture, so this addendum records the rest: 90 names, every class, struct,
union, enum and alias name declared in `apps/krate-demo/host/{src,tests}` and in the fixture files Phase 5 changed or
added (`fixture_received_record.h`, `fixture_processor.{h,cpp}`, `fixture_voice_test.cpp`,
`fixture_test_access.cpp`, `fixture_test_support.h`) that the table above does not name, at any scope.

- **Inventory:** `node specs/krate-demo-phase5/evidence/odr-inventory-names.mjs <repo>` lists each such declaration and
  greps `dsp plugins tests tools apps` (`*.h`, `*.hpp`, `*.cpp`, node_modules excluded) for every other type
  declaration of the name (rule 11's declaration patterns). `odr-inventory-scope.mjs` reads each declaration's scope
  (named namespaces, anonymous namespace, enclosing class, function body) with comments and literals blanked, and drops
  names whose declaring line already existed at `HEAD` (Phase 3's `fixture_test_support.h` names, outside this phase).
  `odr-inventory-rows.mjs` prints the rows below.
- **Result:** no new namespace-scope name collides. Two new names sit at namespace scope in `Krate::DemoHost`,
  `AudioLogKind` (`host_log.h:42`) and `Origin` (`process_loop.h:52`), and neither is declared anywhere else in the
  scanned trees. Two more are forward declarations of existing classes. Every other name is class-nested (qualified by
  an enclosing class recorded clear above), in an anonymous namespace (internal linkage) or function-local (no
  linkage). `node tools/lint-odr.js` after the remediation: `lint-odr: OK — 1160 definitions scanned, no cross-file name
  collisions.`

| Name | Declared at (`apps/krate-demo/`-relative) and scope | Other type declarations of the name (rule-11 grep) | Verdict |
|---|---|---|---|
| `AllocationCaseGuard` | `host/tests/alloc_test.cpp:77` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `AudioLogKind` | `host/src/host_log.h:42` namespace scope: Krate::DemoHost | none | Namespace scope, `enum AudioLogKind` in `Krate::DemoHost`; no other declaration of the name in the scanned trees. Clear. |
| `BlobStream` | `host/src/state_blob.cpp:68` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Busy` | `host/src/rpc_server.h:60` nested: Krate::DemoHost::RpcServer | none | Class-nested: `Krate::DemoHost::RpcServer::Busy`; its enclosing class is recorded clear. Clear. |
| `BusyScope` | `host/src/host_methods.cpp:126` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `CaseTempRoot` | `host/tests/session_env_test.cpp:69` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Cold` | `host/src/audio_ring.h:73` nested: Krate::DemoHost::AudioRing | none | Class-nested: `Krate::DemoHost::AudioRing::Cold`; its enclosing class is recorded clear. Clear. |
| `Configuration` | `host/tests/render_test.cpp:185` function-local (no linkage) | none | Function-local: no linkage. Clear. |
| `Counters` | `host/src/host_sync.cpp:27` anonymous namespace in Krate::DemoHost::sync::<anonymous> (internal linkage) | 2: `plugins/seraphis/tests/integration/param_cadence_test.cpp:278`, `plugins/vorago/tests/unit/ghost_triggers_additive_test.cpp:68` | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `CountingUiCalls` | `host/tests/dump_test.cpp:83` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `DeliveredEntry` | `host/tests/cycles_test.cpp:107` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `EditCall` | `host/src/component_handler.h:64` nested: Krate::DemoHost::HostComponentHandler | none | Class-nested: `Krate::DemoHost::HostComponentHandler::EditCall`; its enclosing class is recorded clear. Clear. |
| `EditPhase` | `host/src/component_handler.h:62` nested: Krate::DemoHost::HostComponentHandler | none | Class-nested: `Krate::DemoHost::HostComponentHandler::EditPhase`; its enclosing class is recorded clear. Clear. |
| `ExclusiveFile` | `host/tests/preset_test.cpp:154` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `FixtureProcessor` | `host/tests/host_test_support.h:36` namespace scope: Krate::DemoFixture | none | A forward declaration of Phase 3's `Krate::DemoFixture::FixtureProcessor` (`fixture-plugin/src/fixture_processor.h:16`), no new type. Clear. |
| `FixtureReadback` | `host/tests/param_test.cpp:205` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `FixtureRender` | `host/tests/render_test.cpp:125` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ForwardingTransport` | `host/tests/host_test_support.cpp:160` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `HandlerFixtureCapture` | `host/tests/handler_test.cpp:151` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Header` | `host/src/wav_writer.cpp:37` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage) | 1: `plugins/ruinae/tests/unit/controller/view_switch_lifecycle_test.cpp:206` | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `HeldRun` | `host/tests/threads_test.cpp:215` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `HoldState` | `host/tests/threads_test.cpp:134` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `HoldWriterGuard` | `host/tests/wav_test.cpp:65` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Impl` | `host/src/process_loop.h:118` nested: Krate::DemoHost::ProcessLoop<br>`host/tests/host_test_support.h:95` nested: Krate::DemoHost::Test::InMemoryTransport<br>`host/tests/host_test_support.h:117` nested: Krate::DemoHost::Test::TestUiThread<br>`host/tests/host_test_support.h:166` nested: Krate::DemoHost::Test::HostSessionFixture | 2: `dsp/include/krate/dsp/processors/pitch_shift_processor.h:410`, `tools/membrum-fit/src/refinement/render_voice.h:43` | Class-nested: `Krate::DemoHost::ProcessLoop::Impl`; its enclosing class is recorded clear. Clear. Class-nested: `Krate::DemoHost::Test::InMemoryTransport::Impl`; its enclosing class is recorded clear. Clear. Class-nested: `Krate::DemoHost::Test::TestUiThread::Impl`; its enclosing class is recorded clear. Clear. Class-nested: `Krate::DemoHost::Test::HostSessionFixture::Impl`; its enclosing class is recorded clear. Clear. |
| `Inbox` | `host/tests/host_test_support.cpp:93` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `json` | `host/src/editor_window.cpp:38` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage)<br>`host/src/host_methods.cpp:39` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage)<br>`host/src/process_config.cpp:19` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage)<br>`host/src/process_loop.cpp:61` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage)<br>`host/tests/host_test_support.cpp:44` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage)<br>`host/tests/ipc_test.cpp:37` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage)<br>`host/tests/pacing_test.cpp:42` anonymous namespace in <anonymous> (internal linkage)<br>`host/tests/profundum_test.cpp:57` anonymous namespace in <anonymous> (internal linkage)<br>`host/tests/window_headless_test.cpp:22` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage)<br>`host/tests/window_test.cpp:57` anonymous namespace in <anonymous> (internal linkage) | 5: `tools/membrum-fit/src/gen_entry.cpp:27`, `probes/host-spike/src/presentation_methods.cpp:42`, `probes/host-spike/src/rpc_methods.cpp:56`, ... | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Kind` | `host/src/schedule.h:34` nested: Krate::DemoHost::ScheduleEntry | 35: `dsp/include/krate/dsp/core/drop_curve.h:274`, `dsp/include/krate/dsp/systems/anchor_oscillator.h:841`, `dsp/include/krate/dsp/systems/ecosystem_engine.h:282`, ... | Class-nested: `Krate::DemoHost::ScheduleEntry::Kind`; its enclosing class is recorded clear. Clear. |
| `LastBlock` | `host/src/process_loop.cpp:1185` nested: Krate::DemoHost::ProcessLoop::Impl | none | Class-nested: `Krate::DemoHost::ProcessLoop::Impl::LastBlock`; its enclosing class is recorded clear. Clear. |
| `Listing` | `host/tests/settings_test.cpp:36` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `LivePoint` | `host/src/process_loop.cpp:187` nested: Krate::DemoHost::ProcessLoop::Impl | none | Class-nested: `Krate::DemoHost::ProcessLoop::Impl::LivePoint`; its enclosing class is recorded clear. Clear. |
| `MessageLogScope` | `host/tests/protocol_test.cpp:53` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `NoteKey` | `host/tests/midi_test.cpp:191` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Origin` | `host/src/process_loop.h:52` namespace scope: Krate::DemoHost | none | Namespace scope, `enum class Origin` in `Krate::DemoHost`; no other declaration of the name in the scanned trees. Clear. |
| `OutsideListings` | `host/tests/settings_test.cpp:58` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Pacing` | `host/src/process_config.h:26` nested: Krate::DemoHost::ProcessConfig | none | Class-nested: `Krate::DemoHost::ProcessConfig::Pacing`; its enclosing class is recorded clear. Clear. |
| `PacingFigures` | `host/tests/pacing_test.cpp:131` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `PacingSettingsScope` | `host/tests/pacing_test.cpp:90` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ParamOrderProbe` | `host/tests/param_test.cpp:237` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ParamOrderProbeController` | `host/tests/param_test.cpp:234` anonymous namespace in <anonymous> (internal linkage)<br>`host/tests/param_test.cpp:273` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `PipePair` | `host/tests/pipe_transport_test.cpp:41` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `PipeRig` | `host/tests/pipe_transport_test.cpp:78` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `PlannedEntry` | `host/tests/threads_test.cpp:194` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ProfundumDelivery` | `host/tests/profundum_test.cpp:287` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ProfundumRender` | `host/tests/profundum_test.cpp:403` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ProfundumSettingsScope` | `host/tests/profundum_test.cpp:118` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `QuitFn` | `host/src/host_app.h:50` nested: Krate::DemoHost::HostApp | none | Class-nested: `Krate::DemoHost::HostApp::QuitFn`; its enclosing class is recorded clear. Clear. |
| `RampPoint` | `host/tests/schedule_test.cpp:173` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Read` | `host/src/rpc_server.h:39` nested: Krate::DemoHost::LineTransport<br>`host/tests/pipe_transport_test.cpp:36` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | 1: `plugins/profundum/tests/integration/param_wiring_test.cpp:86` | Class-nested: `Krate::DemoHost::LineTransport::Read`; its enclosing class is recorded clear. Clear. Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ReadResult` | `host/tests/pipe_transport_test.cpp:95` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ReceivedEvent` | `host/tests/test_double_plugin.h:78` nested: Krate::DemoHost::Test::TestDoubleHandle | 1: `fixture-plugin/tests/fixture_transport_test.cpp:194` | Class-nested: `Krate::DemoHost::Test::TestDoubleHandle::ReceivedEvent`; its enclosing class is recorded clear. Clear. |
| `ReceivedPoint` | `host/tests/test_double_plugin.h:72` nested: Krate::DemoHost::Test::TestDoubleHandle | none | Class-nested: `Krate::DemoHost::Test::TestDoubleHandle::ReceivedPoint`; its enclosing class is recorded clear. Clear. |
| `RecordingUiCalls` | `host/tests/mirror_test.cpp:83` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `RefusalCase` | `host/tests/path_guard_test.cpp:224` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Released` | `host/src/note_tracker.h:22` nested: Krate::DemoHost::NoteTracker | none | Class-nested: `Krate::DemoHost::NoteTracker::Released`; its enclosing class is recorded clear. Clear. |
| `ReleaseTo` | `host/src/process_loop.cpp:184` nested: Krate::DemoHost::ProcessLoop::Impl | none | Class-nested: `Krate::DemoHost::ProcessLoop::Impl::ReleaseTo`; its enclosing class is recorded clear. Clear. |
| `RenderDelivery` | `host/tests/render_test.cpp:98` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `RestartFlagName` | `host/src/component_handler.cpp:31` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Result` | `host/src/host_methods.h:73` nested: Krate::DemoHost::HostMethods<br>`host/src/process_config.cpp:64` function-local (no linkage)<br>`host/src/process_loop.cpp:483` function-local (no linkage)<br>`host/src/process_loop.cpp:599` function-local (no linkage)<br>`host/src/process_loop.cpp:1034` function-local (no linkage)<br>`host/src/process_loop.cpp:1088` function-local (no linkage)<br>`host/src/schedule.cpp:29` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage) | 4: `plugins/membrum/src/dsp/bodies/noise_body_mapper.h:114`, `plugins/membrum/tests/unit/dsp/test_pad_receivers_partition.cpp:185`, `plugins/membrum/tests/unit/processor/test_coupling_receivers.cpp:347`, ... | Class-nested: `Krate::DemoHost::HostMethods::Result`; its enclosing class is recorded clear. Clear. Function-local: no linkage. Clear. Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `RunResources` | `host/src/process_loop.cpp:213` nested: Krate::DemoHost::ProcessLoop::Impl | none | Class-nested: `Krate::DemoHost::ProcessLoop::Impl::RunResources`; its enclosing class is recorded clear. Clear. |
| `RunState` | `host/src/process_loop.cpp:182` nested: Krate::DemoHost::ProcessLoop::Impl | 1: `dsp/include/krate/dsp/systems/atmosphere_engine.h:1394` | Class-nested: `Krate::DemoHost::ProcessLoop::Impl::RunState`; its enclosing class is recorded clear. Clear. |
| `Samples` | `host/src/capacity_ledger.cpp:12` anonymous namespace in Krate::DemoHost::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ScaleCalls` | `host/src/plugin_ui_calls.h:70` nested: Krate::DemoHost::PluginUiCalls | none | Class-nested: `Krate::DemoHost::PluginUiCalls::ScaleCalls`; its enclosing class is recorded clear. Clear. |
| `ScaleOrigin` | `host/src/plugin_ui_calls.h:67` nested: Krate::DemoHost::PluginUiCalls | none | Class-nested: `Krate::DemoHost::PluginUiCalls::ScaleOrigin`; its enclosing class is recorded clear. Clear. |
| `ScopedEnvVar` | `host/tests/path_guard_test.cpp:121` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `SeamHooksGuard` | `host/tests/threads_test.cpp:74` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ShutdownFn` | `host/src/host_methods.h:40` nested: Krate::DemoHost::HostMethods | none | Class-nested: `Krate::DemoHost::HostMethods::ShutdownFn`; its enclosing class is recorded clear. Clear. |
| `Slot` | `host/src/mirror.h:69` nested: Krate::DemoHost::Mirror<br>`host/src/schedule.h:148` nested: Krate::DemoHost::ScheduleCursor | 8: `dsp/include/krate/dsp/systems/bass_character_stage.h:1312`, `dsp/include/krate/dsp/systems/continuous_body.h:2055`, `dsp/include/krate/dsp/systems/distortion_rack.h:413`, ... | Class-nested: `Krate::DemoHost::Mirror::Slot`; its enclosing class is recorded clear. Clear. Class-nested: `Krate::DemoHost::ScheduleCursor::Slot`; its enclosing class is recorded clear. Clear. |
| `SlotState` | `host/src/process_loop.cpp:196` nested: Krate::DemoHost::ProcessLoop::Impl | none | Class-nested: `Krate::DemoHost::ProcessLoop::Impl::SlotState`; its enclosing class is recorded clear. Clear. |
| `State` | `host/src/ui_dispatcher.h:37` nested: Krate::DemoHost::UiDispatcher<br>`host/src/wav_writer.h:25` nested: Krate::DemoHost::WavWriter<br>`host/tests/test_double_plugin.h:109` nested: Krate::DemoHost::Test::TestDoubleHandle | 11: `dsp/include/krate/dsp/processors/transient_detector.h:170`, `dsp/tests/unit/systems/profundum_anchor_chain_test.cpp:653`, `dsp/tests/unit/systems/profundum_anchor_chain_test.cpp:942`, ... | Class-nested: `Krate::DemoHost::UiDispatcher::State`; its enclosing class is recorded clear. Clear. Class-nested: `Krate::DemoHost::WavWriter::State`; its enclosing class is recorded clear. Clear. Class-nested: `Krate::DemoHost::Test::TestDoubleHandle::State`; its enclosing class is recorded clear. Clear. |
| `Step` | `host/tests/param_test.cpp:354` function-local (no linkage) | 10: `dsp/include/krate/dsp/systems/bass_character_stage.h:948`, `dsp/tests/unit/effects/spectral_delay_test.cpp:3913`, `dsp/tests/unit/systems/anchor_oscillator_test.cpp:1674`, ... | Function-local: no linkage. Clear. |
| `StubRootEnvironment` | `host/tests/path_guard_test.cpp:208` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `StubRootTree` | `host/tests/path_guard_test.cpp:169` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `TempDir` | `host/tests/pipe_transport_test.cpp:129` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | 2: `plugins/innexus/tests/unit/process_allocation_test.cpp:80`, `plugins/shared/tests/test_block_rate_probe.cpp:548` | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `TempLog` | `host/tests/mirror_test.cpp:50` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `TestDoubleFactory` | `host/tests/test_double_plugin.cpp:46` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ThreadSleepTimer` | `host/src/host_sync.cpp:96` anonymous namespace in Krate::DemoHost::sync::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `TornCheckingUiCalls` | `host/tests/mirror_test.cpp:98` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `TransportFactory` | `host/src/host_app.h:49` nested: Krate::DemoHost::HostApp | none | Class-nested: `Krate::DemoHost::HostApp::TransportFactory`; its enclosing class is recorded clear. Clear. |
| `UiCall` | `host/tests/mirror_test.cpp:76` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `VoiceProcessHost` | `fixture-plugin/tests/fixture_voice_test.cpp:57` anonymous namespace in Krate::DemoFixture::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `WatchedBatch` | `host/src/mirror.h:88` nested: Krate::DemoHost::Mirror | none | Class-nested: `Krate::DemoHost::Mirror::WatchedBatch`; its enclosing class is recorded clear. Clear. |
| `WatchedTransition` | `host/src/mirror.h:81` nested: Krate::DemoHost::Mirror | none | Class-nested: `Krate::DemoHost::Mirror::WatchedTransition`; its enclosing class is recorded clear. Clear. |
| `WavChunk` | `host/tests/wav_test.cpp:115` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `WavTempDir` | `host/tests/wav_test.cpp:39` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `Window` | `host/src/editor_window.h:29` namespace scope: Steinberg::Vst::EditorHost | none | A forward declaration of the SDK editorhost's `Steinberg::Vst::EditorHost::Window` (platform/win32/window.h), no new type. Clear. |
| `WindowCall` | `host/tests/window_headless_test.cpp:26` anonymous namespace in Krate::DemoHost::Test::<anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `WindowEditorParts` | `host/tests/window_test.cpp:302` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `WindowSettingsScope` | `host/tests/window_test.cpp:101` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `WindowUiCall` | `host/tests/window_test.cpp:169` anonymous namespace in <anonymous> (internal linkage) | none | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `WriterPhase` | `host/src/process_loop.cpp:183` nested: Krate::DemoHost::ProcessLoop::Impl | none | Class-nested: `Krate::DemoHost::ProcessLoop::Impl::WriterPhase`; its enclosing class is recorded clear. Clear. |

## Addendum 2 (remediation, 2026-12-18): the names added after the first addendum

The compliance check found two names the first addendum predates, both added with the spec B-7 fix
(`KrateDemoHost_SetReplyNamesTheCarryingBlock`): `FoldHold` and `SeamGuard`. The FR-035 fix of this remediation adds two
more: `AppliedParam` (the block's applied param entries, held until its `process()` returned) and
`ParamOrderProbeProcessor` (the watched `process()` of `KrateDemoHost_MirrorFollowsCarryingProcess`).

- **Inventory:** the same three passes on the working tree: `node specs/krate-demo-phase5/evidence/odr-inventory-names.mjs .`
  (`F:/tmp/gate/p5rem2-odr-names.json`), then `odr-inventory-scope.mjs` (`F:/tmp/gate/p5rem2-odr-scope.json`). They
  report these four names and nine Phase 3 names of `fixture_test_support.h` (`existedAtHead: true` there, outside this
  phase, as in the first addendum). `FoldHold` and `SeamGuard` also read `existedAtHead: true`, because HEAD now holds
  the B-7 commit; they are Phase 5 names all the same and are recorded here by hand, from the scope pass.
- **Grep (rule 11), per name:** `grep -rnw "<Name>" dsp plugins tests tools apps --include=*.h --include=*.hpp
  --include=*.cpp --exclude-dir=node_modules`. Every hit is in the declaring file; no other type declaration exists.
- **Result:** no collision. `node tools/lint-odr.js` after the change: `lint-odr: OK — 1160 definitions scanned, no
  cross-file name collisions.`

| Name | Declared at (`apps/krate-demo/`-relative) and scope | Other type declarations of the name (rule-11 grep) | Verdict |
|---|---|---|---|
| `AppliedParam` | `host/src/process_loop.cpp:216` nested: Krate::DemoHost::ProcessLoop::Impl | none (4 word hits, all in `process_loop.cpp`: :216, :259, :1365, :1395) | Class-nested: `Krate::DemoHost::ProcessLoop::Impl::AppliedParam`; its enclosing class is recorded clear. Clear. |
| `FoldHold` | `host/tests/param_test.cpp:98` anonymous namespace in <anonymous> (internal linkage) | none (5 word hits, all in `param_test.cpp`: :98, :104, :106, :112, :577) | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `ParamOrderProbeProcessor` | `host/tests/param_test.cpp:337` anonymous namespace in <anonymous> (internal linkage) | none (3 word hits, all in `param_test.cpp`: :337, :339, :380) | Internal linkage (anonymous namespace): no other TU can collide. Clear. |
| `SeamGuard` | `host/tests/param_test.cpp:570` function-local (no linkage) | none (2 word hits, both in `param_test.cpp`: :570, :571) | Function-local: no linkage. Clear. |
