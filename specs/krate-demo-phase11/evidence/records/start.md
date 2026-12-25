# Phase 11 start record (T001)

## Phase base: c91dfcbdb168404528c1b2347d46b0f87ce5cbe4

Branch `feat/krate-demo`; HEAD commit `c91dfcbdb feat(krate-demo): narration import and timeline fitting (phase 14)`
(`git rev-parse HEAD`).

## Starting status

`git status --porcelain=v1 --untracked-files=all` from the repository root, before this task wrote anything:

```
?? macos.txt
?? specs/krate-demo-phase14/evidence/records/lane-b14/build.log
?? specs/krate-demo-phase14/evidence/records/lane-b14/result.json
```

Only the paths tasks.md T001 step 1 tolerates; no tracked file is changed. This phase's `spec.md`, `plan.md` and
`tasks.md` are committed in the phase base.

## Tools

| Tool | Command | Result |
|---|---|---|
| Node | `node --version` | `v24.23.0` (required: v24.x, met) |
| CMake | `"C:/Program Files/CMake/bin/cmake.exe" --version` | `3.31.3` |
| Git | `git --version` | `2.56.1.windows.1` |

## Build trees

| Cache line | `build/krate-demo-probes/CMakeCache.txt` | `build/windows-x64-release/CMakeCache.txt` |
|---|---|---|
| `KRATE_PRESENTATION_API` | `:779` `KRATE_PRESENTATION_API:BOOL=ON` | no such line |
| `VSTWORK_COPY_TO_VST3_FOLDER` | `:988` `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF` | `:1140` `VSTWORK_COPY_TO_VST3_FOLDER:BOOL=ON` |
| `VSTWORK_INSTALL_PRESETS` | `:991` `VSTWORK_INSTALL_PRESETS:BOOL=OFF` | `:1143` `VSTWORK_INSTALL_PRESETS:BOOL=ON` |

- `build/krate-demo-probes`: ON, OFF, OFF, as required.
- `build/windows-x64-release`: does not say ON for the first option, as required. The cache holds no
  `KRATE_PRESENTATION_API` entry at all: the file is dated 2026-12-16 and the option was added on 2026-12-17
  (`2d4f22928`). The next configure adds it with its default, OFF (`CMakeLists.txt:145`). Its two install options are ON, so a plugin bundle target built
  there installs into the system folders.

## Name check

Command, from the repository root (`--exclude-dir=node_modules` added to the command of tasks.md T001 step 3, to skip
installed npm packages):

```
grep -rnE "(class|struct|enum class) (Presentation(Service|Provider|Operations|Editor|Bindings|Menus|HighlightView|TooltipView|ViewState|Row|TestSeams|TestAccess|TrackedMutex|LockProbe|UiThreadCheck|Session)|ScopedExpectedUiThreadViolation|ViewKey|ViewKeyKind|ViewClass|RectSource|HighlightMark|BoundView|MenuCloseResult|TooltipLook|TooltipLayout|QueuedOperation|PendingOpen|ConformanceHooks|NeverShownParentWindow)\b" --exclude-dir=node_modules dsp plugins apps tests
```

Output:

```
plugins/seraphis/tests/unit/parameter_surface_test.cpp:463:struct BoundView {
apps/krate-demo/fixture-plugin/src/fixture_test_seams.h:63:class ScopedExpectedUiThreadViolation {
```

Both are the hits tasks.md accepts: `BoundView` in a Seraphis test (another binary) and
`ScopedExpectedUiThreadViolation` in the fixture plugin. No hit under `plugins/profundum`, so none in namespace
`Profundum`, `Profundum::UI` or `ProfundumPluginTest`.

Verdict: clean.

## Spec refinements

Three refinements in `specs/krate-demo-phase11/spec.md` (plan §3.12, last row); no bar is lowered:

1. "Success criteria", first paragraph: the run command is the one of tasks.md "Lanes", behind the test profile and with
   the four timing exclusions that `tools/run-gate.js:91-93` requires.
2. Overview and FR-050: three ON-only editor behaviours instead of two. The third is the SDK's right-click menu, drawn
   inside the frame because the menu theme applies to the whole frame (plan PD16).
3. FR-057, one new bullet: an `open` that shares its menu with another operation ends `cancelled`, `operation_cancelled`,
   `superseded` when that other operation's cancel or timeout closes the menu (plan PD8).

## Date

2026-12-25
