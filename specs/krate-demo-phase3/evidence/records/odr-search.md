# ODR search, Krate Demo Phase 3 (FR-012, tasks.md T001, rule 9)

**HEAD:** `daac85586a603a7a32bb283ba9e9c734ba0cd91d` (`git rev-parse HEAD`, 2026-12-16), clean tree.
**Repeats:** plan §12, which searched the first 32 names at `83e024c3`.

## Command

Run from the repository root (Git Bash), once per name:

```
grep -rnw "<Name>" dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp --exclude-dir=node_modules
```

A name that a later task adds and that is not in this record is searched with the same command first. The result goes in
that task's notes.

## Results

### Plan §12 names

0 hits each:

`IPresentationTransport`, `IPresentationEventReceiver`, `PresentationControllerAdapter`, `PresentationHostAdapter`,
`PresentationResponseStream`, `PresentationEventBridge`, `FixtureUiDispatcher`, `FixtureOperationTracker`,
`FixturePresentationSnapshot`, `ScopedExpectedUiThreadViolation`, `FixtureController`, `FixtureProcessor`,
`FixtureEditor`, `FixtureProvider`, `FixtureOverlayPopup`, `FixtureHighlightOverlay`, `FixtureTooltipView`,
`FixtureTabPage`, `FixtureTrackedMutex`, `FixtureLockProbe`, `FixtureLiveObjects`, `FixtureTestSeams`,
`FixtureTestAccess`, `FixtureUiThreadCheck`, `FixtureProbePopups`, `FixtureBundleLocator`, `FixtureDs7DeltaGuard`,
`FixtureAdapterHolder`, `FixtureLiveToken`, `kPresentationEventReceiverUuid`, `presentationReceiverIidLongs`,
`requireStateEqualsViews`.

### Names that tasks.md T001 adds

0 hits each:

`IFixtureCandidateTransport`, `IFixtureCandidateEventReceiver`, `invokeCandidateOperation`,
`setCandidateEventReceiver`, `onCandidateEventDocument`, `FixtureCandidateResponder`, `FixtureViewHost`,
`FixtureViewState`, `FixtureSession`, `FixtureRecordingReceiver`, `FixtureBundleLocation`, `FixtureIssuerResult`,
`FixtureIssuerOptions`, `FixtureTransportReply`, `FixtureQueuedOperation`, `FixtureSnapshotData`, `FixtureLockStats`,
`FixtureLiveKind`, `Ds7Mode`, `DemoFixture`, `PresentationHostEventReceiver`, `encodePresentationRequest`,
`decodeActionRequest`, `invokePresentationOperation`, `setPresentationEventReceiver`, `presentationIidLongs`,
`kMaxRequestBytes`, `kPresentationEventReceiverUuid`, `registerPresentationMethods`, `presentationStop`,
`presentationWireCodecIsolationProbe`.

`Decoded`: 2 hits. Both are English words in comments, not identifiers, so neither can collide:

| File:line | Text | Enclosing namespace |
|---|---|---|
| `plugins/ruinae/src/processor/processor.cpp:608` | `// indicate no playback. Decoded as stepIndex=32 >= kMaxSteps -> -1.` | `Ruinae` (opened :34; the anonymous namespace :36-85 is closed by then; closed :750) |
| `plugins/seraphis/tests/unit/state_v3_test.cpp:422` | `// Decoded by OFFSET rather than by re-running the writer, so a block written at` | anonymous namespace at file scope (:112-560) |

Planned use: `Decoded` is the codec's result type in `Krate::Plugins::Presentation::Wire` (tasks.md rule 10). No
declaration of that name exists in any namespace.

## UUIDs and class IDs

T003 (the two fixture class-ID sets), T050 (the receiver UUID, `kPresentationEventReceiverUuid`) and T151 (the v1
transport UUID) append each new 16-byte value here, with the search that shows it unused. Search for each value both
as one 32-hex-digit string and as the SDK's four 32-bit `0x...` words, over `dsp plugins tests tools apps`.

| Task | Name | Value | Search | Hits |
|---|---|---|---|---|
| T003 | `kFixtureProcessorUID` (standard bundle) | `e6e4fe57c136aa06a827a45704697e0b` = `0xe6e4fe57, 0xc136aa06, 0xa827a457, 0x04697e0b` | (1) | 0 |
| T003 | `kFixtureControllerUID` (standard bundle) | `db324afef51ec578cdaf77b05d1334de` = `0xdb324afe, 0xf51ec578, 0xcdaf77b0, 0x5d1334de` | (1) | 0 |
| T003 | `kFixtureProcessorUID` (probe bundle) | `8249e92849a38fa1ddd1cbbc1e2d1b17` = `0x8249e928, 0x49a38fa1, 0xddd1cbbc, 0x1e2d1b17` | (1) | 0 |
| T003 | `kFixtureControllerUID` (probe bundle) | `19cca6f528ab5a101c640f36ca6ff9b9` = `0x19cca6f5, 0x28ab5a10, 0x1c640f36, 0xca6ff9b9` | (1) | 0 |
| T003 | `IFixtureCandidateEventReceiver::iid` | `fea3dcd55e6e69d22df3e66079d880de` = `0xfea3dcd5, 0x5e6e69d2, 0x2df3e660, 0x79d880de` | (1) | 0 |
| T003 | `IFixtureCandidateTransport::iid` | `0b07baa826d4458589a7d00738cc0be9` = `0x0b07baa8, 0x26d44585, 0x89a7d007, 0x38cc0be9` | (1) | 0 |
| T050 | `kPresentationEventReceiverUuid` (= `IPresentationEventReceiver::iid`) | `330854d88dcc678302c7c242e425c404` = `0x330854d8, 0x8dcc6783, 0x02c7c242, 0xe425c404` | (1) | 0 |
| T151 | `kPresentationInterfaceUuid` v1 (= `IPresentationTransport::iid`) | `bf809938a324ae7d6889ed1317e6aec7` = `0xbf809938, 0xa324ae7d, 0x6889ed13, 0x17e6aec7` | (1) | 0 |

T003 notes (2026-12-16, HEAD `daac8558`, before the fixture sources were written):

- Generation: each value from one run of `node -e "console.log(require('crypto').randomBytes(16).toString('hex'))"`.
  The four longs are the bytes read big-endian in groups of four (plan PD4's rule). None is the byte string of
  `kPresentationInterfaceUuid` (`adf862a8f90a001f1fab80479edf6357`, `presentation_contract.h:26-27`).
- (1) Search, Git Bash, per value `v` with words `w1..w4`:
  `grep -rniE "$v|0x$w1|0x$w2|0x$w3|0x$w4" dsp plugins tests tools apps --exclude-dir=node_modules | wc -l` → 0.
- Names T003 adds that are not in this record's lists, searched with the rule-9 command (0 hits each):
  `fixtureCandidateAInvoke`, `fixtureCandidateASetReceiver`, `fixtureCandidateBNotify`,
  `fixtureCandidateCQueryInterface`, `DrainTrigger`, `kFixtureSchemaRevision`, `PushResult`, `KrateDemoFixture`,
  `kFixtureProcessorUID`, `kFixtureControllerUID`.
- `kGainId` (19 hits) and `kBypassId` (10 hits) exist as enumerators in other plugins' own namespaces (for example
  `plugins/iterum/src/controller/controller.cpp:176`, `plugins/innexus/src/plugin_ids.h:66`); the fixture's are in
  `Krate::DemoFixture`, so no declaration shares a namespace with them.

T050 notes (2026-12-16, HEAD `45f567b0`, before the value was written into any file):

- Generation: one run of
  `node -e "console.log([...require('crypto').randomBytes(16)].map(b=>'0x'+b.toString(16).padStart(2,'0')).join(', '))"`
  → `0x33, 0x08, 0x54, 0xd8, 0x8d, 0xcc, 0x67, 0x83, 0x02, 0xc7, 0xc2, 0x42, 0xe4, 0x25, 0xc4, 0x04`, written as
  `kPresentationEventReceiverUuid` after `kPresentationInterfaceUuid` in `presentation_contract.h`. The four longs of
  `DECLARE_CLASS_IID(IPresentationEventReceiver, ...)` in `presentation/vst3/presentation_transport.h` are these bytes
  read big-endian in groups of four (plan PD4's rule). `IPresentationTransport`'s longs are those of the current
  `kPresentationInterfaceUuid`: `0xadf862a8, 0xf90a001f, 0x1fab8047, 0x9edf6357` (T151 rewrites them with the v1 UUID).
- (1) as for T003 → 0.
- Names T050 adds that are not in this record's lists, searched with the rule-9 command (0 hits each):
  `PresentationHostAdapter`, `PresentationControllerAdapter`, `HostCallError`, `HostResult`, `invokeRaw`,
  `setEventCallback`, `onPresentationEventDocument`, `adapterHolder_`, `encodePresentationResponse`,
  `encodePresentationEvent`, `encodePresentationError`, `encodeOperationIdRequest`, `encodeEmptyRequest`,
  `decodeNegotiateRequest`, `decodeStateQueryRequest`, `decodeStateChangeRequest`, `decodeOperationOptionsRequest`,
  `decodeOperationIdRequest`, `decodeEmptyRequest`, `decodeNegotiateResponse`, `decodeCapabilitiesResponse`,
  `decodeLifecycleResponse`, `decodeSchemaResponse`, `decodeStateResponse`, `decodeOperationStatusResponse`,
  `decodeCancelResponse`, `decodeActionResponse`, `decodeStateChangeResponse`, `decodePresentationEvent`.
  `PresentationResponseStream` (in plan §12's list): 1 hit, a comment, no declaration
  (`apps/krate-demo/fixture-plugin/tests/fixture_test_support.cpp:189`, "T004 scaffold: replaced by T087 (...,
  PresentationResponseStream)").

T151 notes (2026-12-16, HEAD `45f567b0` with the uncommitted Phase 3 tree, before the value was written into any file):

- Generation: one run of `node -e "console.log(require('crypto').randomBytes(16).toString('hex'))"` (plan §3.9) →
  `bf809938a324ae7d6889ed1317e6aec7`, written as `kPresentationInterfaceUuid` (`presentation_contract.h:26-27`,
  "fixed for API major 1") in place of the v0 value. The four longs of `DECLARE_CLASS_IID(IPresentationTransport, ...)`
  in `presentation/vst3/presentation_transport.h` are these bytes read big-endian in groups of four (plan PD4's rule);
  `Presentation_TransportIidMatchesUuid` ties them to the constant (entry `P3-14`). `kPresentationEventReceiverUuid`
  (T050) is not regenerated.
- (1) as for T003, with the byte-list form added:
  `grep -rniE "$v|0x$w1|0x$w2|0x$w3|0x$w4|0xbf, 0x80, 0x99, 0x38" dsp plugins tests tools apps --exclude-dir=node_modules | wc -l`
  → 0.
- T151 adds no new name.

## Remediation 2026-12-17: the names T001's lists did not carry (FR-012)

The compliance check found class names that later tasks declared and that this record never listed (for example
`FixtureButtonView`, `FixturePageHost`, `FixtureController::FixtureHighlight`, `IssuerRun`, `IssuerJoinOnExit`,
`ThreadsAudioLoop`, `ThreadsProcessHost`, `LoadedController`, `RoundWorkers`, `WorkerTotals`). The search the rule
asks for "before creation" is run here at the phase base `a7bcea25` (`tasks.md:8`), the tree before any of them
existed, for EVERY class / struct / enum name declared on an added line of `git diff a7bcea25` (`*.h`, `*.hpp`,
`*.cpp`; the copied P3-01 candidate sources included) that the lists above do not name: 77 names.

Command (HEAD `9910d671` plus the uncommitted tree, 2026-12-17):

```
node specs/krate-demo-phase3/evidence/odr-names-at-base.mjs a7bcea25
```

It runs the rule-9 search per name as `git grep -nw <Name> a7bcea25 -- dsp plugins tests tools apps`, keeping hits in
`*.h` / `*.hpp` / `*.cpp` outside `node_modules` (the command of "## Command", read at the base commit instead of the
work tree). Output: `F:/tmp/gate/kd3-e1-odr2.json`, exit 0.

### 0 hits at the base (66 names; the file that declares each now)

`AdapterRig` (test_presentation_vst3.cpp:367), `AsyncHangWatchdog` (fixture_async_test.cpp:64),
`AsyncTrace` (fixture_async_test.cpp:118), `AudioRig` (fixture_timing_test.cpp:120),
`CallReply` (fixture_candidate_c_test.cpp:194), `CandidateBHostPeer` (fixture_candidate_b_test.cpp:102),
`CandidateBInterceptingProxy` (fixture_candidate_b_test.cpp:191),
`CandidateBPlugin` (fixture_candidate_b_test.cpp:211), `CandidateCResponseStream` (fixture_candidate_c_test.cpp:79),
`CandidateCRows` (fixture_candidate_c_test.cpp:324), `CarriedGain` (fixture_threads_test.cpp:334),
`CloseKind` (presentation_methods.cpp:57), `CodecFailure` (presentation_wire_codec.cpp:40),
`DecodeOutcome` (test_presentation_vst3.cpp:108), `DeliveredEvents` (fixture_transport_checks_test.cpp:243),
`DiscoveryResult` (fixture_transport_checks_test.cpp:185),
`EditorIndependentOperation` (fixture_candidate_c_test.cpp:62), `ElementSpec` (fixture_provider.cpp:68),
`EndToEndStep` (fixture_transport_test.cpp:152), `ExpectedElement` (fixture_schema_test.cpp:37),
`FixtureButtonView` (fixture_controller.cpp:79), `FixtureCandidateViewTransport` (fixture_candidate_view.cpp:47),
`FixtureHighlight` (fixture_controller.h:100), `FixturePageHost` (fixture_controller.cpp:123),
`HangGuard` (fixture_transport_test.cpp:46), `HeldCalls` (fixture_errors_test.cpp:40),
`HighlightRecord` (fixture_provider.h:90), `HostView` (fixture_candidate_c_test.cpp:296),
`InFlightGuard` (presentation_methods.cpp:132),
`IssuerCounts` (fixture_threads_test.cpp:118, fixture_timing_test.cpp:168),
`IssuerJoinOnExit` (fixture_test_support.cpp:348), `IssuerRun` (fixture_test_support.cpp:235),
`IssueStep` (fixture_threads_test.cpp:112), `LoadedController` (fixture_bundle_test.cpp:80),
`NestedObservation` (fixture_async_test.cpp:708), `OffThreadCall` (fixture_candidate_c_test.cpp:375),
`OffThreadCalls` (fixture_transport_checks_test.cpp:234), `OperationEvents` (fixture_events_test.cpp:92),
`OperationNote` (fixture_provider.h:82), `OperationRequest` (test_presentation_vst3.cpp:201),
`PendingClose` (presentation_methods.cpp:59), `PrecedenceRow` (fixture_errors_test.cpp:115),
`PresentationCountingProvider` (test_presentation_vst3.cpp:242),
`PresentationForeignUnknown` (test_presentation_vst3.cpp:604),
`PresentationIbStreamOnly` (test_presentation_vst3.cpp:386),
`PresentationRecordingStream` (test_presentation_vst3.cpp:436),
`PresentationTestReceiver` (test_presentation_vst3.cpp:574), `ProcessorStateValues` (fixture_threads_test.cpp:438),
`QueriedConnectionPoint` (fixture_candidate_b_test.cpp:259), `ReceivedEvent` (fixture_transport_test.cpp:194),
`RequestThreadCall` (fixture_events_test.cpp:170), `RequestThreadReply` (fixture_popup_test.cpp:21),
`RoundControl` (fixture_lifecycle_test.cpp:303), `RoundWorkers` (fixture_lifecycle_test.cpp:355),
`RunStats` (fixture_timing_test.cpp:87), `ScopedWorker` (fixture_threads_test.cpp:88),
`SinkCalls` (fixture_transport_test.cpp:113), `SystemRoot` (fixture_bundle_test.cpp:205),
`ThreadIds` (fixture_candidate_b_test.cpp:378), `ThreadsAudioLoop` (fixture_threads_test.cpp:332),
`ThreadsProcessHost` (fixture_threads_test.cpp:279), `TransportQuery` (fixture_candidate_c_test.cpp:268),
`UiThreadRow` (fixture_events_test.cpp:228), `WireRequest` (fixture_lifecycle_test.cpp:254),
`WorkerState` (fixture_lifecycle_test.cpp:308), `WorkerTotals` (fixture_lifecycle_test.cpp:316).

### Hits at the base (11 names), and why none can collide

Every one of the 11 is declared in a block, a class, or an unnamed namespace (internal linkage), and every new
declaration sits in a namespace that no existing declaration of the same name shares. The new ones are compiled into
`krate_demo_fixture_tests`, the spike `krate_demo_host_spike` or nothing (the P3-01 candidate copies under `specs/` are
evidence, built by no target), never into an executable that holds one of the existing declarations.

| Name | Hits at base (declarations among them) | New declaration and its scope |
|---|---|---|
| `Call` | 191 (4: `apps/krate-demo/probes/host-spike/src/logging_component_handler.h:26`, nested in `LoggingComponentHandler`; `dsp/tests/unit/systems/profundum_note_behaviour_test.cpp:397`, :786, block-scope aliases; `plugins/disrumpo/tests/unit/controller/node_proxy_wiring_test.cpp:49`) | `fixture_lifecycle_test.cpp:170`, local to `performFromRequestThread` (unnamed namespace :40-445) |
| `Drain` | 19 (0: comment words) | `fixture_test_support.h:160`, `enum class` nested in `FixtureSession` |
| `Exchange` | 1 (0: a comment word, `ecosystem_engine.h:478`) | P3-01 candidate copy `fixture_candidate_b_test.cpp:298`, unnamed namespace :48-437 |
| `PresentationState` | 3 (1: `plugins/shared/src/presentation/presentation_contract.h:293`, in `Krate::Plugins::Presentation`) | `apps/krate-demo/probes/host-spike/src/presentation_methods.cpp:66`, unnamed namespace :40-210 inside `KrateDemo::Probe` |
| `Received` | 4 (1: `plugins/iterum/tests/unit/preset/preset_browser_load_test.cpp:164`, block scope) | P3-01 candidate copy `fixture_candidate_b_test.cpp:104`, nested in `CandidateBHostPeer` |
| `Record` | 93 (3: `test_strike_norm.cpp:557`, `profundum_test_fixture.h:266`, `ecosystem_frame_test.cpp:479`, each nested or block scope) | `fixture_test_support.h:111`, nested in `FixtureRecordingReceiver` |
| `Root` | 48 (0) | `fixture_test_support.cpp:151`, local to `systemVst3Roots()` |
| `Row` | 160 (24 in dsp, plugin and helper TUs, e.g. `dsp/include/krate/dsp/systems/mass_law.h:92`) | P3-01 candidate copies `fixture_candidate_b_test.cpp:383` (unnamed namespace :48-437) and `fixture_candidate_c_test.cpp:349` (nested in `CandidateCRows`) |
| `RunResult` | 4 (1: `dsp/tests/unit/systems/bloom_engine_spectral_test.cpp:1217`) | `fixture_timing_test.cpp:254`, unnamed namespace :49-327 |
| `Step` | 1159 (9, e.g. `tests/test_helpers/block_rate_probe.h:169`, `bass_character_stage.h:948`) | `fixture_events_test.cpp:290`, local to the `KrateDemoFixture_EventEmission` case body |
| `Worker` | 2 (0: comment words) | `fixture_lifecycle_test.cpp:435`, nested in `RoundWorkers` |

The search ran after the names were created, at the base commit: the record shows what it would have shown before
creation, and the 66 zero-hit names plus the scopes above show no collision. `node tools/lint-odr.js` (FR-087) covers
`plugins/*/src` on every gate.
