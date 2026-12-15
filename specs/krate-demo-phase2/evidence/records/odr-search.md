# ODR search record (T002; FR-025, SC-016)

- **Date:** 2026-12-15
- **Commit:** `a503386c49a9df2cfa2bc89b974eb3a012431fde` (`git rev-parse HEAD`; branch `feat/krate-demo`). Untracked at
  the search: `apps/krate-demo/contracts/`, `specs/krate-demo-phase2/evidence/`.
- **When:** before any of the T002 files existed (`presentation_contract.h`, `test_presentation_contract.cpp`,
  `presentation_contract_isolation.cpp`), so a hit cannot be the new code itself.
- **Commands** (plan §11, tasks.md rule 6), run from the repo root by Git Bash `grep` (GNU grep):
  - types: `grep -rnwE "(class|struct|enum( class)?|using)\s+<Name>" dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp --exclude-dir=node_modules`
  - functions and constants: `grep -rnw <name> dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp --exclude-dir=node_modules`
  - namespace: `grep -rnwE "namespace\s+(\w+::)*Presentation" dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp --exclude-dir=node_modules`

## Verdict

- **Types (56 names: the 53 of the header, plus `WireSchemaSet` / `WireMismatch` of the test TU and `Capability`):**
  0 hits each, except `Capability`, whose two hits are in other namespaces, as plan §11 states:
  - `tools/profundum_preset_defs.h:79:enum class Capability : std::uint8_t {` (namespace `Profundum::PresetDefs`)
  - `tools/vorago_preset_defs.h:54:enum class Capability : std::uint8_t {` (namespace `Vorago::PresetDefs`)

  Ours is `Krate::Plugins::Presentation::Capability`: no ODR conflict.
- **Functions and constants (76 names):** 0 hits each, except two constants of the limits block:
  - `kMinDurationMs`: 13 hits, all `Krate::DSP::TransientShaper::kMinDurationMs`, a `static constexpr float` class
    member (`dsp/include/krate/dsp/processors/transient_shaper.h:80`) and its uses.
  - `kMaxDurationMs`: 11 hits, all `Krate::DSP::TransientShaper::kMaxDurationMs`
    (`dsp/include/krate/dsp/processors/transient_shaper.h:81`) and its uses.

  Both are class-scope members of `TransientShaper` in `Krate::DSP`; ours are namespace-scope
  `Krate::Plugins::Presentation::PresentationLimits::kMinDurationMs` / `kMaxDurationMs`. Different scopes, no ODR
  conflict, and they are constants, not functions, so the bare-name audio-path reach of SC-009 does not apply. Plan
  §11 searched only `kMaxElementIdLength` and `kMaxSegmentLength` of the limits block; T002 searched every limit
  constant, and these two hits are new to this record.
- **`Presentation` namespace:** 0 hits.
- **Names added in T002 that are not in plan §11:** none. Every type, function and constant the header and the two
  TUs define is in the lists below. (`detail` is an existing namespace name used in many files; ours is
  `Krate::Plugins::Presentation::detail`, a nested namespace, not a type.)

## Interface UUID (FR-023 item 1)

`kPresentationInterfaceUuid`, generated once by
`node -e "console.log([...require('crypto').randomBytes(16)].map(b=>'0x'+b.toString(16).padStart(2,'0')).join(', '))"`
on 2026-12-15:

```
0xad, 0xf8, 0x62, 0xa8, 0xf9, 0x0a, 0x00, 0x1f, 0x1f, 0xab, 0x80, 0x47, 0x9e, 0xdf, 0x63, 0x57
```

## Per-name results

### Types

| Name | Result |
|---|---|
| `ElementType` | 0 hits |
| `ActionType` | 0 hits |
| `CapabilitySet` | 0 hits |
| `EventType` | 0 hits |
| `OperationStatus` | 0 hits |
| `ErrorCode` | 0 hits |
| `ApiVersion` | 0 hits |
| `VersionRange` | 0 hits |
| `ElementDefinition` | 0 hits |
| `ElementState` | 0 hits |
| `PresentationSchema` | 0 hits |
| `PresentationState` | 0 hits |
| `PresentationEvent` | 0 hits |
| `PresentationError` | 0 hits |
| `PresentationCapabilities` | 0 hits |
| `ActionRequest` | 0 hits |
| `ActionResponse` | 0 hits |
| `StateChangeRequest` | 0 hits |
| `StateChangeResponse` | 0 hits |
| `ChangeResult` | 0 hits |
| `LifecycleStatus` | 0 hits |
| `OperationRecord` | 0 hits |
| `OperationId` | 0 hits |
| `IPresentationProvider` | 0 hits |
| `IPresentationEventSink` | 0 hits |
| `ValidationFailure` | 0 hits |
| `OperationOptions` | 0 hits |
| `PresentationOperation` | 0 hits |
| `ErrorDisposition` | 0 hits |
| `WireNameTable` | 0 hits |
| `NegotiationOutcome` | 0 hits |
| `HighlightState` | 0 hits |
| `ScrollFraction` | 0 hits |
| `ElementStateEntry` | 0 hits |
| `ElementDefault` | 0 hits |
| `QueryResult` | 0 hits |
| `StateReport` | 0 hits |
| `CancelResult` | 0 hits |
| `NegotiateResponse` | 0 hits |
| `CapabilitiesResponse` | 0 hits |
| `LifecycleResponse` | 0 hits |
| `SchemaResponse` | 0 hits |
| `StateResponse` | 0 hits |
| `OperationStatusResponse` | 0 hits |
| `CancelResponse` | 0 hits |
| `HighlightArguments` | 0 hits |
| `StateChange` | 0 hits |
| `StateQuery` | 0 hits |
| `CheckStep` | 0 hits |
| `ChangeOutcome` | 0 hits |
| `OperationKind` | 0 hits |
| `StateProperty` | 0 hits |
| `PresentationLimits` | 0 hits |
| `WireSchemaSet` | 0 hits |
| `WireMismatch` | 0 hits |
| `Capability` | 2 hits: `tools/profundum_preset_defs.h:79:enum class Capability : std::uint8_t {`; `tools/vorago_preset_defs.h:54:enum class Capability : std::uint8_t {` |

### Functions and constants

| Name | Result |
|---|---|
| `getPresentationSchema` | 0 hits |
| `getPresentationState` | 0 hits |
| `performPresentationAction` | 0 hits |
| `setPresentationState` | 0 hits |
| `getPresentationCapabilities` | 0 hits |
| `getOperationStatus` | 0 hits |
| `cancelOperation` | 0 hits |
| `clearAllHighlights` | 0 hits |
| `resetPresentationState` | 0 hits |
| `getLifecycleStatus` | 0 hits |
| `negotiatePresentationVersion` | 0 hits |
| `setPresentationEventSink` | 0 hits |
| `onPresentationEvent` | 0 hits |
| `isValidElementId` | 0 hits |
| `isValidSegmentId` | 0 hits |
| `isValidStatusTransition` | 0 hits |
| `isActionAllowedForType` | 0 hits |
| `capabilityForAction` | 0 hits |
| `negotiateVersion` | 0 hits |
| `defaultDisposition` | 0 hits |
| `toWireName` | 0 hits |
| `parseWireName` | 0 hits |
| `validateElementDefinition` | 0 hits |
| `validateSchemaDocument` | 0 hits |
| `validateCapabilities` | 0 hits |
| `validateStateQuery` | 0 hits |
| `validateActionRequest` | 0 hits |
| `validateHighlightArguments` | 0 hits |
| `validateStateChangeRequest` | 0 hits |
| `validatePresentationError` | 0 hits |
| `validateVersionRange` | 0 hits |
| `compareContractWithWireSchema` | 0 hits |
| `schemaGeneration` | 0 hits |
| `errorCodeForCheckStep` | 0 hits |
| `firstFailedCheckStep` | 0 hits |
| `validateOperationOptions` | 0 hits |
| `isValidInitialStatus` | 0 hits |
| `hasCapability` | 0 hits |
| `addCapability` | 0 hits |
| `capabilityCount` | 0 hits |
| `presentationCodePointCount` | 0 hits |
| `presentationSegmentPasses` | 0 hits |
| `presentationTokenIsDigits` | 0 hits |
| `presentationContractIsolationProbe` | 0 hits |
| `presentationRef` | 0 hits |
| `readJsonFile` | 0 hits |
| `loadWireSchemaSet` | 0 hits |
| `letterName` | 0 hits |
| `validSchemaBase` | 0 hits |
| `kApiVersion` | 0 hits |
| `kPresentationInterfaceName` | 0 hits |
| `kPresentationInterfaceUuid` | 0 hits |
| `kMaxElementIdLength` | 0 hits |
| `kMaxElementIdSegments` | 0 hits |
| `kMaxSegmentLength` | 0 hits |
| `kMinLabelLength` | 0 hits |
| `kMaxLabelLength` | 0 hits |
| `kMaxDescriptionLength` | 0 hits |
| `kMaxErrorMessageLength` | 0 hits |
| `kMaxSchemaElements` | 0 hits |
| `kMaxRelatedParameters` | 0 hits |
| `kMaxTags` | 0 hits |
| `kMaxHighlightStyles` | 0 hits |
| `kMinSimultaneousHighlights` | 0 hits |
| `kMaxSimultaneousHighlights` | 0 hits |
| `kMaxStateQueryElements` | 0 hits |
| `kMinChangesPerRequest` | 0 hits |
| `kMaxChangesPerRequest` | 0 hits |
| `kMaxNonTerminalOperations` | 0 hits |
| `kMaxKeptOperationRecords` | 0 hits |
| `kMinDurationMs` | 13 hits: `dsp/include/krate/dsp/processors/transient_shaper.h:80:    static constexpr float kMinDurationMs = 5.0f;`; `dsp/include/krate/dsp/processors/transient_shaper.h:198:        const float clamped = std::clamp(ms, kMinDurationMs, kMaxDurationMs);`; `dsp/include/krate/dsp/processors/transient_shaper.h:301:        const float d = std::clamp(durationMs, kMinDurationMs, kMaxDurationMs);`; `dsp/include/krate/dsp/processors/transient_shaper.h:349:static_assert(TransientShaper::kDurationTable.front().durationMs == TransientShaper::kMinDurationMs,`; `dsp/include/krate/dsp/processors/transient_shaper.h:350:              "kDurationTable starts at kMinDurationMs");`; `dsp/include/krate/dsp/systems/mass_dynamics.h:593:        pendingDurationMs_ = std::clamp(ms, TransientShaper::kMinDurationMs, TransientShaper::kMaxDurationMs);`; `dsp/include/krate/dsp/systems/mass_law.h:272:                      TransientShaper::kMinDurationMs &&`; `dsp/tests/unit/systems/mass_chain_test.cpp:755:        out << "transientDuration (Mass-driven, not user-facing) " << TransientShaper::kMinDurationMs << " "`; `dsp/tests/unit/systems/mass_chain_test.cpp:761:        numbers.push_back(static_cast<double>(TransientShaper::kMinDurationMs));`; `dsp/tests/unit/systems/mass_dynamics_aliasing_test.cpp:9:// Settings (spec SC-010 row): shaper duration 5 ms (kMinDurationMs, the fastest), attack A in`; `dsp/tests/unit/systems/mass_dynamics_aliasing_test.cpp:74:constexpr float kMdaDurationMs = TransientShaper::kMinDurationMs;   // 5 ms, the fastest (D-3)`; `dsp/tests/unit/systems/mass_law_test.cpp:205:    CHECK(dur.lo == TransientShaper::kMinDurationMs);`; `dsp/tests/unit/systems/profundum_engine_probe_test.cpp:131:constexpr float kP3DurationMs = TransientShaper::kMinDurationMs;` |
| `kMaxDurationMs` | 11 hits: `dsp/include/krate/dsp/processors/transient_shaper.h:81:    static constexpr float kMaxDurationMs = 250.0f;`; `dsp/include/krate/dsp/processors/transient_shaper.h:198:        const float clamped = std::clamp(ms, kMinDurationMs, kMaxDurationMs);`; `dsp/include/krate/dsp/processors/transient_shaper.h:301:        const float d = std::clamp(durationMs, kMinDurationMs, kMaxDurationMs);`; `dsp/include/krate/dsp/processors/transient_shaper.h:351:static_assert(TransientShaper::kDurationTable.back().durationMs == TransientShaper::kMaxDurationMs,`; `dsp/include/krate/dsp/processors/transient_shaper.h:352:              "kDurationTable ends at kMaxDurationMs");`; `dsp/include/krate/dsp/systems/mass_dynamics.h:593:        pendingDurationMs_ = std::clamp(ms, TransientShaper::kMinDurationMs, TransientShaper::kMaxDurationMs);`; `dsp/include/krate/dsp/systems/mass_law.h:274:                      TransientShaper::kMaxDurationMs,`; `dsp/tests/unit/systems/mass_chain_test.cpp:756:            << TransientShaper::kMaxDurationMs << " " << TransientShaper::kDefaultDurationMs << " ms\n";`; `dsp/tests/unit/systems/mass_chain_test.cpp:762:        numbers.push_back(static_cast<double>(TransientShaper::kMaxDurationMs));`; `dsp/tests/unit/systems/mass_law_spectral_test.cpp:277:    const std::size_t W = mlsTs::dTrWindow(kMlsFs, static_cast<double>(TransientShaper::kMaxDurationMs));`; `dsp/tests/unit/systems/mass_law_test.cpp:206:    CHECK(dur.hi == TransientShaper::kMaxDurationMs);` |
| `kMinTimeoutMs` | 0 hits |
| `kMaxTimeoutMs` | 0 hits |
| `kMinSchemaNumber` | 0 hits |
| `kMaxSchemaNumber` | 0 hits |

namespace Presentation: 0 hits

## Close-out (T062, SC-016), 2026-12-15, HEAD `a503386c` plus the uncommitted phase 2 files

**Extraction.** Every `class` / `struct` / `enum` / `enum class` / `using` / `namespace` declarator and every
function declarator (a return type, then `name(`) of the three files, read by a scratch Node script and checked by hand
against each line:
`plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp`,
`plugins/shared/tests/presentation_contract_isolation.cpp`.

- **Header:** every type, function and constant it now defines is already in the tables above (types 29-449 and 718,
  `PresentationLimits` constants 216-239, functions 165-1153). No new header name since T002. Function-local
  constants (`kCode` at 787, 864, 1004, 1045, 1064, 1078, 1111, 1154; `kNoParent` at 892) and the function-local
  namespace alias `L = PresentationLimits` (786, 863, 1003) are block-scope, not types or free functions.
- **Not names to search:** local variables the extractor caught by their constructor syntax (`in` at
  `test_presentation_contract.cpp:51`, `pointer` 107, `typePointer` / `requiredPointer` / `arrayTypePointer` /
  `enumPointer` 162-165, `seg48` / `seg49` 548-549), the block-scope alias `using E = decltype(tag);` (1160), the
  using-declaration `using nlohmann::json;` (31, an existing name), and the file-scope namespace alias
  `namespace P = Krate::Plugins::Presentation;` (`presentation_contract_isolation.cpp:11`, an alias, not a definition).
- **New since T002 (5 names plus one constant), all in `test_presentation_contract.cpp`, all inside its anonymous
  namespace (lines 33-441) or a function body, so internal linkage:**

| Name | Kind, line | Command | Result |
|---|---|---|---|
| `BoundRow` | struct, block scope inside `compareContractWithWireSchema` (`test_presentation_contract.cpp:220`) | `grep -rnwE "(class\|struct\|enum( class)?\|using)\s+BoundRow" dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp --exclude-dir=node_modules` | 1 hit, itself: `plugins/shared/tests/test_presentation_contract.cpp:220:        struct BoundRow {` |
| `validControlElement` | function (320) | `grep -rnw validControlElement dsp plugins tests tools apps --include=*.h --include=*.hpp --include=*.cpp --exclude-dir=node_modules` | 0 hits outside `test_presentation_contract.cpp` (8 in it) |
| `validCapabilitiesBase` | function (332) | same form | 0 hits outside (9 in it) |
| `requireAccepted` | function (419) | same form | 0 hits outside (37 in it) |
| `requireRejected` | function (429) | same form | 0 hits outside (60 in it) |
| `kOperationStems` | constant (40) | same form | 0 hits outside (2 in it) |

**SC-016 verdict at the close: no ODR conflict.** Every name the three files define is either in the T002 tables
(with the two known out-of-scope hits, `Capability` and `kMinDurationMs` / `kMaxDurationMs`, in other namespaces) or
in the table above with no hit outside its own TU.

