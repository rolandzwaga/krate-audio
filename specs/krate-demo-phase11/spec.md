# Feature Specification: Krate Demo Phase 11: Presentation API Reference Implementation (Profundum)

**Spec slug:** `krate-demo-phase11`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 11 (lines 1340-1401). Decisions log R-OPT (the optional Windows-only
build), D7 (popups, tooltips and highlights in the plugin frame), Q11 (panel expansion waits for Phase 13), S1 (no AI
inside). Research rows R11 (which actions need GUI control) and R12. The ten mandatory design principles (add. §16).
Dependency Graph: Phase 11 needs 3 and 6.
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §8 (:494-517), §20 presentation control
(:998-1001), addendum §3.3 (:1294), §4 to §8.2 (:1326-1666), §12 (:1811), §13 (:1828-1851), §14.1 to §14.4
(:1857-1894), §14.6 (:1908), §15 Phase C (:1948-1961), §16 (:1984-1999).
**Contract implemented:** `specs/krate-demo/contracts/presentation-api.md`, version 1.0, frozen in Phase 3. This phase
implements it and does not change it. Below, "contract" means that file.
**Depends on:**
- Phase 3: the contract header, the wire codec and the VST3 transport (`plugins/shared/src/presentation/`), the CMake
  option and the two guards (FR-110 to FR-118), the fixture plugin as the pattern to follow.
- Phase 6: the semantic parameter IDs in `plugins/profundum/demo/metadata.json`.

**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
The application contains no AI.
**Date:** 2026-12-25. Verified against `feat/krate-demo` at `7de2bdfed`.

---

## Overview

Phase 11 makes Profundum the first product plugin that implements the Presentation API. A host that loads the
presentation build of Profundum can ask it, by name, to show a page, open a menu, show a tooltip or highlight a
control, and can read back what the editor really shows.

**What exists afterwards**
- With `KRATE_PRESENTATION_API` ON, Profundum's edit controller answers `IPresentationTransport`. It serves the eleven
  operations of contract v1: discovery, schema, state, actions, operation tracking, reset, and capture / restore.
- The schema names 275 elements: 5 tabs, 14 sections, 96 controls, 14 popups, 18 regions and 128 tooltips.
- Profundum draws highlights, API tooltips and API menus itself, inside its own frame, at every zoom step and content
  scale.
- `profundum_tests` holds the first version of the conformance probe, which Phase 17 generalises.

**What does not change**
- With the option OFF, which is every published build, Profundum is the plugin it is today and holds no presentation
  code.
- With the option ON it has the same parameters, the same state bytes, the same presets and the same sound.
- Three editor behaviours differ in the ON build only. The contract requires two: option menus are drawn inside the
  frame (DS5), and a reopened editor starts on MAIN / SECTIONS (DS7). The third follows from the first: the SDK's
  right-click menu is drawn inside the frame too, because the menu theme applies to the whole frame (plan PD16).

## Scope

In scope:
1. The Profundum provider: schema, capabilities, lifecycle status, state, the four mutating operations, cancellation,
   operation records, events.
2. The highlight renderer, the in-frame tooltip and the in-frame option menus.
3. The transport on Profundum's controller, and the CMake wiring that links it only when the option is ON.
4. Test cases in `profundum_tests`, among them a first version of the conformance probe.
5. The proofs that the OFF build holds nothing of it and that the ON and OFF builds sound alike.
6. The follow-ups in existing files that an ON Profundum makes necessary (FR-047 to FR-050).

Non-goals:
- Host protocol, orchestrator, catalog, validator or demo-file work: Phase 12.
- `expand`, `collapse` and `scroll_to`: Profundum has no expandable panel and no scroll container (contract,
  "Profundum"; Q11). They are reported as unsupported here. Phase 13 implements panel expansion on Seraphis.
- Any other plugin (Phases 13 and 19), a shared provider base class, `tests/test_helpers/presentation_conformance_probe.h`,
  `tools/lint-plugin-presentation.js` or an implementer's guide (Phase 17).
- A change to the contract header, the wire schemas, `v1.lock.json`, the demo-file schema or `FORMAT.md`.
- Compare, Copy A→B / B→A, endpoint-name edits, a parameter value, the editor zoom, the update check or a preset load as
  a presentation action (contract, "What is never a presentation action", FR-091 of Phase 2).
- Presentation code on macOS, on Linux or in a published plugin (R-OPT).

## Decisions this spec makes (DS)

- **DS1, a declared table, checked against the live editor.**
  - The roadmap says the schema "is built from the live editor ... plus a small structured table" and allows either
    source (:1366-1369). The contract is narrower: `get_presentation_schema` is answered with or without an editor, and
    two calls with equal revision and generation return equal documents (contract, "Element metadata", FR-011). A walk
    over live views cannot answer before the first editor exists.
  - So the element list is a structured table in guarded C++ code. The live editor is the check: when an editor opens,
    each row binds to its view, and a test fails unless the table and the live tree match one to one in both directions
    (SC-002). That keeps the roadmap's requirement: "the schema reflects the actual capabilities of the running plugin".
- **DS2, how a row finds its view.** A row names (a) the `uidesc-label` of the nearest labelled ancestor, (b) the
  control tag, session tag, custom view name or `uidesc-label` of the view, and (c) its view class.
  - The triple is unique in today's `editor.uidesc`. The class is needed four times: the NotePortamento, MorphPosition
    and MorphModAmount readouts beside their controls, and the ADSRDisplay beside the Attack ring.
  - No change to `editor.uidesc` is needed. If the plan finds one, it is an XSLT transform.
  - None of these keys ever leaves the plugin.
  - A tab element has no view of its own: it is one segment of a strip. Its rectangle is the strip's view rectangle
    divided by the number of segments. `Segment::rect` is not used, because it stays empty until the strip is attached
    (`csegmentbutton.cpp:533-535`).
- **DS3, one element per view.** 91 parameters are bound to 109 views, because 14 of them appear more than once. Each
  view is its own element with its own parent; copies share `relatedParameters`.
  - The 13 option menus are `popup` elements that carry `relatedParameters`. They are not also `control` elements: a
    `popup` may already be highlighted, and a second element for one view would make two names for one thing.
  - The other 96 bound views are `control` elements, the three readouts and the ADSRDisplay included.
- **DS4, 128 of the 129 tooltips.** The "Held at A" label (`editor.uidesc:265`) is hidden until the anchor lock dims its
  section (`panel_sub_controller.cpp:160-168`, :460). The contract derives `visible` from parents and tab selection
  only, so an element for that label would report visible while nothing shows. It is not exposed, nor is its tooltip.
  The contract allows this: "the plugin exposes only the tooltips it chooses" ("Element types").
- **DS5, menus use VSTGUI's generic in-frame menu, for mouse use too.** This is contract rule FR-101. In `didOpen` the
  controller calls `setupGenericOptionMenu(true)` on `frame->getPlatformFrame()`, and only when that pointer is not
  null, as Iterum does (`plugins/iterum/src/controller/controller.cpp:855-871`). It applies to the ON build only.
  - In a host the platform frame exists by then: `VST3Editor::open` opens the frame before it calls `didOpen`
    (`vst3editor.cpp:1359`, :1365).
  - With a null parent there is none. `CFrame::open` returns false before it creates one (`cframe.cpp:206-216`), and
    `VST3Editor::open` ignores that result and calls `didOpen` anyway. Every existing headless editor case is in this
    state, so an unguarded call would crash them all.
- **DS6, how an open menu is closed without input.** `GenericOptionMenu` has no public close: `removeModalView` is
  private (`genericoptionmenu.h`; body `genericoptionmenu.cpp:615`), and the menu otherwise closes on a mouse or key
  event, which this project never simulates. The route is the frame's public modal-session API:
  - The menu's constructor calls `CFrame::beginModalViewSession` (`genericoptionmenu.cpp:582-603`). Ending that session
    removes the menu. The data source's `dbRemoved` (:111-118) then runs the menu's own completion, and the frame
    finishes the fade at once, because `CFrame::onViewRemoved` removes the view's animations (`cframe.cpp:1149-1173`)
    and an animation removed by `Animator::removeAnimations` still calls its done function (`animator.cpp:228-240`,
    :317-333).
  - `endModalViewSession` needs the session's identifier, which the menu keeps private. Identifiers come from a counter
    per frame (`cframe.cpp:1062`). An `IOptionMenuListener` gets `onOptionMenuPrePopup` before the menu is created, for
    API and mouse opens alike (`coptionmenu.cpp:490-501`, :532-540). There the plugin begins and ends an empty session
    and reads its identifier; the menu's is the next one.
  - The assumption is checked at every use. `endModalViewSession` returns false when the identifier is not the topmost
    session's (`cframe.cpp:1072-1088`), and the operation then ends `failed`. It never reports a close that did not
    happen.
  - Closing this way hands the menu's completion the result index −2 with a non-null menu (`ViewRemoved`,
    `genericoptionmenu.cpp:103`, :117). `COptionMenu::popup` would then send `beginEdit`, `valueChanged` and `endEdit`
    for the unchanged value. The listener's `onOptionMenuSetPopupResult` returns true for a negative index only, which
    stops that (`coptionmenu.cpp:544-576`), so a close sends the host no edit and a user's pick still does.
  - **A pick that is still fading must not be lost.** A pick sets the value only when the menu's 240 ms fade
    `OptionMenuDone` ends (`genericoptionmenu.cpp:615-643`). If the session is ended during that fade, `dbRemoved` adds
    a second animation of the same name. `Animator::addAnimation` first calls `removeAnimation`, which drops the first
    done function because `callDoneOnCancel` is false (`animator.cpp:264-276`, :296-314; `cview.h:368-371`), and the
    picked value is gone.
  - So every close first calls `removeAllAnimations()` on the menu's container, which is `CFrame::getModalView()`
    (`cframe.cpp:1003-1008`). `removeAnimations` keeps the done function, so a pending pick or dismissal finishes at
    once, with its value and its one edit. With nothing pending it does nothing: the fade-in runs on the container's
    child, not on the container (:545-554). The session is ended only if the menu is still there afterwards.
  - **Status of this route: read from source, not yet run.** The plan makes it the first thing proved, with SC-009 and
    SC-034 as the red tests. If it fails, the phase stops and reports. It does not fall back to simulated input, to a
    native menu or to a second menu widget.
- **DS7, a new editor starts in the default state, in the ON build only.** The contract requires it ("Editor
  destruction", FR-044). Profundum today keeps page and tab across close and reopen: `willClose` does not reset them
  (`controller.cpp:931-953`), and `Profundum_Editor_PageSwitch` asserts it (`editor_layout_test.cpp`, the
  "Close / reopen within the session" block, from :996).
  - In the ON build `willClose` returns both to 0. The published build keeps today's behaviour.
  - The test's reopen block states the ON expectation under `#if KRATE_PRESENTATION_API`. Its OFF assertions stay as
    they are.
- **DS8, tab identifiers equal the Phase 6 page identifiers.** `page.main`, `page.advanced`, `page.sections`,
  `page.modulation` and `page.settings` (`plugins/profundum/demo/metadata.json`, `pages`). Phase 12 can then join a
  catalog page to its tab without a mapping table.
- **DS9, sections follow the manual, not only the containers.** 14 sections (FR-012). Twelve have a labelled container.
  "Motion" and "Morph Modulation" share the container `tab-modulation` (`editor.uidesc:367`), so their rectangle is the
  smallest one that holds their child elements' views.
- **DS10, highlight limits.** One style, `demo_focus`; at most 8 highlights at once. The contract allows 1 to 32.
- **DS11, `schema_changed` is implemented and proved with a test seam.** Profundum's element list cannot change during a
  session, so no product action raises `schemaGeneration`. The roadmap still names six events (:1360), Phase 12 relies
  on this one to drop its cached schema (:1416), and nothing emits it today: the fixture builds only the other five
  (`fixture_provider.cpp:400`, :406, :410, :1084, :1086). So the provider has the code path that raises the generation
  and sends the event (FR-054), and SC-035 calls it through a test seam and reads the event from the real transport.
- **DS12, editor cases need a real frame.** The headless test editor passes a null parent
  (`tests/test_helpers/editor_lifecycle_harness.h:107`, :121), so its view tree is never attached. That state cannot
  prove a rectangle or a menu:
  - a view gets its parent and frame only in `CView::attached` (`cview.cpp:446-454`), so `translateToGlobal` has
    nothing to walk and `COptionMenu::popup` returns false (`coptionmenu.cpp:529-530`);
  - without an `IPlugFrame` every resize is refused (`vst3editor.cpp:628-631`) and the frame stays 0 × 0, so
    `frameDesignRect` is empty and the preset browser gets an empty rectangle;
  - a strip's segments have no rectangles (DS2).

  So **every presentation case that opens an editor uses the real frame**: a Win32 parent window that the test creates
  and never shows, plus a plug frame that accepts resizes (`StubPlugFrame`,
  `tests/test_helpers/editor_zoom_probe.h:65`). The one exception is SC-038, which proves the headless state itself.
  Nothing appears on the desktop, no input is sent, and no result may depend on where the mouse pointer is or on whether
  a mouse button is held. This frame is proved first, together with DS6. If a never-shown parent does not work, the
  phase stops and reports.
- **DS13, the first part of an identifier is the manual's area name.** Two views of one function need two names, because
  each view is one element (DS3): `bass_morph.compare` and `morph_behaviour.compare`. The prefix is the name that the
  editor and the manual give the area ("Bass Morph", "Morph Behaviour"), not a page, a tab, a column or a position. So
  moving an area to another page changes its `parent` and not its identifiers. FR-055 has this reviewed.
- **DS14, labels and descriptions reuse the Phase 6 text.** The sidecar already describes all 91 parameters and all 5 pages, in at
  most 342 characters. An element that stands for one parameter or one page carries that text word for word, and SC-003
  keeps the two equal. A second wording would drift. The label of an element that stands for one parameter is that
  parameter's sidecar `title` in the same way (FR-016).

## Clarifications

### Session 2026-12-25

Recommended answers, applied under the user's blanket approval of 2026-12-25 (not answered one by one).

- Q1: How does a still-pending `open` end when a later host request closes its menu? → A: The later request acts at once. The first `open` ends `cancelled`, `operation_cancelled`, reason `superseded`. The contract's disposition for that code is "none", so Phase 12 does not retry it. [FR-057, SC-039]
- Q2: Where does the label of an element that stands for one parameter come from? → A: The label is the sidecar's `title`, word for word, with a test that keeps the two equal, as DS14 does for descriptions. A caption that differs on screen is not in the schema. [FR-016, SC-003]
- Q3: When must `schemaRevision` be raised? → A: From the commit that closes Phase 11 on, every commit that changes the listing raises `schemaRevision` by one and adds a new listing file. During Phase 11 it stays 1. [FR-017, FR-050, SC-004, SC-030]
- Q4: What is left on screen when a pending `open` times out or is cancelled? → A: The menu is closed first (state event with the `operationId`), then the operation ends `failed` / `operation_timeout` or `cancelled`. A failed or cancelled `open` never leaves a menu behind. [FR-058, SC-040]
- Q5: In one `set_presentation_state` request, does a change after `open: true` wait for the menu? → A: No. All changes of the request are applied in one drain, each is applied once its view change is made, and the operation stays `pending` until a menu that is still open at the end is fully drawn. A menu opened and closed again by the same request counts as applied. [FR-034, SC-031]
- Q6: What does `demo_focus` look like? → A: A bright cyan rectangle, `#40E0FF`, opaque, 2 design units wide, inside the element, square corners, nothing else. [FR-028, SC-033]
- Q7: Which colours and font do the in-frame menus and API tooltips use? → A: Profundum's own palette and font for both: a `GenericOptionMenuTheme` filled from the editor's colours (`panel`, `text`, `accent`), and tooltips drawn to match. [FR-059, SC-041, SC-028]
- Q8: Where does an API tooltip appear, and what may it cover? → A: Below the element, left edges aligned, wrapped at 320 design units; above it when there is no room below. It never covers its own element, and it lies above highlights but below an open menu and the preset browser. [FR-030, SC-011]
- Q9: The identifier review (T070) found that `header.page_strip` and `advanced.tab_strip` name the look of a control, not its purpose. Rename them? → A: Yes: `header.page_switch` and `advanced.tab_switch`, and so their tooltips. Labels, descriptions, parents and view keys stay. The manual says "page switch" too. [FR-014, FR-055]

## Existing repo pieces

| File | What is there (verified) | This phase |
|---|---|---|
| `plugins/shared/src/presentation/presentation_contract.h` | Contract types, `kApiVersion` :39, limits :220-247, `IPresentationEventSink` :441, `IPresentationProvider` :455 | reused unchanged |
| `plugins/shared/src/presentation/vst3/presentation_controller_adapter.h` | `PresentationControllerAdapter(IPresentationProvider&)` :17-42, the body of the transport on a controller | reused unchanged |
| `plugins/shared/src/presentation/vst3/presentation_host_adapter.h` | Host side of the transport :23 | reused in tests |
| `plugins/shared/CMakeLists.txt` | `krate_presentation_vst3`, `KRATE_PRESENTATION_API=1` as a PUBLIC definition :188-200 | linked by `profundum_core` when ON |
| `cmake/KratePlugin.cmake` | `krate_plugin_core` links its libraries PUBLIC :473-481 | unchanged |
| `plugins/profundum/CMakeLists.txt` | `profundum_core`, enumerated sources, from :27 | ON block added |
| `plugins/profundum/src/controller/controller.h` | Bases :91-94, `DEFINE_INTERFACES` :217-221, page / tab getters and setters :173-176 | guarded additions |
| `plugins/profundum/src/controller/controller.cpp` | `initialize` :98, `terminate` :138, `didOpen` :900-929, `willClose` :931-953, `setActivePage` / `setActiveTab` :964-970, `openPresetBrowser` :973-978 | guarded additions |
| `plugins/profundum/src/ui/panel_sub_controller.{h,cpp}` | Session tags `.h:69-89`; `verifyView` `.cpp:254-277`; the click path `valueChanged` `.cpp:283`, page :298, tab :302; `showSessionState` `.cpp:528` | guarded additions |
| `plugins/profundum/resources/editor.uidesc` | 960 × 600 template :133-134; labels and tags as listed under FR-011 to FR-014 | unchanged |
| `plugins/profundum/demo/metadata.json` | 91 parameters, 5 pages, Phase 6 | read by one test |
| `plugins/shared/src/ui/editor_zoom.h` | Five steps :28, `frameDesignRect` :56 | reused |
| `plugins/shared/src/ui/preset_browser_view.h` | `isOpen` :69; `open` and `close` in the `.cpp` :88-136; the opaque panel is the view inset by 40 (:26, :147-155), the margin a dimming of alpha 180 (:144) | reused |
| `plugins/shared/src/ui/krate_vst3_editor.h`, `vst3editor.cpp:588-596` | Frame scale = zoom step × content scale; `setContentScaleFactor` applies a new content scale to the open frame | reused |
| `plugins/shared/src/update/update_checker.cpp` | Reads its state in the constructor :23-27; the 24 h cooldown :40-45; the check thread :53; writes the state after a check :193-195 | FR-056 keeps it idle in tests |
| `apps/krate-demo/fixture-plugin/src/` | The Phase 3 reference: provider, tracker, snapshot, dispatcher, overlays, UI-thread check | pattern only; no code is shared or moved |
| `plugins/profundum/tests/ui_tree_helpers.h` | `HeadlessEditor`, with the zoom store in memory | the zoom store reused; the editor itself only in SC-038 |
| `tests/test_helpers/editor_zoom_probe.h`, `scoped_settings_dir.h`, `editor_screenshot.h` | `StubPlugFrame` :65; `ScopedSettingsDirRedirect`; offscreen rendering | reused |
| `apps/krate-demo/host/tests/host_test_support.cpp` | `seedProductSettings` :808-834 | pattern for FR-056 |
| `plugins/profundum/tests/unit/controller/editor_layout_test.cpp` | `Profundum_Editor_PageSwitch` | DS7 |
| `apps/krate-demo/fixture-plugin/tests/fixture_bundle_test.cpp` | `KrateDemoFixture_ProfundumNotSupported` :255, hidden; expects `kNoInterface` from the phase tree's Profundum | FR-048 |
| `tools/lint-presentation-api-guard.js`, `tools/check-presentation-absent.js` | Placement lint; bundle check (exit 0 absent, 1 found, 2 usage) | reused unchanged |
| `tools/compare-block-rate-fingerprints.js`, `Profundum_BlockRate_ReferenceFingerprint` (`block_rate_test.cpp:295`) | Tolerance compare of two render sets | reused for ON against OFF |
| `.github/workflows/demo-ci.yml` | Job `native-windows` :212, ON configure :267-270, build :272-281, positive control :293-300, tests :311-323 | FR-049 |
| `apps/krate-demo/probes/host-spike/` | Window mode and generic presentation calls on any bundle | drives lane W11 |

## Functional requirements

### A. Build, placement and isolation

- **FR-001.** All presentation code of Profundum lies under `plugins/profundum/src/controller/` or
  `plugins/profundum/src/ui/`, inside `#if KRATE_PRESENTATION_API`. No processor, parameter, preset, update, engine or
  DSP file changes. (R-OPT; contract, "Packaging")
- **FR-002.** With the option ON, `plugins/profundum/CMakeLists.txt` adds the new sources to `profundum_core` and links
  `krate_presentation_vst3` PUBLIC to it. With it OFF neither happens.
  - PUBLIC is required: `controller.h` gains a base class and members under the definition, so every translation unit
    that includes it (the bundle's `entry.cpp`, every test) must see the same definition. Otherwise the class has two
    layouts.
- **FR-003.** New classes are Profundum's own, in namespace `Profundum`, with names checked for clashes first. Nothing
  is moved out of the fixture plugin or into `plugins/shared` (Phase 17 extracts).
- **FR-004.** The ON build adds no parameter, no state byte, no message to the processor and no preset change. The
  presentation build keeps the plugin's class IDs. (Roadmap :1387; contract, "Packaging")
- **FR-005.** The ON build is loaded only by explicit path from a build tree and is never installed. The tree
  `build/windows-x64-release` is never configured ON (Phase 3 FR-112).
- **FR-006.** Presentation code uses VSTGUI abstractions only: no Win32 call, no platform tooltip, no native menu.

### B. Transport and discovery

- **FR-007.** The controller implements `IPresentationTransport` and answers `queryInterface` for it. It owns one
  provider and one `PresentationControllerAdapter`, both created in `initialize` and destroyed in `terminate`.
  - A call before `initialize` or after `terminate` returns a transport failure and touches nothing.
  - `terminate` waits for a call that is already inside the adapter, as the fixture's lifetime lock does.
- **FR-008.** `negotiate_presentation_version` agrees 1.0 with a host that offers it, and refuses a range without major
  1 with the contract's error.
- **FR-009.** The capability report declares exactly: `tab_selection`, `popup_control`, `highlighting`,
  `tooltip_control`, `state_inspection`, `state_restoration`, `async_completion`, `event_notifications`. It does not
  declare `panel_expansion` or `scroll_to_element`. Plugin identifier `profundum`; highlight styles `[demo_focus]`;
  maximum highlights 8; the six editor-independent operations.
- **FR-010.** The five operations that need an editor fail with `editor_unavailable` when none is open. The other six
  answer with and without one, from any non-audio thread.
- **FR-052.** `get_lifecycle_status` reports the four facts of the contract ("Lifecycle status"), from the published
  snapshot:
  - an editor exists: from the end of `didOpen` to the start of `willClose` or `terminate`;
  - the editor is visible: the same value. The plugin knows that its frame is open. Whether the host's window is covered
    or minimised is the host's knowledge, and asking the operating system would break FR-006;
  - presentation operations are available: an editor exists and the controller is not terminating;
  - the number of operations that have not ended.

### C. The schema

- **FR-011. Tabs (5).** `page.main` and `page.advanced` have no parent. `page.sections`, `page.modulation` and
  `page.settings` have the parent `page.advanced`. Defaults: `page.main` and `page.sections`. Actions: `select`,
  `highlight`, `clear_highlight`. A tab's highlight covers its own segment of the strip, not the page.
- **FR-012. Sections (14).** Actions: `highlight`, `clear_highlight`.

  | Element | View | Parent |
  |---|---|---|
  | `section.header` | `header` (:135) | none |
  | `section.the_mass` | `mass-group` (:149) | `page.main` |
  | `section.the_anchor` | `anchor-group` (:175) | `page.main` |
  | `section.bass_morph` | `morph-band` (:184) | `page.main` |
  | `section.core_spectrum`, `.excitation_fold`, `.shape_character`, `.mass`, `.sub_anchor`, `.stereo_output`, `.pitch_envelopes`, `.morph_behaviour` | the eight `section-*` containers (:210, :234, :245, :256, :263, :283, :313, :355) | `page.sections` |
  | `section.motion`, `section.morph_modulation` | the union of their children (DS9) | `page.modulation` |

- **FR-013. Controls (96) and popups (14).**
  - Every parameter-bound view is one element (DS3). Its parent is its section.
  - Its identifier is `<area>.<parameter>`: the section's last segment, then the Phase 6 semantic ID with `.` written
    as `_`. Examples: `the_mass.core_depth`, `core_spectrum.core_depth`, `sub_anchor.anchor_waveform`.
  - The three readouts add `_readout`. The ADSRDisplay is `pitch_envelopes.amp_envelope_display`.
  - `relatedParameters` holds the semantic ID of the view's parameter. The ADSRDisplay lists the seven IDs of
    parameters 420 to 426, which it stands for (`panel_sub_controller.cpp`, `collectBoundControl`).
  - A control's actions are `highlight` and `clear_highlight`. A popup also has `open` and `close`.
  - The 14th popup is `header.preset_browser`, on the PRESETS button (:146), with no related parameter.
- **FR-014. Regions (18).** Actions: `highlight`, `clear_highlight`; no related parameters.
  - `header.page_switch`, `header.zoom`, `advanced.tab_switch`, `settings.zoom`, `settings.update_check` (the two
    switches were first named `page_strip` and `tab_strip`; renamed by the answer to Q9);
  - `the_mass.harmonic_display`, `core_spectrum.harmonic_display`, `stereo_output.spread_curve`;
  - `bass_morph.endpoint_name_a`, `.endpoint_name_b`, `.endpoint_caption_a`, `.endpoint_caption_b`;
  - `compare`, `copy_a_to_b` and `copy_b_to_a`, each under `bass_morph.` and under `morph_behaviour.`.
  - Regions let a demonstration point at a compare or copy button. No action presses one.
- **FR-015. Tooltips (128).** One for every control, popup and region, named `<parent>.tooltip`, with that element as
  its parent. Actions: `show_tooltip`, `hide_tooltip`.
- **FR-016. Element text.**
  - Every identifier passes `isValidElementId`. Every element has a label of 1 to 64 characters.
  - The label of a control or popup that stands for one parameter is the sidecar's `title` of that parameter, word for
    word, also where the editor captions the view differently ("CHARACTER" over the Anchor Waveform menu). The on-screen
    caption is not in the schema. Every other element's label matches what the editor or the manual calls it.
  - Every element has a `description` of 1 to 512 characters that says what it is for (add. §3.3; Phase 12 exports it in
    the authoring pack). No type is exempt:

    | Element | Description |
    |---|---|
    | A tab | the sidecar's description of the page with the same identifier |
    | A control or popup that stands for one parameter | the sidecar's description of that parameter |
    | The three readouts, the ADSRDisplay, the preset browser, a section, a region | its own text |
    | A tooltip | one fixed sentence that names its parent's label |

  - No element text (identifier, label or description) holds a coordinate, a size, a tag number, a VSTGUI class name, a
    control-tag name or a `uidesc-label`.
- **FR-055. The identifiers are reviewed before the schema is frozen.** The contract requires it ("Review checklist"),
  because the grammar cannot see a name that describes a position or a layout. `evidence/identifier-review.md` lists the
  275 identifiers and records a verdict with its reason for each of the eight checklist lines, the area prefix of DS13
  included. A name that fails is changed before the listing of FR-017 is committed.
- **FR-017.** `schemaRevision` is 1 during Phase 11. A committed listing of the schema (every element with its type, label,
  description, parent, actions, related parameters and default) sits beside the tests. The test fails when the built
  schema differs from the listing and the revision was not raised.
  - A listing file is named after its revision: `presentation-schema.r<N>.txt`. The files 1 to N are all kept, N being
    the declared `schemaRevision`.
  - From the commit that closes Phase 11 on, every commit that changes the listing raises `schemaRevision` by exactly
    one and adds a new listing file; an existing listing file is never edited or removed again. This holds whether or not
    anything is released. During Phase 11 the revision stays 1 and `r1` may be edited.
  - The closing commit is the one that adds the phase's closing verdict to `specs/krate-demo-phase11/compliance.md`.
- **FR-018.** A row whose view is missing at run time does not crash the editor and is not reported as working. An
  action that needs the view fails with `action_execution_failed` and the reason `view_not_bound`.

### D. State

- **FR-019.** `get_presentation_state` returns every element, or the requested subset, with the properties its type
  carries. The values come from the views and from the controller's real state (page, tab, browser, menu, overlays),
  never from the last request. An unknown identifier in the subset is `unknown_element`.
- **FR-020.** `visible` and `available` follow the contract's rule. A tab of the nested group can be selected while MAIN
  is shown. Every other action on an element under an unselected tab fails with `element_unavailable`.
- **FR-021.** Changes that the user makes are picked up too: a click on the page or tab strip, a menu opened or closed
  by mouse, the browser opened or closed by its own buttons. The first drain of the presentation timer (FR-039) after
  the change updates the snapshot and sends the events, without an `operationId`. The timer's interval is a design
  constant, 10 ms as in the fixture (`fixture_editor.cpp:14`), not a measured bar.
- **FR-022.** Capture and restore of `selected` works for all six page / tab combinations, in the same editor and in a
  later one. Profundum has no `expanded` property.

### E. Actions

- **FR-023. Select.** The action performs the two calls that a click performs: `setActivePage` or `setActiveTab`, then
  the panel's `showSessionState` (`panel_sub_controller.cpp:298-305`). It sends no mouse event and sets no parameter.
  Afterwards the container, the strip's selected segment and the controller agree. The segment that the strip **draws**
  as selected is the same one: VSTGUI's `CSegmentButton` keeps it apart from its value and a value set from outside does
  not move it (found by lane W11, 2026-12-25), so the editor lets both strips take their value over.
- **FR-024.** When a page or tab is hidden, by the host or by the user, its open popup closes, its tooltip hides and its
  highlights are cleared, in this order, each with its own event. The events of the tab change follow.
- **FR-025. Option menus.**
  - `open` calls `COptionMenu::popup` with a completion callback on the menu's own view.
  - The menu counts as **shown** when the frame has a new modal view after the call (`CFrame::getModalView`). The return
    value of `popup` is not enough: it is true even when no platform menu was created (`coptionmenu.cpp:537-582`).
  - The menu counts as **fully drawn** when the first child of that modal view has an alpha value of 1, which is the end
    of its fade-in (`genericoptionmenu.cpp:545-554`). The operation is `pending` until a drain sees that, then
    `completed`.
  - If the menu cannot be shown (the view has no frame, the frame has no platform frame, or no new modal view appears),
    `open` fails with `action_execution_failed` and the reason `popup_not_shown`. The platform frame is checked before
    the call, because `popup` uses it unchecked (:540).
  - If the user closes the menu before it is fully drawn, `open` fails with `action_execution_failed` and the reason
    `closed_by_user`.
  - `close` uses DS6 and reports `completed` only when the menu's view is gone from the frame. If it is not, `close`
    fails with `action_execution_failed` and the reason `popup_not_closed`.
  - Neither sends `beginEdit`, `performEdit` or `endEdit`. A row that the user picks is an ordinary parameter edit on
    the normal path, for all 13 menus, whoever opened the menu.
  - A pick that is still fading when a close arrives (an API `close`, a second popup, a page change, a reset, the editor
    closing or `terminate`) is applied first, with its one edit. The close then completes.
- **FR-026. Preset browser.** `open` runs `Controller::openPresetBrowser`, which the PRESETS button calls; `close` runs
  the view's `close`. No preset is loaded, saved or deleted by either.
- **FR-027.** At most one popup is open, counting the 13 menus and the browser together, whoever opened it. Opening a
  second one closes the first and reports that change first.
- **FR-028. Highlight.**
  - A highlight is an overlay view that Profundum adds to its frame in design coordinates. Its rectangle equals the
    element's rectangle. The style `demo_focus` is a rectangle outline in bright cyan `#40E0FF`, opaque, 2 design units
    wide, drawn inside that rectangle, with square corners. It is nothing else: no fill, tint, glow, shadow, second line
    or animation.
  - It takes no mouse event, so the control under it stays usable.
  - It lies above the editor's content and below the preset browser, so an open browser covers it as it covers the
    control.
  - Its colour differs from the token `highlight` (`#E0B060`, `editor.uidesc:20`), which already marks macro targets.
  - It is correct at every zoom step and at every content scale the host sets
    (`IPlugViewContentScaleSupport`), and it follows a change of either without a new request.
- **FR-029.** Highlights can be persistent or carry `durationMs`; several can show at once; `clear_highlight` removes
  one and `clear_all_highlights` all. The ninth fails with the reason `too_many_highlights`. A repeated `highlight`
  replaces the style and duration, and a request that changes nothing succeeds without a state event.
- **FR-030. Tooltip.** `show_tooltip` draws the view's own tooltip text (its VSTGUI tooltip attribute,
  `kCViewTooltipAttribute`, `cview.h:42`) in an in-frame view, wholly inside `frameDesignRect` at every zoom step and
  content scale, and it follows a change of either. At most one shows. The mouse-hover tooltip of the platform is
  untouched.
  - It lies below the element, its left edge aligned with the element's left edge. When there is no room below inside
    `frameDesignRect`, it lies above the element, left edges still aligned.
  - Its text wraps at 320 design units: the tooltip is never wider than that.
  - Where the left-aligned tooltip would cross the right edge of `frameDesignRect`, it moves left only as far as needed
    to stay inside.
  - It never covers its own element.
  - It lies above every highlight and below an open menu and the preset browser, in whichever order they were shown.
- **FR-031.** `reset_presentation_state` leaves: MAIN and SECTIONS selected, no popup, no tooltip, no highlight.
- **FR-032.** `expand`, `collapse` and `scroll_to` on any known element fail with `unsupported_action`. So does any
  action that the element does not list, for example `open` on a control.
- **FR-033.** Every other failure uses the contract's error code, and the contract's eight-step order decides which one
  when several apply (contract, "Errors"). `schema_revision_mismatch` carries the expected and actual values. A request
  that fails validation changes nothing in the editor.
- **FR-034.** `set_presentation_state` follows the contract's DS4, steps 1 to 8 and ruling R-1.
  - All changes are validated first (steps 1 to 6). If one is invalid, nothing is applied: each invalid change reports
    `failed`, every other one `not_applied`.
  - Valid changes are applied in request order, one result each. Availability is checked when a change's turn comes, so
    one request can select a tab and then act on what that tab shows.
  - All changes of one request are applied in one drain. A change after `open: true` does not wait for the menu's
    fade-in.
  - Each change is `applied` once its view change is made. The operation stays `pending` until a menu that is still
    open at the end of the request is fully drawn (FR-025), then it is `completed`.
  - A menu that the same request opens and closes again counts as `applied`, for the open and for the close. It does
    not keep the operation `pending` and does not end it as superseded (FR-057).
  - If a change fails while the request runs, the changes before it stay `applied`, it reports `failed`, and the ones
    after it report `not_applied`.
  - With 0 or more than 64 changes there is no `results` member.
- **FR-053. Bounds** (add. §12; contract, "Security and bounds"). Profundum validates every identifier, argument and
  collection it receives against the contract's bounds before it does anything else. A request outside one is
  `invalid_action_arguments` and changes nothing. No response, event or error message holds an address, a pointer, a
  tag number, a class name or a `uidesc-label`.

- **FR-057. A later host request supersedes a pending open.** This applies while an operation is `pending` because its
  menu is not yet fully drawn, whether a perform action or `set_presentation_state` opened it.
  - A later host request that closes that menu (`close`, `open` of another popup, `select` of another page that hides
    it, or a reset, also as a change of a `set_presentation_state`) acts at once: it is applied at the next drain and
    does not wait for the fade-in.
  - The first operation then ends `cancelled`, with the error `operation_cancelled` and the reason `superseded`, and
    never `completed`. The contract's disposition for that code is "none", so a host (Phase 12) does not retry it.
  - An `open` that shares its menu with another operation (the same menu opened twice while it fades in) ends
    `cancelled`, `operation_cancelled`, `superseded` when that other operation's cancel or timeout closes the menu
    (FR-058; plan PD8).
  - A later request that fails validation changes nothing and supersedes nothing. A close by the user stays
    `closed_by_user` (FR-025).
- **FR-058. A pending open that times out or is cancelled leaves no menu.** When such an operation reaches its
  `timeoutMs`, or `cancel_operation` names it, the plugin first closes the menu (DS6) and sends the state event of that
  close with the operation's `operationId`. Only then does the operation end: `failed` with `operation_timeout`, or
  `cancelled`. A failed or cancelled `open` never leaves a menu behind.
- **FR-059. The look of menus and tooltips.** The in-frame menus and the API tooltips use Profundum's own palette and
  font.
  - The controller passes `setupGenericOptionMenu` a `GenericOptionMenuTheme` filled from the editor's colours: the
    background is `panel`, the text is `text`, the selected row's background is `accent`. Every other colour field of the
    theme also takes one of these three, so no default VSTGUI colour is left. The theme's font is the editor's
    `label-font`.
  - Nothing behind an open menu shows through it. The installed theme's background therefore has alpha 254: VSTGUI leaves
    out the background of the menu's list when its colour is fully opaque (found by lane W11, 2026-12-25).
  - The API tooltip is drawn to match: `panel` background, `text` text, `accent` frame, `label-font`.

### F. Operations and events

- **FR-035.** Operations have the five statuses, identifiers that rise over the plugin instance's life, `timeoutMs`,
  cancellation, at most 256 not yet ended and the last 256 ended ones kept, all as in the contract.
- **FR-036.** `completed` is published after the change is in the views and in the snapshot, never before.
- **FR-037.** Events follow the contract's seven emission rules, go to the one registered receiver, and are sent on the
  UI thread. Exactly one terminal event ends each operation, except the contract's editor-closed case.
- **FR-054.** The provider can raise `schemaGeneration`. It publishes the new number in the snapshot and then sends
  exactly one `schema_changed` with `schemaRevision` and `schemaGeneration`. No product code path calls it on Profundum
  (DS11).

### G. Threads and audio

- **FR-038.** Requests may arrive on any non-audio thread and return at once. Every change to a view happens on the UI
  thread. A guard in the code detects a change made on another thread; the tests read its count.
- **FR-039.** Queued work is applied by a VSTGUI timer that exists only while an editor is open.
- **FR-040.** Presentation code and the processor share no object and no lock. No processor source includes a
  presentation header.
- **FR-041.** Parameter automation during presentation work keeps moving the knobs, and no presentation operation
  changes a parameter value or sends the host an edit.

### H. Lifecycle

- **FR-042.** When the editor closes, in this order: open menus and the browser close, overlays are removed, bindings
  are forgotten, operations that have not ended become `cancelled` (`operation_cancelled`, reason `editor_closed`)
  without a terminal event, and page and tab return to the default (DS7). All of it happens in `willClose`, while the
  frame is alive.
- **FR-043.** Closing the editor while a menu is open sends the host no parameter edit (DS6), unless the user has
  already picked a row. Then it sends that one edit (FR-025).
- **FR-044.** A new editor shows the default state and none of the old editor's operations, popups or highlights. Old
  operation records can still be read.
- **FR-045.** `terminate` works with the editor closed and with the editor still open. In this order, on the UI thread:
  - new calls are refused;
  - if an editor is open: open menus close, overlays are removed, the menu listeners are taken off the views and the
    bindings are forgotten. The browser stays for `willClose`, which closes it today (`controller.cpp:934-939`);
  - operations that have not ended become `cancelled`, as in FR-042;
  - the receiver is cleared and gets no call after that;
  - `terminate` waits for a call that is still inside the adapter. Such a call queues nothing any more;
  - the adapter and the provider are destroyed.

  A `willClose` that comes later finds no provider and touches none. It does the published plugin's cleanup and the DS7
  reset. This order matters because a host may close the editor after `terminate` (`controller.cpp:140-143`).
- **FR-046.** Requests that race with closing, reopening or terminating never crash, hang or go unanswered while the
  controller is alive.

### I. Follow-ups in existing files

- **FR-047.** `presentation-api.md`: the "Proved by" rows assigned to Phase 11 name their Profundum case and evidence.
  The Profundum section notes 128 exposed tooltips and why (DS4). No rule, schema or version changes.

  | Contract row | Proved here by |
  |---|---|
  | FR-011, FR-048 | SC-004, SC-035 |
  | FR-012 | SC-005, SC-012 |
  | FR-014 | SC-008, SC-011 |
  | FR-018, FR-035 | SC-008 |
  | FR-028 | SC-012, SC-035 |
  | FR-029 | SC-005 |
  | FR-036 | SC-019 |
  | FR-037 | SC-006 |
  | FR-038 | SC-009, SC-011 |
  | FR-040 | SC-020 |
  | FR-043, FR-044 | SC-015 |
  | FR-045 | SC-015, SC-017 |

- **FR-048.** `KrateDemoFixture_ProfundumNotSupported` expects a Profundum without the interface, and the phase tree now
  builds one that has it. The case is replaced by `KrateDemoFixture_ProfundumThroughBundle`, still hidden and run only
  by a lane: it loads the ON bundle by explicit path, negotiates 1.0 and reads the schema. Its one-tree path guard
  stays. Phase 3's records of the old case (`P3-07`, `P3-15`) are history and are not edited.
- **FR-049.** `demo-ci.yml`, job `native-windows`: build `profundum_tests` ON, run at least every non-hidden
  `[presentation]`, `[ui]` and `[lifecycle]` case of it, and add the ON Profundum bundle to the positive control. The
  commit gate's CI mirror is updated with it.
- **FR-050.** `plugins/profundum/CLAUDE.md` gains a short section: the option, the files, the three ON-only editor
  behaviours (DS5, DS7, and the SDK's right-click menu, which is drawn inside the frame because the menu theme applies
  to the whole frame, plan PD16), and the rule of FR-017: a changed editor element needs a table row, and from the commit that closes
  Phase 11 on every commit that changes the listing raises `schemaRevision` by one and adds a new listing file. `MANUAL.md` and `CHANGELOG.md` do not change, because the published plugin does not.
- **FR-051.** The conformance checks of this phase are written against a small hook structure (open and close the
  editor, drain the UI, reach the transport), so that Phase 17 can move them without rewriting. They stay in
  `plugins/profundum/tests/` for now.
- **FR-056. A test never contacts the update server or the user's files.** Opening the editor starts an update check
  (`controller.cpp:922-925`) unless the last one is less than 24 hours old. An empty redirected settings folder records
  no last check, so redirecting alone would start one. One session class therefore owns every controller and editor that
  a presentation case creates, and no case can skip its steps. Before it calls `initialize` it:
  - declares `ScopedSettingsDirRedirect`, ahead of the controller, so that it outlives it;
  - writes `Krate Audio/Profundum/update_state.json` with `last_check_epoch` = now. The checker reads the file in its
    constructor, which `initialize` runs (`controller.cpp:117`).

  Before the first editor opens it points the preset manager at temporary directories (`createPresetManager`, :126).
  When the controller is gone, the seed must be byte-equal and the redirected folder must hold no other file: a check
  that ran would have rewritten it.

## Success criteria

Unless a row says otherwise: a Catch2 case in `profundum_tests`, tags `[profundum][presentation]`, compiled only when the
option is ON, built in `build/krate-demo-probes` and run with

```bash
node specs/krate-demo-phase11/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release \
  --share 4 --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests
```

(`tools/run-gate.js:91-93` refuses a filter without the four timing exclusions.)
Requests go through the real transport and wire codec, not directly to the provider. Every case that opens an editor
uses the real frame of DS12 and the session class of FR-056. Three terms are used below:
- **A user-side change** is made in process, by a direct call on the live view: `setSelectedSegment` and `valueChanged`
  on a strip, `COptionMenu::popup` on a menu, `CView::dispatchEvent` with a VSTGUI event. Existing Profundum tests
  already do this (`editor_layout_test.cpp:981-989`, `custom_view_laws_test.cpp:324-343`). No case sends
  operating-system input.
- **A drain** is one tick of the presentation timer. The test pumps its own message queue until the tick it waits for
  has run. A 10 s limit stops a hang; it is not a measured bar.
- **The expected rectangle** of an element is computed by the test, never asked from the code under test. The test walks
  the live view tree and sums the origins (as `walkBuilt` does, `editor_layout_test.cpp:277-310`), which gives design
  coordinates. For a tab it is the strip's width divided by its segment count, for the two DS9 sections the union of the
  children.

**Interface (add. §14.1)**
- **SC-001.** `Profundum_PresentationDiscovery`: the interface is found; 1.0 is agreed and a range without major 1 is
  refused; the capability report equals FR-009 exactly. The answers are the same with and without an editor. [FR-007 to
  FR-010]
- **SC-002.** `Profundum_PresentationSchemaMatchesEditor`: 275 elements (5 / 14 / 96 / 14 / 18 / 128 by type). Every row
  binds to exactly one live view, or to its children for the two DS9 sections. In the other direction, every
  parameter-bound view and every view with a tooltip has exactly one element; the only exception is `held-at-a`. Seeded
  negatives: a row with a wrong key and a live view without a row each fail the check, and an
  action on the unbound row answers `view_not_bound`. [FR-011 to FR-016, FR-018, DS1 to DS4]
- **SC-003.** `Profundum_PresentationRelatedParameters`: every `relatedParameters` entry exists in
  `plugins/profundum/demo/metadata.json`, belongs to the VST ID its view is bound to, and together they cover all 91.
  The five tab identifiers equal the sidecar's page identifiers, parents included. The labels of every control and popup
  that stands for one parameter equal the sidecar's `title` of that parameter, character for character. The descriptions of the tabs and of
  every element that stands for one parameter equal the sidecar's, character for character. Seeded negatives: a label and a description that differ from the sidecar
  by one character each fail. [FR-013, FR-016, DS8, DS14]
- **SC-004.** `Profundum_PresentationSchemaRevision`: the schema equals the committed listing; two calls return equal
  documents; a wrong `schemaRevision` or `schemaGeneration` in a request gives `schema_revision_mismatch` with both
  values. The listing files are exactly `r1` to `r<schemaRevision>`, and at the close of Phase 11 that is `r1` alone.
  Seeded negatives: a missing file and a file above the declared revision each fail. [FR-017, FR-033]
- **SC-005.** `Profundum_PresentationErrors`. After every failed request the state is unchanged. [FR-029, FR-032 to
  FR-034]
  - All ten codes of the contract are produced through Profundum:

    | Code | Case |
    |---|---|
    | `unsupported_api_version` | SC-001 |
    | `unknown_element`, `unsupported_action`, `invalid_action_arguments`, `editor_unavailable`, `element_unavailable` | here |
    | `schema_revision_mismatch` | SC-004, SC-035 |
    | `action_execution_failed` | `view_not_bound` SC-002, `too_many_highlights` SC-008, `too_many_pending_operations` SC-014, `closed_by_user` SC-034, `popup_not_shown` SC-038, `popup_not_closed` SC-009 |
    | `operation_timeout`, `operation_cancelled` | SC-014, SC-015, SC-039, SC-040 |

  - `expand`, `collapse` and `scroll_to` on one element of each type, and every unlisted action on one element of each
    type, give `unsupported_action`.
  - The precedence is tested for all seven neighbouring pairs of steps. Each row has a request that breaks both rules
    and gets the earlier step's code, and a control request that breaks only the later rule and gets the later code:

    | Steps | Request that breaks both |
    |---|---|
    | 1, 2 | malformed identifier, no editor |
    | 2, 3 | no editor, wrong `schemaRevision` |
    | 3, 4 | wrong `schemaRevision`, unknown element |
    | 4, 5 | unknown element, `expand` |
    | 5, 6 | `highlight` with an undeclared style on a tooltip |
    | 6, 7 | `highlight` with an undeclared style on an element of a hidden page |
    | 7, 8 | `highlight` on an element of a hidden page while 8 highlights show |

**Behaviour (add. §14.2)**
- **SC-006.** `Profundum_PresentationTabSelection`: for all six combinations the visible container, the strip segment, by
  its value and as drawn, the controller and the reported state agree. On every page that is left, an open menu, a tooltip and a highlight are
  gone, in the order of FR-024 and each with its event, before the events of the tab change. The four departures are:

  | Open menu | Then select |
  |---|---|
  | `shape_character.character_type` (SECTIONS) | `page.modulation` |
  | `motion.motion_target` (MODULATION) | `page.settings` |
  | `the_anchor.anchor_waveform` (MAIN) | `page.advanced` |
  | `sub_anchor.anchor_waveform` (ADVANCED) | `page.main` |

  Each departure is made once by the host and once as a user-side change. [FR-020, FR-023, FR-024]
- **SC-007.** `Profundum_PresentationHighlightRects`: for all 147 elements that can be highlighted (everything but
  tooltips), at each of the five zoom steps with content scale 1, 1.25 and 2, set through
  `IPlugViewContentScaleSupport`. [FR-028]
  - Every expected rectangle is non-empty. The overlay's rectangle equals it within 0.01 design units on every edge.
  - In window pixels the overlay equals the expected rectangle times zoom step times content scale, within 0.05 pixels
    on every edge.
  - Both stay true when the zoom, and when the content scale, changes while the highlight shows, without a new request.
  - A mouse hit test at the centre still finds the control.
- **SC-008.** `Profundum_PresentationHighlightLifecycle`: persistent, timed (test clock), 8 at once, the ninth refused,
  replaced, clear one, clear all. After each clear the frame holds no overlay view. [FR-029]
- **SC-009.** `Profundum_PresentationOptionMenus`, for each of the 13 menus. [FR-025, FR-027, DS5, DS6]
  - `open` answers `pending`. No terminal event comes while the menu's alpha value is below 1. `completed` comes when it
    is 1, and the state then says `open: true`.
  - The menu lies wholly inside the frame at zoom 100 % and 200 %, each with content scale 1 and 2.
  - It closes through the API, and its view is gone from the frame when `close` reports `completed`.
  - A menu opened by a user-side change is reported too. Opening a second menu, or the preset browser, closes the first
    and reports that first.
  - The host's component handler records 0 `beginEdit`, `performEdit` and `endEdit` calls for the whole case.
  - A stale session identifier makes `close` fail with `popup_not_closed` instead of reporting success.
- **SC-010.** `Profundum_PresentationPresetBrowser`: opens and closes through the API; opened and closed through the
  editor's own controls it is reported too. The preset directories are temporary and hold the same files afterwards.
  [FR-026]
- **SC-011.** `Profundum_PresentationTooltips`: all 128 show the view's own text, lie inside the frame's design area at
  every zoom step with content scale 1, 1.25 and 2, stay with their element when either changes, and at most one shows.
  [FR-015, FR-030]
  - For each, the tooltip does not intersect its element's expected rectangle and is at most 320 design units wide.
  - It lies below the element if it fits there inside the design area, and above it otherwise. Both cases occur.
  - The left edges are equal within 0.01 design units, except where that would cross the right edge of the design area;
    there the tooltip's right edge equals the area's right edge. A text longer than one line wraps.
  - Drawing order, with each pair shown in both orders: the tooltip is above a highlight, and below an open menu and
    the preset browser.
- **SC-012.** `Profundum_PresentationStateAndEvents`: after each step of a scripted sequence (host requests and
  user-side changes) the reported state equals a state that the test reads from the views itself. Exactly one drain
  after a user-side change, its events have been sent and the state is new. The event list equals the expected one, in
  order, with one terminal event per operation. [FR-019, FR-021, FR-036, FR-037]
- **SC-013.** `Profundum_PresentationResetAndRestore`. [FR-022, FR-031]
  - The reset gives FR-031 from these 23 states: each of the six page / tab combinations with (a) nothing else, (b) 8
    highlights and one tooltip, (c) the preset browser open; and with (d) an option menu open, on the five combinations
    that show one (not ADVANCED / SETTINGS).
  - After each, the reported state, the views and the order of the events are compared with the expected ones. A reset
    in the default state succeeds without a state event. A reset while an `open` is still pending leaves no menu and one
    terminal event for each of the two operations.
  - Capture and restore give equal `selected` values for all six combinations, in the same editor and in a new one.
- **SC-014.** `Profundum_PresentationOperations`: timeout, cancellation, the 257th open operation, 256 kept records,
  rising identifiers across two editors, and all 300 terminal events of 300 requests refused without an editor. [FR-035]
- **SC-031.** `Profundum_PresentationSetState`: one case per rule of FR-034, with every per-change result compared.
  [FR-034]
  - Valid: select `page.advanced`, select `page.modulation`, highlight `motion.motion_target`. All three `applied`, in
    order, although the third element was hidden when the request arrived.
  - One invalid change between two valid ones: nothing changes; `not_applied`, `failed`, `not_applied`.
  - A failure while running: select `page.advanced`, highlight `the_mass.core_depth` (hidden by then), highlight
    `core_spectrum.core_depth`. The results are `applied`, `failed` with `element_unavailable`, `not_applied`; the tab
    stays selected and the operation is `failed`.
  - `open: true` on a menu followed by a `highlight` in one request: after one drain both view changes are made and
    both changes are `applied`, while the menu's alpha value is below 1 and the operation is `pending`; it is
    `completed` when the alpha value is 1.
  - `open: true` then `open: false` on the same menu: both `applied`, the operation `completed`, no menu in the frame.
  - 0 changes and 65 changes: `invalid_action_arguments`, no `results` member. No editor, and a wrong guard: every
    change `not_applied`.
- **SC-032.** `Profundum_PresentationBounds`, among the conformance checks. A request just inside a bound is never
  refused with `invalid_action_arguments`; one just outside always is, and the state is unchanged. [FR-053]

  | Bound | Inside | Outside |
  |---|---|---|
  | Identifier | 128 characters; 8 segments; a segment of 48 | 129; 9; 49 |
  | State query subset | 4096 | 4097 |
  | Changes | 1, 64 | 0, 65 |
  | `durationMs` | 1, 600000 | 0, 600001 |
  | `timeoutMs` | 1, 60000 | 0, 60001 |
  | `schemaRevision`, `schemaGeneration` | 1, 2^31 − 1 | 0, 2^31 |
  | Request document | 1048576 bytes | 1048577 bytes |

  Also refused: an unknown argument key, arguments on an action that takes none, and an operation name outside the
  eleven. Every response, event and error message of the case is searched for an address, a tag number from 9000 to
  9999, a VSTGUI or Profundum view class name, a control-tag name and a hyphenated `uidesc-label`: 0 hits. One exemption, in the schema document only: the control-tag names `Character`, `Mass` and `Polyphony`, which are also the sidecar titles that FR-016 (Q2) makes labels word for word.
- **SC-033.** `Profundum_PresentationHighlightPixels`: the frame is rendered offscreen with and without a highlight, for
  one element of each of the five types that can be highlighted. A pixel counts as changed when a channel differs by
  more than 2 of 255. [FR-028]
  - Changed pixels exist, and none lies further than 1 pixel outside the element's rectangle. At zoom 100 % and
    content scale 1 none lies further than 1 pixel inside the 2-unit outline either: no fill, tint or inner glow.
  - On each of the four edges, and in each of the four corner pixels (square corners), the colour `#40E0FF` is found
    within 8 of 255. That colour differs from the token `highlight` by at least 48 of 255 in one channel.
  - With the preset browser open the two renders are equal inside the browser's opaque panel. Outside it, where the
    browser only dims the editor, the outline is dimmed too and never has its full colour.
- **SC-034.** `Profundum_PresentationMenuPicks`, for each of the 13 menus, opened by the API and by a user-side change.
  [FR-025, FR-043, DS6]
  - Picking another row in process gives exactly one `beginEdit`, `performEdit` and `endEdit`, with that row's
    normalized value. The popup is then reported closed, by an event without an `operationId`.
  - Dismissing the menu before it is fully drawn ends the `open` as `failed`, `action_execution_failed`,
    `closed_by_user`, with 0 edits.
  - A pick followed at once, before any timer tick, by each of an API `close`, a page change, a reset, the editor
    closing and `terminate`: the picked value reaches the host exactly once.
- **SC-035.** `Profundum_PresentationSchemaChanged`: a test seam raises the generation from 1 to 2. The receiver gets
  exactly one `schema_changed` through the real transport, with `schemaRevision` 1, `schemaGeneration` 2, the next
  sequence number and no `operationId`. Schema and state then report 2, and a request guarded with 1 fails with
  `schema_revision_mismatch` and both values. A source check finds no call of the seam outside the tests. [FR-054, DS11]
- **SC-036.** `Profundum_PresentationElementText`: for all 275 elements the identifier passes `isValidElementId`, the
  label has 1 to 64 and the description 1 to 512 characters, and the search of SC-032 finds nothing in any of the three, with SC-032's exemption for exactly the titles `Character`, `Mass` and `Polyphony` (FR-016, Q2).
  A seeded negative for each search rule is found. [FR-016]
- **SC-037.** Every presentation case ends with the check of FR-056: the seeded update state is byte-equal and the
  redirected folder holds no other file, so no update check ran. Seeded negatives: a changed seed and an extra file each
  fail the check. [FR-056]
- **SC-038.** `Profundum_PresentationHeadlessEditor`: the ON controller opens and closes in the existing
  `HeadlessEditor`, which has no platform frame, without a crash. `open` on a menu then fails with `popup_not_shown`.
  [FR-025, DS5]

- **SC-039.** `Profundum_PresentationSupersededOpen`: with an `open` still `pending` (alpha below 1), each of `close`,
  `open` of another menu, `open` of the preset browser, `select` of another page and a reset, and once each the same
  through `set_presentation_state` on either side. [FR-057]
  - The later request's view change is made in the first drain after it, before the first menu's fade-in could end.
  - The first operation ends `cancelled`, `operation_cancelled`, reason `superseded`, with exactly one terminal event;
    `defaultDisposition` of that code is "none".
  - A later request that fails validation leaves the first operation `pending`, and it then completes.
- **SC-040.** `Profundum_PresentationOpenTimeoutCancel`: an `open` whose menu is on screen with alpha below 1 reaches
  its `timeoutMs` (test clock), and another one is cancelled, each for a perform action and for
  `set_presentation_state`. The events are, in order, the state event of the close with the `operationId`, then the one
  terminal event: `failed` / `operation_timeout`, or `cancelled`. No menu view is left in the frame, the state says
  `open: false`, and the host records 0 edits. [FR-058]
- **SC-041.** `Profundum_PresentationLook`: every colour field of the menu theme equals the `panel`, `text` or `accent`
  colour read from the editor description (background `panel`, text `text`, selected background `accent`), and its font
  equals `label-font`. In an offscreen render the open menu's background and the shown tooltip's background are `panel`
  within 8 of 255, the tooltip's frame is `accent`, its text colour is `text`, and its font is `label-font`. Beside the
  menu's text no pixel of a control behind the menu is left (more than 0 such pixels before it opens). [FR-059]

**Lifecycle (add. §14.3)**, also tagged `[lifecycle]`
- **SC-015.** `Profundum_PresentationLifecycle`. [FR-042, FR-044, FR-045, FR-052]
  - Requests answer as section H says before the editor, after opening, after closing, after reopening and after
    `terminate`.
  - `get_lifecycle_status` is compared at five points:

    | Point | Editor exists, visible, operations available | Not ended |
    |---|---|---|
    | before the first editor | no, no, no | 0 |
    | editor open | yes, yes, yes | 0 |
    | one request from a second thread, not drained yet | yes, yes, yes | 1 |
    | editor closed | no, no, no | 0 |
    | editor reopened | yes, yes, yes | 0 |

  - Closing with an operation that has not ended: `cancelled`, `operation_cancelled`, reason `editor_closed`, no
    terminal event, and the record can be read before and after the next editor opens.
  - `terminate` with the editor closed: 0 operations are open, no event is sent, later calls return a transport failure.
  - `terminate` with the editor open, a menu, a highlight, a tooltip and an operation that has not ended: the operation
    is resolved as above (read through a test observer of the tracker, because the transport no longer answers), 0
    events come afterwards, no overlay and no listener is left, and the later `removed()` runs safely.
  - The reopened editor shows the default state. `Profundum_Editor_PageSwitch` passes in both builds (DS7).
- **SC-016.** `Profundum_PresentationMenuOpenAtClose`, on a real frame: the editor closes with a menu open; no crash and
  0 host edits. [FR-042, FR-043]
- **SC-017.** `Profundum_PresentationDestroyDuringRequests`: 200 rounds of opening and closing the editor while another
  thread sends requests; every request sent to a live controller is answered; 0 events after `terminate`; the
  controller's reference count returns to its start value. Then 50 rounds with a new controller each, in which
  `terminate` races the requests. In each, one call is held inside the adapter by the test's own response stream:
  `terminate` returns only after that call has returned, and every later call returns a transport failure. [FR-007,
  FR-045, FR-046]
- **SC-018.** The `[presentation][lifecycle]` cases pass under AddressSanitizer with 0 reports, in `build-asan`
  configured ON with installs OFF. Run by an agent, alone, as in Phase 3 SC-007.

**Audio and threads (add. §14.4)**
- **SC-019.** `Profundum_PresentationChangesNoParameter`: a sweep of every action of every element, plus a refused one
  for each unsupported action. Every registered parameter has the same normalized value before and after, the component
  state bytes are equal, and the host records 0 edits.
  [FR-004, FR-041]
- **SC-020.** `Profundum_PresentationThreads`: 1,000 operations from a second thread while a third runs `process()` with
  notes and automation. All complete; the off-UI-thread change count is 0; the audio thread takes a presentation lock 0
  times. Seeded negatives show that both counters can count. A source check finds no presentation header in
  `plugins/profundum/src/processor/`. This is not a timing case: Phase 3 measured the timing (`P3-06`: p99.9 of 3.4 µs
  with presentation running, 3.9 to 4.7 µs without), and `process()` does not change here. [FR-038 to FR-040]
- **SC-021.** `Profundum_PresentationWithAutomation`: while operations run, 20 parameters on both pages are changed the
  way a host changes them; each bound view shows its new value. [FR-041]

**Nothing else moved**
- **SC-022.** OFF tree, `build/windows-x64-release`: `node tools/run-gate.js --share 4 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests`
  is green, without a change to any existing assertion. It contains `checkPresetStatePaths`,
  `Profundum_ProcessAllocatesNothing` and `Profundum_CommittedPresetTreeMatches` (all 73 presets). The ON tree passes the
  same filter. [FR-004]
- **SC-023.** ON and OFF sound alike: `Profundum_BlockRate_ReferenceFingerprint`, run by name in each tree, and
  `node tools/compare-block-rate-fingerprints.js <off.csv> <on.csv>` exits 0. It compares with tolerances, never with a
  digest. [FR-004, R-OPT]
- **SC-024.** These exit 0: `lint-presentation-api-guard.js`, `lint-plugin-editor-baseline.js`,
  `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-option-menu-popup.js`,
  `lint-process-allocation-probe.js`, `lint-block-rate-probe.js`. No baseline file grows. `git diff` over the phase is
  empty for `plugins/profundum/resources/`, `src/processor/`, `src/parameters/`, `src/preset/`, `src/engine/`,
  `src/plugin_ids.h` and `tests/block_rate_baseline.txt`. [FR-001, FR-004]
- **SC-025.** Zero compiler warnings in both trees (`tools/check-build-warnings.js`).
  `./tools/run-clang-tidy.ps1 -Target profundum -BuildDir build/windows-ninja -Jobs 4` is clean; that tree is configured
  ON with installs OFF, so it sees the guarded code.
- **SC-026.** Lane B11: the ON bundle holds the interface (`check-presentation-absent.js` exits 1 on it, the positive
  control); `KrateDemoFixture_ProfundumThroughBundle` passes; pluginval at strictness 5 exits 0 on it. [FR-005, FR-048]
- **SC-027.** Lane U11: the OFF bundle holds nothing of the interface (exit 0); pluginval at strictness 5 exits 0 on it.
  The screenshot cases rendered by the OFF build and by the ON build are pixel-equal to the base render that lane S11
  made before the first code change. All three renders go to scratch folders with `--out`; nothing under
  `plugins/profundum/images/` is written. **User ruling, 2026-12-25:** the base render of 03:15 is replaced by a render
  of the same code (the phase base, from its own checkout) made the same afternoon, because S11's render differed from
  every later one, the phase base's own included (`evidence/records/u11-diagnosis.md`). The tolerance stays 0.
  [FR-001, FR-002]
- **SC-028.** Lane W11: the ON bundle in a real window. Every step of the lane's script completes, and the main loop
  marks each captured frame yes. The spike runs twice, on a redirected profile whose `ui_state.json` says `zoom_percent`
  100 and then 150. Each run must deliver these 14 frames, and a missing one fails the lane: [FR-023 to FR-030]
  - the pages: MAIN, SECTIONS, MODULATION, SETTINGS;
  - the popups: menu `the_anchor.anchor_waveform`, menu `shape_character.character_type`, the preset browser;
  - the tooltip `the_mass.core_depth.tooltip`;
  - the highlights: `the_mass.core_depth`, `section.core_spectrum`, `page.modulation`, `the_mass.harmonic_display`, and
    one highlight behind the open preset browser;
  - the default state after a reset, with nothing left over.
  The main loop marks a menu or tooltip frame yes only if it is drawn in the editor's own colours and font (FR-059).
- **SC-029.** CI, on the roadmap pull request: `demo-ci.yml` job `native-windows` is green with FR-049's steps, and
  `ci.yml` job `build-windows` finds no presentation code in `Profundum.vst3` (:756). Status until then: PENDING-CI.
  [FR-049]
- **SC-030.** A `node --test` file under `specs/krate-demo-phase11/evidence/` checks the sources and documents, each
  rule with a seeded negative:
  - no guarded file under `plugins/profundum/src/controller/` or `src/ui/` names a Win32 header or type, calls
    `IPlatformFrame::showTooltip`, or calls `setupGenericOptionMenu(false)`;
  - of the presentation tests, exactly one helper file includes `windows.h`, for the parent window of DS12. It neither
    calls `ShowWindow` nor passes `WS_VISIBLE`, and no presentation test names `SendInput` or posts a window message;
  - of the presentation tests, only the session class's file creates a controller or an editor (FR-056); SC-038 gets its
    controller there too;
  - no Profundum file includes a header of `apps/krate-demo/fixture-plugin`, and the phase adds no file under
    `plugins/shared/src` or `tests/test_helpers`;
  - each "Proved by" row of FR-047 names an existing Profundum case; `v1.lock.json` has no diff and its own test passes;
  - `evidence/identifier-review.md` covers exactly the identifiers of the committed listing, with a passed verdict for
    each of the eight checklist lines;
  - `plugins/profundum/CLAUDE.md` names the option; `MANUAL.md` and `CHANGELOG.md` have no diff;
  - the conformance checks reach Profundum only through their hook structure: their file includes no Profundum header;
  - the git history shows no commit after the closing commit of FR-017 that edits or removes an existing listing file,
    or that changes the listings without adding exactly the next revision's file (the seeded negative is a made-up
    history; before the closing commit exists, only the negative and the file set are checked).
  [FR-003, FR-006, FR-017, FR-047, FR-050, FR-051, FR-055, FR-056]

## Lanes that need the user or the main loop

No agent runs any of these, and none is in a gate. Each has a script under `specs/krate-demo-phase11/evidence/`, an
entry in `evidence/lanes.md` and a record under `evidence/records/`.

| Lane | Who | First | What is run | Record |
|---|---|---|---|---|
| S11 | main loop | Before the first code change of the phase; nothing else running | Capped build of `profundum_tests` in `build/windows-x64-release` (OFF), then `node tools/gen-screenshots.js profundum --out <scratch>/base`. No bundle is built, nothing is installed | `records/lane-s11/`: HEAD, a hash per image, and whether each equals the committed image (SC-027) |
| B11 | main loop | Nothing else running; the script checks that both install switches of `build/krate-demo-probes` are OFF | Capped build of `Profundum`, `krate_demo_fixture_tests` and the spike in the phase tree; the ON bundle check; `KrateDemoFixture_ProfundumThroughBundle`; `tools/pluginval.exe --strictness-level 5` on the ON bundle by path, with settings redirected | `records/lane-b11/` (SC-026) |
| U11 | main loop, after the user's step | **The user unloads Profundum from every host.** This build installs into the system VST3 folder and the preset folder | Capped build of `Profundum` in `build/windows-x64-release` (OFF); the bundle check; pluginval at strictness 5; `node tools/gen-screenshots.js profundum --out <scratch>/off`, the ON render with `--build-dir build/krate-demo-probes --out <scratch>/on`, and a pixel compare of both with the base render of S11 | `records/lane-u11/` (SC-027) |
| W11 | main loop, on the user's unlocked desktop, unattended | B11 passed for HEAD; notifications off; FFmpeg with `ddagrab`, as in Phase 3 lane W | The spike in window mode on the ON bundle: two runs, at zoom 100 % and 150 %, set by the seeded profile; the 14 frames of SC-028 in each | `records/lane-w11/`: `result.json`, frames, `judgement.md` (SC-028) |
| CI | **user** | The user opens the one roadmap pull request into `main` | `native-windows`, `build-windows` | job log lines in the compliance file (SC-029) |

Order: S11, then the code, then B11, W11, U11. Not needed: an authoring trial, voice files, and the CPU lane
(`process()` does not change).

## Contracts

| Schema | Version | Change here | Writer | Reader | Where the version is checked |
|---|---|---|---|---|---|
| Presentation API types and wire (`urn:krate-demo:presentation:v1:*`) | 1.0 | none; `v1.lock.json` stays equal | Profundum's provider through the shared codec | a host adapter; in this phase the tests and the spike | `negotiate_presentation_version`; the interface identifiers |
| Profundum's presentation schema (the element list) | `schemaRevision` 1, `schemaGeneration` 1 | new | Profundum | hosts; Phase 12 stores it in the project | the request guards (SC-004); Phase 12 compares it with the live plugin |
| Phase 6 sidecar `plugins/profundum/demo/metadata.json` | `schemaVersion` 1 | none | Phase 6 | the SC-003 test, which checks the version first | in that test |

The demo-file schema does not change, so `FORMAT.md` does not change.

## Safety

- **Where plugins are loaded from.** Tests build the controller in process. The one bundle test and the lanes load
  `build/krate-demo-probes/VST3/Release/Profundum.vst3` by explicit path, or the OFF bundle in its own tree. Never a
  system VST3 folder.
- **Installing.** Only lane U11 installs, after the user has unloaded the plugin. B11 checks the install switches before
  it builds.
- **Settings.** Every presentation case redirects the settings folder with `tests/test_helpers/scoped_settings_dir.h`
  and seeds a fresh update state (FR-056), so no test starts an update check, contacts the update server or touches the
  user's files; SC-037 checks it. The zoom store is in memory (`ui_tree_helpers.h`, `SharedInMemoryZoomStore`), and the
  preset directories are temporary. The lanes redirect the profile folders and seed the same file, as Phase 5 does
  (`lane-w5-window.mjs:89-96`).
- **Files written.** Tests write to a temporary directory. Lane scratch goes to `F:/tmp/krate-demo-phase11/`, records to
  the evidence folder. The screenshot tool always runs with `--out`, because without it the tool rewrites
  `plugins/profundum/images/`.
- **Stopping.** The lanes stop the spike through its own stop sequence, with the Phase 1 kill as the fallback. No test
  or lane plays through an audio device. SC-020 ends its notes before it stops the loop.
- **Test calls on views.** Gate cases call VSTGUI methods of the live views in process ("A user-side change" under
  Success criteria). That is test staging, exists only in test code, and is not a route the plugin or the host may use.
- **Never:** simulated mouse or keyboard input, a shown window in a gate, a write to ProgramData, a system plug-in
  folder or the user's settings outside lane U11, or a build of a bundle target by an agent.

## Edge cases

| Case | Behaviour |
|---|---|
| Unknown element name | `unknown_element`; nothing changes |
| A parameter ID used as an element name (`core.depth`) | `unknown_element`; the two name sets do not overlap |
| Element on a hidden page | `element_unavailable`; the plugin does not change the page by itself |
| Action during a user's knob drag | It runs; the gesture and its edits are untouched |
| The user picks a menu row after an API `open` | An ordinary parameter edit; the popup reports closed |
| The user closes a menu before `open` has completed | The operation ends `failed`, `action_execution_failed`, reason `closed_by_user` |
| The user picks a row and the menu is closed before its fade ends | The pick is applied first, with its one edit; then the close completes |
| Page changed while a menu is open | The menu closes first, then the page changes |
| A later host request closes a menu that is still fading in | It acts at once; the first operation ends `cancelled`, reason `superseded` (FR-057) |
| A pending `open` times out or is cancelled | The menu closes first, then the operation ends; no menu stays (FR-058) |
| Zoom or content scale changed with a highlight or tooltip shown | Both stay on their element. A menu may close, as VSTGUI decides; the state then says so |
| Preset loaded while something is highlighted | The highlight stays; the knobs move |
| Editor closed during a run | FR-042 |
| Controller terminated while its editor is open | FR-045; the later `willClose` touches no presentation object |
| Editor without a platform frame (a headless test) | The editor works; `open` on a menu fails with `popup_not_shown` |
| Host never registers an event receiver | Everything works; the host polls |
| Two Profundum instances | Separate providers, operations and overlays |
| Contract version the plugin does not know | Refused at negotiation; no operation is applied |
| OFF build in a host that wants presentation | `kNoInterface`; a parameter-and-MIDI demo still runs |
| Plugin crash or hang | Contained by the demo host (Phase 5); nothing new here |
| Stale demo file, ramps on a non-automatable parameter, recorder, voice files, catalog mismatch | Not reached; Phases 7, 9, 12 and 14 |

## New components

Names are proposals; the plan may change them within the folders FR-001 allows.

| File | Purpose |
|---|---|
| `plugins/profundum/src/controller/presentation_schema.{h,cpp}` | The element table and the schema built from it |
| `plugins/profundum/src/controller/presentation_provider.{h,cpp}` | `IPresentationProvider`: checks, queue, snapshot, records, events |
| `plugins/profundum/src/ui/presentation_bindings.{h,cpp}` | Finds each row's view; rectangles in design coordinates |
| `plugins/profundum/src/ui/presentation_overlays.{h,cpp}` | Highlight and tooltip views |
| `plugins/profundum/src/ui/presentation_menus.{h,cpp}` | Menu listener, open and close (DS6) |
| `plugins/profundum/tests/unit/presentation/` | The cases of SC-001 to SC-021 and SC-031 to SC-041; the conformance checks in a file of their own; the session class of FR-056; the never-shown parent window of DS12 |
| `plugins/profundum/tests/data/presentation-schema.r1.txt` | The committed listing of FR-017; later revisions add `r2`, `r3` and so on |
| `specs/krate-demo-phase11/evidence/lane-{s11,b11,u11,w11}*.mjs`, `lanes.md` | The lanes |
| `specs/krate-demo-phase11/evidence/identifier-review.md` | The review record of FR-055 |

## Open questions

None. The roadmap defers no Phase 11 decision to this spec.

## Review notes

For the challenge step; each is decided above, and these are the places where a decision could be wrong.
1. **DS6 is unproven.** It rests on reading VSTGUI, including how a frame numbers its modal sessions, which VSTGUI does
   not promise. It is checked at run time and proved first. The contract left this open: in `P3-08` the generic menu was
   closed only by closing the editor.
2. **DS1 departs from the roadmap's wording** ("built from the live editor") because the contract requires an answer
   without an editor.
3. **DS7 changes what an ON user sees** when the editor is reopened, and gives one existing test a second expectation.
4. **DS12 is an assumption** until the first real-frame case has run, and nearly every editor case now rests on it. A
   search for `CreateWindow` under `apps/`, `tests/` and `plugins/` found no editor test that uses a never-shown parent
   window. It is proved first, with DS6. If it fails, the phase stops and reports.
5. **DS4 exposes 128 tooltips** where the contract's Profundum section speaks of 129.
6. **DS11** leaves one of the roadmap's "six events" without a Profundum occasion. The event is still implemented and
   proved, through a test seam (SC-035).
7. The counts were taken from `editor.uidesc` at `7de2bdfed` by script. SC-002 is what keeps them true.

From the review round of 2026-12-25. Points 8 and 9 were rejected in part; everything else is applied. 10 and 11 are notes:
8. **Rejected in part: an operation that has not ended at `terminate` with the editor closed.** That state cannot occur.
   Closing the editor resolves every operation (FR-042), and without an editor a new one is refused with
   `editor_unavailable`. SC-015 therefore checks that the count is 0 there, and puts the open operation in the case
   where the editor is still open.
9. **Rejected in part: equal renders with the preset browser open.** The browser covers the frame with an opaque panel
   inset by 40 units and only dims the margin (`preset_browser_view.cpp:26`, :142-164). A highlight there shows through,
   dimmed, exactly as the control does. SC-033 requires equal pixels inside the panel and a dimmed outline outside it.
10. **"Editor visible" means that the plugin's frame is open** (FR-052), as in the fixture
    (`fixture_provider.cpp:541-552`). It does not say whether the host's window is covered or minimised.
11. **Follow-up outside this phase.** The existing headless Profundum editor cases open an editor without redirecting
    the settings folder, so they can start an update check today. This phase does not change them; it only keeps its own
    cases clean (FR-056).
