# Feature Specification: Krate Demo Phase 17: Shared Presentation SDK, Conformance Suite and Documentation

**Spec slug:** `krate-demo-phase17`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 17 (:1707-1748). Decisions log R-OPT (:26-34, the optional Windows-only
build), S1 (no AI inside); D7 (:388, popups, tooltips and highlights in the plugin frame), D9 (:390, the conformance suite is
a test-helper probe with a lint ratchet; confirmed by this phase), D10 (:391, the fixture lives outside `plugins/`); layout
(:551-558); Dependency Graph: Phase 17 needs 11 and 13.
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): addendum §12 (:1811-1826), §13 (:1828-1851),
§14.1 to §14.4 (:1857-1895), §14.6 (:1908-1921), §15 Phase E (:1975-1982), §16 (:1984-1999).
**Contract:** `specs/krate-demo/contracts/presentation-api.md`, version 1.0, frozen in Phase 3. This phase does not change it.
Below, "contract" means that file.
**Depends on:**
- Phase 11: the reference implementation in Profundum (`specs/krate-demo-phase11/spec.md`). "P11 FR-nnn" means that file.
- Phase 13: the second implementation, in Seraphis (`specs/krate-demo-phase13/spec.md`). "P13 FR-nnn" means that file.

**External tools and libraries:** the roadmap names none for this phase, so no version was looked up.
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
The application contains no AI.
**Date:** 2026-12-26. Verified against `feat/krate-demo` at `65f795865`.

---

## Clarifications

### Session 2026-12-26

Basis: every answer below was chosen by the main loop while the user was away, under the user's blanket approval of
2026-12-25 ("Assume I use all your recommend Answers"). It is a blanket approval, not a specific ruling. The user gets the list
for a second look. Q4 departs from the spec writer's recommendation; the main loop's own recommendation is A.

- Q1, who finds the live view of a table row? A: one set of view keys in the helper (control tag, custom-view name, label, an enclosing place, and a class test that the plugin can supply). Both element tables and the words the oracles use are rewritten to it, a later plugin writes only rows, the committed schema listings stay byte-identical and no existing assertion changes. [FR-005, FR-012, FR-014, FR-015, FR-057, SC-007, SC-034]
- Q2, what does the helper serve beyond the two plugins? B: several panels now, each with its own expansion state, tested with a made-up table. Timed (animated) panels and scroll containers stay with Phases 19 and 20 and are refused loudly until then. [FR-005, FR-009, FR-058, SC-003, SC-035]
- Q3, must every plugin that calls the probe write its own oracle? B: the probe brings a shared frame walker and a plugin writes by hand only a short list (identifier, parent, how to find the view). Walker and list are independent of the plugin's element table and of the helper's bindings. Profundum and Seraphis keep their oracles behind the hooks, the fixture proves the walker in this phase, and the implementer's guide says what a further plugin must supply. [FR-032, FR-044, FR-059, SC-021, SC-036]
- Q4, does the code of this phase start before the open lanes of Phase 16? A: no. No code of this phase that touches `plugins/`, `dsp/`, `cmake/`, `extern/`, `apps/krate-demo/host/` or the root `CMakeLists.txt` starts before Phase 16 is closed on the present build (V16 with the voice files, A16, U16). The voice files are AI-generated and come from the user. The phase base is taken after that. Only the build stage waits; specification and plan are written now. The plan says what the main loop checks before it starts the build stage. If the user asks for the build stage earlier, B16 runs again before A16. [FR-060, SC-037]
- Q5, one test case per plugin or one per group, and what limit? A: one registered case per plugin. The limit is that the slowest shard of the gate is not slower than at the phase base, both measured the same way on the same machine; the case's own seconds come from `run-gate.js --case-times`. It is split only when it misses the limit. [FR-038, SC-005]
- Q6, how much of the real-window check runs again? A: all of it, 28 frames of Profundum and 38 of Seraphis, each opened and judged again by the main loop, on the user's unlocked desktop and with their agreement. The existing scripts run unchanged. The committed records of the closed Phases 11 and 13 are not lost, and this phase stores its own. [FR-055, SC-030]
- Q7, are the line limits of SC-009 a pass condition? B: a target, not a pass condition. The line counts are reported as the roadmap asks. The pass condition is that no machinery is left in a plugin (no mutex, timer, queue, provider or view class of its own), checked by a script. A figure above the target needs a reason per file in `compliance.md`. This holds for all three figures: 842, 917 and the total of 9,441. [FR-007, FR-018, SC-009]

## Overview

Profundum and Seraphis each hold their own copy of the Presentation API's machinery: about 4,600 and 4,800 lines, of which the
operation tracker, the menus, the overlays and the test seams are the same but for the plugin's name. Phase 17 takes the common
part into `plugins/shared`, turns the two copies of the conformance checks into one suite, and writes down how a plugin
implements the contract. After it, a further plugin (Phases 18 to 20) is mostly a table of its elements.

**What exists afterwards**
- A helper library in `plugins/shared/src/presentation/` that both product plugins use. A plugin keeps its element table, its
  parameter texts and one small adapter to its own editor.
- `Krate::TestSupport::checkPresentationConformance(hooks)`, called by Profundum, Seraphis and the fixture plugin. The fixture
  then holds the complete vocabulary: all eight element types and all ten actions.
- `tools/lint-plugin-presentation.js`: a plugin directory without that call, and not on a list that only shrinks, is red in CI
  and at commit.
- `specs/krate-demo/contracts/presentation-implementers-guide.md`.
- A check that the demo host and the orchestrator name no plugin and no element of a plugin.

**What does not change**
- The contract, its C++ header, the wire schemas and `v1.lock.json`.
- What a host sees of either plugin: same elements, same texts, same `schemaRevision` 1, same answers and events.
- A published plugin. The option stays OFF there and the helper is not even compiled.

## Scope

In scope:
1. The helper library, extracted from the two product implementations (section A).
2. Profundum and Seraphis moved onto it, with their behaviour kept (section B).
3. The conformance probe, used by both plugins and by the fixture, which gets the one element type it lacks (section C).
4. The ratchet lint, in CI and in the commit gate (section D).
5. The implementer's guide and the follow-ups in existing documents (section E).
6. The check for plugin-specific UI knowledge in the host and the orchestrator (section F).
7. The proofs that nothing else moved (section G).

Non-goals:
- The contract in any further plugin (roadmap :1748). The seven plugins without it go on the lint's list.
- `plugins/seraphis/demo/metadata.json` and everything else of Phase 18; `scroll_to` on a product plugin (Phases 19 and 20).
- Code in the helper for something no product plugin has: a scroll container, a panel that moves over time (timed or
  animated), host-side texts. Phase 19 (Gradus) and Phase 20 (Disrumpo) add them when a real plugin needs them (DS3). The one
  exception is several panels, which the helper serves now (FR-058).
- A new contract version, element type, action, capability, event or error code. A gap found in the contract is reported.
- A repair of the follow-ups Phase 13 wrote down: the three bugs of the published Seraphis editor, and the validator rule for
  covered elements (`specs/krate-demo-phase13/compliance.md`, "Follow-ups outside this phase").
- A move of the fixture onto the helper (DS2), and a shared class for the test sessions (Review note 5).
- Any change to the code of the demo host or the orchestrator, to the demo-file or catalog schema, or to `FORMAT.md`. Their tests
  and test data change only where they pin the fixture's element list (FR-056).
- Presentation code on macOS, on Linux or in a published plugin (R-OPT).

## Decisions this spec makes (DS)

- **DS1. The schema is declared by the plugin and checked against the live editor; it is not read out of the editor.** The
  roadmap lists "schema building from the live editor" as a duty of the helper (:1721-1723). The contract demands that the
  schema is answered with or without an editor and is equal both times ("Element metadata"), so an editor cannot be its
  source. Add. §13 allows a schema "assembled from structured metadata maintained alongside its GUI implementation". So:
  - the helper builds the schema document from the plugin's element table;
  - it binds every row to its place in the open editor: a view of its own, one segment of a strip that several rows share, or,
    for a row declared as a composite, the union of its children's views. A row that needs a view and does not have exactly one
    is an error a test sees;
  - the probe compares table and live editor in both directions (FR-032). That is the roadmap's demand that each plugin's
    schema reflects the running plugin (:1745-1746).
- **DS2. The fixture keeps its own implementation,** also for the element that DS6 adds. The roadmap moves Profundum and Seraphis
  (:1733), not the fixture. An
  implementation that shares no code with the helper shows that the probe tests the contract and not the helper. The two
  examples are therefore different on purpose: the fixture is the example of the whole vocabulary written by hand, Profundum the
  example of the helper.
- **DS3. The helper covers what the two plugins have, and several panels, and refuses the rest loudly.** It serves seven
  element types: tab, popup, panel, section, control, tooltip and region. It serves any number of panels, each with its own
  expansion state (FR-058). A table that declares a `scroll_container` is refused when the provider starts in a test (FR-009),
  and a panel that moves over time is refused when it is asked to move (FR-058), never served wrongly. The guide says so. Reason:
  "what is common is known, not guessed" (roadmap :1714); several panels are the one step beyond the two plugins (Clarifications,
  Q2).
- **DS4. The helper's view code is a library of its own.** The demo host links `krate_presentation_vst3`
  (`plugins/shared/CMakeLists.txt:188-200`), which has no VSTGUI. The helper needs VSTGUI, so it is a second static target,
  built only with the option ON.
- **DS5. Where the two copies differ, the better behaviour is taken for both,** and the table in FR-013 says which. Each is
  either not visible to a host with one editor, or a repair of a race that Phase 13 found after Phase 11 had closed.
- **DS6. The fixture gets a `section`, so that it is the complete vocabulary** (roadmap :1732, :1741). Today it has seven of the
  eight element types and all ten actions (`apps/krate-demo/fixture-plugin/src/fixture_provider.cpp:85-117`). Phase 3 named
  `section` among the things the fixture lacked and left it to this phase: "Phase 17 makes the fixture the complete-vocabulary
  example" (`specs/krate-demo-phase3/spec.md:94-95`). Panel, scroll container and region came with Phase 12. The one element
  that is added is as small as the type allows:
  - it has no parent, like Profundum's `section.header`, so a change of tab sends the same events as today;
  - it offers `highlight` and `clear_highlight`, as Profundum's 14 sections do;
  - its view lies in the free space to the right of the two tabs
    (`apps/krate-demo/fixture-plugin/resources/editor.uidesc`: the tabs end at x = 260 of 600);
  - the eight elements of today keep their identifiers, parents, actions and order. The fixture's `schemaRevision` rises from 2
    to 3, as the contract demands for a changed element list.
- **DS7. The lint's list can only hold the seven plugins it starts with.** "A baseline that only shrinks" is kept by the script
  itself: it refuses an entry that is not one of the seven names written in it. So a plugin added later must implement the
  contract or its first push is red, as with the other per-plugin probes.
- **DS8. The identifier check scans what the plugin-name check scans, minus one file.** `authoring/FORMAT.md` is left out: it
  holds `page.main` five times (:19, :24, :27, :1125, :1142), an element of the invented plugin of that document and by chance
  also one of Profundum. It is documentation for an author, holds no knowledge of a plugin and stays covered by the plugin-name
  check. Counted on 2026-12-26 with the 525 different identifiers of both committed listings and of the fixture, as whole tokens:
  0 hits in the other 326 files.
- **DS9. Each finding of the probe is a value, not a failed assertion inside the check.** The checks collect findings;
  `checkPresentationConformance` asserts that there are none. Without that a seeded negative could not be tested, and a probe
  that has never been seen to fail proves nothing.

---

## Functional requirements

### A. The helper library

- **FR-001. The ten contents of add. §13 each have a named place** (roadmap :1717-1720). Contents 1 to 6 exist and do not
  change:

  | # | Content | Place | State |
  |---|---|---|---|
  | 1 | Public C++ interface definition | `plugins/shared/src/presentation/presentation_contract.h` (`IPresentationProvider`, `IPresentationEventSink`) | exists |
  | 2 | Version and capability definitions | same file (`kApiVersion`, :39; the capability enum) | exists |
  | 3 | Standard element and action types | same file | exists |
  | 4 | Request and response structures | same file; wire form `presentation_wire_codec.{h,cpp}` | exists |
  | 5 | Event definitions | same file | exists |
  | 6 | Error codes | same file | exists |
  | 7 | Reference implementation or helper base class | `plugins/shared/src/presentation/helper/` | new |
  | 8 | Documentation of implementation requirements | `specs/krate-demo/contracts/presentation-implementers-guide.md` | new |
  | 9 | Conformance test suite | `tests/test_helpers/presentation_conformance_probe.h` | new |
  | 10 | Example implementations | `apps/krate-demo/fixture-plugin/` and `plugins/profundum/` | exist; named in the guide |

- **FR-002. The target.** `plugins/shared/CMakeLists.txt` gains one static library beside `krate_presentation_vst3`, inside the
  same `if(KRATE_PRESENTATION_API)`. It links `krate_presentation_vst3` PUBLIC and what the helper needs of VSTGUI and of the
  shared editor code (`plugins/shared/src/ui/krate_vst3_editor.h`). `profundum_core` and `seraphis_core` link it PUBLIC, because
  their `controller.h` depends on the option. `krate_demo_host`, the fixture and the headless `krate_presentation_vst3` do not
  link it. With the option OFF no helper file is compiled anywhere. (DS4, R-OPT)
- **FR-003. Placement rules.**
  - No helper file names the token `KRATE_PRESENTATION_API`, comments included: `tools/lint-presentation-api-guard.js` allows it
    only in a plugin's `src/controller/` and `src/ui/`.
  - `plugins/shared/src/presentation/` is part of the audio-thread lint's file set
    (`tools/lint-audio-thread-allocations.js:45` leaves out only `controller`, `ui`, `preset` and `update`), and that lint
    resolves an unclear call by name. A helper function whose name makes it look reachable from `process()` gets another name.
    The lint's file set and its baseline do not change, and no `rt-alloc-ok` mark is added.
  - No processor, engine or DSP source includes a path below `presentation/`.
  - Every name new in namespace `Krate::Plugins::Presentation` is searched for clashes first (CLAUDE.md, "ODR Prevention").
- **FR-004. The helper owns what is the same in both copies:**

  | Part | From (Profundum / Seraphis) |
  |---|---|
  | Provider: the eight-step checks, queue, snapshot, records, events, reset, state changes, timeouts, cancel | `controller/presentation_provider.*` |
  | Operation tracking: identifiers, 256 open and 256 kept operations | `controller/presentation_operations.*` |
  | Service: start, stop, editor opened and closing, the timer, the lifetime lock around each transport call | `controller/presentation_service.*` |
  | Schema document and capabilities built from a table; element look-up; tooltips derived from rows | the functions of `controller/presentation_schema.*` |
  | View state (expansion per panel, FR-058), visibility, availability, element state | `controller/presentation_view_state.h` |
  | Binding of rows to live views, live rectangles, shown parts | `ui/presentation_bindings.*` |
  | Editor facade: highlights, tooltips, popups, refresh on resize | `ui/presentation_editor.*` |
  | In-frame option menus and their theme | `ui/presentation_menus.*` |
  | Highlight and tooltip views, tooltip layout | `ui/presentation_overlays.*` |
  | Clock, lock probe, UI-thread check, test seams | `controller/presentation_test_seams.*` |

  This is the roadmap's list: schema building, operation tracking, UI-thread dispatch and lifecycle guards, the highlight
  overlay, the in-frame tooltip and popup presenter, reset, state capture and restore (:1721-1723).
- **FR-005. What a plugin gives the helper, and nothing more:**
  1. its element table: identifier, type, parent, label, description, related parameter, default, whether it has a tooltip, the
     key by which its view is found (one of the helper's keys, FR-057), and the source of its rectangle: its own view, one segment of a strip that several rows
     share, or the union of its children's views (a composite). These are the three sources Profundum has today
     (`plugins/profundum/src/controller/presentation_schema.h:44`); its composites are `section.motion` and
     `section.morph_modulation`, which have no view of their own (`presentation_schema.cpp:112-118`, :277-282);
  2. its parameter texts;
  3. its plugin identifier, `schemaRevision` and declared capabilities;
  4. its colours and font for menus and tooltips;
  5. a small adapter to its editor: read the selected tab of each tab group and the position of each panel; select a tab; move a
     named panel; open and close the preset browser; the part of the frame a named panel covers at a given position.
- **FR-006. The tab model.** The helper serves any nesting that the contract allows: tabs without a parent (Profundum's pages),
  tabs under a tab (Profundum's `page.advanced`), and tabs under a panel (Seraphis' `drawer`; any of several panels, FR-058). `selectedTab` is in the state
  exactly when a top-level tab group exists. The plugin declares the groups in the table; the helper has no plugin's page
  numbers in it.
- **FR-007. Threads, locks and lifecycle are the helper's duty alone.** After the move, no plugin file owns a mutex, a timer, a
  queue or an `IPresentationProvider` of its own. The rules are those of P11 FR-038 to FR-045 and P13 FR-047 to FR-052:
  - a request thread only checks and queues; views change on the UI thread in the timer's tick; no lock is held while a view
    changes or an event is delivered;
  - the audio thread takes none of these locks;
  - closing the editor and `terminate` end every open operation; `stop` waits for a call that is still inside the transport;
    after it no event is sent; identifiers go on rising over editors and over a re-initialised controller.
- **FR-008. What a request can touch.** The helper calls no parameter edit function and offers the plugin no hook for one.
  Every identifier, argument and collection is checked by the contract's bounds before use (add. §12).
- **FR-009. A wrong table is found by a test, before a host sees it.** A pure function checks a table; `shared_tests` and one case
  of each plugin call it. The probe does not: FR-019 forbids it the helper's headers. It names the row and the rule for each of: an identifier that breaks the rules or appears twice; an
  unknown or cyclic parent; a tab group without exactly one default; a label or description out of bounds; a tooltip without
  text; a composite without a child that has a view; a `scroll_container`; more than 4096 elements. More than one panel is not an
  error (FR-058). In a running
  plugin a refused table means that the service does not start: the transport answers `kNotInitialized`, and nothing crashes.
  Whether each row finds its view can only be seen in an open editor: the helper lists the rows it could not bind, and a test of
  each plugin expects that list to be empty. A composite is on it only when none of its children is bound.
- **FR-010. Drawn inside the frame, with no Win32.** Menus, tooltips and highlights keep the realisation rule of the contract
  ("Popups, tooltips and highlights") and D7. No helper file names a Win32 header or type, calls `IPlatformFrame::showTooltip`
  or sends input. Every `COptionMenu::popup` takes a completion callback (`tools/lint-option-menu-popup.js`).
- **FR-011. Test access.** The helper keeps the seams the present cases use: the clock, the observer of ended operations, the
  panel that refuses to move, the lock and UI-thread counters with their seeded negatives, a raised schema generation, a table
  bound anew. No product code calls one.

- **FR-057. One set of view keys, defined by the helper.** A table row finds its view by: a control tag, a custom-view name, a
  label, an enclosing place, and a class test that the plugin can supply, alone or combined as a row needs. The helper walks the
  frame and does the matching; no plugin keeps a matching function or key types of its own. Both element tables and the words the
  oracles use are rewritten to these keys, so a later plugin writes only rows (and a class test where a row needs one). The
  rewrite leaves the committed schema listings byte-identical (FR-014) and changes no existing assertion (FR-015).
- **FR-058. Several panels, no timed panels.** The helper serves any number of panels. Each has its own expansion state:
  `expand`, `collapse`, `open` and `close` of one panel change no other panel, and its state, the availability and the covered
  part of its content, `set_presentation_state`, capture and restore, and reset work for each panel on its own. An element whose
  uncovered part is not one rectangle is not served: an action that needs it on the screen fails with
  `action_execution_failed`, `panel_shape_not_served`. A made-up table
  in `shared_tests` proves it. A panel that moves over time (timed or animated) is not served before Phases 19 and 20 and is
  refused loudly: when the adapter's move returns and the panel is not at the asked position, the operation fails with
  `action_execution_failed` and the reason `panel_not_moved`, as Seraphis answers today. It is never reported `completed`, and
  the helper never waits for it.

### B. Profundum and Seraphis on the helper

- **FR-012. Both plugins implement `IPresentationTransport` through the helper.** What remains of
  `src/controller/presentation_*` and `src/ui/presentation_*` is the material of FR-005:
  - **Kept as declarations:** `src/controller/presentation_schema.cpp` with the element table and its row builders, and
    `src/controller/presentation_parameter_texts.h`. `presentation_schema.h` keeps only the access to the
    table and the declarations of the plugin's class tests. The words for finding a view (today `ViewKeyKind` and `ViewClass`,
    which the oracles include) are replaced by the helper's keys (FR-057). The functions that build the
    schema and the capabilities, find an element and derive the tooltips move to the helper.
  - **Deleted, not kept beside the helper:** every other file that FR-004 names as a source, in both plugins:
    `presentation_provider.*`, `presentation_operations.*`, `presentation_service.*`, `presentation_view_state.h`,
    `presentation_test_seams.*`, `presentation_bindings.*`, `presentation_editor.*`, `presentation_menus.*` and
    `presentation_overlays.*`.
  - **New:** the adapter of FR-005 item 5.
  - The `#if KRATE_PRESENTATION_API` blocks in both `controller.{h,cpp}` change only where a name or a signature of the service
    changes, and in Profundum also in `didOpen` and `willClose`, for rows 1 and 3 of FR-013 (plan, PD5).
- **FR-013. Where the copies differ, both plugins behave as follows:**

  | Difference today | Taken for both | Visible effect |
  |---|---|---|
  | Seraphis skips a queued operation that a receiver has ended by closing the editor (P13 FR-050); Profundum applies it | Seraphis' rule | Profundum: a second editor no longer gets an operation of the first |
  | Seraphis reports ended operations to the test observer outside the locks; Profundum inside | Seraphis' rule | none |
  | Seraphis serves the editor opened last and ignores the close of another (P13 FR-051); Profundum assumes one editor | Seraphis' rule | Profundum: defined behaviour with two editors |
  | Profundum runs pending deferred updates when an editor opens, so a second menu of one parameter has its rows; Seraphis does not | Profundum's rule | none expected; Seraphis' menu cases prove it |
  | Seraphis reads rectangles from the live views at each use; Profundum once | Seraphis' rule | none on Profundum, whose layout does not move |
  | Seraphis answers `element_not_shown` for an element without a shown part; Profundum has no such answer | Seraphis' rule, with the covered part given by the plugin | none on Profundum, where nothing covers an element |
  | Seraphis reads tooltip texts once when the editor opens; Profundum at each show | Seraphis' rule | none on Profundum |
  | Each finds and closes the preset browser its own way (P13 PD8: Seraphis hides it and never removes it) | each plugin's own, in the adapter | none |
  | Property not offered by the type (`invalid_action_arguments`) against action not offered by the element (`unsupported_action`) | the contract's steps 6 and 5, which both follow for their own types | none |

  The plan may find more differences. Each gets a row there, and a visible effect on either plugin needs a reason in it.
- **FR-014. The identity of both plugins to a host is kept.** The committed listings
  `plugins/profundum/tests/data/presentation-schema.r1.txt` and `plugins/seraphis/tests/data/presentation-schema.r1.txt` are
  reproduced byte for byte. `schemaRevision` stays 1 in both and no new listing file is added.
- **FR-015. The existing presentation cases are the safety net and keep their assertions.** Every case tagged `[presentation]`
  in `profundum_tests` and `seraphis_tests` stays, under its name. Edits are limited to includes, namespaces, the test-access
  class and the calls that move to the probe. `evidence/test-edits.md` lists every changed test file with one line on what
  changed and why no assertion lost meaning. The words an oracle uses to find a view change to the helper's keys (FR-057) with
  no change of an assertion. A case is removed only when the probe holds the same check, and the list then
  names both.
- **FR-016. Two gaps of Profundum get tests first,** seen red on the unmoved code: an operation queued behind one whose
  receiver closes the editor (row 1 of FR-013), and two editors on one controller (row 3).
- **FR-017. The view roster of Seraphis.** `Seraphis_Phase11_ViewSurface_IsExactlyThreePlusSubController`
  (`plugins/seraphis/tests/unit/controller/custom_view_test.cpp`, rules at :2021-2110) demands exactly two presentation views in
  the plugin's own `presentation_*` headers. After the move these headers hold none.
  - The product part of the test does not change: three views, their bases and the allowed bases.
  - The presentation part then says: no view class in a `presentation_*` header of the plugin, and each such header lies whole
    inside `#if KRATE_PRESENTATION_API`. The rule "exactly the highlight and the tooltip view" moves with the views, to a case
    over the helper's headers in `shared_tests`. Each rule keeps its seeded negative.
  - `plugins/seraphis/CLAUDE.md` (:88-92) is amended to say the same.
- **FR-018. The line counts are reported.** `compliance.md` gives, for each plugin, the lines before and after, split into
  declarations and the rest, and the lines of the helper. A script counts them by these rules. Blank and comment lines count.
  - A class test that a plugin supplies (FR-057) is a function body and counts in the rest.
  - **Declarations** are the lines of `presentation_parameter_texts.h`, and of `presentation_schema.cpp` from the top of the file
    to the end of the element table. They hold only data and `constexpr` functions that return a row, a key or a place of the
    table. The script fails on any other function body there.
  - **The rest** is every other line of a `presentation_*` file under `src/controller/` and `src/ui/`, whatever is behind the
    table in `presentation_schema.cpp`, and every line that the phase adds inside a `#if KRATE_PRESENTATION_API` block of another
    file below the plugin's `src/`, `controller.{h,cpp}` included, compared with the phase base. So code cannot leave the count
    by moving to another file.

  The figures are a report with a target (SC-009), not a pass condition. `compliance.md` gives a reason per file when a plugin's
  "rest" is above its target, and when the total of the helper and both plugins is above 9,441.

  Before, counted by the same rules at `65f795865`:

  | | Declarations | The rest | Total |
  |---|---|---|---|
  | Profundum | 955 (texts 477, table 478) | 3,656 | 4,611 |
  | Seraphis | 846 (texts 514, table 332) | 3,984 | 4,830 |

### C. The conformance suite

- **FR-019. One probe.** `tests/test_helpers/presentation_conformance_probe.h`, namespace `Krate::TestSupport`, function
  `checkPresentationConformance(hooks)`. It merges `presentation_conformance_checks.{h,cpp}` of both plugins, which were written
  for this (P11 FR-051, P13 FR-059, P13 PD12), and both copies are deleted. It includes the contract header, the codec, the
  transport, VSTGUI for the frame walker (FR-059), and no header of a plugin, of the helper or of the fixture.
- **FR-020. It learns the plugin only through hooks and through the schema.** No element name is written in the probe; it picks
  elements by type and action from the schema the plugin returns. This is the complete list of hooks. "Products" are Profundum
  and Seraphis; their present seams move to the helper (FR-011).

  | Hook | Used by | What is behind it |
  |---|---|---|
  | Open and close the editor; run one tick; the transport; the events since the last call | all | the test sessions of the three |
  | See an event while it is being delivered | FR-026, FR-028 | Seraphis' `observeEvents`, for all three |
  | The state, read from the live views | FR-024, FR-026, FR-028 | the oracles; `FixtureTestAccess::views` |
  | Each live view and its element, or the reason why it has none | FR-032 | the probe's frame walker (FR-059) with the caller's short list, or with the products' oracles |
  | The rectangle an element shows, and each drawn highlight: in design units and in window pixels | FR-027 | the oracles; the fixture's frame |
  | Each drawn tooltip with its text, and the text that belongs to an element | FR-026 | the live view's tooltip attribute; for the fixture its one text, written by hand |
  | Set the editor zoom and the content scale, or the statement "no zoom" | FR-027 | the sessions' `setZoom` and `setContentScale`; the fixture never enables the zoom and says so |
  | A change of tab as a user makes it, by a direct call on the live view | FR-026 | the oracles' user-side functions; the fixture's tab view |
  | Advance the presentation clock | FR-027, FR-031 | the seam `clock` of all three |
  | Make the next apply on a given element fail, and undo that | FR-029, FR-030 | products: the table bound anew with a wrong key for that row; the fixture: `failApplyOn` |
  | `terminate` and re-initialise the controller; its reference count | FR-033 | the sessions; one `addRef` and `release` |
  | Run `process()` with notes and automation; every parameter value; the component state; the edits the host received | FR-034 to FR-036 | the sessions |
  | The count of presentation locks by thread, and of view changes off the UI thread | FR-034 | the counters of FR-011; `FixtureLockProbe`, `FixtureUiThreadCheck` |
  | Provoke one violation of each of the two counters | FR-034 | the seeded violations that the present cases use |
  | Names that no document may hold | FR-025 | a list of the caller |
  | The length of the hang guard; 10 s when not given | FR-037 | a number |

- **FR-021. What a plugin declares, the probe tests.** For every action any element offers, the matching check runs. A hook that
  such a check needs and the caller left empty is a finding, not a skipped check; "no zoom" is a statement and not an empty hook.
  The probe returns a list of the checks it ran, with the element types and actions it used and their numbers. The complete
  function prints it in one line that begins with a fixed word and the plugin's identifier. A group called alone, as the seeded
  negatives do, prints none, so each implementation has one such line per run (SC-012).
- **FR-022. Each group runs once per executable.** The groups are functions of their own, and the complete function calls them
  all; it is what the lint looks for. The thirteen places where a case of the two plugins calls a single check today
  (`checkDiscovery` and its siblings) drop that call, because the complete function now makes it; `test-edits.md` names the
  group for each. The case keeps everything else it asserts, and is removed under FR-015 only when nothing is left. Inside the
  complete function one sweep over the elements serves every check that can use it. The sweep leaves out no element and no
  action.

**Interface group (add. §14.1, §12)**
- **FR-023.** The version is discovered; a range without major 1 is refused. Capabilities and schema pass the contract's own
  validators. Two schema calls are equal, with and without an editor. Every identifier follows the rules. Every action an
  element offers belongs to its type and has its capability.
- **FR-024.** Each error code that a request can cause: unknown element, unsupported action, wrong arguments, no editor, element
  not available, wrong `schemaRevision` or `schemaGeneration` with expected and actual values. For each pair of neighbouring
  steps of the contract's precedence that the schema allows, a request that breaks both gets the lower one's error. The state is
  unchanged after every refusal. While a mutating request waits for the next tick, each query is answered at once from the
  published snapshot, which still shows the state before the request.
- **FR-025.** Every bound of the contract's table that a request can reach, on both sides of it. No document holds an address, a
  coordinate, a view tag or a name from the caller's list of internal names. An operation name outside the eleven is refused.

**Behaviour group (add. §14.2)**
- **FR-026.** Tabs, popups, tooltips, panels and scrolling:
  - For each tab: `select` makes it the one selected tab of its group, and its content is what the live editor shows.
  - A change of tab, once by the host and once as a user makes it, clears the subtree that it hides: an open popup, a visible
    tooltip and a highlight in there are gone, each with its own state event before the events of the change. No hidden element
    reports `open`, `tooltipVisible` or `highlighted` as set (contract, "Visibility and availability").
  - For each popup: `open` and `close`. At most one is open; opening a second one first closes the first, as a state change of
    its own before the new one's.
  - For each tooltip: `show_tooltip` shows a view inside the frame with the plugin's own text for that element, and
    `hide_tooltip` removes it. At most one is visible; showing a second one first hides the first, as a state change of its own
    before the new one's.
  - For each panel: `expand` and `collapse`, with the state event before the terminal event and `completed` only at the final
    position.
  - For each element with `scroll_to`: afterwards it lies in view inside its scroll container, and `scrollFraction` says what the
    live view says.
- **FR-027.** Highlights:
  - For each element with `highlight` that shows: the drawn highlight lies on the part of that element that shows, each edge
    within 0.01 design units, and within 0.05 window pixels after zoom and content scale; and nowhere else. This holds at each of
    the five zoom steps, and at zoom 100 % also with content scale 1.25 and 2. The highlight follows a change of scale without a
    new request. The bars and the steps are those of P11 SC-007 and P13 SC-012. A plugin that says it has no zoom is measured at
    100 %.
  - A `highlight` without a `style` reports `demo_focus`. A second `highlight` on the same element replaces style and duration.
  - `clear_highlight`, `clear_all_highlights` and the end of `durationMs`, reached on the clock hook, leave no highlight view in
    the frame, and the operation completes only then. The end of a duration is a state event without an operation.
  - One more than the declared maximum is refused.
- **FR-028.** After each step the reported state equals the state read from the live views, for every element and every property
  of its type. When an `action_completed` is delivered, the live views already show what was asked for.
- **FR-029.** The event rules: state events first, one terminal event per operation, rising sequence numbers, and only the
  terminal event for a request that changes nothing. A failed action is reported failed, with its reason, in the answer, the
  record and the event.
- **FR-030.** `set_presentation_state`: one invalid change stops all; one result per change. `reset_presentation_state` returns
  every element to its declared default. If `state_restoration` is declared, a captured state comes back, in the same and in a
  new editor.
- **FR-031.** Operations: a timeout, reached on the clock hook; a cancel; a cancel after the end; the 257th open operation
  refused; 256 finished records kept. Operation identifiers rise strictly over the whole run and over two editors, one after the
  other, and none is used twice.

**Schema against the editor (add. §13, roadmap :1745)**
- **FR-032.** The caller's hook reads the live editor and returns each view a user can operate or a demonstration can point at,
  with the element it belongs to or a stated reason why it has none. The probe compares in both directions:
  - **From the schema to the editor.** Each element is shown in exactly one of these ways, and the hook says which: by one live
    view of the matching kind; by one segment of a strip that it shares with its sister tabs; as a composite, whose rectangle is
    the union of its children's views (Profundum's two sections of FR-005); or, for a tooltip, by its parent's view, which has a
    tooltip text. A composite is accepted only for an element that has children and whose children are shown.
  - **From the editor to the schema.** Every view the hook returns has an element or a reason.
  - A related parameter that the view is not bound to is a finding.

  The hook reads the views and never the plugin's element table or the helper's bindings. The walking is done by the probe's
  shared frame walker (FR-059). For the first direction and for the look-up of each walked view, Profundum and Seraphis keep
  their hand-written oracles (`presentation_oracle.{h,cpp}`) behind the hooks; the fixture and a further plugin give the
  walker their short list. An oracle may use the names of the helper's key types (FR-057), never its matching or binding code.
  The present check of the second direction does not serve, because it asks the bindings and the row table
  (`plugins/profundum/tests/unit/presentation/presentation_schema_test.cpp:246-279`).

- **FR-059. The shared frame walker.** The probe brings a walker over the live frame (beside the probe in
  `tests/test_helpers/`). A plugin writes by hand only a short list, one entry per element: identifier, parent, and how to find
  the view. A view that is deliberately without an element is an entry with a reason in place of the identifier. The walker
  returns what the hooks of FR-032 need: each view with its element or reason, and each element with the way it is shown. A view
  it finds that no entry covers, and an entry that finds no view or more than one, are findings. Walker and list are independent
  of the plugin's element table and of the helper's matching and bindings. The fixture uses the walker with its short list and so
  proves it in this phase; Profundum and Seraphis use it to walk, with their oracles as the look-up.

  A wrong key in the plugin's table is not seen here, because neither side of this comparison reads it. The highlight check sees
  it (FR-027): the operation on that element fails with `view_not_bound`. So does the helper's list of unbound rows (FR-009).

**Lifecycle group (add. §14.3)**
- **FR-033.** Before an editor exists the five editor operations answer `editor_unavailable` and the other six answer normally.
  After it opens all work. Closing it with open operations ends each one with the reason `editor_closed`, and no event of them is
  sent. A new editor starts in the default state with no old operation in it. Requests from a second thread while the editor
  opens and closes, and while the plugin shuts down, are all answered or refused by the transport; nothing crashes; after
  shutdown no event arrives; the controller's reference count is what it was.

**Audio and threading group (add. §14.4)**
- **FR-034.** While at least 1,000 operations run from a second thread, a third runs `process()` with notes and automation. The
  audio thread takes 0 presentation locks. Every view change happens on the UI thread. The probe first makes each of the two
  counters count once through a seeded violation, so that a zero means something.
- **FR-035.** A sweep over every action of every element leaves every parameter value and the component state as they were, and the
  host receives 0 edits.
- **FR-036.** Parameters changed by the host while operations run show their new values in the live editor.
- **FR-037.** No check asserts a measured duration. `durationMs` and `timeoutMs` pass on the clock hook, never by waiting. Each
  single wait for an operation, an event or a flag has a guard of 10 s; when it ends, the check records a finding and stops. The
  guard is for one wait, never for a group, so 1,000 operations beside a busy machine do not reach it. A call that never returns
  on another thread is not covered: the run hangs there, and the heartbeat of the gate shows it.

**Use**
- **FR-038.** `profundum_tests`, `seraphis_tests` and `krate_demo_fixture_tests` each hold one registered case that calls the
  complete function. A plugin's suite is split into one case per group only when it misses the time limit of SC-005. The fixture's call covers all eight element types and all ten actions. A plugin runs its editor on a real frame in a window that is
  never shown (P11 DS12); the fixture runs headless, as its cases do today. Both write settings only to a redirected folder.
- **FR-039. Seeded negatives.** For each check a case feeds the probe a broken answer or a broken hook and expects the finding by
  name. A wrapper around the fixture's transport and hooks does this; no product code is changed for it. They live in
  `krate_demo_fixture_tests`.
- **FR-056. The fixture's section** (DS6). The element is proposed as `main.header_section`, label "Header". What changes with it:
  - the element, its view and its state in `apps/krate-demo/fixture-plugin/src/`, and `kFixtureSchemaRevision` 3
    (`fixture_ids.h:33`). It reports no `expanded`, as Profundum's sections (P11 FR-022);
  - `resources/editor.uidesc` and `resources/probe/editor.uidesc`, by one XSLT transform for both;
  - the tests that pin the eight elements or the revision, which then say nine and 3: `fixture_schema_test.cpp:33` and :158,
    `fixture_state_test.cpp` (the complete state), `apps/krate-demo/host/tests/presentation_test.cpp:451-454`, and under
    `apps/krate-demo/tests/` `host-real/metadata-fixture.test.ts:45-48` and :240-241, `unit/authoring-presentation.test.ts:95`,
    `unit/catalog-complete.test.ts:210-211` and `unit/reference-files.test.ts:287-288`. No other assertion changes;
  - the committed snapshot `apps/krate-demo/tests/fixtures/demo-files/fixture-reference/plugin-metadata.json`, written again by the
    real generator on the real host, with its new hash in the README, as Phase 12 did
    (`specs/krate-demo-phase12/evidence/records/snapshots.md`). The host and the fixture install nothing, so an agent may do it.

  The authoring examples and the reference demo file of the fixture do not change and validate against the new snapshot.

### D. The ratchet lint

- **FR-040. `tools/lint-plugin-presentation.js`** walks every directory under `plugins/` but `shared`. A plugin passes when a
  `.cpp` under its `tests/` calls `checkPresentationConformance(` in code, not in a comment or a string, and a `CMakeLists.txt`
  of the plugin registers that file outside a comment. The shape is that of `tools/lint-process-allocation-probe.js`. The call
  sits in a file that only the ON build compiles; the lint reads text, so it sees it in every tree.
- **FR-041. The list,** `tools/lint-plugin-presentation-baseline.json`, starts with exactly `disrumpo`, `gradus`, `innexus`,
  `iterum`, `membrum`, `ruinae` and `vorago`. These are red: a plugin that has no call and is not listed; a listed plugin that
  has the call; a listed name without a directory; a listed name that is not one of the seven (DS7).
- **FR-042. `--self-test`** builds temporary trees and checks every rule of FR-040 and FR-041, with the clean and the red side of
  each. Exit codes: 0 clean, 1 violations, 2 internal error.
- **FR-043. Where it runs.** `ci.yml`, in the job that runs the other per-plugin lints (:235-258), self-test first; and
  `tools/hooks/guard-ci-gates.js`, both calls. `tools/lint-gate-mirrors-ci.js` stays green.

### E. Documentation

- **FR-044. The implementer's guide,** `specs/krate-demo/contracts/presentation-implementers-guide.md`, says how to give a plugin
  the contract. It refers to the contract for rules and does not repeat their text. It has these parts (roadmap :1730-1731):
  1. Where each of the ten SDK contents is (the table of FR-001).
  2. Versioning: what a plugin does at negotiation, what a minor and a major step mean for it.
  3. Errors: the ten codes, when a plugin returns each, the order of the checks, and which of them the helper answers.
  4. Lifecycle: before, during and after an editor; two editors; shutdown; which controller functions call the service and where.
  5. Identifiers: the rules, `<area>.<parameter ID with "." written as "_">` as both plugins use it, and that an identifier is
     never changed without a new revision.
  6. The schema: the table, how a view is found, the committed listing, when `schemaRevision` rises, the test that compares.
  7. The conformance suite: what each group checks, each hook, how to read a finding, and how to leave the lint's list.
     It says what a further plugin must supply: the hooks of FR-020 and, for the schema against the editor, the hand-written
     short list of FR-059 (identifier, parent, how to find the view), not copied from its element table.
  8. The build: the option, the three ON-only facts of R-OPT, that a presentation build is never installed.
  9. What the helper does not serve (DS3: scroll containers and timed panels) and which phase adds it.
  10. The ten design principles (add. §16), each with the check or the rule that holds it.
  11. The two examples, with the file to start reading in each.
- **FR-045. The guide is checked against the code.** A `node --test` file under `specs/krate-demo-phase17/evidence/` fails when a
  path or a name the guide gives does not exist, or when a probe group, a hook, an error code or a design principle is missing
  from it.
- **FR-046. The contract document** gets only proofs and pointers. Each "Proved by" row that names Phase 17 (:924-950) names the
  probe check that proves it. The old roadmap line numbers of Phase 17 (:908 and in the rows) are corrected. "Packaging" names
  the helper target among the things only an ON build has, and points to the guide. No rule changes, and
  `apps/krate-demo/contracts/presentation/*.test.mjs` stay green. The rows, with the requirement whose check proves each and the
  seeded negative that shows the check can fail (SC-013):

  | Contract row | Behaviour, in short | Check | Seeded negative |
  |---|---|---|---|
  | FR-011 | equal schema documents, with and without an editor | FR-023 | the second document differs in one label |
  | FR-012 | `unknown_element`; the state is what the views show | FR-024, FR-028 | the state lies about one property |
  | FR-014 | default style; the tooltip's own content | FR-027, FR-026 | another default style; a tooltip with another element's text |
  | FR-015 | all-or-nothing validation, one result per change | FR-030 | a valid change is applied beside an invalid one |
  | FR-016 | 256 records of ended operations | FR-031 | the oldest record is gone after 255 |
  | FR-017 | cancel, and cancel after the end | FR-031 | a cancel after the end says `alreadyTerminal: false` |
  | FR-018 | `clear_all_highlights` completes when none is drawn | FR-027 | one highlight view stays |
  | FR-019 | the reset returns to the defaults | FR-030 | the reset leaves a panel expanded |
  | FR-020 | the complete state | FR-028 | one element is left out |
  | FR-028 | the emission rules | FR-029 | a second terminal event |
  | FR-029 | the lowest failed step | FR-024 | the higher step's error |
  | FR-031 | `completed` only after the views show it | FR-026, FR-028 | `action_completed` before the views change |
  | FR-032 | identifiers rise over editors | FR-031 | the second editor starts at 1 again |
  | FR-033 | `operation_timeout` | FR-031 | the operation stays pending after its time |
  | FR-034 | at most 256 open operations | FR-031 | the 257th is accepted |
  | FR-035 | maximum, replacement and expiry of highlights | FR-027 | one too many is accepted; the old duration stays; the expired one stays |
  | FR-036 | no parameter and no unrelated state changes | FR-035 | a parameter that moved |
  | FR-037 | a change of tab clears the hidden subtree | FR-026 | a hidden popup still says `open` |
  | FR-038 | one popup, one tooltip | FR-026 | two popups open; two tooltips visible |
  | FR-039 | a no-op sends only its terminal event | FR-029 | a no-op sends a state event |
  | FR-040 | views on the UI thread, no lock on the audio thread | FR-034 | one violation of each |
  | FR-043 | the lifecycle status; `editor_unavailable` | FR-033 | an editor operation is accepted without an editor |
  | FR-044 | a closed editor ends its operations | FR-033 | an operation stays open over the close |
  | FR-045 | shutdown; no event after it | FR-033 | an event after shutdown |
  | FR-048 | `schema_revision_mismatch` with both values | FR-024 | the actual value is missing |
  | FR-049 | capture and restore | FR-030 | the new editor restores another tab |
  | FR-093 | queries are answered at once | FR-024 | a query that waits for the open operation |
- **FR-047. Other documents.**
  - `plugins/profundum/CLAUDE.md` and `plugins/seraphis/CLAUDE.md`, section "Presentation API": the new file list, and that the
    machinery is in `plugins/shared`.
  - The root `CLAUDE.md` gains one short rule beside the other per-plugin probes: a plugin with the Presentation API uses the
    helper and calls the probe; the lint and its list; a pointer to the guide.
  - Not changed: `MANUAL.md`, `CHANGELOG.md` and `version.json` of any plugin, because no published plugin changes.
- **FR-048. `compliance.md` states** that add. §14.6 item 10 closes with this phase and by what: versioning, errors and lifecycle
  in the contract and the guide, conformance tests in the probe. It confirms D9. It says that `scroll_to` on a product plugin is
  still open until Phase 19 or 20.

### F. No plugin-specific UI knowledge in the host and the orchestrator

- **FR-049. Plugin names.** `tools/lint-demo-plugin-names.js` already fails on a plugin's name in `apps/krate-demo/src/`,
  `host/src/`, `authoring/`, `patterns/` and the schemas. It keeps that.
- **FR-050. Element identifiers.** The same script gains a second rule, over its present list of files (`targetFiles`,
  `tools/lint-demo-plugin-names.js:59-69`) minus `authoring/FORMAT.md` (DS8):
  - An identifier of several segments, such as `main.about_tab`, is a hit when it stands as a whole token anywhere inside a string
    literal, also in a longer one such as raw JSON text in C++. In a file without string literals of its own, such as Markdown,
    the whole text counts.
  - An identifier of one segment, today only Seraphis' `drawer`, is a hit when a string literal equals it.
  - The identifiers are read when the check runs: from the newest committed listing of each plugin
    (`plugins/*/tests/data/presentation-schema.r<N>.txt`) and from the fixture's element table. A plugin added later is covered
    without an edit. Skipped as today: tests, fixtures, examples.
  - The self-test plants one of each kind, one inside a longer literal, one in a `*.schema.json`, one in `patterns/`, and as clean
    cases an identifier in a test file and a longer identifier that only begins like a listed one.
- **FR-051.** It runs where the script runs today (`demo-ci.yml:190-202` and the commit gate), so no new step is needed. A
  listing that cannot be read, or yields no identifier, is an internal error and not a pass.

### G. Nothing else moved

- **FR-052. The published plugins.** With the option OFF, the text of every file under `plugins/profundum/src/` and
  `plugins/seraphis/src/` that the OFF build compiles is what it was at the phase base, once the blocks are resolved. No
  parameter, state byte, preset, `editor.uidesc`, processor, engine or DSP file changes.
- **FR-053. The R-OPT proofs** for both plugins (roadmap :26-34): built OFF their tests pass; the OFF bundle holds no
  presentation code; ON and OFF render the same audio.
- **FR-054. CI.** `demo-ci.yml`, job `native-windows`: the helper target joins the build list (:276). The new cases carry
  `[presentation]` in the plugins and the fixture's tags in the fixture, so the present steps run them. The job keeps its
  60-minute limit.
- **FR-055. Closed phases keep their records.** The source checks of Phases 11 and 13
  (`specs/krate-demo-phase11/evidence/phase11-sources.test.mjs`, `specs/krate-demo-phase13/evidence/phase13-sources.test.mjs`)
  describe their own phase, are run by no workflow, and are not edited or run again. The rules in them that must live on are
  taken into this phase's source check: no Win32 in guarded sources, no view class outside the roster, no product call of a test
  seam, no processor include, no shown window and no input in a test. Their committed evidence records are not lost: lane W17
  rewrites them only for as long as it runs, stores this phase's records in this phase's folder and restores theirs from git
  (SC-030).
- **FR-060. Phase 16 is closed first.** No code of this phase that touches `plugins/`, `dsp/`, `cmake/`, `extern/`,
  `apps/krate-demo/host/` or the root `CMakeLists.txt` is written before Phase 16 is closed on the present build: lanes V16
  (with the voice files, which are AI-generated and come from the user), A16 and U16. Only the build stage waits; specification
  and plan are written now. The phase base is taken after the close. `plan.md` lists what the main loop checks before it starts
  the build stage: V16, A16 and U16 are recorded as passed in `specs/krate-demo-phase16/evidence/`, A16 ran on the present
  build, and that work is committed. If the user asks for the build stage earlier, lane B16 runs again before A16.

---

## Success criteria

Unless a row says otherwise: a Catch2 case compiled only when the option is ON, built in `build/krate-demo-probes` and run with

```bash
node specs/krate-demo-phase17/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release \
  --base <phase base> --share 4 --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' \
  profundum_tests seraphis_tests shared_tests
```

The fixture has tags of its own, so its cases (SC-011, SC-013, SC-033) have a second command, with the same `--bin`, `--base` and
`--share`:

```bash
node specs/krate-demo-phase17/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release \
  --base <phase base> --share 4 --filter '[krate-demo][fixture]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' \
  krate_demo_fixture_tests
```

At the close of the phase both run with `--out` set to a new folder named after HEAD, and what they print is saved in
`evidence/records/`, with each `shard-times.tsv`.

The **phase base** is the last commit before the first code change of the phase, taken after Phase 16 is closed (FR-060);
`evidence/records/start.md` records it.
`test-profile.mjs` gives the run a redirected user profile. It writes `update_state.json` for Profundum **and** for Seraphis and
turns the run red when either file changed. The wrappers of Phases 11 and 13 each know one plugin only
(`specs/krate-demo-phase13/evidence/test-profile.mjs:19`), and most older editor cases do not redirect their settings, so a copy
of either would let the other plugin ask the update server. Everything below is on Windows.

**The SDK (roadmap :1738)**
- **SC-001.** A `node --test` case reads the table in the guide: ten rows, each path exists, and each of the first six names a
  type that `presentation_contract.h` declares. [FR-001, FR-044]
- **SC-002.** The helper target exists only in an ON configuration. In the ON tree `krate_demo_host`, `krate_presentation_vst3`
  and the fixture core do not link it: a `node --test` case reads the CMake files, with a seeded negative for each. [FR-002]
- **SC-003.** `shared_tests`:
  - The table check of FR-009 refuses a table for each of its rules, naming the row and the rule, and accepts the tables of a
    small made-up editor. A service started with a refused table answers `kNotInitialized`.
  - The helper is driven with made-up tables of shapes that neither product plugin has or that only one has: no top-level tab
    group, tabs under a tab, tabs under a panel, no panel, several panels, no popup and no preset browser. `selectedTab` is in the state exactly
    when there is a top-level group, and names its selected tab.
  - A row with each of the three rectangle sources is bound to the rectangle that the made-up editor shows; a row without its
    view, and one whose key fits two views, are on the list of unbound rows. [FR-005, FR-006, FR-009]
- **SC-004.** The same source check, each rule with a seeded negative: [FR-003, FR-004, FR-006, FR-008, FR-010, FR-011, FR-017,
  FR-055]
  - In the helper: 0 uses of the token `KRATE_PRESENTATION_API`; 0 Win32 headers or types; 0 calls of `showTooltip`; exactly two
    classes derived from a VSTGUI view; 0 calls of `beginEdit`, `performEdit`, `endEdit` and `setParamNormalized`; no plugin's
    name, no element identifier of the committed listings and no constant for a plugin's page or tab.
  - In the plugins and `dsp/`: no include below `presentation/` from any `plugins/*/src/processor`, `src/engine` or `dsp/`.
  - In the helper and below each plugin's `src/`: nothing sets a test seam or calls a function that exists only for tests
    (FR-011). The helper may read a seam, such as the clock.
  - Each file that FR-012 names as deleted is gone from both plugins.
  - In the test files this phase adds or changes: 0 uses of `ShowWindow`, `SendInput`, `mouse_event` and `keybd_event`.

**Both plugins on the helper (roadmap :1739-1740)**
- **SC-005.** `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, one registered case each, pass with 0
  findings. The line each prints shows that every group ran, and every element type and action the plugin has. Time limit: the
  slowest shard of the gate (`shard-times.tsv`) is not slower than at the phase base, both measured the same way (same command,
  same `--share`, same filter) on the same machine; the base figure is taken at the phase base and recorded in
  `evidence/records/start.md`. The case's own seconds come from `run-gate.js --case-times` and are recorded. Only when the limit
  is missed: sweeps are merged first; if that is not enough, the complete function becomes one registered case per group, and the
  lint then demands every group. No element, action or zoom step is left out to save time. [FR-012, FR-019 to FR-038]
- **SC-006.** Every `[presentation]` case that existed at the phase base in the two executables still exists and passes, or is named
  in `evidence/test-edits.md` with the probe check that replaces it. The list of cases before and after is a record. [FR-015]
- **SC-007.** `Profundum_PresentationSchemaRevision` and `Seraphis_PresentationSchemaRevision` compare the running plugin's listing
  with the unchanged `presentation-schema.r1.txt`; `git diff <phase base>` on both files is empty. [FR-014]
- **SC-008.** The two cases of FR-016 are red on the unmoved Profundum code, with the output recorded, and green after the move.
  With two editors the one opened last is served; closing the other changes nothing. [FR-013, FR-016]
- **SC-009.** No machinery is left in a plugin, checked by a script (the pass condition), and the line counts are reported:
  - no file under `plugins/profundum/src/` or `plugins/seraphis/src/` whose name starts with `presentation_`, and no line that
    the phase adds inside a `#if KRATE_PRESENTATION_API` block of another file there, holds a mutex, a timer, a queue of
    operations or requests, a class derived from `IPresentationProvider`, or a view class. The script's test shows it fail on a
    seeded case of each of the five;
  - the line counts, by the script of FR-018, are recorded in `compliance.md`. **Target, not a pass condition:** "the rest" at
    most 842 lines for Profundum and at most 917 for Seraphis, less than a quarter of the figures in FR-018. A figure above its
    target needs a reason per file in `compliance.md`;
  - the script's own test shows that it fails on a function body among the declarations, and counts a line moved to a file with
    another name;
  - the total of the helper and both plugins is reported beside the 9,441 lines of today. **Target, not a pass condition** (Q7):
    fewer than 9,441. A total above it needs a reason per file in `compliance.md`. [FR-007, FR-012, FR-018]
- **SC-010.** `Seraphis_Phase11_ViewSurface_IsExactlyThreePlusSubController` passes in both trees with its product assertions
  unchanged, and its seeded negatives still fail as intended. [FR-017]

**The conformance suite (roadmap :1741, :1745)**
- **SC-011.** `KrateDemoFixture_PresentationConformance` (`krate_demo_fixture_tests`, ON tree) passes with 0 findings. Its printed
  line names all eight element types and all ten actions, `expand`, `collapse` and `scroll_to` among them. [DS6, FR-026, FR-038]
- **SC-012.** What the probe used is a record. `evidence/vocabulary.mjs <gate output> <gate output>` takes the saved output of the
  two closing gates, finds their log folders in the last lines and reads the three printed lines of the probe there. It exits 1
  when a gate's last line is not `GATE GREEN`, when a line is missing or there twice, or when the fixture's line lacks a type or
  an action. Otherwise it writes `evidence/records/vocabulary.json` with HEAD and, for each implementation, its types and
  actions. A `node --test` file covers the script with planted logs, clean and red; it reads no log of a real run. [DS6, FR-021]
- **SC-013.** Seeded negatives in `krate_demo_fixture_tests`, each expecting its own finding by name: [DS9, FR-021, FR-037, FR-039,
  FR-046]
  - every negative in the table of FR-046;
  - highlights: one that lies on the neighbour; one that is off by 0.5 design units; one that is right at 100 % and wrong at 200 %.
    The fixture has no zoom, so the wrapper gives the probe a made-up one for the last;
  - schema and editor: an element without a view; a view without an element; a composite without children;
  - documents: an address; a name from the caller's list;
  - an edit sent to the host; a changed component state; a control that shows an old value after an automation;
  - a hook that is missing;
  - an operation that never ends: the finding of the hang guard, with the guard set short through its hook.
- **SC-014.** In each plugin, with one wrong view key in the table that the existing seam binds each time the editor opens, the
  probe's highlight check reports exactly one finding. It names that element and `view_not_bound`. The row is one whose parent is
  not a composite, because a missing child also changes the composite's rectangle. With the real table there is no finding. The
  negatives of the comparison in FR-032 are in SC-013, on the side of the hook. [FR-009, FR-027]
- **SC-015.** The files of the probe and of its frame walker include no header of a plugin, the helper or the fixture and hold
  no element identifier of any of them (source check, with seeded negatives). [FR-019, FR-020, FR-059]
- **SC-016.** Lane A17: the `[presentation][lifecycle]` cases of both plugins, their conformance cases and the fixture's
  `[krate-demo][lifecycle]` and conformance cases under AddressSanitizer, with 0 reports. [FR-007, FR-033]
- **SC-017.** A source check over the probe, with seeded negatives, finds no assertion on a measured duration, no sleep, and one
  wall-clock value, the default of the hang guard. Durations and timeouts are only arguments of requests and steps of the clock
  hook. [FR-037]
- **SC-033.** The fixture's section: the changed tests of FR-056 are seen red before the element exists and are green after it, in
  `krate_demo_fixture_tests`, in `krate_demo_host_tests` (tag `[krate-demo][host][presentation]`) and in `apps/krate-demo` with
  `npm test` and `npm run test:host -- tests/host-real/metadata-fixture.test.ts`.
  `presentation-fixture.test.ts` opens a real window, so the main loop runs it in lane W17.
  Two runs of the generator give the same snapshot, equal to the committed one. `git diff <phase base>` is empty for
  `apps/krate-demo/tests/fixtures/authoring/` and the fixture's `demo.json`. [DS6, FR-056]

**View keys, panels, walker and start (Clarifications)**
- **SC-034.** `shared_tests`: for each key of FR-057 (control tag, custom-view name, label, enclosing place, class test) a row of
  a made-up editor is bound to the right view, and a row whose key fits none or two is on the list of unbound rows. A source
  check, with a seeded negative, finds no view key type and no view matching function below either plugin's `src/`, and that
  both tables and both oracles use the helper's key words. The unchanged listings are SC-007. [FR-057]
- **SC-035.** `shared_tests`, a made-up table with two panels: expanding one leaves the other collapsed; the state of each, the
  availability of its content, `set_presentation_state`, capture and restore, and reset are per panel. A made-up panel that is
  not at its position when the move returns gives `action_execution_failed` with `panel_not_moved` and no
  `action_completed`. A table with a `scroll_container` is refused (SC-003). [FR-009, FR-058]
- **SC-036.** `krate_demo_fixture_tests`: the fixture's conformance case uses the frame walker with its short list and passes
  with 0 findings. Seeded negatives, each found by name: a view that no entry covers, an entry that finds no view, an entry that
  finds two. The source check of SC-015 shows that walker and list include nothing of the fixture's element table, of a plugin or
  of the helper. [FR-032, FR-059]
- **SC-037.** `evidence/records/start.md` records, before the first code change: the checks of FR-060 with what each showed (V16,
  A16, U16 passed, the commit A16 ran on) and the phase base, taken after them. When the user asked for the build stage earlier,
  it records that request, and `evidence/lanes.md` demands a new B16 before A16. [FR-060]

**The lint (roadmap :1742-1743)**
- **SC-018.** `node tools/lint-plugin-presentation.js --self-test` exits 0. It covers: a call present; a call removed; a call only
  in a comment and only in a string; a test file no CMake file registers; a stale entry; an entry without a directory; an entry
  outside the seven; a new plugin directory without a call. [FR-040 to FR-042]
- **SC-019.** On the real tree it exits 0 with nine plugins and seven entries. A record shows, on a copy of the tree in a
  temporary folder, that it exits 1 with Profundum's call removed and exits 1 with `profundum` added to the list. [FR-041]
- **SC-020.** `node tools/lint-gate-mirrors-ci.js` exits 0 with the new step in `ci.yml` and the hook. [FR-043]

**Documents (roadmap :1744)**
- **SC-021.** The guide check of FR-045 passes, with a seeded negative for a missing path, a missing hook, a missing error code, a
  missing principle and a missing statement of the short list a further plugin supplies (FR-044 part 7). The contract's own document tests pass (`node --test apps/krate-demo/contracts/presentation/*.test.mjs`).
  Every "Proved by" row that names Phase 17 is in the table of FR-046, names a check that exists in the probe and has its negative
  in `krate_demo_fixture_tests`. [FR-044 to FR-046]
- **SC-022.** `compliance.md` holds the statements of FR-048, and each `CLAUDE.md` of FR-047 names the helper, the probe and the
  lint. [FR-047, FR-048]

**The host and the orchestrator (roadmap :1734-1735)**
- **SC-023.** `node tools/lint-demo-plugin-names.js --self-test` and the check itself exit 0. The check prints how many files,
  plugin names and element identifiers it used; the identifiers are more than 500. Planted in a copy, each of these is a hit:
  `"drawer"` in `apps/krate-demo/src/`; `R"({"elementId":"page.main"})"` in `apps/krate-demo/host/src/`; `"main.about_tab"` in a
  `*.schema.json` and in `apps/krate-demo/patterns/`. [FR-049 to FR-051]

**Nothing else moved (R-OPT)**
- **SC-024.** OFF tree, `build/windows-x64-release`: `node tools/run-gate.js --base <phase base> --share 4 --filter
  '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests seraphis_tests shared_tests` is green, run through
  the profile wrapper. The logs show that `Profundum_PresetStatePaths`, `Seraphis_PresetStatePaths`,
  `Profundum_ProcessAllocatesNothing` and `Seraphis_ProcessAllocatesNothing` ran. The ON tree passes the same filter, with
  `krate_demo_fixture_tests` and `krate_demo_host_tests` added. [FR-052, FR-053]
- **SC-025.** `Profundum_BlockRate_ReferenceFingerprint` and `Seraphis_BlockRate_ReferenceFingerprint`, each run by name in both
  trees; `node tools/compare-block-rate-fingerprints.js <off.csv> <on.csv>` exits 0 for each. [FR-053]
- **SC-026.** A source check resolves the option's blocks as OFF and compares every file of FR-052 with the phase base, comments and
  white space ignored: 0 differences. The diff from the phase base is empty for `apps/krate-demo/src/`,
  `apps/krate-demo/host/src/`, `apps/krate-demo/authoring/`, `apps/krate-demo/contracts/`, `apps/krate-demo/patterns/`,
  `plugins/shared/src/presentation/presentation_contract.h`, the codec, `vst3/`, `dsp/`, and each plugin's `resources/`,
  `src/processor/`, `src/parameters/`, `src/preset/`, `src/update/`, `src/plugin_ids.h`, `MANUAL.md`, `CHANGELOG.md` and
  `version.json`. Commits that name another phase and not this one are left out below `apps/krate-demo/`, as in Phase 13.
  [FR-014, FR-052]
- **SC-027.** These exit 0 and no baseline file grows: `lint-presentation-api-guard.js`, `lint-plugin-editor-baseline.js`,
  `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-process-allocation-probe.js`,
  `lint-block-rate-probe.js`, `lint-option-menu-popup.js`, `lint-odr.js`, `lint-demo-no-ai.js`, `lint-serial-test-runs.js`.
  [FR-003, FR-010]
- **SC-028.** Zero compiler warnings in both trees (`tools/check-build-warnings.js`), from a capped build made after the object
  folders of the changed targets were removed, because an incremental log shows only what it compiled. Clang-tidy is clean on the
  changed files with more than 0 analysed, one target after the other: `./tools/run-clang-tidy.ps1 -Target <shared|profundum|
  seraphis|krate-demo> -Base <phase base> -BuildDir build/windows-ninja -Jobs 4`.
- **SC-029.** Lane B17: `check-presentation-absent.js` exits 1 on the ON bundles of Profundum and Seraphis (the positive control)
  and 0 on their OFF bundles, which are built in a tree with both install switches OFF. `tools/pluginval.exe
  --strictness-level 5` exits 0 on both ON bundles. The listing of the system VST3 folders and of `ProgramData\Krate Audio` is the
  same before and after the lane, and the install switches of both trees, read again after the builds, are still OFF. The last
  line says so: `lane-b17: PASS ..., system folders identical, install switches OFF`. [FR-053]
- **SC-030.** Lane W17: the real windows of both plugins still look right. The window lanes of Phases 11 and 13 run again on the
  new build with their own scripts: 2 runs of 14 frames for Profundum, 2 sessions of 19 frames for Seraphis. Then
  `lane-w13-window.mjs --judge` exits 0, and `lane-w17.mjs --judge` exits 0 with the last line
  `lane-w17: PASS 28 of 28 and 38 of 38 frames judged yes, records of Phases 11 and 13 unchanged`. All 66 frames are run, none is
  sampled or compared by script instead: the main loop opens each PNG and judges it, on the user's unlocked desktop and with
  their agreement, and the scripts of Phases 11 and 13 run unchanged. [FR-010, FR-013, FR-055]
- **SC-031.** CI, on the roadmap pull request: `demo-ci.yml` job `native-windows` is green with the helper built and the three
  conformance cases run; `ci.yml` job `build-windows` finds no presentation code in the published bundles, and the job of the
  per-plugin lints is green with the new step. Status until then: PENDING-CI. [FR-043, FR-054]
- **SC-032.** Every presentation case ends with the check that the seeded settings are byte-equal and the redirected folder holds
  no other file, as today. The probe's own cases do the same. For the older editor cases the wrapper is the proof that no gate
  asked the update server: `test-profile.test.mjs` (`node --test`) shows that it seeds both plugins, and that a run in which
  Profundum's file changed, one in which Seraphis' changed, and one in which either is missing are each red. [FR-038]

---

## Lanes that need the user or the main loop

No agent runs any of these, and none is in a gate. Each has an entry in `evidence/lanes.md` and a record. A script exits 0 when
it passed, 1 when a check failed and 2 when a precondition is missing.

| Lane | Who | First | What is run | Record |
|---|---|---|---|---|
| A17 | main loop | Nothing else running; `build-asan` is ON with both install switches OFF | Capped build of `profundum_tests`, `seraphis_tests` and `krate_demo_fixture_tests` with AddressSanitizer, then the cases of SC-016 through `run-gate.js` | `specs/krate-demo-phase17/evidence/records/lane-a17/` (SC-016) |
| B17 | main loop | Code committed; the script checks that both install switches are OFF in each tree it uses | The listing of the system VST3 folders and of `ProgramData\Krate Audio`; a capped build of the ON bundles in `build/krate-demo-probes` and of the OFF bundles in a tree of its own; the bundle check on all four; pluginval at strictness 5 on the two ON bundles by path, with a redirected profile; the listing again, equal to the first, and the switches read again | `records/lane-b17/` (SC-029) |
| W17 | main loop, on the user's desktop, unattended | B17 passed; nothing uncommitted in the record folders of Phases 11 and 13 that the lane uses. **The user** unlocks the desktop, turns notifications off and agrees to the session; FFmpeg with `ddagrab` | The six steps below the table and, between steps 1 and 2, the fixture's window case (`tests/host-real/presentation-fixture.test.ts`, SC-033) | `records/lane-w17/`: `result.json` and the four copied record folders (SC-030) |
| CI | **user** | The user opens the one roadmap pull request into `main` | `native-windows`, `build-windows`, the lint job | job log lines in `compliance.md` (SC-031) |

- **Lane W17, step by step.** The scripts of Phases 11 and 13 are not changed. Each deletes and writes again the record folder of
  its own phase (`lane-w11-window.mjs:367`, `lane-w13-window.mjs:522`, `lane-b11-build.mjs:203`, `lane-b13-build.mjs:126`), and
  those folders are the committed evidence of closed phases. So this lane moves the new records to its own folder and puts the
  old ones back:
  1. `lane-w17.mjs --check`: the four folders `lane-b11`, `lane-w11`, `lane-b13` and `lane-w13` have no uncommitted change.
     Otherwise exit 2, and nothing starts.
  2. Phase 11's `lane-b11-build.mjs` and `lane-w11-window.mjs`, then Phase 13's `lane-b13-build.mjs` and `lane-w13-window.mjs`.
  3. The main loop looks at each frame and answers every line of both `judgement.md` files.
  4. `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs --judge` exits 0. Without it that record never says `passed`.
  5. `lane-w17.mjs --judge`: all four records passed and name the present HEAD; the two judgements have exactly 28 and 38 lines;
     each says `yes` and holds the SHA-256 of its PNG. Phase 11's script checks no answer itself, so this step does. The script
     copies the four folders to `records/lane-w17/`, without the `listing-*.json`, which hold real paths of this machine, and
     writes `result.json`.
  The old records are kept because they are committed: step 1 proves that, step 6 restores them from git (files the lane
  changed or deleted are restored, files it newly created in those four folders are removed). This phase's own records are the
  copies under `specs/krate-demo-phase17/evidence/records/lane-w17/`, committed with this phase. The same restore is run by hand
  (`lane-w17.mjs --restore`) when a step from 2 to 4 fails or is aborted, after what it wrote is copied if it is wanted.
  6. The same call then restores the four folders from git, and passes only when git shows no change in them. It restores also
     when the judgement failed, but only after the copy has been compared with the original.
- **Order:** code committed, A17, B17, W17, then CI. An agent may run the gates of SC-011 to SC-014 and SC-024, the fingerprints of
  SC-025, the builds of SC-028 and `metadata-fixture.test.ts` of SC-033, which opens no editor, one at a time: they build test executables, the demo host and the
  fixture only and install nothing.
- **Phase 16 comes first** (FR-060). Its lane B16 is valid only until something changes under `plugins/`, `dsp/`, `cmake/`,
  `extern/`, `apps/krate-demo/host/` or in `CMakeLists.txt` (`specs/krate-demo-phase16/evidence/lanes.md:60`), and its lanes
  V16, A16 and U16 are open on 2026-12-26. The build stage of this phase starts after they are closed. Only if the user asks for
  it earlier does B16 run again before A16; `evidence/lanes.md` says so.
- **Not needed, with the reason:**
  - pluginval and `node tools/gen-screenshots.js` on the published build: SC-026 shows that its compiled text did not change, so
    neither can see this phase. No build of this phase installs a plugin, so the user need not unload one.
  - the CPU lane: `process()` does not change, and the lock-free proof is FR-034.
  - an authoring trial and voice files: no format, catalog or video changes.

## Contracts

| Schema | Version | Change here | Writer | Reader | Where the version is checked |
|---|---|---|---|---|---|
| Presentation API types and wire (`urn:krate-demo:presentation:v1:*`) | 1.0 | none; `v1.lock.json` stays equal | each plugin's provider through the shared codec | the demo host; the probe | `negotiate_presentation_version` |
| Profundum's presentation schema | `schemaRevision` 1 | none (SC-007) | Profundum, through the helper | hosts; the catalog snapshot | the request guards; Phase 12's comparison with the live plugin |
| Seraphis' presentation schema | `schemaRevision` 1 | none (SC-007) | Seraphis, through the helper | hosts; from Phase 18 the catalog snapshot | the same |
| The fixture's presentation schema | `schemaRevision` 2 to 3 | one `section` more (FR-056) | the fixture | the demo host; the committed snapshot of its tests | the request guards; `metadata-fixture.test.ts` |
| `tools/lint-plugin-presentation-baseline.json` | none, a list of names | new | hand-edited, only shorter | the lint | the lint refuses any shape or name it does not know |

The demo-file schema, the catalog schema and the host protocol do not change, so `FORMAT.md` does not change. The helper's C++
interface is internal to this repository and has no version: a change of it changes its users in the same commit.

## Safety

- **Where plugins are loaded from.** The probe and all tests build the controller and the processor in process. Lanes load
  bundles from their build tree by explicit path, never from a system VST3 folder.
- **Installing.** No build of this phase installs anything. Lanes A17 and B17 check both install switches first and refuse
  otherwise. `off-tree.mjs` builds test executables only and leaves the switches of the user's product tree as they are.
- **Settings.** Every presentation case redirects the settings folder (`tests/test_helpers/scoped_settings_dir.h`) and seeds the
  update state, so that no editor contacts the update server (P11 FR-056). The older editor cases do not, so every gate also runs
  in the redirected profile of `test-profile.mjs`, which seeds the update state of both plugins and turns the run red when either
  file changed (SC-032). The remembered zoom is only ever the seeded one.
- **Files written.** Tests write to a temporary folder. The lint's self-test and SC-019 work on a copy in a temporary folder and
  never edit the real tree. Lane scratch goes to `F:/tmp/krate-demo-phase17/`; records go to the evidence folder.
- **Stopping.** The window lanes end the host through the session's own shutdown, which ends notes and the process, with the
  session's kill as the fallback. The probe ends its notes before it stops `process()`, tells its threads to stop and joins them
  on every path, also after a finding, and closes the editor and terminates the controller last. Its waits are guarded one by one
  (FR-037). A call of the plugin that never returns on such a thread keeps the join waiting: the run then hangs, the gate's
  heartbeat names the case, and the main loop ends it. Nothing plays through an audio device.
- **Never:** a shown window in a gate, simulated mouse or keyboard input, a write to ProgramData, a system plug-in folder or the
  user's settings, a product plugin's bundle built by an agent.
- **Coordinates.** The probe compares rectangles inside the test process. No request, answer, event or finding text sends one
  through the contract.
- **No AI:** no model call, speech service or MCP server is added; `tools/lint-demo-no-ai.js` stays green.

## Edge cases

| Case | Behaviour |
|---|---|
| Unknown element name, or a parameter ID used as one | `unknown_element`; nothing changes (FR-024) |
| Table row whose view is missing or matches twice | The row is not bound; the schema still names it; an action on it fails with `view_not_bound`, as in both plugins today. The probe's highlight check names the element (SC-014), and the plugin's test on the helper's list of unbound rows is red (FR-009) |
| Several panels in one table | Served, each with its own expansion state (FR-058) |
| Panel that moves over time (timed or animated) | The operation fails with `action_execution_failed`, `panel_not_moved`; never `completed` (FR-058) |
| Composite, an element without a view of its own (Profundum's two sections) | Served: its rectangle is the union of its children's views (FR-005, FR-032) |
| Table the helper cannot serve (a scroll container, a cycle) | Refused by the table check, red in the plugin's tests; in a running plugin the API answers `kNotInitialized` (FR-009) |
| Plugin without a top-level tab group, without a panel or without a preset browser | Served; `selectedTab` or the matching property is absent; the probe runs only what the schema offers |
| Schema offers an action and the caller gave no hook for it | A finding, never a silent skip (FR-021) |
| Editor closed, or controller terminated, in the middle of a run or inside an event | Operations end with `editor_closed`; a queued one is not given to the next editor (FR-007, FR-013) |
| Two editors on one controller | The one opened last is served, on both plugins (FR-013) |
| A menu does not close | The operation fails with `popup_not_closed`, and what it would have changed stays as it is, as today |
| Preset browser's file dialog pumps messages while a tick runs | The tick does not run inside another; Seraphis' browser is hidden and never removed (P13 PD8) |
| Preset loaded, or parameter automated, while something is highlighted | The highlight stays; the values move (FR-036) |
| Contract version the plugin does not know | Refused at negotiation (FR-023) |
| A guard from an older schema | `schema_revision_mismatch` with both values (FR-024) |
| Catalog older than the plugin's schema | Not changed here: Phase 12's comparison reports it; the listings do not change, so none becomes stale |
| OFF build in a host that wants presentation | `kNoInterface`; the plugin works as before |
| Plugin crash or hang during a replay; notes left on after an abort | Contained by the demo host (Phase 5) |
| An operation, an event or a flag that never comes in a test | A finding after the 10 s guard of that one wait (FR-037, SC-013) |
| A plugin call that never returns on a second thread in a test | Not turned into a finding: the run hangs, and the gate's heartbeat names the case |
| New directory under `plugins/` | The lint is red until its tests call the probe (DS7) |
| Listed plugin gains the call and stays on the list | The lint is red as a stale entry (FR-041) |
| Invalid demo file, ramp on a non-automatable parameter, unknown preset or pattern, recorder not running, voice file missing or of the wrong length | Not reached: Phases 7, 9, 10, 14 and 15 |

## Existing repo pieces

| File | Reuse or change |
|---|---|
| `plugins/shared/src/presentation/presentation_contract.h`, `presentation_wire_codec.{h,cpp}`, `vst3/` | Reuse, unchanged |
| `plugins/shared/CMakeLists.txt:180-200` | Change: the helper target beside `krate_presentation_vst3` |
| `plugins/shared/tests/CMakeLists.txt:137-153` | Change: the helper's cases, ON only |
| `plugins/profundum/src/controller/presentation_*`, `src/ui/presentation_*` (20 files, 4,611 lines) | Move the common part to the helper, keep the declarations |
| `plugins/seraphis/src/controller/presentation_*`, `src/ui/presentation_*` (20 files, 4,830 lines) | The same |
| `plugins/profundum/CMakeLists.txt:84-108`, `plugins/seraphis/CMakeLists.txt:63-87` | Change: shorter source lists, link the helper |
| `plugins/profundum/src/controller/controller.{h,cpp}` (blocks from :33 and :43), `plugins/seraphis/src/controller/controller.{h,cpp}` (blocks from :6 and :32) | Change only inside `#if KRATE_PRESENTATION_API` |
| `plugins/{profundum,seraphis}/tests/unit/presentation/presentation_conformance_checks.{h,cpp}` (1,396 and 1,589 lines; 217 lines differ but for the names) | Merge into the probe, then delete |
| `plugins/{profundum,seraphis}/tests/unit/presentation/presentation_oracle.*`, `presentation_session.*`, `presentation_test_access.*` | Reuse behind the hooks; test access follows the moved classes; the oracles' key words become the helper's (FR-057) |
| `plugins/{profundum,seraphis}/tests/data/presentation-schema.r1.txt` | Reuse, unchanged; also read by FR-050 |
| `plugins/seraphis/tests/unit/controller/custom_view_test.cpp:2021-2110` | Change (FR-017) |
| `apps/krate-demo/fixture-plugin/src/`, `resources/` | Stays the independent implementation (DS2); change: one `section` (DS6, FR-056) |
| `apps/krate-demo/fixture-plugin/tests/fixture_test_support.{h,cpp}`, `tests/CMakeLists.txt` | Reuse for the hooks; the new case files are added to the enumerated list |
| The tests and the snapshot that pin the fixture's element list, listed in FR-056 | Change: nine elements, revision 3 |
| `tests/test_helpers/scoped_settings_dir.h`, `process_allocation_probe.h` | Reuse; the second is the model of a hook probe |
| `tools/lint-process-allocation-probe.js`, `tools/lint-plugin-state-paths.js` | Models: the probe-call rule, and the list whose stale entries fail |
| `tools/lint-demo-plugin-names.js` | Change: the identifier rule (FR-050) |
| `tools/lint-presentation-api-guard.js:27`, `tools/lint-audio-thread-allocations.js:45`, `tools/check-presentation-absent.js` | Reuse, unchanged |
| `tools/hooks/guard-ci-gates.js` (`LINTS`), `.github/workflows/ci.yml:235-258`, `.github/workflows/demo-ci.yml:276` | Change: the lint step, its mirror, the build list |
| `specs/krate-demo/contracts/presentation-api.md:904-950`, "Packaging" | Change: proofs and pointers only |
| `CLAUDE.md`, `plugins/profundum/CLAUDE.md:223-245`, `plugins/seraphis/CLAUDE.md:88-92` and :220-245 | Change (FR-017, FR-047) |
| `specs/krate-demo-phase13/evidence/test-profile.mjs`, `lane-common.mjs`, `off-tree.mjs`, `lane-a13-asan.mjs`, `lane-b13-build.mjs` | Models for this phase's scripts; the first seeds one plugin only and must seed two here |
| `specs/krate-demo-phase11/evidence/records/lane-{b11,w11}/`, `specs/krate-demo-phase13/evidence/records/lane-{b13,w13}/` | Committed evidence of closed phases: rewritten while lane W17 runs, then restored from git |

## New components

Names are proposals; the plan may change them within the folders FR-001 allows. The three names the roadmap fixes stay: the
probe's file and function, the lint, the guide.

| File | Purpose |
|---|---|
| `plugins/shared/src/presentation/helper/` | The helper of FR-004, and the table and adapter types of FR-005 |
| Target `krate_presentation_helper` in `plugins/shared/CMakeLists.txt` | Its static library, ON only (FR-002) |
| `plugins/shared/tests/test_presentation_helper.cpp` | Table check, made-up table shapes, view keys, several panels, view roster (SC-003, SC-034, SC-035, FR-017) |
| `plugins/{profundum,seraphis}/src/ui/presentation_adapter.{h,cpp}` | The plugin's half of FR-005 |
| `tests/test_helpers/presentation_conformance_probe.h` | The suite (FR-019) |
| `tests/test_helpers/presentation_frame_walker.h` | The shared frame walker and the short-list type (FR-059) |
| `plugins/{profundum,seraphis}/tests/unit/presentation/presentation_conformance_test.cpp` | The registered call and its hooks |
| `apps/krate-demo/fixture-plugin/tests/fixture_conformance_test.cpp` | The fixture's call and the seeded negatives |
| `tools/lint-plugin-presentation.js`, `tools/lint-plugin-presentation-baseline.json` | The ratchet (section D) |
| `specs/krate-demo/contracts/presentation-implementers-guide.md` | The guide (FR-044) |
| `specs/krate-demo-phase17/evidence/` | `lanes.md`, the lane scripts for A17, B17 and W17, `off-tree.mjs`, `test-profile.mjs` and its test, `vocabulary.mjs` and its test, `test-edits.md`, the source and document check, the line count and its test, the XSLT transform of FR-056, `records/` with `start.md` (the phase base) |

## Review notes

For the challenge step. Each point is decided above; these are the places where a decision could be wrong.
1. **DS1 reads the roadmap's "schema building from the live editor" as "declared and checked against the live editor".** The
   contract leaves no other reading, but the roadmap's words are different. `compliance.md` says so.
2. **DS6: the fixture changes.** An earlier draft read "complete vocabulary" as the ten actions and left the fixture without a
   `section`. Phase 3's own words speak against that, so the element is added. The cost is a new snapshot and about seven test
   files that pin the number of elements. The added element has no parent and no expansion, so no event list changes.
3. **DS7: every plugin added after this phase must implement the contract at once.** That follows from "a baseline that only
   shrinks" (roadmap :1727-1729), and is a duty for work outside Krate Demo. It cannot reach a published build.
4. **SC-009's line figures are a target (Clarifications, Q7).** 842 and 917 were a quarter of "the rest" in a first count that
   took the functions behind the element table for declarations. The count in FR-018 no longer does, "the rest" of today is
   therefore larger, and the figures stayed where they were. The pass condition is that no machinery is left in a plugin.
5. **The two test sessions stay per plugin.** They differ in 466 lines, and the never-shown window helper in 12. A shared one would
   save Phase 19 some work, but the roadmap does not list it, and Phase 19 will know what five more plugins need.
6. **Two behaviours of Profundum change in the ON build** (FR-013, rows 1 and 3). Neither can happen with the demo host, which
   opens one editor.
7. **Lane C12 (a recorded run through the whole pipeline) is not repeated.** The host, the engine and the recorder do not change,
   the answers of both plugins are proven equal by SC-005 to SC-007, and the picture by SC-030. The fixture's new section is
   covered by the host cases of SC-033 and, in a real window, by lane W17.
8. **The probe replaces the thirteen single calls in existing cases (FR-022).** Keeping them would run every group twice in the
   gate, whose slowest shard for Profundum already took 254.7 s once
   (`specs/krate-demo-phase11/evidence/records/lane-o11/gate.log`). Nothing they checked is lost: the group is the same code.

## Open questions

None. The one reading that would have reduced a roadmap outcome, a fixture without a `section`, is not taken (DS6).
