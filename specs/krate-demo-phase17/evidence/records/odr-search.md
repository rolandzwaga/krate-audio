# Krate Demo Phase 17: ODR search (T011, item 3)

**Date:** 2026-12-26. **HEAD:** `766d9eddb97e0118595ad98303daa044806a3430` (the phase base).
**Verdict: PASS, by the decision at the end of this file.** Two groups of hits (OPEN 1, OPEN 2) were outside the list that T011
accepts, so T011 stopped and surfaced them; both are accepted. No hit is in a
namespace of the new code (`Krate::Plugins::Presentation`, `Krate::TestSupport`) except the contract's own `OperationRecord`.

## How it was searched

Every C and C++ file under `dsp/ plugins/ tests/ apps/krate-demo` (without `node_modules`, `build`, `dist`): 2578 files. A scratch
script removed comments and literals, followed the namespace and class scopes, and listed each definition, forward declaration, friend
declaration, alias and using-declaration of the 59 names below: the types of plan 3.1 to 3.15, the corrections of `tasks.md`, and the five names
that T011 adds. A plain text search for `class|struct|enum|union|using|typedef … <name>` over the same text found no declaration
that the script had missed. `node tools/lint-odr.js`: `OK — 1225 definitions scanned, no cross-file name collisions` (it reads
`dsp/include` and `plugins/*/src` only, so it does not see the fixture or a test).

## Names without a hit (33)

- 3.1: `ViewClassTest`, `EnclosingPlace`, `ElementRow`, `ParameterText`, `LookNames`, `ElementTable`, `TableRule`, `TableProblem`, `TabGroup`, `ElementModel`
- 3.5: `EditorAdapterFactory`
- 3.6: `EditorAdapter`
- 3.7: `ShownPart`
- 3.8: `EditorLook`
- 3.9: `ShownResult`, `PanelMove`
- 3.11: `PresentationAdapter`
- 3.13: `ConformanceFinding`, `ShownAs`, `FrameListEntry`, `WalkedElement`, `FrameWalk`
- 3.14: `ShownRect`, `DrawnTooltip`, `NoZoom`, `ZoomHooks`, `ThreadCounters`, `AudioHooks`, `PresentationConformanceHooks`, `ConformanceReport`, `Offered`, `ConformanceCheck`
- 3.15: `BrokenFixture`

## Hits (97)

| Class | Hits | Meaning |
|---|---|---|
| A | 62 | Namespace `Profundum` or `Seraphis`, in a file that T061 or T071 deletes. Accepted |
| B | 7 | Namespace `Profundum` or `Seraphis`, in a file that stays while the declaration goes: `presentation_schema.h` (plan 3.11), `presentation_parameter_texts.h` (correction 1, becomes an alias), the forward declaration of `PresentationService` in `controller.h` (plan 3.11). Accepted |
| C | 21 | A using-declaration of an existing type. It creates no type |
| D | 1 | Test-local, in the plugin's own test namespace. Accepted |
| E | 1 | The contract's type, which the helper uses and does not declare again |
| OPEN 1 | 1 | Not on the accepted list: the fixture |
| OPEN 2 | 4 | Not on the accepted list by its letter: the plugins' test access |

| Name | Plan | Kind | Scope | Place | Class |
|---|---|---|---|---|---|
| `RectSource` | 3.1 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_schema.h:44` | B |
| `ViewKey` | 3.1 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_schema.h:36` | B |
| `ViewKey` | 3.1 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_schema.h:35` | B |
| `HighlightMark` | 3.2 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_view_state.h:28` | A |
| `HighlightMark` | 3.2 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_view_state.h:28` | A |
| `PresentationViewState` | 3.2 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_view_state.h:30` | A |
| `PresentationViewState` | 3.2 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_view_state.h:30` | A |
| `PresentationOperations` | 3.3 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_operations.h:46` | A |
| `PresentationOperations` | 3.3 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_operations.h:46` | A |
| `OperationRecord` | 3.3 | using | `Profundum::(anonymous)` | `plugins/profundum/src/controller/presentation_operations.cpp:19` | C |
| `OperationRecord` | 3.3 | using | `Profundum::(anonymous)` | `plugins/profundum/src/controller/presentation_provider.cpp:37` | C |
| `OperationRecord` | 3.3 | using | `ProfundumPluginTest::(anonymous)` | `plugins/profundum/tests/unit/presentation/presentation_conformance_checks.cpp:47` | C |
| `OperationRecord` | 3.3 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/profundum/tests/unit/presentation/presentation_lifecycle_test.cpp:72` | C |
| `OperationRecord` | 3.3 | using | `Seraphis::(anonymous)` | `plugins/seraphis/src/controller/presentation_operations.cpp:19` | C |
| `OperationRecord` | 3.3 | using | `Seraphis::(anonymous)` | `plugins/seraphis/src/controller/presentation_provider.cpp:34` | C |
| `OperationRecord` | 3.3 | using | `SeraphisTest::(anonymous)` | `plugins/seraphis/tests/unit/presentation/presentation_conformance_checks.cpp:47` | C |
| `OperationRecord` | 3.3 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/seraphis/tests/unit/presentation/presentation_lifecycle_test.cpp:84` | C |
| `OperationRecord` | 3.3 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/seraphis/tests/unit/presentation/presentation_two_editors_test.cpp:51` | C |
| `OperationRecord` | 3.3 | definition | `Krate::Plugins::Presentation` | `plugins/shared/src/presentation/presentation_contract.h:382` | E |
| `OperationRecord` | 3.3 | using | `Krate::DemoFixture` | `apps/krate-demo/fixture-plugin/src/fixture_operation_tracker.h:18` | C |
| `OperationRecord` | 3.3 | using | `Krate::DemoFixture::Test::(anonymous)` | `apps/krate-demo/fixture-plugin/tests/fixture_state_test.cpp:35` | C |
| `QueuedOperation` | 3.3 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_operations.h:33` | A |
| `QueuedOperation` | 3.3 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_operations.h:33` | A |
| `PresentationProvider` | 3.4 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_provider.h:38` | A |
| `PresentationProvider` | 3.4 | forward | `Profundum` | `plugins/profundum/src/controller/presentation_service.h:43` | A |
| `PresentationProvider` | 3.4 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_provider.h:39` | A |
| `PresentationProvider` | 3.4 | forward | `Seraphis` | `plugins/seraphis/src/controller/presentation_service.h:43` | A |
| `PresentationService` | 3.5 | forward | `Profundum` | `plugins/profundum/src/controller/controller.h:89` | B |
| `PresentationService` | 3.5 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_service.h:49` | A |
| `PresentationService` | 3.5 | forward | `Seraphis` | `plugins/seraphis/src/controller/controller.h:67` | B |
| `PresentationService` | 3.5 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_service.h:49` | A |
| `PresentationBindings` | 3.7 | definition | `Profundum::UI` | `plugins/profundum/src/ui/presentation_bindings.h:37` | A |
| `PresentationBindings` | 3.7 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/profundum/tests/unit/presentation/presentation_schema_test.cpp:76` | C |
| `PresentationBindings` | 3.7 | definition | `Seraphis::UI` | `plugins/seraphis/src/ui/presentation_bindings.h:43` | A |
| `PresentationBindings` | 3.7 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/seraphis/tests/unit/presentation/presentation_schema_test.cpp:83` | C |
| `MenuCloseResult` | 3.8 | definition | `Profundum::UI` | `plugins/profundum/src/ui/presentation_menus.h:39` | A |
| `MenuCloseResult` | 3.8 | definition | `Seraphis::UI` | `plugins/seraphis/src/ui/presentation_menus.h:40` | A |
| `PresentationMenus` | 3.8 | definition | `Profundum::UI` | `plugins/profundum/src/ui/presentation_menus.h:41` | A |
| `PresentationMenus` | 3.8 | definition | `Seraphis::UI` | `plugins/seraphis/src/ui/presentation_menus.h:42` | A |
| `PresentationHighlightView` | 3.8 | definition | `Profundum::UI` | `plugins/profundum/src/ui/presentation_overlays.h:28` | A |
| `PresentationHighlightView` | 3.8 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/profundum/tests/unit/presentation/presentation_tooltip_test.cpp:61` | C |
| `PresentationHighlightView` | 3.8 | definition | `Seraphis::UI` | `plugins/seraphis/src/ui/presentation_overlays.h:28` | A |
| `PresentationHighlightView` | 3.8 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/seraphis/tests/unit/presentation/presentation_tooltip_test.cpp:72` | C |
| `TooltipLook` | 3.8 | definition | `Profundum::UI` | `plugins/profundum/src/ui/presentation_overlays.h:36` | A |
| `TooltipLook` | 3.8 | definition | `Seraphis::UI` | `plugins/seraphis/src/ui/presentation_overlays.h:36` | A |
| `TooltipLayout` | 3.8 | definition | `Profundum::UI` | `plugins/profundum/src/ui/presentation_overlays.h:41` | A |
| `TooltipLayout` | 3.8 | definition | `Seraphis::UI` | `plugins/seraphis/src/ui/presentation_overlays.h:41` | A |
| `PresentationTooltipView` | 3.8 | definition | `Profundum::UI` | `plugins/profundum/src/ui/presentation_overlays.h:51` | A |
| `PresentationTooltipView` | 3.8 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/profundum/tests/unit/presentation/presentation_tooltip_test.cpp:62` | C |
| `PresentationTooltipView` | 3.8 | definition | `Seraphis::UI` | `plugins/seraphis/src/ui/presentation_overlays.h:51` | A |
| `PresentationTooltipView` | 3.8 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/seraphis/tests/unit/presentation/presentation_tooltip_test.cpp:73` | C |
| `PresentationEditor` | 3.9 | forward | `Profundum::UI` | `plugins/profundum/src/controller/presentation_provider.h:35` | A |
| `PresentationEditor` | 3.9 | forward | `Profundum::UI` | `plugins/profundum/src/controller/presentation_service.h:46` | A |
| `PresentationEditor` | 3.9 | definition | `Profundum::UI` | `plugins/profundum/src/ui/presentation_editor.h:44` | A |
| `PresentationEditor` | 3.9 | forward | `Seraphis::UI` | `plugins/seraphis/src/controller/presentation_provider.h:36` | A |
| `PresentationEditor` | 3.9 | forward | `Seraphis::UI` | `plugins/seraphis/src/controller/presentation_service.h:46` | A |
| `PresentationEditor` | 3.9 | definition | `Seraphis::UI` | `plugins/seraphis/src/ui/presentation_editor.h:48` | A |
| `PresentationTestSeams` | 3.10 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_test_seams.h:32` | A |
| `PresentationTestSeams` | 3.10 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_test_seams.h:32` | A |
| `PresentationLockProbe` | 3.10 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_test_seams.h:44` | A |
| `PresentationLockProbe` | 3.10 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/profundum/tests/unit/presentation/presentation_threads_test.cpp:54` | C |
| `PresentationLockProbe` | 3.10 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_test_seams.h:45` | A |
| `PresentationLockProbe` | 3.10 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/seraphis/tests/unit/presentation/presentation_threads_test.cpp:60` | C |
| `PresentationTrackedMutex` | 3.10 | friend | `Profundum::PresentationLockProbe` | `plugins/profundum/src/controller/presentation_test_seams.h:51` | A |
| `PresentationTrackedMutex` | 3.10 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_test_seams.h:57` | A |
| `PresentationTrackedMutex` | 3.10 | friend | `Seraphis::PresentationLockProbe` | `plugins/seraphis/src/controller/presentation_test_seams.h:52` | A |
| `PresentationTrackedMutex` | 3.10 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_test_seams.h:58` | A |
| `PresentationUiThreadCheck` | 3.10 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_test_seams.h:80` | A |
| `PresentationUiThreadCheck` | 3.10 | friend | `Profundum::ScopedExpectedUiThreadViolation` | `plugins/profundum/src/controller/presentation_test_seams.h:99` | A |
| `PresentationUiThreadCheck` | 3.10 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/profundum/tests/unit/presentation/presentation_threads_test.cpp:56` | C |
| `PresentationUiThreadCheck` | 3.10 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_test_seams.h:81` | A |
| `PresentationUiThreadCheck` | 3.10 | friend | `Seraphis::ScopedExpectedUiThreadViolation` | `plugins/seraphis/src/controller/presentation_test_seams.h:100` | A |
| `PresentationUiThreadCheck` | 3.10 | using | `(anonymous)::KRATE_UNITY_ID::(anonymous)` | `plugins/seraphis/tests/unit/presentation/presentation_threads_test.cpp:62` | C |
| `ScopedExpectedUiThreadViolation` | 3.10 | definition | `Profundum` | `plugins/profundum/src/controller/presentation_test_seams.h:89` | A |
| `ScopedExpectedUiThreadViolation` | 3.10 | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_test_seams.h:90` | A |
| `ScopedExpectedUiThreadViolation` | 3.10 | definition | `Krate::DemoFixture` | `apps/krate-demo/fixture-plugin/src/fixture_test_seams.h:63` | OPEN 1 |
| `PresentationTestAccess` | 3.10 | friend | `Profundum::Controller` | `plugins/profundum/src/controller/controller.h:125` | OPEN 2 |
| `PresentationTestAccess` | 3.10 | friend | `Profundum::PresentationProvider` | `plugins/profundum/src/controller/presentation_provider.h:70` | A |
| `PresentationTestAccess` | 3.10 | friend | `Profundum::PresentationService` | `plugins/profundum/src/controller/presentation_service.h:71` | A |
| `PresentationTestAccess` | 3.10 | forward | `Profundum` | `plugins/profundum/src/controller/presentation_test_seams.h:30` | A |
| `PresentationTestAccess` | 3.10 | friend | `Profundum::UI::PresentationEditor` | `plugins/profundum/src/ui/presentation_editor.h:68` | A |
| `PresentationTestAccess` | 3.10 | forward | `Profundum` | `plugins/profundum/src/ui/presentation_menus.h:31` | A |
| `PresentationTestAccess` | 3.10 | friend | `Profundum::UI::PresentationMenus` | `plugins/profundum/src/ui/presentation_menus.h:56` | A |
| `PresentationTestAccess` | 3.10 | definition | `Profundum` | `plugins/profundum/tests/unit/presentation/presentation_test_access.h:27` | OPEN 2 |
| `PresentationTestAccess` | 3.10 | friend | `Seraphis::Controller` | `plugins/seraphis/src/controller/controller.h:130` | OPEN 2 |
| `PresentationTestAccess` | 3.10 | friend | `Seraphis::PresentationProvider` | `plugins/seraphis/src/controller/presentation_provider.h:71` | A |
| `PresentationTestAccess` | 3.10 | friend | `Seraphis::PresentationService` | `plugins/seraphis/src/controller/presentation_service.h:72` | A |
| `PresentationTestAccess` | 3.10 | forward | `Seraphis` | `plugins/seraphis/src/controller/presentation_test_seams.h:30` | A |
| `PresentationTestAccess` | 3.10 | friend | `Seraphis::UI::PresentationEditor` | `plugins/seraphis/src/ui/presentation_editor.h:79` | A |
| `PresentationTestAccess` | 3.10 | forward | `Seraphis` | `plugins/seraphis/src/ui/presentation_menus.h:32` | A |
| `PresentationTestAccess` | 3.10 | friend | `Seraphis::UI::PresentationMenus` | `plugins/seraphis/src/ui/presentation_menus.h:57` | A |
| `PresentationTestAccess` | 3.10 | definition | `Seraphis` | `plugins/seraphis/tests/unit/presentation/presentation_test_access.h:28` | OPEN 2 |
| `WalkedView` | 3.13 | definition | `Profundum::UI::(anonymous)` | `plugins/profundum/src/ui/presentation_bindings.cpp:43` | A |
| `WalkedView` | 3.13 | definition | `Seraphis::UI::(anonymous)` | `plugins/seraphis/src/ui/presentation_bindings.cpp:35` | A |
| `WhichEditor` | 3.15 | definition | `SeraphisTest` | `plugins/seraphis/tests/unit/presentation/presentation_session.h:67` | D |
| `PresentationParameterText` | corrections | definition | `Profundum` | `plugins/profundum/src/controller/presentation_parameter_texts.h:27` | B |
| `PresentationParameterText` | corrections | definition | `Seraphis` | `plugins/seraphis/src/controller/presentation_parameter_texts.h:26` | B |

## The open hits

**OPEN 1: `Krate::DemoFixture::ScopedExpectedUiThreadViolation`**, `apps/krate-demo/fixture-plugin/src/fixture_test_seams.h:63`.
Plan 3 says that the seam types exist only in namespaces `Profundum` and `Seraphis`. For this one that is wrong. The fixture is not
deleted and stays an independent implementation (DS2), so the name remains beside the helper's
`Krate::Plugins::Presentation::ScopedExpectedUiThreadViolation` (plan 3.10).
- The qualified names differ, so the two are not one entity.
- Today only the fixture's own bundles, `krate_demo_fixture_tests` and `krate_demo_host_tests` link the fixture core
  (`apps/krate-demo/fixture-plugin/CMakeLists.txt:24, :33`, `fixture-plugin/tests/CMakeLists.txt:35`, `host/tests/CMakeLists.txt:65`).
  By plan 2.2 the helper goes only into the two plugin cores and `shared_tests`, so no executable would hold both.
- No file under `apps/krate-demo` has a `using namespace` for a namespace of the presentation code.

**OPEN 2: `Profundum::PresentationTestAccess` and `Seraphis::PresentationTestAccess`.** The definitions are in the test folders
(`presentation_test_access.h`), but in the product's namespace and not in `ProfundumPluginTest` / `SeraphisTest`. T062 and T072 keep these
files; the friend declarations in both `controller.h` are in files that stay too. The plan intends the third one,
`Krate::Plugins::Presentation::PresentationTestAccess`, once in each test executable (3.10, T062). The qualified names differ.

## Decision

Decided by the main loop on 2026-12-26, as a technical question; it is not a ruling of the user. **Both groups are accepted as they
are; no type gets another name.**

- The qualified names differ in every case, so no two definitions are of one entity and the one-definition rule is not touched.
- Checked in the CMake files on 2026-12-26: the fixture core is linked only by the two fixture bundles, `krate_demo_fixture_tests`
  and `krate_demo_host_tests`, and neither test executable names a plugin core, `shared_tests` or a presentation helper (which does not exist yet; plan 2.2 makes it a library of its own).
- Condition: it stays so. FR-002's source check (`phase17-sources.test.mjs`) is red when the fixture core links the helper.

Plan section 3 and T011 are corrected to say this.
