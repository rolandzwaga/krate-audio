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
