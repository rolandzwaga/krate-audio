# Krate Demo Phase 23: real host, warnings and clang-tidy of the first half (T070)

2026-12-28, branch `feat/krate-demo`, working tree on top of `34d8950c9`. Phase base `313e13a22d5d32c6d7c2dc78793faeb4128650a3`, written `<base>` below.
Build tree `build/krate-demo-probes`: `KRATE_PRESENTATION_API` ON, `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` OFF.
`<profile>` = `node specs/krate-demo-phase17/evidence/test-profile.mjs`. `<x>` = `~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]`.

| Step | Result |
|---|---|
| 1. The cases can fail | the three cases are red by assertion in both plugins; the planted lines are gone |
| 2. Real host, no editor | 6 of 6 tests passed |
| 3. Warnings in the clean log | 0; all 37 changed `.cpp` files were compiled in it |
| 4. clang-tidy | first run: 1 finding, fixed; now 0 findings in 9 + 9 + 9 + 11 files |
| 5. Gate, allocation cases, lints, `.uidesc` | green; 2 of 2; 0 hits; no `.uidesc` file |

## 1. The cases can fail

One build of `profundum_tests` and `seraphis_tests` with three planted defects:

| File in `plugins/shared/src/presentation/helper/` | Planted defect |
|---|---|
| `presentation_highlight_styles.cpp` | `kGlowHaloWidth = 9.0` in place of `12.0` |
| `presentation_overlays.cpp`, `PresentationShadeView::draw` | `context->setClipRect(piece)` in place of `drawClipped`, so the clip that `draw()` gets is replaced and not narrowed |
| `presentation_overlays.cpp`, `PresentationHighlightView::draw` | the fill of `measure_light` ends 1 unit before the element's right and bottom edge |

`<profile> node tools/run-gate.js --bin build/krate-demo-probes/bin/Release --share 4 --filter '[highlight-look]<x>' profundum_tests seraphis_tests`

```
profundum_tests: cases=5 assertions=35392 failed_cases=3
seraphis_tests: cases=5 assertions=9887 failed_cases=3
GATE RED 107 problem line(s) above | profundum_tests cases=5 assertions=35392 | seraphis_tests cases=5 assertions=9887 wall=5.2s
```

All 107 lines are failed `CHECK`s; no crash and no hang. One line of each case, all from `tests/test_helpers/presentation_highlight_look_probe.h`:

| Case | Failed checks | Line, shortened |
|---|---|---|
| `Profundum_HighlightLook` | 3 | `:466 ... <= kPlaceTolerance` is false: `glow on the_mass.core_depth reach := { 9, 9, 9, 9 } expected := 12.0` |
| `Profundum_HighlightMeasureStyles` | 35 | `:624 CHECK( static_cast<double>(filled) >= kFilledShare * all )` with `1521.0 >= 1568.0`, `the_mass.core_depth at zoom 100 %, content scale 1` |
| `Profundum_HighlightLookPartialRedraw` | 12 | `:863 CHECK( detail::LookPart::changedPixels(...) == 0U )` with `573800 == 0`, `spotlight on the_mass.core_depth at zoom 100 % a part beside the element` |
| `Seraphis_HighlightLook` | 3 | `:466 ... <= kPlaceTolerance` is false: `glow on macros.macro_dream reach := { 9, 9, 9, 9 } expected := 12.0` |
| `Seraphis_HighlightMeasureStyles` | 42 | `:624 CHECK( static_cast<double>(filled) >= kFilledShare * all )` with `3332.0 >= 3528.0`, `header.global_polyphony at zoom 200 %, content scale 1` |
| `Seraphis_HighlightLookPartialRedraw` | 12 | `:863 CHECK( detail::LookPart::changedPixels(...) == 0U )` with `686972 == 0`, `spotlight on macros.macro_dream at zoom 100 % a part beside the element` |

`_HighlightLookSeveral` and `_HighlightLookCleanEnd` stayed green in both plugins: these defects do not touch what they judge.

**Reverted.** Both files were put back from copies made before planting (equal SHA-256). `git diff` was then byte for byte the `git diff` from before planting, and none of the planted lines is in it (0 matches).

## 2. Real host, no editor

`KRATE_DEMO_PRESENTATION_EDITOR` was not set. In `apps/krate-demo`, with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_FIXTURE_VST3` on the build tree's host and fixture plugin (the binaries of step 3):
`npm run test:host -- tests/host-real/metadata-fixture.test.ts`

```
 Test Files  1 passed (1)
      Tests  6 passed (6)
```

This ran before the header fix of step 4. The fixture plugin and the host do not use that header.

## 3. The log of SC-036

The nine object folders that plan 8.4 names were removed by their full names. Then, detached:
`cmake --build build/krate-demo-probes --config Release --target krate_demo_host KrateDemoFixture shared_tests profundum_tests seraphis_tests krate_demo_fixture_tests krate_demo_host_tests -- -m:2 /nr:false` (exit 0, about 5 min), and `node tools/check-build-warnings.js <log>`:

```
check-build-warnings: OK (no warnings in F:/tmp/krate-demo-phase23/t070/clean-build.log)
```

**Changed `.cpp` files in the log:** 37 changed since `<base>`, 0 not named. 20 have a line of their own. The other 17, test files of the three plugin test programs, are compiled inside unity files (`KRATE_TEST_UNITY` is ON in this tree), so the log names `unity_<n>_cxx.cxx`; the unity files that include them were read to match them.

After the header fix of step 4 the same seven targets were built again, incrementally. That compiled the files that include the header, also with 0 warnings:

```
check-build-warnings: OK (no warnings in F:/tmp/krate-demo-phase23/t070/fix-build.log)
```

## 4. clang-tidy

`build/windows-ninja` did not know seven new `.cpp` files. It was reconfigured (`cmake -S . -B build/windows-ninja`, exit 0); the option is still ON, both installs OFF, and every changed `.cpp` file is in `compile_commands.json`.
`./tools/run-clang-tidy.ps1 -Target <target> -Base <base> -BuildDir build/windows-ninja -Jobs 4`, one target after the other.

**First run: one finding,** reported by `shared`, `profundum` and `seraphis`. The script exits 0 with warnings, so its summary was read, not its exit code.

```
plugins\shared\src\presentation/helper/presentation_editor.h:79:12: warning: constructor does not initialize these fields: row, view [cppcoreguidelines-pro-type-member-init]
```

**Fix:** `PresentationEditor::Highlight` gives `row` the default `0` and `view` the default `nullptr`. Its only construction sets all three members, so nothing changes at run time.

**Now:**

| Target | Files analyzed | Errors | Warnings | Run |
|---|---|---|---|---|
| `shared` | 9 | 0 | 0 | after the fix |
| `profundum` | 9 | 0 | 0 | after the fix |
| `seraphis` | 9 | 0 | 0 | after the fix |
| `krate-demo` | 11 | 0 | 0 | first run; none of its files includes the fixed header |

## 5. Gate, allocation cases, lints

The filter of plan 8.4, with `--base <base>` because part of this phase is committed already and the default compares with `HEAD`:
`<profile> node tools/run-gate.js --bin build/krate-demo-probes/bin/Release --share 4 --base <base> --filter '[presentation]<x>,[krate-demo][fixture]<x>,[krate-demo][host]<x>' shared_tests profundum_tests seraphis_tests krate_demo_fixture_tests krate_demo_host_tests`

```
GATE GREEN shared_tests cases=23 assertions=15369 | profundum_tests cases=56 assertions=7023035 | seraphis_tests cases=60 assertions=4140842 | krate_demo_fixture_tests cases=58 assertions=75036 | krate_demo_host_tests cases=110 assertions=29805 wall=77.7s
```

After the header fix, the three programs that it reaches, with `'[presentation]<x>'`:

```
GATE GREEN shared_tests cases=23 assertions=15369 | profundum_tests cases=56 assertions=6955898 | seraphis_tests cases=60 assertions=5749181 wall=62.7s
```

The other checks ran once, before the header fix, which touches no code that `process()` reaches:

| Command | Last line |
|---|---|
| `<profile> profundum_tests.exe "Profundum_ProcessAllocatesNothing"` | `All tests passed (183 assertions in 1 test case)` |
| `<profile> seraphis_tests.exe "Seraphis_ProcessAllocatesNothing"` | `All tests passed (164 assertions in 1 test case)` |
| `node tools/lint-audio-thread-allocations.js` | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` |
| `node tools/lint-presentation-api-guard.js` | `lint-presentation-api-guard: OK - 923 files, no KRATE_PRESENTATION_API outside controller or editor code` |
| `git diff --name-only <base>`, lines that end in `.uidesc` | none |
