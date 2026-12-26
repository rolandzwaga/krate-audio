# FR-057: the red run of the view roster (T020, recorded by T023)

Date: 2026-12-25. HEAD `7c92c2aeec4136b05fb9b148c6cefb29d1102e47` with T020's new files in `plugins/seraphis/src/` and
`plugins/seraphis/tests/unit/controller/custom_view_test.cpp` still the committed file (blob
`640e5aeeb0ef31f41b6a4ad99c4eb298f5fc23c7`). Tree: `build/krate-demo-probes` (presentation ON).

Command: `build/krate-demo-probes/bin/Release/seraphis_tests.exe "Seraphis_Phase11_ViewSurface_IsExactlyThreePlusSubController"`

`test cases: 1 | 0 passed | 1 failed`, `assertions: 36 | 34 passed | 2 failed`. Both failures are in the section
"arm 2 - every base in src/ui/*.h is on the enumerated allowlist", which then read all 9 headers of `src/ui/`:

```
custom_view_test.cpp(2095): FAILED:
  CHECK( viewClasses == 3u )
with expansion:
  5 == 3

custom_view_test.cpp(2085): FAILED:
  CHECK( isAllowedBase(clause.base) )
with expansion:
  false
with messages:
  src/ui header count: 9
  .../src\ui\presentation_menus.h: final : VSTGUI::OptionMenuListenerAdapter
```

- :2095 is the red the plan expects (plan section 7.3): the two overlay views make five view classes instead of three.
- :2085 is the menu listener's base, which arm 2 does not allow. Its message also shows that the parser read `final` as the
  class name, so arm 3 could not have named the two views. The parser now skips `final`.

## After the amendment

The same command in the same tree, after one capped build of `seraphis_tests` without warnings: exit code 0,
`All tests passed (44 assertions in 1 test case)`. Arm 2 reads the 5 product headers with its assertions and its allowlist
unchanged. Arm 3 reads the 4 `presentation_*` headers. Its seeded corpora are checked in the same case: a third view class,
another base, and a line after the guard, before it and in an `#else` branch each give exactly the expected problem. The OFF
tree's run belongs to `evidence/off-tree.mjs`.
