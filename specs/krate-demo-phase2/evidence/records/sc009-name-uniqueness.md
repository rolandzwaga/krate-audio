# SC-009 / FR-041: header function names are unique (T019, rewritten by T062)

- **Date:** 2026-12-15
- **Commit:** `6cba26e9e2f5b2e525f5e1c9ab6451544f6488e2` (working tree, untracked files included)
- **Script:** `node specs/krate-demo-phase2/evidence/sc009-name-uniqueness.js`
- **Header:** `plugins/shared/src/presentation/presentation_contract.h`
- **Extraction:** 41 names extracted by the declarator regex, 41 expected; missing [], extra []
- **Search:** `git grep -nw --untracked <name> -- 'dsp/*.h' 'dsp/*.cpp' 'plugins/*.h' 'plugins/*.cpp' 'tests/*.h' 'tests/*.cpp'`; allowed files: `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp`, `plugins/shared/tests/presentation_contract_isolation.cpp`
- **Excluded:** `operator<=>`, `operator==`, `~IPresentationEventSink`, `~IPresentationProvider` (found in the header: `operator<=>`, `operator==`, `~IPresentationEventSink`, `~IPresentationProvider`). Reason: the audio-thread lint follows name-based calls (tools/lint-audio-thread-allocations.js:9-12); an operator is invoked as an expression, never by a bare name, so no audio-path call can resolve to it, and `grep -w operator==` would match every operator== in the tree; a destructor's name is its class name, covered by the type search of SC-016 (plan §3.10, SR-7).
- **Lint:** `node tools/lint-audio-thread-allocations.js` exit 0; last line: `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline`
- **Baseline:** `git diff --quiet -- tools/lint-audio-thread-allocations-baseline.json` exit 0
- **Verdict:** GREEN

## Per-name results

| Name | Hits | Files |
|---|---|---|
| `onPresentationEvent` | 3 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `negotiatePresentationVersion` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `getPresentationCapabilities` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `getLifecycleStatus` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `getPresentationSchema` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `getPresentationState` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `getOperationStatus` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `performPresentationAction` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `setPresentationState` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `cancelOperation` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `clearAllHighlights` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `resetPresentationState` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `setPresentationEventSink` | 3 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp` |
| `isValidElementId` | 20 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `isValidSegmentId` | 14 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `isActionAllowedForType` | 10 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `capabilityForAction` | 6 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `isValidStatusTransition` | 5 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `isValidInitialStatus` | 12 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `errorCodeForCheckStep` | 5 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `firstFailedCheckStep` | 6 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `negotiateVersion` | 7 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validateVersionRange` | 6 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `defaultDisposition` | 5 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validateElementDefinition` | 29 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validateSchemaDocument` | 27 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validateCapabilities` | 15 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validateStateQuery` | 7 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validateActionRequest` | 17 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validateHighlightArguments` | 13 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validateStateChangeRequest` | 16 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validateOperationOptions` | 6 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `validatePresentationError` | 8 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `toWireName` | 17 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `parseWireName` | 18 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/presentation_contract_isolation.cpp`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `hasCapability` | 6 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `addCapability` | 13 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `capabilityCount` | 2 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `presentationCodePointCount` | 6 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `presentationSegmentPasses` | 5 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp` |
| `presentationTokenIsDigits` | 5 | `plugins/shared/src/presentation/presentation_contract.h`, `plugins/shared/tests/test_presentation_contract.cpp` |
