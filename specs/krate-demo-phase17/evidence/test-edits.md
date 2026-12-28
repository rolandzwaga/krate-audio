# Krate Demo Phase 17: changed test files (FR-015)

One line per changed test file: what changed, and why no assertion lost meaning. The base is the phase base,
`766d9eddb97e0118595ad98303daa044806a3430`. Read from `git diff 766d9eddb -- plugins/<plugin>/tests`.

This file records what the edits are. That the cases pass is the gate's result, not this file's.

## Seraphis (T062, T063)

15 files changed. No case is gone: the 53 `Seraphis_Presentation*` cases of the base are all there under their names, and
`Seraphis_PresentationTable` is new. `plugins/seraphis/tests/data/` and `plugins/seraphis/tests/CMakeLists.txt` have no diff.

Below, "names" means only this: the includes point at `presentation/helper/`, and a moved type is written `Presentation::X` instead of
`::Seraphis::X` or `::Seraphis::UI::X`. The files are in `plugins/seraphis/tests/unit/presentation/` unless a path is given.

| File | What changed | Why no assertion lost meaning |
|---|---|---|
| `../controller/custom_view_test.cpp` | Arm 3 of the view roster has the rule of FR-017: no view class, only `EditorAdapter` as a base, each header whole inside the guard. It reads `src/controller/` as well as `src/ui/`. The seeded negatives follow. The floor of headers found goes from 4 to 3 | The change FR-017 orders. The product part (arms 1 and 2) is the same. "Exactly the highlight and the tooltip view" is now asserted by `Shared_PresentationHelperViewRoster` (`plugins/shared/tests/test_presentation_helper.cpp`). The plugin has 3 such headers now, so the floor is all of them |
| `presentation_highlight_test.cpp` | Names. `onPage` asks `drawerPageOf(element) >= 0` instead of comparing `place` | The same set of elements: those on one of the seven pages |
| `presentation_menus_test.cpp` | Names. The tag is read from `menu.key.controlTag` | The same number from the oracle's own table |
| `presentation_oracle.h` | Key words: `place`, `kind`, `tag` and `viewType` become one `Presentation::ViewKey`. The helpers `isOutsideDrawer`, `drawerPageOf` and `hasParameterTag` read it | All 128 rows keep identifier, type, parent, tag, segment and tooltip flag, and the `static_assert` counts are the same. The rows stay written by hand and do not come from the plugin's table |
| `presentation_oracle.cpp` | Names and key words. The walk records "inside the drawer" and the page instead of a `ViewPlace`. The four class tests are the oracle's own `dynamic_cast` functions (PD8) | A view matches an element under the same conditions as before: place, and tag or class. No expected value changed |
| `presentation_panel_test.cpp` | Names. `holdDrawer` is `holdPanels`. `drawerMenus` asks `!isOutsideDrawer(element)` | The same seam under its new name, and the same set of menus |
| `presentation_popup_test.cpp` | Names. The wrong revision is `presentationTable().schemaRevision + 1` instead of the deleted constant plus 1 | The same value, 2. The expected error is the same |
| `presentation_schema_test.cpp` | Names, the new case `Seraphis_PresentationTable`, and the bindings asked through the helper's interface. See "The assertions whose text changed" | See there |
| `presentation_session.cpp` | Names, in two places | No assertion is touched |
| `presentation_state_test.cpp` | Names. The page of an element comes from `drawerPageOf` | The same page number, -1 for an element on no page. The expected states and events are not touched |
| `presentation_test_access.h` | The struct is `Krate::Plugins::Presentation::PresentationTestAccess`. New function `unboundRows` | It holds no assertion. The functions the cases call keep their names |
| `presentation_test_access.cpp` | The same. `rebind` calls `rebindRows` | The `REQUIRE`s for a provider and a served editor are kept, and `unboundRows` has one too |
| `presentation_threads_test.cpp` | Names. `clear` is `clearProbe`. A parameter's views are chosen with `hasParameterTag` | The probe's counters and every expected count are the same. A session tag was left out before and still is |
| `presentation_tooltip_test.cpp` | Names and key words. The theme comes from `makeEditorLook(..., presentationTable().look).menu` instead of `makeMenuTheme` | The same colours and font are compared with the same expected values. The sweep still ends in `REQUIRE(shown == kNumTooltips)` |
| `presentation_two_editors_test.cpp` | Names, in two places | The two assertions compare the same pointer |

Not changed: `presentation_conformance_checks.{h,cpp}`, `presentation_errors_test.cpp`, `presentation_lifecycle_test.cpp`,
`presentation_tabs_test.cpp`, `presentation_session.h`, `presentation_test_window.{h,cpp}`.

### The assertions whose text changed

T062 stops on an assertion that has to change. In `presentation_schema_test.cpp` some assertions had to be written differently, because
the functions they called are deleted or private now. The expected side of each is the same. They are listed so that a reviewer can judge them.
All but the last two rows are in `Seraphis_PresentationSchemaMatchesEditor`.

| Before | Now | What it still proves |
|---|---|---|
| `bound->insideDrawer == (place != Surface)` | `movesWithDrawer(i) == !isOutsideDrawer(...)` | **The one that is measured in another way.** The flag no longer exists. The case now asks `shownPart` with the drawer open and checks that the part lies at or below the open drawer's top edge. The flag was a copy of the row's key; this is what the bindings do with it |
| `bound != nullptr`, `bound->view` | `isBound(i)`, `viewOfRow(i)` | The same: bound, and to the view the oracle finds |
| `segments.push_back(bound->segment)` | `segments.push_back(row.segment)` | The same number: `bind` copied it from the row at the base. The segment's place is checked against the live strip, as before |
| `findPresentationElement(id)`, `rowOfElement(i)` | `model.elementNamed(id)`, `model.rowOfElement(i)` | The same indexes, from the helper's `ElementModel` |
| `tooltipRows().size() == kTooltipCount` | The case collects the rows with `hasTooltip`; `model.elementCount() == kRowCount + kTooltipCount` is added | The same count. `CHECK(table[row].hasTooltip)` is true by construction, and it was at the base, where the plugin built its list with the same filter. The live check is `row.hasTooltip != tooltipOf(view).empty()`, which is kept |
| Seeded tables bound with `PresentationBindings::bind(frame, rows)` | `bindRows(frame, model, rows, nullptr)` | The same three seeded faults (a row missing, a wrong place, a wrong tag) with the same expected results |
| `schema.schemaRevision == kPresentationSchemaRevision` (`Seraphis_PresentationSchemaRevision`) | `== presentationTable().schemaRevision` | As before, both sides come from one declaration of the plugin. The literal 1 is pinned by `Seraphis_PresentationSchemaChanged` and by the committed listing `presentation-schema.r1.txt` |
| `viewsWithoutTheirRow` reads `bindings.find(i)->view` | It reads `bindings.viewOfRow(i)` | The same count of rows per live view |

### Checks of T063

Run on 2026-12-26 on the working tree over `4ee029324`.

- `node tools/lint-odr.js`: exit 0, `lint-odr: OK — 1242 definitions scanned, no cross-file name collisions.`
- `node specs/krate-demo-phase17/evidence/line-count.mjs --base 766d9eddb97e0118595ad98303daa044806a3430`:
  - **Seraphis: no line of machinery, and no problem among the declarations.**
  - **Seraphis' rest is 302 lines; the target is at most 917.** Declarations 841, total 1,143. At the base: 846, 3,984 and 4,830.

    | File behind the rest | Lines |
    |---|---|
    | `src/ui/presentation_adapter.cpp` | 135 |
    | `src/ui/presentation_adapter.h` | 73 |
    | `src/controller/presentation_schema.cpp` (behind the table) | 44 |
    | `src/controller/presentation_schema.h` | 31 |
    | `src/controller/controller.cpp` (added inside the guard) | 12 |
    | `src/controller/controller.h` (added inside the guard) | 7 |

  - The script as a whole ends with **exit 1**: `LINE COUNT FAILED: 0 problem(s) among the declarations, 72 line(s) of machinery`. All 72
    lines are in `plugins/profundum/src/`, whose own copy goes in G8 (T070, T071). For the same reason the total of 10,389 is above 9,441 now.
- `git grep` for the names of the deleted classes in namespace `Seraphis`: **none.**
  - `Seraphis::<name>` and `Seraphis::UI::<name>`: no hit in the repository's `.h`, `.cpp`, `.mm`, `.cmake` and `.txt` files, untracked ones included.
  - Declarations of these names under `plugins/seraphis/`: four, none in namespace `Seraphis`. `controller.h:57-58` forward-declares
    `PresentationService` and `PresentationTestAccess` in `Krate::Plugins::Presentation`; `presentation_test_access.h:31` defines the latter there.
    `BoundView` in `tests/unit/parameter_surface_test.cpp:463` is that file's own type in an unnamed namespace, and the phase did not touch it.

## Profundum (T021, T072)

14 existing files changed and one is new. No case is gone: the 50 `Profundum_Presentation*` cases of the base are all there under their
names. New are `Profundum_PresentationTable` (T072), `Profundum_PresentationTwoEditors` and `Profundum_PresentationQueuedAfterClose` (T021).
`plugins/profundum/tests/data/` has no diff.

"Names" means the same as above, with `::Profundum::` for `::Seraphis::`. The files are in `plugins/profundum/tests/unit/presentation/`
unless a path is given.

| File | What changed | Why no assertion lost meaning |
|---|---|---|
| `../../CMakeLists.txt` | One line: `presentation_two_editors_test.cpp` (T021) | T072 changed nothing here; the new table case is in a file that was already listed |
| `presentation_highlight_test.cpp` | Names | The same view class under its new name |
| `presentation_menus_test.cpp` | Names. The tag is read from `menu.key.controlTag`, the enclosing label from `menu.key.inside.label` | The same number and the same text from the oracle's own list |
| `presentation_oracle.h` | Key words: `anchor`, `kind`, `tag`, `name` and `viewClass` become one `Presentation::ViewKey` | All 13 menus, 18 regions and 14 sections keep identifier, label, parent, enclosing label, tag or name, and class. The lists stay written by hand and do not come from the plugin's table |
| `presentation_oracle.cpp` | Names and key words. The six class tests are the oracle's own functions (PD8), with the same `dynamic_cast`s as before | A view matches an element under the same conditions: enclosing label, class, and tag, custom-view name or label. A custom view named without a class has `nullptr` where the old test returned `true`. No expected value changed |
| `presentation_popup_test.cpp` | The wrong revision is `presentationTable().schemaRevision + 1` instead of the deleted constant plus 1 | The same value, 2. The expected error is the same |
| `presentation_schema_test.cpp` | Names, the new case `Profundum_PresentationTable`, and the bindings asked through the helper's interface. See the next table | See there |
| `presentation_session.h`, `presentation_session.cpp` | T021: a second editor on the same controller, an event observer, `takeEventDocuments`. T072: names, in three places | The first editor is the default everywhere, so the older cases open, close and zoom what they did before. `drain` now requires that one of the two editors is open |
| `presentation_state_test.cpp` | Names, in one place | The same seam |
| `presentation_test_access.h` | The struct is `Krate::Plugins::Presentation::PresentationTestAccess`. New function `unboundRows` | It holds no assertion. The functions the cases call keep their names |
| `presentation_test_access.cpp` | The same. `rebind` calls `rebindRows` | The `REQUIRE`s for a provider and an open editor are kept, and `unboundRows` has one too |
| `presentation_threads_test.cpp` | Names. `clear` is `clearProbe` | The probe's counters and every expected count are the same |
| `presentation_tooltip_test.cpp` | Names. The theme comes from `makeEditorLook(..., presentationTable().look).menu` instead of `makeMenuTheme` | The same seven colours and the font are compared with the same expected values |
| `presentation_two_editors_test.cpp` | New (T021) | It names no moved type; T072 did not touch it |

Not changed: `presentation_conformance_checks.{h,cpp}`, `presentation_errors_test.cpp`, `presentation_lifecycle_test.cpp`,
`presentation_tabs_test.cpp`, `presentation_test_window.{h,cpp}`. They name no moved type.

### The assertions whose text changed

As for Seraphis: the functions these assertions called are deleted. The expected side of each is the same. All are in
`presentation_schema_test.cpp`, and all but the first and the last row are in `Profundum_PresentationSchemaMatchesEditor`.

| Before | Now | What it still proves |
|---|---|---|
| `schema.elements.size() == kNumPresentationElements` (`schemaOf`), `table.size() == kNumPresentationRows` | `== kElementCount` (275), `== kRowCount` (147), written in the test | The same numbers. They no longer come from the plugin |
| `findPresentationElement(id)` | `model.elementNamed(id)` | The same indexes, from the helper's `ElementModel` |
| `bound != nullptr`, `bound->view` | `isBound(i)`, `viewOfRow(i)` | The same: bound, and to the view the oracle finds |
| `bound->designRect` of the two unions | `bindings.liveRect(i)` | The same rectangle against the oracle's, margin 0.01. It was stored at the binding and is read from the live views now |
| Seeded tables bound with `PresentationBindings::bind(frame, rows)` | `bindRows(frame, model, rows, nullptr)` | The same two seeded faults (a wrong tag, a row missing) with the same expected results |
| `viewsWithoutExactlyOneRow` reads `bindings.find(i)->view` | It reads `bindings.viewOfRow(i)` | The same count of rows per live view |
| `schema.schemaRevision == kPresentationSchemaRevision` (`Profundum_PresentationSchemaRevision`) | `== presentationTable().schemaRevision` | As before, both sides come from one declaration of the plugin. The committed listing `presentation-schema.r1.txt` pins the number |

## Both plugins: the oracles' walk (T092)

These edits come on top of the two sections above, which describe the tree before them.

| File (per plugin) | What changed | Why no assertion lost meaning |
|---|---|---|
| `presentation_oracle.h` | New declaration `walkLiveEditor(VSTGUI::CFrame&)` and the include of the frame walker | Only added. No row and no other function is touched |
| `presentation_oracle.cpp` | `walkLiveEditor` turns the oracle's own rows into the walker's list and calls `walkFrame`. The views that are no element have a reason: the version label, the update banner, Profundum's Held at A label, and what lies in the frame above the template (overlays, preset browser, the list of an open menu). Session tags are taken out of the walked parameters | Only added. It reads the live views through the same matching as `readViews` |
| `presentation_conformance_test.cpp` | New: a placeholder without a case, filled by T121 (Profundum) and T120 (Seraphis) | It holds no assertion |
| `../../CMakeLists.txt` | One line for the new file, inside the `KRATE_PRESENTATION_API` list | No file left the list |

## Profundum: the single calls (T130)

This comes on top of the sections above. Six calls of a single check are gone (FR-022), and with them
`presentation_conformance_checks.{h,cpp}` and their two lines in `plugins/profundum/tests/CMakeLists.txt`. The complete function in
`Profundum_PresentationConformance` makes these checks now. No case is gone. The line numbers are those of the phase base.

| Call that went | Case | Group | Checks that hold it now |
|---|---|---|---|
| `checkErrors`, `presentation_errors_test.cpp:420` | `Profundum_PresentationErrors` | interface | `errors.code` (each code, and the ninth highlight), `errors.lowest_step` (the precedence pairs), `errors.guard_values` (expected and actual revision), `errors.state_unchanged` |
| `checkBounds`, `presentation_errors_test.cpp:444` | `Profundum_PresentationBounds` | interface | `bounds.limit` (each bound, both sides), `bounds.unknown_operation`, `bounds.forbidden_text`; the three malformed arguments are `errors.code` |
| `checkDiscovery`, `presentation_schema_test.cpp:560` | `Profundum_PresentationDiscovery` | interface | `discovery.version`, `schema.valid` (both validators, the six operations that need no editor, the schema against the capabilities), `schema.equal` (with and without an editor) |
| `checkStateEqualsViews`, `presentation_state_test.cpp:593` | `Profundum_PresentationStateAndEvents` | behaviour | `state.equals_views`, `state.complete`; on every element instead of one for each type |
| `checkEventRules`, `presentation_state_test.cpp:595` | `Profundum_PresentationStateAndEvents` | behaviour | `events.order` (sequence, operation, exactly the changes made), `events.one_terminal`, `events.no_op`, `events.failure` |
| `checkLifecycle`, `presentation_lifecycle_test.cpp:726` | `Profundum_PresentationLifecycle` | lifecycle | `lifecycle.status`, `lifecycle.no_editor`, `lifecycle.editor_closed`, `lifecycle.new_editor` |

With each call went what only served it: the hooks functions, the first session of the errors case, the two sections of the state case and
the section "the conformance check" of the lifecycle case.

**Views without a row** (`presentation_schema_test.cpp:241-279`, `viewsWithoutExactlyOneRow`, in `Profundum_PresentationSchemaMatchesEditor`)
is replaced by the schema group:

| Before | Now |
|---|---|
| A view with a parameter or a tooltip has no row | `walk.view_without_entry` and `schema.view_without_element`. The walk asks for more: every view that counts, not only these two kinds. Held at A is an entry with a reason |
| A view has two rows | `ownViews.size() == 140` in the same case, which stays |
| Seeded: the table without the row of `the_mass.core_depth` leaves one view over | The seeded negative "the list has no entry for a view" in `KrateDemoFixture_ConformanceNegatives_Schema`, on the fixture plugin |

The three counts beside it stay: 109 views with a parameter, 129 with a tooltip, 1 not exposed.

### What the probe does not hold, and the case now asserts itself

Comparing the old checks with the probe showed two things that no check of the probe makes. Both were added to the case that lost the call.

| What | Where it is now |
|---|---|
| The tag numbers 9000 to 9999 in the schema, the operation records and the cancel answers. The probe searches the texts of these documents for the tags of the live views, but not for the whole range, and not outside of texts, because sequence numbers can pass through it | `Profundum_PresentationBounds` searches the schema, and the record and the cancel answer of each refused request that has an identifier. The three names that are also titles are searched for in the last two as well |
| The queries for version, capabilities, schema and lifecycle send no event | `Profundum_PresentationStateAndEvents`, at the start of its scripted sequence |

Two smaller points. The sequence number of the event of a refused request is not judged by the probe; the scripted sequence judges it, with the
same unknown element. The answer to the version request is searched for tag numbers only in its texts; `Profundum_PresentationDiscovery` compares its
result with 1.0.

| File | What changed | Why no assertion lost meaning |
|---|---|---|
| `presentation_errors_test.cpp` | Two calls, `hooksOf`, one include that nothing uses now, the two searches above | The tables above. Every other assertion is as it was |
| `presentation_schema_test.cpp` | One call, `viewsWithoutExactlyOneRow` with its two uses, one heading | The same |
| `presentation_state_test.cpp` | Two calls with their sections, `hooksFor`, the queries above | The same |
| `presentation_lifecycle_test.cpp` | One call with its section | The same |
| `presentation_conformance_checks.{h,cpp}` | Deleted | Nothing includes them |
| `../../CMakeLists.txt` | The two lines of the deleted files | No case was in them |

## Seraphis: the single calls (T131)

This comes on top of the sections above. Seven calls of a single check are gone (FR-022), and with them
`presentation_conformance_checks.{h,cpp}` and their two lines in `plugins/seraphis/tests/CMakeLists.txt`. The complete function in
`Seraphis_PresentationConformance` makes these checks now. No case is gone. The line numbers are those of the phase base.

| Call that went | Case | Group | Checks that hold it now |
|---|---|---|---|
| `checkErrors`, `presentation_errors_test.cpp:580` | `Seraphis_PresentationErrors` | interface | `errors.code` (each code, and the ninth highlight), `errors.lowest_step` (the precedence pairs), `errors.guard_values` (expected and actual revision), `errors.state_unchanged` |
| `checkBounds`, `presentation_errors_test.cpp:609` | `Seraphis_PresentationBounds` | interface | `bounds.limit` (each bound, both sides), `bounds.unknown_operation`, `bounds.forbidden_text`; the three malformed arguments are `errors.code` |
| `checkDiscovery`, `presentation_schema_test.cpp:749` | `Seraphis_PresentationDiscovery` | interface | `discovery.version`, `schema.valid` (both validators, the six operations that need no editor, the schema against the capabilities), `schema.equal` (with and without an editor) |
| `checkStateEqualsViews`, `presentation_state_test.cpp:742` | `Seraphis_PresentationStateAndEvents` | behaviour | `state.equals_views`, `state.complete`; on every element instead of one for each type |
| `checkEventRules`, `presentation_state_test.cpp:744` | `Seraphis_PresentationStateAndEvents` | behaviour | `events.order` (sequence, operation, exactly the changes made), `events.one_terminal`, `events.no_op`, `events.failure` |
| `checkLifecycle`, `presentation_lifecycle_test.cpp:863` | `Seraphis_PresentationLifecycle` | lifecycle | `lifecycle.status`, `lifecycle.no_editor`, `lifecycle.editor_closed`, `lifecycle.new_editor` (the moved drawer included) |
| `checkPanel`, `presentation_panel_test.cpp:720` | `Seraphis_PresentationPanel` | behaviour | `panels.moved` (`expanded`, and `visible` of what the panel holds), `events.order` and `events.no_op` (the request and its repetition), `events.after_views` and `state.equals_views` (what is reported while `action_completed` is being delivered) |

With each call went what only served it: the hooks functions, the first session of the errors case, the two sections of the state case, the
section "the conformance check" of the lifecycle case and the section "the common panel check" of the panel case.

**Views without a row** (`presentation_schema_test.cpp:262-285`, `viewsWithoutTheirRow`, in `Seraphis_PresentationSchemaMatchesEditor`)
is replaced by the schema group. `mayBeWithoutRow`, which only it used, went with it.

| Before | Now |
|---|---|
| A view has no row and is not free to have none: the version label, the update banner, a plain text label, a plain container | `walk.view_without_entry` and `schema.view_without_element`. The walk decides by the exact class too. The label and the banner are entries with a reason |
| A view has two rows | `ownViews.size() == 121` (`kRowCount - kTabCount`) in the same case, which stays |
| Seeded: the table without the row of `macros.macro_dream` leaves one view over | The seeded negative "the list has no entry for a view" in `KrateDemoFixture_ConformanceNegatives_Schema`, on the fixture plugin |
| Seeded: the row of `header.atmos_freeze` looks on the page, so two rows share one view and one view has none | The same seeded table in the same case: the row is bound to the view of `atmos.atmos_freeze` and not to its own. That is what `view == viewOf(session, row.id)`, which stays, compares for every row |

The five counts beside it stay: 110 views with a parameter, 7 with a session tag, 117 with a tooltip, 1 version label, 1 update banner.

### What the probe does not hold, and the case now asserts itself

The same two gaps as for Profundum. The position fields were a third one until the compliance round, see the last section.

| What | Where it is now |
|---|---|
| The position fields and the tag numbers 9000 to 9999 in the schema, the operation records, the cancel answers, the answer to a change of state and the state events | `Seraphis_PresentationBounds` searches the schema, the record and the cancel answer of each refused request that has an identifier, and one `set_presentation_state` that completes: its answer, its record and its events. The two names that are also titles are searched for in all of these but the schema |
| The queries for version, capabilities, schema and lifecycle send no event | `Seraphis_PresentationStateAndEvents`, at the start of its scripted sequence |

The two smaller points of Profundum hold here as well. The scripted sequence judges the sequence number of the event of a refused request, with
the unknown element `cloud.no_such_control`. The answers to the version request and to `clear_all_highlights` and `reset_presentation_state` that
succeed are searched by the probe: for the names, the position fields, coordinates, and the tags of the live views in their texts.

| File | What changed | Why no assertion lost meaning |
|---|---|---|
| `presentation_errors_test.cpp` | Two calls, `hooksOf`, two includes that nothing uses now, the searches above | The tables above. Every other assertion is as it was |
| `presentation_schema_test.cpp` | One call, `viewsWithoutTheirRow` with its three uses, `mayBeWithoutRow`, two includes, one heading; the seeded wrong place is compared directly | The same |
| `presentation_state_test.cpp` | Two calls with their sections, `hooksFor`, one include, the queries above | The same |
| `presentation_lifecycle_test.cpp` | One call with its section | The same |
| `presentation_panel_test.cpp` | One call with its section, `hooksFor`, one include | The same. The section "expand and collapse on each page" still moves the drawer on all seven pages and repeats each request |
| `presentation_conformance_checks.{h,cpp}` | Deleted | Nothing includes them |
| `../../CMakeLists.txt` | The two lines of the deleted files | No case was in them |

## The list of cases (T132)

`records/cases-after.txt` is the output of `--list-tests "[presentation]"` of both executables in `build/krate-demo-probes/bin/Release`, run
through `test-profile.mjs` on 2026-12-26 after T131. Compared by name with `records/cases-before.txt`:

| Executable | Before | After | Gone | New |
|---|---|---|---|---|
| `profundum_tests` | 49 | 54 | none | `Profundum_PresentationTable`, `Profundum_PresentationConformance`, `Profundum_PresentationWrongKey`; the two of FR-016: `Profundum_PresentationTwoEditors`, `Profundum_PresentationQueuedAfterClose` |
| `seraphis_tests` | 52 | 55 | none | `Seraphis_PresentationTable`, `Seraphis_PresentationConformance`, `Seraphis_PresentationWrongKey` |

**No case is gone**, so none needs a probe check in its place.

The sections above count 50 and 53 cases at the base. They include `<Plugin>_PresentationSchemaListingWrite`, which has the tags
`[.][presentation-listing]` and not `[presentation]`: it is in neither list, and it is still in both plugins' `presentation_schema_test.cpp`.

## The compliance round: FR-025, FR-032 and the time of FR-038

2026-12-26. No case and no assertion went. Red before the change: `records/red-fr025-fr032.txt`.

| File | What changed | Why no assertion lost meaning |
|---|---|---|
| `tests/test_helpers/presentation_conformance_run.h` | `DocumentSearch`: each document is also searched for a coordinate, for a field named after a position and, in its texts, for the tag of a live view. A piece between two quotes is searched once | The names and addresses are found as before: neither can lie across a quote, and with a name that holds one the whole document is searched |
| `presentation_conformance_interface.h` | The search proves itself on five coordinates, a position field, four texts with a tag, a counter and seven amounts | Only new comparisons |
| `presentation_conformance_schema.h`, `presentation_frame_walker.h` | The walk notes the kind of each view, and `schema.element_shown` compares it with the type | Only a new reason for a finding |
| `fixture_conformance_negatives_interface_test.cpp`, `..._schema_test.cpp` | Six seeded negatives and `KrateDemoFixture_FrameWalkerKinds` | Only new ones |
| `presentation_session.{h,cpp}`, `presentation_test_access.{h,cpp}`, `presentation_test_window.{h,cpp}` of both products | `tickNow()`: it dispatches the waiting messages and then runs the timer's callback | Used by the conformance hosts only. The same callback runs, and every other case still waits for the real timer (`drain()`) |
| `presentation_oracle.{h,cpp}` and `presentation_conformance_test.cpp` of both products | `shownRect` reads the live views once. Profundum's (`expectedRectIfShown`) read the state of all 275 elements before, Seraphis' (`expectedPartIfShown`) read the tree twice | The rectangle and whether it shows come from the oracle's own reading of the live views, as before |
| `presentation_errors_test.cpp` and `presentation_conformance_test.cpp` of Seraphis and Profundum | Comments on what the probe searches for | No code |
