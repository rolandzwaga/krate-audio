# Krate Demo Phase 13: start record (T001)

## Phase base: 7c92c2aeec4136b05fb9b148c6cefb29d1102e47

`git rev-parse HEAD` on branch `feat/krate-demo` before any build-stage change of Phase 13 (commit
`7c92c2aee docs(krate-demo): phase 16 build record and trial started`). The plan was verified against `cc9928aec`.
`git diff --stat cc9928aec HEAD` over `plugins/`, `tools/`, `cmake/`, `CMakeLists.txt`, `extern/`, `.github/`, `dsp/`, `tests/`
and `apps/` names only files under `apps/krate-demo/` (25 files, Phase 16). `src/engine/presentation-tracker.ts` is not among
them, and nothing under `plugins/` changed.

## Starting status

Command: `git status --porcelain=v1 --untracked-files=all` (from the repository root, before this file was written).
Output:

```
?? macos.txt
```

Changed tracked files: none. Untracked files: `macos.txt` only (the user's file).

Planned stop check (tasks.md T001 step 1): passed. `plugins/`, `apps/krate-demo/`, `tools/` and `.github/` hold no uncommitted
change.

## Tools

| Tool | Command | Output |
|---|---|---|
| FFmpeg | `ffmpeg -version` (first line) | `ffmpeg version 9.1-full_build-www.gyan.dev Copyright (c) 2000-2026 the FFmpeg developers` |
| CMake | `"C:/Program Files/CMake/bin/cmake.exe" --version` (first line) | `cmake version 3.31.3` |
| Node | `node --version` | `v24.23.0` |

## Build trees

Read from each tree's `CMakeCache.txt` (line number in brackets). Nothing was configured or built.

| Tree | `KRATE_PRESENTATION_API` | `VSTWORK_COPY_TO_VST3_FOLDER` | `VSTWORK_INSTALL_PRESETS` | Plan §8.2 | Differs |
|---|---|---|---|---|---|
| `build/krate-demo-probes` | ON (:779) | OFF (:988) | OFF (:991) | ON, installs OFF | no |
| `build/windows-x64-release` | OFF (:878) | ON (:1144) | ON (:1147) | OFF, installs ON | no |
| `build/windows-ninja` | ON (:886) | OFF (:1152) | OFF (:1155) | ON, installs OFF | no |
| `build-asan` | ON (:876) | OFF (:1142) | OFF (:1145) | ON, installs OFF | no |

`build-asan` also has `ENABLE_ASAN:BOOL=ON` (:603).

## ODR search

Command: `grep -rnE "\b(class|struct|enum|using)( class| struct)?( \[\[[a-z]+\]\])? (<names>)\b"` over `dsp`, `plugins`, `tests`
and, for the fixture, `apps/krate-demo`; files `*.h`, `*.hpp`, `*.cpp`, `*.mm`.

Names of plan §3: `PresentationService`, `ViewPlace`, `ViewKeyKind`, `ViewType`, `ViewKey`, `PresentationRow`,
`PresentationParameterText`, `HighlightMark`, `PresentationViewState`, `QueuedOperation`, `TerminalEvent`,
`PresentationOperations`, `PresentationProvider`, `PresentationMenus`, `MenuCloseResult`, `BoundView`, `PresentationBindings`,
`PresentationHighlightView`, `PresentationTooltipView`, `PresentationEditor`, `PresentationTestSeams`, `PresentationLockProbe`,
`PresentationTrackedMutex`, `PresentationUiThreadCheck`, `ScopedExpectedUiThreadViolation`.
Names of plan §7.1: `PresentationSession`, `SessionEditor`, `PresentationTestAccess`, `ConformanceHooks`.

**No hit in namespace `Seraphis`, `Seraphis::UI` or `SeraphisTest`: no stop.** All hits are of the accepted kinds.

### Namespace `Profundum`, `Profundum::UI` and `ProfundumPluginTest` (another binary)

Paths are relative to `plugins/profundum/`.

| Name | Definition | Forward or friend declaration |
|---|---|---|
| `QueuedOperation` | `src/controller/presentation_operations.h:33` | |
| `TerminalEvent` | `src/controller/presentation_operations.h:40` | |
| `PresentationOperations` | `src/controller/presentation_operations.h:46` | |
| `PresentationParameterText` | `src/controller/presentation_parameter_texts.h:27` | |
| `PresentationProvider` | `src/controller/presentation_provider.h:38` | `src/controller/presentation_service.h:43` |
| `ViewKeyKind` | `src/controller/presentation_schema.h:30` | |
| `ViewKey` | `src/controller/presentation_schema.h:36` | |
| `PresentationRow` | `src/controller/presentation_schema.h:46` | |
| `PresentationService` | `src/controller/presentation_service.h:49` | `src/controller/controller.h:89` |
| `PresentationTestSeams` | `src/controller/presentation_test_seams.h:32` | |
| `PresentationLockProbe` | `src/controller/presentation_test_seams.h:44` | |
| `PresentationTrackedMutex` | `src/controller/presentation_test_seams.h:57` | `src/controller/presentation_test_seams.h:51` |
| `PresentationUiThreadCheck` | `src/controller/presentation_test_seams.h:80` | `src/controller/presentation_test_seams.h:99` |
| `ScopedExpectedUiThreadViolation` | `src/controller/presentation_test_seams.h:89` | |
| `HighlightMark` | `src/controller/presentation_view_state.h:28` | |
| `PresentationViewState` | `src/controller/presentation_view_state.h:30` | |
| `BoundView` | `src/ui/presentation_bindings.h:32` | |
| `PresentationBindings` | `src/ui/presentation_bindings.h:37` | |
| `PresentationEditor` | `src/ui/presentation_editor.h:44` | `src/controller/presentation_provider.h:35`, `src/controller/presentation_service.h:46` |
| `MenuCloseResult` | `src/ui/presentation_menus.h:39` | |
| `PresentationMenus` | `src/ui/presentation_menus.h:41` | |
| `PresentationHighlightView` | `src/ui/presentation_overlays.h:28` | |
| `PresentationTooltipView` | `src/ui/presentation_overlays.h:51` | |
| `ConformanceHooks` | `tests/unit/presentation/presentation_conformance_checks.h:22` | |
| `SessionEditor` | `tests/unit/presentation/presentation_session.h:65` | |
| `PresentationSession` | `tests/unit/presentation/presentation_session.h:73` | `tests/unit/presentation/presentation_session.cpp:120` (its nested `Recording`) |
| `PresentationTestAccess` | `tests/unit/presentation/presentation_test_access.h:27` | `src/controller/controller.h:125`, `src/controller/presentation_provider.h:70`, `src/controller/presentation_service.h:71`, `src/controller/presentation_test_seams.h:30`, `src/ui/presentation_menus.h:31` |

### Fixture, namespace `Krate::DemoFixture` (another binary)

- `ScopedExpectedUiThreadViolation`: `apps/krate-demo/fixture-plugin/src/fixture_test_seams.h:63`.

### The same binary, `seraphis_tests`

- `BoundView`: `plugins/seraphis/tests/unit/parameter_surface_test.cpp:463`, in the unnamed namespace that opens at :95 inside
  the file's own unity namespace (:90). It stays unambiguous as long as no test writes `using namespace Seraphis::UI`. No file
  under `plugins/` does today.

### No hit

`ViewPlace`, `ViewType`. For the scaffold task: the VST3 SDK has a **namespace** `Steinberg::Vst::ViewType`
(`extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:110`). It is no ODR clash. Seraphis' controller names it as
`Vst::ViewType::kEditor` (`plugins/seraphis/src/controller/controller.cpp:296`), which stays unambiguous next to an enum
`Seraphis::ViewType`. An unqualified `ViewType` in a scope with `using namespace Steinberg::Vst` could be ambiguous.

## Spec corrections

The five rows of the first table in plan §0, applied to `spec.md`:

| Place | Correction |
|---|---|
| "Lanes", row A13 | Release build with `/Zi` instead of RelWithDebInfo |
| SC-034 | the scope rule: whole diff outside `apps/krate-demo/`; inside it, commits that name another phase and not this one are left out (PD13) |
| FR-026 | a collapse, by the API or by the user, hides a tooltip only when its element will no longer show; one on `drawer.handle` or on the tab strip stays |
| FR-032 | `open` shows the hidden browser again; no browser is removed from the frame |
| SC-029 | the 300 ms pause before a capture; that `completed` never comes before the move is proven by SC-008 alone |

No threshold moved.

## Date

2026-12-25 (recorded 2026-12-25T20:50:24Z).
