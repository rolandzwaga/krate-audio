# DS6 and DS12: verdict record (T013)

**Status: CLOSED, both answers yes (2026-12-25, main loop).**

- **DS12: yes.** A never-shown parent gives a usable platform frame and running timers.
- **DS6: yes.** Ending the stored session removes the menu, runs its completion and loses no pick.

The run in the tree, after the main loop added the COM initialisation to
`plugins/profundum/tests/unit/presentation/presentation_test_window.cpp` (test support only; no assertion and no product
code changed):

| Case | Last output line | Log |
|---|---|---|
| `Profundum_PresentationOptionMenus` | `All tests passed (32 assertions in 1 test case)` | `F:/tmp/gate/kd11-com-OptionMenus.log` |
| `Profundum_PresentationMenuPicks` | `All tests passed (29 assertions in 1 test case)` | `F:/tmp/gate/kd11-com-MenuPicks.log` |

Build: `F:/tmp/gate/kd11-com-build.log`, exit 0, `check-build-warnings: OK`. Every case of the ON test binary now runs with COM
initialised on the main thread, as in a real host.

# How it got there: T013's record before that edit

T013's status then was "OPEN, blocked": both cases were red in the tree, because the test process never initialised COM.

## Answers

| Question | In the tree | Scratch relink with COM |
|---|---|---|
| DS12: does a never-shown parent give a usable platform frame and running timers? | Partly shown: the platform frame exists and its size is not empty (`presentation_menus_test.cpp:126-127` passed). Timers not reached | Yes: the fade-in, which runs on a timer, completed (`:142`) |
| DS6: does ending the stored session remove the menu, run its completion and lose no pick? | Not reached: no menu opens | Yes: the menu was gone and 0 edits were sent (`:160-168`); a pick still fading gave exactly one begin, perform and end with the picked value (`:195-207`) |

Neither answer is an observed "no". Neither has a passing in-tree run.

## What was run

Each case ran once, by name, through `specs/krate-demo-phase11/evidence/test-profile.mjs`.

**1. Red before the implementation (T011).** Both cases failed by an assertion, `REQUIRE( menus.open(kRow) )` with
expansion `false`. Logs: `F:/tmp/gate/kd11-t011-Profundum_Presentation{OptionMenus,MenuPicks}.log`.

**2. In the tree, after the implementation (T012).** Build log `F:/tmp/gate/t012-build.log`; executable
`build/krate-demo-probes/bin/Release/profundum_tests.exe`. After this build T012 re-wrapped one comment in
`presentation_menus.cpp`; the code is the same.

| Case | Failing line | Last output lines |
|---|---|---|
| `Profundum_PresentationOptionMenus` | `presentation_menus_test.cpp(137)`, `REQUIRE( menus.open(kRow) )`, "Unknown exception" | `test cases: 1 \| 0 passed \| 1 failed`, `assertions: 11 \| 10 passed \| 1 failed` |
| `Profundum_PresentationMenuPicks` | `presentation_menus_test.cpp(184)`, `REQUIRE( menus.open(kRow) )`, "Unknown exception" | `test cases: 1 \| 1 failed`, `assertions: 8 \| 7 passed \| 1 failed` |

Logs: `F:/tmp/gate/t012-Profundum_Presentation{OptionMenus,MenuPicks}.log`.

**3. Scratch relink with COM (T012).** The link inputs of run 2 plus one extra object, whose static initialiser calls
`CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)` before `main`. No repository file changed for it. T012 deleted the
scratch folder afterwards, so only the logs remain.

| Case | Last output line |
|---|---|
| `Profundum_PresentationOptionMenus` | `All tests passed (32 assertions in 1 test case)` |
| `Profundum_PresentationMenuPicks` | `All tests passed (29 assertions in 1 test case)` |

Logs: `F:/tmp/gate/t012-com-Profundum_Presentation{OptionMenus,MenuPicks}.log`.

## Where the source and the observation part

Observed for the OptionMenus case: access violation `c0000005` in `D2DBitmap::D2DBitmap`, called through
`PresentationMenus::open`, `COptionMenu::popup`, `GenericOptionMenu::popup`, `DataSource::calculateMaxWidth`,
`COffscreenContext::create` and `Win32Factory::createBitmap` (`F:/tmp/gate/t012-cdb.log`). The MenuPicks case was not run
under the debugger; it fails at the same call and passes with the same change.

Paths are under `extern/vst3sdk/vstgui4/vstgui/lib/`:

- `platform/win32/win32factory.cpp:115`: VSTGUI creates its WIC factory once, when it is initialised, and does not check
  the result. Without COM the pointer stays null.
- `platform/common/genericoptionmenu.cpp:62`: the generic menu creates an offscreen context to measure its text.
- `platform/win32/direct2d/d2dbitmap.cpp:37`: that context's bitmap uses the WIC factory unchecked.
- `platform/win32/win32frame.cpp:198`: the frame does call `OleInitialize`, but only after the factory was created.

DS6 and DS12 say nothing about COM. The repository already knows the need: `tests/test_helpers/editor_screenshot.h:61-71`
initialises COM for the same reason, and never uninitialises it.

## Needed to close this record

1. Permission to edit T010's file `plugins/profundum/tests/unit/presentation/presentation_test_window.cpp`: include
   `objbase.h` and initialise COM (apartment-threaded) on the main thread before `main()`, never uninitialised. It has to
   precede the first `ensureVstguiInitialized()` of the process (`tests/test_helpers/editor_lifecycle_harness.h:63-77`),
   which an earlier editor case may call. All cases of the ON test binary then run with COM initialised.
2. One build of `profundum_tests`, then each of the two cases once, in the tree.
3. The in-tree output and the two one-line answers written here. If either answer is then "no", the phase stops.

No fallback was used or is proposed: no simulated input, no native menu, no second menu widget, no shown window.

## Date

2026-12-25
