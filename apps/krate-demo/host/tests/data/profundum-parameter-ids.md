# Profundum ParamID oracle: derivation

`profundum-parameter-ids.json` beside this file is the SC-003 oracle of `KrateDemoHostProfundum_DumpMatchesEnum`
(`../profundum_test.cpp`; specs/krate-demo-phase5 spec SC-003, FR-122, tasks.md T031). It is derived once, by hand,
from the `ParameterIDs` enum, `plugins/profundum/src/plugin_ids.h:132-250` (the enum's last enumerator is at :250 and
its closing brace at :251), never from a host dump, so the dump loop is checked against a list it did not produce.

## Rule

- Every enumerator of `ParameterIDs` is a `ParamID` except the band sentinels `*ParamRangeEnd` and `kNumRoutedIds`.
- An enumerator without an initializer takes the previous enumerator's value plus one (C++ [dcl.enum]/2). Each band
  starts at an explicit value; the enum's own comment says so (`plugin_ids.h:130`).
- The sentinels excluded: `kGlobalParamRangeEnd = 100` (:141), `kMacroParamRangeEnd = 200` (:149),
  `kCoreParamRangeEnd = 300` (:162), `kAnchorParamRangeEnd = 400` (:171), `kNoteParamRangeEnd = 500` (:192),
  `kFoldParamRangeEnd = 600` (:196), `kCharacterParamRangeEnd = 700` (:201), `kDynamicsParamRangeEnd = 800` (:205),
  `kFieldParamRangeEnd = 900` (:217), `kMotionParamRangeEnd = 1000` (:234), `kMorphParamRangeEnd = 1100` (:248),
  `kNumRoutedIds = 1012` (:250). Each sentinel is followed by an enumerator with its own explicit value, so no
  implicit enumerator counts on from a sentinel.

## Bands

| Band | Lines | First value | Enumerators | IDs | Count |
|---|---|---|---|---|---|
| Global | :133-140 | `kOutputGainId = 0` (:133) | all eight explicit | 0-7 | 8 |
| Macros, Mass, Morph position | :143-148 | `kMacroWeightId = 100` (:143) | all six explicit | 100-105 | 6 |
| Core | :151-161 | `kCoreDepthId = 200` (:151) | 10 implicit after it | 200-210 | 11 |
| Anchor | :164-170 | `kAnchorWaveformId = 300` (:164) | 6 implicit | 300-306 | 7 |
| Drop | :173-176 | `kDropAmountId = 400` (:173) | 3 implicit | 400-403 | 4 |
| Note behaviour | :177-184 | `kNoteMonoPriorityId = 410` (:177) | 7 implicit | 410-417 | 8 |
| Amp envelope | :185-191 | `kAmpAttackId = 420` (:185) | 6 implicit | 420-426 | 7 |
| Fold | :194-195 | `kFoldAmountId = 500` (:194) | `kFoldShapeId = 501` explicit (:195) | 500-501 | 2 |
| Character | :198-200 | `kCharacterId = 600` (:198) | 2 implicit | 600-602 | 3 |
| Mass dynamics | :203-204 | `kDynamicsTransientAttackId = 700` (:203) | 1 implicit | 700-701 | 2 |
| Stereo field | :207-216 | `kFieldImageModeId = 800` (:207) | 9 implicit | 800-809 | 10 |
| Motion | :219-233 | `kMotionSourceId = 900` (:219) | 14 implicit | 900-914 | 15 |
| Morph control | :236-238 | `kMorphAnchorModeId = 1000` (:236) | `1001`, `1002` explicit (:237, :238) | 1000-1002 | 3 |
| Morph modulation | :239-247 | `kMorphModSourceId = 1003` (:239) | 8 implicit | 1003-1011 | 9 |

Total: 8 + 6 + 11 + 7 + 4 + 8 + 7 + 2 + 3 + 2 + 10 + 15 + 3 + 9 = **95**.

## Cross-checks (read, not derived from)

- The enum's own static assertions agree with the implicit runs: `kMorphModCycleSyncRateId == 1011` (:253),
  `kMorphModCycleSyncRateId + 1 == kNumRoutedIds` (:254), and `kAmpReleaseCurveId == 426`, `kMotionEnvDecayId == 914`,
  `kFieldSyncRateId == 809`, `kCoreExcitationAsymmetryId == 208`, `kAnchorFoldFeedId == 306`,
  `kNotePitchBendRangeId == 417` (:255-257).
- The count equals P1-01's measured parameter count, 95 (`specs/krate-demo/probes/results.md:32`), so the
  controller's registrations did not need to be read to resolve a difference (spec SC-003).

Derived 2026-12-17 by tasks.md T031. When `plugin_ids.h` changes, re-derive by this rule; never copy a dump.
