# Feature Specification: Krate Demo Phase 13: Panel Coverage on a Second Krate Plugin (Seraphis)

**Spec slug:** `krate-demo-phase13`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 13 (lines 1500-1524). Decisions log R-OPT (:26-34, the optional
Windows-only build), Q11 (:85-86, Seraphis is the plugin with the expandable panel), D7 (:388, popups, tooltips and
highlights in the plugin frame), S1 (no AI inside). Reuse Inventory: the Seraphis drawer (:511). Dependency Graph:
Phase 13 needs 11 and 12.
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §8 (:494-517); addendum §14.1 to §14.6
(:1857-1921), §15 Phase C (:1948-1961), §16 (:1984-1999).
**Contract implemented:** `specs/krate-demo/contracts/presentation-api.md`, version 1.0, frozen in Phase 3. This phase
implements it a second time and does not change it. Below, "contract" means that file.
**Depends on:**
- Phase 11: the reference implementation in Profundum, whose behaviour rules this spec takes over
  (`specs/krate-demo-phase11/spec.md`). "P11 FR-nnn" below means a requirement of that file. Where it is cited, it
  applies to Seraphis word for word, with the Seraphis names and numbers given here.
- Phase 12: the host session, the presentation adapter and the rules for panels
  (`specs/krate-demo-phase12/spec.md`, :178-184, FR-026 :330-341 and FR-068 :342-350).

**External tools and libraries:** the roadmap names none for this phase, so no version was looked up.
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
The application contains no AI.
**Date:** 2026-12-25. Verified against `feat/krate-demo` at `17e9a0e72`.

---

## Overview

Phase 13 makes Seraphis the second product plugin that implements the Presentation API, and the first one with a
panel. A host that loads the presentation build of Seraphis can open and close its pull-up drawer by name, choose a
drawer page, open a menu, show a tooltip or highlight a control, and read back what the editor really shows.

**What exists afterwards**
- With `KRATE_PRESENTATION_API` ON, Seraphis' edit controller answers `IPresentationTransport` with the eleven
  operations of contract v1.
- The schema names 245 elements: 1 panel, 7 tabs, 96 controls, 15 popups, 9 regions and 117 tooltips.
- `expand` and `collapse` move the real drawer. They report `completed` only after the drawer has reached its rectangle.
- `seraphis_tests` holds the same test groups as Phase 11, plus the panel cases.
- A recorded run shows the real demo host doing this on the Seraphis bundle.

**What does not change**
- With the option OFF, which is every published build, Seraphis is the plugin it is today and holds no presentation
  code.
- With the option ON it has the same parameters, state bytes, presets and sound.
- These editor behaviours differ in the ON build only: option menus are drawn inside the frame, and so is the SDK's
  right-click menu, because the menu theme applies to the whole frame (P11 DS5 and its plan PD16). Profundum's third
  difference does not occur here: every new Seraphis editor already opens with the drawer collapsed on the Cloud page
  (`controller.cpp:389-391`, `drawer_container.h:61`). With two editors open on one controller there is one more: opening
  the second closes the menus and the preset browser of the first (FR-051). And a user's edit of a control reaches the host once (FR-031), because `Controller::performEdit` drops the echo of VSTGUI's `ParameterChangeListener` (`vst3editor.cpp:226-233`, `:350`); the published build sends the same `performEdit` twice.

## Scope

In scope:
1. The Seraphis provider: schema, capabilities, lifecycle status, state, the mutating operations, cancellation,
   operation records and events.
2. The panel: `expand` and `collapse` on the drawer.
3. The highlight renderer, the in-frame tooltip and the in-frame option menus, inside an editor whose layout moves.
4. The transport on Seraphis' controller and the CMake wiring that links it only when the option is ON.
5. The Phase 11 test groups in `seraphis_tests`, and the proof from the demo host.
6. The proofs that the OFF build holds nothing of it and that ON and OFF sound alike.
7. The follow-ups in existing files that this makes necessary (FR-054 to FR-062).
8. One change to the recording engine, and the re-run of the lanes of earlier phases that record with the real host
   (FR-063, FR-065).

Non-goals:
- `plugins/seraphis/demo/metadata.json`, a catalog snapshot, an authoring pack, a demo file or a demonstration video for
  Seraphis (roadmap :1522; Phase 18). This spec does fix the semantic parameter IDs that Phase 18 will use (DS4).
- `scroll_to`: Seraphis has no scroll container. It stays open on a product plugin until Phase 19 or 20 and is proven on
  the fixture plugin until then (roadmap :1517-1519).
- A shared provider, `tests/test_helpers/presentation_conformance_probe.h`, `tools/lint-plugin-presentation.js` or an
  implementer's guide (Phase 17), and any move of Profundum code.
- Any change to the host, the host protocol, the orchestrator, the validator, the catalog or the demo file. A gap found
  there is reported, not fixed here. The one exception is the recording engine's rule of FR-063.
- Any change to the contract header, the wire schemas, `v1.lock.json` or `FORMAT.md`.
- A repair of any of the three bugs of the published editor (the chevron, the Presets button, two open editors); they are
  written down as follow-ups (FR-060).
- Edit mode, partial edits, Blend, Tilt, the morph slot, a parameter value, the zoom, the update check or a preset load
  as a presentation action (FR-043).
- Presentation code on macOS, on Linux or in a published plugin (R-OPT).

## Decisions this spec makes (DS)

- **DS1. The element table is declared and checked against the live editor in both directions,** as in Profundum
  (P11 DS1). A schema request must also be answered without an editor, so the list cannot come from the views.
- **DS2. The drawer is one `panel` element, `drawer`, and the seven pages are `tab` elements under it.** The controls of
  a page have that page as parent. So the seven tabs form a nested group. The contract allows a schema without a
  top-level tab group; its state then carries no `selectedTab` (contract, :237-241). The host's type has it optional
  (`apps/krate-demo/src/host/presentation-types.ts:114`).
- **DS3. The drawer's handle and the tab strip have no parent.** Both can be seen while the drawer is collapsed
  (`editor.uidesc:284`, :294; the strip is 30 units high, `drawer_container.h:44`), and a demonstration wants to point at
  the handle before it opens the drawer.
  - The seven tabs do have the parent `drawer`. The plugin accepts `highlight` on a tab while the drawer is collapsed,
    because its segment of the strip shows. A demo file cannot ask for that: Phase 12's validator refuses an element
    inside a collapsed panel (Phase 12 FR-026). The author highlights `drawer.tab_switch` instead, or expands first. Both
    behaviours are intended.
- **DS4. The 107 semantic parameter IDs are fixed here** (Appendix A). `relatedParameters` needs them, and Phase 18, which
  writes the sidecar, comes later. Phase 18 adopts them word for word, and the roadmap says so from this phase on
  (FR-061). Phase 12's metadata generator refuses a catalog whose `relatedParameters` do not match (Phase 12 FR-019), so
  a difference cannot pass unseen. This brings a hand-written decision of Phase 18 forward (ruling Q4, D8). The list and
  the seven page IDs `page.cloud` to `page.life_env` are approved as written ("Clarifications", Q4).
- **DS5. Element identifiers follow the Phase 11 rule:** `<area>.<parameter ID with "." written as "_">`. The areas are the
  names of the manual (`plugins/seraphis/MANUAL.md`, :50 on): `header`, `macros`, `cloud_view`, `drawer`, `cloud`,
  `morph`, `body`, `atmos`, `aether`, `fx`, `life_env`. One view belongs to no named area, the update button; its area is
  `editor`. An element identifier never equals a parameter ID, because catalog identifiers are unique across kinds
  (`specs/krate-demo-phase6/spec.md`, DS1).
- **DS6. The panel offers `expand`, `collapse`, `highlight` and `clear_highlight`.** The contract's synonyms `open` and
  `close` for a panel (:211-214) are not declared, as in the fixture
  (`apps/krate-demo/fixture-plugin/src/fixture_provider.cpp:94`). They answer
  `unsupported_action`.
- **DS7. `select` on a drawer tab does not open the drawer.** Today a user's click on a tab does both
  (`Controller::setDrawerTab`, `controller.cpp:493-502`). The presentation action changes only the page.
  - **This departs from a roadmap line.** Phase 11's component says: "Page and tab selection runs the editor's own
    selection path (the code a user's click reaches)" (roadmap :1370). Here `select` runs the first half of that path,
    `DrawerContainer::setActiveTab`, and leaves out `setOpen(true)`.
  - What forces it: the contract restores a state by a sequence "ending with the captured selections"
    (`presentation-api.md:613-618`), and `state_restoration` promises that `selected` and `expanded` then equal the
    captured values (:622-625). With a `select` that expands, a collapsed drawer on any page but the default could never
    be restored. Such a `select` would also report a change that no one asked for.
  - The user's click is untouched. It is reported as a change of both values, without an `operationId`.
  - It is decided ("Clarifications", Q5). `compliance.md` lists it as a deviation (FR-055), and roadmap :1370 gets a
    note (FR-062).
- **DS8. Rectangles are read from the live views each time they are used.** Profundum could compute them once.
  Everything inside the drawer moves by 250 units when it opens (`kCollapsedRect` y 670, `kOpenRect` y 420,
  `drawer_container.h:61-62`).
- **DS9. "Shown" is stricter than the contract's `visible`.** The contract derives `visible` from parents and tab
  selection only, and Phase 12 relies on that: a collapsed panel hides no element in the reported state. But a control
  on the page of a collapsed drawer cannot be seen, and an open drawer covers what lies beneath it.
  - The plugin computes the **shown part** of an element: its rectangle cut to the drawer's rectangle when it is inside
    the drawer, or cut to the area above the drawer when it is not.
  - `visible` and `available` keep the contract's meaning. An action that needs something to be seen fails with
    `action_execution_failed` and the reason `element_not_shown` when the shown part is empty (FR-037). It never reports
    a highlight that nobody can see.
- **DS10. Collapsing closes a popup and a tooltip of the drawer, and ends no highlight.** A menu or tooltip would be left
  hanging over the constellation. A highlight is kept, because Phase 12's FR-068 and the format specification say that
  collapsing a panel ends no highlight (`apps/krate-demo/authoring/FORMAT.md:651`); it is drawn again when its element
  shows again.
  - **The collapse case is closed in the recording engine.** Removing a highlight that is not drawn is a reported change
    on an element that the contract calls `visible`, and no pixel moves. Phase 12 FR-046 (:479-486) then expects the
    picture to change, and the recording check fails the take with `ui_not_updating`
    (`apps/krate-demo/src/capture/verify.ts:708-715`). For a highlight inside a collapsed panel (highlight a control in the
    drawer, collapse, then clear all highlights or reset) the engine no longer expects that (FR-063).
  - **Known limit.** The six controls under the open drawer are not inside a collapsed panel, and the engine cannot know
    what the drawer covers. So a file that validates can still fail its take: highlight Gravity, expand, then clear
    Gravity's highlight. The drawer's description warns the author (FR-017), SC-013 pins the events, and FR-055 and
    FR-060 record the limit and the follow-up.
- **DS11. The two overlay views are an amendment of Seraphis' closed view roster.** `plugins/seraphis/CLAUDE.md` says that a
  fourth view class is "a spec amendment, not a refactor", and `Seraphis_Phase11_ViewSurface_IsExactlyThreePlusSubController`
  (`custom_view_test.cpp:1998`) enforces it. This is that amendment (FR-057). The classes are declared in a header that
  the scan reads. Hiding them in a `.cpp` file, which the scan does not read, is not allowed.
- **DS12. One editor is served at a time, through the provider's own bindings.** A Seraphis controller counts two open
  editors correctly (`Seraphis_MultiEditor_RefcountGatesCorrectly`, `custom_view_test.cpp:1226`, which opens no view). It
  does not keep their views apart:
  - `drawer_` and `cloudView_` point at the views of the editor built last (`controller.cpp:330`, :334). The first
    editor's handle and tabs therefore move the second one's drawer.
  - `willClose` ignores which editor closes. It closes the browser and forgets `drawer_`, `cloudView_`,
    `presetBrowserView_` and `activeEditor_` (:407-428). After that the handle, the tabs, the Presets button and the EDIT
    toggle of the editor that is still open do nothing (:457-508).
  - This is what the published plugin does, and this phase does not repair it. The Presentation API serves the editor
    opened last, finds its views and its frame itself, and uses none of those four pointers for them (FR-051).
- **DS13. No code is shared with Profundum yet.** The classes are Seraphis' own, in namespace `Seraphis`. Phase 17
  compares the two real implementations and extracts what is common (roadmap :1705).
- **DS14. The remaining Phase 11 decisions apply unchanged:** one element per view (P11 DS3), generic in-frame menus only
  when a platform frame exists (P11 DS5), closing a menu through its modal session (P11 DS6), the style `demo_focus` with
  at most 8 highlights (P11 DS10), `schema_changed` through a test seam (P11 DS11), and editor cases on a real frame in a
  parent window that is never shown (P11 DS12). Phase 11 proved the menu technique and the real frame, so neither is an
  assumption any more.

## Clarifications

### Session 2026-12-25

The answers below are not specific rulings of the user. Each is the main loop's recommended option, applied under the
user's blanket approval of 2026-12-25 ("Assume I use all your recommend Answers").

- Q1. What happens to a highlight whose control the drawer hides? C: it stays in the state, undrawn, and comes back when the control shows again; this phase also changes the recording engine, so that removing a highlight inside a collapsed panel is no longer expected to change the picture (the one exception to "no orchestrator change", with a failing test first); the six controls under the open drawer stay a known limit; lanes B10, C10, B12 and C12 run again after the build. [FR-028, FR-055, FR-060, FR-063, FR-065, SC-013, SC-034, SC-041, SC-042]
- Q2. A demo file highlights a control that the open drawer covers: what happens? A: as drafted, the plugin refuses it during the run with `element_not_shown`; the warning beforehand is the element's description in the catalog; a validator rule is a follow-up for Phase 18. [FR-017, FR-037, FR-060, SC-005, SC-013, SC-040]
- Q3. Are the three bugs of the published editor fixed now? A: none is fixed in this phase; the presentation code works around them, they are listed as follow-ups in `compliance.md` and suggested to the user as a separate task. Reason: Seraphis 1.1.3 on this branch is already released (1.1.4 is on origin), so a fix needs a version and changelog decision that is the user's, and the proofs that the OFF build is unchanged stay valid. [FR-001, FR-025, FR-032, FR-051, FR-060, SC-018, SC-027, SC-034, SC-040]
- Q4. May this phase fix the 107 parameter IDs of Appendix A and the seven page IDs? A: yes, as listed; the roadmap line for Phase 18 names the page IDs too, because `select_page` finds a page only when the catalog page and the tab element have the same ID (Phase 12 DS7). [FR-012, FR-013, FR-061, SC-002, SC-003, SC-040]
- Q5. Does the drawer stay collapsed when the host selects a page? A: yes, only the page changes and `expand` opens the drawer; this departs from roadmap line 1370, so that line gets a note. [FR-029, FR-055, FR-062, SC-011, SC-040]
- Q6. Can a demo file switch between Observe and Edit mode? A: no; the EDIT toggle can be highlighted and not operated, because Edit mode exists for dragging partials, which no demo file can do. [FR-043, SC-006, SC-030]
- Note carried over from Phase 11 (not a question): the plan checks Seraphis for the two VSTGUI faults found on Profundum, states for each whether Seraphis has it with the code that shows it, and fixes it in the presentation build only. [FR-064, SC-043]

## Existing repo pieces

| File | What is there (verified) | This phase |
|---|---|---|
| `plugins/seraphis/src/ui/drawer_container.h` | Two rects :61-62, `kTabCount` 7 :56, `setOpen` :81, `isOpen` :83, `setActiveTab` :90, `activeTab` :92, `tabPage` :100; instant, no timer :102-107 | called; not changed |
| `plugins/seraphis/src/ui/drawer_container.cpp` | `setOpen` :28-41 sets the view size at once and does nothing when already there; `setActiveTab` :83-89 | not changed |
| `plugins/seraphis/src/ui/edit_sub_controller.{h,cpp}` | Session tags `.h:64-68`, tab bar 9100 :73, slot bar 9200 :78; `valueChanged` `.cpp:107-172` | guarded read access at most |
| `plugins/seraphis/src/controller/controller.h` | Bases `EditControllerEx1`, `VST3EditorDelegate`, `IDataExchangeReceiver`; `editMessageSendCountForTest` :295 | guarded additions |
| `plugins/seraphis/src/controller/controller.cpp` | `initialize` :94-134, `terminate` :154-167, `didOpen` :375-405, `willClose` :407-451, `togglePresetBrowser` :457-485, `toggleDrawer` :487-491, `setDrawerTab` :493-502 | guarded additions |
| `plugins/seraphis/resources/editor.uidesc` | 1000 × 700 template :165-167; 110 tagged views over 107 parameters; `DrawerContainer` :277, handle :284, tab strip :294, seven pages from :305, slot bar :366 | unchanged |
| `plugins/seraphis/src/plugin_ids.h` | 107 parameter IDs from :80; processor class ID :36 | read only |
| `plugins/seraphis/src/parameters/*.h` | The registered parameter titles | source of the labels |
| `plugins/seraphis/CMakeLists.txt`, `tests/CMakeLists.txt` | `seraphis_core`; test sources, then `catch_discover_tests` :190, PCH :193, unity :194 | ON blocks added, in the tests before those calls |
| `plugins/seraphis/tests/unit/controller/custom_view_test.cpp` | The roster test :1998; the refcount test :1226, which calls `didOpen(nullptr)` | roster test amended (FR-057); the other unchanged |
| `plugins/seraphis/tests/integration/ui_perf_test.cpp` | `Seraphis_Phase11_UsesNoPlatformApi` :616 scans every file of `src/ui/` and exactly four others: `processor.{h,cpp}` and `controller.{h,cpp}` (:324-348) | unchanged; it covers the new `src/ui/` files. The new `src/controller/presentation_*` files are covered by SC-040's source check |
| `plugins/seraphis/src/ui/cloud_view.{h,cpp}` | Reads its frame from the controller each time (`.cpp:137-139`); redraws when the frame's `sequence` moved; `invalidCountForTest` `.h:147` | unchanged; read by SC-031 |
| `plugins/shared/src/ui/icon_segment_button.h` | Draws from its value; hovering replaces its tooltip attribute and leaving clears it (:266, :903-911) | FR-016 |
| `plugins/shared/src/ui/toggle_button.h` | Draws from its value :164 | the handle's chevron, FR-025 |
| `plugins/shared/src/ui/preset_browser_view.{h,cpp}` | `isOpen` `.h:69`; `close` `.cpp:123` only hides the view | FR-032 |
| `plugins/shared/src/presentation/` | Contract types, wire codec, `PresentationControllerAdapter`; library `krate_presentation_vst3` (`plugins/shared/CMakeLists.txt:188-199`) | reused unchanged |
| `plugins/profundum/src/controller/presentation_*`, `src/ui/presentation_*`, `tests/unit/presentation/` | The Phase 11 implementation and its cases | pattern only |
| `plugins/profundum/CMakeLists.txt:83-107`, `tests/CMakeLists.txt:170-192` | The ON blocks | pattern |
| `specs/krate-demo-phase11/evidence/test-profile.mjs` | Redirected, seeded profile; the plugin name `Profundum` is fixed in it | Seraphis gets its own wrapper (FR-053) |
| `apps/krate-demo/src/host/adapter.ts`, `types.ts` | `openHostSession` :702, which checks the module path first :704; `HostSessionOptions` `types.ts:33` with `classId`, `seeds`, `zoomSeed` | called by a lane; not changed |
| `apps/krate-demo/tests/host-real/presentation-fixture.test.ts` | A real host session that drives a presentation editor without a project | pattern for lane W13 |
| `tools/lint-presentation-api-guard.js`, `tools/check-presentation-absent.js`, `tools/compare-block-rate-fingerprints.js`, `tools/gen-screenshots.js` | Phase 3 and 11 tools; the lint allows the macro only under a plugin's `src/controller/` and `src/ui/` (:27) | reused unchanged |
| `.github/workflows/demo-ci.yml` | Job `native-windows` :212; build :272-280, positive control :295-303, Profundum's editor cases :332-345 | FR-058 |
| `.github/workflows/ci.yml` | The OFF bundle check already lists `seraphis:Seraphis` (:732, :758) | unchanged |

Checked and relevant: the command line cannot drive Seraphis yet. `krate-demo metadata` requires a sidecar
(`apps/krate-demo/src/cli/usage.ts:155`), and the run commands require a project with a metadata snapshot. So the proof
from the demo host is a lane script on the same host session API (SC-029).

## Functional requirements

### A. Build, placement and isolation

- **FR-001.** All presentation code of Seraphis lies under `plugins/seraphis/src/controller/` or `plugins/seraphis/src/ui/`,
  inside `#if KRATE_PRESENTATION_API`. No processor, parameter, preset, update, engine or DSP file changes, and
  `editor.uidesc` does not change. With the option OFF, every existing source file means exactly what it meant before.
  (R-OPT; contract, "Packaging")
- **FR-002.** With the option OFF, `seraphis_core` compiles none of the new sources and links nothing new. With it ON, it
  adds the sources and links `krate_presentation_vst3` PUBLIC, so that every file that includes `controller.h` sees the
  same class layout. (R-OPT)
- **FR-003.** New classes are Seraphis' own, in namespace `Seraphis`, with names checked for clashes first. No file of
  Profundum, the fixture plugin, `plugins/shared/src` or `tests/test_helpers` is added or changed, and none of
  Profundum's or the fixture's headers is included. (DS13)
- **FR-004.** The ON build adds no parameter, no state byte, no message to the processor and no preset change, and keeps
  the class IDs. (Roadmap :1520; contract, "Packaging")
- **FR-005.** The ON build is loaded only by explicit path from a build tree and is never installed. The tree
  `build/windows-x64-release` is never configured ON.
- **FR-006.** Presentation code uses VSTGUI abstractions only: no Win32 call, no platform tooltip, no native menu. SC-040
  checks it over all of `plugins/seraphis/src/`.

### B. Transport and discovery

- **FR-007.** The controller implements `IPresentationTransport`. It owns one provider and one
  `PresentationControllerAdapter`, created in `initialize` and destroyed in `terminate`. A call before `initialize` or
  after `terminate` returns a transport failure and touches nothing. `terminate` waits for a call that is already inside
  the adapter. (P11 FR-007)
- **FR-008.** `negotiate_presentation_version` agrees 1.0 with a host that offers it and refuses a range without major 1.
- **FR-009.** The capability report declares exactly nine capabilities: `tab_selection`, `panel_expansion`,
  `popup_control`, `highlighting`, `tooltip_control`, `state_inspection`, `state_restoration`, `async_completion`,
  `event_notifications`. It does not declare `scroll_to_element`. Plugin identifier `seraphis`; highlight styles
  `[demo_focus]`; maximum highlights 8.
- **FR-010.** The five operations that need an editor fail with `editor_unavailable` when none is open. The other six
  answer with and without one, from any non-audio thread. `get_lifecycle_status` reports the four facts of P11 FR-052.

### C. The schema

- **FR-011. Panel (1).** `drawer`, on the `DrawerContainer` (:277), no parent. Actions `expand`, `collapse`, `highlight`,
  `clear_highlight`. Property `expanded`, default false.
- **FR-012. Tabs (7).** `page.cloud`, `page.morph`, `page.body`, `page.atmos`, `page.aether`, `page.fx`, `page.life_env`,
  in the order of the strip, each with the parent `drawer`. Default: `page.cloud`. Actions `select`, `highlight`,
  `clear_highlight`. A tab's highlight covers its own segment of the strip, not the page.
- **FR-013. Controls (96) and popups (15).**
  - Every parameter-bound view is one element. Appendix A lists all 110 with their identifiers.
  - Three parameters have two views, in the header and on a page: Atmos Freeze (:202, :430), Aether Freeze (:203, :464)
    and Spectral Freeze (:204, :523). Each view is its own element; the table tells them apart by where the view lies.
  - A view on a drawer page has that page as parent. Header and macro views have none.
  - `relatedParameters` holds the one semantic ID of the view's parameter.
  - A control's actions are `highlight` and `clear_highlight`. A popup also has `open` and `close`.
  - 14 popups are option menus. The 15th is `header.preset_browser`, on the Presets button (:212), with no related
    parameter.
- **FR-014. Regions (9).** Actions `highlight`, `clear_highlight`; no related parameters.

  | Element | View | Parent |
  |---|---|---|
  | `header.zoom` | the zoom menu (:186) | none |
  | `cloud_view.constellation` | `CloudView` (:174) | none |
  | `cloud_view.edit_mode` | the EDIT toggle (:248) | none |
  | `cloud_view.blend` | the Blend slider (:255) | none |
  | `cloud_view.tilt` | the Tilt slider (:262) | none |
  | `drawer.handle` | the DEEP handle (:284) | none (DS3) |
  | `drawer.tab_switch` | the tab strip (:294) | none (DS3) |
  | `morph.edit_slot` | the slot selector (:366) | `page.morph` |
  | `editor.update_check` | the update button (:563) | none |

- **FR-015. What is not an element.** The version label, the update banner and the text labels. No other view is left out.
- **FR-016. Tooltips (117).** One for every control, option menu and region whose view has a tooltip in the editor
  description: the 96 controls, the 14 option menus and 7 regions (all but the constellation and the update button). The
  seven tab elements have none: the strip's one tooltip belongs to `drawer.tab_switch`. Each is named `<parent>.tooltip`,
  has that element as parent and offers `show_tooltip` and `hide_tooltip`. The texts of the tab strip and the slot
  selector are read once when the editor opens, because `IconSegmentButton` replaces and clears its own tooltip text when
  the mouse passes over it.
- **FR-017. Element text.**
  - Every identifier passes `isValidElementId`. Every element has a label of 1 to 64 and a description of 1 to 512
    characters that says what it is for.
  - The label of an element that stands for one parameter is that parameter's registered title, word for word.
  - Every other element's label is what the editor or the manual calls it (as in P11 FR-016):

    | Element | Label | Source |
    |---|---|---|
    | the seven tabs | `Cloud`, `Morph`, `Body`, `Atmos`, `Aether`, `FX`, `Life/Env` | the strip's segment names (:296) |
    | `drawer` | `Drawer` | manual, "The drawer" |
    | `drawer.handle` | `DEEP` | its title (:284) |
    | `drawer.tab_switch` | `Drawer Tabs` | manual, "seven tabs" |
    | `cloud_view.constellation` | `Constellation` | manual, "The constellation" |
    | `cloud_view.edit_mode` | `EDIT` | its title (:248) |
    | `cloud_view.blend`, `cloud_view.tilt` | `Blend A to B`, `Tilt dB/oct` | their captions (:252, :259) |
    | `morph.edit_slot` | `Edit slot` | its caption |
    | `header.zoom` | `Zoom` | its caption |
    | `header.preset_browser` | `Preset Browser` | manual, "the preset browser button" |
    | `editor.update_check` | `Check for Updates` | the text it draws |
    | a tooltip | its parent's label, a space and `tooltip` | fixed pattern |

  - A description is written from the view's tooltip and the manual. A tooltip element's description is one fixed
    sentence that names its parent's label.
  - **What the open drawer covers is said in the descriptions, in words and without geometry.** The authoring pack takes
    them from this schema (roadmap :1452-1455), so this is where the author of a demo file learns it before a run fails:
    - the six elements that the open drawer covers (FR-037): it cannot be shown while the drawer is open; collapse the
      drawer first;
    - `cloud_view.constellation`: its lower part is covered while the drawer is open;
    - `drawer`: which six elements it covers while open, by their labels; and that a highlight on something that opening
      or closing the drawer hides should be cleared before the move (DS10).
  - No element text holds a coordinate, a size, a tag number, a class name or a control-tag name. One exemption: the
    titles `Polyphony` and `Seed`, which are also control-tag names.
- **FR-018. Revision and listing.** `schemaRevision` is 1 in this phase. The committed listing
  `plugins/seraphis/tests/data/presentation-schema.r1.txt` holds every element with its type, label, description,
  parent, actions, related parameters and default. From the commit that closes Phase 13 on, every commit that changes the
  listing raises the revision by one and adds a new listing file. An existing one is never edited again. (P11 FR-017)
- **FR-019. The identifiers are reviewed before the listing is committed.** `evidence/identifier-review.md` records a
  verdict with a reason for each of the contract's eight checklist lines, over all 245 element identifiers and the 107
  parameter IDs of Appendix A. (P11 FR-055)

### D. State

- **FR-020.** `get_presentation_state` returns every element, or the requested subset, with the properties its type
  carries. The values come from the views: the drawer from `DrawerContainer::isOpen` and its view rectangle, the page from
  `activeTab`, menus, browser and overlays from what the frame holds. They never come from the last request. The state
  carries no `selectedTab` (DS2).
- **FR-021.** `visible` and `available` follow the contract's rule: parents and tab selection, never the drawer's position
  and never whether something is covered (DS9). An action on an element of an unselected page fails with
  `element_unavailable`. `select` on any of the seven tabs is always available while an editor is open.
- **FR-022.** Changes the user makes are picked up by the first drain after them, without an `operationId`: a click on the
  handle, a click on a tab (which selects and opens), a menu or the browser opened or closed by mouse. The timer's
  interval is a design constant, 10 ms as in Phase 11. (P11 FR-021)
- **FR-023.** Capture and restore of `selected` and `expanded` works for all 14 combinations of page and drawer, in the
  same editor and in a later one.

### E. The drawer

- **FR-024. Expand and collapse.** They call `DrawerContainer::setOpen` on the UI thread. They send no mouse event, no
  message to the processor and no parameter edit. On a drawer that is already there they succeed without a state event.
- **FR-025. Completion.** The operation is `completed` only after the plugin has read the drawer's view rectangle back and
  found it equal to `kOpenRect` or `kCollapsedRect`, and after the new state is published. If the rectangle is not
  reached, the operation is `failed`, `action_execution_failed`, reason `panel_not_moved`. After an API change the
  handle's chevron shows the drawer's real position.
- **FR-026. What collapsing does to the rest.** Before the drawer moves: an open menu that belongs to an element inside
  the drawer closes, then a tooltip hides whose element will no longer show in the collapsed drawer. Each is reported with
  the `operationId` of the collapse, because Phase 12's tracker counts a change without one as unexpected. Then `expanded`
  changes. Highlights stay in the state (DS10). The preset browser, the header menus and tooltips outside the drawer are
  not affected. Neither is a tooltip on `drawer.handle` or on the tab strip: both still show in the collapsed strip.
  - When the user collapses the drawer, the plugin learns of it at the next drain, after the drawer has moved. A
    tooltip whose element no longer shows then hides. Only the order of the events is fixed: tooltip, then `expanded`,
    without an `operationId`.
  - A user cannot collapse the drawer while a menu of the same editor is open. The in-frame menu takes the click: it only
    closes the menu (`genericoptionmenu.cpp:596`, :650-664). If a drain still finds the drawer collapsed with a menu of
    the drawer open (the handle of a second editor can do that, FR-051), the menu closes in the same way, first.
- **FR-027. What expanding does to the rest.** A tooltip on an element that the open drawer now covers hides first, with
  the `operationId`. Highlights stay in the state. A popup outside the drawer stays open: the only two such menus are in
  the header.
- **FR-028. Everything follows the drawer.** Highlights and a tooltip that show when the drawer moves, by the API or by
  the user, are at their element's new shown part after the next drain. An overlay whose element is no longer shown is
  not drawn, and it is drawn again when the element shows again.

### F. The other actions

- **FR-029. Select.** Calls `DrawerContainer::setActiveTab` and sets the strip's value, so that the page container, the
  strip as drawn and the reported state agree. It leaves the drawer open or collapsed as it was (DS7).
- **FR-030. Leaving a page.** When a page is left, by the host or the user, its open menu closes, its tooltip hides and its
  highlights are cleared, in this order, each with its own event. The events of the tab change follow. (Contract,
  "Visibility"; P11 FR-024)
- **FR-031. Option menus (14).** As P11 FR-025: opened by `COptionMenu::popup` with a completion callback, `pending` until
  fully drawn, the reasons `popup_not_shown`, `closed_by_user` and `popup_not_closed`. No presentation request sends an
  edit. A row the user picks is an ordinary parameter edit and reaches the host exactly once, also when the menu is closed
  by a collapse, a page change, a reset, the editor closing or `terminate`.
- **FR-032. Preset browser.** `open` shows the browser and `close` closes it. No preset is loaded, saved or deleted.
  - Seraphis creates the browser when it is opened, and the browser's own close button only hides it; the controller then
    still holds the hidden view (`controller.cpp:457-485`). So `open` asks `isOpen()` and shows a hidden browser of the
    frame again; it creates one only when the frame has none. No browser is removed from the frame, because a file dialog
    of the browser can be on the stack, and the frame never holds more than one. The reported state is `isOpen()`, not
    whether the controller holds a view.
  - An open browser lies above every highlight and tooltip, also above those added before it.
- **FR-033. One popup.** At most one popup is open, counting the 14 menus and the browser together, whoever opened it.
  Opening a second closes the first and reports that first. (P11 FR-027)
- **FR-034. Highlight.** The look and the behaviour of P11 FR-028: an opaque `#40E0FF` outline, 2 design units wide, inside
  the rectangle, square corners, nothing else, no mouse events, right at every zoom step and content scale. Its rectangle
  is the element's shown part (DS9). Only the constellation can be partly covered; with the drawer open its outline is
  drawn on the part above the drawer. For the panel it is the drawer's current rectangle.
- **FR-035. Highlight limits.** Persistent or with `durationMs`, 8 at once, the ninth fails with `too_many_highlights`,
  `clear_highlight` and `clear_all_highlights`, replacement and no-op as in P11 FR-029. A highlight that is not drawn at the
  moment counts towards the 8.
- **FR-036. Tooltip.** The view's own text in an in-frame view, below the element or above it when there is no room, left
  edges aligned, wrapped at 320 design units, inside `frameDesignRect`, never over its own element, above highlights and
  below an open menu and the browser. At most one shows. (P11 FR-030)
- **FR-037. Elements that cannot be seen.** `highlight`, `open` and `show_tooltip` on an available element whose shown part
  is empty fail with `action_execution_failed`, reason `element_not_shown`, and change nothing. The same holds for these
  changes inside `set_presentation_state`. `clear_highlight`, `close` and `hide_tooltip` never fail for this reason.
  - The contract's no-op rule comes first (:385-391): a `highlight` with the style and persistence that the element
    already holds succeeds although the element does not show, and one with `durationMs` restarts the expiry.
    `element_not_shown` applies only when the request would add or change a highlight.
  - Drawer collapsed: the 99 controls, popups and regions on the pages.
  - Drawer open: the six elements it covers, `macros.macro_gravity`, `macros.macro_dissolve`, `macros.macro_entropy`,
    `cloud_view.edit_mode`, `cloud_view.blend` and `cloud_view.tilt`.
- **FR-038. Reset.** Leaves the drawer collapsed, `page.cloud` selected, no popup, no tooltip, no highlight. It completes
  only after the drawer has reached `kCollapsedRect`.
- **FR-039. Errors.** An action the element does not list fails with `unsupported_action`; this includes `scroll_to`
  everywhere, `expand` on anything but the drawer, and `open` and `close` on the drawer. Every other failure uses the
  contract's code, in the contract's eight-step order. A request that fails validation changes nothing. The bounds of
  P11 FR-053 apply.
- **FR-040. `set_presentation_state`** follows P11 FR-034. In addition `expanded` can be set on the drawer. Whether an
  element is shown is judged when the change's turn comes, so one request can open the drawer, select a page and
  highlight a control on it.
- **FR-041. A pending `open`.** A later request that closes the menu ends it `cancelled`, reason `superseded`; this
  includes `collapse`. A timeout or a cancel closes the menu first. A failed or cancelled `open` never leaves a menu
  behind. (P11 FR-057, FR-058)
- **FR-042. The look of menus and tooltips.** Seraphis' own palette and font: background `panel`, text `text`, selected row
  and tooltip frame `accent`, font `label-font` (`editor.uidesc:27-40`). No default VSTGUI colour is left, and nothing
  behind an open menu shows through it. (P11 FR-059)
- **FR-043. What is never a presentation action.** The slot selector, Blend, Tilt and partial edits (each sends the
  processor an edit message), Observe / Edit, the zoom, the update check, a preset load and every parameter value. Their
  views can be pointed at, and no action operates one. The EDIT toggle in particular can be highlighted and not operated:
  Edit mode exists for dragging partials, which no demo file can do.

### G. Operations, events and threads

- **FR-044.** Operations have the five statuses, identifiers that rise over the plugin instance's life, `timeoutMs`,
  cancellation, at most 256 not yet ended, and the last 256 ended ones kept. `completed` is published after the change is
  in the views and in the snapshot. (P11 FR-035, FR-036)
- **FR-045.** Events follow the contract's seven emission rules, go to the one registered receiver, and are sent on the UI
  thread, with exactly one terminal event per operation except in the contract's editor-closed case.
- **FR-046.** The provider can raise `schemaGeneration` and then sends exactly one `schema_changed`. No product code path
  calls it. (P11 FR-054)
- **FR-047.** Requests may arrive on any non-audio thread and return at once. Every view change happens on the UI thread, in
  a VSTGUI timer that exists only while an editor is open. A guard counts changes made on another thread.
- **FR-048.** Presentation code and the processor share no object and no lock. Automation during presentation work keeps
  moving the knobs, and the constellation keeps receiving its frames.

### H. Lifecycle

- **FR-049.** When the served editor closes, in `willClose` and while the frame is alive: menus and the browser close,
  overlays are removed, bindings are forgotten, and operations that have not ended become `cancelled`
  (`operation_cancelled`, reason `editor_closed`) without a terminal event. Closing with a menu open sends no edit, unless
  the user has already picked a row.
- **FR-050.** A new editor shows the default state and none of the old editor's operations, popups or highlights. Old
  operation records can still be read.
- **FR-051. Two editors on one controller.** The API serves the editor that opened last. When a second editor opens, the
  first one is released as in FR-049.
  - The provider binds to the views and the frame of the editor it was given in `didOpen`, and compares the editor that
    `willClose` names. It never reaches the served editor's views through `drawer_`, `cloudView_`, `presetBrowserView_` or
    `activeEditor_` (DS12). A `didOpen` or `willClose` without an editor (`nullptr`, as the headless test does) serves and
    releases nothing.
  - **Closing the editor that is not served.** Drawer, page, menu, tooltip and highlights of the served one stay as they
    are, in its views and in the state. Its preset browser does not: the controller closes it, as in the published plugin.
    If it was open, one `open: false` without an `operationId` is reported by the next drain. Afterwards every
    presentation operation still works on the served editor, `open` and `close` of `header.preset_browser` included. A
    browser is always closed before its frame goes away.
  - The first editor's handle and tabs act on the served editor's drawer. The API reports that as a change by the user.
  - When the served editor closes, `get_lifecycle_status` says that no editor exists, until another one opens. An older
    editor that is still open is not served again. Its handle, tabs, Presets button and EDIT toggle do nothing any more,
    as in the published plugin; its parameter controls still edit.
- **FR-052.** `terminate` works with the editor closed and still open, in the order of P11 FR-045. A later `willClose`
  touches no presentation object and does the published plugin's cleanup. Requests that race with closing, reopening or
  terminating never crash, hang or go unanswered while the controller is alive.
- **FR-053. A test never contacts the update server or the user's files.** Opening an editor starts an update check
  (`controller.cpp:379-381`).
  - One session class owns every controller and editor of the presentation cases. It redirects the settings folder with
    `ScopedSettingsDirRedirect`, writes `Krate Audio/Seraphis/update_state.json` with `last_check_epoch` = now before
    `initialize`, and points the preset manager at temporary folders (`replacePresetManagerForTest`,
    `controller.h:200`).
  - The existing Seraphis editor cases do not redirect the settings folder. So every run of `seraphis_tests` in the ON
    tree goes through `specs/krate-demo-phase13/evidence/test-profile.mjs`, which gives the whole process a redirected and
    seeded profile.

### I. Follow-ups in existing files

- **FR-054.** `presentation-api.md`: the "Proved by" rows whose behaviour Seraphis proves name their Seraphis case and
  success criterion. The line that says `expand` and `collapse` are not needed on Profundum (:871-872) names the case
  that proves them on Seraphis. No rule, schema or version changes.
- **FR-055.** `specs/krate-demo-phase13/compliance.md` states: add. §14.6 item 5 is closed on Seraphis; item 1 is closed for
  every element type that the two plugins have; `scroll_to` on a product plugin stays open until Phase 19 or 20 and is
  proven on the fixture; item 10 is Phase 17's. It also states the departure of DS7 from roadmap :1370 with its reason and
  the decision of "Clarifications" Q5, the amendment of Phase 12 FR-046 by FR-063, and the known limit of DS10: removing
  the highlight of one of the six controls while the open drawer covers it can fail a take.
- **FR-056.** `plugins/seraphis/CLAUDE.md` gains a short presentation section like Profundum's: the option, the files, the
  ON-only editor behaviours, "a changed editor element needs a table row", the revision rule of FR-018 and the test
  command. `MANUAL.md`, `CHANGELOG.md` and `version.json` do not change, because the published plugin does not.
- **FR-057. The view roster is amended.** `CLAUDE.md` and the roster test say: exactly three product views, as today, plus
  exactly two presentation views that exist in the ON build only.
  - The test keeps its product assertions: the three classes, their bases and the allowed bases, over every header that
    is not named `presentation_*`.
  - It gains assertions over the `presentation_*` headers: exactly two classes derive from `VSTGUI::CView`, they are the
    highlight and the tooltip view, the one other allowed base is `VSTGUI::OptionMenuListenerAdapter`, and the whole file
    lies inside `#if KRATE_PRESENTATION_API`. Each has a seeded negative.
- **FR-058.** `demo-ci.yml`, job `native-windows`: build `Seraphis` and `seraphis_tests` ON; add `Seraphis.vst3` to the
  bundle check's positive control; run every non-hidden `[presentation]`, `[ui]`, `[lifecycle]`, `[controller]`,
  `[cloud_view]` and `[drawer]` case of `seraphis_tests` with a redirected and seeded profile that must come out
  unchanged. The job keeps its 60-minute limit. The commit gate's CI mirror is updated where its lint asks for it.
- **FR-059.** The conformance checks are written against a small hook structure and name no Seraphis type, as in P11
  FR-051, so that Phase 17 can merge both copies.
- **FR-060.** Follow-ups outside this phase are written down in `compliance.md` and not fixed here:
  - the three bugs of the published editor (Review notes 5 and 8): the DEEP chevron after a tab click opens the drawer,
    the two clicks on the Presets button after the browser was closed by its own button, and the dead drawer, Presets and
    EDIT controls after one of two editors closes. `compliance.md` says that they are suggested to the user as a separate
    task;
  - the headless Seraphis cases without a settings redirect;
  - the remaining limit of DS10 (the six covered controls), for Phase 18: a validator rule, or a `visibleChanges` rule
    that knows covered elements;
  - the run-time refusal of a covered element that validates (Review note 2): a validator rule, for Phase 18.
- **FR-061.** The Phase 18 section of `specs/Krate-demo-roadmap.md` gains one line: the Seraphis sidecar takes its semantic
  parameter IDs word for word from Appendix A of this spec, and its page IDs are `page.cloud`, `page.morph`, `page.body`,
  `page.atmos`, `page.aether`, `page.fx` and `page.life_env`, the IDs of the tab elements, because `select_page` finds a
  page only when the catalog page and the tab element have the same ID (Phase 12 DS7). Nothing else in the roadmap's text
  for Phase 18 changes. (DS4)
- **FR-062.** The roadmap's line that page and tab selection runs the code a user's click reaches (:1370) gains a note:
  on Seraphis, `select` on a drawer page changes only the page and does not open the drawer (DS7, this spec). The line
  itself is not rewritten.

### J. The recording engine, the VSTGUI faults and the earlier lanes

- **FR-063.** A change to `apps/krate-demo/src/engine/`, which amends Phase 12 FR-046. A state event of an operation does
  not count its action as a visible change when all of this holds: the only difference from the state the engine had
  before is that the element's highlight was removed; and an ancestor of the element through `parent` (the panel or
  section itself is not inside itself) is collapsed, `expanded: false`, in that state.
  - An action whose events are all of this kind gets no `visibleChanges` entry. Any other event of the same operation
    that counts today still gives the action its entry.
  - The same rule applies when the engine takes a full state after dropped events (`resync`).
  - Adding a highlight, removing one in an expanded panel or outside any panel, and removing the panel's own highlight
    count as today.
  - The rule names no plugin and no element. The validator, the schemas, `FORMAT.md`, the host and the verification of the
    recording do not change.
  - A failing test is written first and is seen to fail on the unchanged engine.
- **FR-064.** The plan checks Seraphis for two VSTGUI faults that Phase 11 found on Profundum, states for each whether
  Seraphis has it, and names the code that shows it:
  1. `CSegmentButton` needs `valueChanged()` after a selection set from code, or it keeps drawing the old segment
     (`plugins/profundum/src/ui/presentation_editor.cpp:142`);
  2. the generic option menu does not draw a menu background colour with alpha 255, and draws it with alpha 254
     (`plugins/profundum/src/ui/presentation_menus.cpp:68`). Seraphis' `panel` colour has alpha 255
     (`editor.uidesc:29`).
  A fault that Seraphis has is fixed in the presentation build only, inside `#if KRATE_PRESENTATION_API`, with no change
  to `editor.uidesc`, to `plugins/shared` or to what the published plugin does.
- **FR-065.** The change under `src/engine/` means that the lanes of earlier phases that record with the real host run
  again after the build: B10 and C10 of Phase 10, B12 and C12 of Phase 12. `evidence/lanes.md` of this phase names them as
  main-loop lanes that need a desktop session the user has agreed to. No agent runs them. B12 refuses to run when
  `plugins/` changed after the last record of Phase 11's lane B11 (`lane-b12-build.mjs`), which this phase does, so B11
  runs again before B12.

## Success criteria

Unless a row says otherwise: a Catch2 case in `seraphis_tests`, tags `[seraphis][presentation]`, compiled only when the
option is ON, built in `build/krate-demo-probes` and run with

```bash
node specs/krate-demo-phase13/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release \
  --base <phase base> --share 4 --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' seraphis_tests
```

The **phase base** is the last commit before the first code change of the phase; `evidence/records/start.md` records it.
Without `--base` the gate measures from HEAD and refuses to run once the work is committed (`tools/run-gate.js:132-138`).

Requests go through the real transport and wire codec. Every editor case uses the real frame in a never-shown parent
window and the session class of FR-053. The terms "user-side change", "drain" and "expected rectangle" mean what Phase
11's spec says (:558-567): a user-side change is a direct call on a live view in process, never operating-system input,
and the test computes expected rectangles itself from the live view tree. The **expected shown part** is that rectangle
cut to the drawer (DS9), also computed by the test.

**The same test groups as Phase 11 (roadmap :1512).** Each row below names what is special to Seraphis. In addition, every
sub-check of its Phase 11 counterpart applies, with the names and numbers of this spec; where the two differ, the row here
wins. The compliance table lists the sub-checks one by one.

| Here | Phase 11 | Here | Phase 11 | Here | Phase 11 |
|---|---|---|---|---|---|
| SC-001 | SC-001 | SC-014 | SC-008 | SC-022 | SC-031 |
| SC-004 | SC-004 | SC-015 | SC-033 | SC-023 | SC-039, SC-040 |
| SC-005 | SC-036 | SC-016 | SC-009 | SC-024 | SC-041 |
| SC-006 | SC-005 | SC-017 | SC-034 | SC-025 | SC-014, SC-035 |
| SC-007 | SC-032 | SC-018 | SC-010 | SC-026 | SC-015, SC-016, SC-038 |
| SC-011 | SC-006 | SC-019 | SC-011 | SC-028 | SC-017, SC-018 |
| SC-012 | SC-007 | SC-020, SC-021 | SC-012, SC-013 | SC-030, SC-031 | SC-019 to SC-021 |

**Interface (add. §14.1)**
- **SC-001.** `Seraphis_PresentationDiscovery`: the interface is found; 1.0 is agreed and a range without major 1 is
  refused; the capability report equals FR-009 exactly, with and without an editor. [FR-007 to FR-010]
- **SC-002.** `Seraphis_PresentationSchemaMatchesEditor`: 245 elements (1 / 7 / 96 / 15 / 9 / 117 by type). Every row binds
  to exactly one live view, and the seven tabs to the seven segments of the one strip. In the other direction every
  parameter-bound view, every session-tagged view and every view with a tooltip has exactly one element that is neither a
  tab nor a tooltip; every view with a tooltip has exactly one tooltip element besides; and the only custom views without
  an element are those of FR-015. Seeded negatives: a
  row with a wrong key and a live view without a row each fail, and an action on the unbound row fails with
  `view_not_bound`. [FR-011 to FR-016, DS1]
- **SC-003.** `Seraphis_PresentationRelatedParameters`: the related parameters are exactly the 107 IDs of Appendix A; each
  belongs to the VST ID its view is bound to; the 107 are all the parameters that the controller registers.
  Each label equals the title the controller reports for that parameter, character for character. No element identifier
  equals a parameter ID. Seeded negative: a label that differs by one character fails. [FR-013, FR-017, DS4, DS5]
- **SC-004.** `Seraphis_PresentationSchemaRevision`: the schema equals the committed listing; two calls return equal
  documents; a wrong `schemaRevision` or `schemaGeneration` gives `schema_revision_mismatch` with both values; the listing
  files are exactly `r1` to `r<schemaRevision>`. Seeded negatives: a missing file and a file above the revision.
  [FR-018, FR-039]
- **SC-005.** `Seraphis_PresentationElementText`: for all 245 elements the identifier passes `isValidElementId`, label and
  description have their lengths, and a search for coordinates, sizes, tag numbers, class names and control-tag names finds
  nothing but the two exempt titles. A seeded negative for each search rule is found. [FR-017]
  - The tab labels equal the segment names of the live strip, and the labels of the handle and the EDIT toggle equal the
    titles of their live views. Every other label equals the table of FR-017; each tooltip label follows its pattern.
  - The six covered elements, and only they, carry the sentence that the drawer must be collapsed first. The set is taken
    from the live rectangles, not from a list. The constellation's description says that it is partly covered. The drawer's
    names the six labels and the advice on highlights. Seeded negative: one missing sentence.
- **SC-006.** `Seraphis_PresentationErrors`: all ten error codes of the contract are produced through Seraphis, here or in
  the case the test's table names. After every failed request the state is unchanged. `scroll_to` on one element of each
  type, `expand` on one of each type but the panel, and `open` and `close` on the drawer give `unsupported_action`. The
  seven neighbouring pairs of the eight-step order are tested as in Phase 11 SC-005. [FR-010, FR-021, FR-039]
- **SC-007.** `Seraphis_PresentationBounds`: the table of Phase 11 SC-032: just inside each bound is never refused with
  `invalid_action_arguments`, just outside always is, with the state unchanged. [FR-039]

**Behaviour (add. §14.2)**
- **SC-008.** `Seraphis_PresentationPanel`, **the reason for this phase**. [FR-011, FR-020, FR-024, FR-025]
  - Expand then collapse, on each of the seven pages. After each, `DrawerContainer::getViewSize()` equals `kOpenRect` or
    `kCollapsedRect` exactly, and the reported `expanded` equals `isOpen()`.
  - The check runs **inside the event receiver**: at the moment `action_completed` arrives, the view has the target
    rectangle and a state query already reports the new value.
  - A repeated expand and a repeated collapse succeed without a state event.
  - The handle's value agrees with the drawer after every API change.
  - With a test seam that keeps the drawer from moving, the operation is `failed`, `panel_not_moved`, and the reported
    state is still the drawer's real one.
- **SC-009.** `Seraphis_PresentationPanelByUser`: the handle pressed in process, and a tab pressed while the drawer is
  collapsed. One drain later the state is new and the events have been sent without an `operationId`; the tab press
  reports both `selected` and `expanded`. `Seraphis_DrawerTab_ClickOpensACollapsedDrawer` passes unchanged in both builds.
  [FR-022, DS7]
- **SC-010.** `Seraphis_PresentationPanelSideEffects`. [FR-026, FR-027]
  - Collapse through the API with (a) each of the 12 drawer menus open, (b) a tooltip of a drawer element, (c) 8 highlights
    inside the drawer. The event order is popup or tooltip first, then `expanded`, then the terminal event, all with the
    collapse's `operationId`. All 8 highlights are still in the state, and none is drawn.
  - Collapse with a tooltip on `drawer.handle`, with a header menu and with the browser open: each stays.
  - Expand with a tooltip on each of the six covered elements: it hides first, with the `operationId`.
  - (b) and (c) again with a collapse by the user: the same events in the same order, without an `operationId`.
  - A mouse-down event given to the frame in process, on the handle, while each of the 12 drawer menus is open: the menu
    closes with one `open: false` event without an `operationId`, 0 edits are sent, and the drawer stays open.
- **SC-011.** `Seraphis_PresentationTabSelection`: all 42 changes from one page to another, each with the drawer collapsed
  and open. The page container, the strip by value and as drawn, and the state agree, and the drawer has not moved. On the
  five pages that have a menu, an open menu, a tooltip and a highlight are gone in the order of FR-030, before the events
  of the tab change. [FR-012, FR-029, FR-030, DS7]
- **SC-012.** `Seraphis_PresentationHighlightRects`: the 128 elements that can be highlighted (all but tooltips), in both
  drawer positions, at each of the five zoom steps with content scale 1, 1.25 and 2. [FR-028, FR-034]
  - Every element with a non-empty expected shown part gets an overlay equal to it within 0.01 design units, and within
    0.05 pixels in the window.
  - `cloud_view.constellation` is 1000 × 638 units while collapsed and 1000 × 388 while open.
  - The overlay follows a change of zoom, of content scale and of the drawer without a new request.
  - The view that a mouse hit test finds at the centre of the shown part is the same with and without the overlay.
- **SC-013.** `Seraphis_PresentationNotShown`: with the drawer collapsed exactly the 99 page elements, and with it open
  exactly the six of FR-037, refuse `highlight` with `element_not_shown`; every other available element accepts it. Every
  menu and tooltip among them refuses `open` and `show_tooltip` in the same way. Each keeps reporting `visible` and
  `available` by the contract's rule. A highlight set while the element shows is not drawn after the drawer moved over it,
  stays in the state, and is drawn again after the drawer moved back. [FR-021, FR-028, FR-037, DS9, DS10]
  - On an element that holds a highlight which is not drawn, once in the collapsed drawer and once under the open one: the
    same `highlight` again, and `highlighted: true` for a persistent one, succeed without a state event. The same with
    `durationMs` restarts the expiry (test clock). A `highlight` that would change the persistence fails with
    `element_not_shown`.
  - Removing such a highlight by `clear_highlight`, `clear_all_highlights` and a reset: each sends exactly one state event
    for that element, with the `operationId`, before its terminal event. An offscreen render before and after
    `clear_highlight` is equal. In the collapsed drawer FR-063 covers this; under the open drawer it is the limit that
    DS10 records.
- **SC-014.** `Seraphis_PresentationHighlightLifecycle`: persistent, timed (test clock), 8 at once, the ninth refused also
  when some of the 8 are not drawn, replaced, clear one, clear all. After each clear the frame holds no overlay view.
  [FR-035]
- **SC-015.** `Seraphis_PresentationHighlightPixels`: offscreen renders with and without a highlight, for one element of
  each of the five types that can be highlighted, plus the constellation with the drawer open. The rules and tolerances of
  Phase 11 SC-033 hold: only the outline changes, its colour is `#40E0FF` within 8 of 255, and nothing changes inside the
  opaque panel of an open preset browser. With the drawer open no pixel of the drawer changes. No processor runs, so the
  constellation gets no new frame and the two renders can be compared. [FR-032, FR-034]
- **SC-016.** `Seraphis_PresentationOptionMenus`, for each of the 14 menus: no terminal event before the menu is fully
  drawn; then `completed` and `open: true`; inside the frame at zoom 100 and 200 % with content scale 1 and 2; its view is
  gone when `close` completes; opening a second menu or the browser closes the first and reports it first; 0 edits reach
  the host. With a stale session identifier `close` fails with `popup_not_closed` instead of reporting success.
  [FR-031, FR-033]
- **SC-017.** `Seraphis_PresentationMenuPicks`, for each of the 14 menus, opened by the API and by the user: a pick gives
  exactly one `beginEdit`, `performEdit` and `endEdit` with that row's value. A dismissal before the menu is fully drawn
  ends the `open` as `failed`, `closed_by_user`, with 0 edits. A pick followed at once by an API `close`, a page change, a
  collapse, a reset, the editor closing and `terminate` reaches the host exactly once. [FR-031]
- **SC-018.** `Seraphis_PresentationPresetBrowser`: opens and closes through the API, and is reported when the editor's own
  controls do it. **After the browser was closed by its own button, one API `open` opens it**, and the frame holds exactly
  one browser. A highlight and a tooltip shown before it lie below it. The preset folders are temporary and hold the same
  files afterwards. [FR-032]
- **SC-019.** `Seraphis_PresentationTooltips`: all 117, in a drawer position in which their element shows, at every zoom step
  with content scale 1, 1.25 and 2. Each shows the text of the editor description, also for the tab strip and the slot
  selector after the mouse has passed over them; each obeys the placement, width and order rules of FR-036; at most one
  shows; it follows the drawer. [FR-016, FR-028, FR-036]
- **SC-020.** `Seraphis_PresentationStateAndEvents`: after each step of a scripted sequence of host requests and user-side
  changes, the reported state equals the state the test reads from the views, no response carries `selectedTab`, and the
  event list equals the expected one, with one terminal event per operation. [FR-020, FR-022, FR-044, FR-045, DS2]
- **SC-021.** `Seraphis_PresentationResetAndRestore`. Reset gives FR-038 from 56 states: the 14 combinations of page and
  drawer, each with nothing else, with 8 highlights and a tooltip, with the browser open, and with a menu open. At its
  terminal event the drawer's rectangle is `kCollapsedRect`. A reset in the default state succeeds without a state event. A
  reset while an `open` is still pending leaves no menu and sends one terminal event for each of the two operations.
  Capture and restore give equal `selected` and `expanded` values for all 14 combinations, in the same editor and in a new
  one. [FR-023, FR-038]
- **SC-022.** `Seraphis_PresentationSetState`. [FR-037, FR-040]
  - With the drawer collapsed on Cloud: `expanded: true` on `drawer`, select `page.body`, highlight `body.body_drive`. All
    three are `applied`, in order.
  - The same without the first change: `applied`, then `failed` with `element_not_shown`; the page stays selected and the
    drawer stays collapsed.
  - One invalid change between two valid ones: nothing changes. 0 and 65 changes: `invalid_action_arguments`.
  - `open: true` on a menu, then a `highlight`, in one request: after one drain both are made and both are `applied` while
    the operation is still `pending`; it is `completed` when the menu is fully drawn.
  - `open: true`, then `open: false` on the same menu: both `applied`, the operation `completed` and not superseded, no
    menu in the frame.
  - `open: true` on a drawer menu, then `expanded: false`: both `applied`, no menu in the frame, the drawer collapsed.
- **SC-023.** `Seraphis_PresentationPendingOpen`, with an `open` still `pending`. [FR-041]
  - Each of `close`, `open` of another menu, `open` of the browser, `select` of another page, `collapse` and a reset ends it
    `cancelled`, `superseded`, with one terminal event. The same once each through `set_presentation_state` on either side.
  - A later request that fails validation leaves the `open` pending, and it then completes.
  - A timeout and a cancel, each for `perform_presentation_action` and for `set_presentation_state`: first the state event
    of the close with the `operationId`, then the one terminal event.
  - No menu view is left and 0 edits are sent.
- **SC-024.** `Seraphis_PresentationLook`: every colour field of the menu theme is `panel`, `text` or `accent` as read from the
  editor description, the font is `label-font`, and an offscreen render of an open menu and of a tooltip shows those colours
  within 8 of 255 with nothing showing through. [FR-042]
- **SC-025.** `Seraphis_PresentationOperations` and `Seraphis_PresentationSchemaChanged`: timeout, cancellation, the 257th open
  operation, 256 kept records, rising identifiers across two editors; exactly one `schema_changed` through the real
  transport when the test seam raises the generation, and a guard from before then fails. [FR-044, FR-046]

**Lifecycle (add. §14.3)**, also tagged `[lifecycle]`
- **SC-026.** `Seraphis_PresentationLifecycle`: requests and `get_lifecycle_status` before the first editor, with an editor,
  after closing, after reopening and after `terminate` with the editor closed and open. An operation that has not ended when
  the editor closes becomes `cancelled`, `editor_closed`, without a terminal event. The reopened editor shows the default
  state. A menu open at close sends 0 edits. In the existing headless editor, which has no platform frame, `open` on a menu
  fails with `popup_not_shown` and nothing crashes. [FR-010, FR-031, FR-049, FR-050, FR-052]
  - `terminate` with the editor open, the drawer open, a menu, a highlight, a tooltip and an operation that has not ended:
    the operation is `cancelled`, `editor_closed` (read through a test observer, because the transport no longer answers),
    0 events come afterwards, no overlay and no menu listener is left, and the later `willClose` runs safely.
- **SC-027.** `Seraphis_PresentationTwoEditors`, with two editors on real frames. [FR-051, DS12]
  - The second editor is served, and the state equals its views. The first one's handle, pressed in process, moves the
    second one's drawer; the state says so one drain later, without an `operationId`.
  - The first editor closes while the second has its drawer open on `page.body`, a highlight, a tooltip and the preset
    browser open. The browser is reported closed once, without an `operationId`; everything else is unchanged in the
    views and in the state. Then `collapse`, `expand`, `select`, `highlight`, `show_tooltip`, `open` of a menu, and `open`
    and `close` of the browser complete on the second editor, and the views agree after each. The frame never holds more
    than one browser.
  - The same with a menu open instead of the browser: it stays open.
  - In a new round the second editor closes first: the API has no editor, nothing crashes, a knob of the first editor still
    gives one `beginEdit`, `performEdit` and `endEdit`, and the first editor closes safely. A third one is then served.
  - `Seraphis_MultiEditor_RefcountGatesCorrectly` passes unchanged in both builds.
- **SC-028.** `Seraphis_PresentationDestroyDuringRequests`: 200 rounds of opening and closing the editor, with the drawer
  moving, while another thread sends requests: every request to a live controller is answered, 0 events come after
  `terminate`, and the controller's reference count returns to its start value. Then 50 rounds, each with a new controller,
  in which `terminate` races the requests. In each, the test's own response stream holds one call inside the adapter:
  `terminate` returns only after that call has returned, and every later call returns a transport failure. Lane A13 runs
  the `[presentation][lifecycle]` cases under AddressSanitizer with 0 reports. [FR-007, FR-052]

**From the demo host (roadmap :1515-1516)**
- **SC-029.** Lane W13: the real `krate_demo_host.exe` loads the ON Seraphis bundle by its build-tree path, through
  `openHostSession` and its presentation interface, on a real window. Two sessions, at zoom 100 and 150 %, set by the zoom
  seed. The script fails if any step fails. [FR-005, FR-007, FR-024, FR-025, FR-034, FR-036, FR-038]
  - Discovery: version 1.0, `panel_expansion`, 245 elements.
  - Expand, state query (`expanded: true`), each of the seven pages, collapse, state query (`expanded: false`), expand
    again, reset. For each expand and collapse the host saw the state event before the terminal event, both with the
    operation's identifier, and no state event without one.
  - Each frame is captured after the host has received the terminal event of the step before it and before the host sends
    its next request, after a pause of 300 ms in which the window paints. So a drawer that is still wrong after the pause
    shows in the picture. A shorter delay does not: that `completed` never comes before the move is proven by SC-008 alone.
  - The component state that the host captures before the first request and after the reset is byte-equal, and the session
    ends cleanly.
  - These 19 frames per session are captured in this order. A missing frame fails the lane. The main loop answers each
    question in `judgement.md`, for each frame; every answer must be yes:

    | Frames | What must be seen |
    |---|---|
    | 1: the default state | Drawer collapsed: only the strip shows and the chevron points up; the strip marks Cloud; no overlay |
    | 2 to 8: the seven pages. Frame 2 is taken right after `expand` | Drawer at its open position; that page's controls show; the strip marks the same page; the chevron points down |
    | 9: right after the explicit `collapse`, before anything else | Drawer collapsed, no page shows, the macros and controls beneath it show again, the chevron points up |
    | 10: `drawer.handle` highlighted, still collapsed | As 9, plus the outline |
    | 11 to 14, after the second `expand`: `page.body`, `body.body_drive`, `macros.macro_dream` and the constellation highlighted | Drawer open; one `#40E0FF` outline on the named element and nowhere else; the constellation's ends at the drawer's top edge |
    | 15 to 17: the menus `body.body_material` and `header.global_polyphony`, the tooltip of `fx.fx_delay_feedback` | Drawn in the colours `panel`, `text` and `accent` and in `label-font`; inside the frame; nothing shows through |
    | 18: the preset browser | Open, above everything else |
    | 19: right after the reset | As 1; no overlay, menu, tooltip or browser left |

**Audio and threads (add. §14.4)**
- **SC-030.** `Seraphis_PresentationChangesNoParameter`: a sweep of every action of every element in both drawer positions,
  plus a refused one for each unsupported action. Every parameter has the same normalized value before and after, the
  component state bytes are equal, the host records 0 edits, and `editMessageSendCountForTest()` has not risen since the
  editor opened. [FR-004, FR-024, FR-043]
- **SC-031.** `Seraphis_PresentationThreads`: 1,000 operations, expand and collapse among them, from a second thread while a
  third runs `process()` with notes and automation. All complete; 0 view changes off the UI thread; the audio thread takes
  a presentation lock 0 times; seeded negatives show that both counters can count. 20 parameters changed by the host
  meanwhile show their new values in their views. Not a timing case: `process()` does not change. [FR-047, FR-048]
  - At least 20 cloud frames with rising `sequence` numbers are delivered to the controller at intervals **while the 1,000
    operations run**, and one more after the last. After each delivery and one tick of the constellation's own timer, its
    current frame has that number and it has asked for a redraw (`invalidCountForTest`, `cloud_view.h:147`).

**Nothing else moved**
- **SC-032.** OFF tree, `build/windows-x64-release`: `node tools/run-gate.js --base <phase base> --share 4 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' seraphis_tests`,
  run through the wrapper of FR-053, is green, and the shard logs show that `Seraphis_PresetStatePaths` and
  `Seraphis_ProcessAllocatesNothing` ran. The only existing test changed is the roster test, as FR-057 says. The ON tree
  passes the same filter with the same two cases. [FR-001, FR-002, FR-004, FR-057]
- **SC-033.** ON and OFF sound alike: `Seraphis_BlockRate_ReferenceFingerprint`, run by name in each tree, and
  `node tools/compare-block-rate-fingerprints.js <off.csv> <on.csv>` exits 0. It compares with tolerances. [FR-004]
- **SC-034.** These exit 0 and no baseline file grows: `lint-presentation-api-guard.js`, `lint-plugin-editor-baseline.js`,
  `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-option-menu-popup.js`,
  `lint-process-allocation-probe.js`, `lint-block-rate-probe.js`. The commits of this phase change nothing in
  `plugins/seraphis/resources/`, `src/processor/`, `src/parameters/`, `src/preset/`, `src/engine/`, `src/update/`,
  `src/plugin_ids.h`, `src/ui/drawer_container.*`, `tests/block_rate_baseline.txt`, `plugins/profundum/`,
  `plugins/shared/src/`, `dsp/`, `apps/krate-demo/` outside `src/engine/` and `tests/` (FR-063), `MANUAL.md`,
  `CHANGELOG.md` and `version.json`. Outside `apps/krate-demo/` the check takes the whole diff from the phase base,
  whatever the commits are called. Inside `apps/krate-demo/` it leaves out the commits that name another phase and not this
  one, because Phase 16 is built on the same branch (plan PD13). [FR-001, FR-003, FR-004, FR-056, FR-063]
- **SC-035.** Zero compiler warnings in both trees (`tools/check-build-warnings.js`). In each tree the log comes from a
  capped build of `seraphis_tests` after the object folders of `seraphis_tests` and `seraphis_core` were removed, because an
  incremental log shows only what it compiled; the log must name `controller.cpp`.
  `./tools/run-clang-tidy.ps1 -Target seraphis -Base <phase base> -BuildDir build/windows-ninja -Jobs 4` is clean and
  analysed more than 0 files; that tree is configured ON with installs OFF, so it sees the guarded code.
- **SC-036.** Lane B13: `check-presentation-absent.js` exits 1 on the ON bundle, the positive control; pluginval at
  strictness 5 exits 0 on it; nothing was installed. [FR-002, FR-005]
- **SC-037.** Lane U13: the check exits 0 on the OFF bundle; pluginval at strictness 5 exits 0 on it; the screenshots
  rendered by the OFF build and by the ON build are pixel-equal, tolerance 0, to a render of the phase base. All renders go
  to scratch folders with `--out`; nothing under `plugins/seraphis/images/` is written. [FR-001, FR-002]
  - **The three renders are made back to back in one run of the lane.** The base render comes from `seraphis_tests` built
    OFF in a checkout of its own of the phase base commit. Reason: Phase 11 rendered its base hours earlier, and the
    unchanged code then differed from it in 18 of 19 images for a cause that is not known
    (`specs/krate-demo-phase11/evidence/records/u11-diagnosis.md`). So this phase makes no early base render.
  - The base is rendered a second time at the end of the run. If the two base renders differ, the machine changed the
    pixels: the run exits 2, proves nothing and is repeated. If they are equal, any other difference is a red.
- **SC-038.** CI, on the roadmap pull request: `demo-ci.yml` job `native-windows` is green with FR-058's steps, and `ci.yml`
  job `build-windows` finds no presentation code in `Seraphis.vst3`. Status until then: PENDING-CI. [FR-058]
- **SC-039.** Every presentation case ends with the check that the seeded update state is byte-equal and the redirected
  folder holds no other file. Seeded negatives: a changed seed and an extra file. [FR-053]
- **SC-040.** A `node --test` file under `specs/krate-demo-phase13/evidence/` checks sources and documents, each rule with a
  seeded negative. [FR-001, FR-003, FR-006, FR-018, FR-019, FR-046, FR-054 to FR-062]
  - With the option OFF nothing of the product changed: for each file under `plugins/seraphis/src/` that exists at the
    phase base, the text left when the `KRATE_PRESENTATION_API` blocks are resolved as OFF equals the phase base's text,
    comments and white space ignored.
  - No guarded file under `plugins/seraphis/src/` names a Win32 header or type or calls `IPlatformFrame::showTooltip`; none
    includes a Profundum or fixture header; no product file calls the test seams.
  - Of the presentation tests, one helper includes `windows.h`, for the parent window. It neither calls `ShowWindow` nor
    passes `WS_VISIBLE`. No presentation test names `SendInput` or posts a window message. Only the session class creates a
    controller or an editor. The conformance checks include no Seraphis header.
  - Appendix A of this file and the committed listing agree in both directions.
  - `identifier-review.md` covers exactly the listing's identifiers and Appendix A's parameter IDs, with a passed verdict
    for each checklist line.
  - Each "Proved by" entry of FR-054 names an existing Seraphis case; `v1.lock.json` has no diff.
  - `compliance.md` holds every statement of FR-055 and every follow-up of FR-060. `plugins/seraphis/CLAUDE.md` names the
    option and the amended roster.
  - The Phase 18 section of the roadmap names Appendix A of this spec as the source of the sidecar's parameter IDs, and
    names the seven page IDs. The roadmap's line on page and tab selection (:1370) carries the note of FR-062.
  - No commit after the closing commit edits an existing listing file, or changes the listing without adding the next
    revision's file.

**The recording engine, the VSTGUI faults and the earlier lanes**
- **SC-041.** Vitest, in `apps/krate-demo/tests/unit/`, written first and recorded red on the unchanged engine. [FR-063]
  - In a collapsed panel, `clear_all_highlights` and `reset_presentation_state` that only remove the highlight of an
    element inside it give no `visibleChanges` entry, also for an element two levels below the panel, and also when the
    change arrives through `resync`.
  - Each of these still gives an entry: the same removal with the panel expanded; removing the panel's own highlight or
    that of an element outside any panel; adding a highlight; an operation that removes a hidden highlight and also
    changes something that counts today.
  - `npm run typecheck`, `npm run lint` and the engine's Vitest cases exit 0.
- **SC-042.** After the build, lanes B10, C10, B11 (FR-065), B12 and C12 each exit 0 by their own scripts, and each record
  names a HEAD that holds the change of FR-063. Until then the status is `pending-lane`. [FR-065]
- **SC-043.** `plan.md` states for each of the two faults of FR-064 whether Seraphis has it, with the code. For each fault
  it has, a case in `seraphis_tests` (ON) fails without the repair: for (1) after an API `select` the strip, rendered
  offscreen, draws the new segment and not the old one; for (2) the offscreen render of an open menu shows the background
  colour `panel` within 8 of 255. Where (2) is repaired with alpha 254, SC-024 compares the background's red, green and
  blue with `panel` and expects alpha 254. SC-032, SC-034 and SC-037 show that the published build did not change.
  [FR-064, FR-029, FR-042]

## Lanes that need the user or the main loop

No agent runs any of these, and none is in a gate. Each lane of this phase has a script under `specs/krate-demo-phase13/evidence/`, an entry
in `evidence/lanes.md` and a record under `evidence/records/`. A script exits 0 when it passed, 1 when a check failed and 2
when a precondition is missing.

| Lane | Who | First | What is run | Record |
|---|---|---|---|---|
| A13 | main loop | Nothing else running; `build-asan` is ON with both install switches OFF | Capped Release build of `seraphis_tests` with `/Zi`, then the `[presentation][lifecycle]` cases through `run-gate.js` | `records/lane-a13/` (SC-028) |
| B13 | main loop | Nothing else running; the script checks that both install switches of `build/krate-demo-probes` are OFF | Capped build of `Seraphis` and `krate_demo_host` in that tree; the bundle check; `tools/pluginval.exe --strictness-level 5` on the ON bundle by path, with a redirected profile | `records/lane-b13/` (SC-036) |
| W13 | main loop, on the user's unlocked desktop, unattended | B13 passed for HEAD; notifications off; FFmpeg with `ddagrab`; `npm ci` done in `apps/krate-demo` | The two host sessions of SC-029, with no project and no sidecar | `records/lane-w13/`: `result.json`, the event log, frames, `judgement.md` (SC-029) |
| U13 | main loop, after the user's step | **The user unloads Seraphis from every host.** This build installs into the system VST3 folder and the preset folder. The script needs `--plugin-unloaded` | Capped build of `seraphis_tests` in a checkout of the phase base (OFF, both install switches OFF, no bundle target), then of `Seraphis` and `seraphis_tests` in `build/windows-x64-release` (OFF) and of `seraphis_tests` in `build/krate-demo-probes` (ON); the bundle check; pluginval at strictness 5; then, with no build in between, the screenshots of base, OFF, ON and base again through `node tools/gen-screenshots.js seraphis --no-build --out <scratch>/...`, and the pixel compare | `records/lane-u13/`: the phase base, HEAD, a row per image (SC-037) |
| B10, C10 (Phase 10), B11 (Phase 11), B12, C12 (Phase 12) | main loop; C10 and C12 need a desktop session the user has agreed to | The code of this phase is committed; each lane's own preconditions; run in this order | The earlier phases' own lane scripts, unchanged | their own `records/` folders (SC-042) |
| CI | **user** | The user opens the one roadmap pull request into `main` | `native-windows`, `build-windows` | job log lines in `compliance.md` (SC-038) |

Order: the code, A13, B13, W13, U13, then B10, C10, B11, B12 and C12, then CI. The OFF gate of SC-032, the fingerprints of SC-033 and the two builds of SC-035
build no bundle and install nothing, so an agent may run them, one at a time; `evidence/off-tree.mjs` does them in one go,
as Phase 11's lane O11 did. Not needed: an authoring trial, voice files, and the CPU lane (`process()` does not change).

## Contracts

| Schema | Version | Change here | Writer | Reader | Where the version is checked |
|---|---|---|---|---|---|
| Presentation API types and wire (`urn:krate-demo:presentation:v1:*`) | 1.0 | none; `v1.lock.json` stays equal | Seraphis' provider through the shared codec | the demo host; the tests | `negotiate_presentation_version` |
| Seraphis' presentation schema (the element list) | `schemaRevision` 1, `schemaGeneration` 1 | new | Seraphis | hosts; from Phase 18 the catalog snapshot | the request guards (SC-004); Phase 12's comparison with the live plugin |
| Seraphis' semantic parameter IDs (Appendix A) | part of the listing above | new | this spec | Phase 18's sidecar | SC-003 here; Phase 12 FR-019 when the sidecar exists |

The demo-file schema, the catalog schema and the host protocol do not change, so `FORMAT.md` does not change.

## Safety

- **Where plugins are loaded from.** Tests build the controller in process. Lanes load
  `build/krate-demo-probes/VST3/Release/Seraphis.vst3` by explicit path, or the OFF bundle in its own tree. Never a system
  VST3 folder; `openHostSession` refuses one itself (`adapter.ts:704`).
- **Installing.** Only U13 installs, after the user has unloaded the plugin. A13 and B13 check the install switches first.
- **Settings.** FR-053: redirected and seeded, so no test starts an update check, contacts the server or touches the user's
  files. Lanes redirect the profile too. The zoom is set by a seed in the redirected profile, never in the user's.
- **Files written.** Tests write to a temporary folder, lane scratch goes to `F:/tmp/krate-demo-phase13/`, records go to the
  evidence folder. The screenshot tool always runs with `--out`.
- **Stopping.** W13 ends the host through the session's own shutdown, which ends notes and the process, with the session's
  kill as the fallback. No test or lane plays through an audio device. SC-031 ends its notes before it stops its loop.
- **Never:** simulated mouse or keyboard input, a shown window in a gate, a write to ProgramData, a system plug-in folder or
  the user's settings outside U13, or a build of the bundle target by an agent.
- **Coordinates.** No response, event or error holds one. Rectangles stay inside the plugin.

## Edge cases

| Case | Behaviour |
|---|---|
| Unknown element name, or a parameter ID used as one (`cloud.richness`) | `unknown_element`; nothing changes |
| Element on a page that is not selected | `element_unavailable`; the plugin does not change the page by itself |
| Element on the selected page while the drawer is collapsed | `element_not_shown`; the plugin does not open the drawer by itself |
| A macro ring or edit control under the open drawer | `element_not_shown`; the host collapses the drawer first; its description says so |
| `highlight` on one page tab while the drawer is collapsed | The plugin accepts it. A demo file cannot ask for it: the validator refuses it (DS3) |
| The same `highlight` again on an element that holds it but does not show | No-op success (FR-037) |
| A highlight in the collapsed drawer is cleared during a recording | One state event, no pixel changes; the engine expects no change (FR-063) |
| The highlight of one of the six covered controls is cleared while the drawer is open | One state event, no pixel changes; the take can fail with `ui_not_updating` (DS10) |
| The user clicks the handle while a drawer menu is open | The menu closes and takes the click; the drawer stays open (FR-026) |
| `expand` on an open drawer | Succeeds, no state event |
| `expand` and `collapse` sent at once | Both run in order; each completes at its own rectangle |
| The user closes the drawer during a run | The state says so one drain later, without an `operationId`; Phase 12's host treats it as an unexpected change |
| The user clicks a tab while the drawer is collapsed | It opens, as today; both changes are reported |
| Action during a user's knob drag or partial drag | It runs; the gesture and its edits are untouched |
| The user picks a menu row and a collapse arrives at once | The pick is applied with its one edit, then the menu closes, then the drawer moves |
| Edit mode is on | No presentation request changes it; the constellation can still be highlighted |
| Zoom or content scale changed with a highlight or tooltip shown | Both stay on their element |
| Preset loaded while something is highlighted | The highlight stays; the knobs move |
| Editor closed during a run, or controller terminated with its editor open | FR-049, FR-052 |
| Two editors on one controller | FR-051 |
| Contract version the plugin does not know | Refused at negotiation |
| OFF build in a host that wants presentation | `kNoInterface`; a parameter-and-MIDI demo still runs |
| Plugin crash or hang | Contained by the demo host (Phase 5) |
| Stale demo file, ramp on a non-automatable parameter, recorder not running, voice file, catalog mismatch | Not reached; Phases 7, 9, 12, 14 and 18 |

## New components

Names are proposals; the plan may change them within the folders FR-001 allows.

| File | Purpose |
|---|---|
| `plugins/seraphis/src/controller/presentation_schema.{h,cpp}` | The element table and the schema built from it |
| `plugins/seraphis/src/controller/presentation_provider.{h,cpp}` | `IPresentationProvider`: checks, queue, snapshot, records, events |
| `plugins/seraphis/src/ui/presentation_bindings.{h,cpp}` | Finds each row's view; live rectangles and shown parts |
| `plugins/seraphis/src/ui/presentation_overlays.{h,cpp}` | The highlight and tooltip views (FR-057) |
| `plugins/seraphis/src/ui/presentation_menus.{h,cpp}` | Menu listener, open and close |
| `plugins/seraphis/tests/unit/presentation/` | The cases of this spec; the conformance checks in a file of their own; the session class; the never-shown parent window |
| `plugins/seraphis/tests/data/presentation-schema.r1.txt` | The committed listing |
| `specs/krate-demo-phase13/evidence/` | `lane-{a13,b13,w13,u13}*.mjs`, `off-tree.mjs`, `lanes.md`, `test-profile.mjs`, `identifier-review.md`, the source and document check, `records/` with `start.md` (the phase base) |

## Review notes

For the challenge step. Each point is decided above; these are the places where a decision could be wrong.
1. **DS7: `select` does not open the drawer.** This differs from the plugin's own click, from Phase 11, where a select does
   what a click does, and from roadmap :1370. A demo that only selects a page of a collapsed drawer shows no change apart
   from the strip. Phase 12's validator already refuses such a file. Decided: "Clarifications", Q5.
2. **DS9: `element_not_shown` at run time.** The validator cannot see from the schema that Gravity, Dissolve, Entropy, Edit,
   Blend and Tilt are covered while the drawer is open. A demo file that highlights one of them then passes validation and
   fails in the run, against the intent of ruling S4. The alternatives are worse: reporting success for something nobody
   sees, or a change of the frozen contract. The one channel that reaches the author beforehand is the element's
   description, which the catalog copies from this schema, so FR-017 writes the warning there now. A validator rule is a
   follow-up (FR-060).
3. **DS4: this phase names Seraphis' 107 parameters** before Phase 18 writes their metadata. Changing an ID later means a new
   `schemaRevision`. The review of FR-019 covers them for that reason. Two names differ from the title on purpose: the
   morph states are `state_a` to `state_d`, because the editor calls the slots A to D, and the envelope stages are
   `stage_one` and `stage_two`, because "Env Stage 0" is the first one. Decided: "Clarifications", Q4.
4. **DS11 changes an existing test** that says it may only be changed by a spec amendment. The product assertions stay.
5. **DS12, an existing quirk of the published plugin:** after either of two editors closes, the handle, the tabs, the
   Presets button and the EDIT toggle of the other one do nothing (`controller.cpp:407-428`, :457-508), and its open preset
   browser has been closed. While both are open, the first one's handle and tabs move the second one's drawer. It is not
   repaired here, because that would change code that every published build runs, for a case the demo host never reaches: it
   opens one editor. The API works on the served editor all the same (FR-051), and the repair is a follow-up (FR-060).
6. **CI time.** `native-windows` gains a second plugin and a second test executable within the same 60-minute limit. If it
   does not fit, the pull request shows it, and splitting the job is a follow-up.
7. **Counts** were taken from `editor.uidesc` at `17e9a0e72` by script. SC-002 is what keeps them true.
8. **Two existing quirks of the published editor, not changed here:** after a tab click opens the drawer, the handle's
   chevron still points up; and after the preset browser was closed by its own button, the Presets button needs two
   clicks. FR-025 and FR-032 make sure that the API is not affected by either.
9. **DS10: a highlight that is not drawn stays in the state.** Clearing it when the drawer moves would avoid the failed take
   described in DS10, but `FORMAT.md:651` and Phase 12 FR-068 promise authors that collapsing a panel ends no highlight.
   The spec keeps the promise, closes the collapse case in the engine (FR-063) and records the remaining limit.

## Appendix A: parameters and their elements

All 107 parameters and 110 parameter-bound views, from `plugin_ids.h`, `src/parameters/*.h` and `editor.uidesc`. The title
is the element's label. A row with two elements has one view in the header and one on a page. The area gives the parent:
`header` and `macros` have none; every other area is the drawer page of the same name (`cloud` → `page.cloud`).

| VST ID | Title | Semantic parameter ID | Element | Type |
|---|---|---|---|---|
| 0 | Master Gain | `global.master_gain` | `header.global_master_gain` | control |
| 1 | Polyphony | `global.polyphony` | `header.global_polyphony` | popup |
| 2 | Soft Limit | `global.soft_limit` | `header.global_soft_limit` | control |
| 3 | Seed | `global.seed` | `header.global_seed` | popup |
| 100 | Dream | `macro.dream` | `macros.macro_dream` | control |
| 101 | Bloom | `macro.bloom` | `macros.macro_bloom` | control |
| 102 | Dissolve | `macro.dissolve` | `macros.macro_dissolve` | control |
| 103 | Gravity | `macro.gravity` | `macros.macro_gravity` | control |
| 104 | Entropy | `macro.entropy` | `macros.macro_entropy` | control |
| 200 | Cloud Richness | `cloud.richness` | `cloud.cloud_richness` | control |
| 201 | Cloud Inharmonicity | `cloud.inharmonicity` | `cloud.cloud_inharmonicity` | control |
| 202 | Cloud Tilt | `cloud.tilt` | `cloud.cloud_tilt` | control |
| 203 | Cloud Mutation | `cloud.mutation` | `cloud.cloud_mutation` | control |
| 204 | Cloud Gravity | `cloud.gravity` | `cloud.cloud_gravity` | control |
| 205 | Cloud Drift Depth | `cloud.drift_depth` | `cloud.cloud_drift_depth` | control |
| 206 | Cloud Drift Smoothness | `cloud.drift_smoothness` | `cloud.cloud_drift_smoothness` | control |
| 207 | Cloud Stereo Spread | `cloud.stereo_spread` | `cloud.cloud_stereo_spread` | control |
| 208 | Cloud Attack | `cloud.attack` | `cloud.cloud_attack` | control |
| 209 | Cloud Decay | `cloud.decay` | `cloud.cloud_decay` | control |
| 210 | Cloud Env Offset Spread | `cloud.env_offset_spread` | `cloud.cloud_env_offset_spread` | control |
| 400 | Morph Entropy | `morph.entropy` | `morph.morph_entropy` | control |
| 401 | Morph Bloom | `morph.bloom` | `morph.morph_bloom` | control |
| 402 | Morph Position | `morph.position` | `morph.morph_position` | control |
| 403 | Morph Travel Mode | `morph.travel_mode` | `morph.morph_travel_mode` | popup |
| 404 | Morph Travel Rate | `morph.travel_rate` | `morph.morph_travel_rate` | control |
| 405 | Morph Sync | `morph.sync` | `morph.morph_sync` | control |
| 406 | Morph Sync Note | `morph.sync_note` | `morph.morph_sync_note` | popup |
| 407 | Morph Waypoint Interval | `morph.waypoint_interval` | `morph.morph_waypoint_interval` | control |
| 408 | Morph State Count | `morph.state_count` | `morph.morph_state_count` | popup |
| 409 | Morph State 1 | `morph.state_a` | `morph.morph_state_a` | popup |
| 410 | Morph State 2 | `morph.state_b` | `morph.morph_state_b` | popup |
| 411 | Morph State 3 | `morph.state_c` | `morph.morph_state_c` | popup |
| 412 | Morph State 4 | `morph.state_d` | `morph.morph_state_d` | popup |
| 600 | Spatial Depth | `life.spatial_depth` | `life_env.life_spatial_depth` | control |
| 601 | Spatial Rate | `life.spatial_rate` | `life_env.life_spatial_rate` | control |
| 602 | Spatial Coupling | `life.spatial_coupling` | `life_env.life_spatial_coupling` | control |
| 603 | Spatial Growth | `life.spatial_growth` | `life_env.life_spatial_growth` | control |
| 604 | Voice Width | `life.voice_width` | `life_env.life_voice_width` | control |
| 700 | Envelope Mode | `env.mode` | `life_env.env_mode` | popup |
| 701 | Growth Duration | `env.growth_duration` | `life_env.env_growth_duration` | control |
| 702 | Env Stage 0 | `env.stage_one` | `life_env.env_stage_one` | control |
| 703 | Env Stage 1 | `env.stage_two` | `life_env.env_stage_two` | control |
| 704 | Env Release | `env.release` | `life_env.env_release` | control |
| 800 | Body Material | `body.material` | `body.body_material` | popup |
| 801 | Body Resonance | `body.resonance` | `body.body_resonance` | control |
| 802 | Body Damping | `body.damping` | `body.body_damping` | control |
| 803 | Body Key Tracking | `body.key_tracking` | `body.body_key_tracking` | control |
| 804 | Body Drive | `body.drive` | `body.body_drive` | control |
| 805 | Body Mix | `body.mix` | `body.body_mix` | control |
| 806 | Body Cloud Mix | `body.cloud_mix` | `body.body_cloud_mix` | control |
| 807 | Body Cloud Decay | `body.cloud_decay` | `body.body_cloud_decay` | control |
| 808 | Body Cloud Size | `body.cloud_size` | `body.body_cloud_size` | control |
| 809 | Body Cloud Damping | `body.cloud_damping` | `body.body_cloud_damping` | control |
| 810 | Body Width | `body.width` | `body.body_width` | control |
| 811 | Body Input AGC | `body.input_agc` | `body.body_input_agc` | control |
| 812 | Body Resonator Bypass | `body.resonator_bypass` | `body.body_resonator_bypass` | control |
| 1000 | Atmos Level | `atmos.level` | `atmos.atmos_level` | control |
| 1001 | Atmos Blur | `atmos.blur` | `atmos.atmos_blur` | control |
| 1002 | Atmos Density | `atmos.density` | `atmos.atmos_density` | control |
| 1003 | Atmos Grain Size | `atmos.grain_size` | `atmos.atmos_grain_size` | control |
| 1004 | Atmos Drift Depth | `atmos.drift_depth` | `atmos.atmos_drift_depth` | control |
| 1005 | Atmos Pan Spread | `atmos.pan_spread` | `atmos.atmos_pan_spread` | control |
| 1006 | Atmos Decorrelation | `atmos.decorrelation` | `atmos.atmos_decorrelation` | control |
| 1007 | Atmos Freeze Mix | `atmos.freeze_mix` | `atmos.atmos_freeze_mix` | control |
| 1008 | Atmos Freeze | `atmos.freeze` | `header.atmos_freeze`, `atmos.atmos_freeze` | control |
| 1009 | Atmos Drift Smoothness | `atmos.drift_smoothness` | `atmos.atmos_drift_smoothness` | control |
| 1010 | Atmos Drift Range | `atmos.drift_range` | `atmos.atmos_drift_range` | control |
| 1011 | Atmos Jitter | `atmos.jitter` | `atmos.atmos_jitter` | control |
| 1012 | Atmos Position | `atmos.position` | `atmos.atmos_position` | control |
| 1013 | Atmos Position Spread | `atmos.position_spread` | `atmos.atmos_position_spread` | control |
| 1014 | Atmos Pitch | `atmos.pitch` | `atmos.atmos_pitch` | control |
| 1015 | Atmos Pitch Spread | `atmos.pitch_spread` | `atmos.atmos_pitch_spread` | control |
| 1016 | Atmos Grain Envelope | `atmos.grain_envelope` | `atmos.atmos_grain_envelope` | popup |
| 1200 | Aether Mix | `aether.mix` | `aether.aether_mix` | control |
| 1201 | Aether Size | `aether.size` | `aether.aether_size` | control |
| 1202 | Aether Density | `aether.density` | `aether.aether_density` | control |
| 1203 | Aether Decay | `aether.decay` | `aether.aether_decay` | control |
| 1204 | Aether Freeze | `aether.freeze` | `header.aether_freeze`, `aether.aether_freeze` | control |
| 1205 | Aether Dimensionality | `aether.dimensionality` | `aether.aether_dimensionality` | control |
| 1206 | Aether Damping | `aether.damping` | `aether.aether_damping` | control |
| 1207 | Aether Pre-Delay | `aether.pre_delay` | `aether.aether_pre_delay` | control |
| 1208 | Aether Mod Depth | `aether.mod_depth` | `aether.aether_mod_depth` | control |
| 1209 | Aether Mod Smoothness | `aether.mod_smoothness` | `aether.aether_mod_smoothness` | control |
| 1210 | Aether Shimmer Octave | `aether.shimmer_octave` | `aether.aether_shimmer_octave` | control |
| 1211 | Aether Shimmer Fifth | `aether.shimmer_fifth` | `aether.aether_shimmer_fifth` | control |
| 1212 | Aether Bloom Send | `aether.bloom_send` | `aether.aether_bloom_send` | control |
| 1213 | Aether Bloom Decay | `aether.bloom_decay` | `aether.aether_bloom_decay` | control |
| 1214 | Aether Spectral Diffusion | `aether.spectral_diffusion` | `aether.aether_spectral_diffusion` | control |
| 1215 | Aether Size Breath | `aether.size_breath` | `aether.aether_size_breath` | control |
| 1216 | Aether Tide Depth | `aether.tide_depth` | `aether.aether_tide_depth` | control |
| 1217 | Aether Width | `aether.width` | `aether.aether_width` | control |
| 1400 | FX Saturation | `fx.saturation` | `fx.fx_saturation` | control |
| 1410 | Delay Mix | `fx.delay_mix` | `fx.fx_delay_mix` | control |
| 1411 | Delay Time | `fx.delay_time` | `fx.fx_delay_time` | control |
| 1412 | Delay Spread | `fx.delay_spread` | `fx.fx_delay_spread` | control |
| 1413 | Delay Spread Dir | `fx.delay_spread_direction` | `fx.fx_delay_spread_direction` | popup |
| 1414 | Delay Feedback | `fx.delay_feedback` | `fx.fx_delay_feedback` | control |
| 1415 | Delay Tilt | `fx.delay_tilt` | `fx.fx_delay_tilt` | control |
| 1416 | Delay Diffusion | `fx.delay_diffusion` | `fx.fx_delay_diffusion` | control |
| 1417 | Delay Width | `fx.delay_width` | `fx.fx_delay_width` | control |
| 1418 | Delay Sync | `fx.delay_sync` | `fx.fx_delay_sync` | control |
| 1419 | Delay Sync Note | `fx.delay_sync_note` | `fx.fx_delay_sync_note` | popup |
| 1430 | Spectral Freeze | `fx.spectral_freeze` | `header.fx_spectral_freeze`, `fx.fx_spectral_freeze` | control |
| 1440 | Stereo Width | `fx.stereo_width` | `fx.fx_stereo_width` | control |
| 1441 | Wander Depth | `fx.wander_depth` | `fx.fx_wander_depth` | control |
| 1442 | Wander Rate | `fx.wander_rate` | `fx.fx_wander_rate` | control |
| 1443 | Azimuth Depth | `fx.azimuth_depth` | `fx.fx_azimuth_depth` | control |
