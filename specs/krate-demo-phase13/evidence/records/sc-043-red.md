# SC-043 (2): the red run without the menu's alpha limit (T064)

Date: 2026-12-25. HEAD `75aa32ef51414d211368765c91881699f46b5a7b` with the phase's uncommitted files.
`plugins/seraphis/src/ui/presentation_menus.cpp` was blob `c96447b42a8e3499e8a7b9542b53b6a77abc8d0e`: `installTheme` passed
the editor's `panel` colour on with its own alpha, 255. Tree: `build/krate-demo-probes` (presentation ON).

Command:
`node specs/krate-demo-phase13/evidence/test-profile.mjs build/krate-demo-probes/bin/Release/seraphis_tests.exe "Seraphis_PresentationLook"`

Exit code 42. `test cases: 1 | 0 passed | 1 failed`, `assertions: 842 | 811 passed | 31 failed`.

The case covers the editor with a white area, opens the menu `header.global_polyphony` over it (16 rows, row 8 selected),
renders the frame and reads the pixels of each row.

## Failing lines

All in `plugins/seraphis/tests/unit/presentation/presentation_tooltip_test.cpp`.

The alpha field, 1 failure:

```
presentation_tooltip_test.cpp(844): FAILED:
  CHECK( static_cast<int>(installed.alpha) == 254 )
with expansion:
  255 == 254
```

The render, 30 failures: :862 and :866 for each of the 15 rows that are not selected. Row 0:

```
presentation_tooltip_test.cpp(862): FAILED:
  CHECK( isNear(background, row == selected ? accent : panel) )
with expansion:
  false
with messages:
  row := 0
  selected := 8
  static_cast<int>(background.red) := 255
  static_cast<int>(background.green) := 255
  static_cast<int>(background.blue) := 255

presentation_tooltip_test.cpp(866): FAILED:
  CHECK( countPixels(rendered, cell, isForeign) == 0 )
with expansion:
  12925 (0x327d) == 0
with messages:
  row := 0
  selected := 8
  static_cast<int>(background.red) := 255
  static_cast<int>(background.green) := 255
  static_cast<int>(background.blue) := 255
```

The background pixel read on every one of the 15 rows is 255, 255, 255: the white area, where `panel` (`#202038`: 32, 32, 56)
should be. Pixels per row that are neither `panel`, `text` nor a mix of the two (:866, expected 0):

| Row | Pixels | Row | Pixels | Row | Pixels |
|---|---|---|---|---|---|
| 0 | 12925 | 5 | 12765 | 11 | 12666 |
| 1 | 12795 | 6 | 12864 | 12 | 12683 |
| 2 | 12819 | 7 | 12758 | 13 | 12710 |
| 3 | 12818 | 9 | 12663 | 14 | 12655 |
| 4 | 12787 | 10 | 12762 | 15 | 12635 |

So the bright area shows through the menu, and the render fails as well as the alpha field: plan section 0, fault 2 is
confirmed for Seraphis. Not red in this run: the selected row 8, which paints its own background, the colour fields and the
font of the theme, and the tooltip.

## After the limit

`installTheme` limits the background's alpha to 254 (blob `aaf133c30c09fed57b7a2a638258d0ef193bc7d3`), because
`CViewContainer::drawBackgroundRect` leaves out the opaque background of a transparent container
(`extern/vst3sdk/vstgui4/vstgui/lib/cviewcontainer.cpp:784`). After one capped build of `seraphis_tests` without warnings, the
same command gives exit code 0 and `All tests passed (837 assertions in 1 test case)`. The number of assertions differs by a
few from run to run (837 and 838 were seen when green), so it is no measure of the case.
