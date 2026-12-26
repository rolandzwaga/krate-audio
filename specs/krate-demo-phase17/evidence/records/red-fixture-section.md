# Krate Demo Phase 17, T080: the pinned tests say nine and 3, red (SC-033, the red half)

- **Date:** 2026-12-26. **HEAD:** `4ee02932418415f0d0b23b2e522cdafbf4225248`, with the uncommitted work of G6 to G8.
- **The fixture is unchanged:** nothing under `apps/krate-demo/fixture-plugin/src/` or `resources/` differs from HEAD. It has eight elements
  and `kFixtureSchemaRevision` 2 (`fixture_ids.h:33`).
- **Build:** `build/krate-demo-probes`, Release, `-m:2 /nr:false`, first `krate_demo_fixture_tests`, then `krate_demo_host_tests`. Both exit 0,
  no warning in either log. `npx tsc --noEmit` in `apps/krate-demo`: exit 0.
- Every changed case is red by an assertion. No crash.

## Native cases

Each case ran by name through `node specs/krate-demo-phase17/evidence/test-profile.mjs <exe> "<case>"`. Every run ended with exit code 42.

| Executable | Case | Assertions |
|---|---|---|
| `krate_demo_fixture_tests` | `KrateDemoFixture_GatedSchemaHasNineElements` | 11 passed, 1 failed |
| | `KrateDemoFixture_SchemaValidatesAgainstHelpers` | 19 passed, 2 failed |
| | `KrateDemoFixture_CompleteState` | 95 passed, 1 failed |
| | `KrateDemoFixture_SetStateAllOrNothing` | 156 passed, 1 failed |
| `krate_demo_host_tests` | `KrateDemoHost_PresentationDiscoversSchema` | 13 passed, 1 failed |

```text
KrateDemoFixture_GatedSchemaHasNineElements
fixture_schema_test.cpp(171): FAILED:
  REQUIRE( sortedIds(schema) == expected )
with expansion:
  { "about.notes_region", "about.scroll_area", "controls.gain_control",
  "controls.gain_control.tooltip", "controls.mode_popup", "controls.
  tone_panel", "main.about_tab", "main.controls_tab" }
  ==
  { "about.notes_region", "about.scroll_area", "controls.gain_control",
  "controls.gain_control.tooltip", "controls.mode_popup", "controls.
  tone_panel", "main.about_tab", "main.controls_tab", "main.header_section" }

KrateDemoFixture_SchemaValidatesAgainstHelpers
fixture_schema_test.cpp(249): FAILED:
  CHECK( schema.schemaRevision == 3 )
with expansion:
  2 == 3
fixture_schema_test.cpp(254): FAILED:
  REQUIRE( schema.elements.size() == expected.size() )
with expansion:
  8 == 9

KrateDemoFixture_CompleteState
fixture_state_test.cpp(112): FAILED:
  REQUIRE( it != elements.end() )
with expansion:
  {?} != {?}
with message:
  element main.header_section

KrateDemoFixture_SetStateAllOrNothing (the added assertion: `expanded` set on the section)
fixture_state_test.cpp(232): FAILED:
  REQUIRE( requireValue(response.error).code == badCode )
with expansion:
  1 == 2
with message:
  set_presentation_state: unknown_element: the element is not in the schema

KrateDemoHost_PresentationDiscoversSchema
presentation_test.cpp(456): FAILED:
  CHECK( ids == expected )
with expansion:
  { "about.notes_region", "about.scroll_area", "controls.gain_control",
  "controls.gain_control.tooltip", "controls.mode_popup", "controls.
  tone_panel", "main.about_tab", "main.controls_tab" }
  ==
  { "about.notes_region", "about.scroll_area", "controls.gain_control",
  "controls.gain_control.tooltip", "controls.mode_popup", "controls.
  tone_panel", "main.about_tab", "main.controls_tab", "main.header_section" }
```

The label "Header", the missing parent and the missing default are checked in `KrateDemoFixture_GatedSchemaHasNineElements` after the list
of identifiers. They were not reached in this run, because the list is a `REQUIRE`.

## Unit tests

`npx vitest run tests/unit/authoring-presentation.test.ts tests/unit/catalog-complete.test.ts tests/unit/reference-files.test.ts`, exit code 1:
`Tests  3 failed | 95 passed (98)`. They read the committed snapshot, so they stay red until T082.

```text
FAIL  tests/unit/authoring-presentation.test.ts > FR-030 the catalog of a plugin with a presentation schema > SC-012 every element of the schema is in the catalog, in its order, with its actions and defaults
AssertionError: expected [ { …(5) }, { …(5) }, { …(5) }, …(5) ] to have a length of 9 but got 8
 ❯ tests/unit/authoring-presentation.test.ts:95:29

FAIL  tests/unit/catalog-complete.test.ts > checkCatalogComplete over a presentation schema (krate-demo-phase12 FR-032, SC-012) > no difference for the fixture plugin, whose catalog has 9 elements
AssertionError: expected [ …(8) ] to have a length of 9 but got 8
 ❯ tests/unit/catalog-complete.test.ts:211:37

FAIL  tests/unit/reference-files.test.ts > Phase 12 FR-059, FR-067 the snapshots with a presentation schema > the fixture snapshot stores the schema, and its two pages are the two tabs
AssertionError: expected 2 to be 3 // Object.is equality
 ❯ tests/unit/reference-files.test.ts:287:48
```

## The host command (plan 7.1)

`npm run test:host -- tests/host-real/metadata-fixture.test.ts` with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_FIXTURE_VST3` of the build tree,
exit code 1: `Tests  1 failed | 4 passed (5)`.

```text
FAIL  tests/host-real/metadata-fixture.test.ts > metadata generator on the real fixture (FR-071) > stores the plugin's two presentation answers, and neither session opens an editor (Phase 12 SC-009)
AssertionError: expected 2 to be 3 // Object.is equality
 ❯ tests/host-real/metadata-fixture.test.ts:240:35
```

## For T081: a file that is in no task's list

`requireStateEqualsViews` (`apps/krate-demo/fixture-plugin/tests/fixture_test_support.cpp:706`) knows the fixture's elements by name and ends
with `FAIL("get_presentation_state names an element the fixture does not have")` (:744). Once the section exists, every case that calls it
goes red there, `KrateDemoFixture_SetStateAllOrNothing` included. It needs a branch for `main.header_section`: top level, so visible
whenever the editor exists. Neither FR-056 nor the file lists of T080 and T081 name this file, so T080 did not change it.
